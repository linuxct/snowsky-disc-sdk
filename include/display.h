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
int screen_show(int rotated); /* 1 = rotate by 180 degrees; returns 0 on success */
int screen_preview(void);     /* write the logical image to stdout as a PPM */

/* libc calls shared by the examples, for the minimal header-free toolchain. */
extern int strcmp(const char *, const char *);
extern unsigned sleep(unsigned);
#endif
