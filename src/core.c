/* Canvas, noise and the sub-cell line rasterisers every scene draws with. */
#include "grove.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* ---------- lifecycle ---------- */

float grove_moon = 0.5f;

void *grove_mem(Grove *g, size_t bytes) {
    if (bytes > g->mem_size) {
        void *p = realloc(g->mem, bytes);
        if (!p) abort(); /* handled by the terminal layer's fatal-signal cleanup */
        g->mem = p;
        g->mem_size = bytes;
    }
    memset(g->mem, 0, bytes);
    return g->mem;
}

static void clear_cells(Cell *c, size_t n) {
    for (size_t i = 0; i < n; i++) c[i] = (Cell){' ', 0, 0};
}

bool grove_resize(Grove *g, int w, int h) {
    w = imax(1, imin(w, GROVE_MAX_W));
    h = imax(1, imin(h, GROVE_MAX_H));
    size_t n = (size_t)w * (size_t)h;
    Cell *cur = malloc(n * sizeof *cur), *back = malloc(n * sizeof *back);
    if (!cur || !back) {
        free(cur);
        free(back);
        return false;
    }
    free(g->cur);
    free(g->back);
    free(g->stars);
    g->stars = NULL;
    g->cur = cur;
    g->back = back;
    g->w = w;
    g->h = h;
    g->z = 0;
    g->moon = grove_moon;
    clear_cells(cur, n);
    if (g->scene->layout) g->scene->layout(g);
    memcpy(back, cur, n * sizeof *back);
    return true;
}

bool grove_open(Grove *g, const Scene *s, int w, int h, uint32_t seed, float intensity) {
    *g = (Grove){.scene = s, .seed = seed, .intensity = intensity};
    if (s->state_size && !(g->state = calloc(1, s->state_size))) return false;
    if (!grove_resize(g, w, h)) return false;
    if (s->init) s->init(g);
    return true;
}

void grove_frame(Grove *g, double dt) {
    g->dt = dt;
    g->t += dt;
    g->z = 0;
    g->fps = g->scene->fps;
    memcpy(g->cur, g->back, (size_t)g->w * (size_t)g->h * sizeof *g->cur);
    g->scene->draw(g);
}

void grove_close(Grove *g) {
    free(g->cur);
    free(g->back);
    free(g->state);
    free(g->mem);
    free(g->stars);
    memset(g, 0, sizeof *g);
}

/* ---------- randomness ---------- */

uint32_t hash2(uint32_t a, uint32_t b) {
    uint32_t h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u) * 0x85EBCA77u;
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    h ^= h >> 12;
    h *= 0x297A2D39u;
    return h ^ (h >> 15);
}

float rnd(uint32_t a, uint32_t b) { return (float)(hash2(a, b) >> 8) * (1.f / 16777216.f); }
float rndr(uint32_t a, uint32_t b, float lo, float hi) { return lo + (hi - lo) * rnd(a, b); }

float noise1(double x, uint32_t seed) {
    int64_t f = whole(x);
    uint32_t i = (uint32_t)f;
    float k = (float)(x - (double)f);
    k = k * k * k * (k * (k * 6.f - 15.f) + 10.f);
    return mixf(rnd(i, seed), rnd(i + 1u, seed), k) * 2.f - 1.f;
}

float noise2(double x, double y, uint32_t seed) {
    int64_t fx = whole(x), fy = whole(y);
    uint32_t i = (uint32_t)fx, j = (uint32_t)fy;
    float kx = (float)(x - (double)fx), ky = (float)(y - (double)fy);
    kx = kx * kx * (3.f - 2.f * kx);
    ky = ky * ky * (3.f - 2.f * ky);
    uint32_t s0 = hash2(j, seed), s1 = hash2(j + 1u, seed);
    float a = mixf(rnd(i, s0), rnd(i + 1u, s0), kx);
    float b = mixf(rnd(i, s1), rnd(i + 1u, s1), kx);
    return mixf(a, b, ky) * 2.f - 1.f;
}

