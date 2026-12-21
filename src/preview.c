#define GLFW_INCLUDE_NONE
#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3.h>
#include <GLFW/glfw3native.h>
#include <math.h>
#include "application.h"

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

void preview_close(Application *application)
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
    if (!renderer_rebuild_scene(
            &application->panel_renderer,
            &application->panel_scene,
            w,
            h,
            cw,
            ch,
            &application->settings,
            application->scene.clock
        ))
    {
        return false;
    }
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
    application_log("Live settings preview opened.");
    return true;
}

void preview_tick(Application *application, double now)
{
    if (application->panel_requested)
    {
        application->panel_requested = false;
        if (!panel_open(&application->panel, &application->settings, application->instance))
        {
            application_log("Could not open settings.");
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
        if (application_request_renderer(application, requested, true))
        {
            return;
        }
        panel_sync(&application->panel);
    }
    if (application->panel.close_requested)
    {
        preview_close(application);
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
            application_log("Could not create settings preview.");
        }
    }
    else if (!application->settings.show_preview && application->panel_window)
    {
        destroy_panel_surface(application);
        application_log("Live settings preview released.");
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
