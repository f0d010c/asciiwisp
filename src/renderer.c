#include "renderer.h"
#include "render_common.h"
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <windows.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

// The vertex shader animates glyph instances; the fragment shader draws the glyph and glow.
static const char *vertex_shader =
    "#version 330 core\n"
    "layout(location = 0) in vec3 positionGlyph;\n"
    "layout(location = 1) in vec4 tint;\n"
    "layout(location = 2) in vec2 kindPhase;\n"
    "uniform vec2 resolution;\n"
    "uniform vec2 cell;\n"
    "uniform float clockTime;\n"
    "uniform float wind;\n"
    "uniform vec2 mousePos;\n"
    "uniform float mouseStrength;\n"
    "uniform vec3 seasonTint;\n"
    "uniform float seasonMix;\n"
    "out vec2 uv;\n"
    "out vec4 color;\n"
    "flat out float kind;\n"
    "const vec2 corners[4] = vec2[4](vec2(0, 0), vec2(1, 0), vec2(0, 1), vec2(1, 1));\n"
    "\n"
    "void main()\n"
    "{\n"
    "    vec2 corner = corners[gl_VertexID];\n"
    "    vec2 pos = positionGlyph.xy;\n"
    "    kind = kindPhase.x;\n"
    "    float phase = kindPhase.y;\n"
    "    float height = clamp(0.875 - pos.y / resolution.y, 0.0, 0.8);\n"
    "    if (kind > 0.5 && kind < 2.5)\n"
    "    {\n"
    "        float gust =\n"
    "            sin(clockTime * 0.52 - pos.x / resolution.y * 5.7 + pos.y / resolution.y * 4.2) +\n"
    "            0.45 * sin(clockTime * 1.1 - pos.x / resolution.y * 7.0);\n"
    "        pos.x += gust * height * height * resolution.y * 0.018 * wind;\n"
    "        vec2 fromMouse = pos - mousePos;\n"
    "        float proximity = max(0.0, 1.0 - length(fromMouse) / (resolution.y * .14));\n"
    "        pos += fromMouse * proximity * proximity * mouseStrength * 0.035 * height;\n"
    "        if (kind > 1.5)\n"
    "            pos.y += sin(clockTime * 1.13 + phase) * 0.55 * wind;\n"
    "    }\n"
    "    float motionTime = clockTime * wind;\n"
    "    float normalizedY = pos.y / resolution.y;\n"
    "    if (kind == 7.0)\n"
    "    {\n"
    "        float travel =\n"
    "            sin(motionTime * 1.35 - pos.x / resolution.x * 12.0 + normalizedY * 23.0 + phase * .21);\n"
    "        pos.y += travel * cell.y * (.24 + .32 * normalizedY);\n"
    "        pos.x += sin(motionTime * .7 + phase) * cell.x * .14;\n"
    "    }\n"
    "    if (kind == 8.0)\n"
    "    {\n"
    "        float speed = .48 + .35 * (.5 + .5 * sin(phase));\n"
    "        pos.y = mod(pos.y + motionTime * resolution.y * speed, resolution.y);\n"
    "        pos.x = mod(pos.x - motionTime * resolution.y * (.025 + .015 * sin(phase)), resolution.x);\n"
    "    }\n"
    "    if (kind == 10.0 || kind == 16.0)\n"
    "    {\n"
    "        pos.x += sin(motionTime * .17 + pos.y / resolution.y * 5.7 + phase * .38) * cell.x * 1.20;\n"
    "        pos.y += sin(motionTime * .13 + phase + pos.x / resolution.x * 4.4) * cell.y * .60;\n"
    "    }\n"
    "    if (kind == 12.0)\n"
    "    {\n"
    "        pos.y = resolution.y * .14 + mod(pos.y - resolution.y * .14 -\n"
    "                                             motionTime * resolution.y * (.052 + .02 * sin(phase)),\n"
    "                                         resolution.y * .70);\n"
    "        pos.x += sin(motionTime * .78 + phase + pos.y / resolution.y * 8.0) * resolution.y * .045;\n"
    "    }\n"
    "    if (kind == 13.0)\n"
    "    {\n"
    "        float ribbon = sin(motionTime * .36 - pos.x / resolution.x * 8.0 + phase * .16) +\n"
    "                       .40 * sin(motionTime * .68 + pos.x / resolution.x * 17.0);\n"
    "        pos.y += ribbon * resolution.y * .016;\n"
    "        pos.x += sin(motionTime * .19 + pos.y / resolution.y * 4.6) * cell.x * .9;\n"
    "    }\n"
    "    if (kind == 14.0)\n"
    "        pos.x += sin(motionTime * 1.3 + phase) * cell.x * .22;\n"
    "    if (kind == 17.0)\n"
    "    {\n"
    "        float angle = motionTime * .014;\n"
    "        vec2 center = vec2(resolution.x * .50, resolution.y * .50);\n"
    "        float c = cos(angle), s = sin(angle);\n"
    "        vec2 offsetFromCenter = pos - center;\n"
    "        vec2 disk = vec2(\n"
    "            dot(offsetFromCenter, vec2(.9781476, .2079117)),\n"
    "            dot(offsetFromCenter, vec2(-.2079117, .9781476)) * 1.90\n"
    "        );\n"
    "        disk = mat2(c, s, -s, c) * disk;\n"
    "        disk.y /= 1.90;\n"
    "        pos = center + mat2(.9781476, .2079117, -.2079117, .9781476) * disk;\n"
    "    }\n"
    "    if (kind == 7.0 || kind == 10.0 || kind == 13.0 || kind == 17.0)\n"
    "    {\n"
    "        vec2 away = pos - mousePos;\n"
    "        float nearMouse = max(0.0, 1.0 - length(away) / (resolution.y * .12));\n"
    "        pos += away * nearMouse * nearMouse * mouseStrength * .05;\n"
    "    }\n"
    "    vec2 scale = cell * vec2(1.38, 1.35);\n"
    "    if (kind == 8.0)\n"
    "        scale *= vec2(.90, 1.55);\n"
    "    vec2 offset = (corner - 0.5) * scale;\n"
    "    if (kind > 3.5 && kind < 4.5)\n"
    "    {\n"
    "        float c = cos(phase), s = sin(phase);\n"
    "        offset = mat2(c, s, -s, c) * offset * .91;\n"
    "    }\n"
    "    if (kind == 6.0 || kind == 12.0)\n"
    "        offset *= 1.5;\n"
    "    vec2 pixel = pos + offset;\n"
    "    gl_Position =\n"
    "        vec4(pixel.x / resolution.x * 2.0 - 1.0, 1.0 - pixel.y / resolution.y * 2.0, 0, 1);\n"
    "    float ch = clamp(positionGlyph.z - 32.0, 0.0, 95.0);\n"
    "    vec2 tile = vec2(mod(ch, 16.0), floor(ch / 16.0));\n"
    "    uv = (tile + mix(vec2(0.02), vec2(0.98), corner)) / vec2(16.0, 6.0);\n"
    "    color = tint;\n"
    "    if (kind > 1.5 && kind < 2.5)\n"
    "    {\n"
    "        color.a *= 0.93 + 0.07 * sin(clockTime * 1.1 + phase);\n"
    "        color.rgb *= 0.94 + 0.12 * sin(clockTime * 0.65 + phase * 2.3);\n"
    "    }\n"
    "    if ((kind > 1.5 && kind < 2.5) || (kind > 3.5 && kind < 4.5))\n"
    "    {\n"
    "        float lum = max(color.r, max(color.g, color.b));\n"
    "        color.rgb = mix(color.rgb, seasonTint * lum, seasonMix);\n"
    "    }\n"
    "    if (kind > 2.5 && kind < 3.5)\n"
    "    {\n"
    "        float star = sin(clockTime * (0.6 + 0.15 * sin(phase)) + phase);\n"
    "        color.a *= 0.58 + 0.42 * star * star;\n"
    "    }\n"
    "    if (kind == 7.0)\n"
    "    {\n"
    "        float crest = .5 + .5 * sin(motionTime * 1.4 + phase + pos.x / resolution.x * 15.0);\n"
    "        color.rgb *= .78 + .32 * crest;\n"
    "    }\n"
    "    if (kind == 8.0)\n"
    "    {\n"
    "        color.a *= .78 + .22 * sin(motionTime + phase);\n"
    "    }\n"
    "    if (kind == 9.0)\n"
    "    {\n"
    "        color.a *= .84 + .16 * abs(sin(clockTime * .67 + phase));\n"
    "    }\n"
    "    if (kind == 10.0 || kind == 16.0)\n"
    "    {\n"
    "        color.a *= .82 + .18 * sin(motionTime * .32 + phase);\n"
    "    }\n"
    "    if (kind == 11.0)\n"
    "    {\n"
    "        float heat = .66 + .34 * sin(motionTime * 2.7 - normalizedY * 21.0 + phase * .17);\n"
    "        color.rgb *= .78 + .32 * heat;\n"
    "        color.a *= .87 + .13 * heat;\n"
    "    }\n"
    "    if (kind == 12.0)\n"
    "    {\n"
    "        float y = pos.y / resolution.y;\n"
    "        color.a *= smoothstep(.14, .28, y) * (1.0 - smoothstep(.72, .84, y));\n"
    "        color.a *= .68 + .32 * abs(sin(clockTime * 2.3 + phase));\n"
    "    }\n"
    "    if (kind == 13.0)\n"
    "    {\n"
    "        float pulse =\n"
    "            .5 + .5 * sin(motionTime * .55 - pos.x / resolution.x * 10.0 + normalizedY * 8.0);\n"
    "        color.rgb *= .84 + .25 * pulse;\n"
    "        color.a *= .72 + .28 * pulse;\n"
    "    }\n"
    "    if (kind == 14.0)\n"
    "        color.a *= .71 + .29 * abs(sin(motionTime * 1.5 + phase));\n"
    "    if (kind == 15.0)\n"
    "    {\n"
    "        float flash = pow(max(0.0, sin(motionTime * .43 + .9)), 64.0);\n"
    "        color.a *= flash;\n"
    "    }\n"
    "    if (kind == 17.0)\n"
    "    {\n"
    "        color.a *= .86 + .14 * abs(sin(motionTime * .7 + phase));\n"
    "    }\n"
    "}\n";
