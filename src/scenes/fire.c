/* fire - burning gas climbs out of a pile of wood, stretches, pinches off and goes out.
 *
 * Real flames do not sway from a fixed root. Hot gas leaves the wood slowly, speeds up as
 * it climbs, and carries its shape along: rings of rolling air squeeze the flame into necks
 * and bulges that travel upwards about once or twice a second, and the part above a neck
 * comes free and burns out. So everything here is a function of "parcel time": when the gas
 * now at a given height left the wood. Shapes rise, stretch and die; the base stays put.
 *
 * Depth comes from order. A dim, slow and smaller flame burns behind the pile, the main one
 * stands among the logs and a bright, short one licks up in front, each hiding what is
 * behind it. Logs are drawn between them, darker the further back they lie. */
#include "../grove.h"

#include <math.h>

/* What a cell of the pile is made of (kept in its colour), and how near it lies (its depth tag). */
enum { LIT = 1, DARK, GRAIN, SAWN, HEART, COAL, ASH };
enum { REAR = 3, MIDDLE, FRONT };

typedef struct {
    float x, base, tall, reach; /* middle column, row of the root, height, half width in rows */
    float quick, thin, crisp; /* how fast it lives; how readily it breaks into tongues; how much of its outline shows */
    uint32_t seed;
    const uint8_t *hot; /* nine colours, thin to dense */
    uint8_t edge[3];    /* outline: low, high, tips */
    Field f;
} Sheet;

typedef struct {
    float cx, ground, half, unit;
    int top;      /* no wood above this row */
    int first[4]; /* of the pieces at each depth, and the end of the last */
    Sheet sheet[3];
    float *near;            /* for each column: how close to the middle of the fire, 1 at best */
    struct Place *piece;    /* every cell of the pile, back to front */
} Plan;

struct Place {
    uint16_t x, y;
};

/* ---------- the pile ---------- */

typedef struct {
    float x0, y0, x1, y1; /* both ends, in rows from the middle of the pile and up from the ground */
    float r0, r1, bend;   /* thickness at either end, and how crooked it is */
    uint8_t depth, end;   /* end: 0 broken, 1 sawn face towards us */
} Log;

/* Back to front. Nobody stacks a fire neatly: thick and thin, straight and crooked, some
 * leaning into the flames, some lying across, one pointing at us. */
static const Log PILE[] = {
    {11.4f, 3.4f, -10.0f, 4.4f, 0.90f, 0.80f, 0.5f, REAR, 0},
    {-13.2f, 0.6f, -6.2f, 8.8f, 0.90f, 0.62f, 0.6f, MIDDLE, 0},
    {12.4f, 0.6f, 7.6f, 7.6f, 0.85f, 0.58f, -0.6f, MIDDLE, 0},
    {-13.6f, 3.0f, -6.0f, 1.2f, 0.40f, 0.30f, 0.7f, MIDDLE, 0},
    {12.6f, 1.6f, -7.0f, 4.9f, 1.25f, 0.95f, -0.5f, MIDDLE, 1},
    {-12.2f, 1.5f, 7.6f, 3.6f, 1.40f, 1.05f, 0.6f, FRONT, 1},
    {3.4f, 1.7f, 5.0f, 2.5f, 1.45f, 1.30f, 0.0f, FRONT, 1},
    {14.6f, 2.4f, 7.6f, 0.4f, 0.36f, 0.26f, -0.5f, FRONT, 0},
    {-7.0f, 0.4f, 0.6f, 0.9f, 0.60f, 0.50f, 0.3f, FRONT, 0},
};
#define LOGS (sizeof PILE / sizeof *PILE)

