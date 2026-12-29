/* storm - lightning lights up clouds that are otherwise lost in the dark, behind a rainy window.
 *
 * The clouds are heaps of round puffs. They drift, rise and dissolve all the time, but nothing
 * is seen of them until lightning strikes. They are drawn in line only: every puff keeps the
 * part of its outline that no nearer puff hides, and the inside stays empty.
 *
 * What the lines look like is decided by light in a real volume. The same puffs fill a box of
 * sky, fourteen layers deep, with density; light spreads from the channel and is swallowed on
 * its way through. So the lines around the channel are white, sides turned towards it are
 * brighter than those turned away, and a heap behind another one stays dim.
 *
 * That picture is worked out once per stroke. The flicker only changes its colours, so the
 * drawing itself never churns. A flash has at most three strokes, and the next flash is
 * seconds away: at normal speed there are never more than three pulses in one second. */
#include "../grove.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* Lengths are in units: a thirtieth of the window height, which is one row of a 30-row window
 * and two columns. x runs to the right, y down, z away from us. */
#define DEEP 14     /* layers, near to far */
#define LAYER 1.25f /* their distance */
#define STROKES 3
#define LAMPS 6
#define SLOT 7.5 /* seconds; one flash falls somewhere in each */

enum { NOTHING, FAR_OFF, INSIDE, BOLT };

typedef struct {
    float x, y, z, power;
} Lamp;

typedef struct {
    int kind, strokes, tint;
    double at;
    uint32_t id;
    float when[STROKES], power[STROKES], fall[STROKES];
    float x, y, z; /* where it begins */
} Flash;

typedef struct {
    Glass glass; /* first */
    int64_t lit; /* the flash whose light is being worked out, */
    int done;    /* and how much of that is finished */
    Flash flash;
} State;

typedef struct {
    float unit, wide, tall; /* rows per unit; size of the window in units */
    float step;             /* between samples of the volume */
    int nx, ny, lx, ly;     /* samples of the volume, and of the light in it: half as fine */
    float *light;           /* light that arrives, */
    Lamp lamp[LAMPS];       /* and where it comes from */
    int lamps;
    float *room;            /* for the outline of one puff */
    Cell *page;             /* the clouds in line: fg is the way the line faces, z its layer */
    uint8_t *thick;         /* density */
    uint8_t *lum[STROKES];  /* per cell: brightness of the line, for each stroke */
    uint8_t *veil;          /* per cell: how much shows through the clouds before the channel */
} Sky;

/* ---------- memory ---------- */

static Sky *sky_of(const Grove *g) { return (Sky *)(void *)((char *)g->mem + (((size_t)g->w * (size_t)g->h + 15) & ~(size_t)15)); }

static Sky measure(const Grove *g) {
    Sky k = {.unit = fmaxf(0.2f, fminf((float)g->h, (float)g->w * 0.42f) / 30.f)};
    k.wide = (float)g->w * 0.5f / k.unit, k.tall = (float)g->h / k.unit;
    k.step = fmaxf(0.5f, fmaxf(k.wide / 240.f, k.tall / 120.f));
    k.nx = (int)(k.wide / k.step) + 2, k.ny = (int)(k.tall / k.step) + 2;
    k.lx = k.nx / 2 + 2, k.ly = k.ny / 2 + 2;
    return k;
}

static void layout(Grove *g) {
    Sky k = measure(g);
    size_t volume = (size_t)k.nx * (size_t)k.ny * DEEP, light = (size_t)k.lx * (size_t)k.ly * DEEP, cells = (size_t)g->w * (size_t)g->h;
    size_t corners = (size_t)(g->w + 3) * (size_t)(g->h + 3);
    glass_layout(g, sizeof(Sky) + (light + corners) * sizeof(float) + cells * sizeof(Cell) + volume + cells * (STROKES + 1) + 16);
    Sky *at = sky_of(g);
    k.light = (float *)(void *)(at + 1), k.room = k.light + light;
    k.page = (Cell *)(void *)(k.room + corners);
    k.thick = (uint8_t *)(k.page + cells);
    for (int i = 0; i < STROKES; i++) k.lum[i] = k.thick + volume + cells * (size_t)i;
    k.veil = k.thick + volume + cells * STROKES;
    *at = k;
    ((State *)g->state)->lit = INT64_MIN;
}

