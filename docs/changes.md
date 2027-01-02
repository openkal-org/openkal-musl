# openkal-musl: what each version changed

Newest first, as the README kept them before it was shortened; the README states the current release.

## What 0.32.7 changes

- **A program on 64-bit ARM is told which instructions it may use** (openkal 0.27.13, `kal_task_instructions`): `getauxval` answers `AT_HWCAP`
  and `AT_HWCAP2` as Linux states them, on every system. An image was told of none, and a library that chooses among several ways to do a thing
  by these words took the slowest; on an M1 Pro an image's SHA-256 makes 2,331 MB/s in place of 199. `HWCAP_CPUID` is not stated: to read the
  processor's registers itself ends a program on another system than Linux. Under a runner of before, as before.
- **A start asks once whose process it is**, and not at each of the first calls of a program run from a snapshot.

## What 0.32.6 changes

- **A handler runs in a program that computes and makes no call** (openkal 0.27.12, `kal_task_interrupt`). `SIGINT`, `SIGTERM`, `SIGHUP` and
  `SIGALRM` interrupt the first thread where its own code runs, also inside of `malloc` or `printf`, as on a system with signals. Ctrl-C ended a
  computation only where it had no handler; one of an interpreter's or of a solver's that has one was heard when it was over. Over an implementation without
  the operation the handler runs at the next call, as before. [Design notes](design.md#signals).
- **An image is compiled without a red zone**, the 128 bytes beneath the stack pointer that the convention of x86-64 gives a function which calls
  none: Windows writes there as it interrupts a program. This library states it for itself, and openkal-platform 0.34.11 for the program.
- **What ended a program on Windows is a signal there is.** `waitpid` took the low seven bits of Windows' own code, 58 for Ctrl-C and 5 for memory a
  program does not have. They are `SIGINT` and `SIGSEGV` now, an abort is `SIGABRT`, and a program that was ended by its starter ended on the
  signal that was sent.
- **What it costs**: 0.6 ns for a call in a program without handlers, 7 ns in one that has one.

## What 0.32.5 changes

What a shell and its jobs, Rust's standard library and libuv asked and were refused.

- **A request ends a copy of the program.** After `fork` the copy asks openkal for its requests again, which are its own (openkal 0.27.10,
  entry 88; openkal-linux 0.28.19, openkal-macos 0.25.12, okrun 0.10.11). It waited upon the original's word, which nobody changed in the copy, so
  `sleep 3 & kill $!; wait $!` of a shell took three seconds and answered 0. One that comes while the copy is made is not lost.
- **A program of Rust's reaches its `main`.** `sigaltstack` answers an enquiry with `ENOSYS`, as before 0.32.4, which said that no stack was
  installed: Rust's start then made one, asked for a guard page below it and ended where it had none.
- **Memory that was reserved is opened.** `mprotect` of anonymous memory to read and write is granted, for it is read and written.
- **`SYS_futex` has the forms with a mask**, `FUTEX_WAIT_BITSET` and `FUTEX_WAKE_BITSET`, with a bound that is a time of the steady clock or of
  the day's. They answered `ENOSYS`, and a program of Rust's with two threads computed for ever. A wake with a mask other than all ones
  wakes every waiter, which looks at its word again.
- **A wait upon a word of another value answers `EAGAIN`**, where it answered as if woken, and one with a bound of nothing `ETIMEDOUT`,
  where it waited without a bound.
- **`socketpair(AF_UNIX, SOCK_STREAM)`** gives two connected sockets (`kal_conn_pair`). They have no name, and no descriptor crosses them.
- **A handler for `SIGTSTP`, `SIGTTIN`, `SIGTTOU` and `SIGCONT` is accepted**, and runs where the program raises the signal. xz sets one beside
  those for its end, and ended where it was refused.
- **`getgroups`** answers the one group `getgid` does. It answered `ENOSYS`, at which `id` ended.
- **`ioctl(FIONBIO)`** sets and clears `O_NONBLOCK` of any descriptor.
- **A directory is read again.** `rewinddir`, `seekdir` and `telldir` work, and `lseek` of a directory takes 0 and what `telldir` gave. It
  answered `ESPIPE`, at which musl does not look: a program that read a directory twice found nothing the second time.

## What 0.32.4 changes

What busybox, xz, make, Tcl and libpcre2 asked of a system and were refused.
[Design notes](design.md#signals) state the signals; `examples/signals` holds each answer against the same program's on Linux.

- **A program survives a request to end.** `sigaction` accepts a handler, and `SIG_IGN`, for `SIGINT`, `SIGTERM` and `SIGHUP`
  where openkal reports requests, and for the signals a program causes itself. A handler runs at a system call or inside a
  wait, which returns `EINTR` or goes on as `SA_RESTART` says. A request does not say which of the three it is: it is
  `SIGINT` where that has a handler. A shell survives Ctrl-C, and a program that refused to start without a handler runs.
- **`alarm` and `setitimer(ITIMER_REAL)` raise `SIGALRM`**, at a call or inside a wait, and a program with `SIG_DFL` ends
  with status 142 also while it computes. `alarm` answered 0 and nothing happened. A program with no alarm reads no clock
  for it. A handler for `SIGPROF` or `SIGVTALRM` is refused, for nothing raises them.
- **A shell's `wait` returns.** `sigsuspend`, `pause`, `poll` and `select` end once a child has ended, where `SIGCHLD` has a
  handler. `sh -c 'sleep 1 & wait'` of busybox did not end.
- **The mask is kept.** `sigprocmask`, `sigpending`, `sigwait` and its family answer, a blocked signal waits until it is
  unblocked, and `sigsetjmp` saves the mask.
- **The modes are the conventional ones.** A file is `0644`, `0755` where it may be started, `0444` or `0555` where it may
  not be written, and a directory `0755` or `0555`, where they were `0666` and `0777`: openkal knows nothing of what others
  may do, and a mode that says everybody may write was refused by programs that check, and could not be set again.
  `chmod` grants `755`, `644`, `+x`, `a+x` and `go-w`, and refuses `600`, `700`, `u+x` and `a+w`.
- **`umask` answers 022**, the mask under which a file made has the mode said; a mask a program sets is not held, and a
  file cannot be made private. It answered -1, and `chmod +x` of busybox added nothing.
- **`fchmod` grants the mode `fstat` says** and refuses any other. It refused every mode, so `std::filesystem::copy_file`
  over a file that was there failed.
- **Memory that would run is refused.** `mmap` of anonymous memory with `PROT_EXEC`, and `mprotect` to it, report `EACCES`;
  the first was given, so a compiler at run time ran into it.
- **`posix_spawn` accepts `POSIX_SPAWN_USEVFORK` and `POSIX_SPAWN_RESETIDS`.** The first reported `ENOSYS`.
- **The allocator reserves less on a small machine.** Where the memory a program can have in all (`kal_memory_info`) is
  4 GiB or less, the first arena is a sixteenth of it, at least 32 MiB and at most 256 MiB, of which mimalloc reserves
  64 MiB at least; above that, and where it is not told, a gibibyte as before. A start from a snapshot reads
  `MIMALLOC_ARENA_RESERVE`, which it did not. `examples/arena` holds it.
- **The arena needs no boundary of 256 MiB.** mimalloc is built to find a block's page in its page map
  (`MI_FREE_USE_PAGEMAP`), so the reservation asked for is the arena and 64 KiB, where it was the arena and 256 MiB, and in
  a WebAssembly memory the arena need not lie at 256 MiB or above.

## What 0.32.3 changes

**A program knows every directory it is given.** The table had 64 entries, and room for a name of 255 bytes; what was over was left
out, and nothing said so. A start gives 128 now where a system shows a directory at no other name than its own, and the names of a
person's projects are as long as they are. `examples/grants` holds both.

## What 0.32.2 changes

**A program may have as many sockets as descriptors.** The table of sockets had 128 entries beside one of 1024 descriptors: a
program that carries the connections of others was refused the next one with `ENFILE`. `examples/net` holds it.

## What 0.32.1 changes

How a program that is an image ends, and what its initialisers are told. `examples/image-ends` and
`examples/image-initialiser` hold both, under the runner of this release and under okrun 0.8.5 and 0.9.0.

- **It ends under a runner of before 0.10.0.** Such a runner is not asked for the end of a program: `main` returns, and the
  runner runs the finalisers. What was written was handed on before the return and again by the last finaliser, and the streams
  stay locked behind the first time. A program with another thread alive, which is when locks are taken, stood still at its
  end. An image of 0.32.0 states that it runs on okrun 0.8.0 and later, and did so with one thread.
- **It ends as a program where it began from a snapshot.** The loader is asked to tell of the end as the library begins, and a
  program that begins from a snapshot, which is every start but the first, had asked the loader of the process that made it. It
  asks as it is entered. Its finalisers ran before what `atexit` and the C++ run-time had registered, the thread-local objects
  of the first thread were not destroyed, and the library took itself for one that is closed while the program goes on: it gave
  the memory back beneath the threads that were alive, which ended a program whose threads allocated with a fault.
- **An initialiser is told of its own start** (since 0.27.0). What an initialiser asked of a start --- a file, the current
  directory, a stream, the process's number --- was answered from this library's tables, which are empty while a snapshot is
  made. Every start but the first had those answers: no file was there, the directory was `/`, a line written was lost. It is
  asked of the environment, which refuses it, and no snapshot is made of such a program. `environ` and
  `program_invocation_name` are variables, whose reading cannot be seen: an initialiser reads a named value by `getenv`.

## What 0.32.0 changes (openkal 0.27.5, openkal-image 0.10.0)

[This C library in an ok image](images.md) describes what the first four result in.

- **One process has one loader.** `dlopen` and its family were a loader inside this library, which knew nothing of the
  images `okrun` had loaded: a plugin whose run-time was in the process already was refused for the want of it, or brought a
  second one. They ask the process's loader now. `dl_iterate_phdr` lists every image of the process, so an exception thrown
  in one image is unwound through another.
- **An image ends as one.** `__cxa_finalize` did nothing, as in a static program: a plugin with a static object that was
  closed ended the program at its end, on code that was gone. What an image registered runs as it is closed, and an image
  that holds this library gives back its memory, its descriptors and its threads.
- **A thread this library did not start is given its state** at its first use of it. It ended the program (`this execution
  context has no per-context state`): a library image could not be called by the threads of a program of the system. The
  record of contexts had 512 entries and grows with their number.
- **An image holds the parts of the library it uses** (`port/src/okm_parts.h`). An image of one addition was 730 KB.
- In another's process (openkal clause 10.2) a relative name begins where the program works at that moment. The directory
  was taken once, as the image was opened.
- **The allocation functions of a program serve its whole process.** `free`, `calloc`, `realloc`, `aligned_alloc`,
  `malloc_usable_size`, `memalign`, `posix_memalign`, `reallocarray` and `valloc` are weak on ELF as `malloc` was, so a program
  that defines its own links; and it exports them, so the images it uses call them too.
- Beneath a volume `/C:/work` is `C:/work`. SQLite joins the parts of the current directory's name with a separator before
  each, and on Windows opened no database by a relative name.
- **A socket has its port from `bind`.** `getsockname` between `bind` and `listen` answered port zero, and a port that is
  taken was an error of `listen`. The listener was made there; it is made by `bind` where a port is named, and by the first
  that asks where one is chosen (#10).
- An error of an endpoint has its name: `EADDRINUSE`, `ECONNREFUSED`, `EADDRNOTAVAIL`, `EAFNOSUPPORT`. They were `EIO` on
  Linux and macOS and those of a file on Windows. The implementations tell them apart from openkal-linux 0.28.9,
  openkal-macos 0.25.7 and openkal-windows 0.24.8.
- A client that is bound connects from the address it stated or is refused, where it was connected from any other and not
  told. A datagram socket of IPv6 that was not bound sends; it was one of IPv4.
- `fcntl(F_GETLK)` says whether a lock would be granted, and by which kind of lock it would not (`KAL_LOCK_ASK`); it was
  refused. SQLite asks before it restores a data base left in the middle of a change and before it opens a write-ahead
  log, and could do neither on any system.
- The feature `exported` compiles this library as one that several images share
  ([libokrt](https://github.com/openkal-org/libokrt)).
- What an image gave `at_quick_exit` and `pthread_atfork` is forgotten as it is closed.
- The stack's guard and the allocator's cookie are drawn from `openkal.random` where the implementation has it. They were
  derived from the clock. A frame whose guard was written over ends the program with a sentence, where it was a fault.
- A thread's end reaches the allocator after the destructors of its keys. Before, a destructor that allocated gave the
  ending thread a second heap.
- A relative name that ascends out of a directory whose own name is not known is refused (`EACCES`). It was taken for a name
  beneath that directory.
- Emulated thread-local variables take no `pthread` key: an image had room for 128 of them.
- **`pthread_create` waits for no thread.** openkal requires that a context be waited for once, and those that had ended were
  waited for as the next was created, with the list of threads locked. On Windows a program that ended a thread of its own at
  that moment stood still, for the system tells of a thread's end under a lock that the wait needs. `pthread_join` waits for
  the context of the thread it joins, after which its thread-local objects are gone in every image it called; a detached
  thread that ends waits for the one that ended so before it.
- `<okm_image.h>`: `okm_image_hold` and `okm_image_let_go`, for a run-time above this library that keeps something of an image
  which may be closed.

## What 0.31.6 changes

A program knows every directory it was given, and gives each on to what it starts. Sixteen were kept, in the order the
environment has them, and nothing was said of the others: a name beneath one of those was not found. A program given the
places of an environment has more, 42 in the first one looked at, `/tmp` and `/usr` among the last. The most a start gives
is 64 on every system, and so many are kept. `examples/grants` starts a program with sixty, and that one another.

## What 0.31.5 changes

A thread never has the number the first context is known by. Threads were counted from 2 and the first context has the
environment's number, on Linux the process's identifier: a program that had started as many threads as its identifier
says had two contexts of one number, and a lock of the C library's took one for the other. A thread that ended at that
moment before its creator had it in the list of threads was an access violation in `__pthread_exit`; a recursive mutex
of the first context's could be entered by that thread. Threads are numbered from 2^29.

## What 0.31.4 changes (openkal 0.27.4)

- `rename` that needs a copy is `EXDEV`: another volume, or a directory of what lies below in one whose changes
  are kept apart (openkal clause 7.30). It was `EIO` or `ENOSYS`, on which no program copies.
- `st_ctim` is when the environment last changed the file, where the implementation tells it
  (`KAL_INFO_CHANGED`); it was the modification time, which a program sets.
- A file made with a mode that may be started may be (`open(path, O_CREAT, 0755)`), where the volume records it.
  The mode was ignored, so a program written by a linker, or copied by `std::filesystem::copy_file`, could not be
  started until something called `chmod`: a package that xlings moved between two mounts by copying had lost it.
- `symlink` to a directory makes a directory's link where the environment keeps two kinds (`KAL_FS_LINK_DIRECTORY`).
  On Windows it was a file's: what lay in the directory was reached through it, `stat` of it told of no directory,
  and `std::filesystem::is_directory` and a walk of the tree passed it by.

## What 0.31.3 changes

`realpath`, and `std::filesystem::canonical` through it, answer for every name beneath a volume
(`C:/...`). A name with a `.`, a `..` or a separator at its end went to musl's walk, whose one root is
`/`: it was taken for a name of the current directory, and the answer was `C:/here/C:/a`, or none.
libgit2 resolves the directory of each repository with a separator at its end, so no repository could
be opened or made in an image on Windows. What stands before a `..` is resolved, links followed, and its
last component taken away; a `.` and a separator at the end say that a directory stands before them.

## What 0.31.2 changes

An image places further images with openkal-ld ^0.9 (openkal-image 0.9.0), whose reader knows the
note of the openkal version an image needs (SPEC 12.5). Nothing a program observes changes.

## What 0.31.1 changes

`statfs`, and `statvfs` and `std::filesystem::space` through it, answer for the volume that holds the
name. They answered for the volume of the grant the name was resolved against, commonly `/`: a
directory on a volume of its own (`/data` on Android, a separate `/home`) was given the root volume's
capacity. An absent name is `ENOENT`, where it was answered too.

## What 0.31.0 changes (openkal 0.27)

openkal 0.27 converges the surface (its `docs/model.md` is the model, `docs/migration/0.27.md` the
names), and this library follows it; what a program sees of the C library does not change.

- **Releases, streams and properties are the core's.** A file, a directory, a process and a pipe's end
  are released with `kal_close`, a file's stream is `kal_stream_of`, and every capability word is
  `kal_props(KAL_IFACE_*)` --- operations every implementation has, so `port/src/okm_opt.h` no longer
  imports them weakly or keeps a stand-in for an absent interface's release.
- **Sockets are `openkal.conn`** in its stream shape (`port/src/okm_net.c`): `connect` and `listen` reach
  an endpoint through a `struct kal_place`, `getpeername` and `getsockname` are `kal_conn_endpoint`.
  Still imported weakly: a backend without the interface makes `socket` answer `EAFNOSUPPORT`.
- **`pipe` is `kal_process_pipe`**, its ends released as owned streams.
- **Each vector's strings are one allocation** (`port/src/okm_start.c`): the arguments and the
  variables a program was started with were copied one allocation per string, and where an allocation is
  a mapping of whole pages (openkal-svr4 on the System V kernel) a copy started with two thousand
  arguments ended for want of memory before `main`. The lengths are measured first.
- The implementations beneath are each the first written against 0.27: openkal-linux 0.28, -macos 0.25,
  -windows 0.24, -freebsd 0.3, -opensbi 0.11.

The sections below use the names of the openkal each version was written against.

## A program on macOS exports nothing (0.30.6)

A program over this library on macOS is linked with `-no_exported_symbols`. The
link line's premise is that this object format binds every reference to the
library that defined it, so the system's `malloc` and this library's coexist; a
weak definition is the exception, coalesced by the loader across every image that
exports one. The program's C++ `operator new` (the run-time above this library)
became the one a system framework called: openkal-macos loads Security.framework
to ask whether the keychain is locked (`openkal.secret`, 0.24.3), the framework
sent a message through CoreAnalytics on a dispatch worker, and that thread
allocated through the program's `operator new` into this library's `malloc`, on a
thread this library never started --- the program ended in `__okm_get_tp`
(measured through mcpplibs.os's hosted tests on aarch64-macos). With nothing
exported, a system image binds within the system's libraries and the program's
calls are bound when it is linked. CI reads a program built on macOS for it.

## Every argument and every variable a program was started with (0.30.5)

`main` is given every argument the program was started with, and `environ` every
variable. The two vectors were arrays of 256 and 512 entries filled from openkal's
`kal_env_arg` and `kal_env_var_at`, and a program started with more was given the
first 255 arguments and the first 511 variables, and nothing said so --- under
openkal 0.26, whose start is bounded by the system alone (clause 7.6). It was found
through mcpplibs.os's tests over openkal-platform 0.31.0 to 0.32.1: a program
started with 2004 arguments was given 255, while openkal itself answered 2004.
Each vector is now allocated for its count (`port/src/okm_start.c`), and a program
the environment gives no memory for what it was started with ends with that reason,
where a string that could not be copied used to end the vector there.
`examples/vectors` starts itself through `posix_spawn` with a thousand of each, and
CI starts its ok image through the runner the same way.

## Nothing beyond the three streams (0.30.4)

`posix_spawn_file_actions_addclosefrom_np(&fa, 3)` starts a program that holds
standard input, output and error and no other descriptor, the meaning the word has
in the C libraries that define it. A start conveys the directories this program
holds (0.27.0) as descriptors past the three; a program of another environment ---
a compiler, a shell --- does not read them and passes them on to what it starts.
After the action the start conveys no grant list at all, so neither a descriptor
nor a variable naming one reaches the program, and its environment is the one it
was given. `lowfd` other than 3 is `ENOSYS`: at or below two it would close a
standard position, which `addclose` already refuses, and above three it would keep
some grants and not others by a position no caller can name. The default does not
change: a program started without the action receives the directories, so an
openkal program started by a confined one is no less confined. `examples/grants`
starts `/bin/ls` and `/usr/bin/env` both ways.

## The system `uname` reports (0.29.7)

Built over a system's implementation (the hosted arrangement), `uname` reports
in `sysname` the system the program runs on, in that system's own spelling:
`Linux`, `FreeBSD`, `Darwin`, and, for systems with no `uname` of their own,
`Windows_NT`, `UEFI` and `MS-DOS`. It reported `openkal` on every system, so a
program that branched on the system's name took the wrong branch on FreeBSD. An
ok image reports `openkal`, since it runs on whichever system loads it. The
build program states the name from `MCPP_TARGET_OS` (`OKM_SYSNAME`); the posix
probe checks it on every row.

`release` remains this package's version. A program that reads it as a Linux
kernel version under `Linux` therefore sees 0.x, older than any kernel the
implementation runs on, and leaves off a facility it would enable from a version
onwards. That is the safe direction of the error.

## i386 (0.29.5)

**The target `i686-linux-musl`** (openkal 0.25.1, clause 5.5; openkal-linux
0.26.2). musl's `arch/i386` is vendored from 1.2.5 without `PAGESIZE`, and its
generated headers are `musl-generated/i386`. musl's `time_t` and `off_t` are
sixty-four bits there and its word is thirty-two, so three things changed in the
port:

- **The argument word is sixty-four bits** (`port/include/syscall_arch.h`) wherever
  `long` is narrower than that. A position or a size passed whole reaches the
  dispatcher whole; musl's public `syscall()` reads its arguments at the width
  they were passed and widens them (musl/PATCHES.md).
- **A time is read at the width its number states** (`okm_wide`). musl passes a
  time under the old numbers as two words whenever it fits and under the
  `_time64` numbers otherwise; a 20 ms sleep read in the wrong width slept for
  sixteen billion seconds. `clock_gettime` of a clock other than the two read
  directly asks the `_time64` number, whose record is musl's `struct timespec`.
- **The thirty-two bit table's forms of the calls are answered**: `_llseek`,
  `mmap2` (a position in pages), `truncate64`, `fstat64`, `fcntl64`, the
  `getuid32` family, `_newselect`; the futex bound is read only for a wait.

`setjmp` saves the six registers i386 preserves. Measured with openkal-linux
0.26.3 and openkal-llvm-runtime 0.20.2: a C program (a file past 4 GiB, threads,
the clocks, `posix_spawn`) and a C++23 program (`import std`, exceptions,
`std::jthread`, `std::format`, file streams); the examples `posix`, `link-stubs`,
`threads-cxx`, `threads-detached`, `stack-bounds`, `mmap`, `long-names`, `locks`,
`grants`, `process-identity`, `malloc-threads`, `strings`, `subprocess`
(Linux's arguments) and `net` with no failure, and `wordcount` agreeing with
`wc`.

**The i386 ok image (0.29.6)**, `i686-openkal` (openkal-platform 0.28.0,
openkal-image 0.6.3), is the image arrangement of `port/src/image` over the same
`arch/i386`. Its triple, `i386-unknown-none-elf`, has `int` as `wint_t`, so its
generated headers are `musl-generated/i386-none`. That record is shared with the
DOS row; the `alltypes.h` record of `musl-generated/i386` (Linux's `long`) was
not used. Measured: a C++23 image with `import std`, an exception across a frame
and `getenv` runs under an okrun built for `i686-linux-musl` on x86_64 Linux.

## A program's identifier, and its claim on the processors (0.24.0)

**`getpid` is the identifier the environment gives the program** (`kal_process_info`,
openkal 0.17). It was 1 in every program, so an identifier one program wrote where
another would read it --- a lock file's owner --- named the reader, and a lock
whose owner had died was never broken. A started program's identifier is the
environment's too, and a copy made by `fork` asks for its own. `kill(pid, 0)`,
`getsid` and `getpgid` of a program this one did not start ask openkal whether it
runs (`kal_process_open_id`); a signal to one is `EPERM`. Where the environment
cannot say, the numbers this library assigns are the answer, as before.

**The scheduling policies are a context's claim** (`kal_task_set_priority`,
openkal 0.19): `SCHED_OTHER`, `SCHED_BATCH` and `SCHED_IDLE` through
`pthread_setschedparam` and `sched_setscheduler`, and a nice value through
`setpriority` (zero, positive, 19). A real-time policy is `EPERM`; another
thread's policy is `EPERM`, because openkal sets the calling context's claim
only; a raise the environment refuses is `EACCES`.

**Each context's state is found through `kal_task_current`** --- `errno`, the
thread pointer, thread-specific data, and in an ok image every thread-local
variable, which is emulated --- so its cost is paid at every such access. 0.24.1
is built over openkal-macos 0.17.1, whose answer no longer costs a system call
(1.58 million calls in one `clangd --check`; clangd.okb on macOS arm64 had been
1.25 to 1.9 times slower than the native clangd, and as fast on Linux).

## Threads allocate together, and strings are compared a word at a time (0.25.0)

**Each thread keeps the small slots it frees** (the size classes up to 2032
bytes, at most sixteen of each) and takes them back without mallocng's lock; a
thread with none claims eight at once under one acquisition of the lock, and an
ending thread gives its slots back. mallocng served every allocation under its
one lock, so threads that allocate together ran one at a time: in an ok image a
malloc and free cost 38.5 ns on one thread and 521 ns on each of four, and
clangd.okb used less than one of four processors where the native clangd used
three. With the caches: 31 ns on one thread, 61 ns on each of four. A slot in a
cache is one mallocng counts as in use and whose bytes are the ones its own
`free` leaves, so taking it back is mallocng's reuse of a freed slot; a program
with one thread is served exactly as before. `musl/PATCHES.md` records the lines
this needs in mallocng and in the thread's record (`port/src/mallocng/okm_malloc_tc.c`).

**`memcmp` compares eight bytes at a time and `strlen` sixteen** (SSE2 on
x86_64; a word at a time, from the aligned word, elsewhere), where musl's own
compare a byte at a time; the two took 14 % of clangd.okb's time, most of it
matching command-line options. Every load is aligned to its size, so none
reaches a page the string does not (`port/src/okm_string.c`).

## The directories a hosted program was granted, on macOS (0.27.1)

Over openkal-macos 0.21.3. On that format initialisers run in link order, and
this library's own (`port/src/mach/early_init.c`), which reads the program's
directories, ran before the implementation had recorded the program's
environment where the hosted arrangement links this library ahead of it: a
program started with grants read the implementation's defaults instead, the
whole file system writable. The implementation now takes the environment from
the loader's record when it is asked first. Nothing in this library changes.

## The null device, a resolved name, and an image at its base (0.27.0)

`/dev/null` is this library's name on every environment, including one whose
preopens are volumes and hold no such file, and one whose program was granted
only some directories. Opening it gives a descriptor of the null device: a read
reports the end of input, a write is accepted in full, `fstat` and `stat` report a
character device (Linux's numbers, 1 and 3), `lseek` reports 0, `isatty` is false,
and `poll` reports it ready. A started program is given the environment's own
device at a position --- through a file action that opens `/dev/null`, and through
a descriptor of it duplicated there or held at the position by the caller --- as
`KAL_SPAWN_NULL_IN`, `_OUT` or `_ERR` (openkal 0.22, clause 7.15). An
implementation before openkal 0.22 does not claim the flags, and is given the
environment's file of that name where one is reachable, as before.

LLVM starts every program whose output it discards this way, and a language
server run as an image on Windows could start none of its module workers before:
the C library looked for the name among the volumes. `examples/subprocess`
observes each part above.

**The compiler's runtime on PE under clang is the graph's, and is required.**
The link names no runtime (`-nostdlib`); under GCC `build.mcpp` names GCC's own,
and under clang the routines a compiler emits calls to --- a stack probe, a
complex multiply --- are compiler-rt's, which `openkal-llvm-runtime` builds for
the target (the platform's hosted arrangement brings it). The manifest states it
as `[target.'cfg(all(windows, compiler = "llvm"))'] requires =
["mcpp:compiler-runtime=compiler-rt"]`, so a graph without it is refused before
anything is compiled, naming the layer, rather than failing at the link with
`___chkstk_ms` undefined. mcpp checks a requirement a layer decides from
2026.11.3.1.

**`realpath` asks the environment for the whole name** (openkal 0.23,
`kal_fs_resolved_name`), where musl asked of each component whether it is a
link: in a language server's session, 872 000 enquiries where the program of the
environment made 353 000. A name with a `.` or `..` component or a separator at
the end, an operation returning `kal_err_not_supported`, and a runner of openkal
0.22 (the name is referenced weakly) are answered by musl's walk as before;
`/dev/null` is answered with itself (`port/src/okm_realpath.c`, `musl/PATCHES.md`).
From 0.27.6 the port calls the optional operation directly, without a separate
directory-property enquiry. It preserves the operation's errors and still
resolves each name; it does not cache a path's answer.

**An image's `dlopen` places it at its base** where the image states one and the
implementation places memory where it is asked (`kal_exec_alloc_at`, weakly);
the image loader is libokld of openkal-image 0.4.3 (openkal-musl 0.27.3).
The Linux implementation is openkal-linux 0.24.1, which requires Landlock ABI 3
before claiming confinement of read-only grants and uses atomic accesses for
its ABI probe cache. The C library's own implementation is unchanged.

**A snapshot of an image's initialisers** (openkal-image 0.4.0,
`docs/snapshot.md` there): the library takes part, exporting the record
`__okrun_snapshot` and the entry `__okrun_snapshot_start`. While a runner runs
the initialisers for a snapshot (phase 1) the library brings up its memory and
nothing else --- the page, the first context's record, the descriptor table's
memory, the allocator --- and a named value read then is asked of the
environment for that one name and kept, which the runner records and compares
at every start. A start from the snapshot (phase 2) makes the snapshot's context
record its own context's, takes the arguments, the named values, the streams and
the directories, randomness and the stack's guard, and lets mimalloc draw its
randomness again; memory within the snapshot's arena is never given back to the
environment, which did not give it. A named value an initialiser set is reported
in phase 1 as what a snapshot cannot hold (`port/src/okm_start.c`, `okm.h`).

**A program gives on the directories it holds.** `posix_spawn` grants a started
program each of this program's directories, as the handles it holds --- whose
rights an implementation passes with them (openkal 0.23, `kal_fs_dir_attenuate`)
--- under their own names, the directory it runs in first, where the
implementation claims `KAL_PROCESS_PROP_GRANT_DIR`. A start that named none was
given the implementation's defaults, the whole file system, so a program given
read-only directories started programs that could write anywhere.
`examples/grants` observes it; the control (the grants left out) writes.

**A name beneath a volume is compared as its environment compares it.** On a
system whose absolute names begin with a volume (`C:`), a name is matched with
the directories the program holds without regard to case and with either
separator: an editor names `c:\Users\...` where the directory is `C:` or
`C:/Users/...`, and such a name reached none of them. `examples/image-names`
writes a file under one spelling and reads it under the other, as an image on
Windows.

**A held directory with less, at the program's request** (`<okm_preopen.h>`).
`okm_preopen_attenuate(name, flags, record)` replaces a directory the program
holds with the handle `kal_fs_dir_attenuate` derives from it --- read-only,
unchanging, recorded --- so that the names the program passes to `open`,
`stat` and the rest reach it; with `KAL_DIR_RECORDED` the record is opened for
appending before the directory has less and held until the program ends. A
language server's module worker records what it reaches of its directories so
that its caller can tell a header since added earlier on the search path
(mcppls-clangd). `examples/grants` observes an absent name asked about and a
file read in a started program's record.

**mimalloc's options from one pass.** mimalloc asks for each of its options by
name; the named values are now searched once for any `MIMALLOC_` name, and a
program that sets none is answered without a pass for each option.

**What the allocator keeps follows the program's resource preference** (openkal
0.23, `kal_env_resources`): memory a heap no longer uses is given back after
mimalloc's own delay (10 ms) when balanced, after a second for performance, and
at once for economy --- a default, which `MIMALLOC_PURGE_DELAY` states otherwise.

**The descriptor table is not written at the start.** A description's fields are
set when it is bound; writing all 1 024 at the start made the table's 340 KiB
resident before the first instruction, 85 of a language server's worker's 530
page faults.

## The image loader of openkal-image 0.3.1 (0.26.1)

An image's `dlopen` uses libokld of openkal-image 0.3.1, the release openkal-platform 0.21.1 names
(an okb member whose admission was remembered is admitted without reading it); nothing else changes.

## The allocator is mimalloc, memory is a region, and nothing waits by spinning (0.26.0)

**Two allocators, exactly one selected.** The default feature `malloc-mimalloc`
is mimalloc 3.6.1, and `malloc-mallocng` is musl's own with 0.25.0's per-thread
cache. mimalloc is not vendored: it is the index's `compat.mimalloc`, embedded
(`embed = true`) --- its sources as its description selects them are compiled
into this library with this library's flags, less `src/prim/prim.c`, the file
that chooses an operating system's primitives. `port/src/mimalloc` supplies those
primitives on openkal and the C library's allocation names over mimalloc. No
patch is applied to mimalloc; its configuration is three macros in the manifest:

| Macro | Why |
|---|---|
| `MI_TLS_MODEL_PTHREADS` | a thread's heap is found through a key of the thread's record, where this library keeps every per-thread value; the other models read a thread-local variable or a register this port does not own (`port/include/pthread_arch.h`) |
| `MI_PRIM_THREAD_ID`, `MI_NO_THREAD_POINTER` | a thread's identity is its record, for the same reason |
| `MI_PROFILE=0` | mimalloc's heap profiler writes files through a system's module list; a program on openkal is measured by okprof |

A thread's heap is given back through a key destructor, which musl runs when the
thread ends. A program that selects musl's allocator writes
`openkal-musl = { version = "0.26.0", default-features = false, features = ["posix", "image-builtins", "malloc-mallocng"] }`;
both selected, or neither, stops the build at `port/src/okm_malloc_choice.c` with
that spelling. `openkal-llvm-runtime`, which depends on this package without its
default features, names `malloc-mimalloc` itself.

**Anonymous memory is a region** (`openkal.region`, openkal 0.20;
`port/src/okm_region.c`). A mapping is a range reserved and backed at once,
which reads as zero without this library writing to it --- 0.25.0 obtained it
with `kal_alloc` and wrote a zero to every byte. `munmap` of a whole mapping
releases it; `MADV_FREE` lets a part's contents go (`kal_region_discard`), and
`MADV_DONTNEED` returns a part's backing and backs it again, after which it reads
as zero. One environment releases a reservation only whole, so `munmap` of a part
returns that part's backing and keeps its addresses until the whole is unmapped.
mimalloc's own memory is regions as well, reserved at the alignment it asks for.
Where the implementation provides no regions, memory is `kal_alloc`, as before.

**Positional transfers take no lock.** `pread`, `pwrite`, `preadv` and `pwritev`
are `kal_fs_read_at` and `kal_fs_write_at` (openkal 0.20): one call each, the
position neither used nor moved. Under a loader whose implementation predates
0.20 the names are null and the transfer is made of the position, as before.

**The descriptor table's lock is waited for, not spun on, and the environment is
asked outside it.** A context that finds the lock held sleeps on its word
(`kal_task_wait`); `open` opens the file before it takes the lock to give it a
descriptor, and what a `close` releases is closed after the lock is released, by
the context that closed it.

**Eight string and memory functions use the processor's vectors**: `memcpy`,
`memmove`, `memset`, `memcmp`, `memchr`, `strlen`, `strchr` and `strcmp`
(`port/src/okm_string.c`). On x86_64 the 32-byte (AVX2) or 16-byte (SSE2)
functions are chosen once, at the first call; AArch64 uses 16-byte (NEON) ones;
other processors go a word at a time. A short length is handled by overlapping
loads and no loop; a long one by four vectors an iteration. No load reaches a
page the arguments do not: `tools/check-strings.sh` compiles the file for the
build machine and checks every function against byte-at-a-time answers with
guard pages on both sides, for every variant.

**The monotonic and the wall clock are read directly** (`port/src/okm_clock.c`),
not through the system-call dispatcher.

**A child's use is reported.** `wait4` fills `struct rusage` with the ended
program's processor time and peak memory (`KAL_PINFO_MEMORY`, readable until the
handle is released), and `getrusage(RUSAGE_CHILDREN)` reports the totals of every
child waited for; `getrusage(RUSAGE_SELF)` reports this program's.

**A thread's emulated variable outlives the destructors that read it** (an ok
image, `port/src/image/okm_image.c`). Each variable is a key whose destructor
gave its storage back when the thread ended, and the C++ runtime's key that
runs `thread_local` destructors is created after the variable's, so musl, which
runs key destructors in key order, freed the storage first; under mimalloc,
which writes its free list into a freed block, the destructor read garbage. The
storage is now kept until the last round of destructors.

**An open directory has the identity of its name.** `fstat` of a directory asks
openkal about the directory's own name, `"."` (clause 7.12), and reports its kind,
times and identity; it reported a kind alone, so `st_dev` and `st_ino` were zero
and a program comparing the directory it holds with the one its name refers to
found them different.

**A normal mutex is waited for as the system's library waits for one.** A
contended lock marks the mutex and sleeps until it was free when marked, and an
unlock that finds the mark wakes one waiter; musl spun a hundred times first and
counted its waiters. Four contexts on one mutex took 383 ns a round against the
system's 177, and take 160 (`musl/PATCHES.md`).

**A name is read once on its way to an enquiry.** `stat` and `open` resolve an
absolute name that is already in its plain form without copying it twice and
pass its length on, and the structure is cleared in one store.

**A string of a few hundred bytes takes fewer tests.** `strlen` tests the first
vector alone, the next three together, and then blocks of four from the block
boundary behind the fourth; `strcmp` tests a vector once (the lanes of
`min(a, a == b)` that are zero), aligns the first string to its vector, and
crosses a page a word at a time; `memcmp` tests up to eight vectors together
below 256 bytes.

**A program opens as many files as `getrlimit` states.** The table of open files
holds one for each descriptor (`OKM_MAX_DESC` is `OKM_MAX_FD`, 1024); it held 512,
and the opens past it were refused while `getrlimit(RLIMIT_NOFILE)` stated 1024.

**`<stdatomic.h>` is supplied.** This package is compiled with `-nostdinc` and
publishes the flag, so the compiler's own copy was not on a C program's path; a
C11 program --- and the embedded allocator --- found no such file.

**What a measurement sees.** Where a loader profiles the program
(`openkal.prof`), the library registers its counters: allocations and their
bytes, releases, regions reserved, released, backed, returned and discarded,
waits for a lock or a condition, and waits for the descriptor table
(`port/src/okm_stat.h`). Nothing is registered, and nothing is counted, when
nobody measures.

**Measured against the system's own C library** with `bench/` --- the same
source built with the system's compiler and C library, above this library, and
as an ok image --- and divided by `tools/bench-compare.sh`, which continuous
integration runs on every host and reports. The gates are above this library:
a front end's workloads over openkal-llvm-runtime (L2) and the engine's
warm-prime (L3). Measured on Linux x86_64, hosted and built by GCC, three lines
of 69 exceed 1.15: `clock` (one call through openkal more than the system's
call into the kernel's page, about 2 ns), `memcmp` of 64 bytes misaligned
(0.2 ns) and four contexts opening and closing one file (the descriptor
table's lock).

## As the C library of an ok image (0.22.0)

For the target `<arch>-openkal` (openkal SPEC clause 12) this library is built
into an **ok image**: one artifact per architecture that `okrun` runs on
Linux, macOS and Windows. Nothing of an implementation is beneath it in the
image --- the loader holds the one implementation of the process and binds the
image's `kal_*` imports to it --- so the image form differs from the others in
four places, all in `port/src/image`:

| Item | The image form |
|---|---|
| entry | `int ok_main(void)`, the entry SPEC 12.2 names: the library comes up (if its prioritised constructor has not already brought it up), `main` runs, then the `atexit` handlers and the flush of every stream; the loader runs the finalisers and ends with the status |
| thread-local storage | emulated (SPEC 12.2): `__emutls_get_address` keeps each variable under a key of this library's own |
| `dlopen`, `dlsym`, `dladdr`, `dlclose`, `dlerror` | over libokld (`openkal-ld`), filled from `openkal.exec`; a placed image's `kal_*` imports are bound through a table of every name of `SURFACE.txt`, held weakly so that it requires no interface (SPEC 12.4), then to this image's exports and to images placed with `RTLD_GLOBAL` |
| `dl_iterate_phdr` | this image, then every placed one, so an unwinder finds each image's frames |

The compiler-rt builtins come from `llvm.compiler-rt-builtins` (22.1.8.6), built
with the image's flags, behind the default feature `image-builtins`: on AArch64
a `long double` is 128 bits and `printf` reaches its routines. A package that
supplies the layer itself (`openkal-llvm-runtime`) depends on this one with
`default-features = false`, since a build has one compiler runtime. `examples/image-dlopen` and
`examples/image-early-constructor` are built once on Linux for both
architectures and run through `okrun` on four systems in CI.

### Optional interfaces asked at run time (0.29.6)

An image is built once and run by a loader on the implementation of whatever
machine runs it, a firmware among them. In the image form `openkal.fs`,
`openkal.process` and `openkal.task` are therefore asked at run time
(`OKM_HAS_FS=2`, `OKM_HAS_PROCESS=2`, `OKM_HAS_TASK=2`, `port/src/okm_opt.h`):
each of their names is imported weakly (SPEC 12.4), the call reaches it where it
is bound and the answer of the build without the interface where it is not ---
`ENOSYS`-class errors, one execution context, no files. The image's requirements
then name only what it calls unconditionally. An image of `import std` that uses
neither files nor processes nor threads requires `openkal.abort`, `openkal.env`,
`openkal.memory`, `openkal.stream` and `openkal.time` (with openkal-llvm-runtime
0.20.3; measured: 21 strong imports, 84 weak). Without `openkal.region` the
allocator's memory is backed whole at once, so an arena is 16 MiB rather than
mimalloc's gibibyte (`okm_mimalloc_prim.c`). The libraries built for a known
implementation are unchanged.

### UEFI, and the PE container (0.29.6)

`x86_64-uefi` (a platform's row, PE) is served as Windows is: what the port needs
for the container --- the Microsoft x64 convention's `jmp_buf`, the initialisers'
list, the object-format shims, the compiler-rt requirement --- is selected by
`cfg(object-format = "pe")` (mcpp 2026.11.13.1), the record in
`musl-generated/x86_64-pe` and the private define `OKM_TARGET_PE`. Windows's own
parts (openkal-windows, its entry `okw_start`, the `.exe` retry, its link words)
stay under `cfg(windows)`. On UEFI the implementation is openkal-uefi with
`standalone`, whose `efi_main` hands the program to `__libc_start_main`.

Where the implementation beneath states the interfaces it provides, the optional
ones are taken from it: `cfg(not(interface = "openkal.fs"))` and its two
siblings define `OKM_HAS_FS=0`, `OKM_HAS_PROCESS=0` and `OKM_HAS_TASK=0`
(openkal-uefi provides none of the three). Measured: `import std` with
`std::println` and `std::ranges::sort`, built for `x86_64-uefi` with
openkal-llvm-runtime 0.20.3, is a 1.2 MB EFI application that prints and returns
its status under OVMF in 0.8 s.

Without `openkal.region` the allocator's memory is backed when it is reserved,
and the operating-system layer of mimalloc (port/src/mimalloc) states three
consequences. A reservation is cleared when it is made, because mimalloc reads
reserved memory as zero on its first commit (its page map stores into it
unread; under OVMF, whose pool holds a fill pattern, the first page registered
faulted). An arena is the smallest mimalloc admits, 32 MiB, rather than a
quarter of 1 GiB. The alignment mimalloc states (256 MiB for an arena) is passed
to `kal_alloc` and recorded for `kal_free`, so that an implementation able to
place memory at an alignment (openkal-uefi 0.10.0 places pages) takes no more
than the size; one that is not is asked at the page, and mimalloc aligns within
a larger part. Measured: an ok image carried by a UEFI application (two
allocators, each with one arena) runs under OVMF with 1 GiB or more.

### DOS (0.29.6; technical experiment only)

`i686-dos-musl` (a platform's row, an ELF32 i386 executable behind the stub of
openkal-dos) is served on openkal-dos with `standalone`, whose `okdos_entry`
hands the program to `__libc_start_main`. The row is compiled for
`i386-unknown-none-elf`, where `wint_t` is `int`, so its record is
`musl-generated/i386-none` (shared with the i386 ok image), and the allocator is
musl's own (`malloc-mallocng`): DPMI memory is a machine's few megabytes, which
mimalloc's arenas do not fit. openkal-dos provides `openkal.fs` and neither
`openkal.process` nor `openkal.task`, so files are the C library's
(`OKM_HAS_FS=1`) and processes and threads are absent, as on UEFI. Measured under
DOSBox Staging with CWSDPMI: a C++23 program with `import std`,
`std::ranges::sort`, `std::println`, an exception crossing a frame,
`std::this_thread::sleep_for` and `getenv` prints and returns its status, and one
with `std::filesystem` and `std::fstream` writes, appends, reads, renames, lists,
resizes and removes files and directories.

## OpenKal 0.26 dependency group

Version 0.30.1 names UEFI 0.13 and DOS 0.3, which provide `openkal.process`: a
started program runs to its end before the start returns (OpenKal clause 7.19),
through `LoadImage` and `StartImage` on the firmware and EXEC on DOS. The port
takes the interface from the implementation's statement, so `posix_spawn` and
`waitpid` start and wait for a program on both rows with the same sources; the
C library is unchanged.

Version 0.30.0 selects OpenKal 0.26 and its implementations: Linux 0.27, macOS
0.24, Windows 0.23, FreeBSD 0.2, UEFI 0.12, DOS 0.2 and OpenSBI 0.10, and places
further images with openkal-ld ^0.7 (openkal-image 0.7.0). OpenKal 0.26 bounds a
start by the environment alone and states what an observation of a unit answers;
the C library is unchanged.

## OpenKal 0.25 dependency group

Version 0.29.6 asks for `openkal.fs`, `openkal.process` and `openkal.task` at run
time in an ok image, sizes the allocator's arenas for memory that is backed at
once, takes the optional interfaces from the implementation's statement, and
serves UEFI by the PE container (above); it requires mcpp 2026.11.13.1.

Version 0.29.5 names openkal-linux ^0.26.3, whose processor time on i386 is read
through the sixty-four bit clock, and adds i386 (above).

Version 0.29.4 names openkal-windows ^0.21.1. 0.29.3 named ^0.22.1, the first
release with the handle correction, and so left the line the rest of the family
is on: openkal-run names openkal-windows ^0.21.0 and mcpplibs.os bounds it below
0.22, and a build that held either beside this C library on Windows was refused.
The correction is released on the 0.21 line as 0.21.1, and this version names
it. Nothing else differs from 0.29.3.

Version 0.29.3 delivers what a readiness enquiry held together with what else has
arrived, for every call that delivers it. `poll` and `select` answer for a
connection by taking one byte and holding it. `read` returned that byte with the
rest of what had arrived; `recv`, `recvfrom` and `recvmsg` returned the byte alone,
so a program that polls before each `recv` took a stream one byte per wakeup:
1000 calls for 1000 bytes sent in one, where `read` and a kernel's socket take one
(#52). The delivery is one function, `okm_take_ahead`, which both paths call.
`examples/net` sends a thousand bytes and counts the calls through `poll` and
`recv`, and through `poll` and `recvmsg` with two buffers. This version also names
openkal-linux ^0.26.1, openkal-macos ^0.23.1 and openkal-windows ^0.22.1, which
retire a handle before closing it (openkal-linux#53): above this C library a file
opened while another thread closed a socket had its reads and writes reach
descriptor 0.

Version 0.29.2 places further images with openkal-ld ^0.6 (openkal-image 0.6.0,
whose members share one version); the loader itself is unchanged.

Version 0.29.1 names openkal-freebsd ^0.1, standalone, on FreeBSD, as Linux's
and macOS's implementations are named, and links a program above it statically,
as on Linux. The rows `x86_64-freebsd-musl` and `aarch64-freebsd-musl` are this
C library over that implementation.

Version 0.29.0 selects OpenKal 0.25, Linux 0.26, macOS 0.23, Windows 0.21 and
OpenSBI 0.9.

**A program is looked for by the system's conventions.** `execvp`, `execvpe`,
`execlp` and `posix_spawnp` search the PATH through one function, which takes
the list separator and the program suffixes from the system the implementation
names (`kal_env_system`, openkal clause 11 entry 30). Where it is `windows`, PATH
is split on a semicolon, a name holding a backslash or a volume is not searched
for, and in each entry a name that carries a suffix is tried as given and a name
without one with each suffix `PATHEXT` lists, in its order (`.COM;.EXE;.BAT;.CMD`
where it is not set), as Windows' command interpreter searches. Every
other system keeps POSIX's colon and no suffix. Until 0.29.0 the entries were
split on a colon everywhere, and musl's own `execvp` is now replaced too, so the
two ways of searching agree.

**`link` and `linkat` give a file a second name** (`kal_fs_hard_link`, openkal
0.25), with no flags: a final link of the first name receives the second name
itself, and `AT_SYMLINK_FOLLOW` or any other flag is `EINVAL`. A directory is
`EPERM`, two volumes are `EXDEV`, a volume that keeps one name per file
(`KAL_FS_PROP_HARD_LINKS` not claimed) is `ENOTSUP`, and a name that is taken is
`EEXIST`. They reported `ENOSYS` before.

**The arrangement is stated:** `requires = ["mcpp:kernel-abi=openkal"]`. An
engine that checks that the requirements of the layers form no circle (mcpp
2026.11.10.1, `layer-cycle`) refuses a kernel-abi written above a C library
placed beneath this one; the hosted and standalone arrangements name an
implementation and resolve as before.

## OpenKal 0.24 dependency group

Version 0.28.1 keeps a directory's absolute name whole at any length. A name
of 512 bytes or more was kept truncated, and a relative name opened through
the directory's descriptor was resolved against the truncated prefix
(mcpplibs/openkal-musl#83). A name that cannot be kept now leaves the
directory's name unknown: names beneath it are resolved through its handle,
an ascending name is refused, and `fchdir` to it reports `ENOMEM`. The
`long-names` probe covers names across the boundary, relative creation,
`fstatat`, `renameat`, ascent, `fchdir`, a decoy named by the truncated prefix,
and removal through descriptors. The dependencies are compatible ranges.

Version 0.28.0 selects OpenKal 0.24, Linux 0.25, macOS 0.22, Windows 0.20
and image bindings 0.5. The C library retains its existing POSIX surface and
allocator choices. Declared process units are supplied by the kernel-ABI
implementation or image runner beneath it.
