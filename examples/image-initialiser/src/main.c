/* AN INITIALISER ASKS WHAT A START SUPPLIES, AND EVERY START HAS ITS OWN ANSWER (0.32.1).
 *
 *     ASK=<what> image-initialiser
 *
 * The runner runs a program's initialisers once and keeps what they left (openkal-image, docs/snapshot.md). What they
 * asked of a start --- a file, the current directory, a stream, the process's number --- is then another start's. This
 * library answered from its own tables, which are empty while a snapshot is made: no file was there, the directory was
 * `/', a line written was lost, and every start but the first had those answers. It asks the environment, which refuses,
 * and there is no snapshot of such a program. The same question is asked in `main', and the two answers are one. */
#define _GNU_SOURCE
#include <dirent.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>

static int is(const char* what) { const char* const a = getenv("ASK"); return a && !strcmp(a, what); }

static void answer(char* to, size_t n)
{
	char b[1024] = "none";
	struct stat st = { 0 };
	if (is("file")) {
		FILE* const f = fopen("asks.txt", "r");
		if (f) { if (!fgets(b, sizeof b, f)) b[0] = 0; fclose(f); }
		snprintf(to, n, "%s", b);
	} else if (is("stat"))      snprintf(to, n, "%d", stat("asks.txt", &st) ? -1 : (int)st.st_size);
	else if (is("directory")) {
		DIR* const d = opendir(".");
		int count = 0;
		while (d && readdir(d)) ++count;
		if (d) closedir(d);
		snprintf(to, n, "%d", count);
	} else if (is("current"))   snprintf(to, n, "%s", getcwd(b, sizeof b) ? b : "none");
	else if (is("whole"))       snprintf(to, n, "%s", realpath("asks.txt", b) ? b : "none");
	else if (is("terminal"))    snprintf(to, n, "%d %d", isatty(1), fcntl(1, F_GETFL));
	else if (is("stream"))      { struct pollfd p = { 1, POLLOUT, 0 }; snprintf(to, n, "%d %d", poll(&p, 1, 0), p.revents); }
	else if (is("duplicate"))   { const int d = dup(1); snprintf(to, n, "%d", d >= 0); if (d >= 0) close(d); }
	else if (is("process"))     snprintf(to, n, "%d", (int)getpid());
	else if (is("thread"))      snprintf(to, n, "%d", (int)gettid());
	/* What the C++ run-time asks at every static object of a function, and keeps no answer of. */
	else if (is("guard"))       snprintf(to, n, "%s", syscall(SYS_gettid) > 0 ? "a thread" : "none");
	else if (is("clock"))       snprintf(to, n, "%d", time(0) > 1700000000);
	else if (is("value"))       snprintf(to, n, "%s", getenv("OKM_ASKED") ? getenv("OKM_ASKED") : "none");
	else snprintf(to, n, "nothing asked");
}

static char initialiser[1024];
__attribute__((__constructor__)) static void asks(void)
{
	if (is("line")) printf("a line of the initialiser\n");
	answer(initialiser, sizeof initialiser);
}

int main(void)
{
	char now[1024];
	answer(now, sizeof now);
	const int same = !strcmp(initialiser, now);
	printf("%s: %s%s%s\n", same ? "one answer" : "ANOTHER", initialiser, same ? "" : ", and it is ", same ? "" : now);
	return !same;
}
