/* The launcher: framed pictures to choose a scene from, fitted to any window, and the settings page. */
#include "launcher.h"
#include "settings.h"

#include <math.h>
#include <string.h>

#define ART_W 28
#define ART_H 5
#define LEAST_W 12 /* less of a picture says too little */
#define LEAST_H 3

typedef struct {
    const char *name;
    const char *about;  /* NULL: what the scene says about itself */
    int moon_x, moon_y; /* where the moon stands behind the picture; 0: none */
    const uint8_t (*pal)[26]; /* the colours of its key: dimmed, full */
    const char *art, *key;
} Tile;

#include "tiles.inc"

enum { TILES = sizeof tiles / sizeof *tiles, SETTINGS = TILES - 1 };
_Static_assert(TILES == 16, "plan() wants a number that fills rows of 2, 4 and 8");

enum { FRAME = 239, NAME = 250, QUIET = 242, CHOSEN = 223 };

static struct {
    int at; /* the chosen tile */
    bool settings;
    int row; /* the chosen setting */
} page;

/* ---------- where everything goes ---------- */

typedef struct {
    bool framed, names; /* names: too small for tiles, so a list of names with one picture above */
    int cols;
    int x, y, w, h; /* the first tile */
    int dx, dy;     /* from one tile to the next */
    int pw, ph;     /* how much of a picture shows */
    int from, rows; /* names: the rows in view */
} Plan;

/* The columns that give the largest pictures; without frames if they do not fit. */
static Plan plan(int w, int h) {
    static const int columns[] = {4, 2, 8};
    Plan p = {0};
    int gap = w >= 150 ? 3 : 1;
    for (int framed = 1; framed >= 0; framed--) {
        for (int i = 0; i < 3; i++) {
            int cols = columns[i], rows = TILES / cols, sides = framed ? 4 : 0, lines = framed ? 2 : 1;
            int pw = imin(ART_W, (w - gap * (cols - 1)) / cols - sides);
            int dy = (h - 3) / rows, ph = imin(ART_H, dy - lines);
            if (pw < LEAST_W || ph < LEAST_H || pw * ph <= p.pw * p.ph) continue;
            p = (Plan){.framed = framed, .cols = cols, .w = pw + sides, .h = ph + lines, .pw = pw, .ph = ph};
            p.dx = p.w + gap;
            p.dy = imin(dy, p.h + (h > 40 ? 2 : 0));
            p.x = (w - p.dx * cols + gap) / 2;
            p.y = (h - 1 - p.dy * (rows - 1) - p.h) / 2;
        }
        if (p.cols) return p;
    }
    p.names = true;
    p.cols = w >= 40 ? 4 : w >= 22 ? 2 : 1;
    p.w = p.dx = imax(1, w / p.cols);
    p.h = p.dy = 1;
    p.rows = imax(1, imin(TILES / p.cols, h - 1));
    p.from = imax(0, imin(TILES / p.cols - p.rows, page.at / p.cols - p.rows / 2));
    int room = h - 1 - p.rows;
    if (room >= LEAST_H) p.pw = imin(ART_W, w), p.ph = imin(ART_H, imax(LEAST_H, room - 1));
    p.y = p.ph + (room > p.ph) - p.from;
    return p;
}

Place launcher_place = IN_TERMINAL;
static bool missing(int k) { return k == SETTINGS && launcher_place != IN_TERMINAL; } /* its place stays empty */
static bool in_view(const Plan *p, int k) { return !missing(k) && (!p->names || (k / p->cols >= p->from && k / p->cols < p->from + p->rows)); }

static int tile_at(const Plan *p, int x, int y) {
    for (int k = 0; k < TILES; k++) {
        int dx = x - p->x - k % p->cols * p->dx, dy = y - p->y - k / p->cols * p->dy;
        if (in_view(p, k) && dx >= 0 && dx < p->w && dy >= 0 && dy < p->h) return k;
    }
    return -1;
}

/* ---------- drawing ---------- */

static int text(Grove *g, int x, int y, const char *s, int fg) {
    for (; *s; s++) put(g, x++, y, *s, fg);
    return x;
}
static void centred(Grove *g, int x, int w, int y, const char *s, int fg) { text(g, x + (w - (int)strlen(s)) / 2, y, s, fg); }

