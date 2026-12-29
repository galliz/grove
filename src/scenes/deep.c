/* deep - jellyfish pulse and drift through suspended particles.
 *
 * A bell is a surface of revolution seen from slightly below: its canals run from the crown to
 * the margin over a rounded surface that turns very slowly. Whatever hangs from it does not move by
 * itself. Each piece of a tentacle passes through the places where the margin was a moment
 * earlier, so every beat travels down it as one long wave, and the light of the beat with it.
 * The water has no memory of its own either: where a particle is follows from the last beats. */
#include "../grove.h"

#include <math.h>

/* dark to bright */
static const uint8_t TINT[][6] = {
    {237, 96, 132, 175, 218, 225},
    {237, 24, 67, 110, 153, 195},
    {237, 95, 137, 173, 216, 223},
};

typedef struct {
    float x, y, size, lean, beat; /* the middle of the margin; half its width in columns */
} Pose;

typedef struct {
    uint32_t base, id; /* the animal, and this one of its climbs */
    double period, first;
    float size;
    float light;
    const uint8_t *tint;
} Jelly;


/* Contraction over one beat: a quick squeeze, then a long relaxing glide. */
static float squeeze(float f) { return f < 0.26f ? smooth(0.f, 0.26f, f) : 1.f - smooth(0.26f, 0.95f, f); }

#define CLIMB 190.0 /* seconds from the bottom to the top, for all of them, so that they stay well apart */

static double climb(const Jelly *j, double t) { /* each beat throws it upward, then it coasts */
    double beats = t / j->period + j->first;
    float beat = (float)(beats - floor(beats));
    double up = floor(beats) + (double)(0.30f * beat + 0.70f * smooth(0.04f, 0.72f, beat));
    return up * j->period / CLIMB;
}

static float beat_at(const Jelly *j, double t) {
    double beats = t / j->period + j->first;
    return (float)(beats - (double)whole(beats));
}

/* The column it is in. near and off (what stays the same all its life) serve many calls in a row. */
static float column_at(const Grove *g, const Jelly *j, Near1 *near, float off, double t) {
    float w = (float)g->w, room = fminf(0.5f, (j->size * 1.15f + 1.f) / w), at = off + 0.09f * noise1_near(near, t * 0.028, j->id + 1u);
    if (rnd(g->seed, 5u) < 0.5f) at = 1.f - at;
    return w * (room + (1.f - 2.f * room) * at);
}

static float lane_of(const Jelly *j, int k) {
    static const float lane[] = {0.16f, 0.90f, 0.34f, 0.66f, 0.08f, 0.50f}; /* each has its own water */
    return lane[k % 6] + 0.12f * (rnd(j->id, 1) - 0.5f);
}

static Pose pose(const Grove *g, const Jelly *j, int k, double t) {
    Near1 near = {0};
    return (Pose){.x = column_at(g, j, &near, lane_of(j, k), t), .size = j->size, .beat = beat_at(j, t), .lean = 0.45f * noise1(t * 0.05, j->id)};
}

static float open_at(float q) { return 1.f - 0.27f * q; } /* the margin draws in as the bell contracts */

static int shade(const Jelly *j, float light) { return j->tint[imax(0, imin(5, (int)(light * j->light * 6.f)))]; }

/* A pulse of light that starts at the crown with every beat; s is the way down in bell heights. */
static float glow(float beat, float s) {
    float d = (beat * 3.4f - 0.15f - s) / 0.42f;
    return expf(-d * d) * (1.f - 0.16f * s);
}

/* What hangs from the margin, step by step on the way down: where the margin was when its wave
 * set out, how far it was drawn in, and the light passing by. The same for all tentacles. */
#define TRAIL 180

typedef struct {
    float x[TRAIL], drawn[TRAIL], light[TRAIL];
    int known;
} Trail;

