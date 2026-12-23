/* The optional operation's compatibility and error contract, compiled with
 * the actual port source. These stubs do not implement a filesystem. */
#include "okm.h"
#include <errno.h>
#include <stdio.h>
#include <string.h>

long okm_test_realpath(const char *, char *, size_t);
static int failures, queries, resolves, calls;
static int mode, route_error;
/* The current directory, and whether names are answered as beneath a volume:
 * `C:/link' is a link to `C:/real/dir', a name that ends in `file' is a file,
 * and one that holds `absent' is not there. */
static const char *here = "/somewhere";
static int volumes;
static void check(int yes, const char *name)
{
	if (!yes) { fprintf(stderr, "FAIL: %s\n", name); failures++; }
}
int okm_null_name(int dirfd, const char *name)
{
	(void)dirfd;
	return strcmp(name, "/dev/null") == 0;
}
int okm_resolve(int dirfd, const char *name, struct okm_at *at, int empty_ok)
{
	(void)dirfd; (void)empty_ok;
	resolves++;
	if (route_error) return route_error;
	at->base.h = 42;
	at->len = strlen(name);
	memcpy(at->rel, name, at->len + 1);
	return 0;
}
int okm_errno(int error)
{
	if (error == kal_err_permission) return EACCES;
	if (error == kal_err_not_found) return ENOENT;
	return EIO;
}
kal_uintptr kal_fs_props(struct kal_dir base)
{
	(void)base;
	queries++;
	return KAL_FS_PROP_RESOLVED_NAME;
}
int okm_absolute(int dirfd, const char *name, char *out, size_t cap)
{
	(void)dirfd;
	if (strlen(name) >= cap) return -ENAMETOOLONG;
	strcpy(out, name);
	for (char *c = out; *c; c++) if (*c == '\\') *c = '/';
	return 0;
}
int okm_test_stat(const char *name, struct stat *st)
{
	const size_t n = strlen(name);
	if (strstr(name, "absent")) { errno = ENOENT; return -1; }
	memset(st, 0, sizeof *st);
	st->st_mode = n >= 4 && !strcmp(name + n - 4, "file") ? S_IFREG : S_IFDIR;
	return 0;
}
char *okm_test_getcwd(char *out, size_t cap)
{
	return strlen(here) < cap ? strcpy(out, here) : 0;
}
#if !REALPATH_ABSENT
kal_intptr kal_fs_resolved_name(struct kal_dir base, const char *name,
                                kal_uintptr len, char *out, kal_uintptr cap)
{
	calls++;
	check(base.h == 42 && len == strlen(name), "resolved directory and name");
	if (mode) return -(kal_intptr)mode;
	if (volumes) {
		char full[256];
		if (strstr(name, "absent")) return -(kal_intptr)kal_err_not_found;
		if (!strncmp(name, "C:/link", 7)) snprintf(full, sizeof full, "C:/real/dir%s", name + 7);
		else snprintf(full, sizeof full, "%s", name);
		for (char *c = full; *c; c++) if (*c == '/') *c = '\\';   /* as Windows spells it */
		const size_t n = strlen(full);
		memcpy(out, full, n < cap ? n : cap);
		return (kal_intptr)n;
	}
	const char answer[] = "/actual/file";
	const size_t n = sizeof answer - 1;
	if (out) memcpy(out, answer, n < cap ? n : cap);
	return (kal_intptr)n;
}
#endif
static void on_volume(const char *name, const char *is)
{
	char out[64];
	const long r = okm_test_realpath(name, out, sizeof out);
	if (r == (long)strlen(is) && !strcmp(out, is)) return;
	fprintf(stderr, "FAIL: %s is %s, not %s (%ld)\n", name, is, r > 0 ? out : "-", r);
	failures++;
}
static void beneath_volumes(void)
{
	char out[64];
	volumes = 1;
	on_volume("C:/here/", "C:/here");
	on_volume("C:\\here\\", "C:/here");
	on_volume("C:/here/.", "C:/here");
	on_volume("C:/", "C:/");
	on_volume("C:/..", "C:/");
	on_volume("C:/a//b/../file", "C:/a/file");
	check(okm_test_realpath("C:/a/file/", out, sizeof out) == -ENOTDIR, "a file is no directory");
	check(okm_test_realpath("C:/a/file/..", out, sizeof out) == -ENOTDIR, "nor is there anything above it by that name");
	check(okm_test_realpath("C:/absent/..", out, sizeof out) == -ENOENT, "what stands before `..' must be there");
#if !REALPATH_ABSENT
	on_volume("C:/link/", "C:/real/dir");
	on_volume("C:/link/../file", "C:/real/file");
	here = "C:/link";
	on_volume("../file", "C:/real/file");
	on_volume("./", "C:/real/dir");
	mode = kal_err_not_supported;
#endif
	here = "C:/here";
	on_volume("C:/a/../b/", "C:/b");
	on_volume("C:/a/b", "C:/a/b");
	on_volume("../b", "C:/b");
	check(okm_test_realpath("/a/", out, sizeof out) == 0, "another root stays on the walk");
	here = "/somewhere";
	check(okm_test_realpath("a/", out, sizeof out) == 0, "and so does a name of a current directory beneath one");
	mode = volumes = 0;
}
int main(void)
{
	char out[64];
	beneath_volumes();
	queries = resolves = calls = 0;
	check(okm_test_realpath(0, out, sizeof out) == 0, "null stays on POSIX path");
	check(okm_test_realpath("a/../b", out, sizeof out) == 0, "parent component stays on POSIX path");
	check(okm_test_realpath("./file", out, sizeof out) == 0, "dot component stays on POSIX path");
	check(okm_test_realpath("file/", out, sizeof out) == 0, "trailing separator stays on POSIX path");
	check(resolves == 0 && calls == 0, "lexical fallbacks call no optional operation");
	check(okm_test_realpath("/dev/null", out, sizeof out) == 9
	      && strcmp(out, "/dev/null") == 0, "null device remains special");
#if REALPATH_ABSENT
	check(okm_test_realpath("file", out, sizeof out) == 0, "old runner falls back");
	check(resolves == 0 && calls == 0, "old runner needs no route or optional entry");
#else
	check(okm_test_realpath("file", out, sizeof out) == 12
	      && strcmp(out, "/actual/file") == 0, "resolved name and terminator");
	mode = kal_err_not_supported;
	check(okm_test_realpath("file", out, sizeof out) == 0, "unsupported falls back");
	mode = kal_err_permission;
	check(okm_test_realpath("file", out, sizeof out) == -EACCES, "permission is preserved");
	mode = kal_err_not_found;
	check(okm_test_realpath("file", out, sizeof out) == -ENOENT, "absence is preserved");
	mode = 0;
	check(okm_test_realpath("file", out, 2) == -ENAMETOOLONG, "short output is refused");
	const int before = calls;
	route_error = -EACCES;
	check(okm_test_realpath("file", out, sizeof out) == 0 && calls == before,
	      "failed route stays on POSIX path");
#endif
	check(queries == 0, "the operation does not require a property preflight");
	printf("realpath optional operation: %s\n", failures ? "FAIL" : "PASS");
	return failures != 0;
}