/* The moon of the pictures, lit as it will be in the scenes. */
static void small_moon(Grove *g, int x, int y, bool full) {
    static const char *const face[] = {".dYYb.", "8oc@@8", "`Y@@P\xB4"};
    float edge = cosf(TAU * grove_moon);
    for (int j = 0; j < 3; j++)
        for (int i = 0; i < 6; i++) {
            float u = ((float)i - 2.5f) / 3.f, v = ((float)j - 1.f) / 1.5f, half = sqrtf(1.f - v * v);
            bool lit = grove_moon < 0.5f ? u >= edge * half - 0.05f : u <= 0.05f - edge * half;
            put(g, x + i, y + j, (unsigned char)face[j][i], lit ? (full ? 230 : 144) : full ? 236 : 235);
        }
}

/* The middle of the picture, as much of it as w by h cells hold, in full colours or dimmed. */
static void picture(Grove *g, const Tile *t, bool full, int x, int y, int w, int h) {
    Cell cells[ART_W * ART_H];
    for (int i = 0; i < w * h; i++) cells[i] = (Cell){' ', 0, 0};
    Grove small = {.w = w, .h = h, .cur = cells}; /* drawing outside a canvas does nothing */
    int left = (ART_W - w) / 2, top = h < ART_H;
    if (t->moon_y) small_moon(&small, t->moon_x - left, t->moon_y - top, full);
    stamp_keyed(&small, -left, -top, t->art, t->key, t->pal[full]);
    for (int i = 0; i < w * h; i++)
        if (cells[i].ch != ' ') put(g, x + i % w, y + i / w, cells[i].ch, cells[i].fg);
}

static void frame(Grove *g, const Plan *p, int x, int y, int fg) {
    int right = x + p->w - 1, low = y + p->h - 1;
    for (int i = x; i <= right; i++) {
        if (p->framed) put(g, i, y, '-', fg);
        put(g, i, low, '-', fg);
    }
    if (!p->framed) return;
    for (int j = y + 1; j < low; j++) put(g, x, j, '|', fg), put(g, right, j, '|', fg);
    put(g, x, y, '.', fg), put(g, right, y, '.', fg);
    put(g, x, low, '\'', fg), put(g, right, low, '\'', fg);
}

static void tile(Grove *g, const Plan *p, int k) {
    const Tile *t = &tiles[k];
    int x = p->x + k % p->cols * p->dx, y = p->y + k / p->cols * p->dy, wide = (int)strlen(t->name);
    bool on = k == page.at;
    if (!in_view(p, k)) return;
    int at = x + (p->w - wide) / 2, low = y + p->h - 1, fg = on ? CHOSEN : NAME;
    if (!p->names) {
        frame(g, p, x, y, on ? CHOSEN : FRAME);
        picture(g, t, on, x + (p->framed ? 2 : 0), y + p->framed, p->pw, p->ph);
        put(g, at - 1, low, ' ', 0), put(g, at + wide, low, ' ', 0);
        if (on) put(g, at - 2, low, '[', fg), put(g, at + wide + 1, low, ']', fg);
    } else if (on) {
        put(g, at - 1, low, '>', fg);
    }
    text(g, at, low, t->name, fg);
}

/* The keys, in pairs of name and effect, on the last line. Narrow windows leave out the last ones. */
static void keys(Grove *g, const char *const *pair, int count) {
    int gap = g->w < 60 ? 2 : 4, wide = -gap, n = 0;
    for (; n < count; n++) {
        int more = (int)(strlen(pair[2 * n]) + strlen(pair[2 * n + 1])) + 1 + gap;
        if (n && wide + more > g->w) break;
        wide += more;
    }
    if (g->h < 2) return;
    int x = imax(0, (g->w - wide) / 2);
    for (int i = 0; i < n; i++) x = text(g, text(g, x, g->h - 1, pair[2 * i], CHOSEN) + 1, g->h - 1, pair[2 * i + 1], QUIET) + gap;
}

