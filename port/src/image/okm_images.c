/* THE IMAGES OF THE PROCESS, AS A PROGRAM ASKS FOR THEM (0.32.0): `dlopen' and its
 * family, over the loader's own operations (openkal-image, oki.h).
 *
 * This library had a loader of its own, which knew nothing of the images `okrun' had
 * loaded: a plugin whose C++ run-time was in the process already was refused for the
 * want of it, or brought a second. The process has one loader, and it is asked.
 *
 * A name with a separator is a file's, beneath the directory the program works in. A
 * name without one is looked for as the loader looks for what an image needs: among
 * the images the process holds, those the program carries, beside the program, in its
 * `lib/<arch>/' and `lib/', and in OKRUN_PATH.
 *
 * A PROGRAM THAT USES THESE NEEDS A LOADER THAT OFFERS THEM, and one that does not
 * refuses it before any of it runs: `oki_open' and what only these functions call are
 * imported as names that have to be there. What every program refers to is imported
 * weakly, here as elsewhere --- one reference that is not weak makes the name such for
 * the whole link, even one in a function the link discarded. */
#define _GNU_SOURCE
#include "../okm.h"

#include <dlfcn.h>
#include <fcntl.h>
#include <limits.h>
#include <link.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <oki.h>

extern __typeof(oki_containing) oki_containing __attribute__((__weak__));
extern __typeof(oki_hold)       oki_hold       __attribute__((__weak__));
extern __typeof(oki_close)      oki_close      __attribute__((__weak__));
extern __typeof(oki_each)       oki_each       __attribute__((__weak__));

/* What went wrong last on this thread, which `dlerror' says once. In place of musl's
 * src/ldso/dlerror.c, which keeps it in the thread's record, for every program and whether
 * or not it uses these. */
static _Thread_local struct { int said; char text[512]; } g_failed;

static void failed(const char *format, ...)
{
	va_list with;
	va_start(with, format);
	vsnprintf(g_failed.text, sizeof g_failed.text, format, with);
	va_end(with);
	g_failed.said = 1;
}

char *dlerror(void)
{
	if (!g_failed.said) return 0;
	g_failed.said = 0;
	return g_failed.text;
}

/* What `dlopen' of no name answers: the program. */
static char g_program;

void *dlopen(const char *name, int mode)
{
	if (!name) return &g_program;
	char at[PATH_MAX], why[512];
	if (strchr(name, '/') || (name[0] && name[1] == ':')) {
		if (okm_absolute(AT_FDCWD, name, at, sizeof at) != 0) {
			failed("Error loading shared library %s: its name is too long", name);
			return 0;
		}
		name = at;
	}
	const unsigned flags = (mode & RTLD_GLOBAL ? OKI_GLOBAL : 0u) | (mode & RTLD_NOLOAD ? OKI_HELD : 0u);
	struct oki_image *image = 0;
	if (oki_open(name, flags, &image, why, sizeof why) != 0) {
		failed("%s", why);
		return 0;
	}
	if (mode & RTLD_NODELETE) oki_hold(image);
	return image;
}

static int is_it(const struct oki_entry *e, void *image) { return e->image == image; }

static int held(void *image)
{
	if (oki_each(is_it, image)) return 1;
	failed("Invalid library handle %p", image);
	return 0;
}

int dlclose(void *handle)
{
	if (handle == &g_program) return 0;
	if (!held(handle)) return -1;
	oki_close(handle);
	return 0;
}

/* RTLD_NEXT is what the caller's image would find had it no definition of its own.
 * RTLD_DEFAULT is the program's: the program, what it needs, and what was opened with
 * RTLD_GLOBAL. In a program of the system there is no image that is the program, and
 * the caller's is asked. */
__attribute__((__noinline__)) void *dlsym(void *restrict handle, const char *restrict name)
{
	struct oki_image *const caller = oki_containing(__builtin_return_address(0));
	void *at = 0;
	if (handle == RTLD_NEXT) {
		struct oki_image *needed;
		for (unsigned i = 0; !at && (needed = oki_needed(caller, i)) != 0; i++) at = oki_find(needed, name);
	} else if (handle == RTLD_DEFAULT || handle == &g_program) {
		at = oki_find(0, name);
		if (!at && handle == RTLD_DEFAULT) at = oki_find(caller, name);
	} else if (held(handle)) {
		at = oki_find(handle, name);
	} else {
		return 0;
	}
	if (!at) failed("Symbol not found: %s", name);
	return at;
}
#if _REDIR_TIME64
/* Where times had thirty-two bits once, <dlfcn.h> gives it the name musl has for a program
 * of sixty-four, and does so only where the types were seen before it: a unit asks for
 * either. (The definition above has that name, for this unit has seen them.) */
extern void *dlsym_as_declared(void *restrict, const char *restrict) __asm__("dlsym") __attribute__((__alias__("__dlsym_time64")));
#endif

/* --- an address ------------------------------------------------------------------ */

struct looked_for { Dl_info *info; const char *address; struct oki_image *image; };

/* The nearest of the names an image exports, at or before the address. */
static void nearest(const struct oki_entry *e, const struct looked_for *w)
{
	const char *const base = e->base;
	const ElfW(Phdr) *p = e->headers;
	const ElfW(Dyn) *d = 0;
	for (unsigned i = 0; i < e->count; i++) if (p[i].p_type == PT_DYNAMIC) d = (const void *)(base + p[i].p_vaddr);
	const ElfW(Sym) *symbols = 0;
	const char *strings = 0;
	const ElfW(Word) *hash = 0;
	for (; d && d->d_tag != DT_NULL; d++) {
		const void *const what = base + d->d_un.d_ptr;
		if (d->d_tag == DT_SYMTAB) symbols = what;
		else if (d->d_tag == DT_STRTAB) strings = what;
		else if (d->d_tag == DT_HASH) hash = what;
	}
	if (!symbols || !strings || !hash) return;
	const ElfW(Sym) *best = 0;
	for (ElfW(Word) i = 1; i < hash[1]; i++) {
		const ElfW(Sym) *const s = symbols + i;
		if (s->st_shndx == SHN_UNDEF || !s->st_value) continue;
		const char *const at = base + s->st_value;
		if (at > w->address || (s->st_size && w->address >= at + s->st_size)) continue;
		if (!best || s->st_value > best->st_value) best = s;
	}
	if (!best) return;
	w->info->dli_sname = strings + best->st_name;
	w->info->dli_saddr = (void *)(base + best->st_value);
}

static int describe(const struct oki_entry *e, void *ctx)
{
	const struct looked_for *const w = ctx;
	if (e->image != w->image) return 0;
	w->info->dli_fname = e->name;
	w->info->dli_fbase = e->base;
	w->info->dli_sname = 0;
	w->info->dli_saddr = 0;
	nearest(e, w);
	return 1;
}

int dladdr(const void *address, Dl_info *info)
{
	struct looked_for w = { info, address, oki_containing(address) };
	return w.image != 0 && oki_each(describe, &w) == 1;
}