static const char *fragment_shader =
    "#version 330 core\n"
    "in vec2 uv;\n"
    "in vec4 color;\n"
    "flat in float kind;\n"
    "out vec4 FragColor;\n"
    "uniform sampler2D atlas;\n"
    "uniform float glow;\n"
    "uniform float brightness;\n"
    "\n"
    "void main()\n"
    "{\n"
    "    vec2 mask = texture(atlas, uv).rg;\n"
    "    float strength = kind == 6.0    ? 1.8\n"
    "                     : kind == 5.0  ? 0.25\n"
    "                     : kind == 8.0  ? 0.45\n"
    "                     : kind == 16.0 ? 0.46\n"
    "                     : kind == 15.0 ? 1.9\n"
    "                     : kind > 1.5   ? 1.12\n"
    "                                    : 0.42;\n"
    "    float halo = mask.g * glow * strength;\n"
    "    float opacity = clamp(mask.r + halo, 0.0, 1.0) * color.a;\n"
    "    vec3 rgb = clamp(color.rgb * brightness * (0.76 + 0.38 * mask.r), 0.0, 1.0);\n"
    "    FragColor = vec4(rgb, opacity);\n"
    "}\n";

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
        fprintf(
            log,
            "OpenGL %d.%d | %s\n",
            GLAD_VERSION_MAJOR(version),
            GLAD_VERSION_MINOR(version),
            (const char *)glGetString(GL_RENDERER)
        );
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
        glVertexAttribPointer(
            1,
            4,
            GL_FLOAT,
            GL_FALSE,
            sizeof(Glyph),
            (void *)offsetof(Glyph, red)
        );
        glVertexAttribPointer(
            2,
            2,
            GL_FLOAT,
            GL_FALSE,
            sizeof(Glyph),
            (void *)offsetof(Glyph, kind)
        );
        for (GLuint a = 0; a < 3; a++)
        {
            glEnableVertexAttribArray(a);
            glVertexAttribDivisor(a, 1);
        }
    }
    glUseProgram(renderer->program);
    glUniform1i(glGetUniformLocation(renderer->program, "atlas"), 0);
    renderer->res = glGetUniformLocation(renderer->program, "resolution");
    renderer->cell = glGetUniformLocation(renderer->program, "cell");
    renderer->time = glGetUniformLocation(renderer->program, "clockTime");
    renderer->wind = glGetUniformLocation(renderer->program, "wind");
    renderer->glow = glGetUniformLocation(renderer->program, "glow");
    renderer->brightness = glGetUniformLocation(renderer->program, "brightness");
    renderer->mouse_pos = glGetUniformLocation(renderer->program, "mousePos");
    renderer->mouse_strength = glGetUniformLocation(renderer->program, "mouseStrength");
    renderer->season_tint = glGetUniformLocation(renderer->program, "seasonTint");
    renderer->season_mix = glGetUniformLocation(renderer->program, "seasonMix");
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    return glGetError() == GL_NO_ERROR;
}

