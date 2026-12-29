/* lake - still water mirrors the range until a ripple disturbs the moonlight. */
#include "../grove.h"

#include <math.h>

typedef struct {
    int shore;
    float mx, my, mr;
    float lit, wide, power; /* column under the lit part of the moon; width of its path, 1 when full; its light */
} Plan;

/* Half the width of the moon's path at depth z, 0 at the far shore, 1 at the near edge. */
static float path_half(const Plan *p, float z) { return p->mr * (1.25f + 1.5f * z) * p->wide; }

static void layout(Grove *g) {
    Plan *p = grove_mem(g, sizeof *p + sizeof(float) * (size_t)(g->w + 1));
    float *y = (float *)(p + 1);
    float w = (float)g->w, h = (float)g->h;
    p->shore = (int)(h * 0.56f);
    p->mr = clampf(fminf(h * 0.115f, w * 0.045f), 1.f, 6.f);
    p->mx = w * 0.36f;
    p->my = fmaxf(p->mr + 0.5f, h * 0.15f);
    moon(g, p->mx, p->my, p->mr);
    p->lit = p->mx + moon_side(g) * p->mr * 2.f;
    p->wide = 0.40f + 0.60f * moon_light(g);
    p->power = moon_power(g);
    float base = (float)p->shore + 0.6f, per = clampf(h * 0.95f, 11.f, 60.f);
    /* both ranges stand in the light of the moon: 1 and 2 only mark outline and hatching for relief() */
    static const uint8_t far[] = {235, 236, 237, 238, 240, 242}, near[] = {236, 238, 60, 67, 110, 153};
    g->z = GROUND;
    mountains(g, y, base, h * 0.30f, per * 1.1f, g->seed + 31u, 1, -1);
    relief(g, y, base, h * 0.30f, 1, 1, p->lit, p->power, far);
    /* the near range stands to the sides and leaves the moon's path open */
    mountains(g, y, base, h * 0.42f, per * 1.3f, g->seed + 32u, 1, 2);
    relief(g, y, base, h * 0.42f, 1, 2, p->lit, p->power, near);
    for (int x = 0; x < g->w; x++)
        for (int r = p->shore; r < g->h; r++) put(g, x, r, ' ', 0);
    if (g->h >= 14)
        for (int k = 0; k < g->w / 3; k++) {
            uint32_t id = g->seed + 60u + (uint32_t)k;
            float x = ((float)k + rnd(id, 1)) * 3.f, dense = noise1(x * 0.05, g->seed + 33u) + 0.25f;
            if (dense > 0.f) pine(g, x, (float)p->shore - 0.5f, fmaxf(2.f, h * 0.13f * dense * rndr(id, 2, 0.6f, 1.3f)), 23, 235, id, false);
        }
    for (int x = 0; x < g->w; x++) {
        Cell *c = cell_at(g, x, p->shore - 1);
        if (c && c->ch == ' ') put(g, x, p->shore - 1, '_', fabsf((float)x - p->lit) < p->mr * 4.f * p->wide ? (p->power > 0.7f ? 103 : 60) : 238);
    }
    g->z = 0;
}

static int flip(int ch) {
    switch (ch) {
    case '/': return '\\';
    case '\\': return '/';
    case '_': return G_MACRON;
    case G_MACRON: return '_';
    case ',': return '`';
    case '`': return ',';
    case '.': return '\'';
    case '\'': case G_ACUTE: return '.';
    case '^': return 'v';
    default: return ch;
    }
}

/* The water keeps the light and shade of the land, but next to none of its colour. */
static int dimmer(int fg) {
    switch (fg) {
    case 153: return 60;
    case 110: return 240;
    case 67: return 239;
    case 60: return 237;
    case 23: return 236;
    default: return fg >= 238 && fg < 256 ? 236 : 235;
    }
}

