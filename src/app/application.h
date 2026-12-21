#ifndef APPLICATION_H
#define APPLICATION_H

#include <windows.h>
#include <shellapi.h>
#include "platform/desktop.h"
#include "ui/panel.h"
#include "render/renderer.h"
#include "render/renderer_backend.h"
#include "scene/scene.h"
#include "config/settings.h"

#define TRAY_MESSAGE (WM_APP + 10)

typedef struct
{
    Settings settings;
    Desktop desktop;
    Scene scene;
    Renderer renderer;
    struct GLFWwindow *window;
    struct GLFWwindow *panel_window;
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

void application_log(const char *message);
bool application_request_renderer(Application *application, RendererBackend backend,
                                  bool open_settings);
void update_cursor(Scene *scene, struct GLFWwindow *window, float delta, float strength);

void tray_add(Application *application);
void tray_tip(Application *application, const WCHAR *state);
void tray_show_menu(Application *application);
void tray_remove(Application *application);

void preview_close(Application *application);
void preview_tick(Application *application, double now);

#endif