void near_look(Near *n, int64_t fx, int64_t fy, uint32_t seed) {
    uint32_t i = (uint32_t)fx, j = (uint32_t)fy, s0 = hash2(j, seed), s1 = hash2(j + 1u, seed);
    *n = (Near){fx, fy, seed, true, rnd(i, s0), rnd(i + 1u, s0), rnd(i, s1), rnd(i + 1u, s1)};
}

void noise_row(NoiseRow *n, double y, uint32_t seed) {
    int64_t fy = whole(y);
    uint32_t j = (uint32_t)fy;
    float ky = (float)(y - (double)fy);
    *n = (NoiseRow){hash2(j, seed), hash2(j + 1u, seed), INT64_MIN / 2, 0, ky * ky * (3.f - 2.f * ky), 0.f, 0.f};
}

float noise_from(NoiseRow *n, double x) {
    n->from = whole(x);
    return (float)(x - (double)n->from);
}

float noise_next(NoiseRow *n, int64_t i) {
    uint32_t a = (uint32_t)(i + n->from), b = a + 1u;
    n->left = i == n->i + 1 ? n->right : mixf(rnd(a, n->s0), rnd(a, n->s1), n->ky);
    n->right = mixf(rnd(b, n->s0), rnd(b, n->s1), n->ky);
    n->i = i;
    return n->left;
}

/* First the grid values that the row needs, then plain arithmetic, which the compiler turns into
 * vector instructions. Every step is the one noise_at takes, so the results are the same. */
void noise_fill(const NoiseRow *n, const float *x, float *out, int count) {
    enum { GRID = 256, BLOCK = 64 };
    float grid[GRID + 2];
    if (count <= 0) return;
    float lo = fminf(x[0], x[count - 1]), hi = fmaxf(x[0], x[count - 1]);
    int first = floor_int(lo), last = floor_int(hi);
    if (last - first >= GRID) { /* too far apart to be worth it */
        NoiseRow row = *n;
        for (int i = 0; i < count; i++) out[i] = noise_at(&row, x[i]);
        return;
    }
    for (int i = first; i <= last + 1; i++) {
        uint32_t a = (uint32_t)(i + n->from);
        grid[i - first] = mixf(rnd(a, n->s0), rnd(a, n->s1), n->ky);
    }
    for (int from = 0; from < count; from += BLOCK) {
        int many = imin(BLOCK, count - from), at[BLOCK];
        float k[BLOCK], left[BLOCK], right[BLOCK];
        const float *v = x + from;
        for (int i = 0; i < many; i++) {
            int f = (int)v[i];
            f -= (float)f > v[i];
            k[i] = v[i] - (float)f, at[i] = f - first;
        }
        for (int i = 0; i < many; i++) left[i] = grid[at[i]], right[i] = grid[at[i] + 1];
        for (int i = 0; i < many; i++) out[from + i] = (left[i] + (right[i] - left[i]) * (k[i] * k[i] * (3.f - 2.f * k[i]))) * 2.f - 1.f;
    }
}

void noise2_fill(const float *x, double y, uint32_t seed, float *out, int count) {
    enum { GRID = 256, BLOCK = 64 };
    float above[GRID + 2], below[GRID + 2];
    if (count <= 0) return;
    float lo = fminf(x[0], x[count - 1]), hi = fmaxf(x[0], x[count - 1]);
    if (hi - lo >= GRID - 2) {
        Near near = {0};
        for (int i = 0; i < count; i++) out[i] = noise2_near(&near, (double)x[i], y, seed);
        return;
    }
    int first = floor_int(lo), last = floor_int(hi);
    int64_t fy = whole(y);
    uint32_t s0 = hash2((uint32_t)fy, seed), s1 = hash2((uint32_t)fy + 1u, seed);
    float ky = (float)(y - (double)fy);
    ky = ky * ky * (3.f - 2.f * ky);
    for (int i = first; i <= last + 1; i++) above[i - first] = rnd((uint32_t)i, s0), below[i - first] = rnd((uint32_t)i, s1);
    for (int from = 0; from < count; from += BLOCK) {
        int many = imin(BLOCK, count - from), at[BLOCK];
        float k[BLOCK], a[BLOCK], b[BLOCK], c[BLOCK], d[BLOCK];
        const float *v = x + from;
        for (int i = 0; i < many; i++) {
            int f = (int)v[i];
            f -= (float)f > v[i];
            float q = v[i] - (float)f;
            k[i] = q * q * (3.f - 2.f * q), at[i] = f - first;
        }
        for (int i = 0; i < many; i++) a[i] = above[at[i]], b[i] = above[at[i] + 1], c[i] = below[at[i]], d[i] = below[at[i] + 1];
        for (int i = 0; i < many; i++) {
            float p = a[i] + (b[i] - a[i]) * k[i], q = c[i] + (d[i] - c[i]) * k[i];
            out[from + i] = (p + (q - p) * ky) * 2.f - 1.f;
        }
    }
}

