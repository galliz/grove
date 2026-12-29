/* cave - droplets gather on stalactites and fall into a still pool. */
#include "../grove.h"

#include <math.h>

#define MAX_DRIPS 9
#define TILT 0.24f

typedef struct {
    float x, tip;
} Drip;

typedef struct {
    Drip drip[MAX_DRIPS];
    int n;
    float pool; /* row of the far shore */
} Plan;

/* A row of cones; each leaves its own profile bump. dir +1 hangs, -1 stands. */
static float cones(float x, float step, float len, float thin, uint32_t seed, float *tip_x) {
    float best = 0.f;
    int c = (int)floorf(x / step);
    for (int k = c - 1; k <= c + 1; k++) {
        float cx = ((float)k + rndr(seed, (uint32_t)(k + 40), 0.2f, 0.8f)) * step;
        float l = len * powf(rnd(seed, (uint32_t)(k + 80)), 1.5f), half = step * 0.5f * thin * (0.45f + 0.55f * l / len);
        float d = fabsf(x - cx) / half;
        if (d >= 1.f) continue;
        float v = l * powf(1.f - d, 1.5f);
        if (v > best) {
            best = v;
            if (tip_x) *tip_x = cx;
        }
    }
    return best;
}

static void layout(Grove *g) {
    float w = (float)g->w, h = (float)g->h;
    Plan *p = grove_mem(g, sizeof *p + sizeof(float) * (size_t)(g->w + 1));
    float *y = (float *)(p + 1);
    p->pool = h * 0.74f;

    /* a deeper chamber, barely lit */
    for (int x = 0; x <= g->w; x++) {
        float e = fabsf((float)x / w - 0.5f) * 2.f;
        y[x] = h * 0.05f + e * e * h * 0.20f + cones((float)x, fmaxf(5.f, h * 0.26f), h * 0.34f, 0.9f, g->seed + 11u, NULL);
    }
    ridge(g, y, 236, false);

    /* the near ceiling, thick at the sides */
    float step = clampf(fminf(h * 0.42f, w * 0.25f), 7.f, 26.f);
    for (int x = 0; x <= g->w; x++) {
        float e = fabsf((float)x / w - 0.48f) * 2.f;
        y[x] = h * (0.055f + 0.17f * powf(e, 2.4f)) + noise1(x * 0.11, g->seed + 2u) * h * 0.022f +
               cones((float)x, step, h * 0.50f, 1.f, g->seed + 3u, NULL) + 0.55f * cones((float)x + 3.f, step * 0.45f, h * 0.17f, 0.9f, g->seed + 4u, NULL);
    }
    for (int x = 0; x < g->w; x++)
        for (int r = 0; r <= (int)fmaxf(y[x], y[x + 1]) && r < g->h; r++) put(g, x, r, ' ', 0);
    ridge(g, y, 137, false);
    for (int x = 1; x < g->w - 1; x++) { /* flowstone: strokes that follow the hang of the rock */
        float hang = y[x] - h * 0.10f;
        for (int r = 0; r < (int)y[x]; r++) {
            Cell *c = cell_at(g, x, r);
            if (!c || c->ch != ' ') continue;
            float v = noise2(x * 0.55, r * 0.13, g->seed + 5u) + 0.10f * noise2(x * 0.2, r * 0.9, g->seed + 6u);
            if (v > 0.44f && (float)r > hang * 0.12f) {
                float sl = y[x + 1] - y[x - 1];
                put(g, x, r, v > 0.62f ? (sl > 1.1f ? '\\' : sl < -1.1f ? '/' : '|') : r & 1 ? '\'' : ':', v > 0.6f ? 95 : 237);
            }
        }
    }

    /* drips hang from real tips: local maxima of the ceiling, above open water */
    float gap = fmaxf(4.f, w / 11.f), last = -gap;
    for (int x = 2; x < g->w - 2 && p->n < MAX_DRIPS; x++)
        if (y[x] >= y[x - 1] && y[x] > y[x + 1] && y[x] > h * 0.14f && y[x] - y[imax(0, x - 4)] > 1.2f && y[x] - y[imin(g->w, x + 4)] > 1.2f && y[x] < p->pool - 3.f && (float)x > w * 0.12f &&
            (float)x < w * 0.88f && (float)x - last >= gap) {
            int row = (int)y[x] + 1; /* hang from the last drawn stroke, not from the ideal tip */
            for (int k = 0; k < 3; k++) {
                const Cell *a = cell_at(g, x, row - 1), *l = cell_at(g, x - 1, row - 1), *r = cell_at(g, x + 1, row - 1);
                if (a->ch != ' ' || l->ch != ' ' || r->ch != ' ') break;
                row--;
            }
            p->drip[p->n++] = (Drip){(float)x + 0.5f, (float)row};
            last = (float)x;
        }

    /* stalagmites and boulders on the shores */
    for (int x = 0; x <= g->w; x++) {
        float e = fabsf((float)x / w - 0.5f) * 2.f, bank = smooth(0.50f, 1.f, e);
        y[x] = h * (1.10f - 0.36f * bank) - bank * cones((float)x + 9.f, step * 0.8f, h * 0.42f, 0.95f, g->seed + 8u, NULL) -
               noise1(x * 0.13, g->seed + 9u) * h * 0.025f * bank;
    }
    /* far shore line behind them */
    for (int x = 0; x < g->w; x++)
        if (noise1(x * 0.09, g->seed + 10u) > -0.45f) put(g, x, (int)p->pool, '_', 238);
    ridge(g, y, 101, true);
    for (int x = 1; x < g->w - 1; x++)
        for (int r = (int)y[x] + 1; r < g->h; r++) {
            Cell *c = cell_at(g, x, r);
            if (!c) continue;
            c->z = 3;
            float v = noise2(x * 0.5, r * 0.25, g->seed + 12u);
            if (c->ch == ' ' && v > 0.46f) put(g, x, r, v > 0.62f ? '|' : '\'', 237), cell_at(g, x, r)->z = 3;
        }
}

