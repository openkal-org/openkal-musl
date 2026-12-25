/* The library: written as one for any system is, over its C library. What it uses of
 * it are the things a thread, a directory, a set of variables or the end of a program
 * matters to. */
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define EXPORT __attribute__((visibility("default")))

/* What a thread that calls has here: a variable of its own, and memory under a key,
 * which its end releases and counts. */
static _Thread_local int t_calls;
static pthread_once_t g_once = PTHREAD_ONCE_INIT;
static pthread_key_t  g_key;
static int            g_ended;
static void thread_ends(void* kept) { free(kept); __atomic_add_fetch(&g_ended, 1, __ATOMIC_ACQ_REL); }
static void begins(void) { pthread_key_create(&g_key, thread_ends); }

/* The words of a text, counted in a copy of it; -1 where the thread's own state is not. */
EXPORT int words_count(const char* text)
{
	pthread_once(&g_once, begins);
	if (!pthread_getspecific(g_key)) pthread_setspecific(g_key, strdup("a thread's own"));
	char *copy = strdup(text), *rest = 0;
	if (!copy || !pthread_getspecific(g_key)) return -1;
	int n = 0;
	for (char* w = strtok_r(copy, " ", &rest); w; w = strtok_r(0, " ", &rest)) n++;
	errno = n;
	free(copy);
	const int before = t_calls++;
	return errno == n && t_calls == before + 1 ? n : -1;
}
EXPORT int words_calls(void) { return t_calls; }
EXPORT int words_ended(void) { return __atomic_load_n(&g_ended, __ATOMIC_ACQUIRE); }

/* Threads of the library's own, each of which counts. */
static void* counts(void* text) { return (void*)(long)words_count(text); }
EXPORT int words_on_threads(const char* text, int threads)
{
	pthread_t t[64];
	int sum = 0;
	if (threads > 64) return -1;
	for (int i = 0; i < threads; i++) if (pthread_create(&t[i], 0, counts, (void*)text)) return -1;
	for (int i = 0; i < threads; i++) {
		void* n;
		if (pthread_join(t[i], &n)) return -1;
		sum += (int)(long)n;
	}
	return sum;
}

/* A detached thread, which runs on after the call: it says at the end what it counted. */
static int* g_done;
static void* lingers(void* text)
{
	nanosleep(&(struct timespec){ 0, 2000000 }, 0);
	const int n = words_count(text);
	__atomic_store_n(g_done, n, __ATOMIC_RELEASE);
	return 0;
}
EXPORT int words_linger(const char* text, int* done)
{
	pthread_t t;
	g_done = done;
	return pthread_create(&t, 0, lingers, (void*)text) || pthread_detach(t) ? -1 : 0;
}

/* A file beneath the directory the program works in; its size, or the error. */
EXPORT long words_size(const char* name)
{
	FILE* f = fopen(name, "r");
	if (!f) return -errno;
	const long n = fseek(f, 0, SEEK_END) ? -errno : ftell(f);
	fclose(f);
	return n;
}
EXPORT int words_where(char* out, size_t cap) { return getcwd(out, cap) ? 0 : -errno; }
EXPORT int words_goes(const char* to) { return chdir(to) ? -errno : 0; }

/* A variable of the program's, as it was when the image was opened. */
EXPORT int words_variable(const char* name, char* out, size_t cap)
{
	const char* v = getenv(name);
	if (!v) return -1;
	snprintf(out, cap, "%s", v);
	return (int)strlen(v);
}

/* A pipe nobody reads: the error of writing to it. */
EXPORT int words_unread(void)
{
	int p[2];
	if (pipe(p)) return -errno;
	close(p[0]);
	const int r = write(p[1], "x", 1) < 0 ? -errno : 1;
	close(p[1]);
	return r;
}

/* The end: a stream that holds what was written, what is registered, and what runs as
 * the image goes. */
static int g_tells;
static void registered(void) { puts("what the library registered runs"); }
EXPORT int  words_tells(void) { g_tells = 1; return atexit(registered); }
EXPORT void words_say(const char* s) { fputs(s, stdout); }
EXPORT void words_exit(int status) { exit(status); }
__attribute__((destructor)) static void goes(void) { if (g_tells) puts("the library ends"); }

/* What a use of it takes: memory of several sizes, kept until the image goes. */
EXPORT int words_keeps(void)
{
	static void* kept[256];
	for (int i = 0; i < 256; i++) {
		if (kept[i]) return -1;
		if (!(kept[i] = malloc(64u << (i % 10)))) return -2;
		memset(kept[i], i, 64u << (i % 10));
	}
	const int here = words_count("four words are here"), there = words_on_threads("two more", 4);
	return here < 0 || there < 0 ? -3 : here + there;
}
