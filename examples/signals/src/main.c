/* Signals as a program above this library meets them: what a request to end
 * does, what a program may send itself, a child's end, and the answers beside
 * them (umask, memory that runs, the attributes of posix_spawn, pthread_atfork).
 *
 * The same source builds against a system's own C library, and most of what it
 * states holds there too. What openkal decides differently is marked OURS.
 *
 * The requests are real ones: a shell started by this program sends them with
 * `kill' to the identifier `getpid' answers. They are SIGTERM's and SIGHUP's:
 * a shell without job control starts a background job, as a test runner may
 * start this one, with SIGINT ignored, and a request that is ignored at the
 * start stays undelivered.
 *
 * Where there is no shell (an image on Windows), a copy of this program is the
 * child that waits and ends, and a request goes from this program to a copy it started,
 * which is what such a system has: `requests' is left out there, and says so. */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <pthread.h>
#include <setjmp.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include "../../../tests/mtest_protocol.h"

extern char** environ;

#if defined(__GLIBC__) || defined(OKM_REFERENCE)
#define OURS 0
#else
#define OURS 1
#endif

/* On Linux the program counts, in the implementation's place, how often the clock is read
 * (mcpp.toml, `--wrap'). */
#ifdef COUNTS_CLOCK
#include <openkal/time.h>
static volatile long g_clock_reads;
kal_duration __real_kal_time_monotonic(void);
kal_duration __wrap_kal_time_monotonic(void);
kal_duration __wrap_kal_time_monotonic(void)
{
	g_clock_reads++;
	return __real_kal_time_monotonic();
}
#endif

/* Whether a handler runs in a program that computes and makes no call: on every system of its own, and
 * here where openkal runs a function in another context (0.27.12). */
#if OURS
#include <openkal/task.h>
#include <openkal/version.h>
static int interrupts(void) { return (kal_props(KAL_IFACE_TASK) >> 5) & 1; }
#else
static int interrupts(void) { return 1; }
#endif

static int failures;
static void check(int ok, const char* what)
{
	mtp_observe(what, ok);
	if (!ok) { printf("FAIL: %s (errno=%d)\n", what, errno); failures++; }
	else printf("ok: %s\n", what);
}

static double now(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (double)t.tv_sec + (double)t.tv_nsec / 1e9;
}

static void pause_ms(int ms)
{
	const double end = now() + ms / 1000.0;
	while (now() < end) {
		const struct timespec t = { 0, 10000000 };
		nanosleep(&t, 0);
	}
}

/* A function that calls none and keeps what it computes with in memory: beneath the stack pointer, where the convention of x86-64 lets it. */
__attribute__((noinline)) static unsigned long kept_in_memory(unsigned long from)
{
	volatile unsigned long at[12];
	unsigned long lost = 0;
	for (unsigned long round = from; round < from + 20000; round++) {
		for (unsigned i = 0; i < 12; i++) at[i] = round * 31 + i;
		for (unsigned i = 0; i < 12; i++) lost += at[i] != round * 31 + i;
	}
	return lost;
}

static volatile sig_atomic_t g_count, g_signal, g_code, g_blocked_inside, g_self_blocked;
static pthread_t g_where;

static void count(int sig) { g_count++; g_signal = sig; g_where = pthread_self(); }

static void with_info(int sig, siginfo_t* info, void* context)
{
	(void)context;
	g_count++;
	g_signal = info->si_signo;
	g_code = info->si_code;
	sigset_t now_blocked;
	sigprocmask(SIG_BLOCK, 0, &now_blocked);
	g_self_blocked = sigismember(&now_blocked, sig);
	g_blocked_inside = sigismember(&now_blocked, SIGUSR2);
}

static int set(int sig, void (*handler)(int), int flags)
{
	struct sigaction a;
	memset(&a, 0, sizeof a);
	a.sa_handler = handler;
	a.sa_flags = flags;
	return sigaction(sig, &a, 0);
}

static const char* g_self;
static int g_shell;

/* A shell that runs `command', `ms' from now; where there is none, a copy of this program that ends then, as `command' says. */
static pid_t later(int ms, const char* command)
{
	static char line[256];
	if (!g_shell) {
		snprintf(line, sizeof line, "--after=%d,%d", ms, strncmp(command, "exit ", 5) ? 0 : atoi(command + 5));
		char* argv[] = { (char*)g_self, line, 0 };
		pid_t child = -1;
		const int e = posix_spawn(&child, g_self, 0, 0, argv, environ);
		if (e) { printf("FAIL: cannot start a copy of this program: %s\n", strerror(e)); failures++; exit(1); }
		return child;
	}
	snprintf(line, sizeof line, "sleep %d.%03d; %s", ms / 1000, ms % 1000, command);
	char* argv[] = { (char*)"sh", (char*)"-c", line, 0 };
	pid_t child = -1;
	const int e = posix_spawn(&child, "/bin/sh", 0, 0, argv, environ);
	if (e) { printf("FAIL: cannot start /bin/sh: %s\n", strerror(e)); failures++; exit(1); }    /* what follows waits for it */
	return child;
}

/* A request to end, sent to this program `ms' from now. */
static pid_t request(const char* name, int ms)
{
	char command[64];
	snprintf(command, sizeof command, "kill -%s %d", name, (int)getpid());
	return later(ms, command);
}

static void reap(pid_t child)
{
	int status;
	while (child > 0 && waitpid(child, &status, 0) < 0 && errno == EINTR) { }
}

/* --- dispositions, masks, and what a program sends itself ------------------ */

static sigjmp_buf g_back;
static void jump(int sig) { (void)sig; siglongjmp(g_back, 1); }

