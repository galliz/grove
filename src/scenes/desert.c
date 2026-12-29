/* desert - wind lifts sand from moonlit dune ridges. */
#include "../grove.h"

#include <math.h>

#define DUNES 4

typedef struct {
    float mx, my, mr;
    float lit, power; /* column under the lit part of the moon, and its light: 1 when full */
    int layers;
} Plan;

static const struct {
    float y, tall, period;
    uint8_t line[6], shade, ripple; /* outline: dark to bright */
} DUNE[DUNES] = {
    {0.50f, 0.10f, 0.95f, {236, 237, 238, 239, 241, 243}, 236, 236},
    {0.62f, 0.17f, 1.55f, {237, 239, 59, 95, 138, 181}, 237, 238},
    {0.80f, 0.27f, 2.25f, {239, 59, 95, 137, 180, 223}, 239, 95},
    {1.02f, 0.24f, 3.00f, {59, 95, 137, 180, 223, 230}, 95, 95},
};
enum { OUTLINE = 1, EDGE = 2 }; /* stand-in colours until the light falls on them */

static float *profile(Grove *g, int k) { return (float *)((Plan *)g->mem + 1) + (size_t)k * (size_t)(g->w + 1); }

/* Moonlight on the dune just drawn: slopes that face the moon are bright, the others dim. The edge
 * that runs forward from a crest catches less, and loses it on the way down. */
static void moonlight(Grove *g, const Plan *p, int k) {
    const float *y = profile(g, k), base = (float)g->h * DUNE[k].y, tall = (float)g->h * DUNE[k].tall;
    for (int x = 0; x < g->w; x++) {
        float face = slope_faces(g, y, x, p->lit, 4.2f), up = clampf((base - y[x]) / tall, 0.f, 1.f);
        for (int r = imax(0, (int)fminf(y[x], y[x + 1]) - 1); r < g->h; r++) {
            Cell *c = cell_at(g, x, r);
            if (c->fg != OUTLINE && c->fg != EDGE) continue;
            float light = c->fg == OUTLINE ? 0.48f + 0.36f * face + 0.14f * up : 0.62f - 0.30f * clampf(((float)r - y[x]) / (tall * 1.2f), 0.f, 1.f);
            c->fg = DUNE[k].line[imax(0, imin(5, (int)(light * p->power * 6.f)))];
        }
    }
}

static void layout(Grove *g) {
    float w = (float)g->w, h = (float)g->h;
    Plan *p = grove_mem(g, sizeof *p + sizeof(float) * DUNES * (size_t)(g->w + 1));
    p->mr = clampf(fminf(h * 0.12f, w * 0.045f), 1.f, 6.f);
    p->mx = w * 0.24f;
    p->my = fmaxf(p->mr + 0.5f, h * 0.19f);
    p->layers = DUNES;
    moon(g, p->mx, p->my, p->mr);
    p->lit = p->mx + moon_side(g) * p->mr * 2.f;
    p->power = moon_power(g);
    g->z = GROUND;
    for (int k = 0; k < p->layers; k++) {
        float *y = profile(g, k), per = clampf(DUNE[k].period * h, 14.f, 210.f), tall = h * DUNE[k].tall;
        uint32_t seed = g->seed + 20u + (uint32_t)k * 9u;
        float off = rnd(seed, 1) * per;
        for (int x = 0; x <= g->w; x++) {
            /* long windward climb, short slip face */
            float best = 0.f, pos = ((float)x + off) / per;
            for (int c = (int)floorf(pos) - 1; c <= (int)floorf(pos) + 1; c++) {
                float px = (float)c + rndr(seed, (uint32_t)(c + 50), 0.35f, 0.75f), ph = rndr(seed, (uint32_t)(c + 90), 0.55f, 1.f);
                float d = pos - px, v = d < 0 ? 1.f + d / 0.85f : 1.f - d / 0.40f;
                if (v <= 0.f) continue;
                v = d < 0 ? v * v * (2.2f - 1.2f * v) : v * v * (3.f - 2.f * v) * 0.6f + v * 0.4f;
                best = fmaxf(best, v * ph);
            }
            y[x] = h * DUNE[k].y - tall * best - noise1(x * 0.02, seed + 3u) * h * 0.02f;
        }
        ridge(g, y, OUTLINE, true);
        /* Each crest runs forward as a sinuous edge between moonlight and shade. */
        for (int x = 3; x < g->w - 3; x++) {
            if (!(y[x] <= y[x - 1] && y[x] < y[x + 1] && y[x] <= y[x - 3] && y[x] < y[x + 3])) continue;
            float bottom = k + 1 < DUNES ? h * (DUNE[k + 1].y + 0.02f) : h, drop = bottom - y[x];
            if (drop < 2.5f) continue;
            uint32_t id = seed + (uint32_t)x;
            int away = (float)x < p->lit - 6.f ? -1 : 1; /* the side the moon does not reach */
            float swing = per * rndr(id, 1, 0.10f, 0.20f), sx = 0.f;
            Pen pen;
            pen_begin(&pen, g, EDGE);
            for (float s = 0.f; s < 1.f; s += 0.01f) {
                float yy = y[x] + 0.5f + s * drop;
                sx = (float)x + 0.5f - swing * sinf(s * 3.6f) * (0.35f + s) + s * per * 0.10f;
                if (s > 0.86f) break;
                pen_to(&pen, sx, yy);
                /* the lee side holds shadow, densest under the edge */
                if ((int)(yy - 0.01f) != (int)(yy + drop * 0.01f)) {
                    int row = (int)yy, reach = (int)(per * 0.16f * (0.35f + s));
                    for (int q = 1; q <= reach; q++) {
                        int cx = (int)sx + q * away;
                        Cell *c = cell_at(g, cx, row);
                        if (!c || c->ch != ' ' || (float)row < y[cx] + 0.4f) continue;
                        float d = 1.f - (float)q / (float)reach + 0.25f * noise2(cx * 0.4, row * 0.8, id);
                        if (d > 0.62f) put(g, cx, row, ':', DUNE[k].shade);
                        else if (d > 0.34f && ((cx + row) & 1)) put(g, cx, row, '.', DUNE[k].shade);
                    }
                }
            }
            pen_end(&pen);
        }
        /* wind ripples on the lit slopes */
        if (k >= 1)
            for (int x = 0; x < g->w; x++)
                for (int r = (int)y[x] + 2; r < g->h; r++) {
                    Cell *c = cell_at(g, x, r);
                    if (!c || c->ch != ' ' || (r + k) % 2) continue;
                    float v = noise2(x * 0.075 + r * 0.31, r * 0.7, seed + 5u);
                    if (v > 0.50f) put(g, x, r, v > 0.66f ? '~' : '-', DUNE[k].ripple);
                }
        moonlight(g, p, k);
    }
    g->z = 0;
}

