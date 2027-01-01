# openkal-musl

musl 1.2.5 redirected onto [openkal](https://github.com/openkal-org/openkal). The specification
claims that porting one C library makes the software above it run on every implementation; this
package is that port, so the claim can be checked rather than repeated.

```toml
[dependencies]
openkal-musl = "^0.32.0"          # a C program

[build]
cxx_runtime = "host-coupled"      # a C program: the build tool embeds no C++ runtime of its own
```

A **C++ program names the runtime instead**, and the C library arrives with it (naming both is an
error, not a redundancy):

```toml
[dependencies]
openkal-llvm-runtime = "^0.23.0"  # carries openkal-musl 0.32
```

Most programs reach both through [openkal-platform](https://github.com/openkal-org/openkal-platform),
whose version group states them as the `c-abi` and C++ layers.

| | |
|---|---|
| Release | 0.32.5, for the openkal 0.27 family |
| Beneath it | openkal ^0.27, and the implementation it needs, which it names itself: Linux ^0.28, macOS ^0.25, Windows ^0.24, FreeBSD ^0.3, UEFI ^0.14, DOS ^0.4, OpenSBI ^0.11, openkal-ld ^0.10 for an image |
| Presents | POSIX on every target, Windows included (`__unix__`, no `_WIN32`; LP64; 32-bit `wchar_t`), stated in the manifest's `[c-abi]` |
| Allocator | mimalloc (`malloc-mimalloc`), or musl's own (`malloc-mallocng`) |

## What runs above it

`examples/` assert POSIX, sockets and datagrams, starting programs, signals, identity, locks, threaded
allocation, strings and `wc`, each written so that it can fail; and
[mcpplibs/sbase](https://github.com/mcpplibs/sbase) builds all 97 suckless base utilities, sources
unmodified. What is absent is refused: an operation a backend declines reports `ENOSYS`, and
`OPENKAL_MUSL_TRACE=enosys` names each missing one on the standard error stream, once.

## Documentation

[Design notes](docs/design.md): the C environment presented, what was changed in musl, what a program
gets and what it does not, verification. [This C library in an ok image](docs/images.md): the parts an
image holds, its beginning and end, threads and processes that are another program's, `dlopen`.
[Changes](docs/changes.md): what each release changed.

## License

The port is Apache-2.0. The vendored musl sources under `musl/` are MIT; `musl/COPYRIGHT` is unchanged.