/* s: how far down, in rows; grows by the same step from one i to the next. */
static void follow(const Grove *g, const Jelly *j, Trail *tr, Near1 *near, float off, const Pose *now, int i, float s) {
    if (i < tr->known) return;
    double then = g->t - (double)(s * 0.105f); /* seconds since the margin was here */
    tr->x[i] = column_at(g, j, near, off, then), tr->drawn[i] = squeeze(beat_at(j, then)), tr->light[i] = glow(now->beat, 1.f + s / (now->size * 0.52f));
    tr->known = i + 1;
}

static void tentacles(Grove *g, const Jelly *j, int k, const Pose *now, float e) {
    int n = j->size < 6.f ? 3 : 4;
    float len = j->size * 1.55f, q = squeeze(now->beat), off = lane_of(j, k);
    double t = g->t;
    float swing = (float)fmod(t * 1.05, TAU);
    Trail tr;
    Near1 near = {0};
    Pen pen;
    tr.known = 0;
    for (int i = 0; i < n; i++) {
        float u = ((float)i + 0.5f) / (float)n, a = 3.14159f * (0.07f + 0.86f * u) + 0.10f * noise1(t * 0.06, j->id + (uint32_t)i);
        float own = len * rndr(j->id, (uint32_t)i + 25u, 0.70f, 1.12f), ph = rnd(j->id, (uint32_t)i + 5u) * TAU;
        float top = now->y + sinf(a) * now->size * open_at(q) * e, aside = cosf(a);
        int i_down = 0;
        pen_begin(&pen, g, 0);
        for (float s = 0.f; s <= own && i_down < TRAIL; s += 0.25f, i_down++) {
            float v = s / own;
            follow(g, j, &tr, &near, off, now, i_down, s);
            float half = now->size * open_at(tr.drawn[i_down]) * (1.f - 0.34f * v);
            float wave = sinf(s * 5.2f / now->size - swing + ph) * now->size * 0.20f * v * (1.2f - 0.4f * v);
            pen.fg = shade(j, 0.44f - 0.24f * v + 0.42f * tr.light[i_down]);
            float y = top + s * (1.f + 0.06f * q);
            pen_to(&pen, tr.x[i_down] - aside * half + wave - now->lean * v * v * now->size * 0.7f, y);
            if (y >= (float)g->h) break; /* the rest hangs below the window */
        }
        pen_end(&pen);
    }
}

/* The frilled arms in the middle: one ribbon that turns as it hangs, so its edges cross. */
static void ribbon(Grove *g, const Jelly *j, int k, const Pose *now) {
    float own = now->size * 1.02f, turn = (float)fmod(g->t * 0.30, TAU), off = lane_of(j, k);
    if (now->size < 5.f) return;
    Trail tr;
    Near1 near = {0};
    tr.known = 0;
    for (int edge = 0; edge < 2; edge++) {
        Pen pen;
        int i = 0;
        pen_begin(&pen, g, 0);
        for (float s = 0.f; s <= own && i < TRAIL; s += 0.2f, i++) {
            float v = s / own;
            follow(g, j, &tr, &near, off, now, i, s);
            float wide = now->size * 0.18f * (1.f - 0.60f * v) * (1.f - 0.25f * tr.drawn[i]);
            pen.fg = shade(j, 0.56f - 0.26f * v + 0.36f * tr.light[i]);
            float side = sinf(s * 4.4f / now->size - turn + (edge ? 3.14159f : 0.f));
            pen.bulge = side < 0.f ? -1 : 1;
            pen_to(&pen, tr.x[i] + side * wide + now->size * 0.11f * v * sinf(s * 2.6f / now->size - turn) - now->lean * v * v * now->size * 0.5f, now->y + 0.3f + s);
            if (now->y + 0.3f + s >= (float)g->h) break;
        }
        pen_end(&pen);
    }
}

typedef struct {
    float half, high, margin; /* half width and height of the bell, half width of its margin */
} Bell;

/* A point of the surface: v runs from the crown (0) to the margin (1). */
typedef struct {
    float v, up, out, low;
} Point; /* for a bell of size 1 */

static Point point_at(float v) {
    float a = v * 1.5708f;
    return (Point){v, powf(cosf(a) + 1e-5f, 0.86f), powf(sinf(a) + 1e-5f, 0.84f), smooth(0.62f, 1.f, v)};
}

