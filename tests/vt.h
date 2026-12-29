/* A tiny terminal emulator: just enough to check what Grove would show. */
#ifndef VT_H
#define VT_H
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    int w, h, x, y;
    uint32_t *cell; /* ch | fg << 16 */
    int fg;
    bool alt, cursor, wrap, sync, mouse, bg_set;
    int entered, left; /* alternate-screen transitions */
    int updates;       /* marked as one */
    int bad;           /* unknown sequences, scrolls, out-of-range moves, stray controls */
    char why[96];
    char esc[64];
    int esc_len; /* -1 outside a sequence */
    uint32_t u;
    int u_left;
} Vt;

static void vt_fault(Vt *t, const char *why) {
    if (!t->bad++) snprintf(t->why, sizeof t->why, "%s", why);
}

static void vt_size(Vt *t, int w, int h) {
    free(t->cell);
    t->cell = calloc((size_t)w * (size_t)h, sizeof *t->cell);
    for (int i = 0; i < w * h; i++) t->cell[i] = 0xFFFFFFFF; /* never painted */
    t->w = w;
    t->h = h;
    t->x = t->y = 0;
}

static void vt_init(Vt *t, int w, int h) { /* t must start zeroed */
    free(t->cell);
    memset(t, 0, sizeof *t);
    t->esc_len = -1;
    t->cursor = t->wrap = true;
    t->fg = -1;
    vt_size(t, w, h);
}

static void vt_csi(Vt *t) {
    char *e = t->esc, last = e[t->esc_len - 1];
    int p[16] = {0}, n = 0;
    bool priv = e[1] == '?';
    for (char *s = e + 1 + priv; *s && n < 16; s++) {
        if (*s >= '0' && *s <= '9') p[n] = p[n] * 10 + *s - '0';
        else if (*s == ';') n++;
        else break;
    }
    n++;
    if (priv) {
        bool on = last == 'h';
        if (last != 'h' && last != 'l') vt_fault(t, "private sequence");
        else if (p[0] == 1049) {
            t->alt = on;
            if (on) t->entered++;
            else t->left++;
        } else if (p[0] == 25) t->cursor = on;
        else if (p[0] == 7) t->wrap = on;
        else if (p[0] == 2026) t->sync = on, t->updates += on;
        else if (p[0] == 1000 || p[0] == 1003 || p[0] == 1006) t->mouse = on;
        else vt_fault(t, "unknown private mode");
    } else if (last == 'H') {
        t->y = p[0] ? p[0] - 1 : 0;
        t->x = n > 1 && p[1] ? p[1] - 1 : 0;
        if (t->x >= t->w || t->y >= t->h) vt_fault(t, "cursor moved off screen"), t->x = t->y = 0;
    } else if (last == 'C') {
        t->x += p[0] ? p[0] : 1;
        if (t->x >= t->w) vt_fault(t, "cursor moved off the right edge"), t->x = t->w - 1;
    } else if (last == 'J') {
        for (int i = 0; i < t->w * t->h; i++) t->cell[i] = ' ';
    } else if (last == 'm') {
        for (int i = 0; i < n; i++) {
            if (p[i] == 0) t->fg = -1, t->bg_set = false;
            else if (p[i] == 38 && i + 2 < n && p[i + 1] == 5) t->fg = p[i + 2], i += 2;
            else if (p[i] == 48 && i + 2 < n && p[i + 1] == 5) t->bg_set = p[i + 2] == 16, i += 2;
            else if (p[i] == 40) t->bg_set = true;
            else if ((p[i] >= 30 && p[i] <= 37) || (p[i] >= 90 && p[i] <= 97)) t->fg = 1000 + p[i];
            else if (p[i] != 1 && p[i] != 2 && p[i] != 22) vt_fault(t, "unexpected SGR");
        }
    } else vt_fault(t, "unknown sequence");
}

static void vt_put(Vt *t, uint32_t ch) {
    if (t->x >= t->w) {
        if (t->wrap) vt_fault(t, "line wrapped");
        t->x = t->w - 1;
    }
    t->cell[t->y * t->w + t->x++] = ch == ' ' ? ' ' : ch | (uint32_t)(t->fg & 0xFFFF) << 16;
}

static void vt_feed(Vt *t, const char *s, size_t n) {
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c == 0x18) {
            t->esc_len = -1;
            t->u_left = 0;
        } else if (t->esc_len >= 0) {
            t->esc[t->esc_len++] = (char)c;
            t->esc[t->esc_len] = 0;
            if (t->esc_len > 1 && c >= 0x40 && c <= 0x7E) {
                vt_csi(t);
                t->esc_len = -1;
            } else if (t->esc_len > 60) vt_fault(t, "runaway sequence"), t->esc_len = -1;
        } else if (c == 0x1B) t->esc_len = 0;
        else if (t->u_left) {
            t->u = t->u << 6 | (c & 0x3F);
            if (!--t->u_left) vt_put(t, t->u);
        } else if (c >= 0xE0) t->u = c & 0x0F, t->u_left = 2;
        else if (c >= 0xC0) t->u = c & 0x1F, t->u_left = 1;
        else if (c >= 0x20 && c < 0x7F) vt_put(t, c);
        else if (c == '^') vt_put(t, c);
        else vt_fault(t, "stray control byte");
    }
}
#endif
