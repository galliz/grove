/* night - stars glimmer above mountains, thin clouds pass, now and then a meteor crosses. */
#include "../grove.h"

#include <math.h>

static void clouds(Grove *g) {
    float w = (float)g->w, h = (float)g->h, unit = fminf(h, w * 0.42f);
    /* Few and in no hurry: they veil the stars more than they show themselves. */
    const CloudLayer layer[] = {
        {.y = h * 0.22f, .vary = h * 0.10f, .half = unit * 0.34f, .tower = 0.30f, .squash = 0.62f, .step = unit * 1.50f, .share = 0.55f,
         .speed = 0.30f * w / 100.f, .folds = 0.55f, .fold_arc = 1.25f, .seed = g->seed + 810u, .tone = {236, 237, 239, 242}},
        {.y = h * 0.41f, .vary = h * 0.09f, .half = unit * 0.62f, .tower = 0.30f, .squash = 0.62f, .step = unit * 2.30f, .share = 0.62f,
         .speed = 0.52f * w / 100.f, .folds = 0.55f, .fold_arc = 1.25f, .seed = g->seed + 811u, .tone = {238, 60, 103, 146}},
    };
    if (g->h < 10) return;
    for (int k = 0; k < 2; k++) clouds_draw(g, &layer[k], g->mem);
}

static void layout(Grove *g) {
    float w = (float)g->w, h = (float)g->h;
    float *y = grove_mem(g, clouds_size(g)); /* the ridge for now, later room for a cloud */
    float per = clampf(fminf(w * 0.24f, h * 0.85f), 12.f, 60.f);
    /* A faint river of dust, drawn once: it is too distant to twinkle. */
    if (g->w >= 50)
        for (int k = 0; k < g->w * g->h / 26; k++) {
            float a = rnd(g->seed + 61u, (uint32_t)k), off = rnd(g->seed + 62u, (uint32_t)k) + rnd(g->seed + 63u, (uint32_t)k) - 1.f;
            float x = a * w * 1.1f, yy = h * (0.62f - 0.62f * a) + off * h * 0.15f;
            if (noise2(x * 0.09, yy * 0.2, g->seed + 64u) > -0.15f) dot(g, x, yy, off * off < 0.05f ? 239 : 236, true);
        }
    /* Both ranges are lit from the left, by a moon that has yet to rise; the far one lies in haze. */
    static const uint8_t far[] = {235, 236, 237, 238, 240, 242}, near[] = {236, 238, 60, 103, 146, 189};
    g->z = GROUND;
    mountains(g, y, h * 0.80f, h * 0.32f, per, g->seed + 70u, 1, -1);
    relief(g, y, h * 0.80f, h * 0.32f, 1, 1, -w, 1.f, far);
    mountains(g, y, h * 1.02f, h * 0.56f, per * 1.35f, g->seed + 71u, 1, 2);
    relief(g, y, h * 1.02f, h * 0.56f, 1, 2, -w, 1.f, near);
    /* a dark line of firs closes the foreground */
    if (g->h >= 16)
        for (int k = 0; k < g->w / 6; k++) {
            uint32_t id = g->seed + 90u + (uint32_t)k;
            float x = ((float)k + 0.2f + 0.6f * rnd(id, 1)) * 6.f, edge = fabsf(x / w - 0.5f) * 2.f;
            float size = h * (0.02f + 0.27f * edge * edge) * rndr(id, 2, 0.65f, 1.2f);
            if (size >= 2.f) pine(g, x, h - 0.5f, size, 23, 236, id, false);
        }
    g->z = 0;
}

static void meteor(Grove *g) {
    /* One slot of time may hold one meteor; its moment, path and size are drawn anew. */
    const double slot = 34.0;
    double pos = (g->t + 22.0) / slot;
    uint32_t n = (uint32_t)(int64_t)floor(pos), id = hash2(g->seed + 17u, n);
    double since = (pos - floor(pos)) * slot - (4.0 + 24.0 * rnd(id, 1));
    float life = rndr(id, 2, 1.0f, 1.7f);
    if (since < -1.5 * g->dt || since > life + 0.7) g->fps = 5; /* until the next one, nothing moves faster than a cloud */
    if (since < 0 || since > life + 0.7 || rnd(id, 3) > 0.45f + 0.4f * g->intensity) return;
    float w = (float)g->w, h = (float)g->h, dir = rnd(id, 4) < 0.5f ? -1.f : 1.f;
    float x0 = w * (dir > 0 ? rndr(id, 5, 0.05f, 0.45f) : rndr(id, 5, 0.55f, 0.95f)), y0 = h * rndr(id, 6, 0.02f, 0.20f);
    float run = fminf(w * 0.55f, h * 1.6f) * rndr(id, 7, 0.7f, 1.f), drop = run * rndr(id, 8, 0.12f, 0.30f);
    float s = (float)since / life, head = fminf(s, 1.f), tail = clampf((float)(since - 0.38) / life, 0.f, 1.f);
    int steps = (int)(run * 4.f);
    Pen p;
    pen_begin(&p, g, 60);
    p.soft = true;
    for (int i = (int)(tail * (float)steps); i <= (int)(head * (float)steps); i++) {
        float u = (float)i / (float)steps, behind = (head - u) / 0.30f;
        p.fg = behind < 0.12f ? 231 : behind < 0.35f ? 189 : behind < 0.7f ? 103 : 60;
        pen_to(&p, x0 + dir * run * u, y0 + drop * u);
    }
    pen_end(&p);
    if (s < 0.96f) {
        Cell *c = cell_at(g, (int)(x0 + dir * run * head), (int)(y0 + drop * head));
        if (c && !c->z) *c = (Cell){'*', 231, 0};
    }
}

static void draw(Grove *g) {
    float w = (float)g->w, h = (float)g->h;
    star_field(g, (int)(w * h * 0.042f * (0.6f + 0.4f * g->intensity)), (int)(h * 0.80f), 1.15f);
    meteor(g);
    clouds(g);
    for (int i = 0; i < g->w * g->h; i++) /* everything in the sky stays behind the ranges, the far one too */
        if (g->back[i].z == GROUND) g->cur[i] = g->back[i];
}

const Scene scene_night = {"night", "thin clouds pass below glimmering stars", 15, 0, NULL, layout, draw};
