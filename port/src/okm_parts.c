/* What happens, told to the parts of the library (okm_parts.h), and those of the parts
 * that are musl's: its streams, its keys, its registered functions. */
#include "okm.h"
#include "okm_opt.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "libc.h"
#include "stdio_impl.h"
#include "pthread_impl.h"

typedef void part(enum okm_event);

#define OKM_ONE(name) + 1
enum { PARTS = 0 OKM_PARTS(OKM_ONE) };

#if OKM_IMAGE
/* Those the link kept, each with its place among all (port/src/image/okm_parts.S). */
struct okm_part { int order; int from_here; };
extern hidden const struct okm_part __start_okm_parts[], __stop_okm_parts[];

static part* part_at(int order)
{
	for (const struct okm_part* p = __start_okm_parts; p < __stop_okm_parts; p++)
		if (p->order == order) return (part*)((uintptr_t)&p->from_here + p->from_here);
	return 0;
}
#else
static part* part_at(int order)
{
#define OKM_ADDRESS(name) __okm_##name,
	static part* const all[PARTS] = { OKM_PARTS(OKM_ADDRESS) };
	return all[order];
}
#endif

/* No stack guard: the value it compares changes on the way (`guard'). */
__attribute__((__no_stack_protector__)) void __okm_tell(enum okm_event what)
{
	const int begins = what <= OKM_THREADED;
	for (int i = 0; i < PARTS; i++) {
		part* const one = part_at(begins ? i : PARTS - 1 - i);
		if (one) one(what);
	}
}

/* --- stdio ---------------------------------------------------------------------- */

static void lock_file(FILE* f) { if (f && f->lock < 0) f->lock = 0; }

void __okm_streams(enum okm_event what)
{
	switch (what) {
	case OKM_THREADED:           /* those that are open are locked from here on (musl, pthread_create) */
		for (FILE* f = *__ofl_lock(); f; f = f->next) lock_file(f);
		__ofl_unlock();
		lock_file(__stdin_used);
		lock_file(__stdout_used);
		lock_file(__stderr_used);
		break;
	/* IN ANOTHER'S PROCESS THE STREAMS ARE LEFT AS THEY CAN BE USED: an object of that
	 * program's, made before the images were opened, may still call one of them. */
	case OKM_DONE:
		if (!__okm_lent()) { __stdio_exit(); break; }
		/* fall through */
	case OKM_LEAVES:
		fflush(0);
		break;
	default:
		break;
	}
}

/* --- keys ------------------------------------------------------------------------- */

void __okm_keys(enum okm_event what)
{
	if (what == OKM_THREADED) {
		if (!__okm_first->tsd) __okm_first->tsd = (void**)__pthread_tsd_main;
	} else if (what == OKM_THREAD_ENDS) {
		__pthread_tsd_run_dtors();
	}
}

/* --- what was registered to run at the end ------------------------------------------ */

void __okm_functions(enum okm_event what)
{
#if OKM_IMAGE
	/* THE LOADER OF THIS PROCESS (0.32.1). What the one that made a snapshot was asked is not in the
	 * snapshot, and nobody told a program that began from one of its end: the finalisers ran and this
	 * library took itself for one that is closed, so the objects of the first thread were not destroyed
	 * and the memory was given back beneath the threads that ran on. */
	if (what == OKM_STARTS || what == OKM_RESUMED) __okm_ask_to_be_told();
#endif
	if (what == OKM_ENDS || what == OKM_LEAVES) __funcs_on_exit();
}

/* A thread's own objects and variables are the C++ run-time's and the toolchain's
 * where they are not emulated here (port/src/image/okm_thread_local.c). */
#if !OKM_IMAGE
void __okm_objects(enum okm_event what) { (void)what; }
void __okm_storage(enum okm_event what) { (void)what; }
#endif