static void itself(void)
{
	struct sigaction was;
	sigset_t one, all, held;

	check(set(SIGUSR1, count, 0) == 0, "a handler for SIGUSR1 is installed");
	check(sigaction(SIGUSR1, 0, &was) == 0 && was.sa_handler == count, "and is what an enquiry answers");
	g_count = 0;
	check(raise(SIGUSR1) == 0 && g_count == 1 && g_signal == SIGUSR1, "raise runs it before it returns");
	g_count = 0;
	check(kill(getpid(), SIGUSR1) == 0 && g_count == 1, "kill of this program runs it");
	g_count = 0;
	check(pthread_kill(pthread_self(), SIGUSR1) == 0 && g_count == 1, "pthread_kill of the calling thread runs it");

	struct sigaction a;
	memset(&a, 0, sizeof a);
	a.sa_sigaction = with_info;
	a.sa_flags = SA_SIGINFO;
	sigemptyset(&a.sa_mask);
	sigaddset(&a.sa_mask, SIGUSR2);
	check(sigaction(SIGUSR1, &a, 0) == 0, "a handler with SA_SIGINFO and a mask is installed");
	g_count = 0; g_code = 1234;
	raise(SIGUSR1);
	check(g_count == 1 && g_signal == SIGUSR1 && g_code == SI_TKILL, "it is told the signal and that raise sent it");
	check(g_blocked_inside == 1 && g_self_blocked == 1, "its mask and its own signal are blocked while it runs");
	sigprocmask(SIG_BLOCK, 0, &held);
	check(!sigismember(&held, SIGUSR1) && !sigismember(&held, SIGUSR2), "and no longer afterwards");
	a.sa_flags = SA_SIGINFO | SA_NODEFER | SA_RESETHAND;
	sigaction(SIGUSR1, &a, 0);
	raise(SIGUSR1);
	check(g_self_blocked == 0, "SA_NODEFER leaves the signal unblocked in its handler");
	check(sigaction(SIGUSR1, 0, &was) == 0 && was.sa_handler == SIG_DFL, "SA_RESETHAND gives the default back");

	set(SIGUSR1, count, 0);
	sigemptyset(&one);
	sigaddset(&one, SIGUSR1);
	check(sigprocmask(SIG_BLOCK, &one, 0) == 0, "a signal is blocked");
	g_count = 0;
	raise(SIGUSR1);
	sigset_t pending;
	check(g_count == 0 && sigpending(&pending) == 0 && sigismember(&pending, SIGUSR1),
	      "a blocked one stays pending");
	check(sigprocmask(SIG_UNBLOCK, &one, &held) == 0 && g_count == 1 && sigismember(&held, SIGUSR1),
	      "and is delivered as it is unblocked, the old mask telling it was blocked");
	sigfillset(&all);
	sigprocmask(SIG_BLOCK, &all, &held);
	sigset_t inside;
	sigprocmask(SIG_BLOCK, 0, &inside);
	check(!sigismember(&inside, SIGKILL) && !sigismember(&inside, SIGSTOP), "SIGKILL and SIGSTOP are never blocked");
	sigprocmask(SIG_SETMASK, &held, 0);

	set(SIGUSR2, jump, 0);
	g_count = 0;
	if (sigsetjmp(g_back, 1) == 0) {
		raise(SIGUSR2);
		check(0, "a handler left by siglongjmp");
	} else {
		sigprocmask(SIG_BLOCK, 0, &held);
		check(!sigismember(&held, SIGUSR2), "a handler left by siglongjmp leaves the mask as sigsetjmp saved it");
	}

	stack_t alternate = { 0 };
	errno = 0;
	if (OURS) check(sigaltstack(0, &alternate) == -1 && errno == ENOSYS && alternate.ss_flags == 0,
	                "there is no alternate stack to ask about");
	else check(sigaltstack(0, &alternate) == 0 && alternate.ss_flags == SS_DISABLE, "no alternate stack is installed");

	errno = 0;
	check(set(SIGKILL, count, 0) == -1 && errno == EINVAL, "no handler for SIGKILL: EINVAL");
	if (OURS) {
		errno = 0;
		check(set(SIGSEGV, count, 0) == -1 && errno == ENOSYS, "none for SIGSEGV, which no handler could be run for");
		errno = 0;
		check(set(SIGWINCH, count, 0) == -1 && errno == ENOSYS, "none for SIGWINCH");
		errno = 0;
		check(signal(SIGQUIT, SIG_IGN) == SIG_ERR && errno == ENOSYS, "and SIGQUIT cannot be ignored");
		check(sigaction(SIGPIPE, 0, &was) == 0 && was.sa_handler == SIG_IGN, "SIGPIPE is ignored from the start");
		errno = 0;
		check(raise(SIGTSTP) != 0 && errno == ENOSYS && raise(SIGCONT) == 0, "a program is not stopped, and goes on");
	}
	check(signal(SIGPIPE, SIG_IGN) != SIG_ERR, "SIGPIPE may be ignored");
	g_count = 0;
	check(set(SIGTSTP, count, 0) == 0 && set(SIGTTIN, count, 0) == 0 && set(SIGTTOU, count, 0) == 0 && set(SIGCONT, count, 0) == 0
	      && raise(SIGTSTP) == 0 && raise(SIGCONT) == 0 && g_count == 2, "a handler for a stop is accepted, and runs where the program raises it");
	signal(SIGTSTP, SIG_IGN);
	check(raise(SIGTSTP) == 0 && g_count == 2, "and one that is ignored does nothing");
	signal(SIGTSTP, SIG_DFL), signal(SIGTTIN, SIG_DFL), signal(SIGTTOU, SIG_DFL), signal(SIGCONT, SIG_DFL);

	int ends[2];
	check(pipe(ends) == 0, "a pipe");
	close(ends[0]);
	g_count = 0;
	check(write(ends[1], "x", 1) == -1 && errno == EPIPE && g_count == 0,
	      "a write nobody reads is EPIPE while SIGPIPE is ignored");
	set(SIGPIPE, count, 0);
	check(write(ends[1], "x", 1) == -1 && errno == EPIPE && g_count == 1 && g_signal == SIGPIPE,
	      "and runs a SIGPIPE handler where there is one");
	signal(SIGPIPE, SIG_IGN);
	close(ends[1]);
}