static void draw(Grove *g) {
    const Plan *p = g->mem;
    float w = (float)g->w, h = (float)g->h, span = w + 30.f;
    double t = g->t;
    float swell = noise1(t * 0.09, g->seed + 70u);
    swell *= swell < 0.f ? 1.f : 0.4f; /* the lulls are deeper than the gusts are strong */
    star_field(g, g->w * g->h / 55, (int)(h * 0.52f), 1.1f);
    static const uint8_t sand[DUNES][3] = {{236, 238, 240}, {238, 95, 137}, {95, 137, 180}, {95, 180, 223}};
    for (int k = 1; k < p->layers; k++) {
        const float *y = profile(g, k);
        int n = (int)(w * (0.25f + 0.17f * (float)k) * g->intensity);
        float speed = 5.f + 3.4f * (float)k;
        for (int i = 0; i < n; i++) {
            uint32_t id = g->seed + 4000u + (uint32_t)(k * 3000 + i);
            double pos = t * speed * rndr(id, 1, 0.75f, 1.3f) / span + rnd(id, 2);
            uint32_t lap = (uint32_t)(int64_t)floor(pos);
            float x = (float)(pos - floor(pos)) * span - 15.f;
            int cx = (int)floorf(x);
            if (cx < 1 || cx >= g->w - 1) continue;
            /* gusts are fronts that travel along the ridge with the wind; between them the air clears */
            float gust = noise1(x * 0.035 - t * speed * 0.028, g->seed + 60u + (uint32_t)k) + swell;
            float slope = y[cx + 1] - y[cx - 1]; /* positive on the lee side */
            float strength = gust * 0.9f - rnd(id, lap + 3u) * 0.75f;
            if (strength < 0.f) continue;
            /* grains hug the windward slope, then sail off the crest */
            int up = imax(0, cx - (int)(h * 0.38f));
            float crest = fminf(y[cx], y[up] + (y[cx] - y[up]) * 0.35f);
            float lift = powf(rnd(id, lap + 4u), 2.2f) * (0.8f + h * 0.045f);
            float py = (slope > 0.12f ? crest : y[cx]) - 0.25f - lift + 0.3f * noise1(x * 0.12 + i, id);
            int lvl = strength > 0.5f ? 2 : strength > 0.22f ? 1 : 0;
            float f = py - floorf(py);
            Cell *c = cell_at(g, cx, (int)floorf(py));
            if (!c) continue;
            int ch = lvl == 2 ? (f < 0.4f ? G_MACRON : f < 0.75f ? '-' : '_') : f < 0.34f ? '\'' : f < 0.67f ? G_MIDDOT : '.';
            if (lvl == 2 && rnd(id, 5) < 0.3f) ch = '~';
            put(g, cx, (int)floorf(py), ch, sand[k][strength * p->power > 0.5f ? 2 : strength * p->power > 0.22f ? 1 : 0]);
        }
    }
}

const Scene scene_desert = {"desert", "sand blows across moonlit dune ridges", 14, 0, NULL, layout, draw};