/* ---------- plotting ---------- */

Cell *cell_at(Grove *g, int x, int y) {
    if ((unsigned)x >= (unsigned)g->w || (unsigned)y >= (unsigned)g->h) return NULL;
    return &g->cur[(size_t)y * (size_t)g->w + (size_t)x];
}

void put(Grove *g, int x, int y, int ch, int fg) {
    if ((unsigned)x >= (unsigned)g->w || (unsigned)y >= (unsigned)g->h) return;
    g->cur[(size_t)y * (size_t)g->w + (size_t)x] = (Cell){(uint16_t)ch, (uint8_t)fg, g->z};
}

void dot(Grove *g, float x, float y, int fg, bool braille) {
    int cx = floor_int(x), cy = floor_int(y);
    float u = x - (float)cx, v = y - (float)cy;
    int ch;
    if (braille) {
        static const uint8_t bit[4][2] = {{0x01, 0x08}, {0x02, 0x10}, {0x04, 0x20}, {0x40, 0x80}};
        int m = bit[imin(3, (int)(v * 4.f))][u >= 0.5f];
        Cell *c = cell_at(g, cx, cy);
        if (c && (c->ch & 0xFF00) == G_BRAILLE) m |= c->ch & 0xFF;
        ch = G_BRAILLE | m;
    } else {
        ch = v < 0.34f ? '\'' : v < 0.67f ? G_MIDDOT : '.';
    }
    put(g, cx, cy, ch, fg);
}

static int decode(const char **s) {
    const unsigned char *p = (const unsigned char *)*s;
    if (p[0] < 0x80) {
        *s += 1;
        return p[0];
    }
    if ((p[0] & 0xE0) == 0xC0 && p[1]) {
        *s += 2;
        return (p[0] & 0x1F) << 6 | (p[1] & 0x3F);
    }
    if (p[1] && p[2]) {
        *s += 3;
        return (p[0] & 0x0F) << 12 | (p[1] & 0x3F) << 6 | (p[2] & 0x3F);
    }
    *s += 1;
    return '?';
}

void stamp(Grove *g, int x, int y, const char *art, int fg) {
    int cx = x;
    while (*art) {
        int c = decode(&art);
        if (c == '\n') {
            y++;
            cx = x;
            continue;
        }
        if (c != ' ') put(g, cx, y, c == '@' ? ' ' : c, fg);
        cx++;
    }
}

void stamp_keyed(Grove *g, int x, int y, const char *art, const char *key, const uint8_t *pal) {
    int cx = x;
    while (*art) {
        int c = decode(&art);
        int k = *key ? *key++ : 'a';
        if (c == '\n') {
            y++;
            cx = x;
            continue;
        }
        if (c != ' ') put(g, cx, y, c == '@' ? ' ' : c, pal[k >= 'a' && k <= 'z' ? k - 'a' : 0]);
        cx++;
    }
}

