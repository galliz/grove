/* fireflies - small lights drift and pulse among swaying reeds. */
#include "../grove.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define MAX_FLIES 40
#define SHORE 0.53f /* of the height: where the water begins on the far side */

typedef struct {
    float x, y, glow;
    float under; /* row of the water below it */
} Fly;

/* Where a reed stands never changes, nor how its bend grows along it. */
typedef struct {
    float x, len, lean;
    uint32_t id;
    int steps, first; /* points along it; the first of them in Bank.arch */
    uint8_t fg;
    bool head;
} Reed;

/* A reed is drawn at a few moments around now before any of it is shown. What only some of them reach
 * is dimmer, so a stroke that changes column fades across instead of jumping. */
#define MOMENTS 5
#define SPAN 0.26 /* seconds between the first and the last; much longer looks like grey outlines */
typedef struct {
    uint8_t ch[3], fg[3], n[3]; /* the glyphs drawn in this cell, and how often */
    uint8_t all, last;          /* the number of moments that reach it, and the last of them */
    int next;                   /* the cell inked before this one, or -1 */
} Ink;

typedef struct {
    int back, all; /* reeds behind the lights, and with those in front of them */
    float *arch;
    Ink *ink; /* one for each cell, blank between two reeds */
    Reed reed[];
} Bank;

static void layout(Grove *g) {
    float w = (float)g->w, h = (float)g->h;
    float *y = grove_mem(g, sizeof(float) * (size_t)(g->w + 1));
    /* a far treeline and a nearer bank */
    for (int x = 0; x <= g->w; x++)
        y[x] = h * 0.44f - fabsf(noise1(x * 0.31, g->seed + 1u)) * h * 0.075f - noise1(x * 0.045, g->seed + 2u) * h * 0.05f;
    g->z = GROUND;
    ridge(g, y, 236, true);
    g->z = 0;
    /* the far shore of still water, with the trees and their mirror image, shorter and unsteady */
    float shore = h * SHORE;
    if (g->h >= 14)
        for (int x = 0; x < g->w; x++) {
            float broken = noise1(x * 0.21, g->seed + 6u);
            if (broken > -0.35f) put(g, x, (int)shore, '_', broken > 0.3f ? 238 : 236);
        }

    int back = (int)(w * 0.13f), front = (int)(w * 0.15f), n = 0, points = 0;
    Bank *b = grove_mem(g, sizeof *b + sizeof(Reed) * (size_t)(back + front));
    for (int i = 0; i < back; i++) {
        uint32_t id = g->seed + 2000u + (uint32_t)i;
        float x = ((float)i + rnd(id, 5)) / (float)back * w;
        float clump = 0.55f + 0.45f * noise1(x * 0.07, g->seed + 30u);
        if (rnd(id, 6) > 0.35f + 0.6f * clump) continue;
        b->reed[n++] = (Reed){.x = x, .len = h * rndr(id, 7, 0.20f, 0.34f) * (0.7f + 0.5f * clump), .lean = rndr(id, 1, -0.62f, 0.62f), .id = id, .fg = 238, .head = rnd(id, 8) < 0.25f};
    }
    b->back = n;
    int sides = imax(1, (int)((float)front * 0.14f + 0.5f)); /* tall reeds stand only there, at least one on each */
    for (int i = 0; i < front; i++) {
        uint32_t id = g->seed + 3000u + (uint32_t)i;
        float x = ((float)i + rnd(id, 5)) / (float)front * w;
        float edge = fabsf(x / w - 0.47f) * 2.f; /* open water in the middle */
        float clump = 0.35f + 0.65f * noise1(x * 0.055, g->seed + 31u) + edge * 0.7f;
        int in = imin(i, front - 1 - i), one = (int)(rnd(g->seed + 32u, i * 2 < front) * (float)sides);
        bool tall = in == one || (in < sides && rnd(id, 11) < 0.4f);
        if (!tall && (clump < 0.25f || rnd(id, 6) > clump + 0.25f)) continue;
        float len = h * rndr(id, 7, 0.38f, 0.78f) * clampf(clump, 0.5f, 1.0f), most = h * rndr(id, 10, 0.40f, 0.49f); /* below the treetops */
        float lean = rndr(id, 1, -0.62f, 0.62f);
        if (tall) {
            len = most = h * rndr(id, 10, 0.58f, 0.72f), lean *= 0.45f;
            if (x + lean * len < 1.f || x + lean * len > w - 1.f) lean = -lean; /* its tip rests in view */
        }
        b->reed[n++] = (Reed){.x = x, .len = fminf(len, most), .lean = lean, .id = id, .fg = rnd(id, 9) < 0.5f ? 65 : 64, .head = rnd(id, 8) < 0.38f};
    }
    b->all = n;
    for (int i = 0; i < n; i++) b->reed[i].steps = (int)(b->reed[i].len * 2.f) + 1, b->reed[i].first = points, points += b->reed[i].steps + 1;
    /* now that the length is known, the same again with room for the points and the ink behind it */
    size_t reeds = sizeof *b + sizeof(Reed) * (size_t)n;
    Bank *copy = malloc(reeds);
    if (!copy) abort();
    memcpy(copy, b, reeds);
    b = grove_mem(g, reeds + sizeof(float) * (size_t)points + sizeof(Ink) * (size_t)g->w * (size_t)g->h);
    memcpy(b, copy, reeds);
    free(copy);
    b->arch = (float *)(void *)((char *)b + reeds);
    b->ink = (Ink *)(void *)(b->arch + points);
    for (int i = 0; i < n; i++)
        for (int s = 0; s <= b->reed[i].steps; s++) b->arch[b->reed[i].first + s] = powf((float)s / (float)b->reed[i].steps, 1.8f);
}

