/* Startup, and the thread pointer.
 *
 * Two of musl's own sources are replaced rather than redirected, and both for
 * the same reason: they are the two places where musl reads the shape of the
 * environment directly instead of asking the kernel for something.
 *
 *   src/env/__libc_start_main.c reads the auxiliary vector, which is a table
 *   the Linux kernel leaves above the environment strings on the initial
 *   stack. No other environment has one, and openkal supplies what the vector
 *   carried --- the arguments, the named values --- through openkal.env.
 *
 *   src/env/__init_tls.c reads the program's own ELF headers in order to build
 *   the thread-local storage image. openkal reports, through kal_props(KAL_IFACE_TASK),
 *   that a started context already observes the toolchain's thread-local
 *   storage, so there is no image for this layer to build: musl needs one slot
 *   in it, and that slot is __okm_tp.
 *
 * Everything else musl does at startup is unchanged and runs from here.
 */
#include "okm.h"
#include "okm_opt.h"

#include <errno.h>
#include <limits.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "libc.h"
#include "pthread_impl.h"
#include "okm_stat.h"

extern __typeof(kal_random_fill) kal_random_fill __attribute__((__weak__));

/* THE SNAPSHOT'S RECORD (okm.h), which the image exports for its runner: zero
 * in every program not run from a snapshot or for one. */
__attribute__((__visibility__("default"), __used__)) struct okm_snapshot __okrun_snapshot;

volatile int __thread_list_lock;

/* The first context's descriptor, from which the list of threads begins. */
hidden pthread_t __okm_first;

/* WHETHER THE PROCESS IS ANOTHER'S (openkal 0.27.5, clause 10.2): a program of the
 * system carries this library in an image and calls it from threads of its own. A
 * snapshot is of a program and of no such library, and an implementation of before
 * claims nothing. */
int __okm_lent(void)
{
	static volatile signed char known;
	signed char k = known;
	if (k == 0) {
		k = !okm_sealing() && (kal_props(KAL_IFACE_PROCESS) & KAL_PROCESS_PROP_LENT) != 0 ? 1 : -1;
		known = k;    /* a snapshot is a program's, which nobody lent */
	}
	return k > 0;
}

/* musl installs a thread pointer through this on Linux. Here the pointer is a
 * variable rather than a register, so installing it is an assignment; the
 * function reports success, and reporting success is what tells musl that this
 * environment can support more than one execution context. */
int __set_thread_area(void* p)
{
	__okm_set_tp((uintptr_t)p);
	return 0;
}

/* The storage the first context's descriptor occupies. musl allocates every
 * later one on the stack it maps for the context. */
static struct {
	uintptr_t dtv[2];
	struct pthread pt;
	void* space[8];
} builtin_tls[1];

void* __copy_tls(unsigned char* mem)
{
	/* The program's own thread-local variables are the toolchain's business,
	 * not this layer's: openkal requires that a started context observe them,
	 * so there is no image to copy. What remains is musl's own descriptor and
	 * the vector its accessors expect to find in front of it. */
	uintptr_t* dtv = (uintptr_t*)mem;
	dtv[0] = 0;
	dtv[1] = 0;
	mem += 2 * sizeof(uintptr_t);
	mem += -(uintptr_t)mem & (_Alignof(struct pthread) - 1);
	struct pthread* td = (struct pthread*)mem;
	memset(td, 0, sizeof *td);
	td->dtv = dtv;
	return td;
}

int __init_tp(void* p)
{
	pthread_t td = p;
	td->self = td;
	__okm_first = td;
	libc.can_do_threads = 1;
	td->detach_state = DT_JOINABLE;
	td->locale = &libc.global_locale;
	td->robust_list.head = &td->robust_list.head;
	td->next = td->prev = td;
	/* IN ANOTHER'S PROCESS NO CONTEXT IS THE FIRST. The one that brings this
	 * library up is a thread of that program's like any other: it is given a
	 * descriptor of its own (okm_adopt.c), and may end before the library does.
	 * This descriptor is then no context's. It stays in the list of threads,
	 * which is so never empty and never down to one, and the library is that of
	 * a program with several threads from the start. */
	if (__okm_lent()) {
		td->tid = 1;
		libc.threads_minus_1 = 1;
		libc.need_locks = 1;
		__okm_second_context();
		__okm_contexts_up();
		return 0;
	}
	if (__set_thread_area(TP_ADJ(p)) < 0) return -1;
	td->tid = (int)OKM_CONTEXT_ID();
	if (td->tid == 0) td->tid = 1;
	return 0;
}