bool renderer_upload(Renderer *renderer, const Scene *scene)
{
    make_current(renderer);
    renderer->width = scene->width;
    renderer->height = scene->height;
    renderer->cell_width = scene->cell_width;
    renderer->cell_height = scene->cell_height;
    renderer->static_count = scene->count;
    renderer->particle_count = scene->particle_count;
    glBindBuffer(GL_ARRAY_BUFFER, renderer->vbo[0]);
    glBufferData(
        GL_ARRAY_BUFFER,
        (GLsizeiptr)(scene->count * sizeof(Glyph)),
        scene->glyphs,
        GL_STATIC_DRAW
    );
    glBindBuffer(GL_ARRAY_BUFFER, renderer->vbo[1]);
    glBufferData(
        GL_ARRAY_BUFFER,
        (GLsizeiptr)(scene->particle_count * sizeof(Glyph)),
        NULL,
        GL_STREAM_DRAW
    );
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
    glBindTexture(GL_TEXTURE_2D, renderer->atlas);
    glUniform2fv(renderer->res, 1, uniforms.resolution);
    glUniform2fv(renderer->cell, 1, uniforms.cell);
    glUniform1f(renderer->time, uniforms.clock);
    glUniform1f(renderer->wind, uniforms.wind);
    glUniform1f(renderer->glow, uniforms.glow);
    glUniform1f(renderer->brightness, uniforms.brightness);
    glUniform2fv(renderer->mouse_pos, 1, uniforms.mouse_pos);
    glUniform1f(renderer->mouse_strength, uniforms.mouse_strength);
    glUniform3fv(renderer->season_tint, 1, uniforms.season_tint);
    glUniform1f(renderer->season_mix, uniforms.season_mix);
    glBindVertexArray(renderer->vao[0]);
    glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, (GLsizei)renderer->static_count);
    if (renderer->particle_count)
    {
        glBindVertexArray(renderer->vao[1]);
        glBindBuffer(GL_ARRAY_BUFFER, renderer->vbo[1]);
        glBufferSubData(
            GL_ARRAY_BUFFER,
            0,
            (GLsizeiptr)(renderer->particle_count * sizeof(Glyph)),
            scene->particle_glyphs
        );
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
    if (renderer->atlas)
    {
        glDeleteTextures(1, &renderer->atlas);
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