/* ---------- clouds ---------- */

#define FOOT 4
#define CORE 3
#define PUFFS 11
#define WAYS 64 /* directions a line can face */

typedef struct {
    float x, y, z, r, flat; /* flat: height over width */
} Puff;

/* Leaves in every sample how deep it lies inside the puff, 1 in the middle and 0 at the
 * surface. The deepest one counts, so that two puffs meet in a crease. */
static void fill(Sky *k, const Puff *b, float base) {
    float s = k->step, up = b->r * b->flat;
    int x0 = imax(0, (int)ceilf((b->x - b->r) / s)), x1 = imin(k->nx - 1, (int)floorf((b->x + b->r) / s));
    int y0 = imax(0, (int)ceilf((b->y - up) / s)), y1 = imin(k->ny - 1, (int)floorf((b->y + up) / s));
    int z0 = imax(0, (int)ceilf((b->z - b->r) / LAYER)), z1 = imin(DEEP - 1, (int)floorf((b->z + b->r) / LAYER));
    float in = 1.f / (b->r * b->r);
    for (int z = z0; z <= z1; z++)
        for (int y = y0; y <= y1; y++) {
            float dz = (float)z * LAYER - b->z, dy = ((float)y * s - b->y) / b->flat, rest = 1.f - (dz * dz + dy * dy) * in;
            rest = fminf(rest, (base - (float)y * s) * 0.55f + 0.2f); /* a flat base */
            if (rest <= 0.f) continue;
            uint8_t *row = k->thick + ((size_t)z * (size_t)k->ny + (size_t)y) * (size_t)k->nx;
            for (int x = x0; x <= x1; x++) {
                float dx = (float)x * s - b->x, deep = (rest - dx * dx * in) * 255.f;
                if (deep > (float)row[x]) row[x] = (uint8_t)deep;
            }
        }
}

/* Which way a piece of outline faces, or -1 for one that is left out: where a puff passes
 * into the body below it, there is no edge to see. Only the flat base is closed. */
static int facing(void *ctx, int x, int y, float nx, float ny) {
    float out = -nx * 2.f, up = ny;
    (void)x;
    if (up < -0.35f * fabsf(out) && y < *(const int *)ctx) return -1;
    return 1 + (int)((atan2f(-up, out) / TAU + 1.f) * WAYS) % WAYS;
}

/* One puff in line. It hides whatever was drawn before it, and a hair's breadth around it,
 * so that lines never run into each other. */
static void outline(Grove *page, const Sky *k, const Puff *b, float base) {
    float cx = b->x * 2.f * k->unit, cy = b->y * k->unit, rx = b->r * 2.f * k->unit, ry = b->r * b->flat * k->unit;
    int x0 = imax(-1, (int)floorf(cx - rx) - 2), x1 = imin(page->w, (int)ceilf(cx + rx) + 2), y0 = imax(-1, (int)floorf(cy - ry) - 2), y1 = imin(page->h, (int)ceilf(fminf(cy + ry, base)) + 1);
    if (x1 <= x0 || y1 <= y0) return;
    Field f = {x0, y0, x1 - x0, y1 - y0, k->room};
    for (int j = 0; j <= f.h; j++)
        for (int i = 0; i <= f.w; i++) {
            float dx = ((float)(x0 + i) - cx) / rx, dy = ((float)(y0 + j) - cy) / ry;
            *field_at(&f, i, j) = fminf((1.f - dx * dx - dy * dy) * ry * 0.5f, base - (float)(y0 + j));
        }
    for (int j = 0; j < f.h; j++)
        for (int i = 0; i < f.w; i++)
            if (*field_at(&f, i, j) + *field_at(&f, i + 1, j + 1) > -0.4f) put(page, x0 + i, y0 + j, ' ', 0);
    int floor_row = (int)floorf(base);
    page->z = (uint8_t)imax(0, imin(DEEP - 1, (int)(b->z / LAYER + 0.5f)));
    contour(page, &f, 0.f, 0, true, facing, &floor_row);
}

