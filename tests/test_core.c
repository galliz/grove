/* test_core            drawing, noise and encoder checks
 * test_core <scene>    every property a scene must keep, at many sizes */
#define _GNU_SOURCE
#include "grove.h"
#include "launcher.h"
#include "settings.h"
#include "output.h"
#include "vt.h"

#include <math.h>

#define scene_storm storm_inside /* a second copy of the scene, open to inspection */
#include "scenes/storm.c"
#undef scene_storm
#define scene_deep deep_inside
#define layout deep_layout
#define draw deep_draw
#include "scenes/deep.c"
#undef scene_deep
#undef layout
#undef draw

static int failures;
#define CHECK(cond, ...)                                      \
    do {                                                      \
        if (!(cond)) {                                        \
            if (failures++ < 12) {                            \
                printf("FAIL %s:%d ", __FILE__, __LINE__);    \
                printf(__VA_ARGS__);                          \
                putchar('\n');                                \
            }                                                 \
        }                                                     \
    } while (0)

static Vt vt;
static size_t largest;
static bool ascii_only;

static bool to_vt(void *ctx, const char *p, size_t n) {
    (void)ctx;
    if (n > largest) largest = n;
    if (ascii_only)
        for (size_t i = 0; i < n; i++) CHECK(!(p[i] & 0x80), "non-ASCII byte in ASCII mode");
    vt_feed(&vt, p, n);
    return true;
}

static bool allowed(int ch) {
    if (ch >= 0x20 && ch < 0x7F) return true;
    if (ch > 0x2800 && ch <= 0x28FF) return true;
    return ch == G_ACUTE || ch == G_MIDDOT || ch == G_MACRON || ch == G_DEGREE;
}

/* What the emulator shows must equal the canvas, cell for cell. */
static void compare(const Grove *g, const char *what) {
    for (int i = 0; i < g->w * g->h; i++) {
        uint32_t want = g->cur[i].ch == ' ' ? ' ' : g->cur[i].ch | (uint32_t)g->cur[i].fg << 16;
        if (vt.cell[i] != want) {
            CHECK(0, "%s %dx%d: cell %d,%d shows %x, canvas has %x", what, g->w, g->h, i % g->w, i / g->w, vt.cell[i], want);
            return;
        }
    }
    CHECK(!vt.bad, "%s %dx%d: %s", what, g->w, g->h, vt.why);
}

static void check_canvas(const Grove *g) {
    int used = 0;
    for (int i = 0; i < g->w * g->h; i++) {
        const Cell *c = &g->cur[i];
        CHECK(allowed(c->ch), "%s: glyph U+%04X is not allowed", g->scene->name, c->ch);
        CHECK(c->ch == ' ' || c->fg >= 16, "%s: colour %d depends on the user's theme", g->scene->name, c->fg);
        used += c->ch != ' ';
    }
    /* deliberate negative space, but never an empty picture or a wall of glyphs */
    if (g->w >= 34 && g->h >= 12) {
        float full = (float)used / (float)(g->w * g->h);
        CHECK(full > 0.006f && full < 0.55f, "%s %dx%d: %.1f%% of cells are inked", g->scene->name, g->w, g->h, (double)full * 100);
    }
}

static void scene_tests(const Scene *s) {
    static const int size[][2] = {{1, 1},   {2, 40},  {60, 2},  {7, 4},    {18, 6},   {40, 12},  {34, 46},
                                  {80, 24}, {100, 30}, {120, 40}, {200, 60}, {320, 90}, {1000, 400}};
    static Grove g, b;
    static Output o;

    for (size_t k = 0; k < sizeof size / sizeof *size; k++)
        for (uint32_t seed = 1; seed <= (size[k][0] > 200 ? 1u : 6u); seed++) {
            int w = size[k][0], h = size[k][1];
            CHECK(grove_open(&g, s, w, h, seed * 7919u, 1.f), "open");
            vt_init(&vt, w, h);
            vt.wrap = false;
            output_init(&o, COLOR_256, false, seed & 1, to_vt, NULL);
            for (int f = 0; f < 14; f++) {
                grove_frame(&g, f % 5 == 4 ? 3.7 : 1.0 / s->fps);
                output_frame(&o, &g);
                compare(&g, s->name);
                check_canvas(&g);
            }
            output_close(&o);
            grove_close(&g);
        }

    /* live resizing: progress carries on, nothing stale stays behind */
    grove_open(&g, s, 100, 30, 5, 1.f);
    vt_init(&vt, 100, 30);
    vt.wrap = false;
    output_init(&o, COLOR_256, false, false, to_vt, NULL);
    for (int f = 0; f < 90; f++) {
        int w = 1 + (int)(hash2((uint32_t)f, 1) % 210), h = 1 + (int)(hash2((uint32_t)f, 2) % 64);
        double before = g.t;
        CHECK(grove_resize(&g, w, h), "resize");
        CHECK(g.t == before, "%s: resizing changed the clock", s->name);
        vt_size(&vt, w, h);
        output_invalidate(&o);
        for (int i = 0; i < 2; i++) {
            grove_frame(&g, 0.08);
            output_frame(&o, &g);
            compare(&g, "resize");
        }
    }
    output_close(&o);
    grove_close(&g);

    /* the same seed gives the same picture; the frame rate does not matter */
    grove_open(&g, s, 100, 30, 11, 1.f);
    grove_open(&b, s, 100, 30, 11, 1.f);
    for (int f = 0; f < 128; f++) grove_frame(&g, 1.0 / 16);
    int step = s->state_size ? 1 : 2; /* rain's fogging is integrated, so compare it at equal steps */
    for (int f = 0; f < 128 / step; f++) grove_frame(&b, step / 16.0);
    CHECK(!memcmp(g.cur, b.cur, 3000 * sizeof(Cell)), "%s: result depends on the frame rate", s->name);

    /* every phase of the moon draws cleanly */
    for (int k = 0; k < 8; k++) {
        static Grove m;
        grove_moon = (float)k / 8.f;
        grove_open(&m, s, 100, 30, 11, 1.f);
        for (int f = 0; f < 4; f++) grove_frame(&m, 0.5), check_canvas(&m);
        grove_close(&m);
    }
    grove_moon = 0.5f;

    /* returning to a size restores the composition */
    Cell *was = malloc(3000 * sizeof(Cell));
    memcpy(was, g.back, 3000 * sizeof(Cell));
    grove_resize(&g, 61, 17);
    grove_resize(&g, 100, 30);
    CHECK(!memcmp(was, g.back, 3000 * sizeof(Cell)), "%s: scenery differs after resizing back", s->name);
    free(was);
    grove_close(&b);
    grove_close(&g);

    /* three days in, motion is still smooth: few cells change from frame to frame */
    grove_open(&g, s, 100, 30, 3, 1.f);
    if (s->state_size) {
        for (int f = 0; f < 4800; f++) grove_frame(&g, 0.25); /* twenty simulated minutes */
    } else {
        g.t = 260000.0;
    }
    Cell *prev = calloc(3000, sizeof(Cell));
    double total = 0;
    for (int f = 0; f < 200; f++) {
        grove_frame(&g, 1.0 / s->fps);
        check_canvas(&g);
        int moved = 0;
        for (int i = 0; i < 3000; i++) moved += prev[i].ch != g.cur[i].ch || (g.cur[i].ch != ' ' && prev[i].fg != g.cur[i].fg);
        memcpy(prev, g.cur, 3000 * sizeof(Cell));
        if (f) {
            total += moved;
            CHECK(moved < (strcmp(s->name, "storm") ? 520 : 1300), "%s: %d cells jumped at once", s->name, moved); /* lightning may */
        }
    }
    CHECK(total > 0, "%s: nothing moves", s->name);
    free(prev);
    grove_close(&g);

    /* intensity extremes and reduced palettes */
    static const ColorMode mode[] = {COLOR_MONO, COLOR_8, COLOR_16, COLOR_256};
    ascii_only = true;
    for (int m = 0; m < 4; m++) {
        grove_open(&g, s, 80, 24, 9, m & 1 ? 2.f : 0.25f);
        vt_init(&vt, 80, 24);
        vt.wrap = false;
        output_init(&o, mode[m], true, false, to_vt, NULL);
        for (int f = 0; f < 30; f++) {
            grove_frame(&g, 0.1);
            output_frame(&o, &g);
        }
        for (int i = 0; i < 80 * 24; i++)
            CHECK((int)(vt.cell[i] & 0xFFFF) == ascii_fallback(g.cur[i].ch), "%s: ASCII fallback mismatch", s->name);
        CHECK(!vt.bad, "%s in %d colours: %s", s->name, mode[m], vt.why);
        output_close(&o);
        grove_close(&g);
    }
    ascii_only = false;
}

/* the lit part of a moon alone on the canvas: how much, and how far to the right */
static float moon_ink(float phase, float *side) {
    static Grove g;
    grove_moon = phase;
    grove_open(&g, grove_scenes[0], 40, 20, 1, 1.f);
    for (int i = 0; i < 800; i++) g.cur[i] = (Cell){' ', 0, 0};
    moon(&g, 20.f, 10.f, 4.f);
    float n = 0.f, x = 0.f;
    int left = 40, right = 0, top = 20, low = 0;
    for (int i = 0; i < 800; i++) {
        if (g.cur[i].ch == ' ') continue;
        CHECK(allowed(g.cur[i].ch), "moon glyph U+%04X", g.cur[i].ch);
        left = imin(left, i % 40), right = imax(right, i % 40), top = imin(top, i / 40), low = imax(low, i / 40);
        if (g.cur[i].fg != MOON_EDGE) n += 1.f, x += (float)(i % 40) + 0.5f - 20.f;
        CHECK((g.cur[i].fg == MOON_EDGE) == ((g.cur[i].ch & 0xFF00) == G_BRAILLE), "phase %.2f: the dark edge is not only of fine dots", (double)phase);
    }
    grove_close(&g);
    grove_moon = 0.5f;
    *side = x / n;
    return n;
}

