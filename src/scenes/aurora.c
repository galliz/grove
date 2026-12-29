/* aurora - rays of light meet overhead, and never keep one shape for long.
 *
 * Every ray of an aurora stands along the earth's magnetic field, so all of them point at
 * one spot high overhead. Seen from below, they meet there: a corona. */
#include "../grove.h"

#include <math.h>
#include <string.h>

/* What falls on the snow in one column: how much light, and how much of it in each colour. */
typedef struct {
    float all, hue, next; /* sums: brightness, times band, of the palette that is spreading */
} Glow;

static void layout(Grove *g) {
    float w = (float)g->w, h = (float)g->h;
    float *y = grove_mem(g, sizeof(Glow) * (size_t)(g->w + 1)); /* the ridge for now, later the light on the snow */
    g->z = GROUND; /* light and stars stay behind it */
    mountains(g, y, h * 0.90f, h * 0.17f, clampf(h * 0.8f, 9.f, 48.f), g->seed + 11u, 240, -1);
    for (int x = 0; x <= g->w; x++) y[x] = h * 0.90f - noise1(x * 0.03, g->seed + 12u) * h * 0.04f;
    ridge(g, y, 66, true);
    if (g->h >= 12)
        for (int k = 0; k < (int)(w / 5.f); k++) {
            uint32_t id = g->seed + 40u + (uint32_t)k * 3u;
            float x = ((float)k + 0.8f * rnd(id, 1)) * 5.f, grove = noise1(x * 0.035, g->seed + 13u) + fabsf(x / w - 0.5f);
            if (grove < 0.12f) continue;
            float s = h * 0.23f * clampf(grove, 0.25f, 0.9f) * rndr(id, 2, 0.6f, 1.25f);
            pine(g, x, h * 0.955f + rnd(id, 3) * h * 0.04f, fmaxf(2.f, s), 238, 235, id, false);
        }
    g->z = 0;
}

/* Where the green gives way to purple: broad regions that wander slowly along the sky. */
static float tint_at(Near *near, double along, double t, uint32_t seed) {
    return 0.78f * smooth(-0.05f, 0.62f, noise2_near(near, along + t * 0.011, t * 0.017, seed + 90u));
}

typedef struct {
    float x, y;        /* where the rays meet, as a share of the window */
    float wide;        /* stretched sideways */
    float hem, fold, often; /* distance of the lower edge, how far it wanders, how many folds */
    float tall;        /* length of the rays */
    float inner;       /* a second curtain closer in: how strong */
    float rays;        /* contrast between single rays */
    float open, ox, oy; /* 0 all round, 1 only towards (ox, oy) */
    float swirl;       /* 0 rings, 1 wound up into two arms */
} Form;

/* Shapes that coronas really take. The display turns slowly from one into the next. */
static const Form FORM[] = {
    {0.50f, 0.02f, 1.00f, 0.62f, 0.30f, 1.3f, 0.46f, 0.75f, 0.30f, 0.0f, 0.f, 1.f, 0.f},     /* a crown */
    {0.44f, 0.31f, 1.25f, 0.46f, 0.20f, 2.3f, 0.40f, 0.00f, 0.50f, 0.0f, 0.f, 1.f, 0.f},     /* a star: rays to all sides */
    {0.20f, 0.00f, 1.30f, 0.74f, 0.24f, 1.7f, 0.52f, 0.45f, 0.36f, 0.9f, 0.80f, 0.60f, 0.f}, /* a fan from the left */
    {0.54f, 0.27f, 1.45f, 0.66f, 0.10f, 1.2f, 0.34f, 0.00f, 0.26f, 0.0f, 0.f, 1.f, 1.f},     /* a spiral */
    {0.58f, -0.12f, 1.20f, 0.80f, 0.15f, 3.6f, 0.26f, 0.90f, 0.22f, 0.0f, 0.f, 1.f, 0.f},    /* two ruffled bands */
    {0.80f, 0.04f, 1.25f, 0.70f, 0.30f, 1.4f, 0.50f, 0.30f, 0.40f, 0.9f, -0.85f, 0.50f, 0.f}, /* a fan from the right */
    {0.50f, 0.16f, 1.70f, 0.52f, 0.22f, 1.8f, 0.30f, 0.60f, 0.40f, 0.6f, 0.10f, 1.f, 0.f},   /* a broad, low arch */
};
#define FORMS (int)(sizeof FORM / sizeof *FORM)