static int lit(int base, const Fly *f, int n, float x, float y) {
    float sum = 0.f;
    for (int i = 0; i < n; i++) {
        float dx = (f[i].x - x) * 0.5f, dy = f[i].y - y, d = dx * dx + dy * dy;
        if (d < 14.f) sum += f[i].glow * (1.f - d / 14.f);
    }
    if (sum > 0.62f) return 150;
    if (sum > 0.30f) return 107;
    return base;
}

static int ember(float b) { /* colour for a brightness, 0 when too dim to show */
    static const uint8_t ramp[] = {0, 58, 100, 142, 185, 227, 229};
    return ramp[imax(0, imin(6, (int)(b * 7.f)))];
}

/* A light that glides. A letter can only sit in a cell, but a ring sits high in one and an
 * 'o' sits low, so together they rest at two heights per row. The glow around it is lit by
 * the distance from the true position to where each character has its ink, so it leans
 * ahead a little more every frame, and the step itself falls where both sides look alike. */
static void light(Grove *g, float x, float y, float b) {
    if (b < 0.42f) {
        dot(g, x, y, imax(58, ember(b)), false);
        return;
    }
    int cx = (int)floorf(x), cy = (int)floorf(y);
    float v = y - floorf(y);
    bool high = v < 0.43f || v > 0.93f;
    cy += v > 0.93f;
    put(g, cx, cy, high ? G_DEGREE : 'o', ember(b));
    if (g->h < 12) return;
    static const int8_t at[][2] = {{-1, 0}, {1, 0}, {-2, 0}, {2, 0}, {0, -1}, {0, 1}};
    for (int k = 0; k < 6; k++) {
        Cell *c = cell_at(g, cx + at[k][0], cy + at[k][1]);
        if (!c || c->ch != ' ') continue;
        float ink = k == 4 ? 0.80f : k == 5 ? 0.15f : high ? 0.24f : 0.56f; /* height of the ink within its cell */
        float ex = ((float)(cx + at[k][0]) + 0.5f - x) * 0.5f, ey = (float)(cy + at[k][1]) + ink - y;
        float i = (b - 0.40f) * 1.7f * (1.f - (ex * ex + ey * ey) / 0.80f);
        if (i > 0.13f) *c = (Cell){(uint16_t)(k == 4 ? '.' : k == 5 || high ? '\'' : '-'), (uint8_t)(i > 0.58f ? 143 : i > 0.34f ? 100 : 58), 9};
    }
}

/* Its image in the water: the same light upside down, short, far dimmer and nearly still. Only the
 * middle of a bright one has a colour, and that is the darkest yellow there is. */