static void draw(Grove *g) {
    const Plan *p = g->mem;
    float h = (float)g->h;
    double t = g->t;
    int shore = (int)p->pool + 1;

    /* still water: slow glints and faint upright reflections of the stone */
    Near near = {0};
    for (int r = shore; r < g->h; r++)
        for (int x = 0, high = -1; x < g->w; x++) {
            Cell *c = cell_at(g, x, r);
            if (c->z == 3) continue;
            if (x > high) high = noise2_high(&near, x, g->w, 0.085, t * 0.05, r * 1.3 + t * 0.09, g->seed + 20u, 0.50f);
            float v = x == high ? noise2_near(&near, x * 0.085 + t * 0.05, r * 1.3 + t * 0.09, g->seed + 20u) : -1.f;
            if (v > 0.50f) *c = (Cell){v > 0.70f ? '~' : '-', v > 0.64f ? 60 : 24, 0};
            else {
                int src = shore - 2 * (r - shore) - 3;
                const Cell *s = src >= 0 ? &g->back[src * g->w + x] : NULL;
                if (s && s->fg == 137 && s->ch != ' ' && ((x + r) & 1)) *c = (Cell){'\'', 236, 0};
            }
        }

    float gravity = 13.f + h * 0.62f;
    for (int k = 0; k < p->n; k++) {
        const Drip *d = &p->drip[k];
        uint32_t base = g->seed + 700u + (uint32_t)k * 5u;
        float land = p->pool + (h - p->pool) * rndr(base, 1, 0.22f, 0.72f), drop = land - d->tip;
        float fall = sqrtf(2.f * drop / gravity);
        double period = (6.0 + 9.0 * rnd(base, 2)) / (0.35 + 0.65 * g->intensity) + 3.0;
        double pos = t / period + rnd(base, 3);
        float a = (float)((pos - floor(pos)) * period), hang = (float)period - fall;
        int cx = (int)d->x;
        /* rings from the drop that has just landed */
        float since = a;
        float speed = 2.6f + h * 0.05f;
        ripples(g, &(Rings){d->x, land, TILT, speed, 5.f * speed, p->pool + 1.f, 3, base}, since - 0.10f);
        if (since < 0.42f) { /* a small crown of splash */
            float up = sinf(since / 0.42f * 3.14159f) * (0.6f + h * 0.03f);
            put(g, cx - 1 - (since > 0.2f), (int)(land - up), '\'', 153);
            put(g, cx + 1 + (since > 0.2f), (int)(land - up), '`', 153);
            if (since < 0.2f) put(g, cx, (int)land, 'o', 195);
        }
        /* gathering, swelling, letting go */
        if (a < hang) {
            float s = a / hang;
            if (s > 0.18f) put(g, cx, (int)d->tip, s < 0.42f ? '\'' : s < 0.68f ? G_ACUTE : s < 0.90f ? 'o' : '0', s < 0.5f ? 67 : s < 0.8f ? 110 : 195);
        } else {
            float f = a - hang, yy = d->tip + 0.5f * gravity * f * f;
            put(g, cx, (int)yy, f > fall * 0.5f ? '|' : 'o', 195);
            if (f > fall * 0.5f) put(g, cx, (int)yy - 1, '\'', 67);
        }
    }
    /* the near shore stands in front of the water */
    for (int i = shore * g->w; i < g->w * g->h; i++)
        if (g->back[i].z == 3) g->cur[i] = g->back[i];
}

const Scene scene_cave = {"cave", "droplets form on stalactites and fall into a pool", 16, 0, NULL, layout, draw};
