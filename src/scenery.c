/* Scenery shared between scenes: stars, mountains, pines, rings. */
#include "grove.h"

#include <math.h>
#include <stdlib.h>

struct Star {
    int at; /* index of its cell */
    int k;
    float mag, pace;
    uint16_t ch; /* 0: a bright one, which changes its shape */
    bool warm;
};

static void find_stars(Grove *g, int count, int y_max, float y_bias) {
    g->star_count = 0;
    g->stars = malloc(sizeof *g->stars * (size_t)imax(1, count));
    if (!g->stars) abort();
    for (int k = 0; k < count; k++) {
        uint32_t id = g->seed + 5000u + (uint32_t)k;
        int x = (int)(rnd(id, 1) * (float)g->w);
        float yf = powf(rnd(id, 2), y_bias) * (float)y_max, mag = rnd(id, 3), v = yf - floorf(yf);
        if (!cell_at(g, x, (int)yf)) continue;
        mag = mag * mag * mag;
        g->stars[g->star_count++] = (struct Star){(int)yf * g->w + x, k, mag, rnd(id, 4), mag > 0.72f ? 0 : v < 0.34f ? '\'' : v < 0.67f ? G_MIDDOT : '.', rnd(id, 5) < 0.16f};
    }
}

/* Stars glimmer by easing between three brightness levels at their own pace. */
void star_field(Grove *g, int count, int y_max, float y_bias) {
    static const uint8_t cool[] = {237, 240, 245, 251}, warm[] = {237, 95, 137, 223};
    if (!g->stars) find_stars(g, count, y_max, y_bias);
    for (const struct Star *s = g->stars, *end = s + g->star_count; s < end; s++) {
        Cell *c = &g->cur[s->at];
        if (c->ch != ' ' || c->z) continue;
        float gl = noise1(g->t * (0.18 + 0.3 * s->pace) + s->k * 3.7, g->seed + 5000u + (uint32_t)s->k);
        float b = 0.25f + s->mag * 0.75f + gl * (0.22f + 0.15f * s->mag);
        int lvl = b < 0.2f ? 0 : b < 0.5f ? 1 : b < 0.85f ? 2 : 3;
        *c = (Cell){s->ch ? s->ch : lvl == 3 ? '*' : lvl == 2 ? '+' : G_MIDDOT, s->warm ? warm[lvl] : cool[lvl], g->z};
    }
}

void mountains(Grove *g, float *y, float base, float height, float period, uint32_t seed, int fg, int shade) {
    int w = g->w;
    /* Peaks at irregular intervals joined by eased slopes, roughened by noise. */
    float off = rnd(seed, 1) * period;
    for (int x = 0; x <= w; x++) {
        float best = 0.f;
        int c = (int)floorf(((float)x + off) / period);
        for (int k = c - 1; k <= c + 1; k++) {
            float px = ((float)k + rndr(seed, (uint32_t)(k * 2 + 100), 0.15f, 0.85f)) * period - off;
            float ph = rndr(seed, (uint32_t)(k * 2 + 101), 0.50f, 1.f);
            float d = fabsf((float)x - px) / (period * (0.42f + 0.40f * ph));
            float v = ph * (1.f - powf(fminf(d, 1.f), 0.80f));
            if (v > best) best = v;
        }
        float rough = noise1(x * 0.21, seed + 7u) * 0.13f + noise1(x * 0.55, seed + 8u) * 0.05f;
        y[x] = base - height * (best + rough * (0.35f + best));
    }
    ridge(g, y, fg, true);
    if (shade < 0) return;
    /* Spines fall from each summit; hatching gathers on the side away from the moon. */
    for (int x = 2; x < w - 2; x++) {
        if (!(y[x] <= y[x - 1] && y[x] < y[x + 1] && y[x] <= y[x - 2] && y[x] < y[x + 2])) continue;
        if (base - y[x] < 2.5f) continue;
        float sx = (float)x + 0.5f, sy = y[x] + 0.8f, end = base - (base - y[x]) * 0.12f;
        Pen p;
        pen_begin(&p, g, shade);
        p.soft = true;
        uint32_t id = seed + (uint32_t)x * 7u;
        for (; sy < end; sy += 0.2f) {
            sx += (0.22f + 0.42f * noise1(sy * 0.55, id)) * 0.62f;
            int c = (int)sx;
            if (c < 1 || c >= w || sy < y[c] + 0.6f) continue;
            pen_to(&p, sx, sy);
        }
        pen_end(&p);
        for (float r = y[x] + 1.4f; r < end; r += 1.f) {
            float depth = r - y[x];
            for (int k = 1; k < 3 + (int)(depth * 0.9f); k++) {
                int hx = x + (int)(depth * 0.55f) + k * 2 + ((int)r & 1);
                if (hx >= w || r < y[hx] + 0.9f) continue;
                Cell *c = cell_at(g, hx, (int)r);
                if (c && c->ch == ' ' && rnd(id + (uint32_t)k, (uint32_t)r) < 0.62f - depth * 0.05f - (float)k * 0.07f)
                    put(g, hx, (int)r, '\\', shade);
            }
        }
    }
}