static void surface(const Bell *b, const Point *p, float *radius, float *up) {
    *up = b->high * p->up;
    *radius = b->half * p->out;
    *radius += (b->margin - b->half) * p->low * p->low;
}

/* The places that every bell needs in every frame. */
#define CANAL 26
#define FAR_SIDE 62
static struct {
    bool ready;
    Point canal[CANAL], dome[61];
    float cs[101], sn[101], far_cs[FAR_SIDE], far_sn[FAR_SIDE];
    int canals, fars;
} fixed;

static void prepare(void) {
    if (fixed.ready) return;
    for (float v = 0.40f; v <= 0.90f && fixed.canals < CANAL; v += 0.02f) fixed.canal[fixed.canals++] = point_at(v);
    for (int i = 0; i <= 60; i++) fixed.dome[i] = point_at((float)i / 60.f);
    for (int i = 0; i <= 100; i++) fixed.cs[i] = cosf(3.14159f * (float)i / 100.f), fixed.sn[i] = sinf(3.14159f * (float)i / 100.f);
    for (float a = 0.35f; a <= 2.79f && fixed.fars < FAR_SIDE; a += 0.04f) fixed.far_cs[fixed.fars] = cosf(a), fixed.far_sn[fixed.fars++] = sinf(a);
    fixed.ready = true;
}

static void bell(Grove *g, const Jelly *j, const Pose *p, float e) {
    float q = squeeze(p->beat), tip = p->lean * p->size * 0.10f;
    Bell b = {p->size * (1.f - 0.19f * q), p->size * 0.50f * (1.f + 0.24f * q), p->size * open_at(q) * (1.f + 0.07f * (1.f - q))};
    float deep = b.margin * e; /* half height of the margin, a circle seen at a low angle */
    if (p->y + deep < -1.f || p->y - b.high > (float)g->h + 1.f) return; /* only its arms are in the window, or nothing yet */

    for (int r = (int)floorf(p->y - b.high); r <= (int)floorf(p->y + deep); r++) { /* what is behind the bell stays hidden */
        float y = (float)r + 0.5f, half;
        if (y < p->y) {
            float v = clampf((p->y - y) / b.high, 0.f, 1.f), a = acosf(powf(v, 1.f / 0.86f)) / 1.5708f, up;
            Point at = point_at(a);
            surface(&b, &at, &half, &up);
        } else {
            float v = clampf((y - p->y) / fmaxf(deep, 0.1f), 0.f, 1.f);
            half = b.margin * sqrtf(1.f - v * v);
        }
        float mid = p->x + tip * clampf((p->y - y) / b.high, 0.f, 1.f);
        for (int x = (int)(mid - half + 0.5f); x < (int)(mid + half); x++) put(g, x, r, ' ', 0);
    }

    Pen pen;
    if (p->size >= 5.f) {
        float turn = (float)fmod(g->t * 0.015 * (rnd(j->base, 9) < 0.5f ? -1.0 : 1.0) + (double)rnd(j->base, 10), 1.0) * TAU;
        int canals = p->size >= 9.f ? 10 : 6;
        float light[CANAL];
        for (int m = 0; m < fixed.canals; m++) light[m] = glow(p->beat, fixed.canal[m].v);
        for (int i = 0; i < canals; i++) { /* only those on the side towards us */
            float a = turn + TAU * (float)i / (float)canals, c = cosf(a), s = sinf(a);
            if (s < 0.12f) continue;
            pen_begin(&pen, g, 0);
            for (int m = 0; m < fixed.canals; m++) {
                float radius, up;
                surface(&b, &fixed.canal[m], &radius, &up);
                pen.fg = shade(j, 0.20f + 0.14f * s + 0.50f * light[m]);
                pen_to(&pen, p->x + tip * up / b.high + radius * c, p->y - up + radius * e * s);
            }
            pen_end(&pen);
        }
        /* the far side of the margin shows through */
        pen_begin(&pen, g, shade(j, 0.22f));
        pen.soft = true;
        for (int i = 0; i < fixed.fars; i++) pen_to(&pen, p->x + fixed.far_cs[i] * b.margin * 0.90f, p->y - fixed.far_sn[i] * deep * 0.80f);
        pen_end(&pen);
    }

    pen_begin(&pen, g, shade(j, 0.62f + 0.36f * glow(p->beat, 1.f))); /* the margin towards us */
    for (int i = 0; i <= 100; i++) pen_to(&pen, p->x - fixed.cs[i] * b.margin, p->y + fixed.sn[i] * deep);
    pen_end(&pen);

    pen_begin(&pen, g, 0); /* the dome */
    float passing[61];
    for (int i = 0; i <= 60; i++) passing[i] = glow(p->beat, fixed.dome[i].v);
    for (int i = -60; i <= 60; i++) {
        const Point *at = &fixed.dome[i < 0 ? -i : i];
        float v = at->v, radius, up, side = i < 0 ? -1.f : 1.f;
        surface(&b, at, &radius, &up);
        pen.fg = shade(j, 0.99f - 0.34f * v * v + 0.20f * passing[i < 0 ? -i : i] + 0.10f * side * p->lean);
        pen.bulge = i < 0 ? -1 : 1;
        pen_to(&pen, p->x + tip * up / b.high + side * radius, p->y - up);
    }
    pen_end(&pen);
}