/* [hue: lower edge to tips][brightness] */
static const uint8_t HUES[][5][6] = {
    /* green into violet */
    {{22, 29, 35, 78, 120, 194}, {22, 29, 36, 72, 79, 122}, {23, 24, 30, 67, 74, 116}, {17, 54, 60, 97, 104, 146}, {53, 54, 96, 97, 140, 183}},
    /* a rose hem below green, as when the light reaches lowest */
    {{53, 89, 132, 175, 218, 224}, {22, 65, 71, 114, 150, 193}, {22, 29, 36, 72, 79, 122}, {23, 24, 30, 67, 74, 116}, {17, 54, 60, 97, 104, 146}},
    /* ice: teal, blue, indigo */
    {{23, 30, 37, 73, 116, 159}, {23, 24, 31, 74, 110, 153}, {24, 25, 61, 68, 111, 153}, {54, 60, 61, 62, 104, 147}, {54, 60, 61, 97, 140, 183}},
    /* green under gold and crimson, the high red light */
    {{22, 28, 64, 107, 150, 193}, {58, 64, 100, 143, 186, 229}, {58, 94, 95, 137, 180, 222}, {52, 88, 95, 131, 174, 216}, {52, 53, 89, 132, 168, 218}},
    /* violet and rose */
    {{54, 60, 97, 140, 183, 225}, {53, 96, 97, 133, 176, 219}, {53, 89, 96, 132, 175, 218}, {54, 60, 97, 98, 140, 183}, {54, 60, 61, 62, 104, 147}},
};
#define PALETTES (int)(sizeof HUES / sizeof *HUES)

/* The same light on the snow: three parts of it to seven of the snow's own 66, in the closest colour there is. */
static const uint8_t ON_SNOW[][5] = {{72, 66, 66, 67, 67}, {102, 108, 66, 66, 67}, {66, 66, 67, 67, 67}, {65, 65, 244, 243, 244}, {67, 103, 244, 67, 67}};

/* A sequence without repeats, different for every seed. count is prime. */
static int turn_of(uint32_t seed, int64_t n, int count) {
    int64_t step = 1 + (int64_t)(rnd(seed, 1) * (float)(count - 1)), at = (int64_t)(rnd(seed, 2) * (float)count) + n * step;
    return (int)(((at % count) + count) % count);
}

/* The form at this moment: each is held for a while, then flows into the next. */
static Form form_now(const Grove *g) {
    const double slot = 110.0;
    double pos = g->t / slot + rnd(g->seed + 23u, 3) * 0.4;
    int64_t n = (int64_t)floor(pos);
    float k = smooth(0.50f, 1.f, (float)(pos - floor(pos))), v[2][13], out[13];
    for (int i = 0; i < 2; i++) {
        uint32_t id = hash2(g->seed + 23u, (uint32_t)(n + i));
        Form f = FORM[turn_of(g->seed + 23u, n + i, FORMS)];
        f.x += rndr(id, 1, -0.06f, 0.06f), f.y += rndr(id, 2, -0.04f, 0.04f), f.hem *= rndr(id, 3, 0.90f, 1.10f);
        f.fold *= rndr(id, 4, 0.75f, 1.25f), f.often *= rndr(id, 5, 0.80f, 1.25f), f.tall *= rndr(id, 6, 0.85f, 1.20f);
        f.wide *= rndr(id, 7, 0.90f, 1.15f), f.rays *= rndr(id, 8, 0.80f, 1.20f);
        memcpy(v[i], &f, sizeof f);
    }
    for (int i = 0; i < 13; i++) out[i] = mixf(v[0][i], v[1][i], k);
    Form f;
    memcpy(&f, out, sizeof f);
    return f;
}

/* Noise around a circle that closes on itself: a runs from 0 to 1, with one of the values in each step. */
#define RAYS 74
static float round_noise(float a, const float *value) {
    float at = a * (float)RAYS;
    int i = floor_int(at), here = ((i % RAYS) + RAYS) % RAYS;
    float k = at - (float)i;
    return mixf(value[here], value[here + 1 < RAYS ? here + 1 : 0], k * k * (3.f - 2.f * k)) * 2.f - 1.f;
}

