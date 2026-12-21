#ifndef RENDER_COMMON_H
#define RENDER_COMMON_H
#include "scene.h"
#include "settings.h"

#define TILE_W 24
#define TILE_H 32
#define ATLAS_W (TILE_W*16)
#define ATLAS_H (TILE_H*6)

typedef struct {
    float resolution[2],cell[2];
    float clock,wind,glow,brightness;
    float mouse_pos[2],mouse_strength,season_mix;
    float season_tint[3],padding;
} RenderUniforms;

unsigned char *renderer_atlas_pixels(void);
void renderer_frame_uniforms(RenderUniforms *,const Scene *,const Settings *);
void renderer_clear_color(float color[4],int scene);
#endif