/* --- a child's end --------------------------------------------------------- */

static volatile sig_atomic_t g_children;
static void child_ended(int sig) { (void)sig; g_children++; }

static void children(void)
{
	sigset_t chld, before;
	sigemptyset(&chld);
	sigaddset(&chld, SIGCHLD);
	set(SIGCHLD, child_ended, 0);
	sigprocmask(SIG_BLOCK, &chld, &before);

	g_children = 0;
	double start = now();
	pid_t child = later(300, "exit 3");
	int status = 0, e = 0;
	while (!g_children) { e = sigsuspend(&before); e = e == -1 ? errno : 0; }
	check(e == EINTR && g_children == 1 && now() - start > 0.25, "sigsuspend returns once a child has ended");
	check(waitpid(-1, &status, WNOHANG) == child && WEXITSTATUS(status) == 3, "and wait has it");

	g_children = 0;
	child = later(200, "true");
	sigprocmask(SIG_UNBLOCK, &chld, 0);
	check(pause() == -1 && errno == EINTR && g_children == 1, "pause returns as the child ends");
	reap(child);

	g_children = 0;
	child = later(200, "true");
	start = now();
	check(poll(0, 0, 5000) == -1 && errno == EINTR && g_children == 1 && now() - start < 3,
	      "poll returns EINTR as the child ends");
	reap(child);

	sigprocmask(SIG_BLOCK, &chld, 0);
	g_children = 0;
	child = later(200, "true");
	sigset_t open;
	sigemptyset(&open);
	fd_set none;
	FD_ZERO(&none);
	struct timespec long_enough = { 5, 0 };
	start = now();
	check(pselect(0, &none, 0, 0, &long_enough, &open) == -1 && errno == EINTR && g_children == 1
	      && now() - start < 3, "pselect unblocks SIGCHLD and returns EINTR as the child ends");
	sigprocmask(SIG_BLOCK, 0, &open);
	check(sigismember(&open, SIGCHLD), "with the mask as it was");
	reap(child);

	signal(SIGCHLD, SIG_DFL);
	child = later(200, "true");
	siginfo_t info;
	memset(&info, 0, sizeof info);
	check(sigtimedwait(&chld, &info, &long_enough) == SIGCHLD && info.si_pid == child,
	      "sigtimedwait takes a blocked SIGCHLD, naming the child");
	reap(child);
	long_enough.tv_sec = 0;
	long_enough.tv_nsec = 100000000;
	check(sigtimedwait(&chld, 0, &long_enough) == -1 && errno == EAGAIN, "and EAGAIN when nothing comes");
	sigprocmask(SIG_SETMASK, &before, 0);

	signal(SIGCHLD, SIG_IGN);
	child = later(100, "true");
	check(waitpid(child, &status, 0) == -1 && errno == ECHILD, "with SIGCHLD ignored, wait has no child to give");
	signal(SIGCHLD, SIG_DFL);
}

/* --- requests to end ------------------------------------------------------- */

static void* write_later(void* p)
{
	pause_ms(500);
	if (write(*(int*)p, "x", 1) != 1) perror("write");
	return 0;
}

static pthread_mutex_t g_mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_cond = PTHREAD_COND_INITIALIZER;
static int g_ready;
static volatile sig_atomic_t g_ready_at_handler;
static void during_wait(int sig) { count(sig); g_ready_at_handler = g_ready; }

static void* make_ready(void* p)
{
	(void)p;
	pause_ms(1500);
	pthread_mutex_lock(&g_mutex);
	g_ready = 1;
	pthread_cond_signal(&g_cond);
	pthread_mutex_unlock(&g_mutex);
	return 0;
}

