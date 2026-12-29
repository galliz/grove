#include "output.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int ascii_fallback(int ch) {
    if (ch < 0x80) return ch;
    if ((ch & 0xFF00) == G_BRAILLE) {
        int m = ch & 0xFF;
        if (!m) return ' ';
        bool top = m & (0x01 | 0x08 | 0x02 | 0x10), low = m & (0x04 | 0x20 | 0x40 | 0x80);
        return top && low ? ':' : top ? '\'' : '.';
    }
    switch (ch) {
    case G_ACUTE: return '\'';
    case G_MIDDOT: return '.';
    case G_MACRON: return '-';
    case G_DEGREE: return 'o';
    default: return '?';
    }
}

void xterm_rgb(int i, int rgb[3]) {
    static const uint8_t base[16][3] = {
        {0, 0, 0},       {128, 0, 0},   {0, 128, 0},   {128, 128, 0}, {0, 0, 128},   {128, 0, 128},
        {0, 128, 128},   {192, 192, 192}, {128, 128, 128}, {255, 0, 0}, {0, 255, 0}, {255, 255, 0},
        {0, 0, 255},     {255, 0, 255}, {0, 255, 255}, {255, 255, 255}};
    if (i < 16) {
        for (int k = 0; k < 3; k++) rgb[k] = base[i][k];
    } else if (i < 232) {
        static const uint8_t lv[6] = {0, 95, 135, 175, 215, 255};
        i -= 16;
        rgb[0] = lv[i / 36];
        rgb[1] = lv[i / 6 % 6];
        rgb[2] = lv[i % 6];
    } else {
        rgb[0] = rgb[1] = rgb[2] = 8 + (i - 232) * 10;
    }
}

/* Attributes: 256 -> palette index; 16 -> 0..15; 8 -> 0..7 plus 8 for dim; mono -> 0..2. */
static int reduce(ColorMode mode, int index) {
    if (mode == COLOR_256) return index;
    int c[3];
    xterm_rgb(index, c);
    int mx = imax(c[0], imax(c[1], c[2])), mn = imin(c[0], imin(c[1], c[2]));
    int luma = (c[0] * 54 + c[1] * 183 + c[2] * 19) >> 8;
    if (mode == COLOR_MONO) return luma < 80 ? 0 : luma < 175 ? 1 : 2;
    if ((mx - mn) * 4 < mx) { /* close to grey */
        if (mode == COLOR_16) return mx < 125 ? 8 : mx < 210 ? 7 : 15;
        return mx < 125 ? 8 | 7 : 7;
    }
    int mid = (mx + mn) / 2, bits = 0;
    for (int k = 0; k < 3; k++) bits |= (c[k] > mid) << k;
    if (mode == COLOR_16) return bits | (mx >= 200 ? 8 : 0);
    return bits | (mx < 130 ? 8 : 0);
}

int output_sgr(ColorMode mode, int attr, char *dst, size_t cap) {
    switch (mode) {
    case COLOR_256: return snprintf(dst, cap, "38;5;%d", attr);
    case COLOR_16: return snprintf(dst, cap, "%d", (attr < 8 ? 30 : 82) + attr);
    case COLOR_8: return snprintf(dst, cap, attr & 8 ? "22;2;%d" : "22;%d", 30 + (attr & 7));
    default: return snprintf(dst, cap, "%s", attr == 0 ? "22;2" : attr == 1 ? "22" : "22;1");
    }
}

const char *output_background(ColorMode mode) { return mode == COLOR_256 ? "48;5;16" : "40"; }

void output_init(Output *o, ColorMode colors, bool ascii, bool sync, OutputSink sink, void *ctx) {
    memset(o, 0, sizeof *o);
    o->colors = colors;
    o->ascii = ascii;
    o->sync = sync;
    o->sink = sink;
    o->ctx = ctx;
    o->ok = true;
    o->full = true;
    o->attr = -1;
    for (int i = 0; i < 256; i++) o->attr_of[i] = (uint8_t)reduce(colors, i);
}

bool output_resize(Output *o, int w, int h) {
    uint32_t *p = malloc((size_t)w * (size_t)h * sizeof *p);
    if (!p) return false;
    free(o->shown);
    o->shown = p;
    o->w = w;
    o->h = h;
    o->full = true;
    return true;
}

void output_invalidate(Output *o) {
    o->full = true;
    o->attr = -1;
}

void output_close(Output *o) {
    free(o->shown);
    o->shown = NULL;
}

/* A longer frame reaches the terminal in several pieces, and it may paint after each: two or three
 * times the work, and a torn picture. These marks tell it where the frame begins and ends. Terminals
 * that do not know them ignore them. */
#define ONE_PIECE 2048 /* what the kernel's terminal layer hands on at once */
#define MARK 8
static const char BEGIN[] = "\x1b[?2026h", END[] = "\x1b[?2026l";
_Static_assert(sizeof BEGIN == MARK + 1 && sizeof END == MARK + 1, "MARK is the length of both");

static void hand_over(Output *o, const char *p, size_t n) {
    if (o->ok) o->ok = o->sink(o->ctx, p, n);
    o->bytes += n;
}

static void emit(Output *o, const char *s, size_t n) {
    if (o->len + n > sizeof o->buf - MARK) {
        o->marked = true;
        hand_over(o, o->buf, o->len);
        o->len = 0;
    }
    memcpy(o->buf + o->len, s, n);
    o->len += n;
}

