/* A name beneath a volume, spelled as its environment allows (port/src/okm_fd.c,
 * 0.27.0).
 *
 * On a system whose absolute names begin with a volume (`C:'), an editor names
 * a file with the volume's letter in the other case and either separator ---
 * `c:\Users\...' for the directory `C:/Users/...' --- and the environment takes
 * both as the same name. The C library compared the name with the directories
 * it was given byte for byte, so such a name reached none of them. Here the
 * directory the image runs in is named again, its letter's case changed and its
 * separators reversed, and a file written under one spelling is read under the
 * other. One that joins the parts of a name again writes `/C:/x' (0.32.0): SQLite.
 * Elsewhere there is no volume, and nothing is asked. */
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <sys/stat.h>

static int failures;

static int read_bytes(int fd, char* out)
{
	return read(fd, out, 5) == 5;
}
static void check(int ok, const char* what)
{
	printf("%s %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok) failures++;
}

static int holds_names(const char* name)
{
	char bytes[8] = { 0 };
	const int r = open(name, O_RDONLY);
	const int held = r >= 0 && read_bytes(r, bytes) && !memcmp(bytes, "names", 5);
	if (r >= 0) close(r);
	return held;
}

/* A link to its own directory, as a root's `usr' -> `.' is one, and behind it a directory with a link to a file
 * by a whole name. Both links are gone through, by a relative name and by a whole one. Asked on every system. */
static void behind_its_own_directory(const char* cwd)
{
	char held[4200], through[4200];
	snprintf(held, sizeof held, "%s/okm-own.tmp/held", cwd);
	snprintf(through, sizeof through, "%s/okm-own.tmp/usr/include/linked", cwd);
	mkdir("okm-own.tmp", 0777);
	mkdir("okm-own.tmp/include", 0777);
	const int w = open(held, O_CREAT | O_WRONLY | O_TRUNC, 0600);
	check(w >= 0 && write(w, "names", 5) == 5, "a file is written");
	if (w >= 0) close(w);
	if (symlink(held, "okm-own.tmp/include/linked") != 0 && (errno == EPERM || errno == ENOSYS)) {
		printf("ok   no links are made here, which was reported\n");
	} else {
		check(symlink(".", "okm-own.tmp/usr") == 0, "a link to its own directory is made");
		check(holds_names("okm-own.tmp/usr/include/linked"), "and what lies behind it is read");
		check(holds_names(through), "by a whole name as well");
		unlink("okm-own.tmp/usr");
		unlink("okm-own.tmp/include/linked");
	}
	unlink(held);
	rmdir("okm-own.tmp/include");
	rmdir("okm-own.tmp");
}

int main(void)
{
	char cwd[4096];
	check(getcwd(cwd, sizeof cwd) != 0, "the directory the image runs in is named");
	behind_its_own_directory(cwd);
	if (!(cwd[0] && cwd[1] == ':')) {
		printf("ok   no volume in %s: nothing to ask\n-- failures: %d --\n", cwd, failures);
		return failures != 0;
	}
	char written[4200], other[4200];
	snprintf(written, sizeof written, "%s/okm-names.tmp", cwd);
	strcpy(other, written);
	other[0] = (char)(other[0] >= 'a' ? other[0] - 'a' + 'A' : other[0] - 'A' + 'a');
	for (char* p = other; *p; ++p) if (*p == '/') *p = '\\';
	const int w = open(written, O_CREAT | O_WRONLY | O_TRUNC, 0600);
	check(w >= 0 && write(w, "names", 5) == 5, "a file is written under the name the image was given");
	if (w >= 0) close(w);
	char bytes[8] = { 0 };
	const int r = open(other, O_RDONLY);
	check(r >= 0 && read_bytes(r, bytes) && !memcmp(bytes, "names", 5),
	      "and read under its volume's other case and the other separator");
	if (r >= 0) close(r);
	printf("   %s\n   %s\n", written, other);
	/* What a program makes that takes a name apart at its separators and writes one before each part. */
	char joined[4210];
	struct stat held;
	snprintf(joined, sizeof joined, "/%s", written);
	check(stat(joined, &held) == 0 && held.st_size == 5, "and found with a separator before the volume");
	snprintf(joined, sizeof joined, "/%.2s", cwd);
	check(stat(joined, &held) == 0 && S_ISDIR(held.st_mode), "as the volume itself is");
	unlink(written);
	printf("-- failures: %d --\n", failures);
	return failures != 0;
}
