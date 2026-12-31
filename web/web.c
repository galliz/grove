/* grove in a browser. page.html calls these functions and draws the cells they return. */
#include "../src/launcher.h"
#include "../src/settings.h"

#include <string.h>

#define PAGE(name) __attribute__((export_name(#name))) name

static Grove g;
static int last = -1; /* the scene played last */

Setting settings[SET_COUNT]; /* the launcher asks for them, but shows none here */
bool settings_kept;

/* The scenes there are; NULL after the last. */
const char *PAGE(scene_name)(int k) { return k < grove_scene_count ? grove_scenes[k]->name : NULL; }

/* Shows scene k, or the launcher if k is -1. */
bool PAGE(start)(int k, int w, int h, uint32_t seed, double unix_seconds, bool touch) {
    launcher_place = touch ? ON_TOUCHSCREEN : IN_BROWSER;
    grove_moon = moon_phase(unix_seconds);
    grove_close(&g);
    if (k >= 0) last = k;
    return grove_open(&g, k < 0 ? &launcher : grove_scenes[k], w, h, seed, 1.f);
}

bool PAGE(resize)(int w, int h) { return grove_resize(&g, w, h); }

/* What a key does in the launcher, or the mouse at column x and row y; code: see launcher.h. Returns the
 * scene to play, or -1. any: a random number, for the tile that leaves the choice to chance. */
int PAGE(press)(int code, int x, int y, uint32_t any) {
    const uint32_t n = (uint32_t)grove_scene_count;
    if (launcher_key(g.w, g.h, (Key){code, x, y}) != PLAY) return -1;
    for (int k = 0; k < grove_scene_count; k++)
        if (!strcmp(grove_scenes[k]->name, launcher_name())) return k;
    return (int)(last < 0 ? any % n : ((uint32_t)last + 1 + any % (n - 1)) % n); /* never the last one again */
}

const char *PAGE(chosen)(void) { return launcher_name(); }

/* The picture dt seconds after the last one, w * h cells. The moon follows the clock, but the scenery is
 * only drawn again once it has visibly moved. */
const Cell *PAGE(frame)(double dt, double unix_seconds) {
    const float moon_now = moon_phase(unix_seconds), by = moon_now - grove_moon;
    if (by < -0.01f || by > 0.01f) grove_moon = moon_now, grove_resize(&g, g.w, g.h);
    grove_frame(&g, dt);
    return g.cur;
}

int PAGE(fps)(void) { return g.fps; } /* how soon the next one is due */