/* A point on a log: s along it (0..1), c across it (-1 the upper side, 1 the lower). */
static void on_log(const Plan *p, const Log *l, uint32_t id, float s, float c, float *x, float *y) {
    float dx = l->x1 - l->x0, dy = l->y0 - l->y1, len = sqrtf(dx * dx + dy * dy), nx = -dy / len, ny = dx / len;
    if (ny < 0.f) nx = -nx, ny = -ny; /* the normal points down */
    float r = mixf(l->r0, l->r1, s) * (1.f + 0.20f * noise1((double)(s * len * 0.60f), id + (c < 0.f ? 1u : 2u)));
    float off = l->bend * (sinf(s * 3.14159f) - 0.4f) * 0.8f + 0.14f * noise1((double)(s * len * 0.30f), id + 3u) + c * r;
    *x = p->cx + (l->x0 + dx * s + nx * off) * 2.f * p->unit;
    *y = p->ground - l->y0 * p->unit + (dy * s + ny * off) * p->unit;
}

static void mark(Grove *g, float x, float y, int ch, int stuff) {
    Cell *c = cell_at(g, (int)floorf(x), (int)floorf(y));
    if (c && c->z == g->z) *c = (Cell){(uint16_t)ch, (uint8_t)stuff, g->z};
}

static void log_draw(Grove *g, const Plan *p, const Log *l, uint32_t id) {
    float x, y, len = hypotf(l->x1 - l->x0, l->y1 - l->y0), unit = p->unit;
    float ds = 0.16f / (len * unit), rows = (l->r0 + l->r1) * unit; /* thickness as it appears */
    Pen pen;
    g->z = l->depth;
    if (rows < 1.05f) { /* a branch: one crooked line and a side twig */
        pen_begin(&pen, g, l->r0 > 0.38f ? LIT : DARK);
        for (float s = 0.f; s <= 1.f; s += ds) on_log(p, l, id, s, 0.f, &x, &y), pen_to(&pen, x, y);
        pen_end(&pen);
        on_log(p, l, id, 0.38f, 0.f, &x, &y);
        float dir = l->x1 > l->x0 ? -1.f : 1.f;
        for (float q = 0.f; q < 2.6f * unit; q += 0.1f) pen_to(&pen, x + dir * q * 1.5f, y - q * 0.75f);
        pen_end(&pen);
        g->z = 0;
        return;
    }
    for (float s = 0.f; s <= 1.f; s += ds) /* solid: it hides what lies behind */
        for (float c = -0.86f; c <= 0.86f; c += 0.07f) {
            on_log(p, l, id, s, c, &x, &y);
            put(g, (int)floorf(x), (int)floorf(y), ' ', 0);
        }
    /* Bark: a few short cracks that follow the wood. The rest stays empty, so that every log
     * reads as one round piece. */
    static const float turn[] = {-0.25f, 0.30f};
    for (int k = 0; k < 2; k++) {
        if (rows < 2.6f && k) continue;
        pen_begin(&pen, g, GRAIN);
        for (float s = 0.08f; s < 0.94f; s += ds) {
            float open = noise1((double)(s * len * 0.62f) + k * 17.0, id + 5u);
            if (open < 0.36f) {
                pen_end(&pen);
                continue;
            }
            on_log(p, l, id, s, turn[k] + 0.18f * noise1((double)(s * len * 0.9f) + k * 5.0, id + 6u), &x, &y);
            pen_to(&pen, x, y);
        }
        pen_end(&pen);
    }
    if (rows > 2.3f && rnd(id, 28u) < 0.6f) { /* a knot */
        on_log(p, l, id, rndr(id, 20u, 0.25f, 0.75f), rndr(id, 24u, -0.3f, 0.3f), &x, &y);
        mark(g, x, y, 'o', GRAIN);
    }
    for (int side = 1; side >= -1; side -= 2) { /* the shaded side is only hinted at */
        pen_begin(&pen, g, side < 0 ? LIT : DARK);
        for (float s = 0.f; s <= 1.f; s += ds) {
            if (side > 0 && noise1((double)(s * len * 0.42f), id + 7u) < -0.42f) {
                pen_end(&pen);
                continue;
            }
            on_log(p, l, id, s, (float)side, &x, &y);
            pen_to(&pen, x, y);
        }
        pen_end(&pen);
    }
    for (int far = 0; far < 2; far++) { /* the ends: broken wood is ragged */
        if (!far && l->end) continue;
        pen_begin(&pen, g, far ? DARK : LIT);
        for (float c = -1.f; c <= 1.f; c += 0.08f) {
            float jag = 0.55f * noise1((double)(c * 2.3f) + far * 9.0, id + 8u) * mixf(l->r0, l->r1, (float)far) / len;
            on_log(p, l, id, far ? 1.f + jag : -jag, c, &x, &y);
            pen_to(&pen, x, y);
        }
        pen_end(&pen);
    }
    if (l->end) { /* a sawn face, turned a little towards us */
        float r = l->r0 * unit * 1.02f, wide = r * 1.05f, x0, y0;
        on_log(p, l, id, 0.f, 0.f, &x0, &y0);
        x0 = floorf(x0) + 0.5f;
        if (r > 1.f) y0 = floorf(y0) + 0.5f;
        for (int yy = (int)floorf(y0 - r); yy <= (int)floorf(y0 + r); yy++)
            for (int xx = (int)floorf(x0 - wide); xx <= (int)floorf(x0 + wide); xx++) {
                float dx = ((float)xx + 0.5f - x0) / wide, dy = ((float)yy + 0.5f - y0) / r;
                if (dx * dx + dy * dy < 1.f) put(g, xx, yy, ' ', 0);
            }
        pen_begin(&pen, g, SAWN);
        for (float a = 0.f; a <= TAU + 0.05f; a += 0.04f) {
            pen.bulge = cosf(a) < 0.f ? -1 : 1;
            pen_to(&pen, x0 + cosf(a) * wide, y0 + sinf(a) * r);
        }
        pen_end(&pen);
        if (r > 2.6f) {
            pen_begin(&pen, g, HEART);
            for (float a = 0.f; a <= TAU + 0.05f; a += 0.06f) {
                pen.bulge = cosf(a) < 0.f ? -1 : 1;
                pen_to(&pen, x0 + cosf(a) * wide * 0.5f, y0 + sinf(a) * r * 0.5f);
            }
            pen_end(&pen);
        }
        put(g, (int)floorf(x0), (int)floorf(y0), r > 1.f ? '@' : 'o', HEART);
    }
    g->z = 0;
}