static void mirror(Grove *g, const Fly *f) {
    static const uint8_t ramp[] = {235, 235, 236, 237, 58, 58};
    float shore = (float)g->h * SHORE, below = 2.f * f->under - f->y;
    if (f->y > f->under || g->h < 14) return;
    int reach = 1 + (int)((below - shore) * 0.11f);
    for (int k = -reach; k <= reach; k++) {
        int r = (int)floorf(below) + k;
        if (r <= (int)shore || r >= g->h) continue;
        float far = fabsf((float)r + 0.5f - below) / ((float)reach + 0.8f), light = f->glow * (1.f - far * far) * 0.85f;
        float mid = f->x + noise1((double)((float)r * 0.9f) + g->t * 0.22, g->seed + 60u), wide = 0.5f + 1.35f * light * (0.75f + 0.25f * noise1((double)((float)r * 1.7f) - g->t * 0.2, g->seed + 61u));
        for (int x = (int)floorf(mid - wide + 0.5f); x < (int)floorf(mid + wide + 0.5f); x++) {
            Cell *c = cell_at(g, x, r);
            float v = light * (1.f - 0.5f * fabsf((float)x + 0.5f - mid) / wide);
            if (c && c->ch == ' ' && v > 0.14f) *c = (Cell){(uint16_t)(k & 1 ? '-' : '~'), ramp[imin(5, (int)(v * 7.f))], 0};
        }
    }
}

/* The line of a reed. Unlike a pen it finds the exact points at which it goes from cell to cell. */
typedef struct {
    Grove *g;
    Ink *ink;
    int chain;  /* the cell inked last */
    int moment; /* counted from 1 */
    int fg, cx, cy;
    float sx, sy, px, py; /* where it entered this cell, last point */
    bool down, hidden;    /* hidden: as long as it is in its first cell */
} Brush;

static void mark(Brush *b, int x, int y, int ch, int fg) {
    int w = b->g->w;
    if (x < 0 || y < 0 || x >= w || y >= b->g->h) return;
    Ink *k = &b->ink[y * w + x];
    if (!k->all) k->next = b->chain, b->chain = y * w + x;
    for (int i = 0; i < 3; i++)
        if (!k->n[i] || k->ch[i] == ch) {
            k->ch[i] = (uint8_t)ch, k->fg[i] = (uint8_t)fg, k->n[i]++;
            break;
        }
    if (k->last != b->moment) k->last = (uint8_t)b->moment, k->all++;
}

static void brush_emit(Brush *b, float x, float y, bool tip) {
    float x0 = b->sx - (float)b->cx, y0 = b->sy - (float)b->cy, x1 = x - (float)b->cx, y1 = y - (float)b->cy;
    if (b->hidden) {
        b->hidden = false;
        return;
    }
    if (tip) { /* fills its cell, or is a short stroke, or nothing */
        float dx = x1 - x0, dy = y1 - y0;
        bool steep = fabsf(dy) * 2.f > fabsf(dx);
        float part = steep ? fabsf(dy) : fabsf(dx);
        if (part < 0.60f) {
            if (steep && part >= 0.28f) mark(b, b->cx, b->cy, dy < 0.f ? ',' : '\'', b->fg);
            return;
        }
        float k = steep ? ((dy < 0.f ? 0.f : 1.f) - y0) / dy : ((dx < 0.f ? 0.f : 1.f) - x0) / dx;
        x1 = clampf(x0 + dx * k, 0.f, 1.f), y1 = clampf(y0 + dy * k, 0.f, 1.f);
    }
    int ch = stem_glyph(x0, y0, x1, y1);
    if (ch != ' ') mark(b, b->cx, b->cy, ch, b->fg);
}

static void brush_to(Brush *b, float x, float y) {
    if (!b->down) {
        b->down = true, b->sx = b->px = x, b->sy = b->py = y, b->cx = floor_int(x), b->cy = floor_int(y);
        return;
    }
    while (floor_int(x) != b->cx || floor_int(y) != b->cy) {
        float dx = x - b->px, dy = y - b->py;
        float to_x = dx > 0.f ? ((float)b->cx + 1.f - b->px) / dx : dx < 0.f ? ((float)b->cx - b->px) / dx : 9.f;
        float to_y = dy > 0.f ? ((float)b->cy + 1.f - b->py) / dy : dy < 0.f ? ((float)b->cy - b->py) / dy : 9.f;
        float k = fmaxf(0.f, fminf(to_x, to_y));
        if (k >= 1.f) break;
        float ex = b->px + dx * k, ey = b->py + dy * k;
        brush_emit(b, ex, ey, false);
        if (to_x <= to_y) b->cx += dx > 0.f ? 1 : -1;
        else b->cy += dy > 0.f ? 1 : -1;
        b->sx = b->px = ex, b->sy = b->py = ey;
    }
    b->px = x, b->py = y;
}

