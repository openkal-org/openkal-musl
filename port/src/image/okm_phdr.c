/* `dl_iterate_phdr' in a program of ok images: every image of the process, which the
 * loader lists (openkal-image, oki.h). An unwinder asks it for the tables of the code a
 * frame is in, so a program that throws has it whether or not it opens an image; a
 * loader of before does not offer the list, and this image is then the one there is. */
#define _GNU_SOURCE
#include "../okm.h"

#include <link.h>
#include <string.h>
#include <oki.h>

extern __typeof(oki_each) oki_each __attribute__((__weak__));
extern const ElfW(Ehdr) __ehdr_start __attribute__((__weak__));

struct listing { int (*each)(struct dl_phdr_info *, size_t, void *); void *data; };

static int one(const struct oki_entry *e, void *ctx)
{
	const struct listing *const l = ctx;
	struct dl_phdr_info info = {
		.dlpi_addr = (ElfW(Addr))e->base, .dlpi_name = e->flags & OKI_IS_PROGRAM ? "" : e->name,
		.dlpi_phdr = e->headers, .dlpi_phnum = (ElfW(Half))e->count,
		.dlpi_adds = e->arrived, .dlpi_subs = e->left,
	};
	return l->each(&info, sizeof info, l->data);
}

int dl_iterate_phdr(int (*each)(struct dl_phdr_info *info, size_t size, void *data), void *data)
{
	if (oki_each) {
		struct listing l = { each, data };
		return oki_each(one, &l);
	}
	const ElfW(Ehdr) *const file = &__ehdr_start;
	if (!file) return 0;
	const ElfW(Phdr) *const headers = (const void *)((const char *)file + file->e_phoff);
	struct dl_phdr_info info = {
		.dlpi_addr = (ElfW(Addr))file, .dlpi_name = "", .dlpi_phdr = headers, .dlpi_phnum = file->e_phnum, .dlpi_adds = 1,
	};
	for (int i = file->e_phnum - 1; i >= 0; i--)
		if (headers[i].p_type == PT_LOAD) info.dlpi_addr = (ElfW(Addr))file - headers[i].p_vaddr;
	return each(&info, sizeof info, data);
}
