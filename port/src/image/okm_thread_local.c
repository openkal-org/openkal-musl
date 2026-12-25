/* WHAT IS A THREAD'S OWN IN A PROGRAM OF OK IMAGES (SPEC 12.2): the storage of its
 * thread-local variables, which are emulated, and the objects in it that have a
 * destructor. Both name code and data of the image they were declared in, which may
 * be closed.
 *
 * THE STORAGE (0.32.0; before, each variable was a key of the C library's, of which
 * a program has 128). A variable has a number, the same in every thread, and a
 * thread has a row with an entry for each. What a compiler emits calls
 * `__emutls_get_address' with the variable's own record, which holds the number once
 * it has one.
 *
 * WHERE AN IMAGE ENDS, its variables' numbers are free again and what every thread
 * kept for them is released, so a plugin opened and closed for as long as the program
 * runs leaves nothing. AN OBJECT WITH A DESTRUCTOR HOLDS ITS IMAGE until that has run:
 * a plugin that is closed stays while a thread that used it does.
 *
 * MEMORY IS THIS LIBRARY'S OWN ALLOCATOR'S and not the program's: a program whose
 * `malloc' has a thread-local variable would be asked for memory in order to find it. */
#include "../okm.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <oki.h>
#include "lock.h"
#include "pthread_impl.h"

extern __typeof(oki_containing) oki_containing __attribute__((__weak__));
extern hidden volatile int __okm_ending;

/* A variable, as the compiler and this library share it. */
struct __emutls_control {
	size_t size;
	size_t align;
	uintptr_t number;          /* from 1; zero until it is given one */
	const void *value;         /* what it begins with; null for zeros */
};

/* A thread's row. Its entry for a variable is behind a word that says where its
 * memory begins. */
struct row { size_t entries; void *of[]; };

static volatile int g_lock[1];
static struct __emutls_control **g_variable;     /* by number, from 1; null where a number is free */
static size_t g_numbers, g_room, g_free;

static _Noreturn void no_memory(void)
{
	static const char m[] = "openkal-musl: no memory for a thread-local variable\n";
	kal_abort(m, sizeof m - 1);
}

static void leave(void *object) { if (object) __libc_free(((void **)object)[-1]); }

/* Under the lock. */
static uintptr_t number_of(struct __emutls_control *c)
{
	if (c->number) return c->number;
	size_t n = g_numbers;
	if (g_free) {
		for (n = 0; g_variable[n]; ) n++;
		g_free--;
	} else if (g_numbers == g_room) {
		const size_t room = g_room ? 2 * g_room : 64;
		struct __emutls_control **const more = __libc_malloc(room * sizeof *more);
		if (!more) no_memory();
		if (g_numbers) memcpy(more, g_variable, g_numbers * sizeof *more);
		__libc_free(g_variable);
		g_variable = more;
		g_room = room;
	}
	if (n == g_numbers) g_numbers++;
	g_variable[n] = c;
	__atomic_store_n(&c->number, n + 1, __ATOMIC_RELEASE);
	return n + 1;
}

/* The first use of a variable on this thread. */
static __attribute__((__noinline__)) void *made(struct __emutls_control *c, pthread_t self)
{
	OKM_USES(storage);
	const size_t align = c->align < sizeof(void *) ? sizeof(void *) : c->align;
	void *const base = __libc_malloc(sizeof(void *) + align + c->size);
	if (!base) no_memory();
	void **const object = (void **)(((uintptr_t)base + sizeof(void *) + align - 1) & -(uintptr_t)align);
	object[-1] = base;
	if (c->value) memcpy(object, c->value, c->size);
	else memset(object, 0, c->size);

	/* A row is another thread's to read where an image ends, under the lock. */
	struct row *before = 0;
	LOCK(g_lock);
	const uintptr_t number = number_of(c);
	struct row *r = self->okm_storage;
	if (!r || r->entries < number) {
		const size_t entries = g_numbers + 16;
		struct row *const more = __libc_malloc(sizeof *more + entries * sizeof(void *));
		if (!more) no_memory();
		more->entries = entries;
		memset(more->of, 0, entries * sizeof(void *));
		if (r) memcpy(more->of, r->of, r->entries * sizeof(void *));
		before = r;
		self->okm_storage = r = more;
	}
	r->of[number - 1] = object;
	UNLOCK(g_lock);
	__libc_free(before);
	return object;
}

void *__emutls_get_address(struct __emutls_control *c)
{
	const uintptr_t number = __atomic_load_n(&c->number, __ATOMIC_ACQUIRE);
	const pthread_t self = __pthread_self();
	const struct row *const r = self->okm_storage;
	if (__builtin_expect(number != 0 && r && number <= r->entries && r->of[number - 1] != 0, 1))
		return r->of[number - 1];
	return made(c, self);
}

static void objects_end(pthread_t self);

/* What the values of keys left is the last that may read a variable. */
void __okm_storage(enum okm_event what)
{
	if (what != OKM_THREAD_ENDS) return;
	const pthread_t self = __pthread_self();
	objects_end(self);
	LOCK(g_lock);
	struct row *const r = self->okm_storage;
	self->okm_storage = 0;
	UNLOCK(g_lock);
	for (size_t i = 0; r && i < r->entries; i++) leave(r->of[i]);
	__libc_free(r);
}

/* What every thread keeps for one variable, chained through the memory itself. */
static void *taken_from_threads(size_t entry, void *chain)
{
	__tl_lock();
	const pthread_t self = __pthread_self();
	pthread_t t = self;
	do {
		struct row *const r = t->okm_storage;
		if (r && entry < r->entries && r->of[entry]) {
			void *const base = ((void **)r->of[entry])[-1];
			r->of[entry] = 0;
			*(void **)base = chain;
			chain = base;
		}
	} while ((t = t->next) != self);
	__tl_unlock();
	return chain;
}

/* The image an address is in ends (okm_atexit.c), and the program goes on. */
void __okm_image_storage_end(const void *in)
{
	if (__okm_ending || !oki_containing) return;
	struct oki_image *const image = oki_containing(in);
	void *chain = 0;
	LOCK(g_lock);
	for (size_t i = 0; i < g_numbers; i++) {
		struct __emutls_control *const c = g_variable[i];
		if (!c || oki_containing(c) != image) continue;
		chain = taken_from_threads(i, chain);
		c->number = 0;
		g_variable[i] = 0;
		g_free++;
	}
	UNLOCK(g_lock);
	while (chain) { void *const next = *(void **)chain; __libc_free(chain); chain = next; }
}

/* --- objects with a destructor ------------------------------------------------- */

struct object { struct object *before; void (*end)(void *); void *of; void *image; };

/* The name glibc gave it, by which a C++ run-time finds it. */
int __cxa_thread_atexit_impl(void (*end)(void *), void *of, void *image)
{
	struct object *const o = __libc_malloc(sizeof *o);
	if (!o) return -1;
	OKM_USES(objects);
	const pthread_t self = __pthread_self();
	*o = (struct object){ self->okm_objects, end, of, okm_image_hold(image) };
	self->okm_objects = o;
	return 0;
}

static void objects_end(pthread_t self)
{
	for (struct object *o; (o = self->okm_objects) != 0; ) {
		const struct object now = *o;
		self->okm_objects = o->before;
		__libc_free(o);
		now.end(now.of);
		okm_image_let_go(now.image);
	}
}

/* The last made first; of the thread that ends the program too, before what was
 * registered for that runs. */
void __okm_objects(enum okm_event what)
{
	if (what == OKM_THREAD_ENDS || what == OKM_ENDS) objects_end(__pthread_self());
}
