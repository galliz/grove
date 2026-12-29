/* pond - rings spread among lily pads and reeds. */
#include "../grove.h"

#include <math.h>

#define MAX_PADS 26
#define TILT 0.27f /* rows per column of a circle seen at a low angle */

typedef struct Flower Flower;

typedef struct {
    float x, y, r, notch;
    uint32_t id;
    const Flower *flower;
    int first, cells; /* how it looks at rest */
} Pad;

typedef struct { /* one character of a pad */
    int at;
    Cell cell;
} Piece;

typedef struct {
    Pad pad[MAX_PADS];
    int n;
    Piece piece[];
} Plan;

/* Different water lilies: art, the colour of each character, palette, and the pad size each needs. */
struct Flower {
    const char *art, *key;
    uint8_t pal[4];
    float needs, dx, dy;
};

#define IRIS "  ,\n (|)\n(\\|/)\n `Y´", "  b\n aba\nabcba\n ddd", {97, 140, 183, 65} /* violet spires on a stem */

static const Flower FLOWER[] = {
    /* pink lotus, half open */
    {"  _/\\_\n.\\\\||//.\n `-..-´", "  abba\nabbccbba\n dddddd", {175, 182, 224, 65}, 5.2f, 4.f, 2.6f},
    {IRIS, 5.0f, 2.5f, 3.2f},
    /* yellow cup */
    {" .-^-.\n(\\\\|//)\n `~-~´", " aabaa\nabbcbba\n ddddd", {178, 221, 229, 65}, 4.8f, 3.5f, 2.4f},
    {IRIS, 4.4f, 2.5f, 3.2f},
    /* coral rosette seen from above */
    {" ,~-~.\n( {o} )\n `~-~´", " aabaa\na bcb a\n aabaa", {167, 210, 223, 65}, 4.6f, 3.5f, 1.6f},
    /* small ones: bud, blossom, bell */
    {".^.\n\\|/", "bbb\naca", {175, 182, 224, 65}, 2.8f, 1.5f, 1.4f},
    {" _\n(o)\n ¯", " a\naba\n a", {189, 220, 224, 65}, 3.0f, 1.5f, 1.6f},
    {" ,\n(_)\n |", " a\naba\n d", {221, 229, 224, 65}, 2.8f, 1.5f, 2.2f},
};
#define LARGE_FLOWERS 5
#define FLOWERS (int)(sizeof FLOWER / sizeof *FLOWER)

/* A pad lies quite still until a ring lifts it. */
static void lily(Grove *g, const Pad *p, float lift) {
    const Flower *flower = p->flower;
    float x = p->x, y = p->y - lift * 0.45f, rx = p->r, ry = p->r * TILT, a0 = p->notch;

    for (int j = (int)floorf(y - ry); j <= (int)floorf(y + ry); j++)
        for (int i = (int)floorf(x - rx); i <= (int)floorf(x + rx); i++) {
            float dx = ((float)i + 0.5f - x) / rx, dy = ((float)j + 0.5f - y) / ry;
            if (dx * dx + dy * dy < 0.92f) put(g, i, j, ' ', 0);
        }
    float cut = 0.30f;
    int rim = lift > 0.35f ? 150 : rnd(p->id, 6) < 0.4f ? 71 : 65;
    Pen pen;

    pen_begin(&pen, g, rim);
    int n = 16 + (int)(p->r * 9.f);
    for (int i = 0; i <= n; i++) {
        float a = a0 + cut + (TAU - 2.f * cut) * (float)i / (float)n;

        pen_to(&pen, x + cosf(a) * rx, y + sinf(a) * ry);
    }

    for (float s = 1.f; s > 0.2f; s -= 0.05f) pen_to(&pen, x + cosf(a0 - cut) * rx * s, y + sinf(a0 - cut) * ry * s);
    for (float s = 0.2f; s < 1.f; s += 0.05f) pen_to(&pen, x + cosf(a0 + cut) * rx * s, y + sinf(a0 + cut) * ry * s);
    pen_end(&pen);
    if (flower) stamp_keyed(g, (int)floorf(x - flower->dx), (int)floorf(y - flower->dy), flower->art, flower->key, flower->pal);
}