/* the edge of the dark side: dots in even steps on a circle, no gap, none astray, where the font really has them */
static void moon_edge_tests(void) {
    static const float col[] = {0.291f, 0.709f}, row[] = {0.256f, 0.440f, 0.620f, 0.803f};
    static const uint8_t bit[4][2] = {{0x01, 0x08}, {0x02, 0x10}, {0x04, 0x20}, {0x40, 0x80}};
    static Grove g;
    grove_open(&g, grove_scenes[0], 40, 20, 1, 1.f);
    for (int size = 5; size <= 16; size++) /* rows */
        for (int k = 0; k <= 50; k++) {
            float r = (float)size * 0.5f, cy = floorf(10.5f - r) + r + 0.03f, x[200], y[200];
            int n = 0, ends = 0, upper = 0;
            g.moon = (float)k / 50.f;
            for (int i = 0; i < 800; i++) g.cur[i] = (Cell){' ', 0, 0};
            moon(&g, 20.f, 10.f, r);
            for (int i = 0; i < 800; i++)
                for (int d = 0; d < 8 && (g.cur[i].ch & 0xFF00) == G_BRAILLE; d++)
                    if (g.cur[i].ch & bit[d / 2][d % 2]) x[n] = (float)(i % 40) + col[d % 2] - 20.f, y[n] = 2.f * ((float)(i / 40) + row[d / 2] - cy), upper += y[n++] < 0.f;
            for (int i = 0; i < n; i++) {
                float off = hypotf(x[i], y[i]) - (r * 2.f - 0.3f);
                int near = 0;
                CHECK(fabsf(off) < 0.36f, "%d rows, phase %.2f: a dot of the dark edge is %.2f columns off its circle", size, (double)g.moon, (double)off);
                for (int j = 0; j < n; j++) {
                    float step = hypotf(x[i] - x[j], y[i] - y[j]);
                    near += i != j && step < 1.62f;
                    CHECK(i == j || step > 0.45f, "%d rows, phase %.2f: two dots of the dark edge are only %.2f columns apart", size, (double)g.moon, (double)step);
                }
                CHECK(near >= 1 && near <= 4, "%d rows, phase %.2f: a dot of the dark edge has %d neighbours", size, (double)g.moon, near);
                ends += near == 1;
            }
            CHECK(ends <= 2, "%d rows, phase %.2f: the dark edge is in pieces, %d ends", size, (double)g.moon, ends);
            CHECK(abs(2 * upper - n) <= 3, "%d rows, phase %.2f: %d of %d dots lie above the middle", size, (double)g.moon, upper, n); /* the letters may cover one more below */
            CHECK(fabsf(g.moon - 0.5f) < 0.06f ? !n : n > size || fabsf(g.moon - 0.5f) < 0.16f, "%d rows, phase %.2f: the dark edge has %d dots", size, (double)g.moon, n);
        }
    grove_close(&g);
}

static const Scene *find(const char *name) {
    for (int i = 0; i < grove_scene_count; i++)
        if (!strcmp(grove_scenes[i]->name, name)) return grove_scenes[i];
    abort();
}

/* two drops on an otherwise empty, dry window */
static const Bead *two_drops(Grove *g, Bead a, Bead b, float *size, float *centre) {
    grove_open(g, find("rain"), 100, 30, 3, 0.f);
    Glass *s = g->state;
    s->n = 2, s->bead[0] = a, s->bead[1] = b;
    for (int i = 0; i < 60; i++) { /* three seconds */
        float ra = s->bead[0].r, rb = s->bead[1].r, xa = s->bead[0].x, xb = s->bead[1].x;
        glass_tick(g);
        if (s->n < 2 || s->bead[1].id != b.id) { /* gone into the first; droplets left behind come later in the list */
            *size = sqrtf(ra * ra + rb * rb), *centre = (xa * ra * ra + xb * rb * rb) / (ra * ra + rb * rb) * 100.f;
            return &s->bead[0];
        }
    }
    return NULL;
}

static void rain_tests(void) {
    static Grove g;
    for (int k = 0; k < 60; k++) {
        float r = 0.60f + 0.0195f * (float)k, size = 0.f, centre = 0.f, gap = k & 1 ? 1.f : -1.f;
        Bead a = {.x = 0.505f, .y = 0.20f, .r = 0.9f, .v = 5.f, .hold = 0.7f, .id = 11}, b = {.x = 0.505f + gap * 0.01f, .y = 0.24f, .r = r, .hold = 9.f, .id = 12};
        const Bead *m = two_drops(&g, a, b, &size, &centre);
        CHECK(m, "a running drop passes one of size %.2f in the next column", (double)r);
        if (m) {
            CHECK(fabsf(m->r - fminf(size, GLASS_LARGEST)) < 0.03f, "0.9 and %.2f make %.2f, not %.2f", (double)r, (double)m->r, (double)size);
            CHECK(fabsf((m->x + m->pull) * 100.f - centre) < 0.12f, "merged drop heads for column %.2f, not %.2f", (double)((m->x + m->pull) * 100.f), (double)centre);
        }
        grove_close(&g);
        b.x = 0.505f + gap * 0.05f; /* well clear: each goes its own way */
        CHECK(!two_drops(&g, a, b, &size, &centre), "drops five columns apart merged");
        grove_close(&g);
    }
    /* on a busy window, drops never stay side by side */
    int close = 0;
    grove_open(&g, find("rain"), 100, 30, 5, 1.5f);
    for (int f = 0; f < 3000; f++) {
        grove_frame(&g, 1.0 / 18);
        for (int i = 0; i < 2999; i++) {
            int c = g.cur[i].ch, d = g.cur[i + 1].ch;
            close += i % 100 < 99 && (c == 'o' || c == '0' || c == ')') && (d == 'o' || d == '0' || d == '(');
        }
    }
    CHECK(close <= 3, "drops were drawn side by side %d times in 3000 frames", close);
    grove_close(&g);
}

static void storm_tests(void) {
    static Grove g, dry;
    /* never more than three pulses of light in any one second, however busy the storm */
    int kinds[4] = {0};
    for (uint32_t seed = 1; seed <= 30; seed++) {
        grove_open(&g, &storm_inside, 100, 30, seed, 2.f);
        double last[3] = {-9, -9, -9};
        for (int64_t n = 0; n < 300; n++) {
            Flash f = flash_of(&g, n);
            kinds[f.kind]++;
            CHECK(flash_of(&g, n + 1).at - f.at > 2.4, "seed %u: flash %d overlaps the next", seed, (int)n);
            for (int i = 0; i < f.strokes && f.kind != NOTHING; i++) {
                double at = f.at + (double)f.when[i];
                CHECK(at - last[0] > 1.0, "seed %u: four pulses within %.2f s", seed, at - last[0]);
                last[0] = last[1], last[1] = last[2], last[2] = at;
            }
        }
        grove_close(&g);
    }
    CHECK(kinds[BOLT] > 2000 && kinds[INSIDE] > 2000 && kinds[FAR_OFF] > 800, "some kind of lightning is rare");

    /* between flashes it is exactly the rain scene; during one, clouds appear above the open sky */
    int dark = 0, flashes = 0, high = 0, low = 0;
    bool was = false;
    grove_open(&g, &storm_inside, 100, 30, 7, 1.f);
    grove_open(&dry, find("rain"), 100, 30, 7, 1.f);
    for (int f = 0; f < 18 * 150; f++) {
        grove_frame(&g, 1.0 / 18), grove_frame(&dry, 1.0 / 18);
        int off = 0;
        for (int i = 0; i < 3000; i++) {
            if (g.cur[i].ch == dry.cur[i].ch && g.cur[i].fg == dry.cur[i].fg) continue;
            off++;
            if (g.cur[i].z == 0) *(i < 2000 ? &high : &low) += 1;
        }
        dark += !off, flashes += off && !was, was = off;
    }
    CHECK(flashes >= 12 && flashes <= 24, "%d flashes in 150 s", flashes);
    CHECK(dark > 18 * 150 * 7 / 10, "clouds are visible in %d of %d frames", 18 * 150 - dark, 18 * 150);
    CHECK(high > 20 * low && high > 30000, "light on clouds: %d cells above, %d below", high, low);
    grove_close(&dry);

    /* clouds are drawn in line only, but every puff has a line of its own: a look up through
     * the bank crosses several, not just the base and the crest. Too many look comical. */
    Sky *k = sky_of(&g);
    int columns = 0, crossed = 0, inked = 0, scraps = 0;
    for (int f = 0; f < 60; f++) {
        form_clouds(&g, k, f * 37.0);
        for (int x = 1; x < 99; x++) {
            int lines = 0;
            for (int y = 1; y < 29; y++) {
                const Cell *c = &k->page[y * 100 + x];
                if (c->ch == ' ') continue;
                CHECK(allowed(c->ch) && !strchr("oO0ea8&@=~", c->ch), "a cloud contains U+%04X", c->ch);
                bool alone = true;
                for (int d = 0; d < 9; d++) alone &= d == 4 || c[(d / 3 - 1) * 100 + d % 3 - 1].ch == ' ';
                scraps += alone, lines++;
            }
            columns += lines > 0, crossed += lines, inked += lines;
        }
    }
    CHECK(crossed * 10 > 30 * columns && crossed * 10 < 42 * columns, "%.2f lines in a column of cloud", (double)crossed / columns);
    CHECK(inked < 60 * 3000 / 5 && inked > 60 * 3000 / 20, "clouds ink %.1f%% of the window", (double)inked / 60 / 30);
    CHECK(!scraps, "%d scraps of line", scraps);

    /* the clouds change slowly, but they do change */
    size_t n = (size_t)k->nx * (size_t)k->ny * DEEP;
    uint8_t *first = malloc(n);
    static const double later[] = {0.5, 4.0, 40.0};
    double change[3];
    form_clouds(&g, k, 500.0);
    memcpy(first, k->thick, n);
    double mass = 0;
    for (size_t i = 0; i < n; i++) mass += first[i];
    for (int j = 0; j < 3; j++) {
        form_clouds(&g, k, 500.0 + later[j]);
        change[j] = 0;
        for (size_t i = 0; i < n; i++) change[j] += abs(k->thick[i] - first[i]);
        change[j] /= mass;
    }
    CHECK(change[0] < 0.12 && change[1] > 2.0 * change[0] && change[2] > 0.6, "clouds change by %.2f, %.2f, %.2f in 0.5, 4 and 40 s", change[0], change[1], change[2]);
    free(first);
    grove_close(&g);
}

