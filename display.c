/* A small framebuffer helper for the examples, not part of FiiO's ABI. */
#include "include/display.h"

/* Small subset of the Linux o32 ABI so this example needs no host C headers.
 * For a full cross toolchain use its libc and <linux/fb.h> instead. */
extern int open(const char *, int, ...), close(int), ioctl(int, unsigned long, ...);
extern void *mmap(void *, unsigned, int, int, int, long);
extern int munmap(void *, unsigned), write(int, const void *, unsigned);
struct field { unsigned offset, length, msb_right; };
struct screen {
    unsigned width, height, virtual_width, virtual_height, x, y, bpp, grayscale;
    struct field r, g, b, alpha;
    unsigned rest[32]; /* trailing fields written by FBIOGET_VSCREENINFO */
};
struct fixed {
    char id[16];
    unsigned base, size, type, aux, visual;
    unsigned short xpan, ypan, wrap, pad;
    unsigned stride, rest[16];
};

enum { SIDE = 360, DARK = 0x101927, LINE = 0x283e51 };
static unsigned image[SIDE][SIDE];

/* Five columns per glyph, top pixel in the low bit. */
static const unsigned char glyph[128][5] = {
    ['0']={62,81,73,69,62}, ['1']={0,66,127,64,0}, ['2']={98,81,73,73,70},
    ['3']={34,65,73,73,54}, ['4']={24,20,18,127,16}, ['5']={39,69,69,69,57},
    ['6']={62,73,73,73,50}, ['7']={1,113,9,5,3}, ['8']={54,73,73,73,54},
    ['9']={38,73,73,73,62}, ['.']={0,96,96,0,0}, ['-']={8,8,8,8,8},
    ['+']={0,8,28,8,0}, ['/']={32,16,8,4,2},
    ['%']={35,19,8,100,98}, ['A']={126,9,9,9,126}, ['B']={127,73,73,73,54},
    ['C']={62,65,65,65,34}, ['D']={127,65,65,65,62}, ['E']={127,73,73,73,65},
    ['F']={127,9,9,9,1}, ['G']={62,65,73,73,58}, ['H']={127,8,8,8,127},
    ['I']={0,65,127,65,0}, ['J']={32,64,65,63,1}, ['K']={127,8,20,34,65},
    ['L']={127,64,64,64,64}, ['M']={127,2,12,2,127}, ['Q']={62,65,81,33,94},
    ['U']={63,64,64,64,63}, ['W']={127,32,24,32,127}, ['Z']={97,81,73,69,67},
    ['!']={0,0,95,0,0}, [',']={0,64,32,0,0}, [':']={0,0,54,0,0},
    ['?']={2,1,81,9,6},
    ['N']={127,4,8,16,127}, ['O']={62,65,65,65,62}, ['P']={127,9,9,9,6},
    ['R']={127,9,25,41,70}, ['S']={38,73,73,73,50}, ['T']={1,1,127,1,1},
    ['V']={31,32,64,32,31}, ['X']={99,20,8,20,99}, ['Y']={3,4,120,4,3}
};

void screen_text(int center, int top, int scale, unsigned color, const char *s) {
    if (scale < 1 || scale > SIDE / 7 || top < 0 || top > SIDE - 7 * scale ||
        center < 0 || center >= SIDE) return;
    int len = 0;
    while (s[len]) {
        if (++len > SIDE / 6) return;
    }
    int width = (6 * len - 1) * scale;
    int x = center - width / 2;
    if (x < 0 || x + width > SIDE) return;
    for (; *s; ++s, x += 6 * scale) {
        unsigned ch = (unsigned char)*s;
        if (ch >= 'a' && ch <= 'z') ch -= 'a' - 'A';
        if (ch >= 128) continue;
        const unsigned char *columns = glyph[ch];
        for (int i = 0; i < 5 * scale; ++i)
            for (int j = 0; j < 7 * scale; ++j)
                if (columns[i / scale] & (1u << (j / scale)))
                    image[top + j][x + i] = color;
    }
}

