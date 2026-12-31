/* The page of tiles that 'grove' opens when no scene is named. */
#ifndef GROVE_LAUNCHER_H
#define GROVE_LAUNCHER_H

#include "grove.h"

/* Drawn like a scene, but it only changes when a key is pressed. */
extern const Scene launcher;

/* A web page has no settings and nothing to quit. */
typedef enum { IN_TERMINAL, IN_BROWSER, ON_TOUCHSCREEN } Place;
extern Place launcher_place;

/* A letter is its own code, except q, which is KEY_BACK like Esc. */
enum { KEY_LEFT = 256, KEY_RIGHT, KEY_UP, KEY_DOWN, KEY_HOME, KEY_END, KEY_ENTER, KEY_BACK, KEY_POINT, KEY_CLICK };
typedef struct {
    int code; /* 0: nothing of interest */
    int x, y; /* of the mouse, for KEY_POINT and KEY_CLICK */
} Key;

/* Reads the first key in s. Returns its length, or 0 if the rest of it is still to come. */
size_t key_decode(const char *s, size_t n, Key *k);

/* What a key does on a page of w by h cells. */
typedef enum { STAY, PLAY, CHANGED, QUIT } Choice; /* CHANGED: a setting has a new value */
Choice launcher_key(int w, int h, Key k);
const char *launcher_name(void); /* the chosen tile: a scene, or "random" */
int launcher_setting(void);      /* the chosen row of the settings page */

#endif
