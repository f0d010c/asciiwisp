#include <windows.h>
#include <shellapi.h>
#include <wtsapi32.h>
#include <psapi.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3native.h>
#include "settings.h"
#include "scene.h"
#include "renderer.h"
#include "renderer_backend.h"
#include "desktop.h"
#include "panel.h"
#include "resource.h"

#define TRAY_MESSAGE (WM_APP + 10)
#define OPEN_SETTINGS_MESSAGE (WM_APP + 11)
#define EXIT_WALLPAPER_HOTKEY 1
#define ID_PAUSE 100
#define ID_FOREST 101
#define ID_COSMOS 102
#define ID_AUTUMN 103
#define ID_EMERALD 104
#define ID_MOON 105
#define ID_REGENERATE 106
#define ID_FPS60 107
#define ID_FPS120 108
#define ID_FPS180 109
#define ID_STARTUP 110
#define ID_RELOAD 111
#define ID_QUIT 112
#define ID_DENSE 113
#define ID_NORMAL 114
#define ID_SOFT 115
#define ID_SETTINGS 116
#define ID_FPS30 117
#define ID_RENDERER_OPENGL 118
#define ID_RENDERER_D3D11 119
#define ID_SCENE_BASE 300

typedef struct
{
    Settings settings;
    Desktop desktop;
    Scene scene;
    Renderer renderer;
    GLFWwindow *window;
    GLFWwindow *panel_window;
    Panel panel;
    Renderer panel_renderer;
    Scene panel_scene;
    HINSTANCE instance;
    HWND controller;
    HPOWERNOTIFY power_notification;
    NOTIFYICONDATAW icon;
    UINT taskbar_created;
    FILE *log;
    bool running;
    bool display_on;
    bool locked;
    bool preview;
    bool rebuild;
    bool resize_pending;
    bool tray_added;
    bool panel_requested;
    bool panel_rebuild;
    bool settings_dirty;
    bool capture;
    bool capture_written;
    bool redraw_requested;
    bool panel_redraw;
    double panel_next;
    double panel_last;
    double settings_changed;
    double resize_time;
    bool emergency_hotkey;
    RendererBackend switch_to;
    RendererBackend fallback_renderer;
    bool switch_open_settings;
    int width;
    int height;
    double fps;
    int profile_seconds;
} Application;

static Application *app;
static const GUID console_display_state = { 0x6fe69556,
                                            0x704a,
                                            0x47a0,
                                            { 0x8f, 0x24, 0xc2, 0x8d, 0x93, 0x6f, 0xda, 0x47 } };

static void log_message(const char *message)
{
    if (app && app->log)
    {
        fprintf(app->log, "%s\n", message);
        fflush(app->log);
    }
}

static void error_callback(int code, const char *description)
{
    if (app && app->log)
    {
        fprintf(app->log, "GLFW %d: %s\n", code, description);
        fflush(app->log);
    }
}

static void tray_add(Application *application)
{
    ZeroMemory(&application->icon, sizeof application->icon);
    application->icon.cbSize = sizeof application->icon;
    application->icon.hWnd = application->controller;
    application->icon.uID = 1;
    application->icon.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    application->icon.uCallbackMessage = TRAY_MESSAGE;
    application->icon.hIcon = (HICON)LoadImageW(
        application->instance,
        MAKEINTRESOURCEW(IDI_ASCII_TREE),
        IMAGE_ICON,
        GetSystemMetrics(SM_CXSMICON),
        GetSystemMetrics(SM_CYSMICON),
        LR_SHARED
    );
    wcscpy_s(application->icon.szTip, 128, L"AsciiWisp");
    application->tray_added = Shell_NotifyIconW(NIM_ADD, &application->icon) != 0;
}

static void tray_tip(Application *application, const WCHAR *state)
{
    if (!application->tray_added)
    {
        return;
    }
    application->icon.uFlags = NIF_TIP;
    swprintf(
        application->icon.szTip,
        128,
        L"AsciiWisp | %ls | %ls | %ls",
        renderer_backend_name(renderer_backend_current()),
        scene_name(application->settings.scene),
        state
    );
    Shell_NotifyIconW(NIM_MODIFY, &application->icon);
}

static bool request_renderer(Application *application, RendererBackend backend, bool open_settings)
{
    if (backend == renderer_backend_current())
    {
        return false;
    }
    WCHAR path[MAX_PATH];
    if (!renderer_backend_path(backend, path))
    {
        MessageBoxW(
            application->panel.window ? application->panel.window : application->controller,
            L"The selected renderer executable is missing.",
            L"AsciiWisp",
            MB_ICONWARNING
        );
        return false;
    }
    if (!settings_save(&application->settings))
    {
        MessageBoxW(
            application->panel.window ? application->panel.window : application->controller,
            L"Unable to save settings before switching renderers.",
            L"AsciiWisp",
            MB_ICONWARNING
        );
        return false;
    }
    application->settings_dirty = false;
    application->switch_to = backend;
    application->switch_open_settings = open_settings;
    application->running = false;
    return true;
}

