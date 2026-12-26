/* WHAT RUNS WHEN A PROGRAM ENDS, IN WHICH ORDER, AND THAT IT ENDS (0.32.1).
 *
 *     image-ends return|exit|elsewhere|busy|quick|at-once
 *
 * A thread is alive all the time and waits: with one, this library takes its locks, and what is locked twice at the
 * end stands still. `busy': four more allocate and write as long as the program lasts, so memory that is given back
 * beneath them is a fault. Nothing here is flushed: every line that is seen was handed on by the end itself. */
#include <pthread.h>
#include <semaphore.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static sem_t never, there;

static void* waits(void* unused)
{
	(void)unused;
	sem_post(&there);
	sem_wait(&never);
	return 0;
}

static void* ends_it(void* status) { exit(*(int*)status); }

static void* allocates(void* begun)
{
	char* kept[64] = { 0 };
	for (unsigned i = 0;; i++) {
		char** const at = &kept[i % 64];
		const size_t size = 100 + i % 5000;
		free(*at);
		if ((*at = malloc(size))) memset(*at, (int)i, size);
		if (i == 1000) sem_post(begun);
	}
	return 0;
}

/* The streams serve what runs at the end as they serve the program: one more file is opened and closed, which
 * takes the lock of the list of them. */
static void says(const char* what)
{
	FILE* const other = fopen("image-ends.tmp", "w");
	if (!other) { perror("image-ends.tmp"); _exit(9); }
	fputs(what, other);
	fclose(other);
	remove("image-ends.tmp");
	printf("%s\n", what);
}

/* What a C++ run-time asks of this library for a thread-local object with a destructor. */
int __cxa_thread_atexit_impl(void (*)(void*), void*, void*);
extern char __dso_handle;
static void an_object_of(void* thread) { says(thread); }

static void registered(void)       { says("registered"); }
static void registered_quick(void) { says("registered for a quick end"); fflush(stdout); }
__attribute__((__destructor__)) static void finaliser(void) { says("finaliser"); }

int main(int argc, char** argv)
{
	const char* const how = argc > 1 ? argv[1] : "return";
	pthread_t one, other;
	int status = 4;

	sem_init(&never, 0, 0);
	sem_init(&there, 0, 0);
	if (atexit(registered) || at_quick_exit(registered_quick) || pthread_create(&one, 0, waits, 0)) return 9;
	sem_wait(&there);

	__cxa_thread_atexit_impl(an_object_of, "an object of the first thread", &__dso_handle);
	if (!strcmp(how, "busy"))
		for (int i = 0; i < 4; i++) { if (pthread_create(&other, 0, allocates, &there)) return 9; sem_wait(&there); }
	printf("main\n");
	if (!strcmp(how, "return") || !strcmp(how, "busy")) return 3;
	if (!strcmp(how, "exit")) exit(3);
	if (!strcmp(how, "elsewhere")) {      /* by a thread, while the first waits for it */
		if (pthread_create(&other, 0, ends_it, &status)) return 9;
		pthread_join(other, 0);
	}
	fflush(stdout);
	if (!strcmp(how, "quick")) quick_exit(5);
	_exit(6);
}