void __init_tls(size_t* aux)
{
	(void)aux;
	libc.tls_cnt = 0;
	libc.tls_head = 0;
	libc.tls_align = _Alignof(struct pthread) < 16 ? 16 : _Alignof(struct pthread);
	libc.tls_size = 2 * sizeof(uintptr_t) + sizeof(struct pthread) + libc.tls_align;
	if (__init_tp(__copy_tls((unsigned char*)builtin_tls)) < 0) {
		static const char m[] = "openkal-musl: the environment supplies no per-context storage\n";
		kal_abort(m, sizeof m - 1);
	}
}

/* --- the environment --------------------------------------------------------- */

extern char** __environ;

/* THE VECTORS ARE AS LONG AS WHAT THE PROGRAM WAS STARTED WITH (0.30.5). They
 * were arrays of 256 and 512 entries, and a program started with more was given
 * the first 255 arguments in `main' and the first 511 variables in `environ',
 * and nothing said so --- under openkal 0.26, whose start is bounded by the
 * system alone (clause 7.6). Measured through mcpplibs.os's tests over
 * openkal-platform 0.31.0 to 0.32.1: started with 2004 arguments, `main' was
 * given 255. Each is now allocated for its count; a program the environment
 * gives no memory for what it was started with ends, saying so. */
static char*  g_argv_none[1];
static char** g_argv = g_argv_none;
static int    g_argc;

static _Noreturn void okm_no_memory_for(const char* what)
{
	static const char head[] = "openkal-musl: no memory for the program's ";
	char m[sizeof head + 32];
	size_t n = 0;
	for (size_t i = 0; i + 1 < sizeof head; i++) m[n++] = head[i];
	for (size_t i = 0; what[i] && n + 2 < sizeof m; i++) m[n++] = what[i];
	m[n++] = '\n';
	kal_abort(m, n);
}

/* The arguments and the named values are taken from openkal rather than from
 * the stack the program started on. It is the same information; the difference
 * is that every environment supplies it this way and only one supplies it the
 * other way.
 *
 * EACH VECTOR IS ONE ALLOCATION FOR ITS STRINGS (0.31.0). Each string was its
 * own, and an environment whose allocation is a mapping of whole pages gave a
 * program started with two thousand arguments two thousand mappings: on the
 * System V kernel the copy ended for want of memory before `main'. The lengths
 * are measured first and the strings written into one block. */
static void okm_take_args(void)
{
	/* EACH VALUE IS COPIED, AND THE LENGTH REPORTED IS THE VALUE'S OWN. It
	 * was answered with a pointer into the implementation's storage, which is
	 * meaningful only while the implementation shares this address space --- and
	 * this library is precisely the consumer that must not depend on which way
	 * it was reached. A capacity of zero asks for the length. */
	/* What a first taking copied stays allocated, and its vector: a
	 * constructor may hold a pointer to either (`__progname' is one). */
	kal_uintptr argc = kal_env_arg_count();
	if (argc > (kal_uintptr)INT_MAX - 1) okm_no_memory_for("arguments");
	kal_uintptr total = 0;
	for (kal_uintptr i = 0; i < argc; i++) {
		const kal_intptr len = kal_env_arg(i, 0, 0);
		if (len < 0) { argc = i; break; }
		if (total + (kal_uintptr)len + 1 < total) okm_no_memory_for("arguments");
		total += (kal_uintptr)len + 1;
	}
	char** v = __okm_kept((argc + 1) * sizeof(char*), _Alignof(char*));
	char* block = total ? __okm_kept(total, 1) : 0;
	if (!v || (total && !block)) okm_no_memory_for("arguments");
	int n = 0;
	char* at = block;
	for (kal_uintptr i = 0; i < argc; i++) {
		const kal_intptr len = kal_env_arg(i, 0, 0);
		if (len < 0 || (kal_uintptr)(at - block) + (kal_uintptr)len + 1 > total) break;
		if (kal_env_arg(i, at, (kal_uintptr)len) != len) break;
		at[len] = 0;
		v[n++] = at;
		at += len + 1;
	}
	v[n] = 0;
	g_argv = v;
	g_argc = n;

	__progname = __progname_full = g_argc ? g_argv[0] : (char*)"";
	for (char* q = __progname_full; *q; q++) if (*q == '/') __progname = q + 1;
}