static void sky_tests(void) {
    /* new, quarter and full moons from the almanac, two of them eclipses, in UTC */
    static const struct {
        double at;
        float phase;
    } known[] = {{947182440, 0.f},     {1706205240, 0.5f}, {1712600460, 0.f},     {1713208380, 0.25f},
                 {1741935300, 0.5f}, {1786556220, 0.f},  {1798075680, 0.5f}};
    for (size_t i = 0; i < sizeof known / sizeof *known; i++) {
        float off = moon_phase(known[i].at) - known[i].phase;
        off -= floorf(off + 0.5f);
        CHECK(fabsf(off) * 29.53f < 0.5f, "moon phase is %.2f days out at %.0f", (double)(off * 29.53f), known[i].at);
    }
    float share = 50.f - 50.f * cosf(moon_phase(1798498440.0) * TAU); /* the evening of 28 December 2026: waning, about 70% */
    CHECK(share > 66.f && share < 76.f && moon_phase(1798498440.0) > 0.5f, "the moon is %.0f%% lit", (double)share);
    float side, full = moon_ink(0.5f, &side);
    CHECK(moon_ink(0.545f, &side) == full && fabsf(side) < 0.2f, "a day past full still looks round");
    CHECK(moon_ink(0.75f, &side) < full * 0.7f && side < -1.f, "the last quarter is half a moon");
    float thin = moon_ink(0.12f, &side);
    CHECK(side > 1.f, "a waxing moon is lit on the right");
    CHECK(moon_ink(0.88f, &side) > 0.f && side < -1.f, "a waning moon is lit on the left");
    CHECK(thin < full * 0.6f, "a crescent is smaller than a full moon");

    moon_edge_tests();

    float ink[8] = {0};
    CHECK(shape_glyph(ink) == ' ', "no light, no letter");
    for (uint32_t i = 0; i < 4000; i++) {
        for (uint32_t k = 0; k < 8; k++) ink[k] = rnd(i, k);
        CHECK(allowed(shape_glyph(ink)) && allowed(tone_glyph(rnd(i, 9))), "shape or tone gives a forbidden glyph");
    }

    /* a ring starts whole, then loses both ink per length and light, until nothing is left */
    static Grove g;
    float ink_before = 1.01f, light_before = 999.f;
    grove_open(&g, grove_scenes[0], 140, 60, 1, 1.f);
    for (int step = 0; step < 6; step++) {
        float r = 10.f + 8.f * (float)step, used = 0.f, whole = 0.f, light = 0.f;
        for (uint32_t s = 0; s < 8; s++) {
            bool part[12] = {false};
            for (int i = 0; i < 140 * 60; i++) g.cur[i] = (Cell){' ', 0, 0};
            ripples(&g, &(Rings){70.f, 30.f, 0.3f, 1.f, 1e6f, 0.f, 1, s}, r); /* the same ring, never ageing */
            for (int i = 0; i < 140 * 60; i++) whole += g.cur[i].ch != ' ', g.cur[i] = (Cell){' ', 0, 0};
            ripples(&g, &(Rings){70.f, 30.f, 0.3f, 1.f, 50.f, 0.f, 1, s}, r);
            for (int i = 0; i < 140 * 60; i++) {
                if (g.cur[i].ch == ' ') continue;
                int c = g.cur[i].fg, red = (c - 16) / 36, green = (c - 16) / 6 % 6, blue = (c - 16) % 6;
                used += 1.f;
                light += c >= 232 ? (float)(c - 232) * 0.2f : (float)red * 1.5f + (float)green * 3.f + (float)blue * 0.6f;
                float a = atan2f(((float)(i / 140) + 0.5f - 30.f) / 0.3f, (float)(i % 140) + 0.5f - 70.f);
                part[imin(11, (int)((a + 3.14160f) / 6.28319f * 12.f))] = true;
            }
            if (step == 0)
                for (int k = 0; k < 12; k++) CHECK(part[k], "a young ring has a gap");
        }
        light = used > 0.f ? light / used : 0.f;
        used /= whole;
        CHECK(step < 2 ? used <= ink_before : used < ink_before, "ring density does not fall at step %d (%.2f after %.2f)", step, (double)used, (double)ink_before);
        CHECK(light < light_before, "ring brightens at step %d (%.2f after %.2f)", step, (double)light, (double)light_before);
        ink_before = used;
        light_before = light;
    }
    CHECK(ink_before == 0.f, "ring never ends");
    grove_close(&g);

    /* the aurora turns from one shape and colour into others, never jumps, and never leaves the sky empty */
    static Cell before[3000];
    for (uint32_t seed = 1; seed <= 6; seed++) {
        float left = 100.f, right = 0.f;
        int seen[3] = {0};
        grove_open(&g, find("aurora"), 100, 30, seed, 1.f);
        for (int t = 0; t < 900; t += 4) {
            int lit = 0, moved = 0, hue[3] = {0};
            float mean = 0.f;
            grove_frame(&g, t ? 4.0 - 1.0 / 12 : 0.0);
            memcpy(before, g.cur, sizeof before);
            grove_frame(&g, 1.0 / 12);
            for (int i = 0; i < 3000; i++) {
                moved += g.cur[i].ch != before[i].ch || g.cur[i].fg != before[i].fg;
                if (g.cur[i].z != 1) continue;
                int c = g.cur[i].fg - 16, red = c / 36, green = c / 6 % 6, blue = c % 6;
                lit++, mean += (float)(i % 100);
                hue[green > red && green >= blue ? 0 : red >= blue ? 1 : 2]++;
            }
            CHECK(lit >= 60, "aurora seed %u is nearly out at %d s (%d cells)", seed, t, lit);
            CHECK(moved < 260, "aurora seed %u jumps at %d s (%d cells)", seed, t, moved);
            mean /= (float)imax(1, lit);
            left = fminf(left, mean), right = fmaxf(right, mean);
            for (int k = 0; k < 3; k++) seen[k] += hue[k] * 5 > lit * 2; /* a good part of the light */
        }
        CHECK(right - left > 15.f, "aurora seed %u hardly changes shape (%.0f to %.0f)", seed, (double)left, (double)right);
        CHECK((seen[0] > 0) + (seen[1] > 0) + (seen[2] > 0) >= 2, "aurora seed %u keeps one colour", seed);
        grove_close(&g);
    }

    /* land hides the sky: from the first ridge down, nothing but the scenery itself is drawn */
    static const char *const with_land[] = {"night", "aurora", "lake", "desert"};
    for (int k = 0; k < 4; k++)
        for (uint32_t seed = 1; seed <= 8; seed++) {
            grove_open(&g, find(with_land[k]), 100, 30, seed * 31u, k == 3 ? 0.f : 2.f); /* a desert without its sand */
            int rows = k == 2 ? 16 : 30, tagged = 0; /* the lake begins below its shore */
            for (int f = 0; f < 40; f++) {
                grove_frame(&g, 7.3);
                for (int x = 0; x < 100; x++) {
                    bool land = false;
                    for (int r = 0; r < rows; r++) {
                        const Cell *b = &g.back[r * 100 + x], *c = &g.cur[r * 100 + x];
                        land |= b->z == GROUND;
                        tagged += land;
                        CHECK(land || (b->ch != '/' && b->ch != '\\') || b->z == 1, "%s: a ridge at %d,%d is not marked as land", with_land[k], x, r);
                        bool snow = k == 1 && b->fg == 66; /* takes on the colour of the aurora */
                        CHECK(!land || (b->z == GROUND && c->ch == b->ch && (c->fg == b->fg || snow)), "%s seed %u: something shines through the land at %d,%d", with_land[k], seed, x, r);
                    }
                }
            }
            CHECK(tagged > 40 * 100, "%s has no land", with_land[k]);
            grove_close(&g);
        }
}

static int inked(const Grove *g, const char *set, int from, int to) { /* cells of these rows whose glyph is in set */
    int n = 0;
    for (int i = from * g->w; i < to * g->w; i++) n += g->cur[i].ch != ' ' && strchr(set, g->cur[i].ch < 0x80 ? g->cur[i].ch : 1) != NULL;
    return n;
}

/* jellyfish, and fireflies over water; sand in the wind */
static void life_tests(void) {
    static Grove g, still;
    /* sand comes in gusts, and in between the air is nearly clear */
    int calm = 0, lulls = 0, gusts = 0, sand = 0;
    for (uint32_t seed = 1; seed <= 6; seed++) {
        bool quiet = false;
        grove_open(&g, find("desert"), 100, 30, seed, 1.f), grove_open(&still, find("desert"), 100, 30, seed, 0.f);
        for (int f = 0; f < 600; f++) {
            int n = 0;
            grove_frame(&g, 1.0), grove_frame(&still, 1.0);
            for (int i = 0; i < 3000; i++) n += memcmp(&g.cur[i], &still.cur[i], 3) != 0;
            if (n < 16 && !quiet) quiet = true, lulls++;
            if (n > 22) quiet = false;
            sand += n, calm += quiet, gusts += n > 45;
        }
        grove_close(&g), grove_close(&still);
    }
    CHECK(sand > 3600 * 20 && sand < 3600 * 36, "%d cells of sand in the air", sand / 3600);
    CHECK(calm > 3600 / 4 && calm > lulls * 12 && gusts > 360, "in an hour of desert %d lulls last %d seconds, gusts %d", lulls, calm, gusts);

    /* there is always a jellyfish in view, among particles of dark grey and the darkest blue */
    int grey = 0, blue = 0, vivid = 0;
    for (uint32_t seed = 1; seed <= 12; seed++) {
        int least = 3000;
        grove_open(&g, find("deep"), 100, 30, seed, 1.f);
        for (int f = 0; f < 400; f++) {
            grove_frame(&g, 2.0);
            least = imin(least, inked(&g, "\\/|()", 0, 30));
            for (int i = 0; i < 3000; i++) {
                int c = g.cur[i].fg;
                grey += c == 235 || c == 239, blue += c == 17, vivid += (c > 17 && c < 22) || (c > 24 && c < 28); /* 24 and 237 are in the jellyfish */
            }
        }
        CHECK(least >= 12, "deep seed %u: only %d strokes of jellyfish at one moment", seed, least);
        grove_close(&g);
    }
    CHECK(!vivid && blue > 4800 * 20 && grey > 4800 * 10, "in deep %d cells are grey, %d dark blue and %d a brighter blue", grey / 4800, blue / 4800, vivid);

    /* reeds stay below the tops of the trees behind them, except for a few tall ones at both sides */
    static const int sizes[][2] = {{100, 30}, {120, 30}, {80, 24}, {200, 60}};
    for (uint32_t k = 0; k < 40; k++) {
        const int w = sizes[k % 4][0], h = sizes[k % 4][1];
        grove_open(&g, find("fireflies"), w, h, k * 7u + 1u, 1.f);
        int top[2] = {h, h};
        for (int f = 0; f < 20; f++) {
            int high = 0;
            grove_frame(&g, 7.0);
            for (int x = 0; x < w; x++) {
                bool above = true, middle = x * 20 >= w * 7 && x * 20 < w * 13;
                for (int y = 0; y < h; y++) {
                    int c = g.cur[y * w + x].fg; /* some stars have the colour of the heads, 137 */
                    bool stalk = c == 64 || c == 65 || c == 107 || c == 150;
                    above &= g.back[y * w + x].z != GROUND;
                    high += middle && above && (stalk || c == 94 || c == 180 || g.cur[y * w + x].ch == '#');
                    if (stalk && !middle) top[x * 2 > w] = imin(top[x * 2 > w], y);
                }
            }
            CHECK(!high, "fireflies seed %u at %dx%d: %d cells of reeds above the trees", k * 7u + 1u, w, h, high);
        }
        CHECK(top[0] * 2 < h && top[1] * 2 < h, "fireflies seed %u at %dx%d: no tall reed at one side (rows %d and %d)", k * 7u + 1u, w, h, top[0], top[1]);
        grove_close(&g);
    }

    /* a stroke of a reed fades across to the next column, it rarely appears or vanishes at once */
    static Cell was[3000];
    int sudden = 0, faint = 0;
    for (uint32_t seed = 1; seed <= 6; seed++) {
        grove_open(&g, find("fireflies"), 100, 30, seed, 1.f);
        grove_frame(&g, 9.0);
        for (int f = 0; f < 400; f++) {
            memcpy(was, g.cur, sizeof was);
            grove_frame(&g, 1.0 / 18);
            for (int i = 1600; i < 3000; i++) {
                bool full = (g.cur[i].fg == 64 || g.cur[i].fg == 65) && g.cur[i].ch != ' ', before = (was[i].fg == 64 || was[i].fg == 65) && was[i].ch != ' ';
                sudden += (full && was[i].ch == ' ') || (before && g.cur[i].ch == ' ');
                faint += (full && was[i].ch == g.cur[i].ch && !before) || (before && was[i].ch == g.cur[i].ch && !full);
            }
        }
        grove_close(&g);
    }
    CHECK(faint > sudden * 20, "strokes of reeds came or went at once %d times, faded %d times", sudden, faint);

    /* the reeds move in gusts and stand still in between; a light may pass in front of them */
    for (uint32_t seed = 1; seed <= 8; seed++) {
        int moving = 0, rest = 0, longest = 0, came = 0, least = 3000;
        grove_open(&g, find("fireflies"), 100, 30, seed, 1.f);
        for (int s = 0; s < 480; s++) {
            int n = 0;
            memcpy(was, g.cur, sizeof was);
            grove_frame(&g, 1.0);
            for (int i = 1600; i < 3000; i++) {
                const int now = g.cur[i].ch, then = was[i].ch;
                n += now != then && strchr("|/\\ ", now < 0x80 ? now : 1) && strchr("|/\\ ", then < 0x80 ? then : 1);
            }
            if (n > 6 && rest > 2) came++;
            rest = n > 6 ? 0 : rest + 1;
            moving += n > 6, longest = imax(longest, rest), least = imin(least, n);
        }
        CHECK(moving > 480 / 4 && moving < 480 * 6 / 10 && came >= 12 && longest < 45 && !least, "fireflies seed %u: %d gusts in 8 minutes, reeds move for %d s, stand still for up to %d s", seed, came, moving, longest);
        grove_close(&g);
    }

    /* lights are mirrored in the water, never in the sky, and mostly in dark grey */
    int mirrored = 0, dark = 0, yellow = 0;
    for (uint32_t seed = 1; seed <= 6; seed++) {
        grove_open(&g, find("fireflies"), 100, 30, seed, 1.f);
        for (int f = 0; f < 200; f++) {
            grove_frame(&g, 1.3);
            CHECK(!inked(&g, "~", 0, 15), "fireflies seed %u: a reflection above the shore", seed);
            mirrored += inked(&g, "~", 16, 30) > 0;
            for (int i = 1600; i < 3000; i++)
                if (g.cur[i].ch == '~') dark += g.cur[i].fg >= 235 && g.cur[i].fg <= 237, yellow += g.cur[i].fg == 58;
        }
        grove_close(&g);
    }
    CHECK(mirrored > 6 * 200 * 9 / 10, "reflections in only %d of 1200 frames", mirrored);
    CHECK(yellow > dark / 20 && yellow < dark / 4, "reflections have %d dark grey cells and %d yellow ones", dark, yellow);
}