static void brush_end(Brush *b) {
    if (b->down) brush_emit(b, b->px, b->py, true);
    b->down = false;
}

static int faded(int fg, int moments) { /* the colour of what only one or two moments reach */
    static const uint8_t ramp[][3] = {{65, 237, 240}, {64, 236, 239}, {107, 239, 242}, {150, 240, 65}, {238, 235, 236}, {137, 238, 240}, {94, 236, 238}, {180, 240, 243}};
    for (size_t i = 0; i < sizeof ramp / sizeof *ramp; i++)
        if (moments < 3 && ramp[i][0] == fg) return ramp[i][moments];
    return fg;
}

#define EVERY 24.0 /* seconds from one gust to the next, on average */
#define RISE 3.2f  /* it takes a reed so long to bend, */
#define LASTS 9.8f /* and so long until it is at rest again */

/* How far the wind bends a reed, in parts of its length. A gust crosses the bank at an even pace, so the
 * reeds bend one after the other. Between two gusts they stand exactly still. */
static float wind(const Grove *g, const Reed *r, double t) {
    bool right = rnd(g->seed, 40) < 0.5f; /* where it blows to */
    double s = t - (double)((right ? r->x : (float)g->w - r->x) / 22.f + 0.6f * rnd(r->id, 12)), k = floor(s / EVERY);
    uint32_t gust = g->seed + 33u + (uint32_t)(int64_t)k * 7u;
    float u = (float)(s - k * EVERY) - rnd(gust, 1) * ((float)EVERY - LASTS);
    if (u <= 0.f || u >= LASTS) return 0.f;
    float push = rndr(gust, 2, 0.12f, 0.23f) * rndr(r->id, 13, 0.85f, 1.15f) * (right ? 1.f : -1.f);
    if (u < RISE) return push * smooth(0.f, RISE, u);
    u -= RISE; /* a spring that hardly swings past its place */
    return push * expf(-0.9f * u) * (cosf(1.25f * u) + 0.72f * sinf(1.25f * u));
}

/* A reed bends more towards its tip. */
static void reed(Grove *g, const Bank *bank, const Reed *r, const Fly *fly, int flies) {
    const float *arch = bank->arch + r->first;
    float x = r->x, len = r->len, lean = r->lean * len, foot = (float)g->h + 0.4f, around = 0.f;
    float dir = rnd(r->id, 2) < 0.5f ? -1.f : 1.f;
    int brown = r->fg == 238 ? 94 : 137;
    Brush b = {.g = g, .ink = bank->ink, .chain = -1, .fg = r->fg};
    float blow[MOMENTS];
    int moments = 1; /* at rest one is enough, they are all the same */
    for (int m = 0; m < MOMENTS; m++) {
        blow[m] = wind(g, r, g->t + SPAN * ((double)m / (MOMENTS - 1) - 0.5));
        if (blow[m] != blow[0]) moments = MOMENTS;
    }
    for (b.moment = 1; b.moment <= moments; b.moment++) {
        float bend = blow[b.moment - 1] * len, aside = lean + bend, sag = fabsf(aside) * 0.16f, px = x, py = foot;
        around = fmaxf(around, fabsf(aside) + (0.62f * len + 0.25f * fabsf(bend)) + 8.f);
        for (int s = 0; s <= r->steps; s++) {
            float u = (float)s / (float)r->steps;
            px = x + aside * arch[s], py = foot - len * u + sag * u * u * u;
            brush_to(&b, px, py);
        }
        brush_end(&b);
        if (r->head) {
            int hy = floor_int(py);
            mark(&b, floor_int(px), hy, '#', brown);
            if (len > 8.f) mark(&b, floor_int(px - aside * 1.8f / len), hy + 1, '#', brown);
            mark(&b, floor_int(px + aside * 0.8f / len), hy - 1, '\'', brown);
        } else if (len > 6.f) { /* a blade folding away, from beside the stalk */
            float bx = x + aside * powf(0.45f, 1.8f), by = foot - len * 0.45f;
            b.hidden = true;
            for (int s = 0; s <= 12; s++) {
                float k = (float)s / 12.f;
                brush_to(&b, bx + dir * len * 0.62f * k + bend * 0.25f * k, by - len * 0.30f * k * (1.7f - 1.35f * k));
            }
            brush_end(&b);
            b.hidden = false;
        }
    }

    Fly f[MAX_FLIES]; /* those that are close enough to shine on it */
    int n = 0;
    for (int i = 0; i < flies; i++)
        if (fabsf(fly[i].x - x) < around) f[n++] = fly[i];
    for (int at = b.chain, next; at >= 0; at = next) {
        Ink *k = &b.ink[at];
        int cx = at % g->w, cy = at / g->w, best = 0, all = k->all;
        for (int i = 1; i < 3; i++) /* the glyph of most moments, but a head keeps its shape */
            if (k->ch[i] == '#' ? k->n[i] * 2 >= all : k->ch[best] != '#' && k->n[i] > k->n[best]) best = i;
        int ch = k->ch[best], fg = k->fg[best], c = lit(fg, f, n, (float)cx + 0.5f, (float)cy + 0.5f);
        if (fg == brown) c = c == 150 ? 180 : brown;
        if (moments == 1) all = MOMENTS;
        /* what is only passing by leaves alone what stands there already */
        if ((fg != brown || all >= (ch == '#' ? 2 : 3)) && (all >= 4 || cell_at(g, cx, cy)->ch == ' ')) put(g, cx, cy, ch, faded(c, all));
        next = k->next;
        *k = (Ink){0};
    }
}