void stamp_size(const char *art, int *w, int *h) {
    int cw = 0, mw = 0, n = 1;
    while (*art) {
        int c = decode(&art);
        if (c == '\n') {
            cw = 0;
            if (*art) n++;
        } else if (++cw > mw) {
            mw = cw;
        }
    }
    *w = mw;
    *h = n;
}

/* ---------- line glyphs ---------- */

/* A character cell is about twice as tall as wide, so slopes use 2*dy. The three
 * stroke heights (macron, hyphen, underscore) and the high/low comma and accent
 * pairs give shallow lines several positions inside one cell. */
int seg_glyph(float x0, float y0, float x1, float y1, int bulge) {
    if (x1 < x0) {
        float s = x0;
        x0 = x1;
        x1 = s;
        s = y0;
        y0 = y1;
        y1 = s;
    }
    float dx = x1 - x0, dy = (y1 - y0) * 2.f, ady = fabsf(dy);
    float my = (y0 + y1) * 0.5f;
    if (dx * dx + dy * dy < 0.20f) /* the line only clips a corner */
        return my < 0.40f ? '\'' : my < 0.62f ? '-' : '.';
    if (ady < 0.36f * dx) return my < 0.27f ? G_MACRON : my < 0.74f ? '-' : '_';
    if (ady < 1.15f * dx) {
        if (ady < 0.7f * dx && my > 0.38f && my < 0.66f) return '-';
        if (dy < 0) return my > 0.5f ? ',' : G_ACUTE;
        return my > 0.5f ? '.' : '`';
    }
    if (ady < 4.2f * dx) return dy < 0 ? '/' : '\\';
    return bulge < 0 ? '(' : bulge > 0 ? ')' : '|';
}

/* When a line crosses two neighbouring cells within one row (or column), only the
 * longer half is worth a glyph. Skipping the shorter one keeps strokes one cell thin. */
static bool minor_part(float dx, float dy) {
    dx = fabsf(dx);
    dy = fabsf(dy);
    if (dx * dx + 4.f * dy * dy < 0.10f) return true;
    return dy * 2.f > 1.15f * dx ? dy < 0.47f : dx < 0.47f;
}

/* Where a steep line changes column halfway down a row, it is split into ' above and , below. */
int stem_glyph(float x0, float y0, float x1, float y1) {
    float dx = x1 - x0, dy = y1 - y0, tall = fabsf(dy), slope = fabsf(dx) / fmaxf(tall, 1e-6f);
    if (slope > 0.7f) return minor_part(dx, dy) ? ' ' : seg_glyph(x0, y0, x1, y1, 0);
    if (tall < 0.3f) return ' ';
    if (tall < 0.7f) return fminf(y0, y1) < 0.02f ? '\'' : fmaxf(y0, y1) > 0.98f ? ',' : '|';
    return slope < 0.33f ? '|' : dx * dy < 0.f ? '/' : '\\';
}

/* ---------- pen ---------- */

void pen_begin(Pen *p, Grove *g, int fg) { *p = (Pen){.g = g, .fg = fg}; }

static void pen_emit(Pen *p, float ex, float ey) {
    float x0 = p->sx - (float)p->cx, y0 = p->sy - (float)p->cy;
    float x1 = ex - (float)p->cx, y1 = ey - (float)p->cy;
    if (minor_part(x1 - x0, y1 - y0)) return;
    if (p->soft) {
        Cell *c = cell_at(p->g, p->cx, p->cy);
        if (!c || c->ch != ' ') return;
    }
    put(p->g, p->cx, p->cy, seg_glyph(x0, y0, x1, y1, p->bulge), p->fg);
}

void pen_to(Pen *p, float x, float y) {
    int cx = floor_int(x), cy = floor_int(y);
    if (!p->down) {
        p->down = true;
        p->sx = p->px = x;
        p->sy = p->py = y;
        p->cx = cx;
        p->cy = cy;
        return;
    }
    if (cx != p->cx || cy != p->cy) {
        float mx = (p->px + x) * 0.5f, my = (p->py + y) * 0.5f;
        pen_emit(p, mx, my);
        p->sx = mx;
        p->sy = my;
        p->cx = cx;
        p->cy = cy;
    }
    p->px = x;
    p->py = y;
}

