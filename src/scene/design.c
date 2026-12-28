#define COBJMACROS
#include "design.h"
#include "scene_internal.h"
#include <wincodec.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>

bool design_supported(const WCHAR *name)
{
    const WCHAR *extension = wcsrchr(name, L'.');
    return extension && (!_wcsicmp(extension, L".txt") || !_wcsicmp(extension, L".png") ||
                         !_wcsicmp(extension, L".jpg") || !_wcsicmp(extension, L".jpeg") ||
                         !_wcsicmp(extension, L".bmp"));
}

bool design_folder(WCHAR folder[MAX_PATH])
{
    settings_exe_dir(folder);
    return wcscat_s(folder, MAX_PATH, L"\\designs") == 0 &&
           (CreateDirectoryW(folder, NULL) || GetLastError() == ERROR_ALREADY_EXISTS);
}

bool design_path(const WCHAR *name, WCHAR path[MAX_PATH])
{
    WCHAR folder[MAX_PATH];
    if (!name[0] || wcslen(name) > 100 || wcspbrk(name, L"\\/:*?\"<>|") || name[0] == L'.' ||
        !design_folder(folder))
    {
        return false;
    }
    return swprintf_s(path, MAX_PATH, L"%ls\\%ls", folder, name) > 0;
}

static bool valid_text(const WCHAR *text)
{
    size_t columns = 0;
    size_t rows = 1;
    bool visible = false;
    for (; *text; text++)
    {
        if (*text == '\r')
        {
            if (text[1] != '\n')
            {
                return false;
            }
            continue;
        }
        if (*text == '\n')
        {
            columns = 0;
            rows++;
            continue;
        }
        if (*text < 32 || *text > 126 || ++columns > 240 || rows > 120)
        {
            return false;
        }
        visible |= *text != ' ';
    }
    return visible;
}

bool design_text(const WCHAR *path, WCHAR **text)
{
    FILE *file = _wfopen(path, L"rb");
    if (!file)
    {
        return false;
    }
    unsigned char bytes[32769];
    size_t size = fread(bytes, 1, sizeof bytes, file);
    bool ok = !ferror(file) && size < sizeof bytes;
    fclose(file);
    if (!ok)
    {
        return false;
    }
    WCHAR *result = calloc(size * 2 + 1, sizeof *result);
    if (!result)
    {
        return false;
    }
    size_t start = size >= 3 && bytes[0] == 239 && bytes[1] == 187 && bytes[2] == 191 ? 3 : 0;
    size_t length = 0;
    for (size_t i = start; i < size; i++)
    {
        if (!bytes[i])
        {
            free(result);
            return false;
        }
        if (bytes[i] == '\n' && (i == start || bytes[i - 1] != '\r'))
        {
            result[length++] = '\r';
        }
        result[length++] = bytes[i];
    }
    if (!valid_text(result))
    {
        free(result);
        return false;
    }
    *text = result;
    return true;
}

