#include "desktop.h"
#include <dwmapi.h>
#include <wchar.h>

static BOOL CALLBACK find_worker(HWND window, LPARAM data)
{
    HWND icons = FindWindowExW(window, NULL, L"SHELLDLL_DefView", NULL);
    if (icons)
    {
        HWND worker = FindWindowExW(NULL, window, L"WorkerW", NULL);
        if (worker && IsWindowVisible(worker))
        {
            *(HWND *)data = worker;
            return FALSE;
        }
    }
    return TRUE;
}

static HWND get_wallpaper_worker(HWND progman)
{
    HWND worker = FindWindowExW(progman, NULL, L"WorkerW", NULL);
    if (worker && IsWindowVisible(worker))
    {
        return worker;
    }

    worker = NULL;
    EnumWindows(find_worker, (LPARAM)&worker);
    if (worker)
    {
        return worker;
    }

    // Ask Explorer to create a WorkerW if there is not one yet.
    DWORD_PTR result = 0;
    SendMessageTimeoutW(progman, 0x052C, 0xD, 1, SMTO_NORMAL, 1000, &result);
    SendMessageTimeoutW(progman, 0x052C, 0, 0, SMTO_NORMAL, 1000, &result);
    worker = FindWindowExW(progman, NULL, L"WorkerW", NULL);
    if (worker && IsWindowVisible(worker))
    {
        return worker;
    }

    worker = NULL;
    EnumWindows(find_worker, (LPARAM)&worker);
    return worker;
}

static bool raised_order_valid(HWND parent, HWND worker, HWND window)
{
    HWND icons = FindWindowExW(parent, NULL, L"SHELLDLL_DefView", NULL);
    if (!icons)
    {
        return false;
    }

    // The wallpaper host belongs between the desktop icons and WorkerW.
    bool behind_icons = false;
    bool behind_window = false;
    for (HWND sibling = GetWindow(parent, GW_CHILD); sibling;
         sibling = GetWindow(sibling, GW_HWNDNEXT))
    {
        if (sibling == icons)
        {
            behind_icons = true;
        }
        if (sibling == window)
        {
            if (!behind_icons)
            {
                return false;
            }
            behind_window = true;
        }
        if (sibling == worker)
        {
            return behind_window;
        }
    }

    return false;
}

static bool desktop_occludes_foreground(HWND parent)
{
    HWND root = GetAncestor(parent, GA_ROOT);
    HWND foreground = GetForegroundWindow();
    if (!root || !foreground)
    {
        return false;
    }

    foreground = GetAncestor(foreground, GA_ROOT);
    if (!foreground || foreground == root)
    {
        return false;
    }

    for (HWND above = GetWindow(foreground, GW_HWNDPREV); above;
         above = GetWindow(above, GW_HWNDPREV))
    {
        if (above == root)
        {
            return true;
        }
    }

    return false;
}

static LRESULT CALLBACK wallpaper_host_proc(HWND window, UINT message, WPARAM w_param,
                                            LPARAM l_param)
{
    switch (message)
    {
        case WM_ERASEBKGND:
            return 1;

        case WM_NCHITTEST:
            return HTTRANSPARENT;

        case WM_MOUSEACTIVATE:
            return MA_NOACTIVATE;

        default:
            return DefWindowProcW(window, message, w_param, l_param);
    }
}

