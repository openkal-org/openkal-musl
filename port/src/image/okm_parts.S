/* THE PARTS OF THE LIBRARY THAT AN IMAGE HOLDS (port/src/okm_parts.h): those something
 * in it uses.
 *
 * A part has a mark, and an entry in the table of parts that belongs to the mark
 * (SHF_LINK_ORDER): the link discards what nothing refers to, and discards the entry,
 * and so the part, with the mark. The mark refers to a mark of all, to which the
 * library's own initialiser and finaliser belong in the same way. An image that uses no
 * part has neither.
 *
 * THE INITIALISER IS THE FIRST OF THE IMAGE'S. The loader runs them before the entry
 * (SPEC 12.3), so an object of the program's allocates, formats and reads the
 * environment before `ok_main'; and the C++ run-time constructs the standard streams at
 * priority 100, the first an application may state being 101, whose locale needs this
 * library. The number sorts it before them, and what belongs to a mark before the rest.
 * The finaliser is the last, for they run from the end of their array to its start. */
#include "../okm_parts.h"

	.set	.Lorder, 0

	.macro	okm_part name
	.section .rodata.__okm_uses_\name, "a", %progbits
	.globl	__okm_uses_\name
	.hidden	__okm_uses_\name
__okm_uses_\name:
	.reloc	., BFD_RELOC_NONE, __okm_uses_a_part
	.byte	.Lorder
	.section okm_parts, "ao", %progbits, __okm_uses_\name
	.p2align 2
	.hidden	__okm_\name
	.long	.Lorder
	.long	__okm_\name - .
	.set	.Lorder, .Lorder + 1
	.endm

	.section .rodata.__okm_uses_a_part, "a", %progbits
	.hidden	__okm_uses_a_part
	.globl	__okm_uses_a_part
__okm_uses_a_part:
	.byte	0

	.section .init_array.00001, "awo", %init_array, __okm_uses_a_part
	.p2align 3
	.hidden	__okm_image_starts
	.dc.a	__okm_image_starts

	.section .fini_array.00000, "awo", %fini_array, __okm_uses_a_part
	.p2align 3
	.hidden	__okm_image_ends
	.dc.a	__okm_image_ends

#define OKM_PART(name) okm_part name;
	OKM_PARTS(OKM_PART)

	.section .note.GNU-stack, "", %progbits
