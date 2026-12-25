/* WHAT A LIBRARY FOR SEVERAL IMAGES REQUIRES OF ITS LOADER (0.32.0).
 *
 * An image that holds this library itself does without what a loader of before has
 * not, so every reference to such an operation is weak, and the image runs there. A
 * library several images use cannot do without one: nobody else tells it that a
 * thread of a program of the system ends, or that the program does. Here the
 * operation is one that has to be there, and a loader without it says so by name.
 *
 * It is a part of the library's own link alone. An image that takes these objects
 * from an archive refers to nothing of this one, and is held to nothing. */
#if OKM_EXPORTED
#include <oki.h>

__attribute__((__used__, __retain__)) static const void* const required[] = { (const void*)&oki_at_end };
#else
typedef int nothing_is_required;
#endif
