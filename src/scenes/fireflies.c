/* fireflies - small lights drift and pulse among swaying reeds. */
#include "../grove.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define MAX_FLIES 40
#define SHORE 0.53f /* of the height: where the water begins on the far side */

typedef struct {
    float x, y, glow;
    float under; /* row of the water below it */
} Fly;

/* Where a reed stands never changes, nor how its bend grows along it. */
typedef struct {
    float x, len;
    uint32_t id;
    int steps, first; /* points along it; the first of them in Bank.arch */
    uint8_t fg;
    bool head;
} Reed;

typedef struct {
    int back, all; /* reeds behind the lights, and with those in front of them */
    float *arch;
    Reed reed[];
} Bank;

static void layout(Grove *g) {
    float w = (float)g->w, h = (float)g->h;
    float *y = grove_mem(g, sizeof(float) * (size_t)(g->w + 1));
    /* a far treeline and a nearer bank */
    for (int x = 0; x <= g->w; x++)
        y[x] = h * 0.44f - fabsf(noise1(x * 0.31, g->seed + 1u)) * h * 0.075f - noise1(x * 0.045, g->seed + 2u) * h * 0.05f;
    g->z = GROUND;
    ridge(g, y, 236, true);
    g->z = 0;
    /* the far shore of still water, with the trees and their mirror image, shorter and unsteady */
    float shore = h * SHORE;
    if (g->h >= 14)
        for (int x = 0; x < g->w; x++) {
            float broken = noise1(x * 0.21, g->seed + 6u);
            if (broken > -0.35f) put(g, x, (int)shore, '_', broken > 0.3f ? 238 : 236);
        }

    int back = (int)(w * 0.13f), front = (int)(w * 0.15f), n = 0, points = 0;
    Bank *b = grove_mem(g, sizeof *b + sizeof(Reed) * (size_t)(back + front));
    for (int i = 0; i < back; i++) {
        uint32_t id = g->seed + 2000u + (uint32_t)i;
        float x = ((float)i + rnd(id, 5)) / (float)back * w;
        float clump = 0.55f + 0.45f * noise1(x * 0.07, g->seed + 30u);
        if (rnd(id, 6) > 0.35f + 0.6f * clump) continue;
        b->reed[n++] = (Reed){.x = x, .len = h * rndr(id, 7, 0.20f, 0.34f) * (0.7f + 0.5f * clump), .id = id, .fg = 238, .head = rnd(id, 8) < 0.25f};
    }
    b->back = n;
    for (int i = 0; i < front; i++) {
        uint32_t id = g->seed + 3000u + (uint32_t)i;
        float x = ((float)i + rnd(id, 5)) / (float)front * w;
        float edge = fabsf(x / w - 0.47f) * 2.f; /* open water in the middle */
        float clump = 0.35f + 0.65f * noise1(x * 0.055, g->seed + 31u) + edge * 0.7f;
        if (clump < 0.25f || rnd(id, 6) > clump + 0.25f) continue;
        float len = h * rndr(id, 7, 0.38f, 0.78f) * clampf(clump, 0.5f, 1.0f), most = h * rndr(id, 10, 0.40f, 0.49f); /* below the treetops */
        b->reed[n++] = (Reed){.x = x, .len = fminf(len, most), .id = id, .fg = rnd(id, 9) < 0.5f ? 65 : 64, .head = rnd(id, 8) < 0.38f};
    }
    b->all = n;
    for (int i = 0; i < n; i++) b->reed[i].steps = (int)(b->reed[i].len * 4.f), b->reed[i].first = points, points += b->reed[i].steps + 1;
    /* now that the length is known, the same again with room for the points behind it */
    size_t reeds = sizeof *b + sizeof(Reed) * (size_t)n;
    Bank *copy = malloc(reeds);
    if (!copy) abort();
    memcpy(copy, b, reeds);
    b = grove_mem(g, reeds + sizeof(float) * (size_t)points);
    memcpy(b, copy, reeds);
    free(copy);
    b->arch = (float *)(void *)((char *)b + reeds);
    for (int i = 0; i < n; i++)
        for (int s = 0; s <= b->reed[i].steps; s++) b->arch[b->reed[i].first + s] = powf((float)s / (float)b->reed[i].steps, 1.8f);
}

static int lit(int base, const Fly *f, int n, float x, float y) {
    float sum = 0.f;
    for (int i = 0; i < n; i++) {
        float dx = (f[i].x - x) * 0.5f, dy = f[i].y - y, d = dx * dx + dy * dy;
        if (d < 14.f) sum += f[i].glow * (1.f - d / 14.f);
    }
    if (sum > 0.62f) return 150;
    if (sum > 0.30f) return 107;
    return base;
}