float slope_faces(const Grove *g, const float *y, int x, float lx, float steep) {
    /* the lie of the land, a few columns wide: single steps would make the light flicker along the line */
    int a = imax(0, x - 3), b = imin(g->w, x + 4);
    float fall = (y[b] - y[a]) / (float)(b - a) * steep, side = clampf((lx - (float)x) / 14.f, -1.f, 1.f);
    return clampf(fall * side, -1.f, 1.f);
}

void relief(Grove *g, const float *y, float base, float height, int fg, int shade, float lx, float power, const uint8_t *ramp) {
    for (int x = 0; x < g->w; x++) {
        float face = slope_faces(g, y, x, lx, 2.2f), top = y[x] < y[x + 1] ? y[x] : y[x + 1]; /* a steep line may stand well above y[x] */
        for (int r = imax(0, (int)top - 1); r < g->h; r++) {
            Cell *c = cell_at(g, x, r);
            if (c->z != GROUND || c->ch == ' ' || (c->fg != fg && c->fg != shade)) continue;
            float up = clampf((base - (float)r - 0.5f) / height, 0.f, 1.f), haze = smooth(-0.05f, 0.42f, up);
            float light = c->fg == fg ? (0.44f + 0.34f * face + 0.26f * up) * (0.25f + 0.75f * haze) : (0.20f + 0.34f * up) * haze;
            c->fg = ramp[imax(0, imin(5, (int)(light * power * 6.f)))];
        }
    }
}

/* Conifer: drooping tiers with ragged tips, sparse needles and a glimpse of trunk. */
void pine(Grove *g, float x, float base, float height, int fg, int inner, uint32_t seed, bool snowy) {
    int rows = (int)(height + 0.5f), cx = (int)x, by = (int)base;
    if (rows < 2) {
        put(g, cx, by, '^', fg);
        return;
    }
    if (rows < 4) {
        for (int r = 0; r < rows; r++) {
            int y = by - rows + 1 + r;
            put(g, cx - r, y, r ? '/' : '^', fg);
            for (int k = -r + 1; k < r; k++) put(g, cx + k, y, k ? ' ' : '|', k ? 0 : inner);
            if (r) put(g, cx + r, y, '\\', fg);
        }
        return;
    }
    int tier = rows < 9 ? 2 : 3, trunk = rows >= 7 ? 1 : 0;
    put(g, cx, by - rows + 1, rows > 9 ? '|' : '^', fg);
    for (int r = 1; r < rows - trunk; r++) {
        int y = by - rows + 1 + r, in = (r - 1) % tier, n = (r - 1) / tier;
        float spread = 0.42f + 0.05f * rnd(seed, 3);
        float left = (float)n * (float)tier * spread + 1.f + (float)in * 1.15f;
        float right = left + rnd(seed, (uint32_t)r * 2u + 1u) * 0.9f;
        left += rnd(seed, (uint32_t)r * 2u) * 0.9f;
        int l = (int)left, rr = (int)right;
        bool hem = in == tier - 1;
        for (int k = -l; k <= rr; k++) {
            int ch = ' ', col = inner;
            if (k == -l) ch = hem ? (rnd(seed, (uint32_t)r + 50u) < 0.5f ? ',' : '/') : '/', col = fg;
            else if (k == rr) ch = hem ? (rnd(seed, (uint32_t)r + 70u) < 0.5f ? '.' : '\\') : '\\', col = fg;
            else {
                float q = rnd(seed + (uint32_t)(k + 200), (uint32_t)r);
                if (hem) ch = q < 0.42f ? (k < 0 ? G_ACUTE : '`') : q < 0.55f ? '-' : ' ';
                else if (k == 0 && q < 0.45f) ch = '|';
                else if (q < 0.20f) ch = k < 0 ? '/' : '\\';
                else if (q < 0.30f) ch = '\'';
            }
            if (snowy && ch != ' ' && k > -l && k < rr && !hem && rnd(seed + 9u, (uint32_t)(r * 31 + k + 99)) < 0.35f)
                ch = '~', col = 252;
            if (snowy && hem && (k == -l || k == rr)) col = 250;
            put(g, cx + k, y, ch, col);
        }
    }
    if (trunk) {
        if (rows > 13) {
            put(g, cx - 1, by, '|', inner);
            put(g, cx, by, ' ', 0);
            put(g, cx + 1, by, '|', inner);
        } else {
            put(g, cx, by, '|', inner);
        }
    }
}