static HWND create_wallpaper_host(HWND parent, RECT monitor)
{
    HINSTANCE instance = GetModuleHandleW(NULL);
    const WCHAR *class_name = L"AsciiWispWallpaperHost";
    WNDCLASSW window_class = { 0 };
    window_class.lpfnWndProc = wallpaper_host_proc;
    window_class.hInstance = instance;
    window_class.lpszClassName = class_name;
    if (!RegisterClassW(&window_class) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
    {
        return NULL;
    }

    HWND host = CreateWindowExW(
        WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, class_name,
        L"AsciiWisp Wallpaper Host", WS_POPUP | WS_CLIPCHILDREN | WS_CLIPSIBLINGS | WS_DISABLED,
        monitor.left, monitor.top, monitor.right - monitor.left, monitor.bottom - monitor.top, NULL,
        NULL, instance, NULL);
    if (!host)
    {
        return NULL;
    }

    SetWindowLongPtrW(host, GWL_STYLE, WS_CHILD | WS_CLIPCHILDREN | WS_CLIPSIBLINGS | WS_DISABLED);
    // SetParent may return NULL on success, so clear the last error first.
    SetLastError(0);
    HWND previous_parent = SetParent(host, parent);
    bool parent_failed = !previous_parent && GetLastError() != 0;

    POINT position = { monitor.left, monitor.top };
    MapWindowPoints(HWND_DESKTOP, parent, &position, 1);
    HWND icons = FindWindowExW(parent, NULL, L"SHELLDLL_DefView", NULL);
    if (parent_failed || !icons || !SetLayeredWindowAttributes(host, 0, 255, LWA_ALPHA) ||
        !SetWindowPos(host, icons, position.x, position.y, monitor.right - monitor.left,
                      monitor.bottom - monitor.top,
                      SWP_NOOWNERZORDER | SWP_NOACTIVATE | SWP_HIDEWINDOW | SWP_FRAMECHANGED))
    {
        DestroyWindow(host);
        return NULL;
    }

    return host;
}

bool desktop_attach(Desktop *desktop, HWND window)
{
    HWND progman = FindWindowW(L"Progman", NULL);
    if (!progman)
    {
        return false;
    }

    HWND worker = get_wallpaper_worker(progman);
    if (!worker)
    {
        return false;
    }

    bool raised = GetParent(worker) == progman &&
                  (GetWindowLongPtrW(progman, GWL_EXSTYLE) & WS_EX_NOREDIRECTIONBITMAP) &&
                  FindWindowExW(progman, NULL, L"SHELLDLL_DefView", NULL);
    HWND parent = raised ? progman : worker;
    MONITORINFO monitor_info = { sizeof monitor_info };
    if (!GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTOPRIMARY), &monitor_info))
    {
        return false;
    }
    desktop->monitor = monitor_info.rcMonitor;

    // GLFW uses CS_OWNDC, so the layered window needs a separate host.
    HWND host = raised ? create_wallpaper_host(parent, monitor_info.rcMonitor) : NULL;
    if (raised && !host)
    {
        return false;
    }

    HWND render_parent = host ? host : parent;
    LONG_PTR original_style = GetWindowLongPtrW(window, GWL_STYLE);
    SetWindowLongPtrW(window, GWL_STYLE,
                      (original_style & ~(WS_POPUP | WS_CAPTION | WS_THICKFRAME | WS_SYSMENU)) |
                          WS_CHILD | WS_CLIPSIBLINGS | WS_DISABLED);
    LONG_PTR extended_style = GetWindowLongPtrW(window, GWL_EXSTYLE);
    SetWindowLongPtrW(window, GWL_EXSTYLE,
                      (extended_style & ~WS_EX_APPWINDOW) | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE |
                          WS_EX_TRANSPARENT);

    SetLastError(0);
    HWND previous_parent = SetParent(window, render_parent);
    if (!previous_parent && GetLastError() != 0)
    {
        SetWindowLongPtrW(window, GWL_STYLE, original_style);
        SetWindowLongPtrW(window, GWL_EXSTYLE, extended_style);
        if (host)
        {
            DestroyWindow(host);
        }
        return false;
    }

    POINT position = { monitor_info.rcMonitor.left, monitor_info.rcMonitor.top };
    MapWindowPoints(HWND_DESKTOP, render_parent, &position, 1);
    bool positioned = SetWindowPos(window, HWND_BOTTOM, position.x, position.y,
                                   monitor_info.rcMonitor.right - monitor_info.rcMonitor.left,
                                   monitor_info.rcMonitor.bottom - monitor_info.rcMonitor.top,
                                   SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_FRAMECHANGED |
                                       (host ? SWP_SHOWWINDOW : SWP_HIDEWINDOW)) &&
                      (!host || raised_order_valid(parent, worker, host));
    if (!positioned || GetParent(window) != render_parent)
    {
        ShowWindow(window, SW_HIDE);
        SetParent(window, previous_parent);
        SetWindowLongPtrW(window, GWL_STYLE, original_style);
        SetWindowLongPtrW(window, GWL_EXSTYLE, extended_style);
        if (host)
        {
            DestroyWindow(host);
        }
        return false;
    }

    desktop->worker = worker;
    desktop->parent = parent;
    desktop->host = host;
    desktop->attached = true;
    desktop->raised = raised;

    return true;
}

