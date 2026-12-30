/* grove - terminal nature animations. Shared types and drawing toolkit. */
#ifndef GROVE_H
#define GROVE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define GROVE_VERSION "1.15.0"
#define GROVE_MAX_W 1000
#define GROVE_MAX_H 400
#define TAU 6.2831853f

/* Non-ASCII accents. All are single-column Latin-1; Braille is built by dot(). */
enum {
    G_ACUTE = 0x00B4,  /* acute accent  */
    G_MIDDOT = 0x00B7, /* middle dot    */
    G_MACRON = 0x00AF, /* high stroke   */
    G_DEGREE = 0x00B0, /* small ring    */
    G_BRAILLE = 0x2800
};

typedef struct {
    uint16_t ch; /* BMP code point */
    uint8_t fg;  /* xterm 256-colour index */
    uint8_t z;   /* depth tag for occlusion; never reaches the terminal */
} Cell;

enum { GROUND = 2 }; /* depth tag of land, empty cells within its outline included: no star shines through */

typedef struct Scene Scene;

typedef struct {
    int w, h;
    Cell *cur;  /* frame being drawn */
    Cell *back; /* static scenery, copied into cur before every frame */
    double t;   /* scene time in seconds, already scaled by --speed */
    double dt;  /* time since the previous frame */
    int fps;    /* how soon the next one is due: that of the scene, unless draw() finds that less will do */
    float intensity;
    float moon; /* phase: 0 new, 0.25 first quarter, 0.5 full */
    uint32_t seed;
    uint8_t z; /* depth tag written by put() */
    const Scene *scene;
    void *state;
    void *mem; /* scratch owned by the scene; sized by resize() */
    size_t mem_size;
    struct Star *stars; /* what star_field() has found out; until the next layout */
    int star_count;
} Grove;

struct Scene {
    const char *name;
    const char *about;
    int fps; /* in its liveliest moments */
    size_t state_size;
    void (*init)(Grove *);   /* optional: once, after the first layout */
    void (*layout)(Grove *); /* draw static scenery into g->cur; runs on resize */
    void (*draw)(Grove *);   /* draw one frame on top of the scenery */
};

extern const Scene *const grove_scenes[];
extern const int grove_scene_count;
extern float grove_moon; /* phase given to every layout; full unless set */

/* --- lifecycle (core.c) --- */
bool grove_open(Grove *g, const Scene *s, int w, int h, uint32_t seed, float intensity);
bool grove_resize(Grove *g, int w, int h);
void grove_frame(Grove *g, double dt);
void grove_close(Grove *g);
/* Zeroed scratch that survives until the next layout. */
void *grove_mem(Grove *g, size_t bytes);

/* --- deterministic randomness --- */
uint32_t hash2(uint32_t a, uint32_t b);
float rnd(uint32_t a, uint32_t b);                /* 0..1 */
float rndr(uint32_t a, uint32_t b, float lo, float hi);
float noise1(double x, uint32_t seed);            /* smooth, -1..1 */
float noise2(double x, double y, uint32_t seed);  /* smooth, -1..1 */

/* noise2 again, for points that lie close to the one before: the four grid values around it are kept.
 * Start with a zeroed Near; use one for each place in the code that asks. */
typedef struct {
    int64_t i, j;
    uint32_t seed;
    bool known;
    float a, b, c, d;
} Near;
void near_look(Near *n, int64_t i, int64_t j, uint32_t seed);
static inline int64_t whole(double x) { /* floor() without the library call */
    int64_t i = (int64_t)x;
    return i - ((double)i > x);
}
static inline float noise2_near(Near *n, double x, double y, uint32_t seed) {
    int64_t fx = whole(x), fy = whole(y);
    if (fx != n->i || fy != n->j || seed != n->seed || !n->known) near_look(n, fx, fy, seed);
    float kx = (float)(x - (double)fx), ky = (float)(y - (double)fy);
    kx = kx * kx * (3.f - 2.f * kx);
    ky = ky * ky * (3.f - 2.f * ky);
    float a = n->a + (n->b - n->a) * kx, b = n->c + (n->d - n->c) * kx;
    return (a + (b - a) * ky) * 2.f - 1.f;
}

/* The same for noise1. */
typedef struct {
    int64_t i;
    uint32_t seed;
    bool known;
    float a, b;
} Near1;
static inline float noise1_near(Near1 *n, double x, uint32_t seed) {
    int64_t f = whole(x);
    if (f != n->i || seed != n->seed || !n->known) *n = (Near1){f, seed, true, rnd((uint32_t)f, seed), rnd((uint32_t)f + 1u, seed)};
    float k = (float)(x - (double)f);
    k = k * k * k * (k * (k * 6.f - 15.f) + 10.f);
    return (n->a + (n->b - n->a) * k) * 2.f - 1.f;
}