static void requests(void)
{
	check(set(SIGINT, count, 0) == 0 && set(SIGTERM, count, 0) == 0 && set(SIGHUP, count, 0) == 0,
	      "handlers for SIGINT, SIGTERM and SIGHUP are installed");
	pid_t sender = request("TERM", 100);
	g_count = 0;
	double start = now();
	while (!g_count && now() - start < 3) pause_ms(20);
	check(g_count == 1 && g_signal == (OURS ? SIGINT : SIGTERM),
	      "a request does not say which it is: with a handler for SIGINT, that one runs");
	reap(sender);
	signal(SIGINT, SIG_DFL);

	int ends[2];
	char c;
	if (pipe(ends)) { check(0, "a pipe"); return; }

	g_count = 0;
	sender = request("TERM", 200);
	ssize_t n = read(ends[0], &c, 1);
	check(n == -1 && errno == EINTR && g_count == 1 && g_signal == SIGTERM && pthread_equal(g_where, pthread_self()),
	      "a request during a read runs the handler in the first thread and ends the read with EINTR");
	reap(sender);

	set(SIGTERM, count, SA_RESTART);
	g_count = 0;
	pthread_t writer;
	pthread_create(&writer, 0, write_later, &ends[1]);
	sender = request("TERM", 200);
	n = read(ends[0], &c, 1);
	check(n == 1 && c == 'x' && g_count == 1, "with SA_RESTART the read goes on and gets its byte");
	pthread_join(writer, 0);
	reap(sender);
	set(SIGTERM, count, 0);

	g_count = 0;
	sender = request("TERM", 300);
	pid_t sleeper = later(5000, "true");
	int status = 0;
	start = now();
	check(waitpid(sleeper, &status, 0) == -1 && errno == EINTR && g_count == 1 && now() - start < 3,
	      "a request ends waitpid with EINTR");
	kill(sleeper, SIGKILL);
	reap(sleeper);
	reap(sender);

	g_count = 0;
	sender = request("TERM", 200);
	struct timespec five = { 5, 0 }, left = { 0, 0 };
	check(nanosleep(&five, &left) == -1 && errno == EINTR && g_count == 1 && left.tv_sec >= 3,
	      "it ends nanosleep with EINTR and says what is left");
	reap(sender);

	g_count = 0;
	sender = request("TERM", 200);
	struct pollfd p = { ends[0], POLLIN, 0 };
	check(poll(&p, 1, 5000) == -1 && errno == EINTR && g_count == 1, "and poll");
	reap(sender);

	g_count = 0;
	sender = request("TERM", 200);
	fd_set reading;
	FD_ZERO(&reading);
	FD_SET(ends[0], &reading);
	check(select(ends[0] + 1, &reading, 0, 0, 0) == -1 && errno == EINTR && g_count == 1, "and select");
	reap(sender);

	const int listener = socket(AF_INET, SOCK_STREAM, 0);
	struct sockaddr_in at = { 0 };
	at.sin_family = AF_INET;
	at.sin_addr.s_addr = htonl(0x7f000001u);
	if (listener >= 0 && bind(listener, (struct sockaddr*)&at, sizeof at) == 0 && listen(listener, 1) == 0) {
		g_count = 0;
		sender = request("TERM", 200);
		check(accept(listener, 0, 0) == -1 && errno == EINTR && g_count == 1, "and accept");
		reap(sender);
	} else check(0, "a listener");
	if (listener >= 0) close(listener);

	/* A listener that accepts nobody: once it has no room left, a further connect waits. */
	const int full = socket(AF_INET, SOCK_STREAM, 0);
	socklen_t size = sizeof at;
	at.sin_port = 0;
	if (full >= 0 && bind(full, (struct sockaddr*)&at, sizeof at) == 0 && listen(full, 0) == 0
	    && getsockname(full, (struct sockaddr*)&at, &size) == 0) {
		int interrupted = 0;
		g_count = 0;
		sender = request("TERM", 800);
		start = now();
		for (int i = 0; i < 600 && !interrupted; i++) {
			const int c2 = socket(AF_INET, SOCK_STREAM, 0);
			if (connect(c2, (struct sockaddr*)&at, sizeof at) != 0) interrupted = errno == EINTR ? 1 : -1;
			close(c2);
		}
		check(interrupted == 1 && g_count == 1 && now() - start < 3, "and connect");
		reap(sender);
	} else check(0, "a listener with no room");
	if (full >= 0) close(full);

	set(SIGTERM, during_wait, 0);
	g_count = 0;
	g_ready = 0;
	g_ready_at_handler = -1;
	pthread_t other;
	pthread_create(&other, 0, make_ready, 0);
	sender = request("TERM", 200);
	pthread_mutex_lock(&g_mutex);
	int woke = 0;
	while (!g_ready && !woke) woke = pthread_cond_wait(&g_cond, &g_mutex);
	pthread_mutex_unlock(&g_mutex);
	check(woke == 0 && g_count == 1 && g_ready_at_handler == 0,
	      "a condition wait runs the handler while it waits and goes on waiting");
	pthread_join(other, 0);
	reap(sender);
	set(SIGTERM, count, 0);

	g_count = 0;
	sender = request("TERM", 100);
	start = now();
	while (!g_count && now() - start < 3) (void)getppid();
	check(g_count == 1, "a program that waits for nothing gets it at its next system call");
	reap(sender);

	sigset_t term, before;
	sigemptyset(&term);
	sigaddset(&term, SIGTERM);
	sigprocmask(SIG_BLOCK, &term, &before);
	g_count = 0;
	sender = request("TERM", 100);
	reap(sender);
	pause_ms(100);
	check(g_count == 0, "a blocked request waits");
	sigprocmask(SIG_SETMASK, &before, 0);
	check(g_count == 1, "until it is unblocked");

	set(SIGTERM, jump, 0);
	if (sigsetjmp(g_back, 1) == 0) {
		sender = request("TERM", 200);
		n = read(ends[0], &c, 1);
		check(0, "a handler leaves a read by siglongjmp");
	} else {
		check(1, "a handler leaves a read by siglongjmp");
		sigprocmask(SIG_BLOCK, 0, &before);
		check(!sigismember(&before, SIGTERM), "and the request is not left blocked");
		reap(sender);
	}

	signal(SIGTERM, SIG_DFL);
	signal(SIGHUP, SIG_DFL);
	sigprocmask(SIG_BLOCK, &term, &before);
	sender = request("TERM", 100);
	const struct timespec patience = { 5, 0 };
	check(sigtimedwait(&term, 0, &patience) == SIGTERM, "sigwait takes a blocked request");
	reap(sender);
	sigprocmask(SIG_SETMASK, &before, 0);

	close(ends[0]);
	close(ends[1]);
}

/* --- how a program ends on a request --------------------------------------- */

