/* The scene list. Building with -DGROVE_ONLY=<name> makes a single-scene binary. */
#include "grove.h"

#ifdef GROVE_ONLY
#define JOIN2(a, b) a##b
#define JOIN(a, b) JOIN2(a, b)
extern const Scene JOIN(scene_, GROVE_ONLY);
const Scene *const grove_scenes[] = {&JOIN(scene_, GROVE_ONLY)};
#else
extern const Scene scene_fire, scene_rain, scene_storm, scene_ocean, scene_fireflies, scene_night, scene_aurora, scene_snow,
    scene_lake, scene_clouds, scene_pond, scene_desert, scene_cave, scene_deep;
const Scene *const grove_scenes[] = {
    &scene_fire, &scene_rain, &scene_storm, &scene_ocean, &scene_fireflies, &scene_night, &scene_aurora, &scene_snow,
    &scene_lake, &scene_clouds, &scene_pond,  &scene_desert,    &scene_cave,  &scene_deep,
};
#endif
const int grove_scene_count = (int)(sizeof grove_scenes / sizeof *grove_scenes);