static void draw(Grove *g) {
    float w = (float)g->w, h = (float)g->h;
    double t = g->t;
    Fly fly[MAX_FLIES];
    int n = (int)(clampf(w * h / 120.f, 3.f, 34.f) * (0.4f + 0.6f * g->intensity));
    n = imin(n, MAX_FLIES);
    star_field(g, (int)(w * h * 0.010f), (int)(h * 0.32f), 1.3f);
    /* Every light keeps the same slow time. Now and then they fall into step, so that one swell
     * of light crosses the meadow, and then they drift apart again. */
    float step = smooth(-0.15f, 0.55f, noise1(t * 0.021 + 0.35, g->seed + 50u)), loose = 1.f - 0.84f * step;
    for (int i = 0; i < n; i++) {
        uint32_t id = g->seed + 700u + (uint32_t)i * 13u;
        double s = t * (0.027 + 0.024 * rnd(id, 1)) + rnd(id, 2) * 90.0;
        /* slow wander over the whole meadow plus small loops */
        float x = 0.5f + 0.72f * noise1(s, id) + 0.035f * sinf((float)(t * 0.48) + (float)i * 1.7f);
        float y = 0.60f + 0.42f * noise1(s * 1.2 + 40.0, id + 1u) + 0.022f * cosf((float)(t * 0.38) + (float)i);
        double beat = t / 4.7 + (double)(loose * 3.f * rnd(id, 4)) + (double)(loose * 0.8f * noise1(t * 0.05, id + 3u)) - (double)(0.45f * x * (1.f - loose));
        float b = (float)(beat - floor(beat));
        float quiet = smooth(-0.75f, -0.3f, noise1(t * 0.07, id + 6u));
        /* quick swell, long afterglow */
        float glow = b < 0.16f ? smooth(0.f, 0.16f, b) : b < 0.62f ? 1.f - smooth(0.16f, 0.62f, b) : 0.f;
        float low = h * (SHORE + 0.05f + 0.30f * rnd(id, 8));
        fly[i] = (Fly){x * w, y * h, glow * quiet, fmaxf(low, y * h + 1.5f)};
    }
    Fly shining[MAX_FLIES];
    int some = 0;
    for (int i = 0; i < n; i++) {
        if (fly[i].glow > 0.10f) mirror(g, &fly[i]);
        if (fly[i].glow > 0.f) shining[some++] = fly[i];
    }

    const Bank *b = g->mem;
    for (int i = 0; i < b->back; i++) reed(g, b, &b->reed[i], shining, some);
    for (int i = 0; i < n; i += 2) /* half the lights pass behind the front reeds */
        if (fly[i].glow > 0.10f) light(g, fly[i].x, fly[i].y, fminf(fly[i].glow, 0.54f));
    for (int i = b->back; i < b->all; i++) reed(g, b, &b->reed[i], shining, some);
    for (int i = 0; i < n; i++) {
        float glow = fly[i].glow;
        if (glow > 0.10f && ((i & 1) || glow >= 0.55f)) light(g, fly[i].x, fly[i].y, glow);
    }
}

const Scene scene_fireflies = {"fireflies", "small lights pulse among swaying reeds", 18, 0, NULL, layout, draw};
