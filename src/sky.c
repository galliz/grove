/* The shared sky: letters that follow a shape, the moon in its real phase, and clouds. */
#include "grove.h"

#include <math.h>
#include <string.h>

/* ---------- letters by shape ---------- */

/* Where each character carries its ink, in 2 columns by 4 rows of the cell. */
static const struct {
    uint16_t ch;
    uint8_t ink[8];
} SHAPE[] = {
#include "shapes.inc"
};
#define SHAPES (sizeof SHAPE / sizeof *SHAPE)

int tone_glyph(float v) { /* round letters, light to heavy, as typewriter artists use for even tones */
    static const char even[] = " .:-~=+coea8&@";
    v = clampf(v, 0.f, 1.f);
    return even[imin((int)sizeof even - 2, (int)(v * (1.22f - 0.22f * v) * (float)(sizeof even - 1)))];
}

int shape_glyph(const float ink[8]) {
    static float table[SHAPES][8], bias[SHAPES];
    static bool ready;
    if (!ready) {
        /* Ink 1 is what the heaviest letters really reach in each region. Lone verticals and
         * tails need a clear reason to be chosen: a field of them would look like hatching. */
        static const char heavy[] = "@&8B%#$", odd[] = "|!il;j\"LJTQ:'`tfrgpqyP";
        float full[8] = {0};
        for (size_t i = 0; i < SHAPES; i++)
            if (SHAPE[i].ch < 0x80 && strchr(heavy, SHAPE[i].ch))
                for (int k = 0; k < 8; k++) full[k] += (float)SHAPE[i].ink[k] / (float)(sizeof heavy - 1);
        for (size_t i = 0; i < SHAPES; i++) {
            bias[i] = SHAPE[i].ch < 0x80 && SHAPE[i].ch != ' ' && strchr(odd, SHAPE[i].ch) ? 0.16f : 0.f;
            for (int k = 0; k < 8; k++) table[i][k] = (float)SHAPE[i].ink[k] / full[k];
        }
        ready = true;
    }
    /* only cells crossed by an edge are matched by shape */
    float lo = ink[0], hi = ink[0], sum8 = 0.f;
    for (int k = 0; k < 8; k++) lo = fminf(lo, ink[k]), hi = fmaxf(hi, ink[k]), sum8 += ink[k];
    if (hi - lo < 0.30f && sum8 > 0.f) return tone_glyph(sum8 * 0.125f);
    size_t best = 0;
    float least = 1e9f;
    for (size_t i = 0; i < SHAPES; i++) {
        float sum = bias[i];
        for (int k = 0; k < 8; k++) {
            float d = table[i][k] - ink[k];
            sum += d * d;
        }
        if (sum < least) least = sum, best = i;
    }
    return SHAPE[best].ch;
}

/* ---------- moon ---------- */

/* Phase from the clock: 0 new, 0.25 first quarter, 0.5 full, 0.75 last quarter.
 * The largest periodic terms of the lunar orbit keep it within a few hours. */
float moon_phase(double unix_seconds) {
    const double rad = 3.14159265358979 / 180.0;
    double c = (unix_seconds / 86400.0 + 2440587.5 - 2451545.0) / 36525.0; /* centuries since 2000 */
    double d = 297.8501921 + 445267.1114034 * c;                          /* mean elongation */
    double m = (357.5291092 + 35999.0502909 * c) * rad;                    /* the sun's anomaly */
    double n = (134.9633964 + 477198.8675055 * c) * rad;                   /* the moon's anomaly */
    double e = d + 6.289 * sin(n) - 2.100 * sin(m) + 1.274 * sin(2 * d * rad - n) + 0.658 * sin(2 * d * rad) +
               0.214 * sin(2 * n) + 0.110 * sin(d * rad);
    e /= 360.0;
    return (float)(e - floor(e));
}