/* Every beat of a jellyfish throws the particles under it down. Nothing ever jumps. */
static void water_tests(void) {
    static Grove g;
    static float x[2][400], y[2][400];
    static int lap[2][400];
    Beat beat[BEATS];
    double under = 0, beside = 0;
    int down = 0, still = 0;
    grove_open(&g, &deep_inside, 100, 30, 7, 1.f);
    int n = how_many_motes(&g);
    for (int c = 0; c < 400; c++) {
        Pose p;
        int k = how_many(&g) - 1 - c % 2;
        Jelly j = jelly_at(&g, k, c * 5.0, &p);
        double start = (floor(c * 5.0 / j.period + j.first) - j.first) * j.period;
        jelly_at(&g, k, start, &p);
        if (p.y < 4.f || p.y > 24.f) continue;
        for (int s = 0; s < 2; s++) { /* as the bell begins to close, and once it has risen */
            g.t = start + s * 0.45 * j.period;
            int beats = recent_beats(&g, beat);
            for (int i = 0; i < n; i++) {
                Mote m = mote_at(&g, i);
                stir(&g, beat, beats, &m, &x[s][i], &y[s][i]), lap[s][i] = m.lap;
            }
        }
        for (int i = 0; i < n; i++) {
            float u = fabsf(x[0][i] - p.x) / p.size, v = (y[0][i] - p.y) / (p.size * 0.5f);
            if (lap[0][i] != lap[1][i] || v < 0.f || v > 1.f) continue;
            if (u < 0.5f) under += y[1][i] - y[0][i], down++;
            else if (u > 1.4f && u < 2.2f) beside += y[1][i] - y[0][i], still++;
        }
    }
    CHECK(down > 50 && under / down > 1.2 && under / down < 4.0, "a beat moves %d particles under the bell by %.2f rows", down, under / down);
    CHECK(still > 50 && fabs(beside / still) < 0.6, "a beat moves %d particles beside the bell by %.2f rows", still, beside / still);

    float leap = 0.f;
    int seen = 0, frames = 14 * 900;
    for (int f = 0; f < frames; f++) {
        g.t = 100.0 + f / 14.0;
        int beats = recent_beats(&g, beat), a = f & 1, b = !a, some = 0;
        for (int i = 0; i < n; i++) {
            Mote m = mote_at(&g, i);
            stir(&g, beat, beats, &m, &x[a][i], &y[a][i]), lap[a][i] = m.lap;
            float dx = fabsf(x[a][i] - x[b][i]);
            if (f && lap[a][i] == lap[b][i] && dx < 90.f) leap = fmaxf(leap, fmaxf(dx * 0.5f, fabsf(y[a][i] - y[b][i])));
        }
        for (int i = 0; i < 3000; i++) g.cur[i] = (Cell){' ', 0, 0};
        bubbles(&g);
        for (int i = 0; i < 3000; i++) some += g.cur[i].ch != ' ';
        seen += some > 0;
        CHECK(some <= 12, "%d bubbles at once", some);
    }
    CHECK(leap < 0.4f, "a particle jumps by %.2f rows", (double)leap);
    CHECK(seen > frames / 5 && seen < frames * 7 / 10, "bubbles are in sight in %d of %d frames", seen, frames);

    /* followed from the ground to the top, every bubble rises evenly and turns without a kink */
    int trains = 0;
    for (int64_t t = 1; t < 60; t++)
        for (int i = 0; i < 5; i++) {
            float at[3][2], size, turn = 0.f, slow = 9.f, quick = 0.f;
            int got = 0;
            for (int f = 0; f < 14 * 50; f++) {
                g.t = (double)t * TRAIN + f / 14.0;
                if (!bubble_at(&g, t, i, &at[2][0], &at[2][1], &size)) continue;
                if (++got > 1) slow = fminf(slow, at[1][1] - at[2][1]), quick = fmaxf(quick, at[1][1] - at[2][1]);
                if (got > 2) turn = fmaxf(turn, fabsf(at[2][0] - 2.f * at[1][0] + at[0][0]));
                memcpy(at[0], at[1], sizeof at[0]), memcpy(at[1], at[2], sizeof at[1]);
            }
            if (!got) continue;
            trains += !i;
            CHECK(slow > 0.08f && quick < 0.18f, "bubble %d of train %d rises by %.3f to %.3f rows a frame", i, (int)t, (double)slow, (double)quick);
            CHECK(turn < 0.03f && at[1][1] < 0.f, "bubble %d of train %d turns by %.3f and ends at row %.1f", i, (int)t, (double)turn, (double)at[1][1]);
        }
    CHECK(trains > 30, "only %d trains of bubbles in 59", trains);
    grove_close(&g);
}

static int channel(int colour, int k) { /* red, green or blue of one of the 256 colours */
    static const int level[] = {0, 95, 135, 175, 215, 255}, step[] = {36, 6, 1};
    return colour < 16 ? 0 : colour >= 232 ? 8 + 10 * (colour - 232) : level[(colour - 16) / step[k] % 6];
}

static int bright(int colour) { return channel(colour, 0) * 2 + channel(colour, 1) * 5 + channel(colour, 2); }

/* what light does to snow, rock and water, and rings to the lily pads */
static void light_tests(void) {
    static const char *const range[] = {"lake", "night"};
    static Grove g;
    static Cell was[3000];
    int slope[2][4] = {{0}}; /* of each range: brightness and number of slopes in the light, then in the shade */
    for (uint32_t seed = 1; seed <= 6; seed++) {
        /* the aurora colours the snow, but only faintly */
        bool seen[256] = {0};
        int colours = 0;
        grove_open(&g, find("aurora"), 100, 30, seed, 1.f);
        for (int f = 0; f < 300; f++) {
            grove_frame(&g, 2.0);
            for (int i = 0; i < 3000; i++)
                if (g.back[i].z == GROUND && g.back[i].fg == 66 && !seen[g.cur[i].fg]) seen[g.cur[i].fg] = true, colours++;
        }
        CHECK(colours >= 3, "aurora seed %u: the snow only took %d colours", seed, colours);
        for (int c = 16; c < 256; c++)
            for (int k = 0; seen[c] && k < 3; k++) CHECK(abs(channel(c, k) - channel(66, k)) <= 40, "aurora seed %u: colour %d is too strong for the snow", seed, c);
        grove_close(&g);

        /* mountains to the right of the moon are brighter on their left slopes, those lit from the left always */
        for (int k = 0; k < 2; k++) {
            grove_open(&g, find(range[k]), 120, 30, seed, 1.f);
            for (int i = 0; i < 120 * (k ? 24 : 11); i++) { /* above the trees */
                const Cell *c = &g.back[i];
                if (k && c->z == 0 && c->ch != ' ') CHECK(c->fg == 236 || c->fg == 239, "night seed %u: the river of stars is too bright, colour %d", seed, c->fg);
                if (c->z != GROUND || c->fg == 23 || c->fg == 0 || (!k && i % 120 < 58)) continue;
                if (c->ch == '/') slope[k][0] += bright(c->fg), slope[k][1]++;
                if (c->ch == '\\') slope[k][2] += bright(c->fg), slope[k][3]++;
            }
            grove_close(&g);
        }

        /* still water never takes a strong blue from the land; rings are tagged 7 */
        grove_open(&g, find("lake"), 100, 30, seed, 1.f);
        for (int f = 0; f < 200; f++) {
            grove_frame(&g, 0.7);
            for (int i = 16 * 100; i < 3000; i++) {
                const Cell *c = &g.cur[i];
                CHECK(c->ch == ' ' || c->z == 7 || channel(c->fg, 2) - channel(c->fg, 0) <= 40, "lake seed %u: colour %d in the water is too blue", seed, c->fg);
            }
        }
        grove_close(&g);

        /* lily pads lie still: only a ring that passes moves one */
        int rim = 0, moved = 0;
        grove_open(&g, find("pond"), 100, 30, seed, 1.f);
        for (int f = 0; f < 600; f++) {
            grove_frame(&g, 1.0 / 12);
            for (int i = 0; f && i < 3000; i++)
                if (was[i].fg == 65 || was[i].fg == 71) rim++, moved += g.cur[i].ch != was[i].ch;
            memcpy(was, g.cur, sizeof was);
        }
        CHECK(moved * 100 < rim, "pond seed %u: %d of %d rim cells changed from one frame to the next", seed, moved, rim);
        for (int i = 0; i < 3000; i++) CHECK(g.cur[i].fg != 23, "pond seed %u: a teal rim", seed);
        grove_close(&g);
    }
    for (int k = 0; k < 2; k++) {
        int lit = slope[k][0] / imax(1, slope[k][1]), shaded = slope[k][2] / imax(1, slope[k][3]);
        CHECK(lit * 10 > shaded * 13, "%s: slopes in the light are not clearly brighter (%d, %d)", range[k], lit, shaded);
    }
}

