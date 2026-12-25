#ifndef SCENE_INTERNAL_H
#define SCENE_INTERNAL_H
#include "scene.h"
float scene_clamp(float value, float lo, float hi);
float scene_mix(float a, float b, float t);
uint32_t scene_hash(int x, int y, uint32_t seed);
float scene_cell_noise(int x, int y, uint32_t seed);
float scene_noise(float x, float y, uint32_t seed);
bool scene_append(Scene *scene, Glyph glyph);
bool environment_create(Scene *scene, uint32_t seed);
bool make_yggdrasil(Scene *scene, uint32_t seed);
#endif
