#include "render_common.h"
#include "scene/design.h"
#include "renderer.h"
#include <windows.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

unsigned char *renderer_atlas_pixels(void)
{
    BITMAPINFO info = { 0 };
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = ATLAS_W;
    info.bmiHeader.biHeight = -ATLAS_H;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    HDC dc = CreateCompatibleDC(NULL);
    if (!dc)
    {
        return NULL;
    }
    void *pixels = NULL;
    HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &pixels, NULL, 0);
    if (!bitmap || !pixels)
    {
        if (bitmap)
        {
            DeleteObject(bitmap);
        }
        DeleteDC(dc);
        return NULL;
    }
    HGDIOBJ old_bitmap = SelectObject(dc, bitmap);
    HFONT font = CreateFontW(-23, 0, 0, 0, FW_MEDIUM, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                             OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
                             FIXED_PITCH | FF_MODERN, L"Consolas");
    if (!font)
    {
        SelectObject(dc, old_bitmap);
        DeleteObject(bitmap);
        DeleteDC(dc);
        return NULL;
    }
    HGDIOBJ old_font = SelectObject(dc, font);
    memset(pixels, 0, (size_t)ATLAS_W * ATLAS_H * 4);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(255, 255, 255));
    // Place the 96 printable glyphs into a 16 by 6 atlas.
    for (int i = 0; i < 96; i++)
    {
        WCHAR ch = (WCHAR)(i + 32);
        SIZE size = { 0 };
        GetTextExtentPoint32W(dc, &ch, 1, &size);
        int x = (i % 16) * TILE_W + (TILE_W - size.cx) / 2,
            y = (i / 16) * TILE_H + (TILE_H - size.cy) / 2;
        TextOutW(dc, x, y, &ch, 1);
    }
    GdiFlush();
    // The red channel stores the glyph mask, and the green channel stores its soft glow.
    unsigned char *rgba = (unsigned char *)pixels;
    unsigned char *atlas = malloc((size_t)ATLAS_W * ATLAS_H * 2);
    if (atlas)
    {
        for (int y = 0; y < ATLAS_H; y++)
        {
            for (int x = 0; x < ATLAS_W; x++)
            {
                int base_x = x / TILE_W * TILE_W, base_y = y / TILE_H * TILE_H;
                int idx = y * ATLAS_W + x;
                float value = 0, weights = 0;
                for (int dy = -3; dy <= 3; dy++)
                {
                    for (int dx = -3; dx <= 3; dx++)
                    {
                        int sx = x + dx, sy = y + dy;
                        if (sx < base_x || sx >= base_x + TILE_W || sy < base_y ||
                            sy >= base_y + TILE_H)
                        {
                            continue;
                        }
                        float w = expf(-(float)(dx * dx + dy * dy) / 5.5f);
                        value += (float)rgba[(sy * ATLAS_W + sx) * 4] * w;
                        weights += w;
                    }
                }
                atlas[idx * 2] = rgba[idx * 4];
                atlas[idx * 2 + 1] = (unsigned char)fminf(255, value / weights * 2.5f);
            }
        }
    }
    SelectObject(dc, old_font);
    SelectObject(dc, old_bitmap);
    DeleteObject(font);
    DeleteObject(bitmap);
    DeleteDC(dc);
    return atlas;
}

void renderer_frame_uniforms(RenderUniforms *uniforms, const Scene *scene, const Settings *options)
{
    memset(uniforms, 0, sizeof *uniforms);
    uniforms->resolution[0] = (float)scene->width;
    uniforms->resolution[1] = (float)scene->height;
    uniforms->cell[0] = (float)scene->cell_width;
    uniforms->cell[1] = (float)scene->cell_height;
    uniforms->clock = scene->clock;
    uniforms->wind = options->wind;
    uniforms->glow = options->glow;
    uniforms->brightness = options->brightness;
    uniforms->mouse_pos[0] = scene->mouse_x;
    uniforms->mouse_pos[1] = scene->mouse_y;
    uniforms->mouse_strength = scene->mouse_strength;
    const float palette[4][3] = {
        { 1, .77f, .35f }, { .70f, .86f, 1 }, { .69f, .95f, .48f }, { .38f, .76f, .37f }
    };
    float phase = fmodf(scene->clock / ((float)options->season_minutes * 60) * 4 +
                            (float)(scene->theme == 1   ? 2
                                    : scene->theme == 2 ? 1
                                                        : 0),
                        4);
    int current = (int)phase, next = (current + 1) % 4;
    float blend = phase - (float)current;
    blend = blend * blend * (3 - 2 * blend);
    for (int i = 0; i < 3; i++)
    {
        uniforms->season_tint[i] =
            palette[current][i] + (palette[next][i] - palette[current][i]) * blend;
    }
    uniforms->season_mix = options->seasonal && scene->scene_id == SCENE_FOREST ? .64f : 0;
}

void renderer_clear_color(float color[4], int scene)
{
    const float colors[SCENE_COUNT][3] = { { .009f, .0095f, .014f }, { .008f, .009f, .021f },
                                           { .006f, .015f, .024f },  { .009f, .010f, .018f },
                                           { .008f, .009f, .021f },  { .018f, .008f, .010f },
                                           { .005f, .012f, .021f },  { .018f, .008f, .017f },
                                           { .003f, .003f, .005f },
                                           { .008f, .016f, .035f }, { 0, 0, 0 } };
    if (scene < 0 || scene >= SCENE_COUNT)
    {
        scene = SCENE_FOREST;
    }
    memcpy(color, colors[scene], 3 * sizeof(float));
    color[3] = 1;
}

// Keep the previous CPU scene until the new one has been generated and uploaded.
bool renderer_rebuild_scene(Renderer *renderer, Scene *scene, int width, int height, int cell_width,
                            int cell_height, const Settings *settings, float clock)
{
    Scene next;
    bool created = settings->scene == SCENE_DESIGN
                       ? design_create(&next, settings, width, height)
                       : scene_create(&next, width, height, cell_width, cell_height, settings->seed,
                                      settings->theme, settings->scene);
    if (!created)
    {
        scene_destroy(&next);
        return false;
    }
    if (!renderer_upload(renderer, &next))
    {
        scene_destroy(&next);
        return false;
    }
    free(next.image);
    next.image = NULL;
    next.clock = clock;
    scene_destroy(scene);
    *scene = next;
    return true;
}
