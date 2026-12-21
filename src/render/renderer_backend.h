#ifndef RENDERER_BACKEND_H
#define RENDERER_BACKEND_H
#include <windows.h>
#include <stdbool.h>

typedef enum
{
    RENDERER_BACKEND_NONE = -1,
    RENDERER_BACKEND_OPENGL = 0,
    RENDERER_BACKEND_D3D11 = 1,
    RENDERER_BACKEND_COUNT
} RendererBackend;

RendererBackend renderer_backend_current(void);
const WCHAR *renderer_backend_name(RendererBackend backend);
const WCHAR *renderer_backend_argument(RendererBackend backend);
bool renderer_backend_path(RendererBackend backend, WCHAR path[MAX_PATH]);
RendererBackend renderer_backend_preference(void);
bool renderer_backend_save_preference(RendererBackend backend);
#endif
