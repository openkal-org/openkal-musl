/* WHAT RUNS WHEN THE PROGRAM ENDS, AND WHAT RUNS WHEN AN IMAGE OF IT DOES (0.32.0),
 * in place of musl's src/exit/atexit.c.
 *
 * musl keeps the functions without whose they are, and its `__cxa_finalize' does
 * nothing: a static program has one image, which ends with it. An ok image may be
 * closed while the program goes on, and what it registered then names code that is
 * gone: a plugin with a static object, closed, ended the program at its end.
 *
 * Each is kept with the image it was registered for. `atexit' registers for none, and
 * its function says which image it is of. The last registered is the first to run; a
 * function may register another while they run, which then is the last. */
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
#endif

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
static struct registered* g_last;

static volatile int lock[1];
volatile int* const __atexit_lockptr = lock;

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

static void run_those_of(void* image)
{
	for (;;) {
		LOCK(lock);
		struct registered** at = &g_last;
		while (*at && !is_of(*at, image)) at = &(*at)->before;
		struct registered* const r = *at;
		const struct registered now = r ? *r : (struct registered){ 0 };
		if (r) { *at = r->before; give(r); }
		UNLOCK(lock);
		if (!r) return;
		now.run(now.arg);
	}
}

void __funcs_on_exit(void) { run_those_of(0); }

/* What an image says as it ends (port/src/image/okm_image_end.c), of itself; and, by
 * the convention of the name, null for every one. */
void __cxa_finalize(void* image)
{
	run_those_of(image);
#if OKM_IMAGE
	if (image) __okm_image_storage_end(image);
#endif
}

int __cxa_atexit(void (*run)(void*), void* arg, void* image)
{
	OKM_USES(functions);
	LOCK(lock);
	struct registered* const r = take();
	if (r) {
		*r = (struct registered){ g_last, run, arg, image };
		g_last = r;
	}
	UNLOCK(lock);
	return r ? 0 : -1;
}

int atexit(void (*run)(void)) { return __cxa_atexit(call, (void*)(uintptr_t)run, 0); }