bool design_save(const WCHAR *path, const WCHAR *text)
{
    WCHAR folder[MAX_PATH];
    WCHAR temp[MAX_PATH];
    if (!valid_text(text) || wcslen(text) > 32768 || !design_folder(folder) ||
        !GetTempFileNameW(folder, L"art", 0, temp))
    {
        return false;
    }
    FILE *file = _wfopen(temp, L"wb");
    bool ok = file != NULL;
    if (file)
    {
        for (; *text && ok; text++)
        {
            ok = fputc(*text, file) != EOF;
        }
        if (fclose(file))
        {
            ok = false;
        }
    }
    if (ok && MoveFileExW(temp, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
    {
        return true;
    }
    DeleteFileW(temp);
    return false;
}

bool design_image_scaled(const WCHAR *path, Scene *scene, unsigned limit)
{
    HRESULT status = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    bool initialized = SUCCEEDED(status);
    if (!initialized && status != RPC_E_CHANGED_MODE)
    {
        return false;
    }
    IWICImagingFactory *factory = NULL;
    IWICBitmapDecoder *decoder = NULL;
    IWICBitmapFrameDecode *frame = NULL;
    IWICFormatConverter *converter = NULL;
    IWICBitmapScaler *scaler = NULL;
    UINT width = 0;
    UINT height = 0;
    status = CoCreateInstance(&CLSID_WICImagingFactory, NULL, CLSCTX_INPROC_SERVER,
                              &IID_IWICImagingFactory, (void **)&factory);
    if (SUCCEEDED(status))
    {
        status = IWICImagingFactory_CreateDecoderFromFilename(
            factory, path, NULL, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &decoder);
    }
    if (SUCCEEDED(status))
    {
        status = IWICBitmapDecoder_GetFrame(decoder, 0, &frame);
    }
    if (SUCCEEDED(status))
    {
        status = IWICBitmapFrameDecode_GetSize(frame, &width, &height);
    }
    if (SUCCEEDED(status) &&
        (!width || !height || width > 8192 || height > 8192 || width * height > 32000000))
    {
        status = E_INVALIDARG;
    }
    if (SUCCEEDED(status) && limit && max(width, height) > limit)
    {
        double scale = (double)limit / max(width, height);
        width = max(1, (UINT)(width * scale));
        height = max(1, (UINT)(height * scale));
        status = IWICImagingFactory_CreateBitmapScaler(factory, &scaler);
        if (SUCCEEDED(status))
        {
            status = IWICBitmapScaler_Initialize(scaler, (IWICBitmapSource *)frame, width, height,
                                                 WICBitmapInterpolationModeFant);
        }
    }
    if (SUCCEEDED(status))
    {
        status = IWICImagingFactory_CreateFormatConverter(factory, &converter);
    }
    if (SUCCEEDED(status))
    {
        status = IWICFormatConverter_Initialize(
            converter, scaler ? (IWICBitmapSource *)scaler : (IWICBitmapSource *)frame,
            &GUID_WICPixelFormat32bppRGBA,
            WICBitmapDitherTypeNone, NULL, 0, WICBitmapPaletteTypeCustom);
    }
    if (SUCCEEDED(status))
    {
        scene->image = malloc(width * height * 4);
        status = scene->image ? IWICFormatConverter_CopyPixels(converter, NULL, width * 4,
                                                               width * height * 4, scene->image)
                              : E_OUTOFMEMORY;
    }
    if (converter)
    {
        IWICFormatConverter_Release(converter);
    }
    if (scaler)
    {
        IWICBitmapScaler_Release(scaler);
    }
    if (frame)
    {
        IWICBitmapFrameDecode_Release(frame);
    }
    if (decoder)
    {
        IWICBitmapDecoder_Release(decoder);
    }
    if (factory)
    {
        IWICImagingFactory_Release(factory);
    }
    if (initialized)
    {
        CoUninitialize();
    }
    if (FAILED(status))
    {
        free(scene->image);
        scene->image = NULL;
        return false;
    }
    scene->image_width = (int)width;
    scene->image_height = (int)height;
    return true;
}

bool design_image(const WCHAR *path, Scene *scene)
{
    return design_image_scaled(path, scene, 0);
}

static bool draw_text(Scene *scene, const WCHAR *text)
{
    int columns = 0;
    int rows = 1;
    int column = 0;
    for (const WCHAR *p = text; *p; p++)
    {
        if (*p == '\n')
        {
            column = 0;
            rows++;
        }
        else if (*p != '\r')
        {
            column++;
            if (column > columns)
            {
                columns = column;
            }
        }
    }
    if (text[wcslen(text) - 1] == '\n')
    {
        rows--;
    }
    float size = fminf(scene->width * .90f / columns, scene->height * .90f / (rows * 1.5f));
    scene->cell_width = (int)fmaxf(1, fminf(size, 64));
    scene->cell_height = (int)(scene->cell_width * 1.5f);
    float left = (scene->width - columns * scene->cell_width) * .5f;
    float top = (scene->height - rows * scene->cell_height) * .5f;
    column = 0;
    int row = 0;
    for (; *text; text++)
    {
        if (*text == '\n')
        {
            column = 0;
            row++;
        }
        else if (*text != '\r')
        {
            Glyph glyph = { left + (column + .5f) * scene->cell_width,
                            top + (row + .5f) * scene->cell_height,
                            (float)*text,
                            .88f,
                            .92f,
                            1,
                            1,
                            0,
                            0 };
            if (*text != ' ' && !scene_append(scene, glyph))
            {
                return false;
            }
            column++;
        }
    }
    return true;
}

bool design_create(Scene *scene, const Settings *settings, int width, int height)
{
    *scene = (Scene){ .scene_id = SCENE_DESIGN, .width = width, .height = height };
    // An empty library displays a stationary black background until a design is selected.
    if (!settings->design[0])
    {
        return true;
    }
    WCHAR path[MAX_PATH];
    if (!design_path(settings->design, path))
    {
        return false;
    }
    const WCHAR *extension = wcsrchr(path, '.');
    if (extension && !_wcsicmp(extension, L".txt"))
    {
        WCHAR *text = NULL;
        if (!design_text(path, &text))
        {
            return false;
        }
        bool ok = draw_text(scene, text);
        free(text);
        return ok;
    }
    if (!design_image(path, scene))
    {
        return false;
    }
    float horizontal = (float)width / scene->image_width;
    float vertical = (float)height / scene->image_height;
    float scale = settings->design_fit ? fminf(horizontal, vertical) : fmaxf(horizontal, vertical);
    scene->cell_width = (int)ceilf(scene->image_width * scale);
    scene->cell_height = (int)ceilf(scene->image_height * scale);
    Glyph image = { width * .5f, height * .5f, 0, 1, 1, 1, 1, 22, 0 };
    return scene_append(scene, image);
}