bool desktop_maintain(Desktop *desktop, HWND window)
{
    if (!desktop->attached)
    {
        return true;
    }

    HWND surface = desktop->host ? desktop->host : window;
    HWND render_parent = desktop->host ? desktop->host : desktop->parent;
    bool safe = IsWindow(desktop->parent) && GetParent(window) == render_parent &&
                IsWindowVisible(desktop->parent);
    if (safe && desktop->raised)
    {
        desktop->worker = FindWindowExW(desktop->parent, NULL, L"WorkerW", NULL);
        safe = desktop->worker && GetParent(desktop->host) == desktop->parent;
    }

    if (safe)
    {
        safe = IsWindow(desktop->worker) && !desktop_occludes_foreground(desktop->parent);
    }

    if (safe && desktop->raised && !raised_order_valid(desktop->parent, desktop->worker, surface))
    {
        // Explorer sometimes moves the wallpaper layer above our host. Wait for the order to
        // settle, then reinsert only our hidden host behind the icons.
        ULONGLONG now = GetTickCount64();
        if (!desktop->repair_after)
        {
            desktop->repair_after = now + 500;
        }
        safe = false;
        if (now >= desktop->repair_after)
        {
            desktop->repair_after = now + 1000;
            HWND icons = FindWindowExW(desktop->parent, NULL, L"SHELLDLL_DefView", NULL);
            if (icons)
            {
                safe = SetWindowPos(surface, icons, 0, 0, 0, 0,
                                    SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER |
                                        SWP_HIDEWINDOW) &&
                       GetParent(window) == render_parent &&
                       raised_order_valid(desktop->parent, desktop->worker, surface) &&
                       !desktop_occludes_foreground(desktop->parent);
            }
        }
    }
    else
    {
        desktop->repair_after = 0;
    }

    bool shown = (GetWindowLongPtrW(surface, GWL_STYLE) & WS_VISIBLE) != 0;
    if (!safe && shown)
    {
        ShowWindow(surface, SW_HIDE);
    }

    if (!safe && GetParent(window) != render_parent)
    {
        ShowWindow(window, SW_HIDE);
    }

    if (safe && desktop->host && !(GetWindowLongPtrW(window, GWL_STYLE) & WS_VISIBLE))
    {
        safe = SetWindowPos(window, NULL, 0, 0, 0, 0,
                            SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE |
                                SWP_NOOWNERZORDER | SWP_SHOWWINDOW) != 0;
    }

    if (safe && !shown)
    {
        safe = SetWindowPos(surface, NULL, 0, 0, 0, 0,
                            SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE |
                                SWP_NOOWNERZORDER | SWP_SHOWWINDOW) != 0;
    }

    return safe;
}

void desktop_hide(const Desktop *desktop, HWND window)
{
    if (desktop->host)
    {
        ShowWindow(desktop->host, SW_HIDE);
    }
    ShowWindow(window, SW_HIDE);
}

void desktop_detach(Desktop *desktop, HWND window)
{
    if (!desktop->attached)
    {
        return;
    }

    desktop_hide(desktop, window);
    SetParent(window, NULL);
    SetWindowLongPtrW(window, GWL_STYLE, WS_OVERLAPPEDWINDOW);
    SetWindowLongPtrW(window, GWL_EXSTYLE, WS_EX_APPWINDOW);
    if (desktop->host)
    {
        DestroyWindow(desktop->host);
    }

    desktop->attached = false;
    desktop->worker = NULL;
    desktop->parent = NULL;
    desktop->host = NULL;
    desktop->raised = false;
}

