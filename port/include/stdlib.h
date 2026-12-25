/* AN ALLOCATION FUNCTION A PROGRAM DEFINES ITSELF SERVES THE WHOLE OF ITS PROCESS (0.32.0).
 *
 * In the program it replaces this library's by the link; and in the images the program
 * uses by the loader, where a definition that is weak gives way to one the program exports
 * (openkal-image, docs/images.md). A platform compiles a program with hidden names, so what
 * is declared here is declared visible, as a C++ compiler declares `operator new': a program
 * that defines one of these exports it. A call is as it was, and a program that defines none
 * exports none. <malloc.h> says the same; a unit of this library, neither. */
#if defined(__ELF__) && !OKM_MUSL_INTERNAL
#pragma GCC visibility push(default)
#include_next <stdlib.h>
#pragma GCC visibility pop
#else
#include_next <stdlib.h>
#endif