/* the phase of the moon rules how bright the land is, and where its light lies on the water */
static void phase_tests(void) {
    static const float PHASE[] = {0.12f, 0.19f, 0.25f, 0.34f, 0.50f, 0.66f, 0.75f, 0.81f, 0.88f}; /* thin, waxing, full, waning, thin */
    static const char *const moonlit[] = {"lake", "ocean", "desert"};
    static Grove g;
    for (int k = 0; k < 3; k++) {
        float land[9] = {0}, path[9] = {0}, glint[9] = {0}, disc[9] = {0}, half = 0.f;
        int slope[4] = {0}; /* brightness and number of slopes towards the moon, then of the others */
        for (int i = 0; i < 9; i++) {
            grove_moon = PHASE[i];
            float letters = 0.f, column = 0.f, right = 0.f, n = 0.f;
            for (uint32_t seed = 1; seed <= 5; seed++) {
                grove_open(&g, find(moonlit[k]), 100, 30, seed * 7u, 1.f);
                float side = moon_side(&g), full = moon_light(&g);
                CHECK(i == 4 ? side == 0.f && full == 1.f && moon_power(&g) == 1.f : (side > 0.f) == (i < 4) && fabsf(fabsf(side) - (1.f - full)) < 1e-4f && moon_power(&g) < 1.f, "phase %.2f: light %.2f, side %.2f", (double)PHASE[i], (double)full, (double)side);
                for (int c = 0; c < 3000; c++) {
                    const Cell *b = &g.back[c];
                    if (b->z == 1 && b->ch != ' ' && b->fg != MOON_EDGE) letters += 1.f, column += (float)(c % 100) + 0.5f, right = fmaxf(right, (float)(c % 100) + 1.f);
                    if (b->z == GROUND && b->ch != ' ') land[i] += (float)bright(b->fg);
                }
                for (int x = 45; k == 2 && i == 4 && x < 95; x++) { /* the skyline, to the right of the moon */
                    int row[3] = {30, 30, 30};
                    for (int j = 0; j < 3; j++)
                        for (int r = 29; r >= 0; r--)
                            if (g.back[r * 100 + x + 4 * (j - 1)].z == GROUND && g.back[r * 100 + x + 4 * (j - 1)].ch != ' ') row[j] = r;
                    if (row[0] == row[2]) continue;
                    int s = row[0] > row[2] ? 0 : 2;
                    slope[s] += bright(g.back[row[1] * 100 + x].fg), slope[s + 1]++;
                }
                for (int f = 0; k < 2 && f < 80; f++) {
                    grove_frame(&g, 1.7);
                    for (int c = 0; c < 3000; c++)
                        if (g.cur[c].ch == '=') path[i] += (float)(c % 100) + 0.5f, n += 1.f, glint[i] += (float)bright(g.cur[c].fg);
                }
                grove_close(&g);
            }
            disc[i] = column / letters;
            if (i == 4) half = right - disc[i];
            if (k < 2) path[i] /= n;
        }
        for (int i = 0; i < 9 && k < 2; i++) {
            CHECK(fabsf(path[i] - disc[i]) < 1.5f, "%s, phase %.2f: the light on the water lies %.1f columns beside the lit part of the moon", moonlit[k], (double)PHASE[i], (double)(path[i] - disc[i]));
            CHECK(i == 4 || (i < 4 ? path[i] - path[4] : path[4] - path[i]) > half * 0.08f, "%s, phase %.2f: the light on the water is on the wrong side, %.1f columns", moonlit[k], (double)PHASE[i], (double)(path[i] - path[4]));
            CHECK(i == 0 || i == 5 || (i < 5 ? glint[i] > glint[i - 1] : glint[i] < glint[i - 1]), "%s, phase %.2f: the light on the water does not follow the moon", moonlit[k], (double)PHASE[i]);
        }
        for (int i = 1; i < 9 && k != 1; i++)
            CHECK(i < 5 ? land[i] > land[i - 1] : land[i] < land[i - 1], "%s, phase %.2f: the land does not follow the moon, %.0f after %.0f", moonlit[k], (double)PHASE[i], (double)land[i], (double)land[i - 1]);
        if (k == 2) {
            int lit = slope[0] / imax(1, slope[1]), shaded = slope[2] / imax(1, slope[3]);
            CHECK(slope[1] > 40 && slope[3] > 40 && lit * 10 > shaded * 12, "desert: dunes are not clearly brighter towards the moon (%d of %d, %d of %d)", lit, slope[1], shaded, slope[3]);
        }
    }
    grove_moon = 0.5f;
}

/* The quick ways to work something out give exactly what the plain ones do. */
static void shortcut_tests(void) {
    Near two = {0};
    Near1 one = {0};
    for (uint32_t i = 0; i < 40000; i++) {
        uint32_t seed = 5u + i / 900u % 3u;
        double far = i < 20000 ? 0.0 : 3e6, x = far + (double)rndr(i / 7u, 1, -9.f, 9.f) + (double)(i % 7u) * 0.11, y = (double)rndr(i / 50u, 2, -9.f, 9.f);
        CHECK(noise2_near(&two, x, y, seed) == noise2(x, y, seed), "noise2_near differs at %f, %f", x, y);
        CHECK(noise1_near(&one, x, seed) == noise1(x, seed), "noise1_near differs at %f", x);
    }
    static float x[700], fast[700];
    for (uint32_t k = 0; k < 400; k++) {
        NoiseRow row, plain;
        int count = 1 + (int)(rnd(k, 3) * 699.f);
        float from = rndr(k, 4, -40.f, 40.f), step = rndr(k, 5, -0.4f, 0.4f) * (k % 40 ? 1.f : 9.f);
        noise_row(&row, (double)rndr(k, 6, -99.f, 99.f), k);
        plain = row;
        for (int i = 0; i < count; i++) x[i] = from + (float)i * step;
        noise_fill(&row, x, fast, count);
        for (int i = 0; i < count; i++) CHECK(fast[i] == noise_at(&plain, x[i]), "noise_fill differs in row %u at %d of %d", k, i, count);
        double y = (double)rndr(k, 7, -99.f, 99.f);
        noise2_fill(x, y, k, fast, count);
        for (int i = 0; i < count; i++) CHECK(fast[i] == noise2((double)x[i], y, k), "noise2_fill differs in row %u at %d of %d", k, i, count);
    }
    int shown = 0, passed = 0;
    for (uint32_t k = 0; k < 3000; k++) { /* noise2_high may only pass over what stays below */
        Near near = {0};
        double wide = (double)rndr(k, 1, 0.02f, 0.4f) * (k % 50 ? 1.0 : 8.0), from = (double)rndr(k, 2, -50.f, 50.f), y = (double)rndr(k, 3, -50.f, 50.f);
        float least = rndr(k, 4, 0.2f, 0.9f);
        for (int i = 0, next = -1; i < 100; i++) {
            if (i > next) next = noise2_high(&near, i, 100, wide, from, y, k, least);
            float v = noise2(i * wide + from, y, k);
            CHECK(i == next || v <= least, "noise2_high passes over %f, which is above %f", (double)v, (double)least);
            shown += v > least, passed += i != next;
        }
    }
    CHECK(shown > 5000 && passed > 150000, "noise2_high: %d of 300000 above, %d passed over", shown, passed);
}

/* Every cell of an outline by its definition: nothing outside, blank or untouched inside, a line between. */
typedef struct {
    const Field *f;
    bool seen[90][300];
} Outlined;
static int outlined(void *ctx, int x, int y, float nx, float ny) {
    Outlined *o = ctx;
    const float *a = field_at(o->f, x - o->f->x0, y - o->f->y0), *b = field_at(o->f, x - o->f->x0, y - o->f->y0 + 1);
    float level = 0.1f, p = a[0] - level, q = a[1] - level, r = b[0] - level, s = b[1] - level;
    CHECK(nx == (q + s) - (p + r) && ny == (r + s) - (p + q), "contour looks the wrong way at %d, %d", x, y);
    o->seen[y][x] = true;
    return x % 11 ? 100 + x % 7 : -1;
}
static void contour_tests(void) {
    static Grove g;
    static float v[340 * 100];
    static Outlined o;
    int lines = 0, blanks = 0, left = 0;
    for (uint32_t k = 0; k < 240; k++) {
        int w = 1 + (int)(rnd(k, 1) * 299.f), h = 1 + (int)(rnd(k, 2) * 89.f);
        grove_open(&g, grove_scenes[0], w, h, 1, 1.f);
        Field f = {.x0 = (int)rndr(k, 3, -30.f, 30.f), .y0 = (int)rndr(k, 4, -9.f, 9.f), .w = 1 + (int)(rnd(k, 5) * 320.f), .h = 1 + (int)(rnd(k, 6) * 90.f), .v = v};
        double fine = k % 5 ? (double)rndr(k, 7, 0.02f, 0.3f) : 1.7;
        for (int j = 0; j <= f.h; j++)
            for (int i = 0; i <= f.w; i++) *field_at(&f, i, j) = noise2(i * fine, j * fine * 2.0, k);
        bool fill = k & 1;
        for (int i = 0; i < w * h; i++) g.cur[i] = (Cell){'x', 7, 3};
        g.z = 5;
        memset(&o, 0, sizeof o);
        o.f = &f;
        contour(&g, &f, 0.1f, 1, fill, outlined, &o);
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) {
                Cell c = g.cur[y * w + x];
                int i = x - f.x0, j = y - f.y0, in = 0;
                bool there = i >= 0 && i < f.w && j >= 0 && j < f.h;
                if (there) in = (*field_at(&f, i, j) > 0.1f) + (*field_at(&f, i + 1, j) > 0.1f) + (*field_at(&f, i, j + 1) > 0.1f) + (*field_at(&f, i + 1, j + 1) > 0.1f);
                bool blank = c.ch == ' ' && c.z == 5, same = c.ch == 'x' && c.fg == 7 && c.z == 3, line = c.ch != 'x' && c.fg == 100 + x % 7 && c.z == 5;
                bool right = in == 0 ? same : in == 4 ? (fill ? blank : same) : !o.seen[y][x] ? (fill && in > 1 ? blank : same) : x % 11 ? line : fill ? blank : same;
                CHECK(right && (in % 4 || !o.seen[y][x]), "contour: cell %d, %d of field %u with %d corners inside is '%c'", x, y, k, in, c.ch);
                lines += line, blanks += blank, left += same;
            }
        grove_close(&g);
    }
    CHECK(lines > 20000 && blanks > 100000 && left > 100000, "contour: %d lines, %d blanks, %d left alone", lines, blanks, left);
}

