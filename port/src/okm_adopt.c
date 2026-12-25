/* CONTEXTS THIS LIBRARY DID NOT START (0.32.0).
 *
 * `pthread_create' gives a thread what musl keeps for one --- the descriptor its
 * error value, its locale and its thread-specific data are in. A context may come
 * here without: a thread of a program of the system whose library is an ok image
 * with this C library, or a task a program started through openkal itself. Before,
 * its first use of `errno' ended the program (okm_context.c).
 *
 * It is given a descriptor at that first use, and is a detached thread to
 * everything else: it is in the list of threads, so a key that is deleted loses its
 * value there too, and the library's locks are taken. The end of such a context is
 * not visible from here. Whoever can see it says so --- the loader of an image, which
 * this library asks to (openkal-image, oki.h, `oki_at_end') --- and until then the
 * descriptor stays with the identity openkal gives the context. */
#include "okm.h"
#include "okm_opt.h"
#include "okm_stat.h"

#include <stddef.h>
#include <string.h>
#include "stdio_impl.h"
#include "pthread_impl.h"

/* What other sources of musl supply where they are linked. */
static volatile size_t dummy = 0;
static void dummy_0(void) {}
weak_alias(dummy, __pthread_tsd_size);
weak_alias(dummy_0, __do_orphaned_stdio_locks);
weak_alias(dummy_0, __dl_thread_cleanup);

/* WHAT CHANGES WITH THE SECOND CONTEXT (musl, pthread_create): the streams that are
 * open are locked from here on, the first context's keys have their place, and the
 * library's own locks are taken. */
void __okm_second_context(void)
{
	if (libc.threaded) return;
	__okm_tell(OKM_THREADED);
	libc.threaded = 1;
}

/* DESCRIPTORS ARE USED AGAIN, so that threads that come and go ask the environment
 * for nothing: each that is free begins with the address of the next. */
static volatile kal_u32 g_free_lock;
static void* g_free;

static size_t descriptor_size(void) { return libc.tls_size + __pthread_tsd_size; }

static unsigned char* take_descriptor(void)
{
	okm_mutex_lock(&g_free_lock, OKM_STAT_FUTEX_WAITS);
	void** const mem = g_free;
	if (mem) g_free = *mem;
	okm_mutex_unlock(&g_free_lock);
	if (mem) { memset(mem, 0, descriptor_size()); return (unsigned char*)mem; }
	unsigned char* const made = __okm_kept(descriptor_size(), 64);
	if (made) return made;
	static const char m[] = "openkal-musl: no memory for the state of another thread\n";
	kal_abort(m, sizeof m - 1);
}

static void leave_descriptor(void* mem)
{
	okm_mutex_lock(&g_free_lock, OKM_STAT_FUTEX_WAITS);
	*(void**)mem = g_free;
	g_free = mem;
	okm_mutex_unlock(&g_free_lock);
}

uintptr_t __okm_adopt(void)
{
	unsigned char* const mem = take_descriptor();
	const pthread_t td = __copy_tls(mem);
	td->self = td->next = td->prev = td;
	td->tid = __okm_new_tid();
	td->detach_state = DT_DETACHED;
	td->locale = &libc.global_locale;
	td->robust_list.head = &td->robust_list.head;
	td->tsd = (void**)(mem + libc.tls_size);
	td->okm_memory = mem;
	/* From here the locks of this library can be taken: they know who holds one
	 * by its number. */
	const uintptr_t tp = (uintptr_t)TP_ADJ(td);
	__okm_set_tp(tp);
	__okm_set_self(OKM_ADOPTED);

	__tl_lock();
	if (!libc.threads_minus_1++) libc.need_locks = 1;
	__okm_second_context();
	const pthread_t first = __okm_first;
	td->next = first->next;
	td->prev = first;
	td->next->prev = td;
	first->next = td;
	__tl_unlock();
	return tp;
}

/* A mutex that is robust passes on, marked, to whoever waits for it (musl,
 * __pthread_exit). */
static void leave_robust(pthread_t self)
{
	volatile void* volatile* rp;
	__vm_lock();
	while ((rp = self->robust_list.head) && rp != &self->robust_list.head) {
		pthread_mutex_t* const m = (void*)((char*)rp - offsetof(pthread_mutex_t, _m_next));
		const int waiters = m->_m_waiters;
		const int priv = (m->_m_type & 128) ^ 128;
		self->robust_list.pending = rp;
		self->robust_list.head = *rp;
		const int cont = a_swap(&m->_m_lock, 0x40000000);
		self->robust_list.pending = 0;
		if (cont < 0 || waiters) __wake(&m->_m_lock, 1, priv);
	}
	__vm_unlock();
}

#if !OKM_IMAGE
/* A program is one image, and its code stays. */
void* okm_image_hold(const void* address) { (void)address; return 0; }
void  okm_image_let_go(void* held) { (void)held; }
#endif

/* The end of a context that was given its descriptor here, on that context; of one
 * that has none, and of one this library started and ends itself, nothing. */
void __okm_adopted_end(void)
{
	if (__okm_get_self() != OKM_ADOPTED) return;
	const pthread_t self = __pthread_self();
	__okm_tell(OKM_THREAD_ENDS);
	leave_robust(self);
	__do_orphaned_stdio_locks();
	__dl_thread_cleanup();
	__tl_lock();
	if (!--libc.threads_minus_1) libc.need_locks = -1;
	self->next->prev = self->prev;
	self->prev->next = self->next;
	__tl_unlock();
	void* const mem = self->okm_memory;
	__okm_release_context();
	leave_descriptor(mem);
}
