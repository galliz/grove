/* The few things that can be set in the launcher, and the file that remembers them. */
#ifndef GROVE_SETTINGS_H
#define GROVE_SETTINGS_H

#include <stdbool.h>

enum { SET_SPEED, SET_ACTIVITY, SET_MOON, SET_ECO, SET_COUNT };
enum { SET_VALUES = 3 }; /* at most */

typedef struct {
    const char *name, *about;
    const char *value[SET_VALUES]; /* NULL: there are fewer */
    double means[SET_VALUES];      /* what each stands for on the command line */
    int normal;
    int now; /* which one is chosen */
} Setting;

extern Setting settings[SET_COUNT];

extern bool settings_kept;       /* false: they could not be saved and end with Grove */

void settings_load(void); /* whatever the file does not say, or says wrongly, stays normal */
void settings_save(void);

#endif
