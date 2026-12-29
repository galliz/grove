/* A window in the rain: drops land, gather, merge and run down, and rain falls outside.
 * It keeps its state at the start of g->state and the wet trails at the start of g->mem. */
#include "grove.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define WARMUP 75.0 /* seconds of rain before the first frame */
#define TICK 0.05 /* fixed simulation step: the frame rate never changes the physics */
#define WIDE 1.02f    /* from this size on, a drop is drawn three columns wide */

void *glass_layout(Grove *g, size_t more) {
    Glass *s = g->state;
    int w = g->w, h = g->h;
    /* carry the wet trails over to the new size */
    uint8_t *keep = malloc((size_t)w * (size_t)h);
    if (keep) {
        const uint8_t *old = g->mem;
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++)
                keep[y * w + x] = s->w ? old[(y * s->h / h) * s->w + x * s->w / w] : 0;
    }
    size_t own = ((size_t)w * (size_t)h + 15) & ~(size_t)15;
    uint8_t *wet = grove_mem(g, own + more);
    if (keep) memcpy(wet, keep, (size_t)w * (size_t)h);
    free(keep);
    s->w = w;
    s->h = h;
    return wet + own;
}

static void add(Glass *s, float x, float y, float r, uint32_t seed) {
    if (s->n >= GLASS_DROPS) return;
    uint32_t id = seed + 7919u * s->next++;
    s->bead[s->n++] = (Bead){.x = x, .y = y, .r = r, .hold = rndr(id, 1, 0.66f, 1.15f), .look = true, .id = id};
}

static int column(const Glass *s, const Bead *b) { return (int)floorf(b->x * (float)s->w); }
static int row(const Glass *s, const Bead *b) { return (int)floorf(b->y * (float)s->h); }
static int beside(const Glass *s, const Bead *b) { return b->r >= WIDE && s->h >= 20; } /* columns drawn on either side */

/* Drops meet when nothing is left between them on screen: side by side, or the lower edge of
 * a wide one on top of the next. What lies above has just been passed or left behind. */
static bool touching(const Glass *s, const Bead *b, const Bead *o) {
    float down = (o->y - b->y) * (float)s->h;
    if (down < -1.f || down > 2.f) return false;
    int dx = abs(column(s, o) - column(s, b)), dy = row(s, o) - row(s, b), wide = beside(s, b) + beside(s, o);
    return (dy == 0 && dx <= wide + 1) || (dy == 1 && wide && dx <= 1);
}

/* Two drops become one. It holds the water of both, up to the largest size, and settles
 * where their weight lies: in the middle for equal drops, near the larger one otherwise. */
static void merge(Bead *b, Bead *o) {
    float mine = b->r * b->r, theirs = o->r * o->r, all = mine + theirs;
    b->pull = ((b->x + b->pull) * mine + (o->x + o->pull) * theirs) / all - b->x;
    if (b->v > 0.f) {
        b->y = fmaxf(b->y, o->v > 0.f ? o->y : 0.f); /* never back up */
        b->v = fminf(fmaxf(b->v, o->v) + o->r * 1.4f, 13.f);
    } else {
        b->y = (b->y * mine + o->y * theirs) / all;
    }
    b->r = fminf(GLASS_LARGEST, sqrtf(all));
    b->look = true;
    o->r = 0.f;
}

/* The wet line a drop leaves has one cell per row, so it bends where the drop glides sideways. */
static void wipe(Grove *g, int x0, int y0, int x1, int y1) {
    Glass *s = g->state;
    uint8_t *wet = g->mem;
    if (x0 != x1 && x0 >= 0 && x0 < s->w && y0 >= 0 && y0 < s->h && y0 == y1) wet[y0 * s->w + x0] = 0;
    if (x1 >= 0 && x1 < s->w)
        for (int y = imax(0, y0 == y1 ? y0 : y0 + 1); y <= y1 && y < s->h; y++) wet[y * s->w + x1] = 255;
}

static void run(Grove *g, int i) {
    Glass *s = g->state;
    Bead *b = &s->bead[i];
    float fw = (float)s->w, fh = (float)s->h, dt = (float)TICK;
    /* Runs stick and slip: a slow noise throttles the terminal speed. */
    float grip = smooth(-0.55f, 0.25f, noise1(s->clock * 0.75 + (b->id & 1023u), b->id));
    float want = (1.2f + (b->r - 0.5f) * 11.f) * (0.08f + 0.92f * grip);
    b->v += (want - b->v) * fminf(1.f, dt * 3.2f);
    float y0 = b->y * fh;
    int above = row(s, b);
    b->y += b->v * dt / fh;
    b->x += noise1(b->y * fh * 0.22, b->id + 3u) * b->v * 0.20f * dt / fw;
    b->r -= b->v * 0.0105f * dt * (b->r > 0.9f ? 1.9f : 1.f); /* water left behind */
    int now = row(s, b);
    uint32_t id = b->id;
    float x = b->x;
    if (b->r < 0.52f) { /* spent: it beads up again */
        b->v = 0.f;
        b->hold = b->r + 0.35f + 0.3f * rnd(id, 9);
    }
    if (above != now && rnd(id, (uint32_t)now) < 0.10f) add(s, x, (y0 - 0.4f) / fh, 0.15f + 0.16f * rnd(id, (uint32_t)now + 500u), g->seed);
}