/* ---------- layout ---------- */

static const uint8_t DIM[9] = {52, 52, 88, 88, 88, 124, 124, 130, 130}, WARM[9] = {88, 124, 166, 202, 208, 214, 220, 228, 230},
                     BRIGHT[9] = {130, 166, 202, 208, 214, 220, 221, 229, 230};

#define SCRATCH 5 /* rows of a sheet's field, behind its samples, for burn() to work in */

static void layout(Grove *g) {
    float w = (float)g->w, h = (float)g->h, size = fminf(h, w * 0.42f), ground = h - fmaxf(0.4f, h * 0.045f);
    Plan p = {.cx = w * 0.5f, .ground = ground, .half = size * 0.60f, .unit = size / 30.f};
    float u = p.unit, root = ground - 4.3f * u, tall = fminf(root * 0.90f, size * 0.90f), reach = size * 0.40f;
    p.top = imax(0, (int)(ground - 11.f * u));
    p.sheet[0] = (Sheet){p.cx + 2.6f * u, root - 0.9f * u, tall * 0.80f, reach * 0.88f, 0.78f, 1.20f, -0.22f, g->seed + 60u, DIM, {88, 88, 52}, {0}};
    p.sheet[1] = (Sheet){p.cx, root, tall, reach * 0.88f, 1.f, 1.f, 0.f, g->seed, WARM, {130, 124, 88}, {0}};
    p.sheet[2] = (Sheet){p.cx - 1.4f * u, root + 1.5f * u, tall * 0.46f, reach * 0.62f, 1.12f, 1.25f, 0.10f, g->seed + 120u, BRIGHT, {166, 130, 124}, {0}};
    size_t need = 0;
    for (int k = 0; k < 3; k++) {
        Sheet *s = &p.sheet[k];
        int fw = (int)(s->reach * 4.8f) + 6, top = imax(0, (int)(s->base - s->tall * 1.25f)), fh = (int)s->base + 2 - top;
        s->f = (Field){(int)s->x - fw / 2, top, fw, fh, NULL};
        need += (size_t)(fw + 1) * (size_t)(fh + 1 + SCRATCH);
    }
    Plan *keep = grove_mem(g, sizeof p + sizeof(float) * (need + (size_t)g->w) + sizeof(struct Place) * (size_t)g->w * (size_t)(g->h - p.top));
    float *room = (float *)(keep + 1);
    for (int k = 0; k < 3; k++) {
        p.sheet[k].f.v = room;
        room += (size_t)(p.sheet[k].f.w + 1) * (size_t)(p.sheet[k].f.h + 1 + SCRATCH);
    }
    p.near = room;
    p.piece = (struct Place *)(void *)(room + g->w);
    for (int x = 0; x < g->w; x++) p.near[x] = 1.f - smooth(0.10f, 1.02f, fabsf((float)x + 0.5f - p.cx) / (p.half * 2.f));
    *keep = p;

    /* a bed of coals, and ash thinning out around it */
    g->z = REAR;
    for (int x = 0; x < g->w; x++)
        for (int y = (int)(ground - 2.6f * u); y <= (int)ground && y < g->h; y++) {
            float dx = ((float)x + 0.5f - p.cx) / (p.half * 1.45f), up = (ground - (float)y) / (3.2f * u + 0.5f), q = rnd(hash2((uint32_t)x, 31u), (uint32_t)(g->h - y));
            if (y < 0 || dx * dx + up * up > 0.9f + 0.25f * noise1(x * 0.4, 5u) || q > 0.80f) continue;
            static const char lump[] = ".:,o.,:-.,:.";
            put(g, x, y, lump[(int)(q * 14.9f)], COAL);
        }
    for (int x = 0; x < g->w; x++) {
        float d = fabsf((float)x + 0.5f - p.cx) / (p.half * 2.7f), v = noise1(x * 0.23, 51u) + 0.35f * noise1(x * 0.9, 52u) - d * d * 1.3f;
        Cell *c = cell_at(g, x, (int)ground);
        if (c && c->ch == ' ' && v > -0.30f && d < 0.85f && rnd(77u, (uint32_t)x) < 0.7f) put(g, x, (int)ground, v > 0.35f ? '_' : v > 0.05f ? ',' : '.', ASH);
    }
    g->z = 0;
    for (size_t k = 0; k < LOGS; k++) log_draw(g, &p, &PILE[k], 300u + (uint32_t)k * 41u);
    int n = 0;
    for (int depth = REAR; depth <= FRONT; depth++) {
        keep->first[depth - REAR] = n;
        for (int i = p.top * g->w; i < g->w * g->h; i++)
            if (g->cur[i].z == depth) p.piece[n++] = (struct Place){(uint16_t)(i % g->w), (uint16_t)(i / g->w)};
    }
    keep->first[3] = n;
}