static void tray_command(Application *application, UINT id)
{
    if (id >= ID_SCENE_BASE && id < ID_SCENE_BASE + SCENE_COUNT)
    {
        settings_select_scene(&application->settings, (int)(id - ID_SCENE_BASE));
        application->rebuild = true;
        settings_save(&application->settings);
        if (application->panel.window)
        {
            application->panel_rebuild = true;
            panel_sync(&application->panel);
        }
        return;
    }
    switch (id)
    {
        case ID_SETTINGS:
            application->panel_requested = true;
            return;
        case ID_RENDERER_OPENGL:
            request_renderer(
                application,
                RENDERER_BACKEND_OPENGL,
                application->panel.window != NULL
            );
            return;
        case ID_RENDERER_D3D11:
            request_renderer(
                application,
                RENDERER_BACKEND_D3D11,
                application->panel.window != NULL
            );
            return;
        case ID_PAUSE:
            application->settings.static_mode = !application->settings.static_mode;
            application->redraw_requested = true;
            application->panel_redraw = true;
            break;
        case ID_FOREST:
            settings_select_scene(&application->settings, SCENE_FOREST);
            application->rebuild = true;
            break;
        case ID_COSMOS:
            settings_select_scene(&application->settings, SCENE_GALAXY);
            application->rebuild = true;
            break;
        case ID_AUTUMN:
            application->settings.theme = 0;
            settings_select_scene(&application->settings, SCENE_FOREST);
            application->rebuild = true;
            break;
        case ID_EMERALD:
            application->settings.theme = 1;
            settings_select_scene(&application->settings, SCENE_FOREST);
            application->rebuild = true;
            break;
        case ID_MOON:
            application->settings.theme = 2;
            settings_select_scene(&application->settings, SCENE_FOREST);
            application->rebuild = true;
            break;
        case ID_REGENERATE:
            settings_regenerate(&application->settings);
            application->rebuild = true;
            break;
        case ID_FPS30:
            application->settings.fps = 30;
            break;
        case ID_FPS60:
            application->settings.fps = 60;
            break;
        case ID_FPS120:
            application->settings.fps = 120;
            break;
        case ID_FPS180:
            application->settings.fps = 180;
            break;
        case ID_DENSE:
            application->settings.cell_width = 7;
            application->settings.cell_height = 11;
            application->rebuild = true;
            break;
        case ID_NORMAL:
            application->settings.cell_width = 9;
            application->settings.cell_height = 13;
            application->rebuild = true;
            break;
        case ID_SOFT:
            application->settings.cell_width = 12;
            application->settings.cell_height = 18;
            application->rebuild = true;
            break;
        case ID_STARTUP:
            if (!settings_set_startup(!settings_startup_enabled()))
            {
                MessageBoxW(
                    application->controller,
                    L"Unable to change startup setting.",
                    L"AsciiWisp",
                    MB_ICONWARNING
                );
            }
            break;
        case ID_RELOAD:
            settings_load(&application->settings);
            application->rebuild = true;
            application->panel_rebuild = true;
            application->redraw_requested = true;
            application->panel_redraw = true;
            panel_sync(&application->panel);
            return;
        case ID_QUIT:
            application->running = false;
            return;
        default:
            return;
    }
    settings_save(&application->settings);
}

static void popup_menu(Application *application)
{
    HMENU menu = CreatePopupMenu(), themes = CreatePopupMenu(), rates = CreatePopupMenu(),
          density = CreatePopupMenu(), scenes = CreatePopupMenu(), renderers = CreatePopupMenu();
    if (!menu || !themes || !rates || !density || !scenes || !renderers)
    {
        if (menu)
        {
            DestroyMenu(menu);
        }
        if (themes)
        {
            DestroyMenu(themes);
        }
        if (rates)
        {
            DestroyMenu(rates);
        }
        if (density)
        {
            DestroyMenu(density);
        }
        if (scenes)
        {
            DestroyMenu(scenes);
        }
        if (renderers)
        {
            DestroyMenu(renderers);
        }
        return;
    }
    AppendMenuW(menu, MF_STRING, ID_SETTINGS, L"Settings...");
    WCHAR path[MAX_PATH];
    AppendMenuW(
        renderers,
        MF_STRING | (renderer_backend_path(RENDERER_BACKEND_OPENGL, path) ? 0 : MF_GRAYED),
        ID_RENDERER_OPENGL,
        L"OpenGL 3.3"
    );
    AppendMenuW(
        renderers,
        MF_STRING | (renderer_backend_path(RENDERER_BACKEND_D3D11, path) ? 0 : MF_GRAYED),
        ID_RENDERER_D3D11,
        L"Direct3D 11"
    );
    CheckMenuRadioItem(
        renderers,
        ID_RENDERER_OPENGL,
        ID_RENDERER_D3D11,
        renderer_backend_current() == RENDERER_BACKEND_D3D11 ? ID_RENDERER_D3D11
                                                             : ID_RENDERER_OPENGL,
        MF_BYCOMMAND
    );
    AppendMenuW(menu, MF_POPUP, (UINT_PTR)renderers, L"Renderer");
    AppendMenuW(
        menu,
        MF_STRING,
        ID_PAUSE,
        application->settings.static_mode ? L"Resume animation" : L"Static wallpaper"
    );
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    for (int i = 0; i < SCENE_COUNT; i++)
    {
        AppendMenuW(
            scenes,
            MF_STRING | (application->settings.scene == i ? MF_CHECKED : 0),
            ID_SCENE_BASE + i,
            scene_name(i)
        );
    }
    AppendMenuW(menu, MF_POPUP, (UINT_PTR)scenes, L"Scenes");
    AppendMenuW(
        themes,
        MF_STRING | (application->settings.theme == 0 ? MF_CHECKED : 0),
        ID_AUTUMN,
        L"Autumn gold"
    );
    AppendMenuW(
        themes,
        MF_STRING | (application->settings.theme == 1 ? MF_CHECKED : 0),
        ID_EMERALD,
        L"Emerald"
    );
    AppendMenuW(
        themes,
        MF_STRING | (application->settings.theme == 2 ? MF_CHECKED : 0),
        ID_MOON,
        L"Moonlight"
    );
    if (application->settings.scene == SCENE_FOREST)
    {
        AppendMenuW(menu, MF_POPUP, (UINT_PTR)themes, L"Forest colors");
    }
    else
    {
        DestroyMenu(themes);
    }
    AppendMenuW(menu, MF_STRING, ID_REGENERATE, L"Regenerate scene");
    AppendMenuW(
        rates,
        MF_STRING | (application->settings.fps == 30 ? MF_CHECKED : 0),
        ID_FPS30,
        L"30 FPS"
    );
    AppendMenuW(
        rates,
        MF_STRING | (application->settings.fps == 60 ? MF_CHECKED : 0),
        ID_FPS60,
        L"60 FPS"
    );
    AppendMenuW(
        rates,
        MF_STRING | (application->settings.fps == 120 ? MF_CHECKED : 0),
        ID_FPS120,
        L"120 FPS"
    );
    AppendMenuW(
        rates,
        MF_STRING | (application->settings.fps == 180 ? MF_CHECKED : 0),
        ID_FPS180,
        L"180 FPS"
    );
    AppendMenuW(menu, MF_POPUP, (UINT_PTR)rates, L"Maximum frame rate");
    AppendMenuW(density, MF_STRING, ID_DENSE, L"Fine characters");
    AppendMenuW(density, MF_STRING, ID_NORMAL, L"Normal characters");
    AppendMenuW(density, MF_STRING, ID_SOFT, L"Large characters");
    AppendMenuW(menu, MF_POPUP, (UINT_PTR)density, L"Character density");
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(
        menu,
        MF_STRING | (settings_startup_enabled() ? MF_CHECKED : 0),
        ID_STARTUP,
        L"Start with Windows"
    );
    AppendMenuW(menu, MF_STRING, ID_RELOAD, L"Reload settings.ini");
    AppendMenuW(
        menu,
        MF_STRING,
        ID_QUIT,
        application->emergency_hotkey ? L"Exit wallpaper (Ctrl+Alt+Shift+G)" : L"Exit wallpaper"
    );
    POINT point;
    GetCursorPos(&point);
    SetForegroundWindow(application->controller);
    UINT chosen = TrackPopupMenu(
        menu,
        TPM_RETURNCMD | TPM_RIGHTBUTTON,
        point.x,
        point.y,
        0,
        application->controller,
        NULL
    );
    DestroyMenu(menu);
    PostMessageW(application->controller, WM_NULL, 0, 0);
    if (chosen)
    {
        tray_command(application, chosen);
    }
}