static void okm_take_env(void)
{
	okm_take_args();

	/* Enumeration answers a NAME, and the value is then looked up by it. Two
	 * small operations rather than one that answers both: the one that answered
	 * both needed two buffers, two capacities and two lengths, and its second
	 * half was the lookup written again. The set does not change while the
	 * program runs, so the index holds across the calls. Three passes: the
	 * longest name (for the one buffer a name is read into), each entry's
	 * length, and the entries written into one block. */
	kal_uintptr n = kal_env_var_count();
	if (n > (kal_uintptr)INT_MAX - 1) okm_no_memory_for("variables");
	kal_uintptr longest = 0;
	for (kal_uintptr i = 0; i < n; i++) {
		const kal_intptr nlen = kal_env_var_at(i, 0, 0);
		if (nlen < 0) { n = i; break; }
		if ((kal_uintptr)nlen > longest) longest = (kal_uintptr)nlen;
	}
	char* name = kal_alloc(longest + 1, 1);
	if (!name) okm_no_memory_for("variables");
	kal_uintptr total = 0;
	for (kal_uintptr i = 0; i < n; i++) {
		const kal_intptr nlen = kal_env_var_at(i, name, longest);
		if (nlen < 0 || (kal_uintptr)nlen > longest) { n = i; break; }
		const kal_intptr vlen = kal_env_var(name, (kal_uintptr)nlen, 0, 0);
		const kal_uintptr entry = (kal_uintptr)nlen + (vlen < 0 ? 0 : (kal_uintptr)vlen) + 2;
		if (total + entry < total) okm_no_memory_for("variables");
		total += entry;
	}
	char** envp = __okm_kept((n + 1) * sizeof(char*), _Alignof(char*));
	char* block = total ? __okm_kept(total, 1) : 0;
	if (!envp || (total && !block)) okm_no_memory_for("variables");
	int envc = 0;
	char* at = block;
	for (kal_uintptr i = 0; i < n; i++) {
		const kal_intptr nlen = kal_env_var_at(i, name, longest);
		if (nlen < 0 || (kal_uintptr)nlen > longest) break;
		const kal_intptr vlen = kal_env_var(name, (kal_uintptr)nlen, 0, 0);
		const kal_uintptr have = vlen < 0 ? 0 : (kal_uintptr)vlen;
		if ((kal_uintptr)(at - block) + (kal_uintptr)nlen + have + 2 > total) break;
		for (kal_intptr k = 0; k < nlen; k++) at[k] = name[k];
		at[nlen] = '=';
		if (have) kal_env_var(name, (kal_uintptr)nlen, at + nlen + 1, have);
		at[nlen + 1 + have] = 0;
		envp[envc++] = at;
		at += (kal_uintptr)nlen + have + 2;
	}
	envp[envc] = 0;
	kal_free(name, longest + 1, 1);
	__environ = envp;
}

void __okm_environment(enum okm_event what)
{
	if (what == OKM_STARTS || what == OKM_RESUMED) okm_take_env();
}

char** __okm_argv(void) { OKM_USES(environment); return g_argv; }
int    __okm_argc(void) { return g_argc; }

/* --- the hand-over ----------------------------------------------------------- */

#if !defined(OKM_TARGET_PE)
static void dummy(void) { }
weak_alias(dummy, _init);
weak_alias(dummy, _fini);
#else
void _init(void);
void _fini(void);
#endif

extern weak hidden void (*const __init_array_start)(void), (*const __init_array_end)(void);

static void libc_start_init(void)
{
	/* On this object format _init runs the list the linker built, which is
	 * where this format puts what ELF puts in an array. Elsewhere the array is
	 * walked here and _init does nothing. The order is each format's own. */
	_init();
#if !defined(OKM_TARGET_PE)
	uintptr_t a = (uintptr_t)&__init_array_start;
	for (; a < (uintptr_t)&__init_array_end; a += sizeof(void (*)()))
		(*(void (**)(void))a)();
#endif
}

weak_alias(libc_start_init, __libc_start_init);