static int ember(float b) { /* colour for a brightness, 0 when too dim to show */
    static const uint8_t ramp[] = {0, 58, 100, 142, 185, 227, 229};
    return ramp[imax(0, imin(6, (int)(b * 7.f)))];
}

/* A light that glides. A letter can only sit in a cell, but a ring sits high in one and an
 * 'o' sits low, so together they rest at two heights per row. The glow around it is lit by
 * the distance from the true position to where each character has its ink, so it leans
 * ahead a little more every frame, and the step itself falls where both sides look alike. */
static void light(Grove *g, float x, float y, float b) {
    if (b < 0.42f) {
        dot(g, x, y, imax(58, ember(b)), false);
        return;
    }
    int cx = (int)floorf(x), cy = (int)floorf(y);
    float v = y - floorf(y);
    bool high = v < 0.43f || v > 0.93f;
    cy += v > 0.93f;
    put(g, cx, cy, high ? G_DEGREE : 'o', ember(b));
    if (g->h < 12) return;
    static const int8_t at[][2] = {{-1, 0}, {1, 0}, {-2, 0}, {2, 0}, {0, -1}, {0, 1}};
    for (int k = 0; k < 6; k++) {
        Cell *c = cell_at(g, cx + at[k][0], cy + at[k][1]);
        if (!c || c->ch != ' ') continue;
        float ink = k == 4 ? 0.80f : k == 5 ? 0.15f : high ? 0.24f : 0.56f; /* height of the ink within its cell */
        float ex = ((float)(cx + at[k][0]) + 0.5f - x) * 0.5f, ey = (float)(cy + at[k][1]) + ink - y;
        float i = (b - 0.40f) * 1.7f * (1.f - (ex * ex + ey * ey) / 0.80f);
        if (i > 0.13f) *c = (Cell){(uint16_t)(k == 4 ? '.' : k == 5 || high ? '\'' : '-'), (uint8_t)(i > 0.58f ? 143 : i > 0.34f ? 100 : 58), 9};
    }
}

/* Its image in the water: the same light upside down, short, far dimmer and nearly still. */
static void mirror(Grove *g, const Fly *f) {
    static const uint8_t ramp[] = {235, 236, 236, 58, 58, 58, 100};
    float shore = (float)g->h * SHORE, below = 2.f * f->under - f->y;
    if (f->y > f->under || g->h < 14) return;
    int reach = 1 + (int)((below - shore) * 0.11f);
    for (int k = -reach; k <= reach; k++) {
        int r = (int)floorf(below) + k;
        if (r <= (int)shore || r >= g->h) continue;
        float far = fabsf((float)r + 0.5f - below) / ((float)reach + 0.8f), light = f->glow * (1.f - far * far) * 0.85f;
        float mid = f->x + noise1((double)((float)r * 0.9f) + g->t * 0.22, g->seed + 60u), wide = 0.5f + 1.35f * light * (0.75f + 0.25f * noise1((double)((float)r * 1.7f) - g->t * 0.2, g->seed + 61u));
        for (int x = (int)floorf(mid - wide + 0.5f); x < (int)floorf(mid + wide + 0.5f); x++) {
            Cell *c = cell_at(g, x, r);
            float v = light * (1.f - 0.5f * fabsf((float)x + 0.5f - mid) / wide);
            if (c && c->ch == ' ' && v > 0.14f) *c = (Cell){(uint16_t)(k & 1 ? '-' : '~'), ramp[imin(6, (int)(v * 7.f))], 0};
        }
    }
}