/* How bright the ground is at a point of the disc (-1..1, y down): the larger seas, one bright crater. */
static float moon_ground(float x, float y) {
    static const float sea[][5] = {
        /* x, y, half width, half height, depth */
        {-0.62f, -0.12f, 0.24f, 0.44f, 0.42f}, {-0.30f, -0.48f, 0.30f, 0.25f, 0.55f}, {0.24f, -0.42f, 0.20f, 0.18f, 0.58f},
        {0.40f, -0.12f, 0.24f, 0.19f, 0.62f},  {0.74f, -0.30f, 0.11f, 0.12f, 0.55f},  {0.64f, 0.12f, 0.15f, 0.21f, 0.48f},
        {-0.22f, 0.34f, 0.24f, 0.17f, 0.46f},  {-0.58f, 0.40f, 0.13f, 0.13f, 0.44f},
    };
    float v = 1.f;
    for (size_t i = 0; i < sizeof sea / sizeof *sea; i++) {
        float dx = (x - sea[i][0]) / sea[i][2], dy = (y - sea[i][1]) / sea[i][3], d = dx * dx + dy * dy;
        if (d < 2.2f) v = fminf(v, 1.f - sea[i][4] * (1.f - smooth(0.35f, 2.2f, d)));
    }
    return v;
}

/* The angle to draw. For a day and a half either side of full the moon looks round to the eye,
 * so it is drawn full; three and a half days out this is exact again. Closest to new, the
 * crescent stops shrinking: the scene keeps its light. */
static float moon_angle(const Grove *g) {
    float off = clampf(g->moon, 0.10f, 0.90f) - 0.5f, far = fabsf(off);
    if (far < 0.12f) off = copysignf(fmaxf(0.f, far - 0.05f) * (0.12f / 0.07f), off);
    return (0.5f + off) * TAU;
}

float moon_light(const Grove *g) { /* how much of the disc is lit, 0..1 */
    return 0.5f - 0.5f * cosf(moon_angle(g));
}

float moon_side(const Grove *g) {
    float dark = 1.f - moon_light(g);
    return sinf(moon_angle(g)) > 0.f ? dark : -dark; /* it grows from the right and shrinks towards the left */
}

float moon_power(const Grove *g) { return 0.45f + 0.55f * moon_light(g); }

static const uint8_t MOON[] = {59, 101, 144, 187, 230, 231}; /* dark to bright */

int moon_tone(const Grove *g, int level) { return MOON[imax(0, level - (moon_light(g) < 0.45f))]; }

/* The edge of the dark side: faint dots in even steps along a circle. Braille offers eight places
 * in a cell, but in Cascadia Mono these leave a wide gap between one row of text and the next, so
 * a dense line would look broken. Of all chains of places close to the circle this takes the one
 * with the most even steps. It is found for a quarter, from the side to the top, and mirrored. */
#define EDGE_STEP 0.95f /* columns */
#define EDGE_PLACES 160

static bool edge_dot(Grove *g, float x, float y) {
    const Cell *c = cell_at(g, (int)floorf(x), (int)floorf(y));
    if (c && c->ch != ' ' && (c->ch & 0xFF00) != G_BRAILLE) return false;
    dot(g, x, y, MOON_EDGE, true);
    return true;
}

static float uneven(float step) { return (step / EDGE_STEP - 1.f) * (step / EDGE_STEP - 1.f); }

static void dark_edge(Grove *g, float cx, float cy, float r, float side) {
    static const float col[] = {0.29f, 0.71f}, row[] = {0.227f, 0.41f, 0.59f, 0.773f}; /* where the font has the dots */
    struct {
        float x, y, cost; /* from the middle, in columns */
        int i, j, from;   /* the same in dots; the place before this one */
    } p[EDGE_PLACES];
    int many = 0, half = (int)(r * 2.f + 0.5f) & 1, best = -1, chain[EDGE_PLACES], n = 0; /* half: the middle lies within a row */
    float out = r * 2.f - 0.3f, least = 1e9f;
    for (int j = 0; j < (int)out * 2 + 4; j++)
        for (int i = (int)out * 2 + 3; i >= 0; i--) {
            int k = j + 2 * half;
            float x = (float)(i / 2) + col[i % 2], y = 2.f * ((float)(k / 4) + row[k % 4]) - (float)half, off = hypotf(x, y) - out;
            if (fabsf(off) > 0.3f || many == EDGE_PLACES) continue;
            float cost = 0.5f * uneven(2.f * y);
            int from = -1;
            for (int q = 0; q < many; q++) {
                float step = hypotf(x - p[q].x, y - p[q].y);
                if (p[q].i < i || step < 0.4f * EDGE_STEP || step > 2.f * EDGE_STEP || p[q].cost + uneven(step) >= cost) continue;
                cost = p[q].cost + uneven(step), from = q;
            }
            cost += 2.f * off * off;
            if (cost + 0.5f * uneven(2.f * x) < least) least = cost + 0.5f * uneven(2.f * x), best = many;
            p[many].x = x, p[many].y = y, p[many].cost = cost, p[many].i = i, p[many].j = j, p[many].from = from;
            many++;
        }
    for (; best >= 0; best = p[best].from) chain[n++] = best; /* from the top to the side */
    for (float v = -0.25f; v < 0.5f; v += 0.5f) { /* from the middle of the dark side up, then down, to the first letter in the way */
        bool open = true;
        for (int q = n - 1; q >= 0 && open; q--) open = edge_dot(g, cx + side * ((float)p[chain[q]].i + 0.5f) * 0.5f, cy + v * ((float)p[chain[q]].j + 0.5f));
        for (int q = 0; q < n && open && p[chain[q]].x < 0.2f * out; q++) /* on to the tip of a crescent */
            open = edge_dot(g, cx - side * ((float)p[chain[q]].i + 0.5f) * 0.5f, cy + v * ((float)p[chain[q]].j + 0.5f));
    }
}