/* The name every C library uses for the hand-over from the object that
 * receives control to the library itself. The openkal implementation supplies
 * that object, because what it does --- finding the arguments, establishing
 * the thread pointer --- is a fact about the environment rather than about the
 * library.
 *
 * The arguments this function is given are ignored, and that is the point: an
 * environment whose entry point has no argument vector to pass calls it with
 * none, and the vector is obtained here from openkal.env either way. */
/* The auxiliary vector, which the Linux kernel leaves above the environment
 * strings and which no other environment has. musl reads three entries from
 * it, so three entries are supplied rather than the pointer being left null:
 * the allocator dereferences it without checking, which is correct of it,
 * because on the environment musl was written for the vector always exists.
 *
 * AT_RANDOM is the interesting one: the bytes the stack's guard and the
 * allocator's internal cookie are drawn from. They are the environment's
 * (openkal.random, 0.32.0); where it has none, they are derived from the clock and
 * from the address of an object, which makes them unpredictable to a reader of the
 * source and not to an adversary, and the README records that neither is a
 * security property there. */
static size_t        g_auxv[7];
static unsigned char g_random[16];

void __okm_random(void* out, size_t n)
{
	if (kal_random_fill && kal_random_fill(out, n) == kal_ok) return;
	kal_u64 x = kal_time_wall() ^ (kal_time_monotonic() * 6364136223846793005u);
	x ^= (kal_u64)(uintptr_t)&g_random;
	if (!x) x = 88172645463325252u;
	for (size_t i = 0; i < n; i++) {
		x ^= x << 13; x ^= x >> 7; x ^= x << 17;
		((unsigned char*)out)[i] = (unsigned char)(x >> 24);
	}
}

/* BRINGING THE LIBRARY UP, SEPARATED FROM BEING ENTERED — BECAUSE ON ONE
 * OBJECT FORMAT THOSE ARE NOT THE SAME MOMENT.
 *
 * On ELF this function runs from the entry point, before anything else, and
 * `__libc_start_init` then walks the constructors. The order is: library, then
 * constructors, then `main`.
 *
 * Mach-O INVERTS IT. The dynamic loader runs an image's constructors BEFORE
 * transferring control to its entry point, so a C++ runtime's static
 * initialisers execute while this library has not been initialised at all.
 * Measured 2026-08-23, an arm64 image built on Linux and run on a real Mac:
 *
 *     dyld: running initializer 0x…f3aa48 in openkal-same-source
 *       _GLOBAL__I_000100 → std::ios_base::Init::Init()
 *         → DoIOSInit::DoIOSInit()
 *           → init_stream<basic_istream, __stdinbuf<char>>(FILE*, …)
 *             → __stdinbuf<char>::__stdinbuf(FILE*, mbstate_t*)   ← EXC_BAD_ACCESS
 *
 * libc++ constructs its standard streams over this library's `stdin`, and at
 * that moment `okm_start` has not run.
 *
 * ⇒ So the bringing-up is a function of its own with a once guard, and the
 * platform that needs it earlier calls it earlier (`port/src/mach/`). Calling
 * it twice is not a hazard; calling it late is.
 *
 * NOT A LOCK. This runs before the thread layer exists — `__init_tls` is one
 * of the things it does — so a mutex here would be using what it is installing.
 * A plain flag is correct because there is exactly one execution context at
 * this point on every format: the loader has not started any, and neither have
 * we. */
static int g_libc_up;

/* THE PAGE THIS LIBRARY REPORTS, which is asked for and not a constant (openkal 0.9):
 * it is a property of the machine the program RUNS on, and a binary that is
 * distributed meets quanta of sixteen and sixty-four kilobytes. It is what
 * `sysconf(_SC_PAGESIZE)' and `st_blksize' report and what a mapping is rounded to.
 *
 * AND IT IS NOT THE SAME QUANTITY AS openkal's GRANULARITY, WHICH IS WHAT ASSIGNING IT
 * DIRECTLY ASSUMED. That is the coarsest quantum a caller must respect, and an
 * implementation for a machine with no memory management unit answers ONE, correctly:
 * there is no page, and nothing needs rounding. This library's allocator assumes a
 * power of two no smaller than its own quantum, and given one it asked for one-byte
 * extents and the program stopped inside the first allocation large enough to need a
 * new one (measured over openkal-opensbi, and only there). So openkal's answer is a
 * FLOOR TO RESPECT rather than the value: at least what the machine requires, at least
 * what this library requires, and a power of two because both assume one. */
