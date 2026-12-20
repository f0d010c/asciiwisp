#ifndef RENDERER_H
#define RENDERER_H
#include "scene.h"
#include "settings.h"
#include <stdbool.h>
#include <stdio.h>
#include <glad/gl.h>
typedef struct {
    GLuint program,atlas,vao[2],vbo[2];
    GLint res,cell,time,wind,glow,brightness,mouse_pos,mouse_strength,season_tint,season_mix;
    size_t static_count,particle_count;
    int width,height,cell_width,cell_height;
} Renderer;
bool renderer_create(Renderer *,FILE *);
bool renderer_upload(Renderer *,const Scene *);
void renderer_draw(Renderer *,const Scene *,const Settings *);
void renderer_destroy(Renderer *);
#endif
