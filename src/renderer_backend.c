#include "renderer_backend.h"
#include "settings.h"
#include <wchar.h>

RendererBackend renderer_backend_current(void)
{
#ifdef ASCIIWISP_D3D11
    return RENDERER_BACKEND_D3D11;
#else
    return RENDERER_BACKEND_OPENGL;
#endif
}

const WCHAR *renderer_backend_name(RendererBackend backend)
{
    return backend == RENDERER_BACKEND_D3D11 ? L"Direct3D 11" : L"OpenGL 3.3";
}

const WCHAR *renderer_backend_argument(RendererBackend backend)
{
    return backend == RENDERER_BACKEND_D3D11 ? L"d3d11" : L"opengl";
}

bool renderer_backend_path(RendererBackend backend, WCHAR path[MAX_PATH])
{
    if (backend < 0 || backend >= RENDERER_BACKEND_COUNT)
    {
        return false;
    }
    if (backend == renderer_backend_current())
    {
        DWORD length = GetModuleFileNameW(NULL, path, MAX_PATH);
        if (!length || length >= MAX_PATH)
        {
            return false;
        }
    }
    else
    {
        settings_exe_dir(path);
        if (wcscat_s(
                path,
                MAX_PATH,
                backend == RENDERER_BACKEND_D3D11 ? L"\\AsciiWispD3D11.exe" : L"\\AsciiWisp.exe"
            ))
        {
            return false;
        }
    }
    DWORD attributes = GetFileAttributesW(path);
    return attributes != INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_DIRECTORY);
}

static bool preference_path(WCHAR path[MAX_PATH])
{
    settings_exe_dir(path);
    return wcscat_s(path, MAX_PATH, L"\\settings.ini") == 0;
}

RendererBackend renderer_backend_preference(void)
{
    WCHAR path[MAX_PATH], value[32];
    if (!preference_path(path))
    {
        return renderer_backend_current();
    }
    GetPrivateProfileStringW(L"application", L"renderer", L"", value, 32, path);
    if (!wcscmp(value, L"opengl"))
    {
        return RENDERER_BACKEND_OPENGL;
    }
    if (!wcscmp(value, L"d3d11"))
    {
        return RENDERER_BACKEND_D3D11;
    }
    return renderer_backend_current();
}

bool renderer_backend_save_preference(RendererBackend backend)
{
    WCHAR path[MAX_PATH];
    return backend >= 0 && backend < RENDERER_BACKEND_COUNT && preference_path(path) &&
           WritePrivateProfileStringW(
               L"application",
               L"renderer",
               renderer_backend_argument(backend),
               path
           ) != 0;
}