/* ---------- flames ---------- */

/* Seconds since the gas at height u (0 at the wood, 1 at the tips) left the wood:
 * it starts slowly and accelerates, so shapes stretch as they rise. */
static float age_at(float u) { return 1.35f * (sqrtf(u * 1.9f + 0.045f) - 0.2121f); }

static void burn(Grove *g, const Sheet *s) {
    const Field *f = &s->f;
    double t = g->t * (double)s->quick;
    float gain = 0.80f + 0.20f * g->intensity, inv = 1.f / s->tall;
    for (int j = 0; j <= f->h; j++) {
        float *row = field_at(f, 0, j), y = (float)(f->y0 + j), u = (s->base - y) * inv;
        if (u < 0.f) u = 0.f;
        double born = t - (double)age_at(u); /* when this row's gas left the wood */
        /* Puffing: rolling air pinches the column, and the pinch rides up with the gas. The
         * beat wanders, as it does in the open. */
        float beat = (float)(born * 1.28 - floor(born * 1.28)) + 0.55f * noise1(born * 0.55, s->seed + 1u);
        float puff = sinf(beat * TAU), neck = 1.f + puff * 0.40f * smooth(0.10f, 0.75f, u);
        /* how much fuel was given off at that moment decides how far this parcel gets */
        float feed = 0.90f + 0.30f * noise1(born * 0.62, s->seed + 2u);
        /* air is drawn in from the sides, so the bed narrows into one column */
        float bed = s->reach * 2.f * (0.38f + 0.66f * powf(fmaxf(0.f, 1.f - u), 1.15f)) * (0.80f + 0.20f * smooth(0.f, 0.12f, u));
        float half = bed * neck * gain * (y > s->base ? 0.7f : 1.f); /* nothing licks out from under the logs */
        float sway = s->reach * (0.34f * noise1(born * 0.80, s->seed + 3u) * u + 0.10f * noise1(born * 2.1, s->seed + 4u) * smooth(0.f, 0.4f, u));
        float cut = 0.10f + 1.22f * powf(u, 1.45f) / feed + 0.5f * smooth(0.84f, 1.15f, u); /* what it takes to still burn up here */
        float point = smooth(0.12f, 0.60f, u); /* flames are round at the wood and end in points */
        NoiseRow long_lick, small, crest;
        noise_row(&long_lick, born * 1.55, s->seed + 5u);
        noise_row(&small, born * 2.9 + 11.0, s->seed + 6u);
        noise_row(&crest, born * 1.35 + 5.0, s->seed + 7u);
        float across = 1.f / fmaxf(half, 0.5f), wide = (1.f + 0.6f * u) / (s->reach * 0.46f), gust = (0.48f + 0.95f * u) * s->thin;
        /* One simple step after the other over the whole row, so that several columns are done at a time. */
        float *core = s->f.v + (size_t)(f->w + 1) * (size_t)(f->h + 1), *a = core + f->w + 1, *b = a + f->w + 1, *c = b + f->w + 1, *at = c + f->w + 1;
        int from = f->w + 1, to = 0;
        for (int i = 0; i <= f->w; i++) {
            float x = (float)(f->x0 + i) - s->x - sway, q = fabsf(x * across);
            core[i] = 1.f - q * (q + (1.12f - q) * point), at[i] = x * wide, row[i] = -1.f;
        }
        for (int i = 0; i <= f->w; i++)
            if (!(core[i] < -1.2f)) from = imin(from, i), to = i + 1;
        if (to <= from) continue;
        /* Licks: long tongues of hotter gas, narrow at the wood and drawn out above.
         * Two sets rise at different speeds, so shapes merge and divide on the way. */
        int many = to - from;
        core += from, a += from, b += from, c += from, at += from, row += from;
        noise_fill(&long_lick, at, a, many);
        for (int i = 0; i < many; i++) c[i] = at[i] * 2.1f + 7.f;
        noise_fill(&small, c, b, many);
        for (int i = 0; i < many; i++) c[i] = at[i] * 0.9f + 31.f;
        noise_fill(&crest, c, c, many);
        for (int i = 0; i < many; i++) {
            float edge = 0.56f - 1.45f * fabsf(c[i]); /* a crest, not a hump */
            float lick = (a[i] + (edge - a[i]) * 0.80f * point) * 0.70f + b[i] * (0.36f - 0.20f * point);
            row[i] = core[i] < -1.2f ? -1.f : core[i] * 0.80f + lick * gust - cut + 0.30f;
        }
    }
}

