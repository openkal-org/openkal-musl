/* Where a C library keeps the state that belongs to one execution context.
 *
 * musl reaches its per-context state --- its error value, its locale, its
 * cancellation state --- through one pointer, and on the systems it was written
 * for that pointer is in a register the architecture reserves. openkal declines
 * to own that register: the convention belongs to openarch, and an operation
 * here that installed a thread pointer would put a processor's calling
 * convention into an interface written to be independent of one.
 *
 * The obvious substitute is a variable declared thread_local, and openkal even
 * reports whether a started context observes one --- KAL_TASK_PROP_THREAD_LOCAL,
 * clause 7.10. This port does not use it, and the reason is worth recording
 * because it was found by running rather than by reading.
 *
 * On one of the three toolchains this package is built by, a thread_local
 * variable is not reached through an address the processor supplies. It is
 * reached through a helper the compiler emits a call to, and that helper
 * allocates the storage on first use --- it calls malloc. malloc is this
 * library's. This library's malloc touches its error value. Its error value is
 * per-context state, reached through the thread pointer, reached through the
 * helper, which allocates.
 *
 * The recursion is unbounded, it appears only at run time as a program that
 * starts and never returns, and neither side of it reads as though anything is
 * wrong. A C library cannot keep the state it needs in order to allocate in a
 * place that must be allocated.
 *
 * So the state is kept here, keyed on the identity openkal already gives every
 * context. The cost is a lookup where a load would have done; the benefit is
 * that this port depends on nothing beyond openkal --- it runs above an
 * implementation whose contexts have no thread-local storage at all, which is
 * an arrangement clause 7.10 explicitly permits.
 */
#include "okm.h"
#include "okm_opt.h"
#include "okm_stat.h"

#include <stdint.h>

/* ONE ENTRY PER LIVE CONTEXT, AS MANY AS THERE ARE (0.32.0). The table was one
 * array of 512 entries and the 513th context ended the program: a program of a
 * system whose threads use an image has as many as it likes. It grows by a new
 * table of twice the size, from the environment and not from the allocator, which
 * needs this table to run.
 *
 * WHO READS AND WHO WRITES. A context looks up itself and nobody else, on every
 * use of its error value, so a lookup takes no lock and writes nothing. An entry
 * is made, changed and withdrawn under one, by the context it is of: another may
 * be making the next table of this one, and what was written to an entry it had
 * copied would be lost. A table that was replaced stays where it is, whole, for a
 * reader that has it in hand: what is in it is what the new one began with, and
 * all of them together are smaller than the last. */
#define OKM_FIRST 256        /* entries of the first table; a power of two */

struct okm_slot {
	volatile kal_uintptr key;    /* 0 free, ~0 withdrawn, else key_of(the identity) */
	uintptr_t            tp;     /* what musl's __get_tp() answers */
	void*                self;   /* what this port's own record of it is */
};
struct okm_table {
	struct okm_slot* slot;
	unsigned         mask;       /* the entries, less one */
	unsigned         used;       /* those that are not free; under the lock */
};

static struct okm_slot   g_first_slot[OKM_FIRST];
static struct okm_table  g_first = { g_first_slot, OKM_FIRST - 1, 0 };
static struct okm_table* g_table = &g_first;
static volatile kal_u32  g_table_lock;

#define OKM_WITHDRAWN ((kal_uintptr)-1)

/* Zero is this table's word for "this entry is free", so an implementation
 * that answered zero for a context would have that context's entry read as
 * absent however many times it was written. The specification requires the
 * identity to be distinct per context and says nothing about zero, so the value
 * is moved out of the way here rather than assumed away.
 *
 * It is not a hypothetical: one implementation answered zero for every context
 * it started, and what a reader saw was a C library reading its own per-context
 * state through a null pointer, four layers from the answer. */
#define OKM_ZERO ((kal_uintptr)-2)