static void take_page_size(void)
{
	kal_uintptr grain = kal_memory_granularity();
	if (grain < 4096) grain = 4096;
	else if (grain & (grain - 1)) {           /* not a power of two: round up */
		kal_uintptr p = 4096;
		while (p && p < grain) p <<= 1;
		grain = p ? p : 4096;
	}
	libc.page_size = grain;
}

/* MEMORY THIS LIBRARY KEEPS UNTIL IT LEAVES (okm_parts.h): the vectors of a start,
 * which a constructor may hold a pointer into; the tables a reader without a lock may
 * have in hand; the records of contexts, which are used again. A block is preceded by
 * the word that names the one before it. */
#define OKM_KEPT_ALIGN 64
struct kept { struct kept* before; size_t size; };
static struct kept* g_kept;

void* __okm_kept(size_t size, size_t align)
{
	if (align > OKM_KEPT_ALIGN || size > SIZE_MAX - OKM_KEPT_ALIGN) return 0;
	struct kept* const k = kal_alloc(size + OKM_KEPT_ALIGN, OKM_KEPT_ALIGN);
	if (!k) return 0;
	memset(k, 0, size + OKM_KEPT_ALIGN);
	k->size = size + OKM_KEPT_ALIGN;
	k->before = __atomic_load_n(&g_kept, __ATOMIC_RELAXED);
	while (!__atomic_compare_exchange_n(&g_kept, &k->before, k, 1, __ATOMIC_RELEASE, __ATOMIC_RELAXED)) {}
	return (char*)k + OKM_KEPT_ALIGN;
}

/* THE MACHINE: the page, the random bytes, the vector musl reads both from; and what
 * this library kept, which is given back last of all. */
void __okm_machine(enum okm_event what)
{
	switch (what) {
	case OKM_STARTS:
	case OKM_SEALED:
		take_page_size();
		g_auxv[0] = 6  /* AT_PAGESZ */; g_auxv[1] = libc.page_size;
		g_auxv[2] = 25 /* AT_RANDOM */; g_auxv[3] = (size_t)(uintptr_t)g_random;
		g_auxv[4] = 0;
		libc.auxv = g_auxv;
		if (what == OKM_SEALED) break;
		/* fall through */
	case OKM_RESUMED:
		__okm_random(g_random, sizeof g_random);
		break;
	case OKM_LEAVES:
		while (g_kept) {
			struct kept* const k = g_kept;
			g_kept = k->before;
			okm_kal_free(k, k->size, OKM_KEPT_ALIGN);
		}
		break;
	default:
		break;
	}
}

hidden void __okm_threads_leave(void);      /* okm_thread.c */

/* THE FIRST CONTEXT'S RECORD, and of the context a snapshot's initialisers ran on,
 * which becomes this one. What is a context's own ends in the parts that keep it, and
 * its record where it ends (okm_adopt.c, `__pthread_exit'). */
void __okm_contexts(enum okm_event what)
{
#if OKM_IMAGE
	if (what == OKM_STARTS) __okm_ask_to_be_told();
#endif
	if (what == OKM_STARTS || what == OKM_SEALED) {
		__init_tls(0);
	} else if (what == OKM_RESUMED) {
		__okm_rebind_context((kal_uintptr)__okrun_snapshot.context);
		pthread_t td = __pthread_self();
		td->tid = (int)OKM_CONTEXT_ID();
		if (td->tid == 0) td->tid = 1;
	} else if (what == OKM_LEAVES) {
		__okm_threads_leave();
	}
}

#if !OKM_IMAGE
/* In an image the guard is a variable of its own (port/src/image/okm_state.c). */
__attribute__((__no_stack_protector__)) void __okm_guard(enum okm_event what)
{
	if (what == OKM_STARTS || what == OKM_RESUMED) __init_ssp(g_random);
}
#endif

/* THE SECOND PHASE'S ENTRY, which the runner calls (openkal-image 0.4,
 * docs/snapshot.md).
 *
 * In a program started from a snapshot (phase 2): each part takes what the start
 * supplies --- the context the initialisers ran on becomes this one; randomness and
 * the stack's guard, the arguments and the named values, the streams and the
 * directories, the measurement; and then the allocator's own. The stack's guard
 * changes here, so this function keeps none.
 *
 * In the runner making the snapshot (phase 1), once the initialisers have run:
 * what they did that a snapshot cannot hold is reported by asking for what the
 * start supplies, which that runner refuses. A named value set by an
 * initialiser is one: the start's whole set would replace it. */
