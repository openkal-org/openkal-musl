/* The C library's allocation names, answered by the embedded mimalloc (0.26.0,
 * feature `malloc-mimalloc').
 *
 * musl names its allocator through five internal names --- `__libc_malloc_impl',
 * `__libc_malloc', `__libc_realloc', `__libc_free' and `__libc_calloc' --- which
 * musl's own sources call when they must reach the C library's allocator rather
 * than one a program interposed, and through the public names a program calls.
 * mallocng defines the first and three public ones; lite_malloc.c, free.c,
 * realloc.c, calloc.c and libc_calloc.c define the rest by forwarding. Under
 * this feature those five sources are withheld (mcpp.toml) and every name is
 * defined here, each by one call into mimalloc; and with them the four that are
 * written on these.
 *
 * EVERY PUBLIC NAME IS WEAK (0.32.0), so that a program that defines its own allocation
 * functions replaces them, whichever it calls. `malloc' alone was, as musl's own is
 * (lite_malloc.c): a program with a `free' of its own was a second definition, since
 * this library is objects in a link and not an archive that one is taken from. On Mach-O
 * and PE a weak definition is one the loader or the linker may replace for a reason of its
 * own (port/include/features.h), and the others are strong there, as before.
 *
 * WHAT THE OTHER ALLOCATOR NEEDED AND THIS ONE DOES NOT. `__malloc_atfork' kept mallocng's
 * lock across a duplication, and `__bump_lockptr' named the bump allocator's
 * (lite_malloc.c, withheld); mimalloc registers its own handlers with
 * `pthread_atfork' and has no bump allocator. Both are defined here as musl's
 * defaults in fork.c are, a function that does nothing and no lock: on Mach-O
 * and PE this port makes no name from a placeholder (port/include/features.h),
 * and the source that supplies the allocator defines them. */
#include <errno.h>
#include <stddef.h>
#include <unistd.h>
#include "mimalloc.h"
#include "../okm_stat.h"

#define OKM_HIDDEN __attribute__((__visibility__("hidden")))
#if OKM_EXPORTED        /* for other images, and the program's own is used here too */
#define OKM_REPLACED __attribute__((__weak__, __visibility__("default")))
#elif defined(__ELF__)
#define OKM_REPLACED __attribute__((__weak__))
#else
#define OKM_REPLACED
#endif

static inline void count_malloc(size_t n)
{
	okm_stat_add(OKM_STAT_MALLOC_CALLS, 1);
	okm_stat_add(OKM_STAT_MALLOC_BYTES, n);
}

OKM_REPLACED __attribute__((__weak__)) void* malloc(size_t n) { count_malloc(n); return mi_malloc(n); }

OKM_HIDDEN void* __libc_malloc_impl(size_t n) { count_malloc(n); return mi_malloc(n); }
OKM_HIDDEN void* __libc_malloc(size_t n)      { count_malloc(n); return mi_malloc(n); }

OKM_REPLACED void free(void* p)
{
	okm_stat_add(OKM_STAT_FREE_CALLS, 1);
	mi_free(p);
}

OKM_HIDDEN void __libc_free(void* p)
{
	okm_stat_add(OKM_STAT_FREE_CALLS, 1);
	mi_free(p);
}

OKM_REPLACED void* realloc(void* p, size_t n)                  { count_malloc(n); return mi_realloc(p, n); }
OKM_HIDDEN void* __libc_realloc(void* p, size_t n) { count_malloc(n); return mi_realloc(p, n); }

OKM_REPLACED void* calloc(size_t m, size_t n)                  { count_malloc(m * n); return mi_calloc(m, n); }
OKM_HIDDEN void* __libc_calloc(size_t m, size_t n) { count_malloc(m * n); return mi_calloc(m, n); }

OKM_REPLACED void* aligned_alloc(size_t align, size_t n) { count_malloc(n); return mi_aligned_alloc(align, n); }

OKM_REPLACED size_t malloc_usable_size(void* p) { return p ? mi_usable_size(p) : 0; }

/* Written on the ones above, by their public names, as musl's are: a program that has
 * those of its own and not these gets blocks its `free' knows. */
OKM_REPLACED void* memalign(size_t align, size_t n) { return aligned_alloc(align, n); }
OKM_REPLACED void* valloc(size_t n)                 { return memalign((size_t)sysconf(_SC_PAGESIZE), n); }

OKM_REPLACED int posix_memalign(void** at, size_t align, size_t n)
{
	if (align < sizeof(void*)) return EINVAL;
	void* const p = aligned_alloc(align, n);
	if (!p) return errno;
	*at = p;
	return 0;
}

OKM_REPLACED void* reallocarray(void* p, size_t m, size_t n)
{
	size_t size;
	if (__builtin_mul_overflow(m, n, &size)) { errno = ENOMEM; return 0; }
	return realloc(p, size);
}

OKM_HIDDEN void __malloc_atfork(int who) { (void)who; }
OKM_HIDDEN volatile int* const __bump_lockptr = 0;