#define JELLIES 6

static int how_many(const Grove *g) {
    int count = (int)clampf((float)g->w * (float)g->h / 740.f, 2.f, (float)JELLIES);
    return imin(JELLIES, imax(2, (int)((float)count * (0.4f + 0.6f * g->intensity) + 0.5f)));
}

/* Jellyfish k at any moment. The far ones come first. */
static Jelly jelly_at(const Grove *g, int k, double t, Pose *p) {
    int count = how_many(g);
    float h = (float)g->h, unit = clampf(fminf((float)g->w * 0.17f, h * 0.38f), 2.6f, 22.f), depth = (float)k / (float)(count - 1);
    uint32_t base = g->seed + 50u + (uint32_t)k * 31u;
    Jelly j = {.base = base, .period = 3.3 + 1.9 * (double)depth + (double)rnd(base, 1), .first = (double)rnd(base, 2), .size = unit * (0.32f + 0.74f * depth), .light = 0.38f + 0.64f * depth};
    double pos = climb(&j, t) + 0.05 * (double)rnd(base, 3) + 0.04 * (double)noise1(t * 0.006, base) + 0.38 * (count - 1 - k) + 0.26;
    j.id = hash2(base, (uint32_t)(int64_t)floor(pos));
    j.tint = TINT[hash2(j.id, 4u) % 3u];
    *p = pose(g, &j, k, t);
    p->y = h + j.size * 0.65f - (float)(pos - floor(pos)) * (h + j.size * 2.45f); /* from just below to just above the picture */
    return j;
}

/* ---------- the water ---------- */

/* A bell rises because it throws water down. Every beat sends a jet out of its mouth: what
 * floats there shoots downward, slows, and is slowly carried back; around the jet the water
 * closes in and rises a little. A particle is followed from beat to beat, each time from the
 * place where the ones before have left it, so it is handed down until the animal is gone. */
#define STIR 20.f /* seconds until the water has come to rest */
#define BEATS (JELLIES * 7)

typedef struct {
    int who;
    float ago, period;    /* seconds since it began */
    float x, y, size;     /* the mouth of the bell at that moment */
} Beat;

/* Where the last beats took place never changes, so it is worked out once for each. */
typedef struct {
    bool known;
    double number;
    float x, y, size;
} Mouth;
#define MOUTHS 8 /* of each animal: more than fit into STIR */

static void layout(Grove *g) {
    grove_mem(g, sizeof(Mouth) * JELLIES * MOUTHS);
    prepare();
}

