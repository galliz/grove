/* ocean - swells roll in from the horizon; their crests cut the moon's reflection.
 *
 * The sea is a sum of long waves from slightly different directions, each moving at the
 * speed deep water allows (longer waves run faster). Where they agree a crest rises, runs a
 * little way and sinks again, so crests are short, never quite parallel, and crowd together
 * towards the horizon because of perspective, not because anything is scaled by hand. */
#include "../grove.h"

#include <math.h>

typedef struct {
    float horizon, mx, my, mr;
    float lit, wide, power; /* column under the lit part of the moon; width of its path, 1 when full; its light */
    Field slope;   /* how the surface rises towards the horizon; crests are its zeros */
    float *height; /* same samples */
} Plan;

/* wavelength (in units of the viewer's height above the sea), heading in radians, height */
static const float WAVE[][3] = {{0.66f, 0.06f, 1.00f}, {0.55f, -0.30f, 0.72f}, {0.82f, 0.34f, 0.62f}, {0.41f, 0.17f, 0.42f}, {0.36f, -0.52f, 0.36f}, {0.29f, 0.60f, 0.24f}};
#define WAVES (int)(sizeof WAVE / sizeof *WAVE)

static void layout(Grove *g) {
    float w = (float)g->w, h = (float)g->h, horizon = floorf(h * 0.40f) + 0.5f;
    int top = (int)horizon + 1, rows = imax(1, g->h - top);
    size_t corners = (size_t)(g->w + 1) * (size_t)(rows + 1);
    Plan *p = grove_mem(g, sizeof *p + sizeof(float) * corners * 2);
    p->horizon = horizon;
    p->slope = (Field){0, top, g->w, rows, (float *)(p + 1)};
    p->height = p->slope.v + corners;
    p->mr = clampf(fminf(h * 0.13f, w * 0.045f), 1.f, 7.f);
    p->mx = w * 0.62f;
    p->my = fmaxf(p->mr + 0.6f, p->horizon * 0.42f);
    moon(g, p->mx, p->my, p->mr);
    p->lit = p->mx + moon_side(g) * p->mr * 2.f;
    p->wide = 0.40f + 0.60f * moon_light(g);
    p->power = moon_power(g);
}

static inline float fast_sin(float turns) { /* good to 0.001; a whole sea needs many */
    turns -= (float)floor_int(turns + 0.5f);
    float y = 8.f * turns - 16.f * turns * fabsf(turns);
    return y * (0.775f + 0.225f * fabsf(y));
}

static void roll(Grove *g, Plan *p) {
    const Field *f = &p->slope;
    float deep = (float)g->h - p->horizon, size = clampf(deep / 18.f, 0.45f, 1.f);
    for (int j = 0; j <= f->h; j++) {
        float *slope = field_at(f, 0, j), *high = p->height + (slope - f->v);
        float away = deep / fmaxf(0.4f, (float)(f->y0 + j) - p->horizon); /* distance: 1 at the bottom edge */
        for (int i = 0; i <= f->w; i++) slope[i] = high[i] = 0.f;
        for (int k = 0; k < WAVES; k++) {
            float len = WAVE[k][0] / size, cs = cosf(WAVE[k][1]), sn = sinf(WAVE[k][1]);
            float gap = len / cs * deep / (away * away), show = smooth(1.3f, 3.4f, gap) * WAVE[k][2]; /* rows between crests */
            if (show <= 0.f) continue;
            double beat = 0.158 / sqrt((double)WAVE[k][0]); /* turns per second */
            float along = away * cs / len + (float)fmod(g->t * beat + (double)rnd(g->seed + 7u, (uint32_t)k), 1.0);
            float across = 0.5f / deep * away * sn / len;
            float *restrict up = high, *restrict lean = slope;
            for (int i = 0; i <= f->w; i++) {
                float turn = along + ((float)i - (float)f->w * 0.5f) * across;
                up[i] += show * fast_sin(turn);
                lean[i] += show * fast_sin(turn + 0.25f);
            }
        }
        float x[GROVE_MAX_W + 1], group[GROVE_MAX_W + 1]; /* waves travel in groups, with calmer water between */
        for (int i = 0; i <= f->w; i++) x[i] = ((float)i - (float)f->w * 0.5f) * 0.5f / deep * away * 0.9f;
        noise2_fill(x, (double)(away * 0.7f) + g->t * 0.075, g->seed + 8u, group, f->w + 1);
        for (int i = 0; i <= f->w; i++) high[i] *= 1.f + 0.55f * group[i];
    }
}

