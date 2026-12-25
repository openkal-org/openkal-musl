/* AN IMAGE STAYS WHILE A THREAD OF ITS CODE RUNS, OR AN OBJECT OF ITS TYPE IS THERE
 * (openkal-image, docs/images.md): the run-time says so for both, `pthread_create' for
 * the function a thread begins in and `__cxa_thread_atexit_impl' for a thread-local
 * object. A loader of before never lets an image go that something may still use, for it
 * has none of these names. */
#include <oki.h>
#include "pthread_impl.h"

extern __typeof(oki_containing) oki_containing __attribute__((__weak__));
extern __typeof(oki_hold)       oki_hold       __attribute__((__weak__));
extern __typeof(oki_close)      oki_close      __attribute__((__weak__));

void *__okm_hold_code(void *code)
{
	if (!oki_containing || !oki_hold || !oki_close) return 0;
	struct oki_image *const image = oki_containing(code);
	if (image) oki_hold(image);
	return image;
}

void __okm_let_go(void *image) { if (image) oki_close(image); }