static int recent_beats(const Grove *g, Beat *out) { /* of each animal the oldest first */
    int n = 0;
    Mouth *mouth = g->mem;
    for (int k = 0; k < how_many(g); k++, mouth += MOUTHS) {
        Pose p;
        Jelly j = jelly_at(g, k, g->t, &p);
        double last = floor(g->t / j.period + j.first);
        for (int i = (int)(STIR / (float)j.period); i >= 0; i--) {
            double at = (last - i - j.first) * j.period;
            float ago = (float)(g->t - at);
            if (ago >= STIR || n == BEATS) continue;
            Mouth *m = &mouth[(uint64_t)(int64_t)(last - i) % MOUTHS];
            if (!m->known || m->number != last - i) {
                jelly_at(g, k, at + 0.12 * j.period, &p);
                *m = (Mouth){true, last - i, p.x, p.y, p.size};
            }
            if (m->y < -m->size || m->y > (float)g->h + 1.f) continue;
            out[n++] = (Beat){k, ago, (float)j.period, m->x, m->y, m->size};
        }
    }
    return n;
}

/* How far along its way the pushed water is: off at once, then ever slower, then gently back. */
static float pushed(float s, float period) {
    float a = s / (0.17f * period);
    return s <= 0.f || s >= STIR ? 0.f : (1.f - expf(-a * a / (1.f + a))) * (1.f - smooth(0.f, STIR, s));
}

typedef struct {
    float x, y, sink, k; /* where it starts its fall, where it is, rows per second, nearness */
    int i, lap;          /* which one, and how often it has come from the top */
    uint32_t id;
} Mote;

static int how_many_motes(const Grove *g) { return (int)((float)g->w * (float)g->h * 0.036f * (0.5f + 0.5f * g->intensity)) + 3; }

static int nearness(int i) { return i % 5 == 0 ? 2 : i % 2; }

static Mote mote_at(const Grove *g, int i) { /* in water that nobody disturbs */
    float h = (float)g->h + 2.f, k = 0.4f + 0.5f * (float)nearness(i);
    uint32_t id = g->seed + 3000u + (uint32_t)i;
    double fall = g->t * 0.16 * (double)k / (double)h + (double)rnd(id, 1), laps = floor(fall);
    Mote m = {.y = (float)(fall - laps) * h - 1.f, .sink = 0.16f * k, .k = k, .i = i, .lap = (int)(int64_t)laps, .id = id};
    m.x = rnd(id, (uint32_t)m.lap + 2u) * (float)g->w;
    return m;
}

/* Undisturbed, s seconds ago: a slow swell carries them all, and each strays a little. */
static float adrift(const Grove *g, const Mote *m, float s) {
    static Near1 swell[4]; /* they are all in the same few cells of this noise */
    double t = g->t - (double)s, y = (double)(m->y - m->sink * s), at = t * 0.035 + y * 0.03;
    float w = (float)g->w, x = m->x + m->k * (4.f * noise1_near(&swell[whole(at) & 3], at, g->seed + 9u) + 0.8f * noise1(t * 0.12 + m->i, m->id)) + w;
    return x >= 0.f && x < w ? x : x >= w && x < 2.f * w ? x - w : fmodf(x, w); /* the last one is slow, and rare */
}

/* Where it really is, after all that the last beats have done to it. */
static void stir(const Grove *g, const Beat *beat, int n, const Mote *m, float *x, float *y) {
    float px[BEATS], py[BEATS]; /* the pushes it has had */
    int by[BEATS], had = 0;
    *x = adrift(g, m, 0.f), *y = m->y;
    for (int i = 0; i < n; i++) {
        const Beat *b = &beat[i];
        float x0 = 0.f, y0 = m->y - m->sink * b->ago, wide = b->size * 1.15f;
        if (y0 < -1.f || y0 > b->y + 1.3f * b->size || fabsf(m->x - b->x) > 2.f * wide + 5.f) continue;
        for (int j = 0; j < had; j++)
            if (beat[by[j]].who == b->who) {
                float f = pushed(beat[by[j]].ago - b->ago, b->period);
                x0 += px[j] * f, y0 += py[j] * f;
            }
        float v = (y0 - b->y) / (b->size * 0.5f); /* below the mouth, in half widths */
        if (v < -0.5f || v > 2.4f) continue;
        float u = (adrift(g, m, b->ago) + x0 - b->x) / wide;
        if (fabsf(u) > 2.f) continue;
        float core = expf(-u * u), power = (0.5f + 0.25f * b->size) * smooth(-0.5f, 0.f, v) * smooth(2.4f, 0.5f, v);
        by[had] = i, py[had] = power * (1.f - u * u) * core, px[had++] = power * 1.3f * u * core * smooth(0.f, 1.5f, v);
    }
    for (int j = 0; j < had; j++) {
        float f = pushed(beat[by[j]].ago, beat[by[j]].period);
        *x += px[j] * f, *y += py[j] * f;
    }
}