/* The snow takes on a tinge of what stands above it, without showing any edge of the light. */
static void snow_light(Grove *g, int now, int next) {
    const Glow *glow = g->mem;
    int reach = imax(3, g->w / 12);
    float per = 30.f / ((float)g->h * (float)reach);
    for (int x = 0; x < g->w; x++) {
        Glow sum = {0};
        for (int i = imax(0, x - reach); i <= imin(g->w - 1, x + reach); i++) sum.all += glow[i].all, sum.hue += glow[i].hue, sum.next += glow[i].next;
        float lit = sum.all * per;
        if (lit < 0.85f) continue; /* less would not tinge it by a full step of colour */
        int c = ON_SNOW[sum.next > sum.all * 0.5f ? next : now][imax(0, imin(4, (int)(sum.hue / sum.all + 0.5f)))];
        for (int y = (int)((float)g->h * 0.8f); y < g->h; y++) {
            Cell *s = &g->cur[y * g->w + x];
            if (s->z == GROUND && s->fg == 66) s->fg = (uint8_t)c;
        }
    }
}

/* Room is limited, but no edge is a circle. */
static float hem_at(float hem) { return hem > 0.68f ? 0.68f + 0.27f * (hem - 0.68f) / (hem - 0.41f) : hem; }

static void corona(Grove *g, const Form *f) {
    float w = (float)g->w, h = (float)g->h;
    double t = g->t;
    float cx = w * (f->x + 0.03f * noise1(t * 0.03, g->seed + 1u)), cy = h * (f->y + 0.02f * noise1(t * 0.024, g->seed + 9u));
    float unit = h * 0.98f, sx = 0.5f / f->wide * fmaxf(1.f, 0.55f * h / (w * 0.42f)), inv = 1.f / unit;
    float out = 1.f / sqrtf(f->ox * f->ox + f->oy * f->oy), ring = 1.f - smooth(0.25f, 0.95f, f->swirl), arms = smooth(0.05f, 0.75f, f->swirl);
    float hand = rnd(g->seed + 23u, 5) < 0.5f ? -1.f : 1.f, drift = 1.6f * noise1(t * 0.05, g->seed + 4u) / (float)RAYS, wound = (float)(t * 0.006 - floor(t * 0.006));
    /* colours: one palette for a few minutes, then the next one spreads across the sky */
    double when = t / 170.0 + rnd(g->seed + 29u, 3) * 0.5;
    int64_t n = (int64_t)floor(when);
    int now = turn_of(g->seed + 29u, n, PALETTES), next = turn_of(g->seed + 29u, n + 1, PALETTES);
    float spread = smooth(0.66f, 1.f, (float)(when - floor(when))) * 1.1f - 0.05f;
    float power = 1.1f * (0.65f + 0.35f * g->intensity);
    Glow *glow = g->mem;
    float value[RAYS];
    Near near[7] = {{0}}; /* neighbouring cells look at the same places */
    for (uint32_t i = 0; i < RAYS; i++) value[i] = rnd(i, g->seed + 5u);
    memset(glow, 0, sizeof *glow * (size_t)g->w);
    /* The curtains stay within these distances, however they fold, and nothing can shine more than this. */
    float fold = fabsf(f->fold), near_by = hem_at(f->hem - fold) - f->tall - 1e-3f, far_off = hem_at(f->hem + fold) + 0.06f * f->tall + 1e-3f;
    float near_in = f->hem * 0.55f - 0.16f - 0.24f - 1e-3f, far_in = f->hem * 0.55f + 0.16f + 0.08f * 0.24f + 1e-3f;
    float most = (0.60f + f->rays * 2.4f) * 1.17f * power * 1.001f;
    float dxs[GROVE_MAX_W], fars[GROVE_MAX_W], uxs[GROVE_MAX_W], uys[GROVE_MAX_W]; /* one row */
    for (int x = 0; x < g->w; x++) dxs[x] = ((float)x + 0.5f - cx) * sx;
    for (int y = 0; y < g->h; y++) {
        float dy = ((float)y + 0.5f - cy) * 1.15f, close = (float)y / h;
        /* direction; noise is sampled on this circle, so there is no seam */
        for (int x = 0; x < g->w; x++) {
            float far = sqrtf(dxs[x] * dxs[x] + dy * dy);
            fars[x] = far, uxs[x] = dxs[x] / (far + 1e-3f), uys[x] = dy / (far + 1e-3f);
        }
        for (int x = 0; x < g->w; x++) {
            Cell *c = &g->cur[(size_t)y * (size_t)g->w + (size_t)x];
            if (c->z == GROUND) continue;
            float dx = dxs[x], d = fars[x] * inv;
            if (d > 0.97f || d < 0.03f) continue; /* beyond any curtain */
            float ux = uxs[x], uy = uys[x], side = 1.f;
            if (f->open > 0.f) {
                side = 1.f - f->open * (1.f - smooth(-0.35f, 0.55f, (ux * f->ox + uy * f->oy) * out));
                if (side < 0.12f) continue;
            }
            float b = 0.f, up = 1.f, a = 0.f;
            if (ring > 0.f) { /* curtains cross the rays; each ray is brightest at its lower, outer end */
                if (d > near_by && d < far_off) {
                    float hem = hem_at(f->hem + f->fold * noise2_near(&near[0], (double)(ux * f->often) + t * 0.040, (double)(uy * f->often) - t * 0.026, g->seed + 2u));
                    float up1 = (hem - d) / f->tall;
                    if (up1 > -0.06f && up1 < 1.f) b = (up1 < 0.f ? 1.f + up1 / 0.06f : (1.f - up1) * (0.75f + 0.5f * (up1 < 0.12f))) * ring, up = fmaxf(0.f, up1);
                }
                if (f->inner > 0.05f && d < 0.62f && d > near_in && d < far_in) {
                    float in = f->hem * 0.55f + 0.16f * noise2_near(&near[1], (double)(ux * 1.9f) - t * 0.050, (double)(uy * 1.9f) + 9.0, g->seed + 3u), up2 = (in - d) / 0.24f;
                    if (up2 > -0.08f && up2 < 1.f) {
                        float e = (up2 < 0.f ? 1.f + up2 / 0.08f : 1.f - up2) * f->inner * ring;
                        if (e > b) up = fmaxf(0.f, up2) * 0.8f + 0.2f, b = e;
                    }
                }
            }
            if (arms > 0.f) { /* one long curtain wound around the middle */
                a = atan2f(dy, dx) / TAU;
                float q = d * 1.75f + 0.16f * noise2_near(&near[2], (double)(ux * 1.6f) + t * 0.03, (double)(uy * 1.6f), g->seed + 8u) - hand * (2.f * a + wound);
                float up3 = (1.f - (q - floorf(q))) / (1.75f * f->tall), e = up3 < 1.f ? (1.f - up3) * (0.80f + 0.45f * (up3 < 0.14f)) * arms * (1.f - smooth(0.74f, 0.97f, d)) : 0.f;
                if (e > b) up = up3, b = e;
            }
            if (b < 0.082f) continue;
            float rise = smooth(0.02f, 0.16f, d), sink = 1.f - 0.72f * smooth(0.70f, 0.98f, fabsf(ux));
            if (b * most * side * rise * sink < 0.13f) continue; /* too faint, whatever the rays do */
            if (arms <= 0.f) a = atan2f(dy, dx) / TAU;
            float ray = round_noise(a + drift, value), fine = noise2_near(&near[3], (double)(ux * 11.f), (double)(uy * 11.f) + t * 0.10, g->seed + 6u);
            float grain = 0.60f + f->rays * (ray + 1.4f * fine);
            float level = 0.62f + 0.55f * noise2_near(&near[4], (double)(ux * 0.9f) - t * 0.045, (double)(uy * 0.9f) + t * 0.035 + 20.0, g->seed + 7u);
            if (level < 0.62f) level = 0.62f; /* no part of it goes out */
            b *= grain * level * side * power * rise * sink;
            if (b < 0.13f) continue;
            /* strokes point at the zenith */
            float px = ux * 0.5f, py = uy * 0.5f / 1.15f, hue = up + tint_at(&near[5], (double)(ux * 1.1f) + 5.0, t, g->seed);
            int ch = b < 0.20f ? G_MIDDOT : b < 0.27f ? ':' : seg_glyph(0.5f - px, 0.5f - py, 0.5f + px, 0.5f + py, 0);
            int band = hue < 0.20f ? 0 : hue < 0.42f ? 1 : hue < 0.62f ? 2 : hue < 0.90f ? 3 : 4, pal = now;
            if (spread > 0.f && 0.5f + 0.5f * noise2_near(&near[6], (double)(ux * 0.8f) + 3.0, (double)(uy * 0.8f) + d, g->seed + 30u + (uint32_t)n) < spread) pal = next;
            *c = (Cell){(uint16_t)ch, HUES[pal][band][imin(5, (int)(b * 6.9f))], 1};
            b *= close;
            glow[x].all += b, glow[x].hue += b * (float)band, glow[x].next += pal == next ? b : 0.f;
        }
    }
    snow_light(g, now, next);
}

static void draw(Grove *g) {
    Form f = form_now(g);
    star_field(g, g->w * g->h / 44, (int)((float)g->h * 0.72f), 1.0f);
    corona(g, &f);
}

const Scene scene_aurora = {"aurora", "rays of light meet overhead in slowly changing shapes", 8, 0, NULL, layout, draw};