void screen_clear(void) {
    for (int y = 0; y < SIDE; ++y) {
        for (int x = 0; x < SIDE; ++x) {
            int dx = 2*x - 359, dy = 2*y - 359, d = dx*dx + dy*dy;
            unsigned c = d > 360*360 ? 0 : DARK;
            if (d >= 334*334 && d < 340*340) c = LINE;
            image[y][x] = c;
        }
    }
}

/* Render a 5x7 ASCII string (scale 2) into a caller-provided wide pixel
 * buffer instead of the visible image. The buffer is an array of 32-bit
 * words; each word is one 2px-wide screen column holding a 7-bit vertical
 * glyph bitmap (top pixel in the low bit, same encoding as glyph[]);
 * background/gap columns are 0. This pre-renders a long marquee source that
 * screen_blit then scrolls. bufw is the buffer size in words. Returns the
 * number of words written. */
int screen_text_buf(unsigned *buf, int bufw, const char *s) {
    if (!buf || bufw <= 0) return 0;
    int w = 0;
    for (; *s && w + 6 <= bufw; ++s, w += 6) {
        unsigned ch = (unsigned char)*s;
        if (ch >= 'a' && ch <= 'z') ch -= 'a' - 'A';
        if (ch >= 128) { w += 6; continue; } /* gap: words already 0 */
        const unsigned char *columns = glyph[ch];
        for (int i = 0; i < 5 && w + i < bufw; ++i) {
            unsigned word = 0;
            for (int j = 0; j < 7; ++j)
                if (columns[i] & (1u << j)) word |= (1u << j);
            buf[w + i] = word;
        }
        /* the 6th word of each glyph stays 0 (inter-glyph gap) */
    }
    return w;
}

/* Blit a width-window of an off-screen text buffer into a y-band of the
 * visible image, starting at buffer word start. This is the primitive for a
 * scrolling (marquee) text line: the caller renders the full string into a
 * wide buffer once (screen_text_buf), then advances start to scroll. Each
 * buffer word is one 2px-wide screen column; the window is winw words wide and
 * centered on the screen. Every pixel is kept inside the circle, so a long
 * name never spills past the round edge. Returns the number of words drawn. */
int screen_blit(const unsigned *buf, int bufw, int start, int winw, int top,
                unsigned color) {
    if (!buf || bufw <= 0 || winw <= 0 || start < 0 || top < 0 ||
        top + 14 > SIDE) return 0;
    int drawn = 0;
    /* Each buffer word is one 2px-wide screen column (scale 2). The window is
     * winw words = winw*2 pixels wide, centered on the screen (x=180), so its
     * left pixel edge is 180 - winw*2/2 = 180 - winw. Column i (0-based) maps
     * to pixel x = (180 - winw) + 2*i. The caller must pass a winw whose
     * pixel width (winw*2) fits the circle's chord at this y, or glyphs get
     * cut at the border; the per-pixel circle test below then clips anything
     * that still spills. */
    for (int i = 0; i < winw && start + i < bufw; ++i) {
        int x = (180 - winw) + 2 * i;
        if (x < 0 || x >= SIDE) continue;
        unsigned c = buf[start + i];
        if (!c) continue; /* background column: leave the circle as-is */
        /* scale 2: each glyph pixel becomes a solid 2x2 block, mirroring
         * screen_text's scaling so glyphs are solid, not striped. */
        for (int gy = 0; gy < 7; ++gy) {
            if (!(c & (1u << gy))) continue;
            for (int dy = 0; dy < 2; ++dy)
                for (int gx = 0; gx < 2; ++gx) {
                    int px = x + gx, py = top + gy * 2 + dy;
                    if (px < 0 || px >= SIDE || py < 0 || py >= SIDE) continue;
                    int dx = 2*px - 359, dy2 = 2*py - 359;
                    if (dx*dx + dy2*dy2 > 360*360) continue; /* outside circle */
                    image[py][px] = color;
                }
        }
        drawn++;
    }
    return drawn;
}

static int valid(struct field f, unsigned bits) {
    return !f.msb_right && f.length <= 8 && f.offset <= bits - f.length;
}

static unsigned channel(unsigned value, struct field f) {
    if (!f.length) return 0;
    return ((value & 255) >> (8 - f.length)) << f.offset;
}

