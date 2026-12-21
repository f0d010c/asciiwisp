#ifndef RENDERER_H
#define RENDERER_H
#include "scene.h"
#include "settings.h"
#include <stdbool.h>
#include <stdio.h>
#ifndef GLYPHSCAPE_D3D11
#include <glad/gl.h>
#endif
struct GLFWwindow;
struct D3DRendererState;
typedef struct {
    struct GLFWwindow *window;
#ifdef GLYPHSCAPE_D3D11
    struct D3DRendererState *d3d;
#else
    GLuint program,atlas,vao[2],vbo[2];
    GLint res,cell,time,wind,glow,brightness,mouse_pos,mouse_strength,season_tint,season_mix;
#endif
    size_t static_count,particle_count;
    int width,height,cell_width,cell_height;
} Renderer;
void renderer_window_hints(void);
bool renderer_create(Renderer *,struct GLFWwindow *,FILE *);
bool renderer_upload(Renderer *,const Scene *);
bool renderer_draw(Renderer *,const Scene *,const Settings *);
bool renderer_present(Renderer *);
bool renderer_read_bgr(Renderer *,unsigned char *pixels,size_t stride);
void renderer_destroy(Renderer *);
#endif