typedef struct {
    const Plan *p;
    float power;
    int bright, soft; /* crests in the moon's path */
} Sea;

static int crest(void *ctx, int x, int y, float nx, float ny) {
    const Sea *s = ctx;
    const Plan *p = s->p;
    if (ny < 0.f || fabsf(nx) > ny * 0.32f) return -1; /* a trough, or the side of a hump: a crest never curls round */
    float high = p->height[(y - p->slope.y0) * (p->slope.w + 1) + x] * s->power;
    if (high < 0.62f) return -1;
    float z = ((float)y - p->horizon) / (float)p->slope.h, d = fabsf((float)x + 0.5f - p->lit) / (p->mr * (1.5f + 3.8f * z) * p->wide);
    if (d < 1.f) return high * p->power > 1.15f ? s->bright : s->soft;
    high = high * p->power - 0.20f * clampf(d - 1.3f, 0.f, 4.f); /* less light reaches the crests on either side */
    return high > 1.75f ? 195 : high > 1.30f ? 110 : high > 0.92f ? 67 : 24;
}

static void draw(Grove *g) {
    Plan *p = g->mem;
    int w = g->w, h = g->h;
    double t = g->t;
    Sea sea = {p, 0.70f + 0.30f * g->intensity, moon_tone(g, 5), moon_tone(g, 3)};
    int bright = moon_tone(g, 4), soft = moon_tone(g, 3), edge = p->power > 0.7f ? 103 : 60;
    star_field(g, w * (int)p->horizon / 34, (int)p->horizon - 1, 1.1f);

    int hz = (int)p->horizon;
    for (int x = 0; x < w; x++) /* the horizon brightens under the moon */
        put(g, x, hz, '_', fabsf((float)x - p->lit) < p->mr * 2.6f * p->wide ? (p->power > 0.7f ? 110 : 67) : fabsf((float)x - p->lit) < p->mr * 7.f * p->wide ? 60 : 24);
    roll(g, p);

    /* Rows of water: broken glints, longer and slower towards the viewer. */
    float deep = (float)h - p->horizon;
    for (int r = hz + 1; r < h; r++) {
        float z = ((float)r - p->horizon) / deep; /* 0 far, 1 near */
        float path = p->mr * (0.85f + 2.75f * z) * p->wide, scale = 0.36f - 0.24f * z;
        float sway = noise1(t * 0.35 + r * 0.37, g->seed + 3u) * (0.8f + 3.f * z);
        const float *slope = field_at(&p->slope, 0, r - p->slope.y0), *high = p->height + (slope - p->slope.v);
        NoiseRow spark, sheen;
        noise_row(&spark, r * 0.83 + t * 0.42, g->seed + 11u);
        noise_row(&sheen, r * 0.83 + t * 0.30, g->seed + 12u);
        float spark0 = noise_from(&spark, t * (0.10 + 0.25 * z)), sheen0 = noise_from(&sheen, t * (0.05 + 0.14 * z));
        float at[GROVE_MAX_W], streak[GROVE_MAX_W];
        for (int x = 0; x < w; x++) at[x] = sheen0 + (float)x * (0.20f - 0.10f * z);
        noise_fill(&sheen, at, streak, w);
        for (int x = 0; x < w; x++) {
            float d = fabsf((float)x + 0.5f - p->lit - sway) / path;
            if (d < 1.f) {
                /* the near face of a swell is turned away from the moon and stays dark */
                float dark = clampf(slope[x] * 0.42f, 0.f, 0.6f) * (high[x] > -0.6f);
                float n = noise_at(&spark, spark0 + (float)x * scale);
                float v = n + 0.62f * (1.f - d * d) - 0.10f - dark - 0.34f * (1.f - p->power);
                if (v > 0.52f) put(g, x, r, '=', bright);
                else if (v > 0.26f) put(g, x, r, n > 0.f ? '-' : '~', soft);
                else if (v > 0.08f) put(g, x, r, '-', edge);
            } else { /* open water: long, thin streaks of light that gather on the far slope of each swell */
                float n = streak[x];
                if (n + clampf(-slope[x] * 0.30f, -0.5f, 0.34f) > 0.68f + 0.10f * z) put(g, x, r, n > 0.72f ? '~' : '-', d < 2.f ? 60 : 24);
            }
        }
    }

    contour(g, &p->slope, 0.f, 0, false, crest, &sea);
}

const Scene scene_ocean = {"ocean", "swells roll in beneath the moon", 12, 0, NULL, layout, draw};
