/* WHAT RUNS WHEN THE PROGRAM ENDS, AND WHAT RUNS WHEN AN IMAGE OF IT DOES (0.32.0),
 * in place of musl's src/exit/{atexit,at_quick_exit}.c and src/thread/pthread_atfork.c.
 *
 * musl keeps the functions without whose they are, and its `__cxa_finalize' does
 * nothing: a static program has one image, which ends with it. An ok image may be
 * closed while the program goes on, and what it registered then names code that is
 * gone: a plugin with a static object, closed, ended the program at its end.
 *
 * Each is kept with the image it was registered for. Where an image ends, what it gave
 * `atexit' runs, and what it gave `at_quick_exit' and `pthread_atfork' is forgotten. The
 * names a program calls register for no image, and the function says which it is of; an
 * image that shares this library registers with its own (libokrt, src/image.c). The last
 * registered is the first to run; a function may register another while they run, which
 * then is the last. */
#include "okm.h"

#include <stdint.h>
#include <stdlib.h>
#include "libc.h"
#include "lock.h"
#include "fork_impl.h"
#if OKM_IMAGE
#include <oki.h>
#include "pthread_impl.h"
extern __typeof(oki_containing) oki_containing __attribute__((__weak__));
hidden void __okm_image_storage_end(const void*);   /* image/okm_thread_local.c */
#endif
hidden void __okm_fork_handlers_end(void*);         /* okm_atfork.c */

struct registered {
	struct registered* before;
	void (*run)(void*);
	void* arg;
	void* image;
};

/* At least 32 can be registered without the allocator. */
static struct registered  g_own[32];
static struct registered* g_free;
static int                g_given;
static struct registered* g_last;          /* for the program's end */
static struct registered* g_last_quick;    /* and for a quick one */

/* One lock for both, which a duplication takes once (musl, src/process/fork.c). */
static volatile int lock[1];
volatile int* const __atexit_lockptr = lock;
volatile int* const __at_quick_exit_lockptr = 0;

static struct registered* take(void)
{
	struct registered* r = g_free;
	if (r) { g_free = r->before; return r; }
	if (g_given < (int)(sizeof g_own / sizeof *g_own)) return &g_own[g_given++];
	return __libc_malloc(sizeof *r);
}

static void give(struct registered* r)
{
	if (r < g_own || r >= g_own + sizeof g_own / sizeof *g_own) { __libc_free(r); return; }
	r->before = g_free;
	g_free = r;
}

static void call(void* p) { ((void (*)(void))(uintptr_t)p)(); }

static int is_of(const struct registered* r, void* image)
{
	if (!image) return 1;
	if (r->image) return r->image == image;
#if OKM_IMAGE
	if (r->run == call && oki_containing) return oki_containing(r->arg) == oki_containing(image);
#endif
	return 0;
}

/* The last of a list that is of the image (null: any), taken out of it. */
static struct registered taken(struct registered** last, void* image)
{
	LOCK(lock);
	struct registered** at = last;
	while (*at && !is_of(*at, image)) at = &(*at)->before;
	struct registered* const r = *at;
	const struct registered it = r ? *r : (struct registered){ 0 };
	if (r) { *at = r->before; give(r); }
	UNLOCK(lock);
	return it;
}

static void run_those_of(struct registered** last, void* image)
{
	for (struct registered r; (r = taken(last, image)).run; ) r.run(r.arg);
}

static int registered(struct registered** last, void (*run)(void*), void* arg, void* image)
{
	if (!run) return -1;
	LOCK(lock);
	struct registered* const r = take();
	if (r) {
		*r = (struct registered){ *last, run, arg, image };
		*last = r;
	}
	UNLOCK(lock);
	return r ? 0 : -1;
}

void __funcs_on_exit(void)       { run_those_of(&g_last, 0); }
void __funcs_on_quick_exit(void) { run_those_of(&g_last_quick, 0); }

/* What an image says as it ends, of itself; and, by the convention of the name, null
 * for every one. */
void __cxa_finalize(void* image)
{
	run_those_of(&g_last, image);
	if (!image) return;
	while (taken(&g_last_quick, image).run) {}
	__okm_fork_handlers_end(image);
#if OKM_IMAGE
	__okm_image_storage_end(image);
#endif
}

int __cxa_atexit(void (*run)(void*), void* arg, void* image)
{
	OKM_USES(functions);
	return registered(&g_last, run, arg, image);
}

int __cxa_at_quick_exit(void (*run)(void*), void* image) { return registered(&g_last_quick, run, 0, image); }

/* A library of its own leaves these to each image that uses it (libokrt, src/image.c). */
#if !OKM_EXPORTED
int atexit(void (*run)(void))        { return __cxa_atexit(call, (void*)(uintptr_t)run, 0); }
int at_quick_exit(void (*run)(void)) { return registered(&g_last_quick, call, (void*)(uintptr_t)run, 0); }
#endif
