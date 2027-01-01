# This C library in an ok image

An ok image (`<arch>-openkal`, openkal SPEC clause 12) runs under a loader, `okrun` or a
[program of the system](https://github.com/openkal-org/openkal-image/blob/main/docs/native.md) that carries
`openkal-run`. The loader has every image of the process, and offers its images what it knows of them
([`oki.h`](https://github.com/openkal-org/openkal-image/blob/main/docs/images.md)). This library is written on that: an
image may be a program, a library a program needs, a plugin that comes and goes, or a library that a program of Linux,
macOS or Windows calls.

## The parts of the library

The library consists of parts, each of which has something to do as the library begins, as threads come and go, and as it
ends. [`port/src/okm_parts.h`](../port/src/okm_parts.h) lists them:

| Part | What it is | Used by |
|---|---|---|
| `machine` | the page, the random bytes | whatever refers to `libc` |
| `environment` | the arguments and the named values | `environ`, `getenv`, `program_invocation_name` |
| `contexts` | the record of each execution context | `errno`, locales, threads, every lock |
| `guard` | the value a stack frame is guarded by | a function compiled with a stack guard |
| `descriptors` | the table, the three streams, the directories | whatever takes a descriptor or a file's name |
| `counters` | what a measurement reads (`okrun --prof`) | the allocator, the locks |
| `mappings` | `mmap` | the same |
| `allocator` | | `malloc` and its family |
| `streams` | stdio | a stream that is read or written |
| `storage` | thread-local variables, which are emulated in an image | a `_Thread_local` variable |
| `keys` | `pthread_key_create` | the same, the allocator |
| `functions` | `atexit`, `__cxa_atexit` | the same |
| `objects` | thread-local objects with a destructor | `__cxa_thread_atexit_impl`, C++ |

**An image holds the parts it uses.** What uses a part refers to it, and the link discards the parts nothing refers to,
with all they reach. A library of a few functions that calls `memcpy` holds none, and has no initialiser: under 30 KB on
x86-64, where it was 730 KB. One that calls `malloc` holds the allocator and what that uses, about 250 KB. In a program of
another form every part is there.

## The beginning and the end

| Moment | What happens |
|---|---|
| the image is loaded | the parts it holds begin, in the order above, before every other initialiser of the image |
| `main` | `ok_main` hands it to `okrt_main`, which enters it; `exit` and a return from `main` ask the loader for the end of the program |
| the program ends | the loader tells this library: the thread-local objects of the calling thread are destroyed, then what was registered runs, the last first, whichever image registered it. The finalisers of the images follow, and the last of this library's writes out what the streams hold |
| the image is closed | what it registered runs, its streams are written out, the descriptors it did not close are closed, its threads are waited for, and all its memory is given back. A plugin that is opened and closed again and again leaves nothing |

A runner of before openkal-image 0.10.0 is not asked and does not tell. A program that uses nothing newer runs on it: what was
registered runs as `main` returns, the runner then runs the finalisers, and the last of this library's writes the streams out.
`exit` ends the process there without the finalisers.

What `atexit` and `__cxa_atexit` register is kept with the image it was registered for. An image that is closed while the
program goes on runs its own then (`__cxa_finalize`), and the program's end finds nothing that names code that is gone. What
it gave `at_quick_exit` and `pthread_atfork` is forgotten with it.

An image stays while something of it is in use. This library holds an image for a thread whose function lies in it, until
the thread has ended, and for a thread-local object that was constructed in it, until the object is destroyed. A run-time
above it does so for what it keeps with [`okm_image.h`](../port/include/okm_image.h); the C++ run-time does for an exception.

`pthread_join` waits for the thread's context, and so for what the thread has in an image with another C library: the loader
tells that library once the context has left this one, and what the thread has there is destroyed then. A detached thread
that ends waits for the one that ended so before it, which gives its stack back; nothing else in this library waits for a
thread's end but an image that is closed.

## Threads this library did not start

A thread of a program of the system calls an image, or a program starts a task through openkal itself. Such a thread is
given its state --- its error value, its locale, its variables, its part of the allocator --- when it first needs it, and
from then on it is a detached thread to everything else. The loader tells this library when it ends, and what it had is
released, the destructors of its keys included. There may be as many threads as the system allows. `pthread_exit` on such a
thread ends the program with a sentence: only whoever started the thread can end it.

## In a program of the system

The process is that program's (openkal clause 10.2), and this library leaves it so: no signal's treatment, no directory and
no variable changes because of it.

| Matter | In the image |
|---|---|
| a relative name, `getcwd` | those of the directory the program works in at that moment, until the image calls `chdir`; that moves the image alone, and the program neither follows nor is followed any more |
| `getenv` | the variables the program had when the image was opened; a later `setenv` of either side is not seen by the other |
| a write to a pipe nobody reads | `EPIPE`, and no signal unless the image installed a handler for `SIGPIPE` |
| requests to end | the runner's: an image that installs a handler for `SIGINT`, `SIGTERM` or `SIGHUP` is told of them by it. A copy an image makes with `fork` is ended by one, or told of its own, since okrun 0.10.11; before, it heard of none |
| `exit` | the program's own exit, with its functions and the images' |
| `errno` | the image's: a function reports an error by what it returns |
| descriptors, `FILE*` | the image's: a number or a pointer of one side means nothing to the other |
| `stdout` | two buffers, one of each side; text through a pipe appears in the order it was handed on, which `fflush` states |

## `dlopen` and its family

One process has one loader, and these functions ask it. They need a loader that offers its operations, okrun 0.10.0; an
image that uses them is refused by an earlier one before any of it runs, and one that does not runs on both.

| Function | What it answers |
|---|---|
| `dlopen` | a name with a separator is a file's, beneath the working directory where it is relative. A name without one is looked for as the loader looks for what an image needs: among the images of the process, those the program carries, beside the program, in its `lib/<arch>/` and `lib/`, and in `OKRUN_PATH`. A file whose content the process holds is that image. `RTLD_NOLOAD`, `RTLD_GLOBAL` and `RTLD_NODELETE` are kept to |
| `dlsym` | `RTLD_DEFAULT`: the program, what it needs, and the images opened with `RTLD_GLOBAL`; in a program of the system, which is no image, the caller's own too. `RTLD_NEXT`: what the caller's image needs |
| `dlclose` | the image ends when nothing holds it |
| `dladdr` | the image, and the nearest name it exports |
| `dl_iterate_phdr` | every image of the process; `dlpi_adds` and `dlpi_subs` change when the list does |
| `dlerror` | what went wrong last on this thread, once |

## Replacing the allocation functions

`malloc` and its family (`free`, `calloc`, `realloc`, `aligned_alloc`, `malloc_usable_size`, `memalign`, `posix_memalign`,
`reallocarray`, `valloc`) are weak definitions in an image and in an ELF program. A program that defines them replaces them,
and what this library allocates for itself it takes from its own allocator, by other names. `<stdlib.h>` and `<malloc.h>`
declare them visible, so an image that defines one exports it, and
[the loader](https://github.com/openkal-org/openkal-image/blob/main/docs/images.md#which-definition) gives it to every image
of the program that calls it.

## One copy for several images

An image holds this library itself, and two such images in one process share nothing of it. With the feature `exported` it is
compiled to be an image of its own, which others use: its public names can be exported, and which of them are is stated by the
link that makes the image. [libokrt](https://github.com/openkal-org/libokrt) is that image, with the C++ run-time.

| Matter | With `exported` |
|---|---|
| visibility | protected: this library's calls of its own functions are bound within it, those of the allocation functions to the program's where it has some |
| `atexit`, `at_quick_exit`, `pthread_atfork` | not defined here. Each image has them itself, for they say which image registers |
| the loader | has to tell of the end of a thread and of the program: a loader without `oki_at_end` (before okrun 0.10.0) refuses the image |