/* After a change of size a scene looks as if it had been opened at that size: nothing old is kept. */
static void resized_tests(void) {
    static const int size[][2] = {{61, 17}, {200, 60}, {34, 46}, {120, 30}, {100, 30}};
    for (int i = 0; i < grove_scene_count; i++) {
        const Scene *s = grove_scenes[i];
        if (s->state_size) continue; /* rain on the glass remembers */
        static Grove g, fresh;
        grove_open(&g, s, 100, 30, 9, 1.f);
        grove_frame(&g, 40.0);
        for (int k = 0; k < 5; k++) {
            int w = size[k][0], h = size[k][1];
            grove_resize(&g, w, h);
            grove_open(&fresh, s, w, h, 9, 1.f);
            fresh.t = g.t;
            for (int f = 0; f < 3; f++) grove_frame(&g, 0.1), grove_frame(&fresh, 0.1);
            CHECK(!memcmp(g.cur, fresh.cur, sizeof *g.cur * (size_t)(w * h)), "%s differs after a change to %dx%d", s->name, w, h);
            grove_close(&fresh);
        }
        grove_close(&g);
    }
}

/* Frames too long to arrive in one piece are marked as one update, short ones only on request. */
static size_t frame_bytes;
static int frame_calls, frame_begins, frame_ends;
static bool to_count(void *ctx, const char *p, size_t n) {
    (void)ctx;
    for (size_t i = 0; i + 8 <= n; i++) frame_begins += !memcmp(p + i, "\x1b[?2026h", 8), frame_ends += !memcmp(p + i, "\x1b[?2026l", 8);
    if (n >= 8 && frame_begins) CHECK(frame_calls || !memcmp(p, "\x1b[?2026h", 8), "a frame does not begin with its mark");
    frame_bytes += n, frame_calls++;
    return true;
}
static void mark_tests(void) {
    static Output o;
    int large = 0, small = 0;
    for (int sync = 0; sync < 2; sync++)
        for (int i = 0; i < grove_scene_count; i++) {
            static Grove g;
            grove_open(&g, grove_scenes[i], i % 3 ? 100 : 300, i % 3 ? 30 : 90, 5, 1.f);
            output_init(&o, COLOR_256, false, sync, to_count, NULL);
            for (int f = 0; f < 60; f++) {
                frame_bytes = 0, frame_calls = frame_begins = frame_ends = 0;
                grove_frame(&g, 0.05);
                output_frame(&o, &g);
                int marks = frame_begins;
                CHECK(marks == frame_ends && marks <= 1, "%s: %d marks before and %d after a frame", grove_scenes[i]->name, marks, frame_ends);
                CHECK(marks == (frame_bytes > 0 && (sync || frame_bytes > 2048u)), "%s: %d marks on a frame of %zu bytes", grove_scenes[i]->name, marks, frame_bytes);
                large += frame_bytes > 2048u, small += frame_bytes > 0 && frame_bytes <= 2048u;
            }
            output_close(&o);
            grove_close(&g);
        }
    CHECK(large > 200 && small > 200, "%d large and %d small frames", large, small);
}

/* A scene may ask for fewer frames while nothing in it is quick, but never while something is. */
static void rest_tests(void) {
    static const char *const name[] = {"night"};
    for (int n = 0; n < (int)(sizeof name / sizeof *name); n++) {
        static Grove g;
        const Scene *s = NULL;
        for (int i = 0; i < grove_scene_count; i++)
            if (!strcmp(grove_scenes[i]->name, name[n])) s = grove_scenes[i];
        grove_open(&g, s, 100, 30, 7, 1.f);
        int quick = 0, slow = 0, missed = 0;
        for (int f = 0; f < 9000; f++) {
            grove_frame(&g, 1.0 / (g.fps ? g.fps : s->fps)); /* as the program does it */
            bool event = false;
            for (int i = 0; i < 3000 && !event; i++) {
                event = g.cur[i].ch != g.back[i].ch && g.cur[i].fg == 231; /* the head of a meteor */
            }
            CHECK(g.fps <= s->fps && g.fps >= 5, "%s asks for %d frames per second", s->name, g.fps);
            missed += event && g.fps != s->fps;
            event ? quick++ : (slow += g.fps < s->fps);
        }
        CHECK(!missed, "%s rests during %d of %d quick frames", s->name, missed, quick);
        CHECK(quick > 20 && slow > 2000, "%s: %d quick frames, %d at rest", s->name, quick, slow);
        grove_close(&g);
    }
}

/* Where a text stands on a canvas, as whole words; false if it does not. */
static bool find_text(const Grove *g, const char *s, int *x, int *y) {
    int n = (int)strlen(s);
    for (int j = 0; j < g->h; j++)
        for (int i = 0; i + n <= g->w; i++) {
            int k = 0;
            while (k < n && g->cur[j * g->w + i + k].ch == (unsigned char)s[k]) k++;
            int next = i + n < g->w ? g->cur[j * g->w + i + n].ch : ' ';
            if (k == n && !(next >= 'a' && next <= 'z')) {
                *x = i, *y = j;
                return true;
            }
        }
    return false;
}

static void choose(int k) { /* tile k */
    launcher_key(100, 30, (Key){.code = KEY_HOME});
    for (int i = 0; i < k; i++) launcher_key(100, 30, (Key){.code = KEY_RIGHT});
}

static void launcher_tests(void) {
    enum { TILES = 16 };
    static Grove g, big;
    const char *name[TILES];
    int x, y, bx, by;
    for (int k = 0; k < TILES; k++) choose(k), name[k] = launcher_name();
    choose(TILES);
    CHECK(launcher_name() == name[0], "after the last tile comes the first");
    for (int i = 0; i < grove_scene_count; i++) {
        int found = 0;
        for (int k = 0; k < TILES; k++) found += !strcmp(name[k], grove_scenes[i]->name);
        CHECK(found == 1, "%s has %d tiles", grove_scenes[i]->name, found);
    }

    /* at every size: the chosen name is there, marked, and a click on any name in view plays it */
    grove_open(&g, &launcher, 10, 10, 1, 1.f);
    for (int w = 1; w <= 240; w += w < 64 ? 1 : 11)
        for (int h = 1; h <= 70; h += h < 34 ? 1 : 6) {
            int k = (w * 7 + h) % TILES;
            choose(k);
            grove_resize(&g, w, h);
            grove_frame(&g, 0);
            for (int i = 0; i < w * h; i++) CHECK(allowed(g.cur[i].ch), "launcher %dx%d: glyph U+%04X", w, h, g.cur[i].ch);
            if (w < 11) continue;
            char mark[32];
            snprintf(mark, sizeof mark, "[ %s ]", name[k]);
            bool tiles = find_text(&g, mark, &x, &y);
            snprintf(mark, sizeof mark, ">%s", name[k]);
            CHECK(tiles || find_text(&g, mark, &x, &y), "launcher %dx%d does not mark %s", w, h, name[k]);
            CHECK(tiles || !((w >= 51 && h >= 19) || (w >= 103 && h >= 11) || (w >= 25 && h >= 35)), "launcher %dx%d has room for tiles", w, h);
            for (int i = 0; i < TILES - 1; i++) {
                if (!find_text(&g, name[i], &x, &y)) {
                    CHECK(!tiles && h < 18, "launcher %dx%d lacks %s", w, h, name[i]);
                    continue;
                }
                choose(k); /* a list scrolls with the choice */
                Choice c = launcher_key(w, h, (Key){KEY_CLICK, x, y - (tiles && h > 1 ? 2 : 0)});
                CHECK(c == PLAY && launcher_name() == name[i], "launcher %dx%d: a click on %s plays %s", w, h, name[i], launcher_name());
            }
        }
    choose(3);
    CHECK(launcher_key(100, 30, (Key){KEY_CLICK, 0, 29}) == STAY && launcher_name() == name[3], "a click beside the tiles");
    CHECK(launcher_key(100, 30, (Key){KEY_POINT, 30, 5}) == STAY && launcher_name() == name[1], "pointing chooses without playing");

    /* a small tile shows the middle of the same picture */
    static const int size[][4] = {{100, 30, 20, 4}, {120, 30, 25, 4}, {80, 24, 15, 3}}; /* window, picture */
    grove_open(&big, &launcher, 200, 50, 1, 1.f);
    choose(TILES - 1);
    grove_frame(&big, 0);
    for (int s = 0; s < 3; s++) {
        int pw = size[s][2], ph = size[s][3];
        grove_resize(&g, size[s][0], size[s][1]);
        grove_frame(&g, 0);
        for (int k = 0; k < TILES; k++) {
            int n = (int)strlen(name[k]), wrong = 0;
            if (!find_text(&g, name[k], &x, &y) || !find_text(&big, name[k], &bx, &by)) continue;
            x -= (pw + 4 - n) / 2 - 2, y -= ph;
            bx -= (32 - n) / 2 - 2 - (28 - pw) / 2, by -= 4;
            for (int j = 0; j < ph; j++)
                for (int i = 0; i < pw; i++) wrong += memcmp(cell_at(&g, x + i, y + j), cell_at(&big, bx + i, by + j), 3) != 0;
            CHECK(!wrong, "%s: %d cells of the picture differ at %dx%d", name[k], wrong, size[s][0], size[s][1]);
        }
    }
    /* chosen it is the same picture, only brighter: the others are about 30% darker */
    grove_resize(&g, 100, 30);
    for (int k = 0; k < TILES; k++) {
        static Cell dim[20 * 4];
        int sum[2] = {0}, changed = 0, same = 0;
        for (int on = 0; on < 2; on++) {
            choose(on ? k : k + 1);
            grove_frame(&g, 0);
            if (!find_text(&g, name[k], &x, &y)) {
                CHECK(false, "%s has no name", name[k]);
                break;
            }
            x -= (24 - (int)strlen(name[k])) / 2 - 2, y -= 4;
            for (int i = 0; i < 20 * 4; i++) {
                Cell c = *cell_at(&g, x + i % 20, y + i / 20);
                if (c.ch != ' ') sum[on] += bright(c.fg);
                if (!on) dim[i] = c;
                else if (c.ch != dim[i].ch) changed++;
                else if (c.ch != ' ' && bright(c.fg) <= bright(dim[i].fg)) same++;
            }
        }
        int part = 100 * sum[0] / imax(1, sum[1]);
        CHECK(!changed && !same, "%s: %d cells change when it is chosen, %d do not get brighter", name[k], changed, same);
        CHECK(part >= 60 && part <= 80, "%s has %d%% of its brightness while another tile is chosen", name[k], part);
    }
    /* its moon is lit from the side tonight's is */
    for (int k = 0; k < 2; k++) {
        grove_moon = k ? 0.75f : 0.25f;
        grove_resize(&big, 200, 50);
        grove_frame(&big, 0);
        find_text(&big, "8oc@@8", &x, &y);
        CHECK((cell_at(&big, x, y)->fg == 144) == (k == 1) && (cell_at(&big, x + 5, y)->fg == 144) == (k == 0), "phase %.2f of the small moon", (double)grove_moon);
    }
    grove_moon = 0.5f;
    grove_close(&big);

    /* settings: a page of their own, which Esc closes */
    choose(TILES - 1);
    CHECK(launcher_key(100, 30, (Key){.code = KEY_ENTER}) == STAY, "settings are not a scene");
    grove_resize(&g, 100, 30);
    grove_frame(&g, 0);
    CHECK(find_text(&g, "S e t t i n g s", &x, &y) && !find_text(&g, name[0], &x, &y), "the settings page");
    CHECK(launcher_key(100, 30, (Key){.code = KEY_BACK}) == STAY && launcher_key(100, 30, (Key){.code = KEY_BACK}) == QUIT, "Esc, twice");
    choose(0);
    grove_close(&g);

    static const struct { const char *s; int used, code; } key[] = {
        {"\x1b[A", 3, KEY_UP}, {"\x1bOB", 3, KEY_DOWN}, {"\x1b[1;5C", 6, KEY_RIGHT}, {"\x1b[Z", 3, KEY_LEFT}, {"\x1b[1~", 4, KEY_HOME}, {"\x1b[F", 3, KEY_END},
        {"\r", 1, KEY_ENTER}, {" ", 1, KEY_ENTER}, {"Q", 1, KEY_BACK}, {"q", 1, KEY_BACK}, {"\x1b\x1b", 1, KEY_BACK}, {"\x1b[5~", 4, 0}, {"\x1bx", 2, 0}, {"7", 1, 0}, {"\xc3", 1, 0},
        {"\x1b", 0, 0}, {"\x1b[", 0, 0}, {"\x1b[<0;12;", 0, 0}, {"\x1b[<0;12;7m", 10, KEY_CLICK}, {"\x1b[<0;12;7M", 10, KEY_POINT}, {"\x1b[<35;12;7M", 11, KEY_POINT},
        {"\x1b[<2;12;7m", 10, KEY_POINT}, {"\x1b[<64;12;7M", 11, 0}};
    Key k;
    for (size_t i = 0; i < sizeof key / sizeof *key; i++) {
        size_t used = key_decode(key[i].s, strlen(key[i].s), &k);
        CHECK((int)used == key[i].used && k.code == key[i].code, "key %d: %d bytes, code %d", (int)i, (int)used, k.code);
        if (strstr(key[i].s, ";12;7")) CHECK(k.x == 11 && k.y == 6, "mouse at %d, %d", k.x, k.y);
    }
    for (uint32_t i = 0; i < 200000; i++) { /* noise: always moves on, never past the end */
        static const char set[] = "\x1b\x1b[[O<;;0123456789ABMm~qx\r";
        char s[40];
        size_t n = 1 + hash2(i, 1) % sizeof s;
        for (size_t j = 0; j < n; j++) s[j] = set[hash2(i, (uint32_t)j + 2) % (sizeof set - 1)];
        size_t used = key_decode(s, n, &k);
        CHECK(used <= n && (used || n < 32), "noise %u: %d of %d bytes", i, (int)used, (int)n);
    }
}