static LRESULT CALLBACK controller_proc(HWND window, UINT message, WPARAM wp, LPARAM lp)
{
    Application *application = app;
    if (!application)
    {
        return DefWindowProcW(window, message, wp, lp);
    }
    if (message == application->taskbar_created && message != 0)
    {
        tray_add(application);
        return 0;
    }
    switch (message)
    {
        case TRAY_MESSAGE:
            if ((UINT)lp == WM_RBUTTONUP)
            {
                popup_menu(application);
            }
            else if ((UINT)lp == WM_LBUTTONUP)
            {
                application->panel_requested = true;
            }
            return 0;
        case OPEN_SETTINGS_MESSAGE:
            application->panel_requested = true;
            return 0;
        case WM_HOTKEY:
            if (wp == EXIT_WALLPAPER_HOTKEY)
            {
                application->running = false;
                return 0;
            }
            break;
        case WM_POWERBROADCAST:
            if (wp == PBT_POWERSETTINGCHANGE)
            {
                const POWERBROADCAST_SETTING *p = (const POWERBROADCAST_SETTING *)lp;
                if (p && IsEqualGUID(&p->PowerSetting, &console_display_state) &&
                    p->DataLength >= sizeof(DWORD))
                {
                    application->display_on = *(const DWORD *)p->Data != 0;
                }
            }
            else if (wp == PBT_APMSUSPEND)
            {
                application->display_on = false;
            }
            else if (wp == PBT_APMRESUMEAUTOMATIC)
            {
                application->display_on = true;
            }
            return TRUE;
        case WM_WTSSESSION_CHANGE:
            if (wp == WTS_SESSION_LOCK || wp == WTS_REMOTE_DISCONNECT)
            {
                application->locked = true;
            }
            if (wp == WTS_SESSION_UNLOCK || wp == WTS_REMOTE_CONNECT)
            {
                application->locked = false;
            }
            return 0;
        case WM_CLOSE:
            application->running = false;
            return 0;
    }
    return DefWindowProcW(window, message, wp, lp);
}

static bool create_controller(Application *application, HINSTANCE instance)
{
    WNDCLASSW cls = { 0 };
    cls.lpfnWndProc = controller_proc;
    cls.hInstance = instance;
    cls.lpszClassName = L"DesktopWallpaperController";
    cls.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(IDI_ASCII_TREE));
    if (!RegisterClassW(&cls) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
    {
        return false;
    }
    application->controller = CreateWindowExW(
        WS_EX_TOOLWINDOW,
        L"DesktopWallpaperController",
        application->preview ? L"ASCII Preview Controller" : L"ASCII Wallpaper Controller",
        WS_POPUP,
        0,
        0,
        0,
        0,
        NULL,
        NULL,
        instance,
        NULL
    );
    if (!application->controller)
    {
        return false;
    }
    application->taskbar_created = RegisterWindowMessageW(L"TaskbarCreated");
    WTSRegisterSessionNotification(application->controller, NOTIFY_FOR_THIS_SESSION);
    application->power_notification = RegisterPowerSettingNotification(
        application->controller,
        &console_display_state,
        DEVICE_NOTIFY_WINDOW_HANDLE
    );
    if (!application->preview)
    {
        tray_add(application);
        application->emergency_hotkey = RegisterHotKey(
                                            application->controller,
                                            EXIT_WALLPAPER_HOTKEY,
                                            MOD_CONTROL | MOD_ALT | MOD_SHIFT | MOD_NOREPEAT,
                                            'G'
                                        ) != 0;
        log_message(
            application->emergency_hotkey ? "Emergency exit: Ctrl+Alt+Shift+G."
                                          : "Emergency hotkey could not be registered."
        );
    }
    return true;
}

static void resize_callback(GLFWwindow *window, int w, int h)
{
    if (w > 0 && h > 0)
    {
        app->width = w;
        app->height = h;
        app->resize_pending = true;
        app->resize_time = glfwGetTime();
    }
}

static bool rebuild_scene(Application *application)
{
    int w, h;
    glfwGetFramebufferSize(application->window, &w, &h);
    if (w <= 0 || h <= 0)
    {
        return true;
    }
    if (w > 16384 || h > 16384)
    {
        return false;
    }
    int cw = application->settings.cell_width, ch = application->settings.cell_height;
    if (application->preview)
    {
        cw = (int)fmax(6.0, (double)cw * h / 1440.0);
        ch = (int)fmax(9.0, (double)ch * h / 1440.0);
    }
    Scene next;
    if (!scene_create(
            &next,
            w,
            h,
            cw,
            ch,
            application->settings.seed,
            application->settings.theme,
            application->settings.scene
        ))
    {
        return false;
    }
    if (!renderer_upload(&application->renderer, &next))
    {
        scene_destroy(&next);
        return false;
    }
    next.clock = application->scene.clock;
    scene_destroy(&application->scene);
    application->scene = next;
    application->width = w;
    application->height = h;
    application->rebuild = false;
    application->resize_pending = false;
    application->redraw_requested = true;
    if (application->log)
    {
        fprintf(
            application->log,
            "Scene %d: %dx%d, %zu glyphs, %zu particles, cell %dx%d\n",
            application->settings.scene,
            w,
            h,
            next.count,
            next.particle_count,
            cw,
            ch
        );
        fflush(application->log);
    }
    return true;
}

