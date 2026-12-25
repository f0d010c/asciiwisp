#include "renderer.h"
#include "render_common.h"
#include "embedded_shaders.h"
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <windows.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

static GLuint compile_shader(GLenum type, const char *source, FILE *log)
{
    GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &source, NULL);
    glCompileShader(shader);
    GLint ok = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok)
    {
        char message[2048];
        glGetShaderInfoLog(shader, sizeof message, NULL, message);
        if (log)
        {
            fprintf(log, "Shader error: %s\n", message);
        }
        glDeleteShader(shader);
        return 0;
    }
    return shader;
}

static GLuint make_program(FILE *log)
{
    GLuint vertex = compile_shader(GL_VERTEX_SHADER, vertex_shader, log);
    GLuint fragment = compile_shader(GL_FRAGMENT_SHADER, fragment_shader, log);
    if (!vertex || !fragment)
    {
        if (vertex)
        {
            glDeleteShader(vertex);
        }
        if (fragment)
        {
            glDeleteShader(fragment);
        }
        return 0;
    }
    GLuint program = glCreateProgram();
    glAttachShader(program, vertex);
    glAttachShader(program, fragment);
    glLinkProgram(program);
    glDeleteShader(vertex);
    glDeleteShader(fragment);
    GLint ok;
    glGetProgramiv(program, GL_LINK_STATUS, &ok);
    if (!ok)
    {
        char message[2048];
        glGetProgramInfoLog(program, sizeof message, NULL, message);
        if (log)
        {
            fprintf(log, "Link error: %s\n", message);
        }
        glDeleteProgram(program);
        return 0;
    }
    return program;
}

static GLuint make_atlas(void)
{
    unsigned char *atlas = renderer_atlas_pixels();
    if (!atlas)
    {
        return 0;
    }
    GLuint texture;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RG8, ATLAS_W, ATLAS_H, 0, GL_RG, GL_UNSIGNED_BYTE, atlas);
    free(atlas);
    return texture;
}

void renderer_window_hints(void)
{
    glfwWindowHint(GLFW_CLIENT_API, GLFW_OPENGL_API);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_DEPTH_BITS, 0);
    glfwWindowHint(GLFW_STENCIL_BITS, 0);
    glfwWindowHint(GLFW_SAMPLES, 0);
}

static void make_current(Renderer *renderer)
{
    if (glfwGetCurrentContext() != renderer->window)
    {
        glfwMakeContextCurrent(renderer->window);
    }
}

bool renderer_create(Renderer *renderer, GLFWwindow *window, FILE *log)
{
    memset(renderer, 0, sizeof *renderer);
    renderer->window = window;
    make_current(renderer);
    int version = gladLoadGL((GLADloadfunc)glfwGetProcAddress);
    if (!version)
    {
        if (log)
        {
            fprintf(log, "OpenGL loader failed.\n");
        }
        return false;
    }
    if (log)
    {
        fprintf(log, "OpenGL %d.%d | %s\n", GLAD_VERSION_MAJOR(version),
                GLAD_VERSION_MINOR(version), (const char *)glGetString(GL_RENDERER));
    }
    glfwSwapInterval(0);
    renderer->program = make_program(log);
    renderer->atlas = make_atlas();
    if (!renderer->program || !renderer->atlas)
    {
        renderer_destroy(renderer);
        return false;
    }
    glGenVertexArrays(2, renderer->vao);
    glGenBuffers(2, renderer->vbo);
    for (int i = 0; i < 2; i++)
    {
        glBindVertexArray(renderer->vao[i]);
        glBindBuffer(GL_ARRAY_BUFFER, renderer->vbo[i]);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Glyph), (void *)offsetof(Glyph, x));
        glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(Glyph),
                              (void *)offsetof(Glyph, red));
        glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Glyph),
                              (void *)offsetof(Glyph, kind));
        for (GLuint a = 0; a < 3; a++)
        {
            glEnableVertexAttribArray(a);
            glVertexAttribDivisor(a, 1);
        }
    }
    glUseProgram(renderer->program);
    glUniform1i(glGetUniformLocation(renderer->program, "atlas"), 0);
    GLuint block = glGetUniformBlockIndex(renderer->program, "Frame");
    GLint uniform_size = 0;
    if (block != GL_INVALID_INDEX)
    {
        glGetActiveUniformBlockiv(renderer->program, block, GL_UNIFORM_BLOCK_DATA_SIZE,
                                  &uniform_size);
    }
    if (uniform_size != (GLint)sizeof(RenderUniforms))
    {
        if (log)
        {
            fprintf(log, "Unexpected OpenGL uniform buffer layout.\n");
        }
        renderer_destroy(renderer);
        return false;
    }
    glUniformBlockBinding(renderer->program, block, 0);
    glGenBuffers(1, &renderer->uniforms);
    glBindBuffer(GL_UNIFORM_BUFFER, renderer->uniforms);
    glBufferData(GL_UNIFORM_BUFFER, sizeof(RenderUniforms), NULL, GL_DYNAMIC_DRAW);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    return glGetError() == GL_NO_ERROR;
}

