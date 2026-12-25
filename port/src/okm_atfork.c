/* THE FUNCTIONS A DUPLICATION CALLS (pthread_atfork), in place of musl's
 * src/thread/pthread_atfork.c (0.32.0): each is kept with the image it was registered
 * for, and forgotten where that image ends (okm_atexit.c). musl keeps them for as long
 * as the program runs, and a plugin that had registered some and was closed ended the
 * program at its next `fork'.
 *
 * The order is musl's and the standard's: before the copy the last registered is the
 * first to run, and after it, in both, the first is. */
#include "okm.h"

#include <errno.h>
#include <pthread.h>
#include <stdlib.h>
#include "libc.h"
#include "lock.h"
#if OKM_IMAGE
#include <oki.h>
extern __typeof(oki_containing) oki_containing __attribute__((__weak__));
#endif

struct handlers {
	void (*prepare)(void);
	void (*parent)(void);
	void (*child)(void);
	void *image;
	struct handlers *before, *after;
};

static struct handlers *g_last, *g_first;
static volatile int lock[1];

static void call(void (*handler)(void)) { if (handler) handler(); }

/* Before the copy, and after it in the program and in the copy: the lock is held from
 * the one to the other, so that the same ones run. */
void __fork_handler(int who)
{
	if (who < 0) {
		LOCK(lock);
		for (struct handlers *h = g_last; h; h = h->before) call(h->prepare);
		return;
	}
	for (struct handlers *h = g_first; h; h = h->after) call(who ? h->child : h->parent);
	UNLOCK(lock);
}

int __register_atfork(void (*prepare)(void), void (*parent)(void), void (*child)(void), void *image)
{
	struct handlers *const h = __libc_malloc(sizeof *h);
	if (!h) return ENOMEM;
	LOCK(lock);
	*h = (struct handlers){ prepare, parent, child, image, g_last, 0 };
	*(g_last ? &g_last->after : &g_first) = h;
	g_last = h;
	UNLOCK(lock);
	return 0;
}

#if !OKM_EXPORTED   /* as `atexit' (okm_atexit.c) */
int pthread_atfork(void (*prepare)(void), void (*parent)(void), void (*child)(void))
{
	return __register_atfork(prepare, parent, child, 0);
}
#endif

static int is_of(const struct handlers *h, void *image)
{
	if (h->image) return h->image == image;
#if OKM_IMAGE
	if (oki_containing) {
		void (*const any)(void) = h->prepare ? h->prepare : h->parent ? h->parent : h->child;
		return any && oki_containing((void *)any) == oki_containing(image);
	}
#endif
	return 0;
}

hidden void __okm_fork_handlers_end(void *image)
{
	LOCK(lock);
	for (struct handlers *h = g_first, *next; h; h = next) {
		next = h->after;
		if (!is_of(h, image)) continue;
		*(h->before ? &h->before->after : &g_first) = h->after;
		*(h->after ? &h->after->before : &g_last) = h->before;
		__libc_free(h);
	}
	UNLOCK(lock);
}