static void key_callback(GLFWwindow *window, int key, int scancode, int action, int mods)
{
    if (key == GLFW_KEY_F1 && action == GLFW_PRESS)
    {
        app->panel_requested = true;
    }
}

static void update_cursor(Scene *scene, GLFWwindow *window, float delta, float strength)
{
    POINT pointer;
    RECT client;
    HWND hwnd = glfwGetWin32Window(window);
    if (!GetCursorPos(&pointer) || !ScreenToClient(hwnd, &pointer) ||
        !GetClientRect(hwnd, &client) || client.right <= 0 || client.bottom <= 0)
    {
        return;
    }
    bool inside =
        pointer.x >= 0 && pointer.y >= 0 && pointer.x < client.right && pointer.y < client.bottom;
    float target = inside ? strength : 0;
    float blend = fminf(1, delta * 8);
    float x = (float)pointer.x * (float)scene->width / (float)client.right;
    float y = (float)pointer.y * (float)scene->height / (float)client.bottom;
    if (scene->mouse_strength < .01f)
    {
        scene->mouse_x = x;
        scene->mouse_y = y;
    }
    scene_set_mouse(
        scene,
        scene->mouse_x + (x - scene->mouse_x) * blend,
        scene->mouse_y + (y - scene->mouse_y) * blend,
        scene->mouse_strength + (target - scene->mouse_strength) * blend
    );
}

static void destroy_panel_surface(Application *application)
{
    if (application->panel_window)
    {
        scene_destroy(&application->panel_scene);
        renderer_destroy(&application->panel_renderer);
        glfwDestroyWindow(application->panel_window);
        application->panel_window = NULL;
    }
}

static void close_panel_preview(Application *application)
{
    destroy_panel_surface(application);
    panel_close(&application->panel);
}

static bool build_panel_scene(Application *application)
{
    int w, h;
    glfwGetFramebufferSize(application->panel_window, &w, &h);
    if (w < 80 || h < 80)
    {
        return true;
    }
    int cw = (int)fmax(5, (double)application->settings.cell_width * h / 1080.0);
    int ch = (int)fmax(7, (double)application->settings.cell_height * h / 1080.0);
    Scene next;
    if (!scene_create(
            &next,
            w,
            h,
            cw,
            ch,
            application->settings.seed,
            application->settings.theme,
            application->settings.scene
        ))
    {
        return false;
    }
    if (!renderer_upload(&application->panel_renderer, &next))
    {
        scene_destroy(&next);
        return false;
    }
    next.clock = application->scene.clock;
    scene_destroy(&application->panel_scene);
    application->panel_scene = next;
    application->panel_rebuild = false;
    application->panel_redraw = true;
    return true;
}

static bool open_panel_surface(Application *application)
{
    if (application->panel_window)
    {
        return true;
    }
    RECT rect;
    GetClientRect(application->panel.host, &rect);
    // Keep the window hidden until the desktop attachment and renderer are ready.
    renderer_window_hints();
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    glfwWindowHint(GLFW_DECORATED, GLFW_FALSE);
    glfwWindowHint(GLFW_FOCUS_ON_SHOW, GLFW_FALSE);
    glfwWindowHint(GLFW_RESIZABLE, GLFW_FALSE);
    application->panel_window =
        glfwCreateWindow(rect.right, rect.bottom, "AsciiWisp settings preview", NULL, NULL);
    if (!application->panel_window)
    {
        return false;
    }
    HWND hwnd = glfwGetWin32Window(application->panel_window);
    SetWindowLongPtrW(hwnd, GWL_STYLE, WS_CHILD | WS_CLIPSIBLINGS | WS_VISIBLE);
    SetWindowLongPtrW(hwnd, GWL_EXSTYLE, WS_EX_NOACTIVATE);
    SetLastError(0);
    HWND old_parent = SetParent(hwnd, application->panel.host);
    if (!old_parent && GetLastError() != 0)
    {
        glfwDestroyWindow(application->panel_window);
        application->panel_window = NULL;
        return false;
    }
    SetWindowPos(
        hwnd,
        HWND_TOP,
        0,
        0,
        rect.right,
        rect.bottom,
        SWP_NOACTIVATE | SWP_SHOWWINDOW | SWP_FRAMECHANGED
    );
    bool ok = renderer_create(
                  &application->panel_renderer,
                  application->panel_window,
                  application->log
              ) &&
              build_panel_scene(application);
    if (!ok)
    {
        destroy_panel_surface(application);
        return false;
    }
    application->panel_next = glfwGetTime();
    application->panel_last = application->panel_next;
    log_message("Live settings preview opened.");
    return true;
}

