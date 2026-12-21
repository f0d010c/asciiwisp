#ifndef RENDER_COMMON_H
#define RENDER_COMMON_H
#include "scene/scene.h"
#include "config/settings.h"

#define TILE_W 24
#define TILE_H 32
#define ATLAS_W (TILE_W * 16)
#define ATLAS_H (TILE_H * 6)

typedef struct
{
    float resolution[2];
    float cell[2];
    float clock;
    float wind;
    float glow;
    float brightness;
    float mouse_pos[2];
    float mouse_strength;
    float season_mix;
    float season_tint[3];
    float padding;
} RenderUniforms;

unsigned char *renderer_atlas_pixels(void);
void renderer_frame_uniforms(RenderUniforms *uniforms, const Scene *scene,
                             const Settings *settings);
void renderer_clear_color(float color[4], int scene);
#endif