/* Blank the physical framebuffer right now, ignoring the in-memory image.
 * This is the first thing a program does on boot so a stale frame from the
 * previous session never lingers while slow work (SD mount, hashing) runs. */
int fb_clear(void) {
    int fd = open("/dev/fb0", 2);
    if (fd < 0) return 1;
    struct screen s;
    struct fixed f;
    if (ioctl(fd, 0x4600, &s) || ioctl(fd, 0x4602, &f)) { close(fd); return 1; }
    if (s.width != SIDE || s.height != SIDE || (s.bpp != 16 && s.bpp != 32) ||
        !valid(s.r, s.bpp) || !valid(s.g, s.bpp) || !valid(s.b, s.bpp) ||
        !valid(s.alpha, s.bpp)) { close(fd); return 1; }
    unsigned bytes = s.bpp / 8;
    if (f.stride < SIDE * bytes || f.stride % bytes || s.x > f.stride / bytes - SIDE ||
        f.size / f.stride < SIDE || s.y > f.size / f.stride - SIDE) { close(fd); return 1; }
    unsigned char *fb = mmap(0, f.size, 3, 1, fd, 0);
    if (fb == (void *)-1) { close(fd); return 1; }
    unsigned pixel = 0; /* transparent black */
    for (int y = 0; y < SIDE; ++y) {
        unsigned char *row = fb + (s.y + y) * f.stride + s.x * bytes;
        for (int x = 0; x < SIDE; ++x) {
            if (bytes == 4) ((unsigned *)row)[x] = pixel;
            else ((unsigned short *)row)[x] = (unsigned short)pixel;
        }
    }
    munmap(fb, f.size);
    close(fd);
    return 0;
}

/* Render the same frame to stdout for documentation, never opening devices. */
int screen_preview(void) {
    static const char header[] = "P6\n360 360\n255\n";
    if (write(1, header, sizeof header - 1) != (int)sizeof header - 1) return 1;
    for (int y = 0; y < SIDE; ++y) {
        unsigned char row[SIDE * 3];
        for (int x = 0; x < SIDE; ++x) {
            unsigned c = image[y][x];
            row[3*x] = c >> 16;
            row[3*x+1] = c >> 8;
            row[3*x+2] = c;
        }
        if (write(1, row, sizeof row) != (int)sizeof row) return 1;
    }
    return 0;
}

static int display(int fd, int rotated) {
    struct screen s;
    struct fixed f;
    if (ioctl(fd, 0x4600, &s) || ioctl(fd, 0x4602, &f)) return 1;
    if (s.width != SIDE || s.height != SIDE || (s.bpp != 16 && s.bpp != 32) ||
        !valid(s.r, s.bpp) || !valid(s.g, s.bpp) || !valid(s.b, s.bpp) ||
        !valid(s.alpha, s.bpp)) return 1;
    unsigned bytes = s.bpp / 8;
    if (f.stride < SIDE * bytes || f.stride % bytes || s.x > f.stride / bytes - SIDE ||
        f.size / f.stride < SIDE || s.y > f.size / f.stride - SIDE) return 1;
    unsigned char *fb = mmap(0, f.size, 3, 1, fd, 0); /* read/write, shared */
    if (fb == (void *)-1) return 1;
    for (int y = 0; y < SIDE; ++y) {
        unsigned char *row = fb + (s.y + y) * f.stride + s.x * bytes;
        for (int x = 0; x < SIDE; ++x) {
            unsigned c = rotated ? image[SIDE-1-y][SIDE-1-x] : image[y][x];
            unsigned pixel = channel(c >> 16, s.r) | channel(c >> 8, s.g) |
                             channel(c, s.b) | channel(255, s.alpha);
            if (bytes == 4) ((unsigned *)row)[x] = pixel;
            else ((unsigned short *)row)[x] = pixel;
        }
    }
    return munmap(fb, f.size) != 0;
}

int screen_show(int rotated) {
    int fd = open("/dev/fb0", 2);
    if (fd < 0) return 1;
    int status = display(fd, rotated);
    close(fd);
    return status;
}
