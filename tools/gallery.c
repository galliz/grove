/* gallery <template.html> <out.html> - records every scene from the real
 * renderer and embeds the frames, so the page works offline from one file.
 * A frame is a flat list [cell, colour, "text", ...] of what changed. Scenes with
 * a moon are recorded many times over, twice for each day of its cycle, and the page picks today's. */
#include "grove.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CLIP 8.0 /* seconds */
#define PHASES 60 /* of the moon, evenly spaced from new to new */

typedef struct {
    const char *scene;
    uint32_t seed;
    double from;
} Take;

static const Take TAKE[] = {
    {"fire", 7, 3},   {"rain", 7, 40},    {"storm", 53, 39.95}, {"ocean", 7, 26}, {"fireflies", 7, 4}, {"night", 7, -1},
    {"aurora", 7, 238},
    {"snow", 7, 20},  {"lake", 7, 5},    {"clouds", 7, 28}, {"pond", 7, 5},     {"desert", 7, 12},
    {"cave", 7, 12},  {"deep", 7, 16},
};
static const int STILL[][2] = {{40, 12}, {34, 46}, {200, 60}};

static const Scene *scene(const char *name) {
    for (int i = 0; i < grove_scene_count; i++)
        if (!strcmp(grove_scenes[i]->name, name)) return grove_scenes[i];
    abort();
}

static void utf8(FILE *f, unsigned c) {
    if (c < 0x80) fputc((int)c, f);
    else if (c < 0x800) fputc((int)(0xC0 | c >> 6), f), fputc((int)(0x80 | (c & 63)), f);
    else fputc((int)(0xE0 | c >> 12), f), fputc((int)(0x80 | (c >> 6 & 63)), f), fputc((int)(0x80 | (c & 63)), f);
}

static void glyph(FILE *f, int ch) {
    if (ch == '"' || ch == '\\') fprintf(f, "\\%c", ch);
    else if (ch == '<') fputs("\\u003c", f); /* never closes the script element */
    else if (ch < 0x80) fputc(ch, f);
    else if (ch >= 0x100 && ch < 0x800) abort(); /* pack() needs these for itself */
    else utf8(f, (unsigned)ch);
}

static void frame(FILE *f, const Grove *g, Cell *old) {
    int n = g->w * g->h;
    bool first = true;
    fputc('[', f);
    for (int i = 0; i < n;) {
        Cell c = g->cur[i];
        if (c.ch == ' ') c.fg = 0;
        if (c.ch == old[i].ch && c.fg == old[i].fg) {
            i++;
            continue;
        }
        fprintf(f, "%s%d,%d,\"", first ? "" : ",", i, c.fg);
        first = false;
        int fg = c.fg, end = (i / g->w + 1) * g->w;
        while (i < end) {
            c = g->cur[i];
            if (c.ch == ' ') c.fg = 0;
            if (c.fg != fg || (c.ch == old[i].ch && c.fg == old[i].fg)) break;
            glyph(f, c.ch);
            old[i++] = c;
        }
        fputc('"', f);
    }
    fputc(']', f);
}

static double meteor_time(const Scene *s, uint32_t seed) { /* wait for one, then rewind a little */
    Grove g;
    grove_open(&g, s, 100, 30, seed, 1.f);
    double found = 0;
    for (int k = 0; k < 6000 && !found; k++) {
        grove_frame(&g, 0.1);
        for (int i = 0; i < 3000; i++)
            if (g.cur[i].fg == 231) found = g.t; /* its head; nothing else there is as bright */
    }
    grove_close(&g);
    return found > 3 ? found - 3 : 0;
}

static void blank(Cell *old, int n) {
    for (int i = 0; i < n; i++) old[i] = (Cell){' ', 0, 0};
}

static bool moonlit(const Scene *s) {
    Grove a, b;
    grove_open(&a, s, 100, 30, 7, 1.f);
    grove_moon = 0.25f;
    grove_open(&b, s, 100, 30, 7, 1.f);
    grove_moon = 0.5f;
    bool differs = memcmp(a.back, b.back, 3000 * sizeof(Cell));
    grove_close(&a);
    grove_close(&b);
    return differs;
}

/* Eight seconds from a moment on. */
static void clip(FILE *f, const Scene *s, uint32_t seed, double from) {
    Grove g;
    static Cell old[3000];
    grove_open(&g, s, 100, 30, seed, 1.f);
    if (s->state_size)
        while (g.t < from) grove_frame(&g, 1.0 / s->fps);
    else
        g.t = from;
    blank(old, 3000);
    for (int n = 0; n < (int)(CLIP * s->fps); n++) {
        fputs(n ? ",\n" : "[", f);
        grove_frame(&g, n ? 1.0 / s->fps : 0.0);
        frame(f, &g, old);
    }
    fputc(']', f);
    grove_close(&g);
}

static void still(FILE *f, const Scene *s, int w, int h, uint32_t seed, double t) {
    Grove g;
    grove_open(&g, s, w, h, seed, 1.f);
    if (s->state_size)
        while (g.t < t) grove_frame(&g, 0.1);
    else
        g.t = t, grove_frame(&g, 0.0);
    Cell *old = malloc((size_t)(w * h) * sizeof *old);
    blank(old, w * h);
    fputc('[', f);
    frame(f, &g, old);
    fputc(']', f);
    free(old);
    grove_close(&g);
}