static void tick_panel(Application *application, double now)
{
    if (application->panel_requested)
    {
        application->panel_requested = false;
        if (!panel_open(&application->panel, &application->settings, application->instance))
        {
            log_message("Could not open settings.");
        }
    }
    if (!application->panel.window)
    {
        return;
    }
    if (application->panel.requested_renderer != RENDERER_BACKEND_NONE)
    {
        RendererBackend requested = application->panel.requested_renderer;
        application->panel.requested_renderer = RENDERER_BACKEND_NONE;
        if (request_renderer(application, requested, true))
        {
            return;
        }
        panel_sync(&application->panel);
    }
    if (application->panel.close_requested)
    {
        close_panel_preview(application);
        if (application->settings_dirty)
        {
            settings_save(&application->settings);
            application->settings_dirty = false;
        }
        return;
    }
    if (application->settings.show_preview && !application->panel_window)
    {
        if (!open_panel_surface(application))
        {
            application->settings.show_preview = false;
            application->panel.changed = true;
            panel_sync(&application->panel);
            log_message("Could not create settings preview.");
        }
    }
    else if (!application->settings.show_preview && application->panel_window)
    {
        destroy_panel_surface(application);
        log_message("Live settings preview released.");
    }
    if (application->panel.changed)
    {
        application->settings_dirty = true;
        application->settings_changed = now;
        application->panel.changed = false;
        application->redraw_requested = true;
        application->panel_redraw = true;
        if (application->panel.rebuild)
        {
            application->rebuild = true;
            application->panel_rebuild = true;
            application->panel.rebuild = false;
        }
    }
    if (application->settings_dirty && now - application->settings_changed >= .45)
    {
        settings_save(&application->settings);
        application->settings_dirty = false;
    }
    if (!application->panel_window || !IsWindowVisible(application->panel.window) ||
        IsIconic(application->panel.window) || now < application->panel_next)
    {
        return;
    }
    application->panel_next = now + 1.0 / 30;
    RECT rect;
    GetClientRect(application->panel.host, &rect);
    int width, height;
    glfwGetFramebufferSize(application->panel_window, &width, &height);
    if (rect.right != width || rect.bottom != height)
    {
        SetWindowPos(
            glfwGetWin32Window(application->panel_window),
            NULL,
            0,
            0,
            rect.right,
            rect.bottom,
            SWP_NOACTIVATE | SWP_NOZORDER
        );
        application->panel_rebuild = true;
    }
    float delta = (float)fmin(.1, now - application->panel_last);
    application->panel_last = now;
    if (application->settings.static_mode && !application->panel_redraw &&
        !application->panel_rebuild)
    {
        return;
    }
    if (application->panel_rebuild && !build_panel_scene(application))
    {
        return;
    }
    if (!application->settings.static_mode)
    {
        update_cursor(
            &application->panel_scene,
            application->panel_window,
            delta,
            application->settings.mouse
        );
        scene_update(&application->panel_scene, delta, application->settings.wind);
    }
    if (!renderer_draw(
            &application->panel_renderer,
            &application->panel_scene,
            &application->settings
        ) ||
        !renderer_present(&application->panel_renderer))
    {
        destroy_panel_surface(application);
        application->settings.show_preview = false;
        application->panel.changed = true;
        panel_sync(&application->panel);
        return;
    }
    application->panel_redraw = false;
}

static HANDLE create_timer(void)
{
    HANDLE timer = CreateWaitableTimerExW(NULL, NULL, 0x00000002, TIMER_ALL_ACCESS);
    if (!timer)
    {
        timer = CreateWaitableTimerW(NULL, FALSE, NULL);
    }
    return timer;
}

static void wait_for_render(HANDLE timer, double seconds)
{
    if (seconds <= 0)
    {
        return;
    }
    if (!timer)
    {
        glfwWaitEventsTimeout(seconds);
        return;
    }
    LARGE_INTEGER delay;
    delay.QuadPart = -(LONGLONG)fmax(1.0, seconds * 10000000.0);
    if (SetWaitableTimer(timer, &delay, 0, NULL, NULL, FALSE))
    {
        MsgWaitForMultipleObjectsEx(1, &timer, INFINITE, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
    }
    else
    {
        glfwWaitEventsTimeout(seconds);
    }
}

static uint64_t filetime_value(FILETIME t)
{
    return ((uint64_t)t.dwHighDateTime << 32) | t.dwLowDateTime;
}

static uint64_t cpu_time(void)
{
    FILETIME creation, exit, kernel, user;
    if (!GetProcessTimes(GetCurrentProcess(), &creation, &exit, &kernel, &user))
    {
        return 0;
    }
    return filetime_value(kernel) + filetime_value(user);
}

static void report_stats(
    Application *application,
    double seconds,
    uint64_t start_cpu,
    size_t frames
)
{
    if (!application->log || seconds <= 0)
    {
        return;
    }
    PROCESS_MEMORY_COUNTERS_EX mem = { 0 };
    mem.cb = sizeof mem;
    GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS *)&mem, sizeof mem);
    SYSTEM_INFO system;
    GetSystemInfo(&system);
    double cpu = (double)(cpu_time() - start_cpu) / 10000000.0 / seconds * 100.0 /
                 (double)system.dwNumberOfProcessors;
    fprintf(
        application->log,
        "Profile: %.2f sec | %zu frames | %.2f FPS | CPU %.2f%% (whole system capacity) | working set %.2f MiB | private bytes %.2f MiB\n",
        seconds,
        frames,
        (double)frames / seconds,
        cpu,
        (double)mem.WorkingSetSize / 1048576.0,
        (double)mem.PrivateUsage / 1048576.0
    );
    fflush(application->log);
}

static void capture_frame(Application *application)
{
    int w = application->renderer.width, h = application->renderer.height;
    if (w <= 0 || h <= 0 || w > 16384 || h > 16384)
    {
        return;
    }
    size_t stride = ((size_t)w * 3 + 3u) & ~3u;
    size_t bytes = stride * (size_t)h;
    unsigned char *pixels = malloc(bytes);
    if (!pixels)
    {
        return;
    }
    if (!renderer_read_bgr(&application->renderer, pixels, stride))
    {
        free(pixels);
        return;
    }
    WCHAR path[MAX_PATH], filename[40];
    settings_exe_dir(path);
    swprintf(filename, 40, L"\\capture_%d.bmp", application->settings.scene);
    wcscat_s(path, MAX_PATH, filename);
    FILE *file = _wfopen(path, L"wb");
    if (file)
    {
        BITMAPFILEHEADER f = { 0 };
        f.bfType = 0x4d42;
        f.bfOffBits = sizeof f + sizeof(BITMAPINFOHEADER);
        f.bfSize = f.bfOffBits + (DWORD)bytes;
        BITMAPINFOHEADER b = { 0 };
        b.biSize = sizeof b;
        b.biWidth = w;
        b.biHeight = h;
        b.biPlanes = 1;
        b.biBitCount = 24;
        b.biSizeImage = (DWORD)bytes;
        fwrite(&f, sizeof f, 1, file);
        fwrite(&b, sizeof b, 1, file);
        fwrite(pixels, 1, bytes, file);
        fclose(file);
        application->capture_written = true;
    }
    free(pixels);
}