void glass_tick(Grove *g) {
    Glass *s = g->state;
    float fw = (float)s->w, fh = (float)s->h, dt = (float)TICK;
    s->clock += TICK;

    s->due += fw * fh * 0.0030f * g->intensity * (0.8f + 0.5f * noise1(s->clock * 0.08, g->seed + 4u)) * dt;
    while (s->due >= 1.f) {
        s->due -= 1.f;
        uint32_t k = g->seed + 31u * s->next;
        add(s, rnd(k, 1), rnd(k, 2), 0.14f + 0.38f * rnd(k, 3) * rnd(k, 4) * rnd(k, 5), g->seed);
    }

    for (int i = 0; i < s->n; i++) {
        Bead *b = &s->bead[i];
        if (b->r <= 0.f) continue;
        /* Of the drops that sit still, a few gather water until they run; the rest dry off. */
        float fate = rnd(b->id, 5), before = b->r;
        if (b->v > 0.f || b->r > 0.52f || fate > 0.62f) b->r += 0.0260f * dt * (0.4f + 1.2f * fate);
        else if ((b->r -= 0.0110f * dt) < 0.10f) {
            b->r = 0.f;
            continue;
        }
        if (before < WIDE && b->r >= WIDE) b->look = true;
        int x0 = column(s, b), y0 = row(s, b);
        bool moving = b->v > 0.f || b->pull != 0.f;
        if (b->pull != 0.f) { /* the two halves flow together */
            float step = fabsf(b->pull) * fw < 0.02f ? b->pull : b->pull * 0.34f;
            b->x += step, b->pull -= step;
            b->look = true;
        }
        if (b->v <= 0.f && b->r >= b->hold) b->v = 0.4f;
        if (b->v > 0.f) run(g, i);
        if (moving) wipe(g, x0, y0, column(s, b), row(s, b));
        if (b->v <= 0.f && !b->look) continue;
        b->look = false;
        for (int j = 0; j < s->n; j++) {
            Bead *o = &s->bead[j];
            if (j == i || o->r <= 0.f || (b->v <= 0.f && o->v > 0.f)) continue; /* the one that runs decides */
            if (touching(s, b, o)) merge(b, o);
        }
    }
    int m = 0;
    for (int i = 0; i < s->n; i++)
        if (s->bead[i].r > 0.f && s->bead[i].y < 1.04f && s->bead[i].x > -0.02f && s->bead[i].x < 1.02f) s->bead[m++] = s->bead[i];
    s->n = m;
}

static void dry(Grove *g, float dt) { /* trails thin out and vanish */
    Glass *s = g->state;
    uint8_t *wet = g->mem;
    s->owed += dt * 26.0;
    int k = (int)s->owed;
    s->owed -= k;
    if (k)
        for (int i = 0; i < s->w * s->h; i++) wet[i] = (uint8_t)imax(0, wet[i] - k);
}

void glass_init(Grove *g) { /* start with a window that has been rained on for a while */
    Glass *s = g->state;
    int n = imin((int)((float)(g->w * g->h) * 0.010f), 120);
    for (int i = 0; i < n; i++) {
        uint32_t k = g->seed + 77u + (uint32_t)i * 5u;
        add(s, rnd(k, 1), rnd(k, 2), 0.13f + 0.85f * rnd(k, 3) * rnd(k, 4) * rnd(k, 5), g->seed);
    }
    for (int i = 0; i < (int)(WARMUP / TICK); i++) {
        glass_tick(g);
        if (i % 4 == 0) dry(g, 0.2f);
    }
}

/* The rain outside: thin strokes that fall behind the glass, dim enough to look past. The
 * nearer ones are longer, brighter and faster, and fewer. Each keeps its own pace; how many
 * fall at once swells and eases over about half a minute. */