typedef struct {
    const Sheet *s;
    double t;
    int row;
    NoiseRow gaps;
} Rim;

/* The outline is hot gas thinning out, not a wall: it comes and goes along its length, and
 * what is missing drifts upwards with the flame. */
static int rim(void *ctx, int x, int y, float nx, float ny) {
    Rim *r = ctx;
    const Sheet *s = r->s;
    (void)nx, (void)ny;
    float u = (s->base - (float)y) / s->tall;
    if (y != r->row) {
        r->row = y;
        noise_row(&r->gaps, ((double)age_at(clampf(u, 0.f, 1.3f)) - r->t) * 5.0, s->seed + 8u);
    }
    if (noise_at(&r->gaps, (float)x * 0.45f) > s->crisp) return -1;
    return s->edge[u < 0.34f ? 0 : u < 0.68f ? 1 : 2];
}

static void flame_draw(Grove *g, const Sheet *s) {
    burn(g, s);
    double t = g->t * (double)s->quick;
    const Field *f = &s->f;
    Rim r = {.s = s, .t = t, .row = -1};
    g->z = 1;
    contour(g, f, 0.f, 0, true, rim, &r);
    g->z = 0;

    for (int j = 0; j < f->h; j++) {
        if (f->y0 + j >= g->h) break;
        float u = (s->base - (float)(f->y0 + j)) / s->tall, cool = 1.10f - 0.40f * u;
        const float *a = field_at(f, 0, j), *b = field_at(f, 0, j + 1);
        float *mid = s->f.v + (size_t)(f->w + 1) * (size_t)(f->h + 1); /* burn() is done with it */
        NoiseRow haze;
        noise_row(&haze, ((double)age_at(clampf(u, 0.f, 1.3f)) - t) * 6.5, s->seed + 9u);
        for (int i = 0; i < f->w; i++) mid[i] = (a[i] + a[i + 1] + b[i] + b[i + 1]) * 0.25f;
        for (int i = 0; i < f->w; i++) {
            if (i + 8 <= f->w) { /* dark on both sides of the flames: eight cells at a time */
                int any = 0;
                for (int k = 0; k < 8; k++) any |= mid[i + k] >= -0.26f;
                if (!any) {
                    i += 7;
                    continue;
                }
            }
            float v = mid[i];
            if (v < -0.26f) continue;
            Cell *c = cell_at(g, f->x0 + i, f->y0 + j);
            if (!c || c->ch != ' ') continue;
            if (v < 0.13f) { /* a haze of glow on both sides of the outline */
                float seen = noise_at(&haze, (float)(f->x0 + i) * 0.8f) + v * 1.6f;
                if (seen < 0.10f || c->z > 1) continue;
                *c = (Cell){(uint16_t)(v > 0.02f ? ':' : seen > 0.35f ? '.' : '\''), v > 0.02f ? s->edge[1] : 52, 1};
                continue;
            }
            float k = clampf(v * cool, 0.f, 1.f); /* cooler above */
            *c = (Cell){(uint16_t)tone_glyph(k * 0.72f), s->hot[imin(8, (int)(k * 9.f))], 1};
        }
    }
}