/* noise2 for many x along one y: the grid values are only looked up when x enters a new cell. */
typedef struct {
    uint32_t s0, s1;
    int64_t i, from;
    float ky, left, right;
} NoiseRow;
void noise_row(NoiseRow *n, double y, uint32_t seed);
float noise_from(NoiseRow *n, double x); /* counts from x on, so that x may grow for days; returns what to add */
float noise_next(NoiseRow *n, int64_t i); /* moves to cell i */
static inline float noise_at(NoiseRow *n, float x) {
    int64_t i = (int64_t)x;
    if ((float)i > x) i--;
    if (i != n->i) noise_next(n, i);
    float k = x - (float)i;
    return (n->left + (n->right - n->left) * (k * k * (3.f - 2.f * k))) * 2.f - 1.f;
}

/* noise_at, and noise2, for a whole row of x in one go, several at a time. x must run in one direction. */
void noise_fill(const NoiseRow *n, const float *x, float *out, int count);
void noise2_fill(const float *x, double y, uint32_t seed, float *out, int count);

static inline int floor_int(float x) { /* for anything that fits an int */
    int i = (int)x;
    return i - ((float)i > x);
}
static inline float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static inline float mixf(float a, float b, float k) { return a + (b - a) * k; }
static inline float smooth(float a, float b, float x) {
    float k = clampf((x - a) / (b - a), 0.f, 1.f);
    return k * k * (3.f - 2.f * k);
}
static inline int imin(int a, int b) { return a < b ? a : b; }
static inline int imax(int a, int b) { return a > b ? a : b; }

/* For what shows only where noise is high: the first column from x to w - 1 at which
 * noise2(x * step + from, y) may exceed least, or w. Along a row noise never leaves the range of the
 * values at the two grid lines around it, so most of it can be passed over. step must be positive. */
static inline int noise2_high(Near *n, int x, int w, double step, double from, double y, uint32_t seed, float least) {
    int64_t fy = whole(y);
    float ky = (float)(y - (double)fy);
    ky = ky * ky * (3.f - 2.f * ky);
    while (x < w) {
        double at = x * step + from;
        int64_t fx = whole(at);
        if (fx != n->i || fy != n->j || seed != n->seed || !n->known) near_look(n, fx, fy, seed);
        float left = n->a + (n->c - n->a) * ky, right = n->b + (n->d - n->b) * ky;
        if ((left > right ? left : right) * 2.f - 1.f > least - 1e-5f) return x;
        x += imax(1, (int)(((double)(fx + 1) - at) / step));
    }
    return w;
}

/* --- plotting --- */
void put(Grove *g, int x, int y, int ch, int fg);
Cell *cell_at(Grove *g, int x, int y); /* NULL when outside */
/* A point at sub-cell precision. braille: use a 2x4 dot instead of . and ' */
void dot(Grove *g, float x, float y, int fg, bool braille);
/* Multi-line art. ' ' is transparent, '\x01' is an opaque blank ('@' in art). */
void stamp(Grove *g, int x, int y, const char *art, int fg);
/* Stamp whose colours come from a parallel key string, looked up in pal[key-'a']. */
void stamp_keyed(Grove *g, int x, int y, const char *art, const char *key, const uint8_t *pal);
void stamp_size(const char *art, int *w, int *h);

/* Best glyph for a line fragment crossing a cell; coordinates are 0..1 in-cell. */
int seg_glyph(float x0, float y0, float x1, float y1, int bulge);
/* The same for a slender upright curve, rounder where it changes column; ' ' for a part too short to draw.
 * Needs the exact points at which the line enters and leaves the cell. */
int stem_glyph(float x0, float y0, float x1, float y1);

/* Pen: draws an arbitrary curve, one glyph per cell, chosen by slope and height. */
typedef struct {
    Grove *g;
    float sx, sy, px, py; /* entry point of the current cell, last point */
    int cx, cy;
    int fg;
    bool down;
    bool soft; /* only draw into empty cells */
    int bulge; /* upright parts: -1 '(', 1 ')', 0 '|' */
} Pen;
void pen_begin(Pen *p, Grove *g, int fg);
void pen_to(Pen *p, float x, float y);
void pen_end(Pen *p);

/* Contour: marching squares over a sampled field, drawn as line art. */
typedef struct {
    int x0, y0, w, h; /* cell rectangle; v holds (w+1)*(h+1) corner samples */
    float *v;
} Field;
typedef int (*ContourColor)(void *ctx, int x, int y, float nx, float ny);
/* fill: clear the interior first so the shape hides what is behind it. */
void contour(Grove *g, const Field *f, float level, int fg, bool fill, ContourColor cb, void *ctx);
static inline float *field_at(const Field *f, int i, int j) { return &f->v[j * (f->w + 1) + i]; }