static void draw(Grove *g) {
    const Plan *p = g->mem;
    float w = (float)g->w, h = (float)g->h;
    double t = g->t;
    star_field(g, g->w * p->shore / 30, p->shore - 1, 1.1f);

    /* Rings from a rising fish or a falling cone: rare, wide, slow. */
    Rings ring[2];
    Push push[2];
    float since[2];
    int rings = 0;
    for (int k = 0; k < 2; k++) {
        double pos = t / 19.0 + k * 0.5 + 0.18;
        uint32_t id = hash2(g->seed + 77u + (uint32_t)k, (uint32_t)(int64_t)floor(pos));
        float a = (float)(pos - floor(pos)) * 19.f - rnd(id, 1) * 5.f;
        if (a < 0.f) continue;
        float scale = 0.6f + 0.4f * h / 30.f;
        ring[rings] = (Rings){w * rndr(id, 2, 0.12f, 0.88f), (float)p->shore + (h - (float)p->shore) * rndr(id, 3, 0.25f, 0.8f), 0.263f,
                              3.3f * scale, 33.f * scale, (float)p->shore, 4, id};
        push[rings] = ripple_ready(&ring[rings], a);
        since[rings++] = a;
    }

    int depth = g->h - p->shore, bright = moon_tone(g, 4), soft = moon_tone(g, 3), edge = p->power > 0.7f ? 103 : 60;
    float calm = 0.55f + 0.45f * g->intensity;
    float at[GROVE_MAX_W], side[GROVE_MAX_W], wind[GROVE_MAX_W], stir[GROVE_MAX_W], path[GROVE_MAX_W]; /* one row */
    for (int r = p->shore; r < g->h; r++) {
        float z = ((float)(r - p->shore) + 0.5f) / (float)depth;
        /* rows nearer the viewer reflect higher ground, slightly stretched */
        int src = p->shore - 1 - (int)((float)(r - p->shore) * (float)p->shore / ((float)depth * 1.02f) + 0.5f);
        float swell = noise1(t * 0.55 + r * 0.71, g->seed + 5u) * (0.4f + 2.2f * z) * calm;
        /* the picture of the land leans to and fro as one piece, more so towards the viewer */
        float lean = noise1(t * 0.30 + r * 0.34, g->seed + 8u) * (0.2f + 2.4f * z) * calm;
        NoiseRow sway, spark, breath;
        noise_row(&sway, r * 0.9 - t * 0.3, g->seed + 6u);
        noise_row(&spark, r * 0.9 + t * 0.34, g->seed + 7u);
        noise_row(&breath, r * 0.9 + t * 0.075, g->seed + 9u);
        float half = path_half(p, z), sway0 = noise_from(&sway, t * 0.12), spark0 = noise_from(&spark, t * 0.16), breath0 = noise_from(&breath, t * 0.045);
        for (int x = 0; x < g->w; x++) at[x] = sway0 + (float)x * 0.05f, stir[x] = 0.f;
        noise_fill(&sway, at, side, g->w);
        for (int x = 0; x < g->w; x++) at[x] = breath0 + (float)x * (0.075f - 0.030f * z);
        noise_fill(&breath, at, wind, g->w);
        for (int k = 0; k < rings; k++) {
            const Push *q = &push[k];
            if (fabsf(((float)r + 0.5f - q->y) / q->tilt) > q->far) continue;
            for (int x = imax(0, (int)(q->x - q->far) - 1), last = imin(g->w - 1, (int)(q->x + q->far) + 1); x <= last; x++) stir[x] += ripple_push(q, (float)x + 0.5f, (float)r + 0.5f);
        }
        for (int x = 0; x < g->w; x++) {
            float shift = swell + side[x] * 1.6f * z * calm;
            shift += stir[x] * 2.4f;
            path[x] = fabsf((float)x + 0.5f - p->lit + shift * 0.8f) / half;
        }
        int still = (int)lroundf(lean);
        for (int x = 0; x < g->w; x++) {
            if (path[x] < 1.f) {
                float v = noise_at(&spark, spark0 + (float)x * (0.30f - 0.18f * z)) + 0.75f * (1.f - path[x] * path[x]) - 0.18f - 0.34f * (1.f - p->power);
                if (v > 0.50f) put(g, x, r, '=', bright);
                else if (v > 0.22f) put(g, x, r, '-', soft);
                else if (v > 0.02f) put(g, x, r, '~', edge);
                continue;
            }
            /* a breath of wind now and then draws a long, level streak across the picture */
            int sx = x + (stir[x] == 0.f ? still : (int)lroundf(lean + stir[x] * 2.4f));
            const Cell *s = src >= 0 && sx >= 0 && sx < g->w ? &g->back[(size_t)src * (size_t)g->w + (size_t)sx] : NULL;
            if (s && s->ch != ' ' && src < p->shore - 1 && wind[x] < 0.44f && s->z != 1) put(g, x, r, flip(s->ch), dimmer(s->fg));
            else if (wind[x] > 0.62f) put(g, x, r, '-', path[x] < 2.4f ? 60 : 236);
        }
    }

    g->z = 7;
    for (int k = 0; k < rings; k++) ripples(g, &ring[k], since[k]);
    g->z = 0;
    for (int r = p->shore; r < g->h; r++) { /* a ring that crosses the moon's path takes its colour */
        float half = path_half(p, ((float)(r - p->shore) + 0.5f) / (float)depth);
        for (int x = imax(0, (int)(p->lit - half)); x < imin(g->w, (int)(p->lit + half) + 1); x++) {
            Cell *c = cell_at(g, x, r);
            if (c->z != 7) continue;
            int level = c->fg == 153 ? 4 : c->fg == 110 ? 3 : c->fg == 67 ? 2 : c->fg == 60 ? 1 : c->fg == 240 ? 0 : -1;
            if (level >= 0) c->fg = (uint8_t)moon_tone(g, level);
        }
    }
}

const Scene scene_lake = {"lake", "ripples disturb moonlight beneath the mountains", 12, 0, NULL, layout, draw};
