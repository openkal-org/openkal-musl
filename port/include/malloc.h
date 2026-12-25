/* What a program defines itself of these is visible to the images it uses: <stdlib.h> says why. */
#if defined(__ELF__) && !OKM_MUSL_INTERNAL
#pragma GCC visibility push(default)
#include_next <malloc.h>
#pragma GCC visibility pop
#else
#include_next <malloc.h>
#endif
