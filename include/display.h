#ifndef DISC_EXAMPLE_DISPLAY_H
#define DISC_EXAMPLE_DISPLAY_H

/* Our tiny 360x360 example renderer, not part of libdisc_hw. */
void screen_clear(void);
/* Wipe the physical framebuffer immediately (blank), without touching the
 * in-memory image. Used to blank a stale frame from a previous boot as the
 * very first action, before any slow work. Returns 0 on success. */
int fb_clear(void);
/* Centered 5x7 ASCII, uppercase, RGB color 0xRRGGBB. Keep within the circle. */
void screen_text(int center, int top, int scale, unsigned color, const char *s);
/* Render a 5x7 ASCII string (scale 2) into a caller-provided wide pixel
 * buffer (each 32-bit word = one 2px screen column, 7-bit glyph bitmap) for
 * use as a marquee source. Returns words written. */
int screen_text_buf(unsigned *buf, int bufw, const char *s);
/* Blit a width-window of an off-screen text buffer (packed 32-bit pixels per
 * column) into a y-band of the visible image, clipped to the circle. Used for
 * a scrolling/marquee text line. Returns columns drawn. */
int screen_blit(const unsigned *buf, int bufw, int start, int winw, int top,
                unsigned color);
int screen_show(int rotated); /* 1 = rotate by 180 degrees; returns 0 on success */
int screen_preview(void);     /* write the logical image to stdout as a PPM */

/* libc calls shared by the examples, for the minimal header-free toolchain. */
extern int strcmp(const char *, const char *);
extern unsigned sleep(unsigned);
#endif