/* Three rows of heaped clouds: low banks in front, towers behind them, more in the distance.
 * Every heap has a few lasting puffs at its foot and a core. The others are born there, rise
 * with the warm air, swell, and dissolve near the top while new ones follow, so no heap ever
 * keeps its shape. The nearer rows drift faster. */
static void form_clouds(const Grove *g, Sky *k, double t) {
    static const struct {
        float z, base, low, high, half, room, share, wind, size;
    } ROW[3] = {{2.6f, 0.660f, 0.13f, 0.22f, 6.5f, 23.f, 0.72f, 0.40f, 1.00f},
                {8.0f, 0.610f, 0.30f, 0.50f, 7.5f, 19.f, 0.92f, 0.30f, 1.12f},
                {14.f, 0.560f, 0.16f, 0.34f, 6.0f, 20.f, 0.70f, 0.22f, 0.95f}};
    Grove page = *g;
    page.cur = k->page;
    for (int i = 0; i < g->w * g->h; i++) k->page[i] = (Cell){' ', 0, 0};
    memset(k->thick, 0, (size_t)k->nx * (size_t)k->ny * DEEP);
    for (int r = 2; r >= 0; r--) { /* the farthest first */
        double gone = t * (double)ROW[r].wind;
        int64_t first = (int64_t)floor((-14.0 - gone) / (double)ROW[r].room), last = (int64_t)ceil(((double)k->wide + 14.0 - gone) / (double)ROW[r].room);
        for (int64_t n = first; n <= last; n++) {
            uint32_t id = hash2(g->seed + 700u + (uint32_t)r, (uint32_t)n);
            float scale = k->tall / 30.f, base = floorf((k->tall * ROW[r].base + rndr(id, 1, -0.7f, 0.7f)) * k->unit) + 0.92f; /* in rows, low in its cell */
            float mid = (float)(((double)n + (double)rndr(id, 2, 0.25f, 0.75f)) * (double)ROW[r].room + gone), half = ROW[r].half * scale * rndr(id, 3, 0.75f, 1.25f);
            if (rnd(id, 4) > ROW[r].share) continue;
            float breath = noise1(t / 47.0 + (double)(id & 255u), id), top = k->tall * mixf(ROW[r].low, ROW[r].high, rnd(id, 5)) * (1.f + 0.22f * breath);
            float lean = rndr(id, 6, -0.2f, 0.45f), foot = base / k->unit, size = ROW[r].size * scale; /* the wind is stronger higher up */
            Puff puff[PUFFS];
            int many = 0;

            for (uint32_t i = 0; i < PUFFS; i++) {
                uint32_t one = id + 40u + i * 16u;
                float high, x, wide, flat = rndr(one, 12, 0.66f, 0.88f); /* wider than high, and no two alike */
                if (i < FOOT) {
                    x = (((float)i + rndr(one, 1, 0.25f, 0.75f)) * 2.f / FOOT - 1.f) * half;
                    wide = rndr(one, 4, 2.2f, 3.8f) * size * (1.f - 0.25f * fabsf(x) / half), high = wide * rndr(one, 2, 0.30f, 0.55f);
                } else if (i < FOOT + CORE) { /* it holds the heap together */
                    float up = ((float)(i - FOOT) + 0.3f) / (CORE + 0.4f);
                    high = up * (top - 1.8f * scale), x = (i & 1 ? 1.f : -1.f) * rndr(one, 1, 0.2f, 0.45f) * half * (1.f - 0.6f * up);
                    wide = (4.6f - 1.7f * up) * size * (1.f + 0.12f * noise1(t / 23.0 + (double)i * 7.0, id));
                } else {
                    double life = (double)rndr(one, 5, 38.f, 80.f), pos = t / life + (double)rnd(one, 6);
                    uint32_t turn = one + 4096u * (uint32_t)(int64_t)floor(pos);
                    float age = (float)(pos - floor(pos)), u = rnd(turn, 7) + rnd(turn, 8) - 1.f, crown = top * (1.f - 0.85f * u * u) - 1.4f * scale;
                    high = crown * rndr(turn, 9, 0.35f, 1.f) * (0.35f + 0.65f * smooth(0.f, 1.f, age));
                    x = u * half * (1.05f - 0.45f * high / top), wide = rndr(turn, 11, 2.0f, 3.5f) * size * smooth(0.f, 0.30f, age) * smooth(1.f, 0.72f, age);
                }
                if (wide < 1.25f * scale) continue; /* too small to have a shape */
                /* what sits lower stands further out, before what rises behind it */
                float z = ROW[r].z + 2.4f * smooth(0.f, 1.f, high / top) + (i < FOOT ? -1.4f : rndr(one, 10, -0.9f, 0.9f));
                Puff b = {mid + x + high * lean * 0.4f, foot - high, fmaxf(0.f, z), wide, flat};
                /* two arcs that nearly coincide only confuse, and none floats free of its heap */
                bool core = i >= FOOT && i < FOOT + CORE, crowded = false, held = i < FOOT + CORE;
                for (int j = 0; j < many; j++) {
                    float far = hypotf(b.x - puff[j].x, b.y - puff[j].y);
                    crowded |= far < (core ? 0.40f : 0.78f) * fmaxf(b.r, puff[j].r);
                    held |= far < 0.62f * (b.r + puff[j].r);
                }
                if (crowded || !held) continue;
                int at = many++;
                for (; at > 0 && puff[at - 1].z < b.z; at--) puff[at] = puff[at - 1];
                puff[at] = b;
            }
            for (int i = 0; i < many; i++) fill(k, &puff[i], foot), outline(&page, k, &puff[i], base);
        }
    }
    for (size_t i = 0; i < (size_t)k->nx * (size_t)k->ny * DEEP; i++) k->thick[i] = (uint8_t)imin(255, k->thick[i] * 2); /* solid inside */
    for (int i = 0; i < g->w * g->h; i++) { /* scraps of a line that is hidden almost everywhere */
        int seen[3] = {i}, found = 1;
        if (k->page[i].ch == ' ') continue;
        for (int j = 0; j < found && found < 3; j++)
            for (int d = 0; d < 9 && found < 3; d++) {
                int x = seen[j] % g->w + d % 3 - 1, y = seen[j] / g->w + d / 3 - 1, at = y * g->w + x;
                if (cell_at(&page, x, y) && k->page[at].ch != ' ' && at != seen[0] && at != seen[found - 1]) seen[found++] = at;
            }
        if (found < 3)
            for (int j = 0; j < found; j++) k->page[seen[j]].ch = ' ';
    }
}