void moon(Grove *g, float cx, float cy, float r) {
    float e = moon_angle(g), sx = sinf(e), sz = -cosf(e);
    /* Fit the disc to whole rows, so its top and bottom are the same shape. */
    int rows = imax(1, (int)(r * 2.f + 0.5f));
    r = (float)rows * 0.5f;
    cy = floorf(cy - r + 0.5f) + r;
    cx = floorf(cx + 0.5f);
    float rx = r * 2.f;
    for (int y = (int)floorf(cy - r); y <= (int)floorf(cy + r); y++)
        for (int x = (int)floorf(cx - rx); x <= (int)floorf(cx + rx); x++) {
            float ink[8], most = 0.f, disc = 0.f;
            for (int k = 0; k < 8; k++) {
                float sum = 0.f;
                for (int s = 0; s < 9; s++) {
                    float u = ((float)x + ((float)(k & 1) + ((float)(s % 3) + 0.5f) / 3.f) * 0.5f - cx) / rx;
                    float v = ((float)y + ((float)(k >> 1) + ((float)(s / 3) + 0.5f) / 3.f) * 0.25f - cy) / r;
                    float d = u * u + v * v;
                    if (d >= 1.f) continue;
                    disc += 1.f / 72.f;
                    /* A full moon has no dark limb, so the light saturates quickly. */
                    sum += smooth(0.f, 0.20f, u * sx + sqrtf(1.f - d) * sz) * moon_ground(u, v);
                }
                ink[k] = sum / 9.f;
                most = fmaxf(most, ink[k]);
            }
            Cell *c = cell_at(g, x, y);
            if (!c || disc < 0.02f) continue;
            int ch = most > 0.10f ? shape_glyph(ink) : ' ';
            int fg = MOON[imax(0, imin(5, (int)(most * 6.2f)))];
            if (disc > 0.12f || ch != ' ') *c = (Cell){(uint16_t)ch, (uint8_t)fg, 1};
        }
    uint8_t z = g->z;
    g->z = 1;
    if (r > 2.f) dark_edge(g, cx, cy, r, sx > 0.f ? -1.f : 1.f);
    g->z = z;
}

/* ---------- clouds ---------- */

/* A cloud is a row of overlapping round puffs on a flat base, heaped up around one point if
 * it is a tower. Only lines are drawn: the outline of the whole, and a few folds where one
 * puff stands in front of another. The inside stays empty and hides what is behind. */

#define PUFFS 20

typedef struct {
    float x, y, r;
} Puff;

typedef struct {
    const CloudLayer *l;
    uint32_t id;
    float middle; /* column */
} Outline;

/* Light on a piece of the cloud that faces (ox, oy), 0..1. */
static float cloud_light(const CloudLayer *l, float x, float y, float ox, float oy) {
    float dx = (l->mx - x) * 0.5f, dy = l->my - y, far = sqrtf(dx * dx + dy * dy) + 0.01f, near = 1.f / (1.f + far * far * l->falloff);
    float facing = fmaxf(0.f, (ox * dx + oy * dy) / far);
    return clampf(0.17f * fmaxf(0.f, -oy) + l->glow * (facing * (0.30f + 0.62f * near) + 0.34f * near * near), 0.f, 0.999f);
}