/* On a web page: no settings and no way to quit. Their place is empty and nothing stops there. */
static void browser_tests(void) {
    enum { TILES = 15 };
    static Grove g;
    const char *name[TILES + 1];
    int x, y;
    for (int k = 0; k <= TILES; k++) choose(k), name[k] = launcher_name();
    grove_open(&g, &launcher, 10, 10, 1, 1.f);
    for (int touch = 0; touch < 2; touch++) {
        launcher_place = touch ? ON_TOUCHSCREEN : IN_BROWSER;
        choose(TILES);
        CHECK(launcher_name() == name[0], "after the last tile comes %s", launcher_name());
        launcher_key(100, 30, (Key){.code = KEY_END});
        CHECK(launcher_name() == name[TILES - 1], "the last tile is %s", launcher_name());
        for (int w = 12; w <= 240; w += 6)
            for (int h = 2; h <= 90; h += 4) {
                grove_resize(&g, w, h);
                for (int k = 0; k < TILES; k++) {
                    for (int code = 'a'; code <= KEY_END; code = code == 'z' ? KEY_LEFT : code + 1) {
                        choose(k);
                        Choice c = launcher_key(w, h, (Key){.code = code});
                        CHECK(c == STAY && launcher_name() != name[TILES], "browser %dx%d: key %d on %s leads to %s", w, h, code, name[k], launcher_name());
                        if (code == KEY_DOWN) launcher_key(w, h, (Key){.code = KEY_UP});
                        CHECK(code != KEY_DOWN || launcher_name() == name[k], "browser %dx%d: down and up from %s is %s", w, h, name[k], launcher_name());
                    }
                }
                choose(w % TILES);
                grove_frame(&g, 0);
                CHECK(!find_text(&g, name[TILES], &x, &y) && !find_text(&g, "quit", &x, &y), "browser %dx%d shows settings or quit", w, h);
                CHECK(find_text(&g, touch ? "tap play" : "arrows choose", &x, &y) || w < 24, "browser %dx%d does not say which keys there are", w, h);
                for (int j = 0; j < h; j++)
                    for (int i = 0; i < w; i += 5) {
                        choose(0);
                        Choice c = launcher_key(w, h, (Key){KEY_CLICK, i, j});
                        CHECK((c == PLAY || (c == STAY && launcher_name() == name[0])) && launcher_name() != name[TILES], "browser %dx%d: a click at %d, %d leads to %s", w, h, i, j, launcher_name());
                    }
            }
    }
    launcher_place = IN_TERMINAL;
    launcher_key(100, 30, (Key){.code = KEY_END});
    CHECK(launcher_name() == name[TILES], "in a terminal the last tile is %s", launcher_name());
    choose(0);
    grove_close(&g);
}

static void settings_file(const char *path, const char *text) {
    FILE *f = fopen(path, "w");
    fputs(text, f);
    fclose(f);
}