/* ---------- light ---------- */

static float density(const Sky *k, float x, float y, float z) {
    float fx = x / k->step, fy = y / k->step, fz = z / LAYER;
    int i = (int)fx, j = (int)fy, l = (int)(fz + 0.5f);
    if (fx < 0.f || fy < 0.f || fz < -0.5f || i >= k->nx - 1 || j >= k->ny - 1 || l >= DEEP) return 0.f;
    const uint8_t *a = k->thick + ((size_t)l * (size_t)k->ny + (size_t)j) * (size_t)k->nx + i, *b = a + k->nx;
    float u = fx - (float)i, v = fy - (float)j;
    return mixf(mixf((float)a[0], (float)a[1], u), mixf((float)b[0], (float)b[1], u), v) * (1.f / 255.f);
}

/* How much light reaches a place. Some of it arrives straight, dimmed by all the cloud on the
 * way; some has been scattered around so often that it seeps much further. */
static float shine(const Sky *k, int x, int y, int z) {
    float s = k->step * 2.f, px = (float)x * s, py = (float)y * s, pz = (float)z * LAYER, sum = 0.f;
    const Lamp *lamp = k->lamp;
    for (int l = 0; l < k->lamps; l++) {
        float vx = lamp[l].x - px, vy = lamp[l].y - py, vz = lamp[l].z - pz, d2 = vx * vx + vy * vy + vz * vz, deep = 0.f, len = sqrtf(d2);
        int steps = imin(14, 2 + (int)(len * 0.8f));
        for (int i = 0; i < steps; i++) {
            float q = ((float)i + 0.5f) / (float)steps;
            deep += density(k, px + vx * q, py + vy * q, pz + vz * q);
        }
        deep *= len / (float)steps;
        sum += lamp[l].power * (expf(-deep * 0.62f) / (d2 + 5.f) + 0.52f * expf(-deep * 0.14f) / (d2 + 22.f));
    }
    return sum;
}