static const char *about(const Tile *t) {
    if (t->about) return t->about;
    for (int i = 0; i < grove_scene_count; i++)
        if (!strcmp(grove_scenes[i]->name, t->name)) return grove_scenes[i]->about;
    return "";
}

/* ---------- settings ---------- */

enum { VALUES_AT = 14, VALUE_W = 12, ROW_W = VALUES_AT + 2 * VALUE_W + 8 };

typedef struct {
    bool all; /* every value shows; otherwise only the one that is chosen */
    int x, y, dy, from, rows;
} Rows;

static Rows rows_in(int w, int h) {
    Rows r = {.all = w >= ROW_W, .dy = h >= 14 ? 2 : 1, .rows = imax(1, imin(SET_COUNT, h - 1))};
    r.x = imax(0, (w - (r.all ? ROW_W : VALUES_AT + 8)) / 2);
    r.y = imax(0, (h - 1 - r.dy * (r.rows - 1)) / 2);
    r.from = imax(0, imin(SET_COUNT - r.rows, page.row - r.rows / 2));
    return r;
}

static void draw_settings(Grove *g) {
    Rows r = rows_in(g->w, g->h);
    int low = r.y + r.dy * (r.rows - 1);
    if (r.y >= 2) centred(g, 0, g->w, r.y - 2, "S e t t i n g s", CHOSEN);
    for (int i = r.from; i < r.from + r.rows; i++) {
        const Setting *s = &settings[i];
        int y = r.y + (i - r.from) * r.dy, fg = i == page.row ? CHOSEN : NAME;
        if (i == page.row) put(g, r.x, y, '>', fg);
        text(g, r.x + 2, y, s->name, fg);
        if (!r.all) text(g, r.x + VALUES_AT, y, s->value[s->now], fg);
        for (int k = 0; r.all && k < SET_VALUES && s->value[k]; k++) {
            int x = r.x + VALUES_AT + k * VALUE_W, end = text(g, x + 2, y, s->value[k], k == s->now ? fg : QUIET);
            if (k == s->now) put(g, x, y, '[', fg), put(g, end + 1, y, ']', fg);
        }
    }
    const char *note = settings_kept ? settings[page.row].about : "this cannot be saved and ends with grove";
    if (low < g->h - 2 && (int)strlen(note) <= g->w) centred(g, 0, g->w, g->h - 2, note, NAME);
    static const char *const does[] = {"arrows", "change", "esc", "back"};
    keys(g, does, 2);
}

static Choice settings_key(int w, int h, Key k) {
    Setting *s = &settings[page.row];
    int step = 0, was = s->now, count = 1;
    switch (k.code) {
    case KEY_BACK: page.settings = false; break;
    case KEY_UP: page.row = (page.row + SET_COUNT - 1) % SET_COUNT; break;
    case KEY_DOWN: page.row = (page.row + 1) % SET_COUNT; break;
    case KEY_LEFT: step = -1; break;
    case KEY_RIGHT:
    case KEY_ENTER: step = 1; break;
    case KEY_POINT:
    case KEY_CLICK: {
        Rows r = rows_in(w, h);
        int row = k.y - r.y, value = (k.x - r.x - VALUES_AT) / VALUE_W;
        if (row < 0 || row % r.dy || row / r.dy >= r.rows) return STAY;
        page.row = r.from + row / r.dy;
        if (k.code == KEY_POINT) return STAY;
        s = &settings[page.row], was = s->now;
        if (!r.all) step = 1;
        else if (k.x >= r.x + VALUES_AT && value < SET_VALUES && s->value[value]) s->now = value;
    }
    }
    while (count < SET_VALUES && s->value[count]) count++;
    s->now = (s->now + step + count) % count;
    return s->now != was ? CHANGED : STAY;
}

/* ---------- the page ---------- */