static int run(Application *application, HINSTANCE instance)
{
    glfwSetErrorCallback(error_callback);
    if (!glfwInit())
    {
        log_message("GLFW initialization failed");
        return 1;
    }
    GLFWmonitor *monitor = glfwGetPrimaryMonitor();
    const GLFWvidmode *mode = monitor ? glfwGetVideoMode(monitor) : NULL;
    if (!mode)
    {
        glfwTerminate();
        return 1;
    }
    int refresh = mode->refreshRate;
    renderer_window_hints();
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    glfwWindowHint(GLFW_DECORATED, application->preview ? GLFW_TRUE : GLFW_FALSE);
    glfwWindowHint(GLFW_FOCUS_ON_SHOW, application->preview ? GLFW_TRUE : GLFW_FALSE);
    int window_width = application->preview ? 1280 : mode->width,
        window_height = application->preview ? (application->capture ? 720 : 800) : mode->height;
    application->window =
        glfwCreateWindow(window_width, window_height, "AsciiWisp | Whispering grove", NULL, NULL);
    if (!application->window)
    {
        glfwTerminate();
        return 1;
    }
    if (application->log)
    {
        fprintf(
            application->log,
            "Primary display %dx%d @ %d Hz\n",
            mode->width,
            mode->height,
            refresh
        );
        fflush(application->log);
    }
    HWND native = glfwGetWin32Window(application->window);
    HICON icon = LoadIconW(instance, MAKEINTRESOURCEW(IDI_ASCII_TREE));
    SendMessageW(native, WM_SETICON, ICON_BIG, (LPARAM)icon);
    SendMessageW(native, WM_SETICON, ICON_SMALL, (LPARAM)icon);
    if (!application->preview)
    {
        if (!desktop_attach(&application->desktop, native))
        {
            if (application->fallback_renderer != RENDERER_BACKEND_NONE)
            {
                log_message("Desktop attachment failed during renderer switch.");
                glfwDestroyWindow(application->window);
                glfwTerminate();
                return 1;
            }
            log_message("Desktop attachment unavailable; opening fallback preview.");
            application->preview = true;
            glfwSetWindowAttrib(application->window, GLFW_DECORATED, GLFW_TRUE);
            glfwSetWindowSize(application->window, 1280, 800);
            glfwSetWindowPos(application->window, 100, 100);
        }
        else
        {
            log_message(
                application->desktop.raised ? "Attached to the raised Explorer wallpaper layer."
                                            : "Attached to the Explorer wallpaper layer."
            );
        }
    }
    if (!renderer_create(&application->renderer, application->window, application->log) ||
        !rebuild_scene(application) || !create_controller(application, instance))
    {
        log_message("Renderer or controller initialization failed.");
        if (application->desktop.attached)
        {
            desktop_detach(&application->desktop, native);
        }
        scene_destroy(&application->scene);
        renderer_destroy(&application->renderer);
        glfwDestroyWindow(application->window);
        glfwTerminate();
        return 1;
    }
    glfwSetFramebufferSizeCallback(application->window, resize_callback);
    glfwSetKeyCallback(application->window, key_callback);
    if (application->preview && !application->capture)
    {
        glfwShowWindow(application->window);
    }
    bool failed =
        !renderer_draw(&application->renderer, &application->scene, &application->settings);
    if (!failed && application->capture && application->settings.static_mode)
    {
        capture_frame(application);
    }
    if (failed || !renderer_present(&application->renderer))
    {
        failed = true;
        application->running = false;
        log_message("Initial frame presentation failed.");
    }
    if (!failed && !application->preview &&
        !renderer_backend_save_preference(renderer_backend_current()))
    {
        log_message("Unable to save renderer preference.");
    }
    application->redraw_requested = false;
    HANDLE timer = create_timer();
    double begin = glfwGetTime(), last_frame = begin, next_frame = begin, last_check = -1,
           last_report = begin;
    uint64_t start_cpu = cpu_time();
    size_t all_frames = 0, report_frames = 0;
    DesktopVisibility visibility = DESKTOP_VISIBLE;
    bool attachment_safe = true;
    int previous_target = -1;
    bool previous_static_visible = false, last_static = application->settings.static_mode;
    while (application->running && !glfwWindowShouldClose(application->window))
    {
        glfwPollEvents();
        double now = glfwGetTime();
        if (!application->running)
        {
            break;
        }
        tick_panel(application, now);
        if (!application->running)
        {
            break;
        }
        if (application->profile_seconds > 0 && now - begin >= (double)application->profile_seconds)
        {
            break;
        }
        // Explorer can change the desktop layout while we are running.
        if (now - last_check >= .25 || last_check < 0)
        {
            bool safe = desktop_maintain(&application->desktop, native);
            if (safe != attachment_safe)
            {
                log_message(
                    safe ? "Desktop attachment safe; wallpaper restored."
                         : "Unsafe desktop attachment; wallpaper hidden."
                );
                attachment_safe = safe;
            }
            visibility = safe ? desktop_visibility(&application->desktop, native) : DESKTOP_HIDDEN;
            last_check = now;
        }
        bool blocked =
            application->locked || !application->display_on ||
            (!application->preview && desktop_idle(application->settings.idle_seconds)) ||
            visibility == DESKTOP_HIDDEN ||
            (application->preview && glfwGetWindowAttrib(application->window, GLFW_ICONIFIED));
        bool static_visible = application->settings.static_mode && !blocked;
        bool suspend = blocked || application->settings.static_mode;
        if (last_static != application->settings.static_mode)
        {
            last_static = application->settings.static_mode;
            application->redraw_requested = true;
            application->panel_redraw = true;
            if (application->log)
            {
                fprintf(
                    application->log,
                    "Static wallpaper %s at animation time %.3f seconds\n",
                    last_static ? "enabled" : "disabled",
                    application->scene.clock
                );
                fflush(application->log);
            }
        }
        // Lower the frame rate when the desktop is partly covered and stop when hidden.
        int target = suspend                         ? 0
                     : visibility == DESKTOP_PARTIAL ? application->settings.partial_fps
                                                     : application->settings.fps;
        if (refresh > 0 && target > refresh)
        {
            target = refresh;
        }
        if (target != previous_target || static_visible != previous_static_visible)
        {
            if (static_visible && !previous_static_visible)
            {
                application->redraw_requested = true;
            }
            WCHAR status[64];
            if (target)
            {
                swprintf(status, 64, L"Target %d FPS", target);
            }
            else
            {
                wcscpy_s(status, 64, static_visible ? L"Static wallpaper" : L"Suspended");
            }
            tray_tip(application, status);
            if (application->preview && !target)
            {
                WCHAR title[128];
                swprintf(
                    title,
                    128,
                    L"AsciiWisp | %ls | %ls",
                    scene_name(application->settings.scene),
                    status
                );
                SetWindowTextW(native, title);
            }
            if (application->log)
            {
                fprintf(
                    application->log,
                    "Adaptive target: %d FPS%s\n",
                    target,
                    static_visible ? " (static)" : ""
                );
                fflush(application->log);
            }
            previous_target = target;
            previous_static_visible = static_visible;
            last_frame = now;
            next_frame = now;
            last_report = now;
            report_frames = 0;
        }
        if (application->resize_pending && now - application->resize_time > .15)
        {
            application->rebuild = true;
        }
        if (application->rebuild && !blocked)
        {
            if (!rebuild_scene(application))
            {
                log_message("Scene regeneration failed");
                failed = true;
                application->running = false;
                break;
            }
        }
        if (static_visible && application->redraw_requested)
        {
            if (!renderer_draw(
                    &application->renderer,
                    &application->scene,
                    &application->settings
                ) ||
                !renderer_present(&application->renderer))
            {
                log_message("Frame presentation failed.");
                failed = true;
                application->running = false;
                break;
            }
            all_frames++;
            application->redraw_requested = false;
        }
        if (suspend)
        {
            glfwWaitEventsTimeout(
                application->panel_window && !application->settings.static_mode ? 1.0 / 30 : .25
            );
            continue;
        }
        if (now < next_frame)
        {
            double wake = next_frame - now;
            if (application->panel_window)
            {
                wake = fmin(wake, 1.0 / 30);
            }
            wait_for_render(timer, wake);
            continue;
        }
        float delta = (float)fmin(.1, now - last_frame);
        last_frame = now;
        update_cursor(&application->scene, application->window, delta, application->settings.mouse);
        scene_update(&application->scene, delta, application->settings.wind);
        if (!renderer_draw(&application->renderer, &application->scene, &application->settings))
        {
            log_message("Frame rendering failed.");
            failed = true;
            application->running = false;
            break;
        }
        if (application->capture && !application->capture_written && now - begin > 1.3)
        {
            capture_frame(application);
        }
        if (!renderer_present(&application->renderer))
        {
            log_message("Frame presentation failed.");
            failed = true;
            application->running = false;
            break;
        }
        all_frames++;
        report_frames++;
        application->redraw_requested = false;
        double interval = 1.0 / (double)target;
        next_frame += interval;
        if (next_frame < now - interval)
        {
            next_frame = now + interval;
        }
        double after = glfwGetTime();
        if (after - last_report >= 1)
        {
            application->fps = (double)report_frames / (after - last_report);
            last_report = after;
            report_frames = 0;
            if (application->preview)
            {
                WCHAR title[120];
                swprintf(
                    title,
                    120,
                    L"AsciiWisp | %ls | %.0f FPS",
                    scene_name(application->settings.scene),
                    application->fps
                );
                SetWindowTextW(native, title);
            }
            else
            {
                WCHAR status[64];
                swprintf(status, 64, L"%.0f FPS", application->fps);
                tray_tip(application, status);
            }
        }
    }
    if (application->desktop.attached)
    {
        desktop_hide(&application->desktop, native);
    }
    report_stats(application, glfwGetTime() - begin, start_cpu, all_frames);
    if (application->panel.window)
    {
        close_panel_preview(application);
    }
    if (application->settings_dirty)
    {
        settings_save(&application->settings);
    }
    if (timer)
    {
        CloseHandle(timer);
    }
    if (application->tray_added)
    {
        Shell_NotifyIconW(NIM_DELETE, &application->icon);
    }
    if (application->emergency_hotkey)
    {
        UnregisterHotKey(application->controller, EXIT_WALLPAPER_HOTKEY);
    }
    if (application->power_notification)
    {
        UnregisterPowerSettingNotification(application->power_notification);
    }
    WTSUnRegisterSessionNotification(application->controller);
    DestroyWindow(application->controller);
    scene_destroy(&application->scene);
    renderer_destroy(&application->renderer);
    if (application->desktop.attached)
    {
        desktop_detach(&application->desktop, native);
    }
    glfwDestroyWindow(application->window);
    glfwTerminate();
    return failed ? 1 : 0;
}

