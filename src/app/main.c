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
#include "application.h"
#include "resource.h"

#define OPEN_SETTINGS_MESSAGE (WM_APP + 11)
#define EXIT_WALLPAPER_HOTKEY 1

static Application *app;
static const GUID console_display_state = {
    0x6fe69556, 0x704a, 0x47a0, { 0x8f, 0x24, 0xc2, 0x8d, 0x93, 0x6f, 0xda, 0x47 }
};

void application_log(const char *message)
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

bool application_request_renderer(Application *application, RendererBackend backend,
                                  bool open_settings)
{
    if (backend == renderer_backend_current())
    {
        return false;
    }
    WCHAR path[MAX_PATH];
    if (!renderer_backend_path(backend, path))
    {
        MessageBoxW(application->panel.window ? application->panel.window : application->controller,
                    L"The selected renderer executable is missing.", L"AsciiWisp", MB_ICONWARNING);
        return false;
    }
    if (!settings_save(&application->settings))
    {
        MessageBoxW(application->panel.window ? application->panel.window : application->controller,
                    L"Unable to save settings before switching renderers.", L"AsciiWisp",
                    MB_ICONWARNING);
        return false;
    }
    application->settings_dirty = false;
    application->switch_to = backend;
    application->switch_open_settings = open_settings;
    application->running = false;
    return true;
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
                tray_show_menu(application);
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
    application->controller = CreateWindowExW(WS_EX_TOOLWINDOW, L"DesktopWallpaperController",
                                              application->preview ? L"ASCII Preview Controller"
                                                                   : L"ASCII Wallpaper Controller",
                                              WS_POPUP, 0, 0, 0, 0, NULL, NULL, instance, NULL);
    if (!application->controller)
    {
        return false;
    }
    application->taskbar_created = RegisterWindowMessageW(L"TaskbarCreated");
    WTSRegisterSessionNotification(application->controller, NOTIFY_FOR_THIS_SESSION);
    application->power_notification = RegisterPowerSettingNotification(
        application->controller, &console_display_state, DEVICE_NOTIFY_WINDOW_HANDLE);
    if (!application->preview)
    {
        tray_add(application);
        application->emergency_hotkey =
            RegisterHotKey(application->controller, EXIT_WALLPAPER_HOTKEY,
                           MOD_CONTROL | MOD_ALT | MOD_SHIFT | MOD_NOREPEAT, 'G') != 0;
        application_log(application->emergency_hotkey
                            ? "Emergency exit: Ctrl+Alt+Shift+G."
                            : "Emergency hotkey could not be registered.");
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
    if (!renderer_rebuild_scene(&application->renderer, &application->scene, w, h, cw, ch,
                                &application->settings, application->scene.clock))
    {
        if (application->settings.scene != SCENE_DESIGN)
        {
            return false;
        }
        application_log("Cannot load the custom design. Returning to Whispering grove.");
        application->settings.design[0] = 0;
        settings_select_scene(&application->settings, settings_fallback_scene(&application->settings));
        application->settings_dirty = true;
        application->panel_rebuild = true;
        panel_sync(&application->panel);
        if (!renderer_rebuild_scene(&application->renderer, &application->scene, w, h, cw, ch,
                                    &application->settings, application->scene.clock))
        {
            return false;
        }
    }
    application->width = w;
    application->height = h;
    application->rebuild = false;
    application->resize_pending = false;
    application->redraw_requested = true;
    if (application->log)
    {
        fprintf(application->log, "Scene %d: %dx%d, %zu glyphs, %zu particles, cell %dx%d\n",
                scene_file_id(application->settings.scene), w, h, application->scene.count,
                application->scene.particle_count, cw, ch);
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

void update_cursor(Scene *scene, GLFWwindow *window, float delta, float strength)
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
    scene_set_mouse(scene, scene->mouse_x + (x - scene->mouse_x) * blend,
                    scene->mouse_y + (y - scene->mouse_y) * blend,
                    scene->mouse_strength + (target - scene->mouse_strength) * blend);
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

static void report_stats(Application *application, double seconds, uint64_t start_cpu,
                         size_t frames)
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
        seconds, frames, (double)frames / seconds, cpu, (double)mem.WorkingSetSize / 1048576.0,
        (double)mem.PrivateUsage / 1048576.0);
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
    swprintf(filename, 40, L"\\capture_%d.bmp", scene_file_id(application->settings.scene));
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

static bool run_frames(Application *application, HWND native, int refresh, bool failed)
{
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
        preview_tick(application, now);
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
                application_log(safe ? "Desktop attachment safe; wallpaper restored."
                                     : "Unsafe desktop attachment; wallpaper hidden.");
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
        bool still = application->settings.static_mode || application->settings.scene == SCENE_DESIGN;
        bool static_visible = still && !blocked;
        bool suspend = blocked || still;
        if (last_static != application->settings.static_mode)
        {
            last_static = application->settings.static_mode;
            application->redraw_requested = true;
            application->panel_redraw = true;
            if (application->log)
            {
                fprintf(application->log, "Static wallpaper %s at animation time %.3f seconds\n",
                        last_static ? "enabled" : "disabled", application->scene.clock);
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
                swprintf(title, 128, L"AsciiWisp | %ls | %ls",
                         scene_name(application->settings.scene), status);
                SetWindowTextW(native, title);
            }
            if (application->log)
            {
                fprintf(application->log, "Adaptive target: %d FPS%s\n", target,
                        static_visible ? " (static)" : "");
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
            application->redraw_requested = true;
            if (!rebuild_scene(application))
            {
                application_log("Scene regeneration failed");
                failed = true;
                break;
            }
        }
        if (static_visible && application->redraw_requested)
        {
            if (!renderer_draw(&application->renderer, &application->scene,
                               &application->settings) ||
                !renderer_present(&application->renderer))
            {
                application_log("Frame presentation failed.");
                failed = true;
                break;
            }
            all_frames++;
            application->redraw_requested = false;
        }
        if (suspend)
        {
            glfwWaitEventsTimeout(
                application->panel_window && !application->settings.static_mode ? 1.0 / 30 : .25);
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
            application_log("Frame rendering failed.");
            failed = true;
            break;
        }
        if (application->capture && !application->capture_written && now - begin > 1.3)
        {
            capture_frame(application);
        }
        if (!renderer_present(&application->renderer))
        {
            application_log("Frame presentation failed.");
            failed = true;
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
                swprintf(title, 120, L"AsciiWisp | %ls | %.0f FPS",
                         scene_name(application->settings.scene), application->fps);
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
    if (failed)
    {
        application->running = false;
    }
    if (application->desktop.attached)
    {
        desktop_hide(&application->desktop, native);
    }
    if (application->preview && !application->capture &&
        !glfwGetWindowAttrib(application->window, GLFW_MAXIMIZED) &&
        !glfwGetWindowAttrib(application->window, GLFW_ICONIFIED))
    {
        int width, height;
        glfwGetWindowSize(application->window, &width, &height);
        WCHAR value[24];
        swprintf_s(value, ARRAYSIZE(value), L"%d", width);
        WritePrivateProfileStringW(L"windows", L"preview_width", value, application->settings.path);
        swprintf_s(value, ARRAYSIZE(value), L"%d", height);
        WritePrivateProfileStringW(L"windows", L"preview_height", value, application->settings.path);
    }
    report_stats(application, glfwGetTime() - begin, start_cpu, all_frames);
    if (application->panel.window)
    {
        preview_close(application);
    }
    if (application->settings_dirty)
    {
        settings_save(&application->settings);
    }
    if (timer)
    {
        CloseHandle(timer);
    }
    return failed;
}

static int run(Application *application, HINSTANCE instance)
{
    glfwSetErrorCallback(error_callback);
    if (!glfwInit())
    {
        application_log("GLFW initialization failed");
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
    int window_width = mode->width;
    int window_height = mode->height;
    if (application->preview)
    {
        window_width = 1280;
        window_height = 720;
        if (!application->capture)
        {
            const WCHAR *path = application->settings.path;
            int width = GetPrivateProfileIntW(L"windows", L"preview_width", 1280, path);
            int height = GetPrivateProfileIntW(L"windows", L"preview_height", 800, path);
            window_width = min(mode->width, max(320, width));
            window_height = min(mode->height, max(240, height));
        }
    }
    application->window =
        glfwCreateWindow(window_width, window_height, "AsciiWisp | Whispering grove", NULL, NULL);
    if (!application->window)
    {
        glfwTerminate();
        return 1;
    }
    if (application->log)
    {
        fprintf(application->log, "Primary display %dx%d @ %d Hz\n", mode->width, mode->height,
                refresh);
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
                application_log("Desktop attachment failed during renderer switch.");
                glfwDestroyWindow(application->window);
                glfwTerminate();
                return 1;
            }
            application_log("Desktop attachment unavailable; opening fallback preview.");
            application->preview = true;
            glfwSetWindowAttrib(application->window, GLFW_DECORATED, GLFW_TRUE);
            glfwSetWindowSize(application->window, 1280, 800);
            glfwSetWindowPos(application->window, 100, 100);
        }
        else
        {
            application_log(application->desktop.raised
                                ? "Attached to the raised Explorer wallpaper layer."
                                : "Attached to the Explorer wallpaper layer.");
        }
    }
    if (!renderer_create(&application->renderer, application->window, application->log) ||
        !rebuild_scene(application) || !create_controller(application, instance))
    {
        application_log("Renderer or controller initialization failed.");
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
    if (!failed && application->capture &&
        (application->settings.static_mode || application->settings.scene == SCENE_DESIGN))
    {
        capture_frame(application);
    }
    if (failed || !renderer_present(&application->renderer))
    {
        failed = true;
        application->running = false;
        application_log("Initial frame presentation failed.");
    }
    if (!failed && !application->preview &&
        !renderer_backend_save_preference(renderer_backend_current()))
    {
        application_log("Unable to save renderer preference.");
    }
    application->redraw_requested = false;
    failed = run_frames(application, native, refresh, failed);
    tray_remove(application);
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

typedef struct
{
    bool preview;
    bool capture;
    bool open_settings;
    int profile_seconds;
    int scene;
} LaunchOptions;

static bool launch_renderer(RendererBackend backend, RendererBackend fallback,
                            LaunchOptions options)
{
    WCHAR path[MAX_PATH], directory[MAX_PATH], command[MAX_PATH + 256], option[64];
    if (!renderer_backend_path(backend, path))
    {
        return false;
    }
    settings_exe_dir(directory);
    swprintf_s(command, MAX_PATH + 256, L"\"%ls\" --renderer=%ls %ls%ls%ls", path,
               renderer_backend_argument(backend), options.preview ? L"--preview" : L"--wallpaper",
               options.capture ? L" --capture" : L"", options.open_settings ? L" --settings" : L"");
    if (options.profile_seconds > 0)
    {
        swprintf_s(option, 64, L" --profile=%d", options.profile_seconds);
        wcscat_s(command, MAX_PATH + 256, option);
    }
    if (options.scene >= 0)
    {
        swprintf_s(option, 64, L" --scene=%d", scene_file_id(options.scene));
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
    int scene = selected_scene ? scene_from_file_id(atoi(selected_scene + 8)) : -1;
    if (scene < 0 || scene >= SCENE_DESIGN)
    {
        scene = -1;
    }
    LaunchOptions options = { application.preview, application.capture, application.panel_requested,
                              application.profile_seconds, scene };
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
        if (launch_renderer(desired, current, options))
        {
            return 0;
        }
        if (!profile && requested != RENDERER_BACKEND_NONE)
        {
            MessageBoxW(
                NULL,
                L"Unable to launch the selected renderer. Starting the available renderer instead.",
                L"AsciiWisp", MB_ICONWARNING);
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
                MessageBoxW(NULL,
                            L"The wallpaper is already running. Use the tray icon to control it.",
                            L"AsciiWisp", MB_OK);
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
    options.scene = -1;
    if (application.switch_to != RENDERER_BACKEND_NONE)
    {
        options.open_settings = application.switch_open_settings;
        if (launch_renderer(application.switch_to, current, options))
        {
            return 0;
        }
        bool restored = launch_renderer(current, RENDERER_BACKEND_NONE, options);
        if (!profile)
        {
            MessageBoxW(NULL,
                        restored
                            ? L"Unable to switch renderers. The previous renderer was restarted."
                            : L"Unable to switch renderers or restart the previous renderer.",
                        L"AsciiWisp", MB_ICONWARNING);
        }
        return restored ? 0 : 1;
    }
    if (result != 0 && application.fallback_renderer != RENDERER_BACKEND_NONE)
    {
        bool restored =
            launch_renderer(application.fallback_renderer, RENDERER_BACKEND_NONE, options);
        if (restored)
        {
            if (!profile)
            {
                MessageBoxW(
                    NULL,
                    L"The selected renderer failed to initialize. The previous renderer was restarted.",
                    L"AsciiWisp", MB_ICONWARNING);
            }
            return 0;
        }
    }
    if (result != 0 && !profile)
    {
        MessageBoxW(
            NULL,
            L"Unable to initialize the wallpaper. See engine.log or preview.log beside the executable.",
            L"AsciiWisp", MB_ICONERROR);
    }
    return result;
}
