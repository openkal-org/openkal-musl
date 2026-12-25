/* THE PARTS OF THIS LIBRARY, AND WHAT EACH IS TOLD (0.32.0).
 *
 * A C library begins, sees threads come and go, and ends; what it consists of --- an
 * environment, a table of descriptors, an allocator, streams --- has something to do at
 * one or another of these. Each part is one function, told what happens. They are told
 * in the order below as the library or a thread begins, and in the opposite one as they
 * end (`__okm_tell', okm_start.c).
 *
 * AN OK IMAGE HOLDS THE PARTS IT USES. An image may be a library of a few functions
 * that takes `memcpy' of this one, and every image brought up every part, and so
 * contained it: 730 KB for an addition. There, what uses a part names it (OKM_USES),
 * and the link keeps the parts that are named (port/src/image/okm_parts.S). In a
 * program of another form every part is there.
 *
 * Written against nothing of musl's: the allocator's layer (port/src/mimalloc) is
 * compiled against the public headers alone. */
#ifndef OKM_PARTS_H
#define OKM_PARTS_H

#define OKM_PARTS(PART)                                                            \
	PART(machine)       /* the page, the random bytes, what this library kept  */  \
	PART(environment)   /* the arguments and the named values                  */  \
	PART(contexts)      /* the record of each context                          */  \
	PART(guard)         /* the value a stack frame is guarded by               */  \
	PART(descriptors)   /* the table, the three streams, the directories       */  \
	PART(counters)      /* what a measurement reads                            */  \
	PART(mappings)      /* memory a program mapped                             */  \
	PART(allocator)                                                                \
	PART(streams)       /* stdio's                                             */  \
	PART(storage)       /* a thread's own variables, where they are emulated   */  \
	PART(keys)          /* a thread's values under pthread keys                */  \
	PART(functions)     /* what `atexit' and `__cxa_atexit' registered         */  \
	PART(objects)       /* a thread's own objects, where this library has them */

#ifndef __ASSEMBLER__

enum okm_event {
	OKM_STARTS,         /* the program begins, or the image this library is in        */
	OKM_SEALED,         /* the same for a snapshot: memory may be asked for, and
	                     * nothing else that a start supplies                         */
	OKM_RESUMED,        /* the program begins from a snapshot, with what it supplies  */
	OKM_THREADED,       /* a second context is about to use the library               */
	OKM_THREAD_ENDS,    /* the calling context is about to end, or uses it no more    */
	OKM_ENDS,           /* the program ends: what was registered for that runs        */
	OKM_DONE,           /* and nothing else of it will: what was written is handed on */
	OKM_LEAVES,         /* the image is closed and the program goes on: both, and all
	                     * that was taken is given back                               */
};

#define OKM_HIDDEN_PART __attribute__((__visibility__("hidden")))
#define OKM_DECLARE_PART(name) OKM_HIDDEN_PART void __okm_##name(enum okm_event);
OKM_PARTS(OKM_DECLARE_PART)

OKM_HIDDEN_PART void __okm_tell(enum okm_event);

/* In a function: it uses the part. A relocation that changes nothing, from the
 * function to the part's mark, by which the link keeps the one with the other. */
#if OKM_IMAGE
#define OKM_USES(name) __asm__ volatile(".reloc ., BFD_RELOC_NONE, __okm_uses_" #name)
#else
#define OKM_USES(name) ((void)0)
#endif

/* Memory this library keeps until it leaves, which no one part gives back: zeroed. */
OKM_HIDDEN_PART void* __okm_kept(__SIZE_TYPE__ size, __SIZE_TYPE__ align);

#endif
#endif