__attribute__((__visibility__("default"), __no_stack_protector__)) void __okrun_snapshot_start(void)
{
	if (okm_sealing()) {
		if (__environ) (void)kal_env_var_count();
		return;
	}
	if (__okrun_snapshot.phase == 2) __okm_tell(OKM_RESUMED);
}

/* A NAMED VALUE ASKED FOR WHILE A SNAPSHOT'S INITIALISERS RUN: asked of the
 * environment for that one name and kept, so that a second asking answers the
 * same storage. The runner making the snapshot answers with the program's own
 * value and records the name, and a start that would answer it otherwise does
 * not use the snapshot; what an initialiser kept of the answer is the
 * snapshot's memory, and holds the value the start has. */
static char* sealing_getenv(const char* name, size_t l)
{
	static struct { char* name; size_t len; char* value; } asked[64];
	static int count;
	for (int i = 0; i < count; i++)
		if (asked[i].len == l && !memcmp(asked[i].name, name, l)) return asked[i].value;
	const kal_intptr n = kal_env_var(name, l, 0, 0);
	char* value = 0;
	if (n >= 0 && (value = kal_alloc((kal_uintptr)n + 1, 1))) {
		if (kal_env_var(name, l, value, (kal_uintptr)n) != n) value[0] = 0;
		value[n] = 0;
	}
	char* kept = count < 64 ? kal_alloc(l + 1, 1) : 0;
	if (kept) {
		memcpy(kept, name, l);
		kept[l] = 0;
		asked[count].name = kept;
		asked[count].len = l;
		asked[count].value = value;
		count++;
	}
	return value;
}

/* A NAMED VALUE, as musl's getenv (src/env/getenv.c, which this replaces)
 * answers it, and while a snapshot's initialisers run, as sealing_getenv
 * does. */
char* getenv(const char* name)
{
	size_t l = __strchrnul(name, '=') - name;
	if (okm_sealing()) return l && !name[l] ? sealing_getenv(name, l) : 0;
	if (l && !name[l] && __environ)
		for (char** e = __environ; *e; e++)
			if (!strncmp(name, *e, l) && l[*e] == '=')
				return *e + l + 1;
	return 0;
}

/* EVERY PART IS TOLD THAT THE PROGRAM BEGINS, in their order (okm_parts.h): the machine
 * before what is made of its page, the named values before what reads one (the
 * allocator's options, the trace a program may ask for), the first context before
 * whatever sets an error value, and the allocator before any initialiser of the
 * program can allocate on a second context.
 *
 * The stack's guard changes on the way, so this function keeps none: a guard placed on
 * entry would be compared with another on return. */
__attribute__((__no_stack_protector__)) void __okm_libc_init(void)
{
	if (g_libc_up) return;
	g_libc_up = 1;
	__okm_tell(okm_sealing() ? OKM_SEALED : OKM_STARTS);
}

int __libc_start_main(int (*main_fn)(int, char**, char**), int argc, char** argv,
                      void (*init_dummy)(), void (*fini_dummy)(), void (*ldso_dummy)())
{
	(void)argc; (void)argv; (void)init_dummy; (void)fini_dummy; (void)ldso_dummy;

	__okm_libc_init();
	/* THE ARGUMENTS, TAKEN AGAIN NOW THE PROGRAM IS ENTERED.
	 *
	 * Where the loader runs constructors before the entry (Mach-O), this
	 * library is brought up from a constructor of its own
	 * (port/src/mach/early_init.c), and the implementation records what the
	 * program was started with from a constructor of ITS own --- and the order
	 * among constructors is the order the linker loaded their objects in, which
	 * neither package decides. Measured on aarch64-macos: in mcppls, whose link
	 * loaded this library's object first, the arguments were taken before they
	 * were recorded, and `main` received an argc of 0. The entry is reached
	 * after the implementation recorded them. The named values are taken once:
	 * a constructor may already have changed them. */
	okm_take_args();

	__libc_start_init();
	exit(main_fn(g_argc, g_argv, __environ));
	return 0;
}
