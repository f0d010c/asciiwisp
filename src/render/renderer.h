#ifndef RENDERER_H
#define RENDERER_H
#include "scene/scene.h"
#include "config/settings.h"
#include <stdbool.h>
#include <stdio.h>
#ifndef ASCIIWISP_D3D11
#include <glad/gl.h>
#endif
struct GLFWwindow;
struct D3DRendererState;

typedef struct
{
    struct GLFWwindow *window;
#ifdef ASCIIWISP_D3D11
    struct D3DRendererState *d3d;
#else
    GLuint program;
    GLuint atlas;
    GLuint image;
    GLuint vao[2];
    GLuint vbo[2];
    GLuint uniforms;
#endif
    size_t static_count;
    size_t particle_count;
    int width;
    int height;
    int cell_width;
    int cell_height;
} Renderer;

void renderer_window_hints(void);
bool renderer_create(Renderer *renderer, struct GLFWwindow *window, FILE *log);
bool renderer_upload(Renderer *renderer, const Scene *scene);
bool renderer_rebuild_scene(Renderer *renderer, Scene *scene, int width, int height, int cell_width,
                            int cell_height, const Settings *settings, float clock);
bool renderer_draw(Renderer *renderer, const Scene *scene, const Settings *settings);
bool renderer_present(Renderer *renderer);
bool renderer_read_bgr(Renderer *renderer, unsigned char *pixels, size_t stride);
void renderer_destroy(Renderer *renderer);
#endif
