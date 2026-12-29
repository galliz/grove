/* rain - droplets bead on a window, merge and slide down, while rain falls outside. */
#include "../grove.h"

static void layout(Grove *g) { glass_layout(g, 0); }

static void draw(Grove *g) {
    glass_rain(g);
    glass_draw(g);
}

const Scene scene_rain = {"rain", "droplets slide down a window while rain falls outside", 18, sizeof(Glass), glass_init, layout, draw};