/* The line is firm along the crest, thin on the flanks and mostly left out below. It is
 * chosen by position on the cloud, not on the screen, so gaps travel with it. */
static int outline(void *ctx, int x, int y, float nx, float ny) {
    const Outline *o = ctx;
    const CloudLayer *l = o->l;
    float along = (float)x + 0.5f - o->middle;
    bool below = ny < -fabsf(nx) * 0.6f;
    if (below && noise1((double)(along * 0.11f), o->id + 41u) <= -0.12f) return -1;
    if (l->glow > 0.f) {
        float gx = nx * 2.f, len = sqrtf(gx * gx + ny * ny) + 1e-4f, lum = cloud_light(l, (float)x + 0.5f, (float)y + 0.5f, -gx / len, -ny / len);
        if (lum < 0.10f && noise1((double)(along * 0.16f), o->id + 40u) < -0.35f) return -1; /* the shaded side is lost in places */
        return l->tone[(int)(lum * 8.f)];
    }
    float n = noise1((double)(along * 0.16f), o->id + 40u);
    if (ny > fabsf(nx) * 0.6f) return n > 0.25f ? l->tone[2] : l->tone[3];
    if (below) return l->tone[1];
    return n < -0.55f ? -1 : l->tone[2];
}

static int heap(Puff *p, const CloudLayer *l, uint32_t id, float x, float base, float half) {
    int n = 7 + (int)(rnd(id, 1) * 4.99f), m = n;
    float crown = rndr(id, 2, 0.25f, 0.75f), tall = half * l->tower * rndr(id, 3, 0.84f, 1.15f);
    for (int i = 0; i < n; i++) {
        float u = ((float)i + 0.5f + 0.5f * (rnd(id, (uint32_t)i + 10u) - 0.5f)) / (float)n, s = 1.f - fabsf(u - crown) * 1.45f;
        float r = tall * (0.34f + 0.66f * fmaxf(0.f, s)) * rndr(id, (uint32_t)i + 30u, 0.62f, 1.28f);
        r = fmaxf(r, 1.84f * half / (float)n * l->squash * 0.70f); /* always overlapping the next one */
        p[i] = (Puff){x + (u * 2.f - 1.f) * half * 0.92f, base - r * 0.62f, r};
    }
    for (int i = 0; i < l->heaped && m < PUFFS; i++) { /* towers: each puff sits on the ones below it */
        float up = ((float)i + 0.6f) / (float)l->heaped, side = (i & 1 ? 1.f : -1.f) * rndr(id, (uint32_t)i + 100u, 0.10f, 0.52f) * (1.f - 0.75f * up);
        float r = tall * rndr(id, (uint32_t)i + 110u, 0.52f, 0.80f) * (1.f - 0.42f * up);
        p[m++] = (Puff){x + ((crown * 2.f - 1.f) * 0.80f + side) * half, base - tall * (0.75f + 1.15f * up), r};
    }
    return m;
}