/* ---------- light on the wood ---------- */

static void wood(Grove *g, const Plan *p, int depth) {
    static const uint8_t lit[] = {237, 240, 94, 137, 137, 180}, dark[] = {235, 236, 237, 238, 94, 94}, sawn[] = {240, 137, 137, 137, 180, 180},
                         grain[] = {235, 236, 237, 238, 94, 94}, crack[] = {88, 130, 166, 208}, coal[] = {52, 88, 124, 166, 208, 214};
    double t = g->t;
    float flare = 0.10f * noise1(t * 1.9, g->seed + 41u) + 0.08f * noise1(t * 0.6, g->seed + 42u); /* the whole pile brightens together */
    Near near_by = {0};
    for (int i = p->first[depth - REAR]; i < p->first[depth - REAR + 1]; i++) {
        int x = p->piece[i].x, y = p->piece[i].y;
        const Cell *from = &g->back[(size_t)y * (size_t)g->w + (size_t)x];
        Cell *c = &g->cur[(size_t)y * (size_t)g->w + (size_t)x];
        *c = *from;
        if (from->ch == ' ') continue;
        float near = p->near[x], light = clampf(near * (depth == REAR ? 0.62f : 0.92f) + flare, 0.f, 0.99f), ember = 0.f;
        bool burns = from->fg == LIT ? near > 0.70f : from->fg == GRAIN ? near > 0.55f : from->fg == COAL; /* where it shows */
        if (burns) ember = noise2_near(&near_by, x * 0.17, y * 0.5 + t * 0.22, g->seed + 40u);
        switch (from->fg) {
        case LIT: /* charred where the fire has been longest, and glowing along the edge */
            c->fg = burns && ember > 0.22f ? crack[imin(3, (int)(ember * 4.4f))] : lit[(int)(light * 6.f)];
            break;
        case DARK: c->fg = dark[(int)(light * 6.f)]; break;
        case SAWN: c->fg = sawn[(int)(light * 6.f)]; break;
        case HEART: c->fg = dark[(int)(clampf(light + 0.25f, 0.f, 0.99f) * 6.f)]; break;
        case COAL: c->fg = coal[(int)(clampf(near * 0.72f + ember * 0.42f + flare, 0.f, 0.99f) * 6.f)]; break;
        case ASH: c->fg = light > 0.6f ? 94 : light > 0.3f ? 239 : 237; break;
        default: /* fire works its way along the cracks near the middle */
            c->fg = burns && ember > 0.05f ? crack[imin(3, (int)((ember + near - 0.55f) * 3.6f))] : grain[(int)(light * 6.f)];
        }
    }
}