static RendererBackend renderer_argument(const char *command, const char *prefix)
{
    const char *value = strstr(command, prefix);
    if (!value)
    {
        return RENDERER_BACKEND_NONE;
    }
    value += strlen(prefix);
    if (!strncmp(value, "opengl", 6) && (value[6] == 0 || value[6] == ' ' || value[6] == '\t'))
    {
        return RENDERER_BACKEND_OPENGL;
    }
    if (!strncmp(value, "d3d11", 5) && (value[5] == 0 || value[5] == ' ' || value[5] == '\t'))
    {
        return RENDERER_BACKEND_D3D11;
    }
    return RENDERER_BACKEND_NONE;
}

static bool launch_renderer(
    RendererBackend backend,
    RendererBackend fallback,
    bool preview,
    bool capture,
    bool open_settings,
    int profile,
    int scene
)
{
    WCHAR path[MAX_PATH], directory[MAX_PATH], command[MAX_PATH + 256], option[64];
    if (!renderer_backend_path(backend, path))
    {
        return false;
    }
    settings_exe_dir(directory);
    swprintf_s(
        command,
        MAX_PATH + 256,
        L"\"%ls\" --renderer=%ls %ls%ls%ls",
        path,
        renderer_backend_argument(backend),
        preview ? L"--preview" : L"--wallpaper",
        capture ? L" --capture" : L"",
        open_settings ? L" --settings" : L""
    );
    if (profile > 0)
    {
        swprintf_s(option, 64, L" --profile=%d", profile);
        wcscat_s(command, MAX_PATH + 256, option);
    }
    if (scene >= 0)
    {
        swprintf_s(option, 64, L" --scene=%d", scene);
        wcscat_s(command, MAX_PATH + 256, option);
    }
    if (fallback != RENDERER_BACKEND_NONE)
    {
        swprintf_s(option, 64, L" --fallback-renderer=%ls", renderer_backend_argument(fallback));
        wcscat_s(command, MAX_PATH + 256, option);
    }
    STARTUPINFOW startup = { 0 };
    startup.cb = sizeof startup;
    PROCESS_INFORMATION process = { 0 };
    if (!CreateProcessW(path, command, NULL, NULL, FALSE, 0, NULL, directory, &startup, &process))
    {
        return false;
    }
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return true;
}

