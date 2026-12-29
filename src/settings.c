/* Settings are kept as readable lines, "moon = full", in ~/.config/grove/settings. */
#define _GNU_SOURCE
#include "settings.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

Setting settings[SET_COUNT] = {
    [SET_SPEED] = {"speed", "how fast everything moves", {"slow", "normal"}, {0.5, 1}, 1, 1},
    [SET_ACTIVITY] = {"activity", "how much happens: drops, sparks, fireflies", {"less", "normal"}, {0.5, 1}, 1, 1},
    [SET_MOON] = {"moon", "live follows tonight's real moon", {"live", "crescent", "full"}, {-1, 0.12, 0.5}, 0, 0},
    [SET_ECO] = {"eco mode", "fewer frames per second, so motion is less smooth", {"off", "on"}, {0, 1}, 0, 0},
};

/* The path of the file; its folders are made if asked. False if there is no home to put it in. */
static bool locate(char *path, size_t cap, bool make) {
    const char *base = getenv("XDG_CONFIG_HOME"), *below = "";
    if (!base || base[0] != '/') base = getenv("HOME"), below = "/.config";
    if (!base || base[0] != '/') return false;
    int n = snprintf(path, cap, "%s%s/grove/settings", base, below);
    if (n < 0 || (size_t)n >= cap) return false;
    for (char *p = path + 1; make && (p = strchr(p, '/')); p++) {
        *p = 0;
        mkdir(path, 0700); /* most exist already; if one is missing in the end, opening the file fails */
        *p = '/';
    }
    return true;
}

void settings_load(void) {
    char path[4096], line[128], name[32], value[32];
    for (int i = 0; i < SET_COUNT; i++) settings[i].now = settings[i].normal;
    FILE *f = locate(path, sizeof path, false) ? fopen(path, "r") : NULL;
    if (!f) return;
    while (fgets(line, sizeof line, f)) {
        if (sscanf(line, " %31[a-z ]= %31[a-z]", name, value) != 2) continue;
        for (size_t n = strlen(name); n && name[n - 1] == ' ';) name[--n] = 0;
        for (int i = 0; i < SET_COUNT; i++)
            for (int k = 0; k < SET_VALUES && settings[i].value[k]; k++)
                if (!strcmp(settings[i].name, name) && !strcmp(settings[i].value[k], value)) settings[i].now = k;
    }
    fclose(f);
}

bool settings_kept = true;

void settings_save(void) {
    char path[4096];
    FILE *f = locate(path, sizeof path, true) ? fopen(path, "w") : NULL;
    settings_kept = f != NULL;
    if (!f) return;
    for (int i = 0; i < SET_COUNT; i++) fprintf(f, "%s = %s\n", settings[i].name, settings[i].value[settings[i].now]);
    if (ferror(f)) settings_kept = false;
    if (fclose(f)) settings_kept = false;
}