/* The modes a copy of this program is started with. */
static int mode(const char* what)
{
	int ms, status;
	if (sscanf(what, "--after=%d,%d", &ms, &status) == 2) { pause_ms(ms); return status; }
	if (!strcmp(what, "--fault")) { *(volatile int*)8 = 1; return 9; }
	if (!strcmp(what, "--default")) {
		/* Taken over and given back: nothing handles it, and nothing is called that would
		 * notice it. */
		signal(SIGTERM, SIG_IGN);
		signal(SIGTERM, SIG_DFL);
		if (write(1, "ready\n", 6) != 6) return 2;
		const double start = now();
		while (now() - start < 10) { }
		return 9;
	}
	if (!strcmp(what, "--ignored")) {
		signal(SIGINT, SIG_IGN);
		signal(SIGTERM, SIG_IGN);
		signal(SIGHUP, SIG_IGN);
		if (write(1, "ready\n", 6) != 6) return 2;
		pause_ms(600);
		return 7;
	}
	if (!strcmp(what, "--hangup-only")) {
		set(SIGHUP, count, 0);
		if (write(1, "ready\n", 6) != 6) return 2;
		const double start = now();
		while (!g_count && now() - start < 5) pause_ms(20);
		return g_count == 1 && g_signal == SIGHUP ? 5 : 6;
	}
	if (!strcmp(what, "--request-computing")) {
		/* Nothing but the handler ends the loop, and what the loop is at is as it was: the two sums are of steps that
		 * each depend upon the one before. */
		set(SIGTERM, count, 0);
		if (write(1, "ready\n", 6) != 6) return 2;
		volatile unsigned seed = 1;
		for (unsigned long long round = 0; round < 30000ull; round++) {
			unsigned whole[2] = { seed, seed };
			double part[2] = { 1, 1 };
			for (int k = 0; k < 2; k++)
				for (int i = 0; i < 20000; i++) {
					whole[k] = whole[k] * 1664525u + 1013904223u;
					part[k] = part[k] * 0.999 + (double)(whole[k] & 1023u);
				}
			if (whole[0] != whole[1] || part[0] != part[1]) return 8;
			if (g_count) return g_count == 1 && g_signal == SIGTERM ? 5 : 7;
		}
		return 9;
	}
	if (!strcmp(what, "--request-leaves")) {
		/* The handler does not return: the program is at the beginning of its loop again, and is interrupted there as before. */
		static volatile int left;
		set(SIGALRM, jump, 0);
		const struct itimerval often = { { 0, 20000 }, { 0, 20000 } };
		if (write(1, "ready\n", 6) != 6) return 2;
		setitimer(ITIMER_REAL, &often, 0);
		if (sigsetjmp(g_back, 1)) left++;
		if (left == 20) return 5;
		for (volatile unsigned long long i = 0; i < 20000000000ull; i++) { }
		return 9;
	}
	if (!strcmp(what, "--request-blocked")) {
		/* One the program holds back does not interrupt it, and is there as it lets it come. */
		sigset_t one, before;
		sigemptyset(&one);
		sigaddset(&one, SIGTERM);
		set(SIGTERM, count, 0);
		sigprocmask(SIG_BLOCK, &one, &before);
		if (write(1, "ready\n", 6) != 6) return 2;
		const double start = now();
		while (now() - start < 1) { }
		if (g_count) return 7;
		sigprocmask(SIG_SETMASK, &before, 0);
		return g_count == 1 ? 5 : 6;
	}
	if (!strcmp(what, "--request-calling")) {
		/* Between calls, in them, and in the library above its calls: each comes once. */
		set(SIGALRM, count, 0);
		const struct itimerval often = { { 0, 2000 }, { 0, 2000 } }, none = { { 0, 0 }, { 0, 0 } };
		if (write(1, "ready\n", 6) != 6) return 2;
		setitimer(ITIMER_REAL, &often, 0);
		const double start = now();
		unsigned long long sum = 0;
		while (now() - start < 1.5) {
			char text[64];
			char* const some = malloc(1 + sum % 4096);
			if (!some) return 3;
			some[0] = (char)sum;
			snprintf(text, sizeof text, "%d %.6f %p", g_count, (double)sum / 3, (void*)some);
			for (char* p = text; *p; p++) sum += (unsigned char)*p;
			free(some);
			getppid();
		}
		setitimer(ITIMER_REAL, &none, 0);
		return g_count >= 100 ? 5 : 6;
	}
	if (!strcmp(what, "--request-in-memory")) {
		set(SIGALRM, count, 0);
		const struct itimerval often = { { 0, 1000 }, { 0, 1000 } }, none = { { 0, 0 }, { 0, 0 } };
		if (write(1, "ready\n", 6) != 6) return 2;
		setitimer(ITIMER_REAL, &often, 0);
		const double start = now();
		unsigned long lost = 0;
		for (unsigned long from = 0; g_count < 300 && now() - start < 10; from += 20000) lost += kept_in_memory(from);
		setitimer(ITIMER_REAL, &none, 0);
		return lost ? 8 : g_count >= 300 ? 5 : 6;
	}
	if (!strcmp(what, "--alarm-computing")) {
		if (write(1, "ready\n", 6) != 6) return 2;
		alarm(1);
		for (volatile unsigned long long i = 0; i < 20000000000ull; i++) { }
		return 9;
	}
	if (!strcmp(what, "--alarm-reading")) {
		int ends[2];
		if (write(1, "ready\n", 6) != 6 || pipe(ends)) return 2;
		alarm(1);
		char byte;
		return read(ends[0], &byte, 1) == 0 ? 8 : 9;
	}
	if (!strcmp(what, "--pipe")) {
		signal(SIGPIPE, SIG_DFL);
		int ends[2];
		if (pipe(ends)) return 2;
		close(ends[0]);
		if (write(ends[1], "x", 1) < 0) return 3;
		return 4;
	}
	return -1;
}