/* Text is packed by pointing back at what was there before: three characters from U+0100 to U+07FF
 * stand for a length and a distance. Neighbouring phases of the moon have most of their text in common. */
#define SHORTEST 8
#define DIGITS 0x700 /* values of one such character */

static uint32_t mix(const uint16_t *t) {
    uint32_t h = 0;
    for (int i = 0; i < SHORTEST; i++) h = h * 0x01000193u + t[i];
    return (h ^ h >> 15) & 0xFFFFF;
}

static void pack(FILE *in, FILE *out) {
    size_t bytes, n = 0;
    fseek(in, 0, SEEK_END);
    bytes = (size_t)ftell(in);
    rewind(in);
    uint16_t *t = malloc((bytes + SHORTEST) * sizeof *t);
    int64_t *last = malloc((1 << 20) * sizeof *last), *before = malloc((bytes + 1) * sizeof *before);
    if (!t || !last || !before) abort();
    for (int c; (c = fgetc(in)) != EOF;) {
        if (c >= 0xE0) c = (c & 15) << 12 | (fgetc(in) & 63) << 6, c |= fgetc(in) & 63;
        else if (c >= 0xC0) c = (c & 31) << 6 | (fgetc(in) & 63);
        t[n++] = (uint16_t)c;
    }
    for (int i = 0; i < 1 << 20; i++) last[i] = -1;
    fprintf(out, "%zu ", n);
    for (size_t i = 0; i < n;) {
        size_t best = 0, from = 0, step = 1;
        if (i + SHORTEST <= n) {
            int64_t p = last[mix(t + i)];
            for (int tries = 0; p >= 0 && i - (size_t)p < DIGITS * DIGITS && tries < 48; tries++, p = before[p]) {
                size_t most = i - (size_t)p, len = 0; /* never into itself: the page copies whole pieces */
                if (most > n - i) most = n - i;
                if (most > SHORTEST + DIGITS - 1) most = SHORTEST + DIGITS - 1;
                if (most <= best || t[(size_t)p + best] != t[i + best]) continue;
                while (len < most && t[(size_t)p + len] == t[i + len]) len++;
                if (len > best) best = len, from = i - (size_t)p;
            }
        }
        if (best >= SHORTEST) utf8(out, 0x100 + (unsigned)(best - SHORTEST)), utf8(out, 0x100 + (unsigned)(from / DIGITS)), utf8(out, 0x100 + (unsigned)(from % DIGITS)), step = best;
        else utf8(out, t[i]);
        for (; step; step--, i++)
            if (i + SHORTEST <= n) {
                uint32_t h = mix(t + i);
                before[i] = last[h], last[h] = (int64_t)i;
            }
    }
    free(t);
    free(last);
    free(before);
}

int main(int argc, char **argv) {
    if (argc != 3) return 2;
    FILE *in = fopen(argv[1], "rb"), *f = fopen(argv[2], "wb");
    if (!in || !f) return perror("gallery"), 1;
    static char page[1 << 17];
    page[fread(page, 1, sizeof page - 1, in)] = 0;
    fclose(in);
    char *mark = strstr(page, "/*DATA*/");
    if (!mark) return fputs("gallery: template has no /*DATA*/ marker\n", stderr), 1;
    fwrite(page, 1, (size_t)(mark - page), f);
    FILE *raw = tmpfile();
    if (!raw) return perror("gallery"), 1;
    fputc('[', raw);
    for (size_t k = 0; k < sizeof TAKE / sizeof *TAKE; k++) {
        const Scene *s = scene(TAKE[k].scene);
        double from = TAKE[k].from < 0 ? meteor_time(s, TAKE[k].seed) : TAKE[k].from;
        int phases = moonlit(s) ? PHASES : 1;
        fprintf(raw, "%s\n{\"name\":\"%s\",\"about\":\"%s\",\"fps\":%d,\"w\":100,\"h\":30,\"phases\":", k ? "," : "", s->name, s->about, s->fps);
        for (int d = 0; d < phases; d++) {
            grove_moon = phases > 1 ? (float)d / PHASES : 0.5f;
            fputc(d ? ',' : '[', raw);
            clip(raw, s, TAKE[k].seed, from);
        }
        fputs("],\"stills\":[", raw);
        for (size_t i = 0; i < sizeof STILL / sizeof *STILL; i++) {
            fprintf(raw, "%s{\"w\":%d,\"h\":%d,\"phases\":", i ? "," : "", STILL[i][0], STILL[i][1]);
            for (int d = 0; d < phases; d++) {
                grove_moon = phases > 1 ? (float)d / PHASES : 0.5f;
                fputc(d ? ',' : '[', raw);
                still(raw, s, STILL[i][0], STILL[i][1], TAKE[k].seed, from + 2.0);
            }
            fputs("]}", raw);
        }
        fputs("]}", raw);
        grove_moon = 0.5f;
    }
    fputc(']', raw);
    pack(raw, f);
    fclose(raw);
    fputs(mark + strlen("/*DATA*/"), f);
    return fclose(f) ? 1 : 0;
}