static kal_uintptr key_of(kal_uintptr identity)
{
	return identity ? identity : OKM_ZERO;
}

static unsigned start_at(kal_uintptr key)
{
	/* Any dispersal will do: the identities an implementation hands out are
	 * consecutive on one and pointer-shaped on another, and a table indexed by
	 * either directly would cluster on one of them.
	 *
	 * THE PRODUCT IS SIXTY-FOUR BITS ON EVERY WORD (0.29.6). It was taken in
	 * `kal_uintptr', and the shift by thirty-two is undefined where that is
	 * thirty-two bits (i386): an unoptimised build's shift happened to leave the
	 * word as it was, and an optimised one's index was anything at all, so a
	 * program of i686-dos-musl built for release ended before main (measured:
	 * status 1 under DOSBox Staging; the same program unoptimised returned 7).
	 * Where the word is sixty-four bits the value is the one it always was. */
	const uint64_t h = (uint64_t)key * 0x9E3779B97F4A7C15ull;
	return (unsigned)(h >> 32);
}

/* At most half of a table is used, so a search ends at a free entry. */
static struct okm_slot* find(kal_uintptr me)
{
	const struct okm_table* t = __atomic_load_n(&g_table, __ATOMIC_ACQUIRE);
	struct okm_slot* const slot = t->slot;
	for (unsigned i = start_at(me) & t->mask;; i = (i + 1) & t->mask) {
		const kal_uintptr k = __atomic_load_n(&slot[i].key, __ATOMIC_ACQUIRE);
		if (k == me) return &slot[i];
		if (k == 0) return 0;
	}
}

static void put_in(struct okm_table* t, kal_uintptr key, uintptr_t tp, void* self)
{
	unsigned i = start_at(key) & t->mask;
	while (t->slot[i].key != 0 && t->slot[i].key != OKM_WITHDRAWN) i = (i + 1) & t->mask;
	if (t->slot[i].key == 0) t->used++;
	t->slot[i].tp = tp;
	t->slot[i].self = self;
	__atomic_store_n(&t->slot[i].key, key, __ATOMIC_RELEASE);
}

/* Room for one more, or 0. */
static struct okm_table* roomy(void)
{
	struct okm_table* const now = g_table;
	const unsigned entries = now->mask + 1;
	if ((now->used + 1) * 2 <= entries) return now;
	const kal_uintptr bytes = sizeof(struct okm_table) + 2 * (kal_uintptr)entries * sizeof(struct okm_slot);
	struct okm_table* const next = __okm_kept(bytes, 16);
	if (!next) return 0;
	next->slot = (struct okm_slot*)(next + 1);
	next->mask = 2 * entries - 1;
	for (unsigned i = 0; i < entries; i++) {
		const struct okm_slot* const s = &now->slot[i];
		if (s->key != 0 && s->key != OKM_WITHDRAWN) put_in(next, s->key, s->tp, s->self);
	}
	__atomic_store_n(&g_table, next, __ATOMIC_RELEASE);
	return next;
}

static void record(kal_uintptr me, uintptr_t tp, void* self)
{
	okm_mutex_lock(&g_table_lock, OKM_STAT_FUTEX_WAITS);
	struct okm_slot* const s = find(me);
	struct okm_table* const t = s ? 0 : roomy();
	if (s) { s->tp = tp; s->self = self; }
	else if (t) put_in(t, me, tp, self);
	okm_mutex_unlock(&g_table_lock);
	if (s || t) return;
	static const char m[] = "openkal-musl: no memory to record another execution context\n";
	kal_abort(m, sizeof m - 1);
}

/* AN ENTRY IN THE MIDDLE IS WITHDRAWN AND NOT FREED: a search must walk past it
 * to one placed beyond it by an earlier collision. With nothing beyond it, it is
 * free, and so are those before it that were withdrawn --- so that a program
 * whose threads come and go is left with no entries of theirs to walk past. */
