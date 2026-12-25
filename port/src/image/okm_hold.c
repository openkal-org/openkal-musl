/* AN IMAGE STAYS WHILE SOMETHING OF IT IS THERE (okm_image.h; openkal-image,
 * docs/images.md). A loader of before never lets an image go that something may still
 * use, for it has none of these names. */
#include <okm_image.h>
#include <oki.h>

extern __typeof(oki_containing) oki_containing __attribute__((__weak__));
extern __typeof(oki_hold)       oki_hold       __attribute__((__weak__));
extern __typeof(oki_close)      oki_close      __attribute__((__weak__));

void* okm_image_hold(const void* address)
{
	if (!oki_containing || !oki_hold || !oki_close) return 0;
	struct oki_image* const image = oki_containing(address);
	if (image) oki_hold(image);
	return image;
}

void okm_image_let_go(void* held) { if (held) oki_close(held); }