/* Draws a pad at rest on the empty canvas, notes its characters if there is room, and wipes them off. */
static int note(Grove *g, const Pad *p, Piece *out) {
    int n = 0;
    g->z = 1;
    lily(g, p, 0.f);
    g->z = 0;
    for (int i = 0; i < g->w * g->h; i++) {
        Cell *c = &g->cur[i];
        if (!c->z) continue;
        if (out) out[n] = (Piece){i, {c->ch, c->fg, 0}};
        n++;
        *c = (Cell){' ', 0, 0};
    }
    return n;
}

static void layout(Grove *g) {
    Plan plan = {.n = 0}, *p = &plan;
    float w = (float)g->w, h = (float)g->h, unit = clampf(fminf(w * 0.12f, h * 0.25f), 4.f, 13.f);
    /* Pads gather in two drifts, leaving open water between; reject overlaps. */
    for (uint32_t k = 0; k < 260 && p->n < imin(MAX_PADS, 5 + g->w * g->h / 330); k++) {
        uint32_t id = g->seed + 40u + k * 7u;
        float u = rnd(id, 1), v = rnd(id, 2), y = h * (0.20f + 0.76f * v), near = 0.55f + 0.65f * v;
        /* sizes and places in half rows: the near and the far rim of a pad at rest are then drawn alike */
        float deep = fmaxf(1.f, floorf(unit * near * rndr(id, 3, 0.65f, 1.12f) * TILT * 2.f + 0.5f) * 0.5f), r = deep / TILT, x = floorf(u * w) + 0.5f;
        y = deep == floorf(deep) ? floorf(y) + 0.5f : floorf(y + 0.5f);
        float away = fabsf(u - 0.46f - 0.22f * (v - 0.5f));
        if (away < 0.21f || rnd(id, 4) < 0.25f) continue;
        bool clear = true;
        for (int i = 0; i < p->n && clear; i++) {
            float dx = (x - p->pad[i].x), dy = (y - p->pad[i].y) / TILT, d = r + p->pad[i].r;
            clear = dx * dx + dy * dy > d * d * 1.35f;
        }
        if (!clear) continue;
        int at = p->n++;
        while (at > 0 && p->pad[at - 1].y > y) p->pad[at] = p->pad[at - 1], at--; /* far to near */
        /* The slit is on the near side, where it can be seen, and never straight ahead. */
        float slit = rndr(id, 5, 0.30f, 1.05f);
        p->pad[at] = (Pad){.x = x, .y = y, .r = r, .notch = rnd(id, 7) < 0.5f ? slit : TAU * 0.5f - slit, .id = id};
    }
    int kind = (int)(rnd(g->seed, 95u) * 100.f), small = kind, cells = 0;
    for (int i = 0; i < p->n; i++) {
        Pad *q = &p->pad[i];
        if (rnd(q->id, 8) < 0.42f) { /* take the kinds in turn, so neighbours differ */
            int n = 0;
            while (n < LARGE_FLOWERS && q->r < FLOWER[(kind + n) % LARGE_FLOWERS].needs) n++;
            if (n < LARGE_FLOWERS) q->flower = &FLOWER[(kind + n) % LARGE_FLOWERS], kind += n + 1;
            else {
                const Flower *f = &FLOWER[LARGE_FLOWERS + small % (FLOWERS - LARGE_FLOWERS)];
                if (q->r >= f->needs) q->flower = f, small += 1;
            }
        }
        q->first = cells, q->cells = note(g, q, NULL), cells += q->cells;
    }
    Plan *keep = grove_mem(g, sizeof plan + sizeof(Piece) * (size_t)cells);
    *keep = plan;
    for (int i = 0; i < keep->n; i++) note(g, &keep->pad[i], keep->piece + keep->pad[i].first);
}