static void draw(Grove *g) {
    const Plan *p = g->mem;
    double t = g->t;
    for (int i = 0; i < p->first[3]; i++) /* the pile is put back piece by piece, between the flames */
        g->cur[(size_t)p->piece[i].y * (size_t)g->w + (size_t)p->piece[i].x] = (Cell){' ', 0, 0};
    flame_draw(g, &p->sheet[0]);
    wood(g, p, REAR);
    flame_draw(g, &p->sheet[1]);
    wood(g, p, MIDDLE);
    flame_draw(g, &p->sheet[2]);
    wood(g, p, FRONT);

    /* Sparks ride the same gas and cool as they go. */
    const Sheet *m = &p->sheet[1];
    int sparks = (int)((m->tall < 9.f ? 4.f : 13.f) * g->intensity + 0.5f);
    for (int k = 0; k < sparks; k++) {
        uint32_t id = g->seed + 900u + (uint32_t)k * 17u;
        double period = 2.6 + 3.2 * rnd(id, 0), pos = t / period + rnd(id, 1);
        uint32_t turn = (uint32_t)(int64_t)floor(pos);
        float age = (float)(pos - floor(pos)) * 1.35f;
        if (age > 1.f) continue;
        float ride = age * (0.55f + 0.45f * age); /* gathering speed */
        float sx = p->cx + (rnd(id, turn * 3u + 2u) - 0.5f) * m->reach * 2.4f * (1.f - 0.5f * age);
        sx += noise1(age * 2.6 + turn * 5.0, id) * m->reach * 1.2f * age;
        float sy = m->base - 1.f - ride * m->tall * rndr(id, turn * 3u + 4u, 0.80f, 1.15f);
        const Cell *c = cell_at(g, (int)floorf(sx), (int)floorf(sy));
        if (c && (c->ch == ' ' || c->fg == 52) && c->z < REAR) dot(g, sx, sy, age < 0.35f ? 222 : age < 0.6f ? 208 : age < 0.82f ? 130 : 52, false);
    }
}

const Scene scene_fire = {"fire", "flames rise and break free above a pile of wood", 18, 0, NULL, layout, draw};