/* A reed bends more towards its tip; gusts travel across the bank. */
static void reed(Grove *g, const Reed *r, const float *arch, const Fly *fly, int flies) {
    float x = r->x, len = r->len;
    int fg = r->fg, n = 0;
    uint32_t id = r->id;
    double t = g->t;
    float gust = noise1(t * 0.115 - x * 0.028, g->seed + 20u) + 0.30f * noise1(t * 0.29 - x * 0.06, g->seed + 21u);
    float lean = rndr(id, 1, -0.62f, 0.62f) * len, bend = gust * len * 0.42f;
    float foot = (float)g->h + 0.4f;
    Fly f[MAX_FLIES]; /* those that are close enough to shine on it */
    float around = fabsf(lean + bend) + (0.62f * len + 0.25f * fabsf(bend)) + 8.f;
    for (int i = 0; i < flies; i++)
        if (fabsf(fly[i].x - x) < around) f[n++] = fly[i];
    Pen p;
    pen_begin(&p, g, fg);
    int steps = r->steps;
    float px = x, py = foot, sag = fabsf(lean + bend) * 0.16f;
    for (int s = 0; s <= steps; s++) {
        float u = (float)s / (float)steps;
        px = x + (lean + bend) * arch[s];
        py = foot - len * u + sag * u * u * u;
        if ((s & 3) == 0) p.fg = lit(fg, f, n, px, py);
        pen_to(&p, px, py);
    }
    pen_end(&p);
    if (r->head) {
        int hx = (int)px, hy = (int)py, c = lit(fg == 238 ? 94 : 137, f, n, px, py) == 150 ? 180 : fg == 238 ? 94 : 137;
        put(g, hx, hy, '#', c);
        if (len > 8.f) put(g, (int)(px - (lean + bend) * 1.8f / len), hy + 1, '#', c);
        put(g, (int)(px + (lean + bend) * 0.8f / len), hy - 1, '\'', c);
    } else if (len > 6.f) { /* a blade folding away */
        float u = 0.45f, dir = rnd(id, 2) < 0.5f ? -1.f : 1.f;
        float bx = x + (lean + bend) * powf(u, 1.8f), by = foot - len * u;
        pen_begin(&p, g, fg);
        for (int s = 1; s <= 12; s++) {
            float k = (float)s / 12.f;
            float lx = bx + dir * len * 0.62f * k + bend * 0.25f * k, ly = by - len * 0.30f * k * (1.7f - 1.35f * k);
            if (s == 1) p.fg = lit(fg, f, n, lx, ly);
            pen_to(&p, lx, ly);
        }
        pen_end(&p);
    }
}

static void draw(Grove *g) {
    float w = (float)g->w, h = (float)g->h;
    double t = g->t;
    Fly fly[MAX_FLIES];
    int n = (int)(clampf(w * h / 120.f, 3.f, 34.f) * (0.4f + 0.6f * g->intensity));
    n = imin(n, MAX_FLIES);
    star_field(g, (int)(w * h * 0.010f), (int)(h * 0.32f), 1.3f);
    /* Every light keeps the same slow time. Now and then they fall into step, so that one swell
     * of light crosses the meadow, and then they drift apart again. */
    float step = smooth(-0.15f, 0.55f, noise1(t * 0.021 + 0.35, g->seed + 50u)), loose = 1.f - 0.84f * step;
    for (int i = 0; i < n; i++) {
        uint32_t id = g->seed + 700u + (uint32_t)i * 13u;
        double s = t * (0.027 + 0.024 * rnd(id, 1)) + rnd(id, 2) * 90.0;
        /* slow wander over the whole meadow plus small loops */
        float x = 0.5f + 0.72f * noise1(s, id) + 0.035f * sinf((float)(t * 0.48) + (float)i * 1.7f);
        float y = 0.60f + 0.42f * noise1(s * 1.2 + 40.0, id + 1u) + 0.022f * cosf((float)(t * 0.38) + (float)i);
        double beat = t / 4.7 + (double)(loose * 3.f * rnd(id, 4)) + (double)(loose * 0.8f * noise1(t * 0.05, id + 3u)) - (double)(0.45f * x * (1.f - loose));
        float b = (float)(beat - floor(beat));
        float quiet = smooth(-0.75f, -0.3f, noise1(t * 0.07, id + 6u));
        /* quick swell, long afterglow */
        float glow = b < 0.16f ? smooth(0.f, 0.16f, b) : b < 0.62f ? 1.f - smooth(0.16f, 0.62f, b) : 0.f;
        float low = h * (SHORE + 0.05f + 0.30f * rnd(id, 8));
        fly[i] = (Fly){x * w, y * h, glow * quiet, fmaxf(low, y * h + 1.5f)};
    }
    Fly shining[MAX_FLIES];
    int some = 0;
    for (int i = 0; i < n; i++) {
        if (fly[i].glow > 0.10f) mirror(g, &fly[i]);
        if (fly[i].glow > 0.f) shining[some++] = fly[i];
    }

    const Bank *b = g->mem;
    for (int i = 0; i < b->back; i++) reed(g, &b->reed[i], b->arch + b->reed[i].first, shining, some);
    for (int i = 0; i < n; i += 2) /* half the lights pass behind the front reeds */
        if (fly[i].glow > 0.10f) light(g, fly[i].x, fly[i].y, fminf(fly[i].glow, 0.54f));
    for (int i = b->back; i < b->all; i++) reed(g, &b->reed[i], b->arch + b->reed[i].first, shining, some);
    for (int i = 0; i < n; i++) {
        float glow = fly[i].glow;
        if (glow > 0.10f && ((i & 1) || glow >= 0.55f)) light(g, fly[i].x, fly[i].y, glow);
    }
}

const Scene scene_fireflies = {"fireflies", "small lights pulse among swaying reeds", 18, 0, NULL, layout, draw};
