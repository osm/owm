#ifndef OWM_IMAGE_H
#define OWM_IMAGE_H

#include <X11/Xlib.h>

/* Initialize to zero. Owns pixmap, optional mask, and allocated XPM colors. */
struct wm_image {
	Pixmap		pixmap;
	unsigned char	*rgba;
	unsigned int	source_width, source_height;
	Pixmap		mask;
	unsigned int	width;
	unsigned int	height;
	unsigned long	*pixels;
	int		pixel_count;
};

/* Replaces existing contents. Free before closing the WM display. */
int	wm_image_load(struct wm_image *, const char *, unsigned int);
/* Blend owned PNG data into the cached pixmap after loading or moving. */
void		wm_image_blend(struct wm_image *, Pixmap, int, int);
unsigned int	wm_image_channel(unsigned long, unsigned long);
/* Resizes artwork and mask atomically. Failure leaves the image unchanged. */
int	wm_image_resize(struct wm_image *, unsigned int, unsigned int);
void	wm_image_free(struct wm_image *);

/* These return an owned pixmap. Release with XFreePixmap. */
Pixmap	wm_image_cover_png(const char *, unsigned int, unsigned int,
	unsigned long);
Pixmap	wm_image_from_rgba(const unsigned char *, unsigned int, unsigned int,
	unsigned long, unsigned int, unsigned int *, unsigned int *, int);
Pixmap	wm_image_load_file(const char *, unsigned long, unsigned int,
	unsigned int *, unsigned int *, int);

#endif