bool renderer_upload(Renderer *renderer, const Scene *scene)
{
    make_current(renderer);
    GLuint image = 0;
    if (scene->image)
    {
        glGenTextures(1, &image);
        glBindTexture(GL_TEXTURE_2D, image);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, scene->image_width, scene->image_height,
                     0, GL_RGBA, GL_UNSIGNED_BYTE, scene->image);
        if (glGetError() != GL_NO_ERROR)
        {
            glDeleteTextures(1, &image);
            return false;
        }
    }
    glDeleteTextures(1, &renderer->image);
    renderer->image = image;
    renderer->width = scene->width;
    renderer->height = scene->height;
    renderer->cell_width = scene->cell_width;
    renderer->cell_height = scene->cell_height;
    renderer->static_count = scene->count;
    renderer->particle_count = scene->particle_count;
    glBindBuffer(GL_ARRAY_BUFFER, renderer->vbo[0]);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(scene->count * sizeof(Glyph)), scene->glyphs,
                 GL_STATIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, renderer->vbo[1]);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(scene->particle_count * sizeof(Glyph)), NULL,
                 GL_STREAM_DRAW);
    return glGetError() == GL_NO_ERROR;
}

bool renderer_draw(Renderer *renderer, const Scene *scene, const Settings *options)
{
    make_current(renderer);
    glViewport(0, 0, renderer->width, renderer->height);
    float clear_color[4];
    renderer_clear_color(clear_color, scene->scene_id);
    glClearColor(clear_color[0], clear_color[1], clear_color[2], clear_color[3]);
    glClear(GL_COLOR_BUFFER_BIT);
    RenderUniforms uniforms;
    renderer_frame_uniforms(&uniforms, scene, options);
    glUseProgram(renderer->program);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, renderer->image ? renderer->image : renderer->atlas);
    glBindBuffer(GL_UNIFORM_BUFFER, renderer->uniforms);
    glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof uniforms, &uniforms);
    glBindBufferBase(GL_UNIFORM_BUFFER, 0, renderer->uniforms);
    glBindVertexArray(renderer->vao[0]);
    glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, (GLsizei)renderer->static_count);
    if (renderer->particle_count)
    {
        glBindVertexArray(renderer->vao[1]);
        glBindBuffer(GL_ARRAY_BUFFER, renderer->vbo[1]);
        glBufferSubData(GL_ARRAY_BUFFER, 0, (GLsizeiptr)(renderer->particle_count * sizeof(Glyph)),
                        scene->particle_glyphs);
        glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, (GLsizei)renderer->particle_count);
    }
    return true;
}

bool renderer_present(Renderer *renderer)
{
    make_current(renderer);
    glfwSwapBuffers(renderer->window);
    return true;
}

bool renderer_read_bgr(Renderer *renderer, unsigned char *pixels, size_t stride)
{
    if (stride != (((size_t)renderer->width * 3 + 3u) & ~3u))
    {
        return false;
    }
    make_current(renderer);
    glPixelStorei(GL_PACK_ALIGNMENT, 4);
    glReadBuffer(GL_BACK);
    glReadPixels(0, 0, renderer->width, renderer->height, GL_BGR, GL_UNSIGNED_BYTE, pixels);
    return glGetError() == GL_NO_ERROR;
}

void renderer_destroy(Renderer *renderer)
{
    if (!renderer->window)
    {
        return;
    }
    make_current(renderer);
    if (renderer->program)
    {
        glDeleteProgram(renderer->program);
    }
    glDeleteTextures(1, &renderer->image);
    if (renderer->atlas)
    {
        glDeleteTextures(1, &renderer->atlas);
    }
    if (renderer->uniforms)
    {
        glDeleteBuffers(1, &renderer->uniforms);
    }
    if (renderer->vbo[0] || renderer->vbo[1])
    {
        glDeleteBuffers(2, renderer->vbo);
    }
    if (renderer->vao[0] || renderer->vao[1])
    {
        glDeleteVertexArrays(2, renderer->vao);
    }
    memset(renderer, 0, sizeof *renderer);
}
