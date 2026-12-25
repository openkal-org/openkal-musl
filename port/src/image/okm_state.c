/* THE LIBRARY'S STATE THAT A PART BRINGS UP, WHERE AN IMAGE HOLDS THE PARTS IT USES
 * (port/src/okm_parts.h): whatever refers to one of these uses the part. In place of
 * musl's src/internal/libc.c, src/env/__environ.c and src/env/__stack_chk_fail.c.
 *
 * Each is in a section of its own, from which a relocation that changes nothing refers
 * to the part's mark, as OKM_USES does from a function. */
#include "../okm.h"

#include <stdint.h>
#include "libc.h"

#define SECTION(name) ".data.okm." #name
#define BROUGHT_UP_BY(part, name)                                                          \
	__asm__(".pushsection " SECTION(name) ", \"aw\", %progbits\n"                           \
	        "\t.reloc ., BFD_RELOC_NONE, __okm_uses_" #part "\n\t.popsection");             \
	__attribute__((__section__(SECTION(name))))

BROUGHT_UP_BY(machine, libc) struct __libc __libc = { 0 };
size_t __hwcap;

BROUGHT_UP_BY(environment, environ) char** __environ = 0;
weak_alias(__environ, ___environ);
weak_alias(__environ, _environ);
weak_alias(__environ, environ);

BROUGHT_UP_BY(environment, progname) char* __progname = 0;
BROUGHT_UP_BY(environment, progname_full) char* __progname_full = 0;
weak_alias(__progname, program_invocation_short_name);
weak_alias(__progname_full, program_invocation_name);

/* THE GUARD IS A VARIABLE OF THE IMAGE (openkal-platform: -mstack-protector-guard=global),
 * and is not in a context's record as well. A frame that does not hold it any more
 * ends the program saying so. */
BROUGHT_UP_BY(guard, guard) uintptr_t __stack_chk_guard = 0;

__attribute__((__no_stack_protector__)) void __okm_guard(enum okm_event what)
{
	if (what != OKM_STARTS && what != OKM_RESUMED) return;
	uintptr_t value;
	__okm_random(&value, sizeof value);
	/* The second byte is zero, so that no string function reads the rest or writes it
	 * back (musl, src/env/__stack_chk_fail.c). */
	if (sizeof value == 8) ((unsigned char*)&value)[1] = 0;
	__stack_chk_guard = value;
}

_Noreturn void __stack_chk_fail(void)
{
	static const char m[] = "openkal-musl: a function wrote beyond an array of its own on the stack\n";
	kal_abort(m, sizeof m - 1);
}
hidden void __stack_chk_fail_local(void);
weak_alias(__stack_chk_fail, __stack_chk_fail_local);