static void withdraw(kal_uintptr me)
{
	okm_mutex_lock(&g_table_lock, OKM_STAT_FUTEX_WAITS);
	struct okm_table* const t = g_table;
	struct okm_slot* const s = find(me);
	if (s) {
		s->tp = 0;
		s->self = 0;
		__atomic_store_n(&s->key, OKM_WITHDRAWN, __ATOMIC_RELEASE);
		unsigned i = (unsigned)(s - t->slot);
		while (t->slot[i].key == OKM_WITHDRAWN && t->slot[(i + 1) & t->mask].key == 0) {
			__atomic_store_n(&t->slot[i].key, 0, __ATOMIC_RELEASE);
			t->used--;
			i = (i - 1) & t->mask;
		}
	}
	okm_mutex_unlock(&g_table_lock);
}

/* Whether the library is up. Before the first context is recorded an enquiry
 * that finds nothing is the ordinary state, and zero is the right answer;
 * afterwards a context without an entry is one this library did not start, and it
 * is given what one needs (okm_adopt.c). */
static volatile int g_up;

void __okm_contexts_up(void) { __atomic_store_n(&g_up, 1, __ATOMIC_RELEASE); }

uintptr_t __okm_get_tp(void)
{
	OKM_USES(contexts);
	const struct okm_slot* const s = find(key_of(OKM_CONTEXT_ID()));
	if (__builtin_expect(s != 0, 1)) return s->tp;
	return __atomic_load_n(&g_up, __ATOMIC_ACQUIRE) ? __okm_adopt() : 0;
}

uintptr_t __okm_held_tp(void)
{
	const struct okm_slot* const s = find(key_of(OKM_CONTEXT_ID()));
	return s ? s->tp : 0;
}

void __okm_set_tp(uintptr_t value)
{
	const kal_uintptr me = key_of(OKM_CONTEXT_ID());
	const struct okm_slot* const s = find(me);
	record(me, value, s ? s->self : 0);
	__okm_contexts_up();
}

void* __okm_get_self(void)
{
	const struct okm_slot* const s = find(key_of(OKM_CONTEXT_ID()));
	return s ? s->self : 0;
}

void __okm_set_self(void* value)
{
	okm_mutex_lock(&g_table_lock, OKM_STAT_FUTEX_WAITS);
	struct okm_slot* const s = find(key_of(OKM_CONTEXT_ID()));
	if (s) s->self = value;
	okm_mutex_unlock(&g_table_lock);
}

/* Called as the last thing a context does here, so that the identity may be reused. */
void __okm_release_context(void) { withdraw(key_of(OKM_CONTEXT_ID())); }

/* IN A COPY OF THE PROGRAM (okm_fork.c) THERE IS ONE CONTEXT, the calling one, with
 * the state of the one that asked for the copy and an identity that may be another.
 * The others' entries came with the copy, and the lock as it was then. */
void __okm_contexts_copied(uintptr_t tp, void* self)
{
	struct okm_table* const t = g_table;
	for (unsigned i = 0; i <= t->mask; i++) t->slot[i] = (struct okm_slot){ 0 };
	t->used = 0;
	g_table_lock = 0;
	record(key_of(OKM_CONTEXT_ID()), tp, self);
}

/* THE CONTEXT OF A SNAPSHOT'S INITIALISERS, BECOME THE CALLING ONE (0.27.0).
 * The initialisers ran on a context the runner named, and what they recorded
 * of it --- its thread record --- is the snapshot's; the program that starts
 * from it runs that record on its own first context. */
void __okm_rebind_context(kal_uintptr from)
{
	const struct okm_slot* const was = find(key_of(from));
	if (!was) return;
	const uintptr_t tp = was->tp;
	void* const self = was->self;
	withdraw(key_of(from));
	record(key_of(OKM_CONTEXT_ID()), tp, self);
	__okm_contexts_up();
}