static void cloud(Grove *g, const CloudLayer *l, uint32_t id, float x, float base, float half, float *room) {
    Puff p[PUFFS];
    int n = heap(p, l, id, x * 0.5f, base, half);
    float top = base, lo = x, hi = x, squash = l->squash;
    for (int i = 0; i < n; i++) {
        p[i].r *= 1.f + 0.10f * noise1(g->t * 0.045, id + (uint32_t)i + 60u); /* it billows, slowly */
        top = fminf(top, p[i].y - p[i].r);
        lo = fminf(lo, (p[i].x - p[i].r / squash) * 2.f), hi = fmaxf(hi, (p[i].x + p[i].r / squash) * 2.f);
    }
    int x0 = imax(-1, (int)floorf(lo) - 1), x1 = imin(g->w, (int)ceilf(hi) + 1), y0 = imax(-1, (int)floorf(top) - 1), y1 = imin(g->h, (int)ceilf(base) + 1);
    if (x1 <= x0 || y1 <= y0) return;
    Field f = {x0, y0, x1 - x0, y1 - y0, room};
    size_t all = (size_t)(f.w + 1) * (size_t)(f.h + 1);
    for (size_t i = 0; i < all; i++) room[i] = -9.f;
    for (int k = 0; k < n; k++) { /* how far inside the nearest puff: exact at its edge, which is what counts */
        float wide = (p[k].r + 0.8f) / squash * 2.f, half_r = 0.5f / p[k].r;
        int i0 = imax(0, (int)(p[k].x * 2.f - wide) - x0), i1 = imin(f.w, (int)(p[k].x * 2.f + wide) + 1 - x0);
        int j0 = imax(0, (int)(p[k].y - p[k].r - 0.8f) - y0), j1 = imin(f.h, (int)(p[k].y + p[k].r + 0.8f) + 1 - y0);
        float mid = p[k].x;
        for (int j = j0; j <= j1; j++) {
            float *row = field_at(&f, 0, j), dy = (float)(y0 + j) - p[k].y, rest = p[k].r * p[k].r - dy * dy;
            for (int i = i0; i <= i1; i++) {
                float dx = ((float)(x0 + i) * 0.5f - mid) * squash, in = (rest - dx * dx) * half_r, v = row[i];
                float gap = in > v ? in - v : v - in, blend = gap < 0.4f ? (0.4f - gap) * (0.4f - gap) * 0.62f : 0.f; /* soft creases */
                row[i] = (in > v ? in : v) + blend;
            }
        }
    }
    float *under = room + all; /* clouds_size() leaves this much */
    Near1 near = {0};
    for (int i = 0; i <= f.w; i++) under[i] = base + 0.22f * noise1_near(&near, (double)(((float)(x0 + i) - x) * 0.09f), id + 42u);
    for (int j = 0; j <= f.h; j++) { /* cut flat below */
        float *row = field_at(&f, 0, j), y = (float)(y0 + j);
        for (int i = 0; i <= f.w; i++) row[i] = under[i] - y < row[i] ? under[i] - y : row[i];
    }
    Outline o = {l, id, x};
    contour(g, &f, 0.f, 0, true, outline, &o);
    for (int k = 0; k < n; k++) {
        if (rnd(id, (uint32_t)k + 80u) > l->folds || p[k].r < 1.5f) continue;
        Pen pen;
        pen_begin(&pen, g, l->tone[0]);
        pen.soft = true;
        float from = rndr(id, (uint32_t)k + 90u, -2.7f, -1.9f), r = p[k].r * 0.86f, cx = p[k].x + p[k].r * 0.35f, cy = p[k].y + p[k].r * 0.38f;
        if ((cx + r / squash) * 2.f < (float)x0 - 1.f || (cx - r / squash) * 2.f > (float)x1 + 1.f) continue; /* beside the window */
        for (float q = 0.f; q <= l->fold_arc; q += 0.05f) {
            float ux = cosf(from + q), uy = sinf(from + q), px = (cx + ux * r / squash) * 2.f, py = cy + uy * r;
            int i = (int)px - x0, j = (int)py - y0;
            if (i < 0 || j < 0 || i >= f.w || j >= f.h || *field_at(&f, i, j) < 0.55f) {
                pen_end(&pen);
                continue;
            }
            if (l->glow > 0.f) pen.fg = l->tone[(int)(cloud_light(l, px, py, ux, uy) * 5.2f)]; /* less than the outline gets */
            pen_to(&pen, px, py);
        }
        pen_end(&pen);
    }
}

size_t clouds_size(const Grove *g) { return sizeof(float) * (size_t)(g->w + 3) * (size_t)(g->h + 4); }

void clouds_draw(Grove *g, const CloudLayer *l, float *room) {
    double moved = g->t * l->speed * 0.5; /* rows */
    int64_t first = (int64_t)floor((-moved - (double)l->half * 1.5) / l->step), last = (int64_t)floor(((double)g->w * 0.5 - moved + (double)l->half * 1.5) / l->step);
    for (int64_t n = first; n <= last; n++) {
        uint32_t id = hash2(l->seed, (uint32_t)n);
        if (rnd(id, 21) > l->share) continue;
        float x = (float)(((double)n + 0.5 + (double)rndr(id, 22, -0.22f, 0.22f)) * l->step + moved) * 2.f;
        cloud(g, l, id, x, l->y + rndr(id, 23, -1.f, 1.f) * l->vary, l->half * rndr(id, 24, 0.62f, 1.10f), room);
    }
}