int WINAPI WinMain(HINSTANCE instance, HINSTANCE previous, LPSTR command, int show)
{
    Application application = { 0 };
    app = &application;
    application.running = true;
    application.display_on = true;
    application.instance = instance;
    application.switch_to = RENDERER_BACKEND_NONE;
    if (strstr(command, "--stop"))
    {
        HWND controller = FindWindowW(L"DesktopWallpaperController", L"ASCII Wallpaper Controller");
        if (controller)
        {
            PostMessageW(controller, WM_CLOSE, 0, 0);
        }
        return 0;
    }
    application.panel_requested = strstr(command, "--settings") != NULL;
    application.capture = strstr(command, "--capture") != NULL;
    application.preview = strstr(command, "--preview") != NULL || application.capture;
    const char *profile = strstr(command, "--profile=");
    if (profile)
    {
        application.profile_seconds = atoi(profile + 10);
    }
    if (application.capture && application.profile_seconds <= 0)
    {
        application.profile_seconds = 2;
    }
    const char *selected_scene = strstr(command, "--scene=");
    int scene = selected_scene ? atoi(selected_scene + 8) : -1;
    if (scene < 0 || scene >= SCENE_COUNT)
    {
        scene = -1;
    }
    bool original_preview = application.preview;
    RendererBackend current = renderer_backend_current();
    RendererBackend requested = renderer_argument(command, "--renderer=");
    application.fallback_renderer = renderer_argument(command, "--fallback-renderer=");
    if (application.fallback_renderer == current)
    {
        application.fallback_renderer = RENDERER_BACKEND_NONE;
    }
    RendererBackend desired = requested != RENDERER_BACKEND_NONE
                                  ? requested
                                  : (application.preview ? current : renderer_backend_preference());
    if (desired != current)
    {
        if (launch_renderer(
                desired,
                current,
                application.preview,
                application.capture,
                application.panel_requested,
                application.profile_seconds,
                scene
            ))
        {
            return 0;
        }
        if (!profile && requested != RENDERER_BACKEND_NONE)
        {
            MessageBoxW(
                NULL,
                L"Unable to launch the selected renderer. Starting the available renderer instead.",
                L"AsciiWisp",
                MB_ICONWARNING
            );
        }
    }
    HANDLE singleton = NULL;
    if (!application.preview)
    {
        singleton = CreateMutexW(NULL, FALSE, L"Local\\AsciiWallpaperEngine");
        if (!singleton || GetLastError() == ERROR_ALREADY_EXISTS)
        {
            if (singleton)
            {
                CloseHandle(singleton);
            }
            HWND controller =
                FindWindowW(L"DesktopWallpaperController", L"ASCII Wallpaper Controller");
            if (application.panel_requested && controller)
            {
                PostMessageW(controller, OPEN_SETTINGS_MESSAGE, 0, 0);
            }
            else
            {
                MessageBoxW(
                    NULL,
                    L"The wallpaper is already running. Use the tray icon to control it.",
                    L"AsciiWisp",
                    MB_OK
                );
            }
            return 0;
        }
    }
    settings_load(&application.settings);
    if (GetFileAttributesW(application.settings.path) == INVALID_FILE_ATTRIBUTES)
    {
        settings_save(&application.settings);
    }
    if (scene >= 0)
    {
        settings_select_scene(&application.settings, scene);
    }
    WCHAR path[MAX_PATH];
    settings_exe_dir(path);
    wcscat_s(path, MAX_PATH, application.preview ? L"\\preview.log" : L"\\engine.log");
    application.log = _wfopen(path, L"w");
    int result = run(&application, instance);
    if (application.log)
    {
        fclose(application.log);
    }
    if (singleton)
    {
        CloseHandle(singleton);
    }
    if (application.switch_to != RENDERER_BACKEND_NONE)
    {
        if (launch_renderer(
                application.switch_to,
                current,
                original_preview,
                application.capture,
                application.switch_open_settings,
                application.profile_seconds,
                -1
            ))
        {
            return 0;
        }
        bool restored = launch_renderer(
            current,
            RENDERER_BACKEND_NONE,
            original_preview,
            application.capture,
            application.switch_open_settings,
            application.profile_seconds,
            -1
        );
        if (!profile)
        {
            MessageBoxW(
                NULL,
                restored ? L"Unable to switch renderers. The previous renderer was restarted."
                         : L"Unable to switch renderers or restart the previous renderer.",
                L"AsciiWisp",
                MB_ICONWARNING
            );
        }
        return restored ? 0 : 1;
    }
    if (result != 0 && application.fallback_renderer != RENDERER_BACKEND_NONE)
    {
        bool restored = launch_renderer(
            application.fallback_renderer,
            RENDERER_BACKEND_NONE,
            original_preview,
            application.capture,
            strstr(command, "--settings") != NULL,
            application.profile_seconds,
            -1
        );
        if (restored)
        {
            if (!profile)
            {
                MessageBoxW(
                    NULL,
                    L"The selected renderer failed to initialize. The previous renderer was restarted.",
                    L"AsciiWisp",
                    MB_ICONWARNING
                );
            }
            return 0;
        }
    }
    if (result != 0 && !profile)
    {
        MessageBoxW(
            NULL,
            L"Unable to initialize the wallpaper. See engine.log or preview.log beside the executable.",
            L"AsciiWisp",
            MB_ICONERROR
        );
    }
    return result;
}