/* Only the places next to a line are ever asked for, one in twenty or so: each is worked out
 * when it is first needed. */
#define DARK (-1.f)

static void lamps_on(Sky *k, const Lamp *lamp, int lamps) {
    memcpy(k->lamp, lamp, sizeof *lamp * (size_t)lamps), k->lamps = lamps;
    for (size_t i = 0; i < (size_t)k->lx * (size_t)k->ly * DEEP; i++) k->light[i] = DARK;
}

static float light_at(const Sky *k, float x, float y, int z) {
    float s = k->step * 2.f, fx = clampf(x / s, 0.f, (float)(k->lx - 1) - 0.01f), fy = clampf(y / s, 0.f, (float)(k->ly - 1) - 0.01f);
    int i = (int)fx, j = (int)fy;
    float *a = k->light + ((size_t)z * (size_t)k->ly + (size_t)j) * (size_t)k->lx + i, *b = a + k->lx;
    for (int q = 0; q < 2; q++) {
        if (a[q] == DARK) a[q] = shine(k, i + q, j, z);
        if (b[q] == DARK) b[q] = shine(k, i + q, j + 1, z);
    }
    return mixf(mixf(a[0], a[1], fx - (float)i), mixf(b[0], b[1], fx - (float)i), fy - (float)j);
}

static int by_size(const void *a, const void *b) {
    float x = *(const float *)a, y = *(const float *)b;
    return (x > y) - (x < y);
}

/* How bright every piece of line is in stroke n. bright: how strongly the best lit tenth of
 * them is exposed; eyes and cameras adapt to a flash in much the same way. */
static void expose(const Grove *g, Sky *k, int n, float bright, const Lamp *main) {
    float some[1000], exposure = 1.f;
    int cells = g->w * g->h, lines = 0;
    for (int i = 0; i < cells; i++) lines += k->page[i].ch != ' ';
    int every = lines / 1000 + 1;
    for (int pass = 0; pass < 2; pass++) {
        int seen = 0, kept = 0;
        for (int i = 0; i < cells; i++) {
            const Cell *c = &k->page[i];
            if (!pass) k->lum[n][i] = 0;
            if (c->ch == ' ' || (seen++ % every && !pass)) continue;
            float way = ((float)c->fg - 0.5f) * (TAU / WAYS), nx = cosf(way), ny = sinf(way);
            float x = ((float)(i % g->w) + 0.5f) * 0.5f / k->unit + nx * 0.5f, y = ((float)(i / g->w) + 0.5f) / k->unit + ny * 0.5f;
            float vx = main->x - x, vy = main->y - y, vz = main->z - (float)c->z * LAYER, near = 1.f / sqrtf(vx * vx + vy * vy + vz * vz + 0.5f);
            float v = light_at(k, x, y, c->z) * (0.45f + 0.75f * fmaxf(0.f, (nx * vx + ny * vy) * near));
            if (!pass) {
                if (kept < 1000) some[kept++] = v;
                continue;
            }
            v = 1.f - expf(-v * exposure);
            k->lum[n][i] = (uint8_t)(255.f * (0.17f + 0.83f * v)); /* a line in the shade is faint, but the cloud stays whole */
        }
        if (pass || !kept) continue;
        qsort(some, (size_t)kept, sizeof *some, by_size);
        exposure = bright / fmaxf(some[kept * 9 / 10], 1e-4f);
    }
}

/* ---------- lightning ---------- */

static double slot_of(const Grove *g) { return SLOT / (0.6 + 0.4 * (double)g->intensity); }

