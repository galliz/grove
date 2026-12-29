/* Turns canvases into the smallest practical stream of terminal output. */
#ifndef GROVE_OUTPUT_H
#define GROVE_OUTPUT_H

#include "grove.h"

typedef enum { COLOR_MONO = 1, COLOR_8 = 8, COLOR_16 = 16, COLOR_256 = 256 } ColorMode;

/* Receives finished batches. Returns false when the output is gone. */
typedef bool (*OutputSink)(void *ctx, const char *data, size_t len);

typedef struct {
    ColorMode colors;
    bool ascii, sync; /* sync: mark every frame as one update, not only the large ones */
    OutputSink sink;
    void *ctx;
    uint32_t *shown; /* what the terminal currently displays */
    int w, h;
    bool full; /* repaint everything next time */
    bool ok;
    int attr; /* active attribute, -1 when unknown */
    uint8_t attr_of[256];
    uint64_t bytes, cells; /* statistics */
    bool marked; /* this frame carries the marks */
    size_t len;
    char buf[16384];
} Output;

void output_init(Output *o, ColorMode colors, bool ascii, bool sync, OutputSink sink, void *ctx);
bool output_resize(Output *o, int w, int h);
void output_invalidate(Output *o);
bool output_frame(Output *o, const Grove *g);
void output_close(Output *o);

int ascii_fallback(int ch);
void xterm_rgb(int index, int rgb[3]);
/* SGR parameters for an attribute, e.g. "38;5;208". */
int output_sgr(ColorMode mode, int attr, char *dst, size_t cap);
const char *output_background(ColorMode mode);

#endif