static void draw(Grove *g) {
    const Plan *p = g->mem;
    float w = (float)g->w, h = (float)g->h;
    double t = g->t;

    /* faint sky on the water */
    Near near = {0};
    for (int r = 0; r < g->h; r++) {
        if ((r * 5 + 2) % 3 == 0) continue;
        for (int x = 0; (x = noise2_high(&near, x, g->w, 0.12, t * 0.07, r * 1.1 + t * 0.06, g->seed + 3u, 0.62f)) < g->w;) {
            int64_t here = near.i; /* a patch of light ends no sooner than this cell of the noise */
            do {
                float v = noise2_near(&near, x * 0.12 + t * 0.07, r * 1.1 + t * 0.06, g->seed + 3u);
                if (v > 0.62f) put(g, x, r, v > 0.76f ? '~' : '-', v > 0.74f ? 24 : 236);
            } while (++x < g->w && near.i == here);
        }
    }

    float ring_x[8], ring_y[8], ring_r[8];
    int rings = 0, drops = (int)clampf(w * h / 700.f * g->intensity, 1.f, 8.f);
    for (int k = 0; k < drops; k++) {
        double period = 10.0 + 5.0 * rnd(g->seed + 90u, (uint32_t)k), pos = t / period + (double)k / drops + 0.1;
        uint32_t id = hash2(g->seed + 91u + (uint32_t)k, (uint32_t)(int64_t)floor(pos));
        float a = (float)((pos - floor(pos)) * period) - rnd(id, 1) * 1.5f;
        float cx = w * rndr(id, 2, 0.08f, 0.92f), cy = h * rndr(id, 3, 0.14f, 0.94f);
        if (rnd(id, 4) < 0.6f) cx = w * (0.46f + 0.22f * (cy / h - 0.5f)) + w * rndr(id, 5, -0.14f, 0.14f); /* open water */
        if (a < 0.f) continue;
        float speed = 2.9f + 0.05f * h;
        if (a < 0.28f) { /* the touch that starts it */
            put(g, (int)cx, (int)cy, a < 0.14f ? 'o' : '-', 195);
            continue;
        }
        ripples(g, &(Rings){cx, cy, TILT, speed, 6.f * speed, 0.f, 3, id}, a);
        ring_x[rings] = cx;
        ring_y[rings] = cy;
        ring_r[rings++] = a * speed;
    }

    for (int i = 0; i < p->n; i++) { /* a passing ring lifts each pad in turn */
        const Pad *q = &p->pad[i];
        float lift = 0.f;
        for (int k = 0; k < rings; k++) {
            float dx = q->x - ring_x[k], dy = (q->y - ring_y[k]) / TILT;
            float d = (sqrtf(dx * dx + dy * dy) - q->r * 0.6f - ring_r[k]) / 4.f;
            if (d * d < 1.f) lift = fmaxf(lift, (1.f - d * d) * fmaxf(0.f, 1.f - ring_r[k] / (6.f * (2.9f + 0.05f * h))));
        }
        if (lift > 0.f) lily(g, q, lift);
        else
            for (int k = q->first; k < q->first + q->cells; k++) g->cur[p->piece[k].at] = p->piece[k].cell;
    }

    /* reeds lean in from the near corners */
    static float arch[61]; /* how a reed bends along its length */
    if (arch[60] == 0.f)
        for (int s = 0; s <= 60; s++) arch[s] = powf((float)s / 60.f, 1.9f);
    int n = (int)(w * 0.09f);
    for (int k = 0; k < n; k++) {
        uint32_t id = g->seed + 300u + (uint32_t)k;
        float side = (float)(k & 1), off = ((float)(k / 2) + rnd(id, 2)) / ((float)n * 0.5f);
        float x = side > 0 ? w - off * w * 0.17f : off * w * 0.15f, len = h * rndr(id, 3, 0.30f, 0.72f) * (1.f - off * 0.5f);
        float bend = len * (rndr(id, 4, -0.15f, 0.62f) * (side > 0 ? -1.f : 1.f) + 0.13f * noise1(t * 0.3 + x * 0.05, g->seed + 301u));
        static const uint8_t tone[] = {236, 237, 58, 64, 100};
        float shift = rnd(id, 5);
        Pen pen;
        pen_begin(&pen, g, 0);
        for (int s = 0; s <= 60; s++) { /* dark at the foot, light towards the tip */
            float u = (float)s / 60.f;
            pen.fg = tone[imin(4, (int)(u * 3.6f + 1.1f * shift))];
            pen_to(&pen, x + bend * arch[s], h + 0.4f - len * (u - 0.14f * u * u * u));
        }
        pen_end(&pen);
    }
}

const Scene scene_pond = {"pond", "rings spread among lily pads and reeds", 12, 0, NULL, layout, draw};
