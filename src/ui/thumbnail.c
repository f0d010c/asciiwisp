#include "gallery.h"
#include "scene/design.h"
#include <math.h>

enum { WIDTH = 448, HEIGHT = 252 };

static int channel(float value)
{
    return (int)(255 * fminf(1, fmaxf(0, value)));
}

static void draw_glyphs(HDC dc, const Scene *scene, float brightness)
{
    int height = (int)fmax(6, scene->cell_height + 2);
    HFONT font = CreateFontW(-height, 0, 0, 0, FW_BOLD, FALSE, FALSE,
                            FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                            ANTIALIASED_QUALITY, FIXED_PITCH | FF_MODERN, L"Consolas");
    HGDIOBJ original = SelectObject(dc, font);
    SetBkMode(dc, TRANSPARENT);
    SetTextAlign(dc, TA_CENTER | TA_TOP);
    for (size_t i = 0; i < scene->count; i++)
    {
        const Glyph *g = &scene->glyphs[i];
        float intensity = g->alpha * brightness;
        SetTextColor(dc, RGB(channel(g->red * intensity), channel(g->green * intensity),
                             channel(g->blue * intensity)));
        WCHAR symbol = (WCHAR)g->glyph;
        TextOutW(dc, (int)g->x, (int)g->y - scene->cell_height / 2, &symbol, 1);
    }
    SelectObject(dc, original);
    DeleteObject(font);
}

static void draw_photo(HDC dc, const Scene *image, bool fit)
{
    BITMAPINFO info = { 0 };
    info.bmiHeader.biSize = sizeof info.bmiHeader;
    info.bmiHeader.biWidth = image->image_width;
    info.bmiHeader.biHeight = -image->image_height;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    for (int i = 0; i < image->image_width * image->image_height; i++)
    {
        unsigned char *pixel = image->image + 4 * i;
        unsigned char red = pixel[0];
        pixel[0] = pixel[2];
        pixel[2] = red;
    }
    double x = (double)WIDTH / image->image_width;
    double y = (double)HEIGHT / image->image_height;
    double scale = fit ? fmin(x, y) : fmax(x, y);
    int w = (int)ceil(image->image_width * scale);
    int h = (int)ceil(image->image_height * scale);
    SetStretchBltMode(dc, HALFTONE);
    StretchDIBits(dc, (WIDTH - w) / 2, (HEIGHT - h) / 2, w, h, 0, 0, image->image_width,
                  image->image_height, image->image, &info, DIB_RGB_COLORS, SRCCOPY);
}

HBITMAP thumbnail_create(const Settings *settings, int scene, uint32_t seed, const WCHAR *design)
{
    Scene sample = { 0 };
    bool ok;
    if (scene == SCENE_DESIGN)
    {
        WCHAR path[MAX_PATH];
        if (!design_path(design, path))
        {
            return NULL;
        }
        if (!_wcsicmp(wcsrchr(design, L'.'), L".txt"))
        {
            Settings copy = *settings;
            wcscpy_s(copy.design, ARRAYSIZE(copy.design), design);
            ok = design_create(&sample, &copy, WIDTH, HEIGHT);
        }
        else
        {
            ok = design_image_scaled(path, &sample, WIDTH);
        }
    }
    else
    {
        ok = scene_create(&sample, WIDTH, HEIGHT, 3, 5, seed, settings->theme, scene);
    }
    HDC screen = GetDC(NULL);
    HDC dc = CreateCompatibleDC(screen);
    HBITMAP bitmap = ok && dc ? CreateCompatibleBitmap(screen, WIDTH, HEIGHT) : NULL;
    ReleaseDC(NULL, screen);
    if (bitmap)
    {
        HGDIOBJ old = SelectObject(dc, bitmap);
        RECT bounds = { 0, 0, WIDTH, HEIGHT };
        FillRect(dc, &bounds, GetStockObject(BLACK_BRUSH));
        if (sample.image)
        {
            draw_photo(dc, &sample, settings->design_fit);
        }
        else
        {
            draw_glyphs(dc, &sample, scene == SCENE_DESIGN ? 1 : settings->brightness);
        }
        SelectObject(dc, old);
    }
    DeleteDC(dc);
    scene_destroy(&sample);
    return bitmap;
}