/* Marine snow: three depths sinking slowly, carried by one shared swell. */
static void snow(Grove *g) {
    static const uint8_t grey[] = {235, 237, 239}; /* half of them; the rest are the darkest blue there is */
    Beat beat[BEATS];
    int beats = recent_beats(g, beat);
    for (int i = 0; i < how_many_motes(g); i++) {
        Mote m = mote_at(g, i);
        float x, y;
        stir(g, beat, beats, &m, &x, &y);
        dot(g, x, y, rnd(m.id, 77) < 0.5f ? 17 : grey[nearness(i)], nearness(i) < 2);
    }
}

/* Now and then a few bubbles leave the ground. They follow one another up the same slow
 * current, each on a narrow spiral of its own; the larger ones are a little faster. */
#define TRAIN 36.0 /* seconds; one train of bubbles, or none, sets off in each */

/* Bubble i of train n: false if there is no such bubble now. */
static bool bubble_at(const Grove *g, int64_t n, int i, float *x, float *y, float *size) {
    uint32_t id = hash2(g->seed + 7000u, (uint32_t)n), one = id + 10u + (uint32_t)i * 8u;
    if (rnd(id, 1) > 0.55f + 0.3f * g->intensity || i >= 2 + (int)(rnd(id, 4) * 3.99f)) return false;
    float h = (float)g->h, s = (float)(g->t - (double)n * TRAIN) - rnd(id, 3) * 14.f;
    for (int j = 1; j <= i; j++) s -= rndr(id + 10u + (uint32_t)j * 8u, 2, 0.5f, 1.5f);
    *size = rnd(one, 1);
    float up = s * clampf(h * 0.058f, 0.8f, 5.f) * (0.86f + 0.22f * *size), high = up / h;
    if (s <= 0.f || high > 1.1f) return false;
    *y = h + 0.5f - up;
    *x = (float)g->w * rndr(id, 2, 0.06f, 0.94f) + 2.6f * (noise1((double)high * 2.2, id) - noise1(0.0, id)) +
         (0.35f + 0.65f * high) * sinf(rnd(one, 3) * TAU + s * rndr(one, 4, 1.3f, 1.9f));
    return true;
}

static void bubbles(Grove *g) {
    static const uint8_t tone[] = {236, 238, 60, 60, 67}; /* clearer as they come up */
    int64_t now = (int64_t)floor(g->t / TRAIN);
    for (int64_t n = now - 9; n <= now; n++) /* in a very high window they are long on their way */
        for (int i = 0; i < 5; i++) {
            float x, y, size;
            if (!bubble_at(g, n, i, &x, &y, &size)) continue;
            int fg = tone[imax(0, imin(4, (int)((1.f - y / (float)g->h) * 4.5f)))];
            if (size < 0.6f) dot(g, x, y, fg, size < 0.3f);
            else put(g, (int)floorf(x), (int)floorf(y), y - floorf(y) < 0.5f ? G_DEGREE : 'o', fg); /* a ring, high or low in its cell */
        }
}

static void draw(Grove *g) {
    snow(g);
    bubbles(g);
    for (int k = 0; k < how_many(g); k++) {
        Pose p;
        Jelly j = jelly_at(g, k, g->t, &p);
        float e = 0.14f; /* rows per column of the margin's width */
        tentacles(g, &j, k, &p, e);
        ribbon(g, &j, k, &p);
        bell(g, &j, &p, e);
    }
}

const Scene scene_deep = {"deep", "jellyfish pulse and drift through particles", 14, 0, NULL, layout, draw};