/* Height profile (one y per column, w+1 entries): hides what is below, draws the line. */
void ridge(Grove *g, const float *y, int fg, bool fill);

/* --- shared scenery (scenery.c) --- */
void star_field(Grove *g, int count, int y_max, float y_bias); /* one per scene, always with the same numbers */
/* A mountain range with spines and hatching; writes its profile to y. */
void mountains(Grove *g, float *y, float base, float height, float period, uint32_t seed, int fg, int shade);
/* Light on the range just drawn in fg and shade: slopes that face column lx are bright, the others
 * lie in shadow, and the foot sinks into haze. power: 1 for a full moon. ramp: six colours, dark to bright. */
void relief(Grove *g, const float *y, float base, float height, int fg, int shade, float lx, float power, const uint8_t *ramp);
/* How much the ground at column x faces a light above column lx, -1..1. steep: what a slope counts for. */
float slope_faces(const Grove *g, const float *y, int x, float lx, float steep);
void pine(Grove *g, float x, float base, float height, int fg, int inner, uint32_t seed, bool snowy);
/* Rings on water. speed is in columns per second; a ring is gone once it is reach columns wide. */
typedef struct {
    float x, y, tilt; /* where it was touched; rows per column of a circle seen at a low angle */
    float speed, reach, top; /* nothing is drawn above row top: the far shore */
    int count;
    uint32_t seed;
} Rings;
void ripples(Grove *g, const Rings *r, float since);
float ripple_radius(const Rings *r, int k, float since); /* of ring k, the first is 0 */
/* How far the rings bend a mirror image, about -1..1; what is the same for the whole picture is worked out once. */
#define RINGS_MOST 8
typedef struct {
    float x, y, tilt, far, inner, outer; /* no ring is closer than inner or further than outer */
    int count;
    float rad[RINGS_MOST], strong[RINGS_MOST];
} Push;
Push ripple_ready(const Rings *r, float since);
float ripple_push(const Push *p, float x, float y);

/* --- a window in the rain (glass.c) --- */
#define GLASS_DROPS 560
#define GLASS_LARGEST 1.75f /* more water than this runs off */
typedef struct {
    float x, y; /* 0..1 across the pane, so resizing keeps every droplet */
    float r;    /* 1 = heavy enough to run */
    float v;    /* rows per second */
    float hold; /* the size at which this one lets go */
    float pull; /* how far it still has to glide sideways after merging */
    bool look;  /* it changed: see whether it touches another */
    uint32_t id;
} Bead;
typedef struct { /* must come first in the state of a scene that uses it */
    Bead bead[GLASS_DROPS];
    int n, w, h;
    double owed, clock;
    float due;
    uint32_t next;
} Glass;
void *glass_layout(Grove *g, size_t more); /* returns room for more bytes, zeroed */
void glass_init(Grove *g);
void glass_tick(Grove *g); /* one step of 0.05 s */
void glass_rain(Grove *g); /* the rain outside */
void glass_draw(Grove *g); /* moves the drops along and draws them */

/* --- the sky (sky.c) --- */
/* The character whose ink best matches 2x4 regions of a cell (left to right, then down; 0..1). */
int shape_glyph(const float ink[8]);
int tone_glyph(float ink); /* for even areas */
float moon_phase(double unix_seconds);
float moon_light(const Grove *g); /* lit share of the disc */
float moon_side(const Grove *g);  /* the middle of the lit part: -1 left edge of the disc, 0 middle, 1 right edge */
float moon_power(const Grove *g); /* how strongly it lights the land and the water: 1 when full, about half as a thin crescent */
#define MOON_EDGE 237 /* colour of the dark side's edge */
int moon_tone(const Grove *g, int level); /* colour of its light on water, 0 dark .. 5 bright; duller below half a moon */
void moon(Grove *g, float cx, float cy, float r);

/* A layer of clouds drawn in outline, drifting to the right. Lengths are in rows. */
typedef struct {
    float y, vary;     /* the flat base, and how far it may differ */
    float half, tower; /* half width, and height of the body relative to it */
    float squash;      /* puffs: 1 round, less for flatter ones */
    int heaped;        /* extra puffs piled up on the body */
    float step, share; /* room for one cloud, and how many places are taken */
    float speed;       /* columns per second */
    float folds, fold_arc; /* share of puffs with a line inside, and its length in radians */
    uint32_t seed;
    uint8_t tone[8];   /* without a moon: inside, base, flanks, crest; with one: dark to bright */
    float mx, my, glow, falloff; /* the moon: column, row, light (0 none), how fast it fades with distance */
} CloudLayer;
size_t clouds_size(const Grove *g); /* room that clouds_draw() needs, in bytes */
void clouds_draw(Grove *g, const CloudLayer *l, float *room);

#endif