static void draw(Grove *g) {
    if (page.settings) {
        draw_settings(g);
        return;
    }
    Plan p = plan(g->w, g->h);
    for (int k = 0; k < TILES; k++) tile(g, &p, k);
    const Tile *t = &tiles[page.at];
    if (p.names) {
        if (p.ph) picture(g, t, true, (g->w - p.pw) / 2, 0, p.pw, p.ph);
    } else {
        centred(g, 0, g->w, imax(0, p.y - 2), "g r o v e", CHOSEN);
        if ((int)strlen(about(t)) <= g->w) centred(g, 0, g->w, g->h - 2, about(t), NAME);
    }
    const char *const does[] = {"arrows", "choose", "enter", page.at == SETTINGS ? "open" : "play", "esc", "back", "q", "quit"};
    static const char *const touch[] = {"tap", "play", "tap again", "back"};
    if (launcher_place == ON_TOUCHSCREEN) keys(g, touch, 2);
    else keys(g, does, launcher_place == IN_BROWSER ? 3 : 4);
}

const Scene launcher = {.name = "launcher", .about = "", .fps = 1, .draw = draw};

/* ---------- keys ---------- */

const char *launcher_name(void) { return tiles[page.at].name; }
int launcher_setting(void) { return page.row; }

Choice launcher_key(int w, int h, Key k) {
    if (page.settings) return settings_key(w, h, k);
    Plan p = plan(w, h);
    int at = page.at, step = 0, under;
    switch (k.code) {
    case KEY_BACK: return QUIT;
    case KEY_RIGHT: step = 1; break;
    case KEY_LEFT: step = -1; break;
    case KEY_DOWN: step = p.cols; break;
    case KEY_UP: step = -p.cols; break;
    case KEY_HOME: at = 0; break;
    case KEY_END: at = 0, step = -1; break;
    case KEY_POINT:
    case KEY_CLICK:
        if ((under = tile_at(&p, k.x, k.y)) < 0) return STAY;
        at = under;
        break;
    default: /* a first letter; again for the next one that has it */
        for (int i = TILES - 1; i > 0; i--)
            if (tiles[(page.at + i) % TILES].name[0] == k.code && !missing((page.at + i) % TILES)) at = page.at + i;
    }
    page.at = (at + step + TILES) % TILES;
    if (missing(page.at)) page.at = (page.at + step + TILES) % TILES; /* only a step leads there, the next one away */
    if (k.code != KEY_ENTER && k.code != KEY_CLICK) return STAY;
    if (page.at != SETTINGS) return PLAY;
    page.settings = true;
    return STAY;
}

size_t key_decode(const char *s, size_t n, Key *k) {
    *k = (Key){0};
    if (!n) return 0;
    if (s[0] != '\x1b') {
        char c = s[0];
        k->code = c == '\r' || c == '\n' || c == ' ' ? KEY_ENTER : c == '\t' ? KEY_RIGHT : c == 'q' || c == 'Q' ? KEY_BACK : c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c >= 'a' && c <= 'z' ? c : 0;
        return 1;
    }
    if (n < 2) return 0;
    if (s[1] == '\x1b') { /* Esc, and then something else */
        k->code = KEY_BACK;
        return 1;
    }
    if (s[1] != '[' && s[1] != 'O') return 2; /* a key with Alt */
    bool mouse = n > 2 && s[2] == '<';
    int v[3] = {0}, at = 0;
    size_t i = 2 + mouse;
    for (; i < n && s[i] < '@'; i++) {
        if (s[i] >= '0' && s[i] <= '9') v[at] = imin(9999, v[at] * 10 + s[i] - '0');
        else if (s[i] == ';' && at < 2) at++;
    }
    if (i >= n) return n < 32 ? 0 : n;
    char last = s[i++];
    if (mouse) { /* button; column; row, then M for down and m for up */
        k->x = v[1] - 1, k->y = v[2] - 1;
        if (!(v[0] & 64)) k->code = last == 'm' && !(v[0] & 35) ? KEY_CLICK : KEY_POINT;
        return i;
    }
    switch (last) {
    case 'A': k->code = KEY_UP; break;
    case 'B': k->code = KEY_DOWN; break;
    case 'C': k->code = KEY_RIGHT; break;
    case 'D':
    case 'Z': k->code = KEY_LEFT; break;
    case 'H': k->code = KEY_HOME; break;
    case 'F': k->code = KEY_END; break;
    case '~': k->code = v[0] == 1 || v[0] == 7 ? KEY_HOME : v[0] == 4 || v[0] == 8 ? KEY_END : 0; break;
    }
    return i;
}
