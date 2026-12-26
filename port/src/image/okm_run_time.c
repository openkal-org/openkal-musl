/* THE RUN-TIME, AS THE LOADER SEES IT AND A PROGRAM'S ENTRY DOES (0.32.0).
 *
 *   __okm_image_starts   the first initialiser of the image this library is in;
 *   okrt_main            enters a program: `ok_main' of its image calls it (okm_entry.c);
 *   exit                 asks the loader for the end of the program (openkal-image,
 *                        oki.h, `oki_exit'), which is not always this library's to make:
 *                        a program of the system that uses an image has its own;
 *   __okm_image_ends     the last finaliser of the image this library is in.
 *
 * What it cannot see it asks to be told: a thread of such a program ends, and the
 * program does. It asks as it starts, for what it keeps of threads and of the end, and
 * a program asks as it is entered: one that begins from a snapshot has another loader
 * than the one that was asked as the initialisers ran. Until 0.32.1 nobody told such a
 * program, which is every start but the first: its library took itself for one that is
 * closed while the program goes on, did not destroy the objects of the first thread, and
 * gave its memory back beneath the threads that were alive.
 *
 * UNDER A LOADER OF BEFORE there is no `oki_exit' and nobody tells: `main' returns, what
 * was registered runs here, and the loader then runs the finalisers, of which ours is
 * the last and hands on what was written. `exit' ends the process itself, without them.
 *
 * WHAT WAS WRITTEN IS HANDED ON ONCE. The streams stay locked behind it, for nothing
 * writes after the end. It was done before `ok_main' returned as well, until 0.32.1, and
 * the finaliser then waited for a lock of its own: a program with another thread alive
 * (locks are taken where there is one) stood still at its end under every such loader. */
#include "../okm.h"

#include <stdlib.h>
#include <oki.h>
#include "pthread_impl.h"

void   __okm_libc_init(void);
char** __okm_argv(void);
int    __okm_argc(void);
extern char** __environ;

extern __typeof(oki_exit)   oki_exit   __attribute__((__weak__));
extern __typeof(oki_at_end) oki_at_end __attribute__((__weak__));    /* required of the loader in okm_requires.c */

hidden volatile int __okm_ending;

/* Called again where what runs then calls `exit': it goes on where it was. */
static void program_ends(void)
{
	__okm_ending = 1;
	__okm_tell(OKM_ENDS);
}

hidden void __okm_ask_to_be_told(void)
{
	static const struct oki_ends ends = { sizeof ends, __okm_adopted_end, program_ends };
	if (oki_at_end) oki_at_end(&ends);
}

/* No stack guard: the value one compares is drawn in here. */
hidden __attribute__((__no_stack_protector__)) void __okm_image_starts(void) { __okm_libc_init(); }

/* The program ends, and this runs after the finalisers of every image that uses this
 * library; or this image was closed and the program goes on. */
hidden __attribute__((__no_stack_protector__)) void __okm_image_ends(void)
{
	__okm_tell(__okm_ending ? OKM_DONE : OKM_LEAVES);
}

_Noreturn void exit(int code)
{
	if (oki_exit) oki_exit(code);
	program_ends();
	__okm_tell(OKM_DONE);
	_Exit(code);
}

__attribute__((__no_stack_protector__)) int okrt_main(int (*program)(int, char**, char**))
{
	__okm_libc_init();
	__okm_ask_to_be_told();
	const int status = program(__okm_argc(), __okm_argv(), __environ);
	if (oki_exit) oki_exit(status);
	program_ends();
	return status;
}
