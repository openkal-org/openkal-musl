/* The name `realpath' answers, from the environment where it answers it.
 *
 * musl's realpath resolves a name one component at a time, asking of each
 * whether it is a link (readlink, here kal_fs_link_read): `usr', `usr/lib',
 * `usr/lib/gcc', and so on, for every name. A language server resolves the
 * name of every header it reads; measured in one session of one, 872 000
 * enquiries where the program of the environment made 353 000 and 99 000
 * readlinks of /proc/self/fd, one for each file it opened. Only the
 * environment can answer for the whole name at once, and openkal 0.23 asks it
 * (kal_fs_resolved_name).
 *
 * musl/src/misc/realpath.c asks here first (musl/PATCHES.md). A name is
 * answered here when it has no `.' or `..' component and does not end in a
 * separator, so that resolving it lexically, as okm_resolve does, and
 * following its links agree; and when the operation answers it. The entry is
 * referenced weakly so an image also runs on a runner of openkal 0.22. An
 * absent entry or kal_err_not_supported leaves musl's walk to answer as before.
 * The operation reports that absence itself (openkal.fs), so querying all of
 * the directory's properties first adds an enquiry without changing the answer.
 *
 * A NAME BENEATH A VOLUME IS ALWAYS ANSWERED HERE (0.31.3). The walk knows one
 * root, `/', and takes `C:/a/' for a name of the current directory: the answer
 * was `C:/here/C:/a', or no answer. Every name with a `.' or a `..' or a
 * separator at its end went there: libgit2 resolves the directory of each
 * repository so, and no repository could be opened or made under Windows;
 * `std::filesystem::canonical' of such a name is the same call.
 */
#include "okm.h"
#include <openkal/fs.h>
extern __typeof(kal_fs_resolved_name) kal_fs_resolved_name __attribute__((__weak__));

#include <errno.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

/* No `.' or `..' component, and no separator at the end. */
static int plain(const char *name)
{
	const char *p = name;
	if (!*p) return 0;
	for (;;) {
		const char *s = p;
		while (*p && *p != '/' && *p != '\\') p++;
		const size_t n = (size_t)(p - s);
		if (n == 1 && s[0] == '.') return 0;
		if (n == 2 && s[0] == '.' && s[1] == '.') return 0;
		if (!*p) return 1;
		while (*p == '/' || *p == '\\') p++;
		if (!*p) return 0;
	}
}

static int separator(char c) { return c == '/' || c == '\\'; }

/* `C:/', in either spelling, begins the name. */
static int of_volume(const char *name)
{
	return ((name[0] >= 'A' && name[0] <= 'Z') || (name[0] >= 'a' && name[0] <= 'z'))
	    && name[1] == ':' && separator(name[2]);
}

/* What the environment answers for the whole name, spelled as this library
 * spells the names it resolves: its length, a negated error, or zero where the
 * operation is not there. */
static long asked(const char *name, char *out, size_t cap)
{
	if (!kal_fs_resolved_name) return 0;
	struct okm_at at;
	if (okm_resolve(AT_FDCWD, name, &at, 0) != 0) return 0;
	const kal_intptr n = kal_fs_resolved_name(at.base, at.rel, at.len, out, cap);
	if (n == -(kal_intptr)kal_err_not_supported) return 0;
	if (n < 0) return -okm_errno((int)-n);
	if ((size_t)n >= cap) return -ENAMETOOLONG;
	out[n] = 0;
	/* With forward separators beneath a volume (okm_fd.c, `join'). */
	if (n >= 3 && of_volume(out))
		for (kal_intptr i = 2; i < n; i++) if (out[i] == '\\') out[i] = '/';
	return (long)n;
}

/* The same for a name beneath a volume, which has an answer there without the
 * operation too: such an environment follows no link (DOS). */
static long answered(const char *name, char *out, size_t cap)
{
	const long r = asked(name, out, cap);
	if (r) return r;
	const int e = okm_absolute(AT_FDCWD, name, out, cap);
	struct stat st;
	if (e) return e;
	return stat(out, &st) ? -errno : (long)__builtin_strlen(out);
}

static int is_directory(const char *name)
{
	struct stat st;
	return stat(name, &st) == 0 && S_ISDIR(st.st_mode);
}

/* A name beneath a volume with components the environment is not asked about:
 * a `..' takes away the last component of what stands before it, resolved; a
 * `.' and a separator at the end say that a directory stands before them. Zero
 * for a name of any other root. */
static long beneath_volume(const char *name, char *out, size_t cap)
{
	char at[OKM_MAX_PATH], whole[OKM_MAX_PATH];
	if (of_volume(name)) {
		at[0] = name[0]; at[1] = ':'; at[2] = '/'; at[3] = 0;
		name += 3;
	} else if (separator(name[0]) || !getcwd(at, sizeof at) || !of_volume(at)) {
		return 0;
	}
	size_t n = __builtin_strlen(at);
	int directory = 0;
	while (*name) {
		const char *s = name;
		while (*name && !separator(*name)) name++;
		const size_t len = (size_t)(name - s);
		const int up = len == 2 && s[0] == '.' && s[1] == '.';
		directory = *name != 0;
		while (separator(*name)) name++;
		if (up) {
			const long r = answered(at, whole, sizeof whole);
			if (r < 0) return r;
			if (!is_directory(whole)) return -ENOTDIR;
			for (n = (size_t)r; n > 3 && !separator(whole[n - 1]); ) n--;
			if (n > 3) n--;
			__builtin_memcpy(at, whole, n);
			directory = 0;
		} else if (len == 0 || (len == 1 && s[0] == '.')) {
			directory = 1;
		} else {
			if (n + len + 2 > sizeof at) return -ENAMETOOLONG;
			if (at[n - 1] != '/') at[n++] = '/';
			__builtin_memcpy(at + n, s, len);
			n += len;
		}
		at[n] = 0;
	}
	const long r = answered(at, out, cap);
	return r > 0 && directory && !is_directory(out) ? -ENOTDIR : r;
}

long __okm_realpath(const char *name, char *out, size_t cap)
{
	if (!name || !*name) return 0;
	if (!plain(name)) return beneath_volume(name, out, cap);
	if (okm_null_name(AT_FDCWD, name)) {
		static const char null_name[] = "/dev/null";
		if (cap < sizeof null_name) return -ENAMETOOLONG;
		for (size_t i = 0; i < sizeof null_name; i++) out[i] = null_name[i];
		return (long)(sizeof null_name - 1);
	}
	const long r = asked(name, out, cap);
	return r ? r : beneath_volume(name, out, cap);
}
