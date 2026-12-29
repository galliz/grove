/* clouds - moonlit cumulus drifts across the moon and stars, above a sea of cloud. */
#include "../grove.h"

#include <math.h>

typedef struct {
    float mx, my, side; /* side: how far the lit part lies from the middle of the moon, in columns */
    float room[];
} Plan;

static void layout(Grove *g) {
    float w = (float)g->w, h = (float)g->h;
    Plan *p = grove_mem(g, sizeof *p + clouds_size(g));
    p->mx = w * 0.60f;
    p->my = h * 0.33f;
    float r = clampf(fminf(h * 0.15f, w * 0.055f), 1.f, 8.f);
    p->side = moon_side(g) * r * 2.f;
    moon(g, p->mx, p->my, r);
}

static void draw(Grove *g) {
    Plan *p = g->mem;
    float w = (float)g->w, h = (float)g->h, unit = fminf(h, w * 0.42f), pace = 0.6f + 0.4f * w / 100.f;
    float more = 0.72f + 0.28f * g->intensity, glow = moon_power(g), scale = 900.f / (unit * unit);
    const CloudLayer layer[] = {
        /* small and high, and slow because they are far away */
        {.y = h * 0.36f, .vary = h * 0.15f, .half = unit * 0.26f, .tower = 0.30f, .squash = 0.66f, .step = unit * 0.95f, .share = 0.55f * more,
         .speed = 0.40f * pace, .folds = 0.35f, .fold_arc = 1.1f, .seed = g->seed + 800u, .tone = {236, 238, 240, 60, 103, 146, 188, 230}},
        /* the towers */
        {.y = h * 0.80f, .vary = h * 0.05f, .half = unit * 0.52f, .tower = 0.34f, .squash = 0.80f, .heaped = 8, .step = unit * 1.30f, .share = 0.80f * more,
         .speed = 0.85f * pace, .folds = 0.70f, .fold_arc = 1.5f, .seed = g->seed + 801u, .tone = {237, 239, 60, 103, 146, 153, 189, 231}},
        /* the sea of cloud, a far bank and a near one */
        {.y = h * 1.00f, .vary = h * 0.02f, .half = unit * 0.60f, .tower = 0.24f, .squash = 0.74f, .step = unit * 0.72f, .share = 1.f,
         .speed = 1.15f * pace, .folds = 0.30f, .fold_arc = 1.2f, .seed = g->seed + 802u, .tone = {236, 238, 59, 60, 66, 109, 152, 195}},
        {.y = h * 1.16f, .vary = h * 0.03f, .half = unit * 0.70f, .tower = 0.28f, .squash = 0.78f, .step = unit * 0.92f, .share = 1.f,
         .speed = 1.60f * pace, .folds = 0.50f, .fold_arc = 1.4f, .seed = g->seed + 803u, .tone = {237, 239, 60, 66, 67, 110, 152, 195}},
    };
    static const float fade[] = {0.010f, 0.006f, 0.005f, 0.004f};
    star_field(g, (int)(w * h * 0.026f), g->h, 1.0f);
    for (int k = 0; k < 4; k++) {
        CloudLayer l = layer[k];
        l.mx = p->mx + p->side, l.my = p->my, l.glow = glow, l.falloff = fade[k] * scale;
        clouds_draw(g, &l, p->room);
        if (k) continue;
        for (int i = 0; i < g->w * g->h; i++) /* the high clouds are thin: the moon still shows through */
            if (g->back[i].z == 1 && g->cur[i].ch == ' ') g->cur[i] = (Cell){g->back[i].ch, g->back[i].fg == MOON_EDGE ? MOON_EDGE : g->back[i].fg > 200 ? 60 : 59, 1};
    }
}

const Scene scene_clouds = {"clouds", "moonlit clouds drift across the stars", 8, 0, NULL, layout, draw};