static Flash flash_of(const Grove *g, int64_t n) {
    const Sky *k = sky_of(g);
    uint32_t id = hash2(g->seed + 41u, (uint32_t)n);
    float r = rnd(id, 1);
    Flash f = {.id = id, .at = ((double)n + 0.12 + 0.54 * (double)rnd(id, 2)) * slot_of(g), .kind = n && r < 0.07f ? NOTHING : r < 0.24f ? FAR_OFF : r < 0.60f ? INSIDE : BOLT};
    f.strokes = f.kind == FAR_OFF ? 1 + (int)(rnd(id, 3) * 1.99f) : 1 + (int)(sqrtf(rnd(id, 3)) * 2.99f);
    f.tint = f.kind == FAR_OFF ? 2 : rnd(id, 4) < 0.6f ? 0 : 1;
    float at = 0.f;
    for (int i = 0; i < STROKES; i++) {
        f.when[i] = at;
        f.power[i] = i ? rndr(id, (uint32_t)i + 10u, 0.45f, 0.90f) : rndr(id, 10, 0.80f, 1.f);
        f.fall[i] = rndr(id, (uint32_t)i + 14u, 0.09f, 0.16f);
        at += rndr(id, (uint32_t)i + 18u, 0.18f, 0.42f);
    }
    f.x = k->wide * rndr(id, 5, 0.14f, 0.86f), f.y = k->tall * rndr(id, 6, 0.26f, 0.46f), f.z = rndr(id, 7, 4.5f, 11.f);
    if (f.kind == FAR_OFF) f.y = k->tall * 0.46f, f.z = LAYER * DEEP + 3.f;
    if (f.kind == BOLT) f.y = k->tall * rndr(id, 6, 0.40f, 0.52f), f.z = rndr(id, 7, 4.5f, 9.f);
    return f;
}

/* Brightness of stroke k, s seconds into the flash: up at once, down fast, and a slower afterglow. */
static float pulse(const Flash *f, int k, float s) {
    s -= f->when[k];
    if (s < 0.f || k >= f->strokes) return 0.f;
    return f->power[k] * (0.72f * expf(-s / f->fall[k]) + 0.28f * expf(-s / 0.36f));
}

/* A crooked way down, for a channel or a branch: the column at which it crosses into each row
 * from y0 on. lean is in columns per row. */
static int crooked(const Grove *g, uint32_t id, float x, int y0, int rows, float lean, float *out) {
    float turn = 0.f, unit = sky_of(g)->unit;
    int n = 0, until = 0;
    for (uint32_t s = 0; n <= rows && y0 + n <= g->h; n++) {
        out[n] = x;
        if (n >= until) { /* it holds a direction for a row or a few, then breaks off to one side */
            float r = rnd(id, s * 3u + 1u) * 2.f - 1.f;
            turn = r * fabsf(r) * 2.6f;
            until = n + 1 + (int)(rnd(id, s * 3u + 2u) * 2.6f * unit);
            s++;
        }
        x += lean + turn;
    }
    return n;
}

/* How much cloud lies between us and a place, in units of solid cloud. */
static float cover(const Sky *k, float x, float y, float z) {
    float deep = 0.f;
    for (int i = 0; (float)i * LAYER < z; i++) deep += density(k, x, y, (float)i * LAYER);
    return deep * LAYER;
}

/* Lightning is born inside a cloud: it moves to a dense place nearby, not too deep to be seen. */
static void settle(const Sky *k, Flash *f) {
    float best = 0.f, x0 = f->x, y0 = f->y;
    for (uint32_t i = 0; i < 60; i++) {
        float x = x0 + rndr(f->id, 200u + i * 3u, -9.f, 9.f), y = y0 + rndr(f->id, 201u + i * 3u, -3.f, 3.f), z = rndr(f->id, 202u + i * 3u, 3.f, 12.f);
        if (x < 2.f || x > k->wide - 2.f) continue;
        float fit = density(k, x, y, z) * expf(-fabsf(cover(k, x, y, z) - 1.1f)) * (1.f - 0.05f * fabsf(x - x0));
        if (fit > best) best = fit, f->x = x, f->y = y, f->z = z;
    }
}

/* The picture of a flash, prepared in the moments before it: the clouds, then one stroke at a
 * time, so that no frame has to wait for all of it. Returns false once nothing is left to do. */
