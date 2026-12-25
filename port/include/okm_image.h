/* What outlives a call keeps the image it came from (openkal-musl 0.32.0).
 *
 * An ok image may be closed while the program goes on, and a thread, an exception or
 * an object with a destructor that is still there names code of the image it was made
 * in. Whoever keeps such a thing holds that image for as long:
 *
 *     void* held = okm_image_hold(address);    the image the address lies in stays
 *     okm_image_let_go(held);                  as far as this hold is concerned, no more
 *
 * This library does so for the function a thread begins in and for a thread-local
 * object; a C++ run-time does for an exception. Letting go may end the image, and run
 * what it does then, on the calling thread.
 *
 * Null stands for nothing to let go: what lies in no image that could be closed, as
 * everything in a program of another form. */
#ifndef OKM_IMAGE_H
#define OKM_IMAGE_H

#ifdef __cplusplus
extern "C" {
#endif

void* okm_image_hold(const void* address);
void  okm_image_let_go(void* held);

#ifdef __cplusplus
}
#endif

#endif