/* Starts a copy in `what', sends it `name' once it says it is ready, and gives its status; -2
 * where this program cannot start a copy of itself. */
static int ended(const char* self, const char* what, const char* name)
{
	int out[2];
	if (pipe(out)) return -1;
	posix_spawn_file_actions_t actions;
	posix_spawn_file_actions_init(&actions);
	posix_spawn_file_actions_adddup2(&actions, out[1], 1);
	char* argv[] = { (char*)self, (char*)what, 0 };
	pid_t child = -1;
	const int e = posix_spawn(&child, self, &actions, 0, argv, environ);
	posix_spawn_file_actions_destroy(&actions);
	close(out[1]);
	if (e) { close(out[0]); return -2; }
	char said[8];
	if (name && read(out[0], said, sizeof said) > 0) {
		char command[64];
		snprintf(command, sizeof command, "kill -%s %d", name, (int)child);
		if (g_shell) reap(later(100, command));
		else {
			pause_ms(100);
			if (kill(child, strcmp(name, "HUP") ? SIGTERM : SIGHUP)) { printf("FAIL: kill: %s\n", strerror(errno)); failures++; }
		}
	}
	int status = -1;
	if (waitpid(child, &status, 0) != child) status = -1;
	close(out[0]);
	return status;
}

static void endings(const char* self)
{
	int s = ended(self, "--default", "TERM");
	if (s == -2) {
		printf("skip: this program cannot start a copy of itself\n");
		return;
	}
	check(WIFSIGNALED(s) ? WTERMSIG(s) == SIGTERM : OURS && WEXITSTATUS(s) == 128 + SIGTERM,
	      "a request nothing handles ends a program that computes, as it would have");
	/* What ended a program is a signal there is, whatever number its system has for that. */
	s = ended(self, "--fault", 0);
	check(WIFSIGNALED(s) && (WTERMSIG(s) == SIGSEGV || WTERMSIG(s) == SIGBUS), "one that reaches for memory it does not have ends on SIGSEGV");
	if (!(WIFSIGNALED(s) && WTERMSIG(s) == SIGSEGV)) printf("(its status is %#x)\n", s);
	const pid_t held = later(5000, "true");
	kill(held, SIGKILL);
	s = -1;
	waitpid(held, &s, 0);
	check(WIFSIGNALED(s) && (WTERMSIG(s) == SIGKILL || (OURS && WTERMSIG(s) == SIGTERM)), "and one that is ended by its starter on the signal that was sent");
	if (!(WIFSIGNALED(s) && WTERMSIG(s) == SIGKILL)) printf("(its status is %#x)\n", s);
	s = ended(self, "--ignored", "TERM");
	check(WIFEXITED(s) && WEXITSTATUS(s) == 7, "one that is ignored ends nothing");
	s = ended(self, "--hangup-only", "HUP");
	check(WIFEXITED(s) && WEXITSTATUS(s) == 5, "a handler for SIGHUP alone is the one that runs");
	s = ended(self, "--request-computing", "TERM");
	check(WIFEXITED(s) && WEXITSTATUS(s) == (interrupts() ? 5 : 9), "a handler runs in a program that computes and makes no call");
	if (interrupts()) {
		s = ended(self, "--request-leaves", 0);
		check(WIFEXITED(s) && WEXITSTATUS(s) == 5, "and may leave by siglongjmp, twenty times over");
	}
	s = ended(self, "--request-blocked", "TERM");
	check(WIFEXITED(s) && WEXITSTATUS(s) == 5, "one that is held back interrupts nothing, and comes as it is let");
	s = ended(self, "--request-calling", 0);
	check(WIFEXITED(s) && WEXITSTATUS(s) == 5, "a program that calls and allocates is interrupted hundreds of times and goes on");
	s = ended(self, "--request-in-memory", 0);
	check(WIFEXITED(s) && WEXITSTATUS(s) == 5, "what a function that calls none keeps in memory is there after it was interrupted");
	s = ended(self, "--pipe", 0);
	check(WIFSIGNALED(s) ? WTERMSIG(s) == SIGPIPE : WEXITSTATUS(s) == 128 + SIGPIPE,
	      "with SIGPIPE at its default a write nobody reads ends the program");
}

/* --- the alarm -------------------------------------------------------------- */

/* The calls a program makes all the time, and how often the clock was read for them. */
static void clock_untouched(const char* what)
{
#ifdef COUNTS_CLOCK
	int ends[2];
	if (pipe(ends)) { check(0, "a pipe"); return; }
	struct stat s;
	char byte = 'x';
	int ok = 1;
	const long before = g_clock_reads;
	for (int i = 0; i < 1000; i++)
		ok = ok && write(ends[1], &byte, 1) == 1 && read(ends[0], &byte, 1) == 1 && fstat(ends[0], &s) == 0;
	const long reads = g_clock_reads - before;
	close(ends[0]);
	close(ends[1]);
	check(ok && reads == 0, what);
#else
	(void)what;
#endif
}

static double elapsed_since(double start) { return now() - start; }