static bool work_out(Grove *g, Flash *f, int part) {
    Sky *k = sky_of(g);
    if (part == 0) {
        form_clouds(g, k, f->at);
        if (f->kind != FAR_OFF) settle(k, f);
    } else {
        int s = part - 1;
        if (s >= (f->kind == BOLT ? 1 : f->strokes)) return false;
        uint32_t id = f->id + 50u + (uint32_t)s * 31u;
        Lamp lamp[LAMPS];
        int n = 0;
        float x = f->x, y = f->y, z = f->z, way = rnd(f->id, 25) < 0.5f ? -1.f : 1.f;
        if (s) x += way * rndr(id, 1, 3.f, 9.f), y += rndr(id, 2, -3.f, 2.f);
        if (f->kind == FAR_OFF) {
            lamp[n++] = (Lamp){x, y, z, 190.f};
            lamp[n++] = (Lamp){x + rndr(id, 3, -7.f, 7.f), y - 3.f, z, 90.f};
        } else { /* the hidden part of the channel creeps sideways through the cloud */
            for (; n < 3; n++) {
                uint32_t p = (uint32_t)n * 4u + 4u;
                lamp[n] = (Lamp){x, y, z, n ? 18.f : 30.f};
                x += (n ? 1.f : -1.f) * way * rndr(id, p, 2.5f, 5.5f), y += rndr(id, p + 1u, -2.6f, 0.8f), z = clampf(z + rndr(id, p + 2u, -2.f, 2.f), 3.f, 13.f);
            }
            if (f->kind == BOLT) { /* the open part lights the base from below */
                float col[GROVE_MAX_H + 2];
                int top = (int)(f->y * k->unit), rows = crooked(g, f->id + 300u, f->x * 2.f * k->unit, top, g->h, rndr(f->id, 30, -0.35f, 0.35f), col);
                for (int i = 1; i <= 3 && rows > 4; i++) {
                    int r = i * (rows - 1) / 4;
                    lamp[n++] = (Lamp){col[r] * 0.5f / k->unit, (float)(top + r) / k->unit, f->z, 9.f};
                }
            }
        }
        lamps_on(k, lamp, n);
        expose(g, k, s, f->kind == FAR_OFF ? 1.6f : 3.0f, &lamp[0]);
    }
    if (part || f->kind != BOLT) return true;
    for (int y = 0; y < g->h; y++)
        for (int x = 0; x < g->w; x++) k->veil[y * g->w + x] = (uint8_t)(255.f * expf(-1.15f * cover(k, ((float)x + 0.5f) * 0.5f / k->unit, ((float)y + 0.5f) / k->unit, f->z)));
    return true;
}

/* Draws such a way as one connected line. */
static void trace(Grove *g, const float *col, int y0, int rows, float reach, int fg, int fade) {
    static const uint8_t weaker[] = {231, 195, 189, 147, 104, 61, 60, 238};
    const uint8_t *veil = sky_of(g)->veil;
    for (int r = 0; r + 1 < rows && (float)(y0 + r) < reach; r++) {
        int y = y0 + r, a = (int)floorf(col[r]), b = (int)floorf(col[r + 1]), way = b > a ? 1 : -1, tone = fg;
        if (fade)
            for (int i = 0; i < 7; i++)
                if (weaker[i] == fg) tone = weaker[imin(7, i + r * fade / rows)];
        if (y < 0 || y >= g->h) continue;
        for (int x = a;; x += way) {
            int ch = a == b ? '|' : x == a ? (way > 0 ? '\\' : '/') : '_';
            if (x != b || a == b) {
                if (x >= 0 && x < g->w && veil[y * g->w + x] > 90) put(g, x, y, ch, tone);
            }
            if (x == b) break;
        }
    }
}

/* light: of the main channel. twigs: of its branches, which only the first stroke fills.
 * reach: how far down it has come so far, in rows. */
static void bolt(Grove *g, const Flash *f, float light, float twigs, float reach) {
    static const uint8_t hot[] = {60, 61, 104, 147, 189, 195, 231, 231};
    const Sky *k = sky_of(g);
    float col[GROVE_MAX_H + 2], side[GROVE_MAX_H + 2];
    int top = (int)(f->y * k->unit), rows = crooked(g, f->id + 300u, f->x * 2.f * k->unit, top, g->h, rndr(f->id, 30, -0.35f, 0.35f), col);
    if (twigs > 0.06f)
        for (int i = 0, r = (int)(4.f * k->unit); i < 5; i++) {
            uint32_t id = f->id + 400u + (uint32_t)i * 23u;
            r += (int)(rndr(id, 1, 1.f, 5.f) * k->unit);
            if (r >= rows - 2) break;
            float way = rnd(id, 2) < 0.5f ? -1.f : 1.f;
            int long_ = (int)(rndr(id, 3, 3.f, 9.f) * k->unit), n = crooked(g, id + 7u, col[r] + way, top + r, long_, way * rndr(id, 4, 0.6f, 1.4f), side);
            trace(g, side, top + r, n, reach, hot[imin(4, (int)(twigs * 5.f))], 4);
        }
    if (light > 0.05f) trace(g, col, top, rows, reach, hot[imin(7, (int)(light * 9.f))], 0);
}