static void frame_begin(Output *o) {
    memcpy(o->buf, BEGIN, MARK);
    o->len = MARK;
    o->marked = o->sync;
}

static void frame_end(Output *o) {
    if (o->marked || o->len > MARK + ONE_PIECE) {
        memcpy(o->buf + o->len, END, MARK); /* emit() leaves room for it */
        hand_over(o, o->buf, o->len + MARK);
    } else {
        hand_over(o, o->buf + MARK, o->len - MARK);
    }
    o->len = 0;
}

static char *digits(char *p, int v) { /* 0..9999 */
    if (v >= 1000) *p++ = (char)('0' + v / 1000);
    if (v >= 100) *p++ = (char)('0' + v / 100 % 10);
    if (v >= 10) *p++ = (char)('0' + v / 10 % 10);
    *p++ = (char)('0' + v % 10);
    return p;
}

static void move_to(Output *o, int x, int y, int cx, int cy) {
    char b[16], *p = b;
    *p++ = '\x1b';
    *p++ = '[';
    if (y == cy && x > cx) {
        if (x - cx > 1) p = digits(p, x - cx);
        *p++ = 'C';
    } else {
        p = digits(p, y + 1);
        if (x) {
            *p++ = ';';
            p = digits(p, x + 1);
        }
        *p++ = 'H';
    }
    emit(o, b, (size_t)(p - b));
}

static void glyph(Output *o, uint32_t key) {
    int ch = (int)(key & 0xFFFF), attr = (int)(key >> 16);
    char b[32], *p = b;
    if (ch != ' ' && attr != o->attr) {
        *p++ = '\x1b';
        *p++ = '[';
        if (o->colors == COLOR_256) {
            memcpy(p, "38;5;", 5);
            p = digits(p + 5, attr);
        } else {
            p += output_sgr(o->colors, attr, p, 16);
        }
        *p++ = 'm';
        o->attr = attr;
    }
    if (ch < 0x80) {
        *p++ = (char)ch;
    } else if (ch < 0x800) {
        *p++ = (char)(0xC0 | ch >> 6);
        *p++ = (char)(0x80 | (ch & 0x3F));
    } else {
        *p++ = (char)(0xE0 | ch >> 12);
        *p++ = (char)(0x80 | (ch >> 6 & 0x3F));
        *p++ = (char)(0x80 | (ch & 0x3F));
    }
    emit(o, b, (size_t)(p - b));
    o->cells++;
}

#define BLOCK 8
_Static_assert(sizeof(Cell) == sizeof(uint32_t) && offsetof(Cell, fg) == 2, "output_frame compares cells as numbers");

static bool little_endian(void) {
    const uint32_t one = 1;
    uint8_t first;
    memcpy(&first, &one, 1);
    return first;
}

bool output_frame(Output *o, const Grove *g) {
    if (!o->shown || o->w != g->w || o->h != g->h) {
        if (!output_resize(o, g->w, g->h)) return false;
    }
    bool began = false, plain = o->colors == COLOR_256 && !o->ascii && !o->full && little_endian(); /* then a cell and what is remembered of it look alike */
    int cx = -1, cy = -1; /* where the terminal cursor is; x == w means unknown */
    for (int y = 0; y < g->h; y++) {
        const Cell *row = g->cur + (size_t)y * (size_t)g->w;
        uint32_t *old = o->shown + (size_t)y * (size_t)g->w;
        for (int x = 0; x < g->w; x++) {
            if (plain && x % BLOCK == 0 && x + BLOCK <= g->w) { /* nearly everything is as it was: look at several cells at once */
                uint32_t now[BLOCK], differs = 0;
                memcpy(now, row + x, sizeof now);
                for (int k = 0; k < BLOCK; k++) differs |= (now[k] & 0xFFFFFFu) ^ old[x + k];
                if (!differs) {
                    x += BLOCK - 1;
                    continue;
                }
            }
            uint32_t ch = row[x].ch, key;
            if (ch >= 0x80 && o->ascii) ch = (uint32_t)ascii_fallback((int)ch);
            key = ch == ' ' ? ' ' : ch | (uint32_t)o->attr_of[row[x].fg] << 16;
            if (key == old[x] && !o->full) continue;
            if (!began) {
                began = true;
                frame_begin(o);
                if (o->full) {
                    char b[24];
                    int n = snprintf(b, sizeof b, "\x1b[0;%sm", output_background(o->colors));
                    emit(o, b, (size_t)n);
                    o->attr = -1;
                }
            }
            if (cy != y || cx != x) {
                /* Re-sending up to three unchanged cells is cheaper than moving. */
                bool bridge = cy == y && x > cx && x - cx <= 3;
                for (int i = cx; bridge && i < x; i++) {
                    uint32_t k = old[i];
                    bridge = (k & 0xFFFF) < 0x80 && ((k & 0xFFFF) == ' ' || (int)(k >> 16) == o->attr);
                }
                if (bridge)
                    for (int i = cx; i < x; i++) glyph(o, old[i]);
                else
                    move_to(o, x, y, cx, cy);
            }
            glyph(o, key);
            old[x] = key;
            cx = x + 1;
            cy = y;
            if (cx == g->w) cx = cy = -1; /* wrap is off; the cursor sticks at the edge */
        }
    }
    if (began) frame_end(o);
    o->full = false;
    return o->ok;
}