static void alarms(const char* self)
{
	check(alarm(0) == 0, "no alarm is set at the start");

	int ends[2];
	if (pipe(ends)) { check(0, "a pipe"); return; }
	set(SIGALRM, count, 0);
	g_count = 0;
	double start = now();
	alarm(1);
	char byte;
	errno = 0;
	check(read(ends[0], &byte, 1) == -1 && errno == EINTR && g_count == 1 && g_signal == SIGALRM
	      && elapsed_since(start) > 0.9 && elapsed_since(start) < 3, "alarm(1) ends a blocked read with EINTR");
	close(ends[0]);
	close(ends[1]);

	const struct timespec three = { 3, 0 };
	struct timespec left = { 0, 0 };
	g_count = 0;
	alarm(1);
	errno = 0;
	check(nanosleep(&three, &left) == -1 && errno == EINTR && g_count == 1
	      && left.tv_sec >= 1 && left.tv_sec <= 2, "and a sleep, which says what was left");

	g_count = 0;
	alarm(5);
	check(alarm(9) == 5, "alarm answers what was left of the one before");
	pause_ms(1100);
	const unsigned rest = alarm(0);
	check(rest >= 7 && rest <= 8 && alarm(0) == 0 && g_count == 0, "and alarm(0) what was left, and sets none");

	struct itimerval every = { { 0, 200000 }, { 0, 200000 } }, seen = { { 0, 0 }, { 0, 0 } };
	g_count = 0;
	check(setitimer(ITIMER_REAL, &every, 0) == 0 && getitimer(ITIMER_REAL, &seen) == 0
	      && seen.it_interval.tv_usec == 200000 && seen.it_value.tv_sec == 0 && seen.it_value.tv_usec <= 200000
	      && seen.it_value.tv_usec > 0, "an interval timer is set and read back");
	start = now();
	while (elapsed_since(start) < 1.1) {
		const struct timespec t = { 0, 500000000 };
		nanosleep(&t, 0);
	}
	const int fired = g_count;
	struct itimerval none = { { 0, 0 }, { 0, 0 } };
	check(setitimer(ITIMER_REAL, &none, &seen) == 0 && seen.it_interval.tv_usec == 200000,
	      "and stopped, answering what it was");
	check(fired >= 3 && fired <= 6, "it fired at least three times in a second, at 200 ms");
	g_count = 0;
	pause_ms(400);
	check(g_count == 0, "and not after it was stopped");

	/* A copy has none. */
	{
		alarm(30);
		const pid_t copy = fork();
		if (copy == 0) _exit(alarm(0) == 0 ? 0 : 1);
		int status = -1;
		if (copy > 0) waitpid(copy, &status, 0);
		check((copy > 0 ? WIFEXITED(status) && WEXITSTATUS(status) == 0 : OURS && errno == ENOSYS) && alarm(0) > 0,
		      "a copy of the program has no alarm, and the program keeps its own");
	}

	errno = 0;
	if (OURS) check(set(SIGVTALRM, count, 0) == -1 && errno == ENOSYS && set(SIGPROF, count, 0) == -1
	                && signal(SIGPROF, SIG_IGN) != SIG_ERR && raise(SIGPROF) == 0,
	                "no handler for SIGVTALRM or SIGPROF, which no timer raises; they may be ignored");
	errno = 0;
	if (OURS) check(setitimer(ITIMER_VIRTUAL, &every, 0) == -1 && errno == ENOSYS
	                && setitimer(ITIMER_PROF, &every, 0) == -1 && errno == ENOSYS,
	                "and there is no ITIMER_VIRTUAL or ITIMER_PROF");
	set(SIGALRM, SIG_DFL, 0);

	const char* modes[2] = { "--alarm-computing", "--alarm-reading" };
	for (int i = 0; i < 2; i++) {
		const int s = ended(self, modes[i], 0);
		if (s == -2) break;
		check(OURS ? WIFEXITED(s) && WEXITSTATUS(s) == 128 + SIGALRM : WIFSIGNALED(s) && WTERMSIG(s) == SIGALRM,
		      i ? "an alarm nothing handles ends a program that waits"
		        : "and one that computes and calls nothing");
	}
}

/* --- the other answers ----------------------------------------------------- */

static void modes(void)
{
	umask(0777);
	const mode_t was = umask(022);
	if (OURS) check(was == 022 && umask(0) == 022, "the mask is 022, and another is not held");
	else check(was == 0777, "umask answers the mask");

	const char* name = "signals-executable";
	unlink(name);
	const int fd = open(name, O_WRONLY | O_CREAT, 0644);
	check(fd >= 0, "a file");
	close(fd);
	struct stat s;
	umask(0);
	errno = 0;
	const int executable = stat(name, &s) == 0 && chmod(name, s.st_mode | 0111) == 0 && stat(name, &s) == 0 && (s.st_mode & 0111);
	check(executable || (OURS && errno == ENOSYS),
	      "adding execute to what stat reports makes it executable (chmod +x), or ENOSYS where a file has no such bit");
	unlink(name);
}

