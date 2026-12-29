/* snow - three depths of snowfall weave between three depths of pines. */
#include "../grove.h"

#include <math.h>

/* Pines carry a depth tag (z); a flake is hidden by anything nearer than itself. */
static void stand(Grove *g, float ground, float size, float step, int z, int fg, int inner, uint32_t seed, float gap) {
    int n = (int)((float)g->w / step) + 2;
    g->z = (uint8_t)z;
    for (int k = 0; k < n; k++) {
        uint32_t id = seed + (uint32_t)k * 11u;
        float x = ((float)k - 0.5f + 0.7f * rnd(id, 1)) * step, mid = fabsf(x / (float)g->w - 0.52f);
        if (mid < gap || rnd(id, 2) < 0.12f) continue;
        float s = size * rndr(id, 3, 0.68f, 1.12f);
        pine(g, x, ground + rnd(id, 4) * 1.2f, s, fg, inner, id, z >= 2);
    }
    g->z = 0;
}

static void layout(Grove *g) {
    float w = (float)g->w, h = (float)g->h;
    float *y = grove_mem(g, sizeof(float) * (size_t)(g->w + 1));
    float s = fminf(h, w * 0.62f);
    /* far slope, only a suggestion */
    for (int x = 0; x <= g->w; x++) y[x] = h * 0.52f - noise1(x * 0.03 + 2.0, g->seed + 1u) * h * 0.10f;
    ridge(g, y, 236, true);
    stand(g, h * 0.66f, s * 0.17f, fmaxf(5.f, s * 0.19f), 1, 238, 236, g->seed + 100u, 0.f);
    for (int x = 0; x <= g->w; x++) y[x] = h * 0.74f - noise1(x * 0.035, g->seed + 2u) * h * 0.05f;
    ridge(g, y, 242, true);
    if (g->h >= 10) stand(g, h * 0.84f, s * 0.36f, fmaxf(8.f, s * 0.42f), 2, 66, 239, g->seed + 200u, 0.10f);
    for (int x = 0; x <= g->w; x++)
        y[x] = h * 0.91f - noise1(x * 0.027 + 7.0, g->seed + 3u) * h * 0.045f - fabsf((float)x / w - 0.5f) * h * 0.06f;
    /* the near drift: buries the feet of the middle trees */
    ridge(g, y, 253, true);
    if (g->h >= 18 && g->w >= 48) stand(g, h * 1.02f, s * 0.74f, w * 0.30f, 3, 108, 240, g->seed + 300u, 0.27f);
    /* soft hollows in the drift */
    for (int x = 0; x < g->w; x++)
        for (int r = (int)y[x] + 1; r < g->h; r++) {
            Cell *c = cell_at(g, x, r);
            if (c && c->ch == ' ' && !c->z && noise2(x * 0.10, r * 0.9, g->seed + 4u) > 0.42f)
                put(g, x, r, noise2(x * 0.10, r * 0.9, g->seed + 4u) > 0.58f ? '-' : '.', 244);
        }
}

static void draw(Grove *g) {
    static const struct {
        float share, fall, gust;
        uint8_t z, fg;
    } depth[] = {{0.0240f, 1.5f, 0.5f, 0, 241}, {0.0150f, 2.7f, 1.0f, 1, 248}, {0.0046f, 4.6f, 1.7f, 2, 255}};
    float w = (float)g->w, h = (float)g->h, span = h + 2.f;
    double t = g->t;
    /* Wind is the derivative of this curve, so gusts never make flakes jump. */
    double wind = t * 0.9 + 5.f * noise1(t * 0.07, g->seed + 8u) + 1.6f * noise1(t * 0.23, g->seed + 9u);
    for (int d = 0; d < 3; d++) {
        int n = (int)(w * h * depth[d].share * g->intensity) + 2;
        for (int k = 0; k < n; k++) {
            uint32_t id = g->seed + 9000u + (uint32_t)(d * 4000 + k);
            float v = depth[d].fall * (0.75f + 0.5f * rnd(id, 1));
            double fall = t * v / span + rnd(id, 2);
            uint32_t turn = (uint32_t)(int64_t)floor(fall);
            float y = (float)(fall - floor(fall)) * span - 1.f;
            float flutter = sinf((float)fmod(t * (0.5 + 0.6 * rnd(id, 3)), 1.0) * TAU + (float)k) * 0.45f * depth[d].gust;
            double drift = wind * depth[d].gust * (0.8f + 0.4f * rnd(id, 4));
            float x = (float)fmod(rnd(id, turn + 10u) * (w + 6.f) + drift + flutter, w + 6.f);
            if (x < 0) x += w + 6.f;
            x -= 3.f;
            Cell *c = cell_at(g, (int)floorf(x), (int)floorf(y));
            if (!c || c->z > depth[d].z) continue;
            if (d == 0) dot(g, x, y, depth[d].fg, true);
            else if (d == 1) dot(g, x, y, depth[d].fg, false);
            else put(g, (int)x, (int)y, rnd(id, 5) < 0.55f ? '*' : y - floorf(y) < 0.4f ? '"' : '+', depth[d].fg);
        }
    }
}

const Scene scene_snow = {"snow", "snow drifts at different depths through pines", 12, 0, NULL, layout, draw};