void glass_rain(Grove *g) {
    static const struct {
        float per, speed, len; /* strokes per thousand cells, rows per second, rows */
        uint8_t head, tail;
    } FAR[] = {{10.0f, 19.2f, 1.4f, 237, 235}, {7.0f, 28.8f, 2.6f, 239, 236}, {3.0f, 39.6f, 4.0f, 241, 238}};
    float w = (float)g->w, h = (float)g->h;
    double t = g->t;
    float slant = 0.07f + 0.07f * noise1(t * 0.05, g->seed + 6u); /* columns per row: a light wind */
    for (int k = 0; k < 3; k++) {
        int n = (int)(w * h * 0.001f * FAR[k].per * g->intensity + 0.5f);
        for (int i = 0; i < n; i++) {
            uint32_t id = g->seed + 9000u + (uint32_t)(k * 2500 + i);
            float len = FAR[k].len * rndr(id, 1, 0.8f, 1.2f), path = h + len + h * rnd(id, 2); /* a pause of its own before the next */
            double period = path / (FAR[k].speed * rndr(id, 3, 0.88f, 1.12f)), pos = t / period + rnd(id, 4);
            uint32_t turn = (uint32_t)(int64_t)floor(pos);
            double from = (floor(pos) - rnd(id, 4)) * period;
            if (rnd(id, turn * 2u + 10u) > 0.62f + 0.38f * noise1(from * 0.035, g->seed + 7u)) continue;
            float low = (float)(pos - floor(pos)) * path, high = low - len, x = rnd(id, turn * 2u + 11u) * (w + h * 0.15f) - h * 0.15f;
            for (int y = imax(0, (int)floorf(high)); y <= (int)floorf(low) && y < g->h; y++) {
                float a = fmaxf(high, (float)y) - (float)y, b = fminf(low, (float)y + 1.f) - (float)y;
                if (b - a < 0.18f) continue;
                Cell *c = cell_at(g, (int)floorf(x + slant * (float)y), y);
                if (!c) continue;
                int ch = b - a > 0.55f ? '|' : a + b < 0.8f ? '\'' : a + b > 1.2f ? '.' : G_MIDDOT;
                *c = (Cell){(uint16_t)ch, low - (float)y < len * 0.45f ? FAR[k].head : FAR[k].tail, 0};
            }
        }
    }
}

void glass_draw(Grove *g) {
    Glass *s = g->state;
    const uint8_t *wet = g->mem;
    /* wetness, 255 fresh: the line starts to fade at once, then breaks into dots */
    static const struct {
        uint8_t above, fg, ch;
    } trail[] = {{234, 67, '|'}, {186, 60, '|'}, {164, 239, '|'}, {140, 239, ':'}, {105, 238, ':'}, {70, 237, ':'}, {24, 236, 0}};
    double target = g->t + WARMUP; /* whole ticks only */
    for (int guard = 0; s->clock + TICK <= target && guard < 200; guard++) glass_tick(g);
    dry(g, (float)g->dt);

    int w = g->w, h = g->h;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            int v = wet[y * w + x];
            if (v < 24) continue;
            const uint8_t *next = y < h - 1 ? &wet[(y + 1) * w + x] : NULL;
            int left = next && !*next && x > 0 ? next[-1] : 0, right = next && !*next && x < w - 1 ? next[1] : 0;
            int k = 0;
            while (v <= trail[k].above && k < 6) k++;
            int ch = trail[k].ch == '|' && right >= v && right > left ? '\\' : trail[k].ch == '|' && left >= v ? '/' : trail[k].ch ? trail[k].ch : G_MIDDOT;
            if (k == 6 && (hash2((uint32_t)x, (uint32_t)y) & 3)) continue;
            put(g, x, y, ch, trail[k].fg);
        }

    for (int i = 0; i < s->n; i++) {
        const Bead *b = &s->bead[i];
        float x = b->x * (float)w, y = b->y * (float)h, f = y - floorf(y);
        int cx = (int)floorf(x), cy = (int)floorf(y);
        /* while it glides aside, the line above it is still in the next column */
        bool tail = cy < 1 || cy > h || cx < 1 || cx >= w - 1 || wet[(cy - 1) * w + cx] > 215 || imax(wet[(cy - 1) * w + cx - 1], wet[(cy - 1) * w + cx + 1]) <= 215;
        if (b->v <= 0.f && b->r < 0.30f) dot(g, x, y, 60, false);
        else if (b->r < 0.48f) put(g, cx, cy, f < 0.5f ? '\'' : ',', 67);
        else if (b->r < 0.66f) put(g, cx, cy, f < 0.35f ? G_DEGREE : 'o', 110);
        else if (!beside(s, b)) {
            put(g, cx, cy, b->r < 0.85f ? 'o' : '0', b->v > 0.f ? 195 : 153);
            if (b->v > 1.f && tail) put(g, cx, cy - 1, f < 0.5f ? '\'' : '|', 110);
        } else { /* a heavy drop, wide enough to draw */
            if (tail) put(g, cx, cy - 1, b->v > 5.f ? '|' : G_ACUTE, 110);
            put(g, cx - 1, cy, '(', 153);
            put(g, cx, cy, f < 0.5f ? '\'' : '.', 231);
            put(g, cx + 1, cy, ')', 153);
            put(g, cx, cy + 1, G_MACRON, 110);
        }
    }
}