static void memory(void)
{
	errno = 0;
	void* p = mmap(0, 65536, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
	if (OURS) check(p == MAP_FAILED && errno == EACCES, "no anonymous memory that runs: EACCES");
	void* q = mmap(0, 65536, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
	check(q != MAP_FAILED, "anonymous memory that is read and written");
	errno = 0;
	if (OURS) check(mprotect(q, 65536, PROT_READ | PROT_EXEC) == -1 && errno == EACCES,
	                "and it cannot be made to run");
	errno = 0;
	if (OURS) check(mprotect(q, 4096, PROT_NONE) == -1 && errno == ENOSYS, "a guard page is not claimed");
	munmap(q, 65536);
	unsigned char* const m = mmap(0, 65536, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
	check(m != MAP_FAILED && mprotect(m, 65536, PROT_READ | PROT_WRITE) == 0 && m[7] == 0 && (m[7] = 5) == 5,
	      "memory that was reserved is opened");
	munmap(m, 65536);
}

static volatile sig_atomic_t g_forked;
static void prepare(void) { g_forked |= 1; }
static void parent(void) { g_forked |= 2; }
static void child_side(void) { g_forked |= 4; }

static void starting(void)
{
	static const struct { short flags; const char* what; } attributes[] = {
		{ POSIX_SPAWN_USEVFORK, "posix_spawn accepts POSIX_SPAWN_USEVFORK" },
		{ POSIX_SPAWN_SETSIGMASK, "and SETSIGMASK" },
		{ POSIX_SPAWN_SETSIGDEF, "and SETSIGDEF" },
		{ POSIX_SPAWN_RESETIDS, "and RESETIDS" },
		{ POSIX_SPAWN_SETPGROUP, "and SETPGROUP for a group of its own" },
	};
	for (unsigned i = 0; i < sizeof attributes / sizeof attributes[0]; i++) {
		posix_spawnattr_t a;
		sigset_t empty;
		sigemptyset(&empty);
		posix_spawnattr_init(&a);
		posix_spawnattr_setflags(&a, attributes[i].flags);
		posix_spawnattr_setsigmask(&a, &empty);
		posix_spawnattr_setsigdefault(&a, &empty);
		posix_spawnattr_setpgroup(&a, 0);
		char* argv[] = { (char*)"sh", (char*)"-c", (char*)"exit 6", 0 };
		char* alone[] = { (char*)g_self, (char*)"--after=0,6", 0 };
		pid_t c = -1;
		int status = 0;
		const int e = posix_spawn(&c, g_shell ? "/bin/sh" : g_self, 0, &a, g_shell ? argv : alone, environ);
		if (!e) waitpid(c, &status, 0);
		check(!e && WIFEXITED(status) && WEXITSTATUS(status) == 6, attributes[i].what);
		posix_spawnattr_destroy(&a);
	}

	check(pthread_atfork(prepare, parent, child_side) == 0, "pthread_atfork registers");
	g_forked = 0;
	const pid_t copy = fork();
	if (copy == 0) _exit(g_forked == 5 ? 0 : 1);
	int status = 0;
	if (copy > 0) {
		waitpid(copy, &status, 0);
		check(g_forked == 3 && WIFEXITED(status) && WEXITSTATUS(status) == 0, "and its functions run at a fork");
		g_forked = 0;
	} else {
		check(OURS && errno == ENOSYS, "there is no fork here (ENOSYS)");
	}

	/* A copy has taken no request over: one ends it, whatever the program did with its own, and however
	 * early it comes. In an image this is so since okrun 0.10.11 (openkal-linux 0.28.19). */
	set(SIGTERM, SIG_DFL, 0);
	int ended_so = 0;
	for (int i = 0; i < 40; i++) {
		const pid_t one = fork();
		if (one == 0) {
			if (i % 2) for (const double until = now() + 5; now() < until;) { }
			sleep(5);
			_exit(3);
		}
		if (one < 0) break;
		if (i % 4 > 1) pause_ms(5);
		kill(one, SIGTERM);
		if (waitpid(one, &status, 0) == one
		    && (WIFSIGNALED(status) ? WTERMSIG(status) == SIGTERM : WEXITSTATUS(status) == 128 + SIGTERM)) ended_so++;
		else break;
	}
	check(copy < 0 || ended_so == 40, "a request ends a copy of the program, at once or later");

	/* A copy starts with nothing pending and its own requests. */
	set(SIGTERM, count, 0);
	g_count = 0;
	const pid_t second = g_shell ? fork() : -1;    /* who would send it one is a shell */
	if (second == 0) {
		g_count = 0;
		reap(request("TERM", 100));
		pause_ms(100);
		_exit(g_count == 1 ? 0 : 1);
	}
	if (second > 0) {
		waitpid(second, &status, 0);
		check(WIFEXITED(status) && WEXITSTATUS(status) == 0 && g_count == 0, "a request to a copy is the copy's");
	}

	/* `execve' waits for the program it became, and passes a request on to it. */
	signal(SIGTERM, SIG_DFL);
	const pid_t third = g_shell ? fork() : -1;
	if (third == 0) {
		set(SIGTERM, count, 0);
		execl("/bin/sh", "sh", "-c", "exec sleep 5", (char*)0);
		_exit(9);
	}
	if (third > 0) {
		pause_ms(200);
		char command[64];
		snprintf(command, sizeof command, "kill -TERM %d", (int)third);
		const double start = now();
		reap(later(0, command));
		waitpid(third, &status, 0);
		check(now() - start < 3 && (WIFSIGNALED(status) ? WTERMSIG(status) == SIGTERM : WEXITSTATUS(status) == 128 + SIGTERM),
		      "a request to the image that waits after execve reaches the program it became");
	}
}

int main(int argc, char** argv)
{
	if (argc > 1) {
		const int r = mode(argv[1]);
		if (r >= 0) return r;
	}
	if (mtp_begin("signals")) return 0;
	setbuf(stdout, NULL);
	printf("-- openkal-musl signals --\n");
	g_self = argv[0];
	g_shell = !getenv("SIGNALS_WITHOUT_A_SHELL") && access("/bin/sh", X_OK) == 0;

	/* Before anything is installed: a copy starts with nothing taken over. */
	clock_untouched("a program with no alarm and no handler reads no clock at its calls");
	set(SIGUSR1, count, 0);
	clock_untouched("nor one with a handler");
	modes();
	memory();
	itself();
	children();
	alarms(argv[0]);
	clock_untouched("nor one whose alarm is over");
	endings(argv[0]);
	if (g_shell) requests();
	else printf("skip: there is no shell here to send this program a request\n");
	starting();

	printf("-- failures: %d --\n", failures);
	return failures ? 1 : 0;
}