/* The later rings of a set travel a little slower, so the spacing opens as they go. */
float ripple_radius(const Rings *r, int k, float since) {
    float gap = 1.45f / r->tilt; /* always leaves a dark row between two rings */
    return (since * r->speed - (float)k * gap) * (1.f - 0.06f * (float)k);
}

/* Two neighbouring rings push an image to opposite sides, so it swings as they pass. */
Push ripple_ready(const Rings *r, float since) {
    Push p = {.x = r->x, .y = r->y, .tilt = r->tilt, .far = ripple_radius(r, 0, since) + 3.f, .inner = 1e9f, .outer = -1e9f};
    for (int q = 0; q < r->count; q++) {
        float rad = ripple_radius(r, q, since);
        if (rad <= 0.f || rad >= r->reach) continue;
        p.rad[p.count] = rad, p.strong[p.count++] = q & 1 ? -(1.f - rad / r->reach) : 1.f - rad / r->reach;
        p.inner = fminf(p.inner, rad - 2.9f), p.outer = fmaxf(p.outer, rad + 2.9f);
    }
    return p;
}

float ripple_push(const Push *p, float x, float y) {
    float dx = x - p->x, dy = (y - p->y) / p->tilt, push = 0.f;
    if (fabsf(dy) > p->far || fabsf(dx) > p->far) return 0.f;
    float d = sqrtf(dx * dx + dy * dy);
    if (d < p->inner || d > p->outer) return 0.f;
    for (int q = 0; q < p->count; q++) {
        float off = fabsf(d - p->rad[q]) / 2.8f;
        if (off < 1.f) push += (1.f - off * off) * p->strong[q];
    }
    return push;
}

/* A ring is one unbroken curve at every age. What fades is its light: first a few long
 * stretches sink into the dark, then the rest follows. Nothing is ever cut into pieces,
 * because separate marks moving over the water read as creatures, not as a wave. */
void ripples(Grove *g, const Rings *r, float since) {
    static const uint8_t fade[] = {153, 110, 67, 60, 240, 238, 237, 236, 235, 234}; /* even steps to the eye */
    for (int k = r->count - 1; k >= 0; k--) {
        float rad = ripple_radius(r, k, since), age = rad / r->reach;
        if (rad < 0.7f || age >= 1.f) continue;
        float open = smooth(0.12f, 0.86f, age), all = 1.f - 0.95f * age - 0.07f * (float)k;
        int n = 20 + (int)(rad * 8.f);
        Pen p;
        Near near = {0};
        pen_begin(&p, g, 0);
        for (int i = 0; i <= n; i++) {
            float a = TAU * (float)i / (float)n, c = cosf(a), s = sinf(a), x = r->x + c * rad, y = r->y + s * rad * r->tilt;
            if (y < r->top) {
                pen_end(&p);
                continue;
            }
            /* Outside the window. The points are less than a column apart, so the pen still gets the last
             * ones before the edge, and the line enters the picture as it would have. */
            if (x < -2.f || x > (float)g->w + 2.f || y > (float)g->h + 2.f) continue;
            /* broad and fixed to the water, so a dim stretch stays where it is */
            float lobe = 0.5f - 0.5f * noise2_near(&near, (double)(c * 1.2f) + 7.0 * k, (double)(s * 1.2f), r->seed);
            float light = all - 0.34f * open * lobe - 0.10f * c * c - 1.6f * fmaxf(0.f, lobe - 1.f + 0.60f * open);
            if (light <= 0.f) {
                pen_end(&p);
                continue;
            }
            p.fg = fade[imin(9, (int)((1.f - light) * 10.f))];
            p.bulge = c < 0.f ? -1 : 1;
            pen_to(&p, x, y);
        }
        pen_end(&p);
    }
}