void pen_end(Pen *p) {
    if (p->down) pen_emit(p, p->px, p->py);
    p->down = false;
}

/* ---------- contour ---------- */

void contour(Grove *g, const Field *f, float level, int fg, bool fill, ContourColor cb, void *ctx) {
    int x_lo = imax(0, -f->x0), x_hi = imin(f->w, g->w - f->x0);
    int y_lo = imax(0, -f->y0), y_hi = imin(f->h, g->h - f->y0);
    if (x_hi <= x_lo) return;
    for (int j = y_lo; j < y_hi; j++) {
        const float *top = field_at(f, x_lo, j), *bot = field_at(f, x_lo, j + 1);
        int many = x_hi - x_lo, y = f->y0 + j;
        /* which corners of each cell lie inside: 1 and 2 above, 8 and 4 below */
        uint8_t up[GROVE_MAX_W + 1], low[GROVE_MAX_W + 1], corners[GROVE_MAX_W];
        for (int i = 0; i <= many; i++) up[i] = top[i] > level, low[i] = bot[i] > level;
        for (int i = 0; i < many; i++) corners[i] = (uint8_t)(up[i] | up[i + 1] << 1 | low[i + 1] << 2 | low[i] << 3);
        for (int i = 0; i < many; i++) {
            if (i + 8 <= many) { /* mostly nothing or all of it: eight cells at a time */
                uint64_t eight;
                memcpy(&eight, corners + i, sizeof eight);
                if (!eight || (!fill && eight == 0x0F0F0F0F0F0F0F0Fu)) {
                    i += 7;
                    continue;
                }
            }
            int m = corners[i], x = f->x0 + x_lo + i;
            if (m == 0) continue;
            if (m == 15) {
                if (fill) g->cur[(size_t)y * (size_t)g->w + (size_t)x] = (Cell){' ', 0, g->z};
                continue;
            }
            float a = top[i] - level, b = top[i + 1] - level;
            float c = bot[i] - level, d = bot[i + 1] - level;
            float px[4], py[4];
            int n = 0;
            if ((a > 0) != (b > 0)) px[n] = a / (a - b), py[n++] = 0.f;
            if ((b > 0) != (d > 0)) px[n] = 1.f, py[n++] = b / (b - d);
            if ((c > 0) != (d > 0)) px[n] = c / (c - d), py[n++] = 1.f;
            if ((a > 0) != (c > 0)) px[n] = 0.f, py[n++] = a / (a - c);
            if (minor_part(px[1] - px[0], py[1] - py[0])) {
                if (fill && m != 1 && m != 2 && m != 4 && m != 8) put(g, x, y, ' ', 0);
                continue;
            }
            float nx = (b + d) - (a + c), ny = (c + d) - (a + b); /* towards the inside */
            int col = cb ? cb(ctx, x, y, nx, ny) : fg;
            if (col < 0) {
                if (fill) put(g, x, y, ' ', 0);
                continue;
            }
            put(g, x, y, seg_glyph(px[0], py[0], px[1], py[1], nx > 0 ? -1 : 1), col);
        }
    }
}

void ridge(Grove *g, const float *y, int fg, bool fill) {
    if (fill)
        for (int x = 0; x < g->w; x++) {
            int top = (int)floorf(fminf(y[x], y[x + 1]));
            for (int r = imax(0, top); r < g->h; r++) put(g, x, r, ' ', 0);
        }
    if (fg < 0) return;
    Pen p;
    pen_begin(&p, g, fg);
    for (int x = 0; x < g->w; x++) {
        float d = fabsf(y[x + 1] - y[x]);
        int steps = 3 + imin(40, (int)(d * 3.f));
        for (int s = 0; s < steps; s++) {
            float k = (float)s / (float)steps;
            pen_to(&p, (float)x + k, mixf(y[x], y[x + 1], k));
        }
    }
    pen_end(&p);
}