/* What a flash does to the window: the drops catch its light, and the wet lines, which only
 * showed because it was so dark, recede. */
static int dazzled(int fg) {
    switch (fg) {
    case 67: return 60;
    case 60: return 239;
    case 241: case 240: case 239: return 238;
    case 238: return 237;
    case 110: return 153;
    case 153: return 195;
    case 195: return 231;
    default: return fg;
    }
}

static void draw(Grove *g) {
    static const uint8_t tint[3][12] = {
        {236, 237, 239, 60, 60, 103, 103, 146, 146, 189, 189, 231},    /* blue */
        {236, 237, 239, 60, 61, 61, 104, 104, 147, 147, 189, 231},     /* violet */
        {236, 237, 239, 240, 95, 95, 138, 138, 181, 181, 224, 230}};   /* far away, through more air */
    State *s = g->state;
    const Sky *k = sky_of(g);
    int cells = g->w * g->h;
    g->z = 1; /* the window */
    glass_rain(g);
    glass_draw(g);
    g->z = 0;
    double slot = slot_of(g);
    for (int64_t n = (int64_t)floor(g->t / slot) - 1; n <= (int64_t)floor(g->t / slot); n++) {
        if (n < 0) continue;
        Flash f = flash_of(g, n);
        float at = (float)(g->t - f.at), now[STROKES] = {0}, sum = 0.f;
        if (f.kind == NOTHING || at < -0.6f || at > 1.8f) continue; /* less than the shortest pause between two flashes */
        if (s->lit != n) s->lit = n, s->done = 0, s->flash = f;
        do s->done += work_out(g, &s->flash, s->done);
        while (at > -0.2f && s->done <= (f.kind == BOLT ? 1 : f.strokes));
        f = s->flash; /* it knows by now where it begins */
        for (int i = 0; i < f.strokes; i++) now[i] = pulse(&f, i, at), sum += now[i];
        if (f.kind == BOLT) now[0] = sum, now[1] = now[2] = 0.f;
        if (sum > 0.01f)
            for (int i = 0; i < cells; i++) {
                if (k->page[i].ch == ' ') continue;
                float v = (float)k->lum[0][i] * now[0];
                if (now[1] > 0.f) v += (float)k->lum[1][i] * now[1];
                if (now[2] > 0.f) v += (float)k->lum[2][i] * now[2];
                int tone = (int)(v * (21.f / 255.f) + 0.30f);
                if (tone < 1) continue;
                Cell *c = &g->cur[i];
                if (c->ch != ' ' && ((c->fg < 235 && c->fg != 60) || c->fg > 241 || (tone < 3 && c->ch == '|'))) continue; /* faint marks give way, a drop never does */
                *c = (Cell){k->page[i].ch, tint[f.tint][imin(11, tone - 1)], 0};
            }
        if (f.kind == BOLT) {
            if (at > -0.17f && at < 0.f) bolt(g, &f, 0.20f, 0.22f, mixf(f.y * k->unit, (float)g->h, at / 0.17f + 1.f)); /* it feels its way down */
            else if (at >= 0.f) bolt(g, &f, sum * 1.1f, pulse(&f, 0, at), 1e9f);
        }
        float seen = f.kind == FAR_OFF ? sum * 0.3f : sum;
        if (seen > 0.30f)
            for (int i = 0; i < cells; i++)
                if (g->cur[i].z == 1) g->cur[i].fg = (uint8_t)dazzled(g->cur[i].fg);
    }
}

const Scene scene_storm = {"storm", "lightning reveals the clouds behind a rainy window", 18, sizeof(State), glass_init, layout, draw};