typedef struct
{
    HWND wallpaper_window;
    RECT monitor;
    HRGN remaining;
    bool overlapped;
} VisibilityQuery;

static BOOL CALLBACK subtract_window(HWND window, LPARAM data)
{
    VisibilityQuery *query = (VisibilityQuery *)data;
    if (window == query->wallpaper_window || !IsWindowVisible(window) || IsIconic(window))
    {
        return TRUE;
    }

    WCHAR class_name[128];
    GetClassNameW(window, class_name, 128);
    // Shell windows and our own controller do not cover the wallpaper.
    if (!wcscmp(class_name, L"Progman") || !wcscmp(class_name, L"WorkerW") ||
        !wcscmp(class_name, L"Shell_TrayWnd") || !wcscmp(class_name, L"Shell_SecondaryTrayWnd") ||
        !wcscmp(class_name, L"DesktopWallpaperController"))
    {
        return TRUE;
    }

    LONG_PTR extended_style = GetWindowLongPtrW(window, GWL_EXSTYLE);
    if (extended_style & WS_EX_TRANSPARENT)
    {
        return TRUE;
    }

    DWORD cloaked = 0;
    if (SUCCEEDED(DwmGetWindowAttribute(window, DWMWA_CLOAKED, &cloaked, sizeof cloaked)) &&
        cloaked)
    {
        return TRUE;
    }

    RECT window_bounds;
    RECT intersection;
    if (FAILED(DwmGetWindowAttribute(window, DWMWA_EXTENDED_FRAME_BOUNDS, &window_bounds,
                                     sizeof window_bounds)) &&
        !GetWindowRect(window, &window_bounds))
    {
        return TRUE;
    }

    if (!IntersectRect(&intersection, &window_bounds, &query->monitor))
    {
        return TRUE;
    }

    HRGN covered = CreateRectRgnIndirect(&intersection);
    if (!covered)
    {
        return TRUE;
    }

    // Remove the area covered by this window from the visible desktop.
    int result = CombineRgn(query->remaining, query->remaining, covered, RGN_DIFF);
    DeleteObject(covered);
    query->overlapped = true;

    return result != NULLREGION;
}

DesktopVisibility desktop_visibility(const Desktop *desktop, HWND window)
{
    if (!desktop->attached)
    {
        return DESKTOP_VISIBLE;
    }

    if (!IsWindow(desktop->worker))
    {
        return DESKTOP_HIDDEN;
    }

    MONITORINFO monitor_info = { sizeof monitor_info };
    if (!GetMonitorInfoW(MonitorFromRect(&desktop->monitor, MONITOR_DEFAULTTOPRIMARY),
                         &monitor_info))
    {
        return DESKTOP_VISIBLE;
    }

    VisibilityQuery query = { window, monitor_info.rcWork,
                              CreateRectRgnIndirect(&monitor_info.rcWork), false };
    if (!query.remaining)
    {
        return DESKTOP_PARTIAL;
    }

    EnumWindows(subtract_window, (LPARAM)&query);
    RECT result;
    int type = GetRgnBox(query.remaining, &result);
    DeleteObject(query.remaining);
    if (type == NULLREGION)
    {
        return DESKTOP_HIDDEN;
    }

    return query.overlapped ? DESKTOP_PARTIAL : DESKTOP_VISIBLE;
}

bool desktop_idle(int seconds)
{
    if (seconds <= 0)
    {
        return false;
    }

    LASTINPUTINFO info = { sizeof info };
    if (!GetLastInputInfo(&info))
    {
        return false;
    }

    return (DWORD)(GetTickCount() - info.dwTime) >= (DWORD)seconds * 1000u;
}