static void settings_tests(void) {
    static Grove g;
    static const int normal[SET_COUNT] = {1, 1, 0, 0};
    char home[] = "/tmp/grove-test-XXXXXX", path[128], text[256], mark[32];
    int x, y;
    CHECK(mkdtemp(home) != NULL, "no directory to test in");
    setenv("HOME", home, 1);
    unsetenv("XDG_CONFIG_HOME");
    snprintf(path, sizeof path, "%s/.config/grove/settings", home);

    /* without a file everything is normal, and asking makes none */
    for (int i = 0; i < SET_COUNT; i++) settings[i].now = !normal[i];
    settings_load();
    for (int i = 0; i < SET_COUNT; i++) CHECK(settings[i].now == normal[i], "%s is not normal at first", settings[i].name);
    CHECK(fopen(path, "r") == NULL, "loading wrote a file");
    CHECK(settings[SET_SPEED].means[1] == 1 && settings[SET_ACTIVITY].means[1] == 1 && settings[SET_MOON].means[0] < 0 && settings[SET_ECO].means[0] == 0, "what normal means");

    /* every choice is there again after saving */
    for (int k = 0; k < 24; k++) {
        const int want[SET_COUNT] = {k & 1, k >> 1 & 1, k >> 3, k >> 2 & 1};
        for (int i = 0; i < SET_COUNT; i++) settings[i].now = want[i];
        settings_save();
        CHECK(settings_kept, "could not save");
        for (int i = 0; i < SET_COUNT; i++) settings[i].now = 0;
        settings_load();
        for (int i = 0; i < SET_COUNT; i++) CHECK(settings[i].now == want[i], "%s forgets %s", settings[i].name, settings[i].value[want[i]]);
    }
    /* someone else's edits: what makes sense counts, the rest stays normal */
    static const struct { const char *text; int now[SET_COUNT]; } file[] = {
        {"", {1, 1, 0, 0}}, {"speed=slow", {0, 1, 0, 0}}, {"# mine\r\n  eco mode  =  on\r\nmoon = full\r\n", {1, 1, 2, 1}},
        {"speed = warp\nactivity = 7\nmoon =\n= on\neco mode\nMOON = full\ncolour = less\n", {1, 1, 0, 0}}, {"speed = slow\nspeed = normal\n", {1, 1, 0, 0}},
        {"moon = off\neco mode = live\nspeed = less\nactivity = slow\n", {1, 1, 0, 0}}};
    for (size_t k = 0; k < sizeof file / sizeof *file; k++) {
        settings_file(path, file[k].text);
        settings_load();
        for (int i = 0; i < SET_COUNT; i++) CHECK(settings[i].now == file[k].now[i], "file %d: %s is %s", (int)k, settings[i].name, settings[i].value[settings[i].now]);
    }
    FILE *f = fopen(path, "w"); /* not a text at all, with lines longer than any buffer */
    for (uint32_t i = 0; i < 100000; i++) fputc((int)(hash2(i, 5) & 255), f);
    for (int i = 0; i < 5000; i++) fputs("speed ", f);
    fclose(f);
    settings_load();
    for (int i = 0; i < SET_COUNT; i++) CHECK(settings[i].now == normal[i], "noise changed %s", settings[i].name);

    /* the page: keys go around in both directions, and every real change is reported */
    choose(15);
    launcher_key(100, 30, (Key){.code = KEY_ENTER});
    for (int i = 0; i < SET_COUNT; i++) {
        int count = 0, seen = 0;
        while (count < SET_VALUES && settings[i].value[count]) count++;
        CHECK(launcher_setting() == i, "row %d is not %s", launcher_setting(), settings[i].name);
        for (int k = 0; k < count; k++) {
            CHECK(launcher_key(100, 30, (Key){.code = k & 1 ? KEY_ENTER : KEY_RIGHT}) == CHANGED, "%s", settings[i].name);
            seen |= 1 << settings[i].now;
        }
        CHECK(settings[i].now == normal[i] && seen == (1 << count) - 1, "%s does not offer everything", settings[i].name);
        CHECK(launcher_key(100, 30, (Key){.code = KEY_LEFT}) == CHANGED && settings[i].now == (normal[i] + count - 1) % count, "%s backwards", settings[i].name);
        launcher_key(100, 30, (Key){.code = KEY_RIGHT});
        CHECK(launcher_key(100, 30, (Key){.code = KEY_DOWN}) == STAY, "moving on");
    }
    CHECK(launcher_setting() == 0, "after the last row comes the first");
    CHECK(launcher_key(100, 30, (Key){.code = 's'}) == STAY && launcher_key(100, 30, (Key){0}) == STAY, "a letter changes a setting");

    /* at every size the chosen row shows its value; a click on a value takes it */
    grove_open(&g, &launcher, 10, 10, 1, 1.f);
    for (int w = 1; w <= 130; w += w < 60 ? 1 : 7)
        for (int h = 1; h <= 40; h++) {
            int row = (w + h) % SET_COUNT;
            while (launcher_setting() != row) launcher_key(w, h, (Key){.code = KEY_DOWN});
            grove_resize(&g, w, h);
            grove_frame(&g, 0);
            for (int i = 0; i < w * h; i++) CHECK(allowed(g.cur[i].ch), "settings %dx%d: glyph U+%04X", w, h, g.cur[i].ch);
            if (w < 22) continue;
            snprintf(mark, sizeof mark, "> %s", settings[row].name);
            CHECK(find_text(&g, mark, &x, &y) && x == imax(0, (w - (w < 46 ? 22 : 46)) / 2), "settings %dx%d do not mark %s", w, h, settings[row].name);
            CHECK(find_text(&g, settings[row].value[settings[row].now], &x, &y), "settings %dx%d do not say %s", w, h, settings[row].name);
            for (int i = 0; i < SET_COUNT; i++) {
                int ry, vx, vy;
                if (!find_text(&g, settings[i].name, &x, &ry)) {
                    CHECK(h < 5, "settings %dx%d lack %s", w, h, settings[i].name);
                    continue;
                }
                CHECK(launcher_key(w, h, (Key){KEY_POINT, x, ry}) == STAY && launcher_setting() == i, "pointing at %s", settings[i].name);
                launcher_key(w, h, (Key){KEY_POINT, x, ry});
                for (int k = 0; w >= 46 && h >= 5 && k < SET_VALUES && settings[i].value[k]; k++) {
                    vx = x + 14 + 12 * k, vy = ry;
                    CHECK(cell_at(&g, vx, vy)->ch == settings[i].value[k][0], "settings %dx%d: %s is not in its place", w, h, settings[i].value[k]);
                    bool other = settings[i].now != k;
                    CHECK(launcher_key(w, h, (Key){KEY_CLICK, vx, vy}) == (other ? CHANGED : STAY) && settings[i].now == k, "a click on %s", settings[i].value[k]);
                }
                settings[i].now = normal[i];
                while (launcher_setting() != row) launcher_key(w, h, (Key){.code = KEY_DOWN}); /* a short page scrolls with it */
            }
        }
    CHECK(launcher_key(100, 30, (Key){KEY_CLICK, 0, 0}) == STAY && launcher_key(100, 30, (Key){KEY_CLICK, 99, 11}) == STAY, "a click beside the settings");

    /* where nothing can be saved, the page says so */
    grove_resize(&g, 100, 30);
    static const char *const nowhere[] = {"/proc/none", "", "not/absolute"};
    for (int i = 0; i < 3; i++) {
        setenv("HOME", nowhere[i], 1);
        settings_save();
        grove_frame(&g, 0);
        CHECK(!settings_kept && find_text(&g, "cannot be saved", &x, &y), "HOME='%s' seems to work", nowhere[i]);
    }
    setenv("XDG_CONFIG_HOME", home, 1); /* the other place comes first */
    settings_save();
    grove_frame(&g, 0);
    CHECK(settings_kept && !find_text(&g, "cannot be saved", &x, &y), "XDG_CONFIG_HOME");
    snprintf(text, sizeof text, "%s/grove/settings", home);
    CHECK(remove(text) == 0, "the file is not where XDG_CONFIG_HOME says");
    remove(path);
    static const char *const dir[] = {"/grove", "/.config/grove", "/.config", ""};
    for (int i = 0; i < 4; i++) {
        snprintf(text, sizeof text, "%s%s", home, dir[i]);
        CHECK(remove(text) == 0, "%s is not empty", text);
    }
    launcher_key(100, 30, (Key){.code = KEY_BACK});
    choose(0);
    grove_close(&g);
}

static void core_tests(void) {
    for (int j = 0; j < 40; j++) { /* the row version gives the same values, in either direction */
        NoiseRow row;
        double y = j * 1.37 - 21.0;
        noise_row(&row, y, 9u);
        for (int i = 0; i < 400; i++) {
            float x = (float)(j & 1 ? i : -i) * 0.21f + 3.f;
            CHECK(fabsf(noise_at(&row, x) - noise2((double)x, y, 9u)) < 1e-4f, "noise_at differs from noise2");
        }
        double days = (j - 20) * 98765.4321; /* and so far along that a float alone would be too coarse */
        noise_row(&row, y, 9u);
        float from = noise_from(&row, days);
        for (int i = 0; i < 400; i++)
            CHECK(fabsf(noise_at(&row, from + (float)i * 0.21f) - noise2(days + i * 0.21, y, 9u)) < 1e-3f, "noise_from differs from noise2");
    }
    for (int i = 0; i < 20000; i++) {
        double x = i * 0.0137 - 90.0;
        float a = noise1(x, 3), b = noise1(x + 0.001, 3);
        CHECK(a >= -1.f && a <= 1.f, "noise1 range");
        CHECK(fabsf(a - b) < 0.01f, "noise1 is not smooth at %f", x);
        float c = noise2(x, x * 0.3, 4), d = noise2(x + 0.001, x * 0.3, 4);
        CHECK(c >= -1.f && c <= 1.f && fabsf(c - d) < 0.01f, "noise2");
        float r = rnd((uint32_t)i, 9);
        CHECK(r >= 0.f && r < 1.f, "rnd range");
    }
    /* stroke height and slope choose the glyph */
    CHECK(seg_glyph(0, .1f, 1, .1f, 0) == G_MACRON, "high stroke");
    CHECK(seg_glyph(0, .5f, 1, .5f, 0) == '-', "middle stroke");
    CHECK(seg_glyph(0, .9f, 1, .9f, 0) == '_', "low stroke");
    CHECK(seg_glyph(0, 1, 1, 0, 0) == '/' && seg_glyph(1, 0, 0, 1, 0) == '/', "rising diagonal, either direction");
    CHECK(seg_glyph(0, 0, 1, 1, 0) == '\\', "falling diagonal");
    CHECK(seg_glyph(.5f, 0, .5f, 1, 0) == '|', "vertical");
    CHECK(seg_glyph(.5f, 0, .5f, 1, -1) == '(' && seg_glyph(.5f, 0, .5f, 1, 1) == ')', "bulging verticals");
    CHECK(seg_glyph(0, .95f, 1, .6f, 0) == ',' && seg_glyph(0, .4f, 1, .05f, 0) == G_ACUTE, "gentle rise");
    /* upright curves: rounded where they change column, slanted early */
    CHECK(stem_glyph(.5f, 1, .4f, 0) == '|' && stem_glyph(.2f, 1, .7f, 0) == '/' && stem_glyph(.8f, 1, .3f, 0) == '\\', "stem in one column");
    CHECK(stem_glyph(1, .5f, .9f, 0) == '\'' && stem_glyph(.1f, 1, 0, .5f) == ',' && stem_glyph(0, .5f, .1f, 1) == ',', "stem between two columns");
    CHECK(stem_glyph(1, .2f, .95f, 0) == ' ' && stem_glyph(0, .9f, .02f, 1) == ' ', "stem touching a corner");
    CHECK(stem_glyph(0, .5f, 1, .5f) == '-' && stem_glyph(.9f, .5f, 1, .5f) == ' ', "stem lying flat");

    /* every fallback is printable ASCII, and only blank maps to blank */
    for (int ch = 0x20; ch < 0x2900; ch++) {
        if (!allowed(ch)) continue;
        int a = ascii_fallback(ch);
        CHECK(a >= 0x20 && a < 0x7F && (a == ' ') == (ch == ' '), "fallback for U+%04X", ch);
    }
    /* no visible colour becomes black in a reduced palette */
    static Output o;
    char sgr[32];
    output_init(&o, COLOR_16, false, false, to_vt, NULL);
    for (int i = 17; i < 256; i++) CHECK(o.attr_of[i] != 0, "colour %d turns black in 16 colours", i);
    output_init(&o, COLOR_8, false, false, to_vt, NULL);
    for (int i = 17; i < 256; i++) CHECK((o.attr_of[i] & 7) != 0, "colour %d turns black in 8 colours", i);
    output_sgr(COLOR_16, 9, sgr, sizeof sgr);
    CHECK(!strcmp(sgr, "91"), "bright red is %s", sgr);

    /* an unchanged frame costs nothing at all */
    static Grove g;
    grove_open(&g, grove_scenes[0], 100, 30, 1, 1.f);
    vt_init(&vt, 100, 30);
    vt.wrap = false;
    output_init(&o, COLOR_256, false, true, to_vt, NULL);
    grove_frame(&g, 0.1);
    output_frame(&o, &g);
    uint64_t before = o.bytes;
    output_frame(&o, &g);
    CHECK(o.bytes == before, "an identical frame wrote %d bytes", (int)(o.bytes - before));
    CHECK(vt.bg_set, "black background was not requested");
    CHECK(largest <= sizeof o.buf, "batch larger than the buffer");
    output_close(&o);
    grove_close(&g);

    for (int i = 0; i < grove_scene_count; i++) {
        CHECK(grove_scenes[i]->fps >= 8 && grove_scenes[i]->fps <= 24, "%s: default fps", grove_scenes[i]->name);
        CHECK(strlen(grove_scenes[i]->about) < 60, "%s: long description", grove_scenes[i]->name);
    }
    CHECK(grove_scene_count == 14, "expected fourteen scenes");
    sky_tests();
    rain_tests();
    storm_tests();
    water_tests();
    life_tests();
    light_tests();
    phase_tests();
    shortcut_tests();
    contour_tests();
    resized_tests();
    mark_tests();
    rest_tests();
    launcher_tests();
    browser_tests();
    settings_tests();
}

int main(int argc, char **argv) {
    const char *name = argc > 1 ? argv[1] : "core";
    if (argc > 1) {
        const Scene *s = NULL;
        for (int i = 0; i < grove_scene_count; i++)
            if (!strcmp(grove_scenes[i]->name, name)) s = grove_scenes[i];
        if (!s) return 2;
        scene_tests(s);
    } else {
        core_tests();
    }
    printf("%-4s %s\n", failures ? "FAIL" : "ok", name);
    return failures != 0;
}
