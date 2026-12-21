#include "panel.h"
#include "resource.h"
#include <commctrl.h>
#include <uxtheme.h>
#include <dwmapi.h>
#include <wchar.h>
#include <stdlib.h>
#include <commdlg.h>

#define CONTROL_SCENE 2001
#define CONTROL_THEME 2002
#define CONTROL_DENSITY 2003
#define CONTROL_FPS 2004
#define CONTROL_PARTIAL 2005
#define CONTROL_WIND 2010
#define CONTROL_SEASONAL 2020
#define CONTROL_SEASON_LENGTH 2021
#define CONTROL_STARTUP 2022
#define CONTROL_REGEN 2023
#define CONTROL_DONE 2024
#define CONTROL_PREVIEW 2025
#define CONTROL_SEED 2026
#define CONTROL_STATIC 2027
#define CONTROL_PRESETS 2028
#define PRESET_SAVE 2029
#define PRESET_LOAD 2030
#define CONTROL_RENDERER 2031

static const WCHAR *labels[] = { L"Wind strength",
                                 L"Glyph glow",
                                 L"Brightness",
                                 L"Cursor influence" };
static const int fps_values[] = { 30, 60, 120, 180 };
static const int partial_values[] = { 15, 30, 60, 90 };
static const int season_values[] = { 5, 20, 60 };

static HWND make_control(
    Panel *panel,
    const WCHAR *cls,
    const WCHAR *name,
    DWORD style,
    int x,
    int y,
    int w,
    int h,
    int id
)
{
    HWND control = CreateWindowExW(
        0,
        cls,
        name,
        WS_CHILD | WS_VISIBLE | style,
        x,
        y,
        w,
        h,
        panel->window,
        (HMENU)(INT_PTR)id,
        (HINSTANCE)GetWindowLongPtrW(panel->window, GWLP_HINSTANCE),
        NULL
    );
    if (control && panel->font)
    {
        SendMessageW(control, WM_SETFONT, (WPARAM)panel->font, TRUE);
    }
    if (control)
    {
        SetWindowTheme(control, L"DarkMode_Explorer", NULL);
    }
    return control;
}

static HWND label(Panel *panel, const WCHAR *name, int x, int y, int w, int h)
{
    return make_control(panel, L"STATIC", name, SS_LEFT, x, y, w, h, 0);
}

static void paint_combo(HWND window, Panel *panel, HDC dc)
{
    RECT rect;
    GetClientRect(window, &rect);
    FillRect(dc, &rect, panel->surface);
    HBRUSH border = GetFocus() == window ? panel->accent : panel->track;
    FrameRect(dc, &rect, border);
    WCHAR value[128] = { 0 };
    int index = (int)SendMessageW(window, CB_GETCURSEL, 0, 0);
    if (index >= 0)
    {
        SendMessageW(window, CB_GETLBTEXT, index, (LPARAM)value);
    }
    RECT text = rect;
    text.left += 9;
    text.right -= 32;
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(227, 230, 236));
    SelectObject(dc, panel->font);
    DrawTextW(dc, value, -1, &text, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    int x = rect.right - 15, y = (rect.top + rect.bottom) / 2;
    HPEN pen = CreatePen(PS_SOLID, 2, RGB(201, 205, 214));
    HGDIOBJ old = SelectObject(dc, pen);
    MoveToEx(dc, x - 4, y - 2, NULL);
    LineTo(dc, x, y + 2);
    LineTo(dc, x + 5, y - 2);
    SelectObject(dc, old);
    DeleteObject(pen);
}

static LRESULT CALLBACK
combo_proc(HWND window, UINT message, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR data)
{
    Panel *panel = (Panel *)data;
    if (message == WM_PAINT)
    {
        PAINTSTRUCT paint;
        HDC dc = BeginPaint(window, &paint);
        paint_combo(window, panel, dc);
        EndPaint(window, &paint);
        return 0;
    }
    if (message == WM_NCPAINT || message == WM_ERASEBKGND)
    {
        return 0;
    }
    LRESULT result = DefSubclassProc(window, message, wp, lp);
    if (message == CB_SETCURSEL || message == WM_SETFOCUS || message == WM_KILLFOCUS ||
        message == WM_LBUTTONUP || message == WM_KEYUP || message == CB_SHOWDROPDOWN)
    {
        InvalidateRect(window, NULL, FALSE);
    }
    return result;
}

static LRESULT CALLBACK
checkbox_proc(HWND window, UINT message, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR data)
{
    Panel *panel = (Panel *)data;
    if (message == WM_PAINT)
    {
        PAINTSTRUCT paint;
        HDC dc = BeginPaint(window, &paint);
        RECT rect;
        GetClientRect(window, &rect);
        FillRect(dc, &rect, panel->background);
        int middle = (rect.top + rect.bottom) / 2;
        RECT box = { 1, middle - 8, 17, middle + 8 };
        FillRect(dc, &box, panel->surface);
        FrameRect(dc, &box, panel->track);
        if (SendMessageW(window, BM_GETCHECK, 0, 0) == BST_CHECKED)
        {
            FillRect(dc, &box, panel->accent);
            HPEN pen = CreatePen(PS_SOLID, 2, RGB(25, 26, 28));
            HGDIOBJ old = SelectObject(dc, pen);
            MoveToEx(dc, 4, middle, NULL);
            LineTo(dc, 7, middle + 3);
            LineTo(dc, 14, middle - 4);
            SelectObject(dc, old);
            DeleteObject(pen);
        }
        WCHAR text[128];
        GetWindowTextW(window, text, 128);
        rect.left = 25;
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(227, 230, 236));
        SelectObject(dc, panel->font);
        DrawTextW(dc, text, -1, &rect, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        if (GetFocus() == window)
        {
            DrawFocusRect(dc, &rect);
        }
        EndPaint(window, &paint);
        return 0;
    }
    if (message == WM_ERASEBKGND)
    {
        return 1;
    }
    LRESULT result = DefSubclassProc(window, message, wp, lp);
    if (message == BM_SETCHECK || message == WM_LBUTTONUP || message == WM_KEYUP ||
        message == WM_SETFOCUS || message == WM_KILLFOCUS)
    {
        InvalidateRect(window, NULL, FALSE);
    }
    return result;
}

static HWND combo(Panel *panel, int x, int y, int w, int id, const WCHAR **items, int count)
{
    HWND result = make_control(
        panel,
        L"COMBOBOX",
        L"",
        CBS_DROPDOWNLIST | CBS_OWNERDRAWFIXED | CBS_HASSTRINGS | WS_TABSTOP | WS_VSCROLL,
        x,
        y,
        w,
        200,
        id
    );
    for (int i = 0; i < count; i++)
    {
        SendMessageW(result, CB_ADDSTRING, 0, (LPARAM)items[i]);
    }
    SetWindowLongPtrW(result, GWL_STYLE, GetWindowLongPtrW(result, GWL_STYLE) & ~WS_BORDER);
    SetWindowLongPtrW(
        result,
        GWL_EXSTYLE,
        GetWindowLongPtrW(result, GWL_EXSTYLE) & ~(WS_EX_CLIENTEDGE | WS_EX_STATICEDGE)
    );
    SetWindowPos(
        result,
        NULL,
        0,
        0,
        0,
        0,
        SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED
    );
    SetWindowSubclass(result, combo_proc, 1, (DWORD_PTR)panel);
    return result;
}

static void set_percent(Panel *panel, int i, float value)
{
    int percent = (int)(value * 100 + 0.5f);
    SendMessageW(panel->slider[i], TBM_SETPOS, TRUE, percent);
    WCHAR text[24];
    swprintf(text, 24, L"%d%%", percent);
    SetWindowTextW(panel->value[i], text);
}

static int index_of(const int *values, int count, int selected)
{
    for (int i = 0; i < count; i++)
    {
        if (values[i] == selected)
        {
            return i;
        }
    }
    return count;
}

static void select_number(HWND combo, const int *values, int count, int selected, const WCHAR *unit)
{
    int index = index_of(values, count, selected);
    if (SendMessageW(combo, CB_GETCOUNT, 0, 0) > count)
    {
        SendMessageW(combo, CB_DELETESTRING, count, 0);
    }
    if (index == count)
    {
        WCHAR text[50];
        swprintf(text, 50, L"%d %ls (custom)", selected, unit);
        SendMessageW(combo, CB_ADDSTRING, 0, (LPARAM)text);
    }
    SendMessageW(combo, CB_SETCURSEL, index, 0);
}

static void sync_history(Panel *panel)
{
    Settings *s = panel->settings;
    if (panel->history_scene == s->scene && panel->history_seed == s->seed &&
        SendMessageW(panel->seed_combo, CB_GETCOUNT, 0, 0) > 0)
    {
        return;
    }
    SendMessageW(panel->seed_combo, CB_RESETCONTENT, 0, 0);
    size_t count = 0;
    uint32_t *values = settings_seed_history(s, s->scene, &count);
    int selected = -1;
    for (size_t i = count; i > 0; i--)
    {
        uint32_t seed = values[i - 1];
        WCHAR text[32];
        swprintf(text, 32, L"%u", seed);
        int index = (int)SendMessageW(panel->seed_combo, CB_ADDSTRING, 0, (LPARAM)text);
        if (index >= 0)
        {
            SendMessageW(panel->seed_combo, CB_SETITEMDATA, index, (LPARAM)seed);
            if (seed == s->seed)
            {
                selected = index;
            }
        }
    }
    free(values);
    if (selected < 0)
    {
        WCHAR text[32];
        swprintf(text, 32, L"%u", s->seed);
        selected = (int)SendMessageW(panel->seed_combo, CB_ADDSTRING, 0, (LPARAM)text);
        if (selected >= 0)
        {
            SendMessageW(panel->seed_combo, CB_SETITEMDATA, selected, (LPARAM)s->seed);
        }
    }
    SendMessageW(panel->seed_combo, CB_SETCURSEL, selected, 0);
    panel->history_scene = s->scene;
    panel->history_seed = s->seed;
}

static void layout(Panel *panel, int width, int height)
{
    if (!panel->host || !panel->settings)
    {
        return;
    }
    bool forest = panel->settings->scene == SCENE_FOREST;
    bool preview = panel->settings->show_preview;
    int offset = forest ? 0 : -64, lower = forest ? 0 : -144;
    ShowWindow(panel->theme_label, forest ? SW_SHOW : SW_HIDE);
    ShowWindow(panel->theme_combo, forest ? SW_SHOW : SW_HIDE);
    ShowWindow(panel->seasonal, forest ? SW_SHOW : SW_HIDE);
    ShowWindow(panel->cycle_label, forest ? SW_SHOW : SW_HIDE);
    ShowWindow(panel->season_combo, forest ? SW_SHOW : SW_HIDE);
    MoveWindow(panel->density_label, 24, 196 + offset, 326, 20, TRUE);
    MoveWindow(panel->density_combo, 24, 221 + offset, 326, 200, TRUE);
    MoveWindow(panel->fps_label, 24, 260 + offset, 155, 20, TRUE);
    MoveWindow(panel->fps_combo, 24, 285 + offset, 153, 200, TRUE);
    MoveWindow(panel->partial_label, 197, 260 + offset, 153, 20, TRUE);
    MoveWindow(panel->partial_combo, 197, 285 + offset, 153, 200, TRUE);
    for (int i = 0; i < 4; i++)
    {
        int y = 326 + i * 57 + offset;
        MoveWindow(panel->slider_label[i], 24, y, 239, 20, TRUE);
        MoveWindow(panel->value[i], 280, y, 70, 20, TRUE);
        MoveWindow(panel->slider[i], 16, y + 22, 342, 29, TRUE);
    }
    MoveWindow(panel->startup, 24, 637 + lower, 326, 28, TRUE);
    MoveWindow(panel->seed_label, 24, 680 + lower, 145, 22, TRUE);
    MoveWindow(panel->seed_combo, 197, 675 + lower, 153, 210, TRUE);
    MoveWindow(panel->renderer_label, 24, 715 + lower, 145, 22, TRUE);
    MoveWindow(panel->renderer_combo, 197, 710 + lower, 153, 200, TRUE);
    if (preview)
    {
        int x = 382, w = width - x - 28, h = (w * 9) / 16, max_h = height - 128;
        if (h > max_h)
        {
            h = max_h;
            int new_w = h * 16 / 9;
            x += (w - new_w) / 2;
            w = new_w;
        }
        if (w >= 80 && h >= 80)
        {
            MoveWindow(panel->host, x, 68, w, h, TRUE);
            MoveWindow(panel->preview_label, 382, 36, width - 410, 24, TRUE);
            MoveWindow(panel->caption, x, 68 + h + 18, w, 24, TRUE);
        }
    }
    ShowWindow(panel->host, preview ? SW_SHOW : SW_HIDE);
    ShowWindow(panel->preview_label, preview ? SW_SHOW : SW_HIDE);
    ShowWindow(panel->caption, preview ? SW_SHOW : SW_HIDE);
    if (preview)
    {
        MoveWindow(panel->regenerate, 24, height - 58, 153, 34, TRUE);
        MoveWindow(panel->presets_button, 197, height - 58, 153, 34, TRUE);
        MoveWindow(panel->done, width - 132, height - 58, 108, 34, TRUE);
    }
    else
    {
        MoveWindow(panel->regenerate, 24, height - 58, 103, 34, TRUE);
        MoveWindow(panel->presets_button, 136, height - 58, 103, 34, TRUE);
        MoveWindow(panel->done, 248, height - 58, 102, 34, TRUE);
    }
}

static void resize_mode(Panel *panel)
{
    bool forest = panel->settings->scene == SCENE_FOREST;
    int width = panel->settings->show_preview ? 1180 : 380, height = forest ? 810 : 666;
    RECT rect = { 0, 0, width, height };
    AdjustWindowRectEx(&rect, WS_OVERLAPPEDWINDOW, FALSE, WS_EX_APPWINDOW);
    RECT old;
    GetWindowRect(panel->window, &old);
    MONITORINFO info = { sizeof info };
    GetMonitorInfoW(MonitorFromWindow(panel->window, MONITOR_DEFAULTTONEAREST), &info);
    int w = rect.right - rect.left, h = rect.bottom - rect.top;
    int x = old.left, y = old.top;
    if (x + w > info.rcWork.right)
    {
        x = info.rcWork.right - w;
    }
    if (y + h > info.rcWork.bottom)
    {
        y = info.rcWork.bottom - h;
    }
    if (x < info.rcWork.left)
    {
        x = info.rcWork.left;
    }
    if (y < info.rcWork.top)
    {
        y = info.rcWork.top;
    }
    if (IsZoomed(panel->window))
    {
        ShowWindow(panel->window, SW_RESTORE);
    }
    SetWindowPos(panel->window, NULL, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
}

void panel_sync(Panel *panel)
{
    if (!panel->window)
    {
        return;
    }
    Settings *s = panel->settings;
    SendMessageW(panel->scene_combo, CB_SETCURSEL, s->scene, 0);
    SendMessageW(panel->theme_combo, CB_SETCURSEL, s->theme, 0);
    int density = s->cell_width == 7 && s->cell_height == 11    ? 0
                  : s->cell_width == 9 && s->cell_height == 13  ? 1
                  : s->cell_width == 12 && s->cell_height == 18 ? 2
                                                                : 3;
    if (SendMessageW(panel->density_combo, CB_GETCOUNT, 0, 0) > 3)
    {
        SendMessageW(panel->density_combo, CB_DELETESTRING, 3, 0);
    }
    if (density == 3)
    {
        WCHAR text[50];
        swprintf(text, 50, L"%d x %d pixels", s->cell_width, s->cell_height);
        SendMessageW(panel->density_combo, CB_ADDSTRING, 0, (LPARAM)text);
    }
    SendMessageW(panel->density_combo, CB_SETCURSEL, density, 0);
    select_number(panel->fps_combo, fps_values, 4, s->fps, L"FPS");
    select_number(panel->partial_combo, partial_values, 4, s->partial_fps, L"FPS");
    select_number(panel->season_combo, season_values, 3, s->season_minutes, L"minutes");
    SendMessageW(panel->seasonal, BM_SETCHECK, s->seasonal ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(
        panel->startup,
        BM_SETCHECK,
        settings_startup_enabled() ? BST_CHECKED : BST_UNCHECKED,
        0
    );
    SendMessageW(
        panel->preview_toggle,
        BM_SETCHECK,
        s->show_preview ? BST_CHECKED : BST_UNCHECKED,
        0
    );
    SendMessageW(
        panel->static_toggle,
        BM_SETCHECK,
        s->static_mode ? BST_CHECKED : BST_UNCHECKED,
        0
    );
    RendererBackend current = renderer_backend_current();
    WCHAR other[MAX_PATH];
    SendMessageW(panel->renderer_combo, CB_SETCURSEL, current, 0);
    EnableWindow(
        panel->renderer_combo,
        renderer_backend_path(
            current == RENDERER_BACKEND_OPENGL ? RENDERER_BACKEND_D3D11 : RENDERER_BACKEND_OPENGL,
            other
        )
    );
    set_percent(panel, 0, s->wind);
    set_percent(panel, 1, s->glow);
    set_percent(panel, 2, s->brightness);
    set_percent(panel, 3, s->mouse);
    WCHAR name[128];
    swprintf(name, 128, L"%ls  |  Live preview", scene_name(s->scene));
    SetWindowTextW(panel->preview_label, name);
    static const WCHAR *motion[] = { L"Wind strength", L"Spiral motion", L"Wave motion",
                                     L"Rain speed",    L"Cloud drift",   L"Lava and ember flow",
                                     L"Ribbon motion", L"Wind strength" };
    SetWindowTextW(panel->slider_label[0], motion[s->scene]);
    sync_history(panel);
    RECT client;
    GetClientRect(panel->window, &client);
    layout(panel, client.right, client.bottom);
}

static void change_combo(Panel *panel, int id)
{
    Settings *s = panel->settings;
    int choice = 0;
    switch (id)
    {
        case CONTROL_RENDERER:
            choice = (int)SendMessageW(panel->renderer_combo, CB_GETCURSEL, 0, 0);
            if (choice >= 0 && choice < RENDERER_BACKEND_COUNT &&
                (RendererBackend)choice != renderer_backend_current())
            {
                panel->requested_renderer = (RendererBackend)choice;
            }
            return;
        case CONTROL_SCENE:
            choice = (int)SendMessageW(panel->scene_combo, CB_GETCURSEL, 0, 0);
            if (choice >= 0 && choice < SCENE_COUNT)
            {
                settings_select_scene(s, choice);
                panel->rebuild = true;
                resize_mode(panel);
            }
            break;
        case CONTROL_THEME:
            choice = (int)SendMessageW(panel->theme_combo, CB_GETCURSEL, 0, 0);
            if (choice >= 0 && choice <= 2)
            {
                s->theme = choice;
                panel->rebuild = true;
            }
            break;
        case CONTROL_DENSITY:
            choice = (int)SendMessageW(panel->density_combo, CB_GETCURSEL, 0, 0);
            if (choice >= 0 && choice < 3)
            {
                const int widths[] = { 7, 9, 12 }, heights[] = { 11, 13, 18 };
                s->cell_width = widths[choice];
                s->cell_height = heights[choice];
                panel->rebuild = true;
            }
            break;
        case CONTROL_FPS:
            choice = (int)SendMessageW(panel->fps_combo, CB_GETCURSEL, 0, 0);
            if (choice >= 0 && choice < 4)
            {
                s->fps = fps_values[choice];
            }
            break;
        case CONTROL_PARTIAL:
            choice = (int)SendMessageW(panel->partial_combo, CB_GETCURSEL, 0, 0);
            if (choice >= 0 && choice < 4)
            {
                s->partial_fps = partial_values[choice];
            }
            break;
        case CONTROL_SEASON_LENGTH:
            choice = (int)SendMessageW(panel->season_combo, CB_GETCURSEL, 0, 0);
            if (choice >= 0 && choice < 3)
            {
                s->season_minutes = season_values[choice];
            }
            break;
        case CONTROL_SEED:
            choice = (int)SendMessageW(panel->seed_combo, CB_GETCURSEL, 0, 0);
            if (choice >= 0)
            {
                LRESULT seed = SendMessageW(panel->seed_combo, CB_GETITEMDATA, choice, 0);
                if (seed != CB_ERR)
                {
                    settings_select_seed(s, (uint32_t)seed);
                    panel->rebuild = true;
                }
            }
            break;
        default:
            return;
    }
    panel->changed = true;
    panel_sync(panel);
}

static void draw_control(Panel *panel, const DRAWITEMSTRUCT *item)
{
    HDC dc = item->hDC;
    RECT rect = item->rcItem;
    bool selected = (item->itemState & ODS_SELECTED) != 0;
    bool done = item->CtlID == CONTROL_DONE;
    HBRUSH fill = done ? panel->accent : (selected ? panel->track : panel->surface);
    FillRect(dc, &rect, fill);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, done ? RGB(24, 22, 18) : RGB(227, 230, 236));
    SelectObject(dc, panel->font);
    WCHAR text[128] = { 0 };
    if (item->CtlType == ODT_COMBOBOX)
    {
        if (item->itemID == (UINT)-1)
        {
            return;
        }
        SendMessageW(item->hwndItem, CB_GETLBTEXT, item->itemID, (LPARAM)text);
        rect.left += 8;
        rect.right -= 6;
        DrawTextW(dc, text, -1, &rect, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    }
    else if (item->CtlType == ODT_BUTTON)
    {
        GetWindowTextW(item->hwndItem, text, 128);
        DrawTextW(dc, text, -1, &rect, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
    if (item->itemState & ODS_FOCUS)
    {
        RECT focus = item->rcItem;
        InflateRect(&focus, -2, -2);
        DrawFocusRect(dc, &focus);
    }
}

static LRESULT CALLBACK
slider_proc(HWND window, UINT message, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR data)
{
    Panel *panel = (Panel *)data;
    if (message == WM_PAINT)
    {
        PAINTSTRUCT paint;
        HDC dc = BeginPaint(window, &paint);
        RECT rect, channel, thumb;
        GetClientRect(window, &rect);
        FillRect(dc, &rect, panel->background);
        SendMessageW(window, TBM_GETCHANNELRECT, 0, (LPARAM)&channel);
        SendMessageW(window, TBM_GETTHUMBRECT, 0, (LPARAM)&thumb);
        int center = (thumb.top + thumb.bottom) / 2;
        RECT rail = { channel.left, center - 2, channel.right, center + 2 };
        FillRect(dc, &rail, panel->track);
        int position = (thumb.left + thumb.right) / 2;
        if (position < rail.left)
        {
            position = rail.left;
        }
        if (position > rail.right)
        {
            position = rail.right;
        }
        rail.right = position;
        FillRect(dc, &rail, panel->accent);
        RECT knob = { position - 4, center - 9, position + 4, center + 9 };
        FillRect(dc, &knob, panel->accent);
        if (GetFocus() == window)
        {
            RECT focus = rect;
            InflateRect(&focus, -1, -1);
            FrameRect(dc, &focus, panel->track);
        }
        EndPaint(window, &paint);
        return 0;
    }
    if (message == WM_ERASEBKGND)
    {
        return 1;
    }
    LRESULT result = DefSubclassProc(window, message, wp, lp);
    if (message == WM_SETFOCUS || message == WM_KILLFOCUS || message == WM_LBUTTONDOWN ||
        message == WM_LBUTTONUP || message == WM_KEYDOWN || message == WM_KEYUP ||
        message == TBM_SETPOS || (message == WM_MOUSEMOVE && (wp & MK_LBUTTON)))
    {
        InvalidateRect(window, NULL, FALSE);
    }
    return result;
}

static void preset_dialog(Panel *panel, bool save)
{
    WCHAR folder[MAX_PATH] = { 0 }, file[MAX_PATH] = { 0 };
    settings_presets_dir(folder);
    if (save)
    {
        swprintf(file, MAX_PATH, L"%ls.ini", scene_name(panel->settings->scene));
    }
    OPENFILENAMEW dialog = { 0 };
    dialog.lStructSize = sizeof dialog;
    dialog.hwndOwner = panel->window;
    dialog.lpstrFilter = L"AsciiWisp preset (*.ini)\0*.ini\0\0";
    dialog.lpstrFile = file;
    dialog.nMaxFile = MAX_PATH;
    dialog.lpstrInitialDir = folder;
    dialog.lpstrDefExt = L"ini";
    dialog.lpstrTitle = save ? L"Save preset" : L"Load preset";
    dialog.Flags =
        OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST | (save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
    if (save)
    {
        if (GetSaveFileNameW(&dialog) && !settings_save_preset(panel->settings, file))
        {
            MessageBoxW(
                panel->window,
                L"Could not save this preset. Check the file path and permissions.",
                L"AsciiWisp",
                MB_ICONWARNING
            );
        }
    }
    else if (GetOpenFileNameW(&dialog))
    {
        if (settings_load_preset(panel->settings, file))
        {
            panel->changed = true;
            panel->rebuild = true;
            panel->history_scene = -1;
            resize_mode(panel);
            panel_sync(panel);
        }
        else
        {
            MessageBoxW(
                panel->window,
                L"This file does not contain a valid AsciiWisp preset.",
                L"AsciiWisp",
                MB_ICONWARNING
            );
        }
    }
}

static void open_presets(Panel *panel)
{
    HMENU menu = CreatePopupMenu();
    if (!menu)
    {
        return;
    }
    AppendMenuW(menu, MF_STRING, PRESET_SAVE, L"Save preset...");
    AppendMenuW(menu, MF_STRING, PRESET_LOAD, L"Load preset...");
    RECT rect;
    GetWindowRect(panel->presets_button, &rect);
    UINT chosen = TrackPopupMenu(
        menu,
        TPM_RETURNCMD | TPM_LEFTALIGN | TPM_BOTTOMALIGN,
        rect.left,
        rect.top,
        0,
        panel->window,
        NULL
    );
    DestroyMenu(menu);
    if (chosen == PRESET_SAVE)
    {
        preset_dialog(panel, true);
    }
    else if (chosen == PRESET_LOAD)
    {
        preset_dialog(panel, false);
    }
}

static LRESULT CALLBACK panel_proc(HWND hwnd, UINT message, WPARAM wp, LPARAM lp)
{
    Panel *panel = (Panel *)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    if (message == WM_NCCREATE)
    {
        const CREATESTRUCTW *create = (const CREATESTRUCTW *)lp;
        panel = (Panel *)create->lpCreateParams;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)panel);
        return DefWindowProcW(hwnd, message, wp, lp);
    }
    if (!panel)
    {
        return DefWindowProcW(hwnd, message, wp, lp);
    }
    switch (message)
    {
        case WM_GETMINMAXINFO:
        {
            MINMAXINFO *mi = (MINMAXINFO *)lp;
            mi->ptMinTrackSize.x = panel->settings->show_preview ? 990 : 394;
            mi->ptMinTrackSize.y = panel->settings->scene == SCENE_FOREST ? 840 : 690;
            return 0;
        }
        case WM_SIZE:
            layout(panel, LOWORD(lp), HIWORD(lp));
            return 0;
        case WM_ERASEBKGND:
        {
            RECT rect;
            GetClientRect(hwnd, &rect);
            FillRect((HDC)wp, &rect, panel->background);
            return 1;
        }
        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLORBTN:
        {
            HDC dc = (HDC)wp;
            SetTextColor(dc, RGB(222, 226, 233));
            SetBkColor(dc, RGB(21, 24, 30));
            return (LRESULT)panel->background;
        }
        case WM_CTLCOLOREDIT:
        case WM_CTLCOLORLISTBOX:
        {
            HDC dc = (HDC)wp;
            SetTextColor(dc, RGB(227, 230, 236));
            SetBkColor(dc, RGB(34, 39, 47));
            return (LRESULT)panel->surface;
        }
        case WM_MEASUREITEM:
        {
            MEASUREITEMSTRUCT *item = (MEASUREITEMSTRUCT *)lp;
            if (item->CtlType == ODT_COMBOBOX)
            {
                item->itemHeight = 23;
                return TRUE;
            }
            break;
        }
        case WM_DRAWITEM:
            draw_control(panel, (const DRAWITEMSTRUCT *)lp);
            return TRUE;
        case WM_HSCROLL:
        {
            int id = GetDlgCtrlID((HWND)lp), i = id - CONTROL_WIND;
            if (i >= 0 && i < 4)
            {
                float value = (float)SendMessageW(panel->slider[i], TBM_GETPOS, 0, 0) / 100;
                if (i == 0)
                {
                    panel->settings->wind = value;
                }
                else if (i == 1)
                {
                    panel->settings->glow = value;
                }
                else if (i == 2)
                {
                    panel->settings->brightness = value;
                }
                else
                {
                    panel->settings->mouse = value;
                }
                set_percent(panel, i, value);
                panel->changed = true;
            }
            return 0;
        }
        case WM_COMMAND:
        {
            int id = LOWORD(wp), notification = HIWORD(wp);
            if (notification == CBN_SELCHANGE)
            {
                change_combo(panel, id);
                return 0;
            }
            if (notification == BN_CLICKED)
            {
                switch (id)
                {
                    case CONTROL_SEASONAL:
                        panel->settings->seasonal =
                            SendMessageW(panel->seasonal, BM_GETCHECK, 0, 0) == BST_CHECKED;
                        panel->changed = true;
                        return 0;
                    case CONTROL_STARTUP:
                    {
                        bool enabled =
                            SendMessageW(panel->startup, BM_GETCHECK, 0, 0) == BST_CHECKED;
                        if (!settings_set_startup(enabled))
                        {
                            MessageBoxW(
                                hwnd,
                                L"Unable to change startup setting.",
                                L"AsciiWisp",
                                MB_ICONWARNING
                            );
                        }
                        panel_sync(panel);
                        return 0;
                    }
                    case CONTROL_REGEN:
                        settings_regenerate(panel->settings);
                        panel->changed = true;
                        panel->rebuild = true;
                        panel_sync(panel);
                        return 0;
                    case CONTROL_STATIC:
                        panel->settings->static_mode =
                            SendMessageW(panel->static_toggle, BM_GETCHECK, 0, 0) == BST_CHECKED;
                        panel->changed = true;
                        return 0;
                    case CONTROL_PRESETS:
                        open_presets(panel);
                        return 0;
                    case CONTROL_PREVIEW:
                        panel->settings->show_preview =
                            SendMessageW(panel->preview_toggle, BM_GETCHECK, 0, 0) == BST_CHECKED;
                        panel->changed = true;
                        resize_mode(panel);
                        panel_sync(panel);
                        return 0;
                    case CONTROL_DONE:
                        ShowWindow(hwnd, SW_HIDE);
                        panel->close_requested = true;
                        return 0;
                }
            }
            break;
        }
        case WM_CLOSE:
            ShowWindow(hwnd, SW_HIDE);
            panel->close_requested = true;
            return 0;
    }
    return DefWindowProcW(hwnd, message, wp, lp);
}

bool panel_open(Panel *panel, Settings *settings, HINSTANCE instance)
{
    if (panel->window)
    {
        ShowWindow(panel->window, SW_SHOW);
        SetForegroundWindow(panel->window);
        return true;
    }
    ZeroMemory(panel, sizeof *panel);
    panel->settings = settings;
    panel->history_scene = -1;
    panel->requested_renderer = RENDERER_BACKEND_NONE;
    INITCOMMONCONTROLSEX init = { sizeof init, ICC_BAR_CLASSES | ICC_STANDARD_CLASSES };
    InitCommonControlsEx(&init);
    panel->background = CreateSolidBrush(RGB(21, 24, 30));
    panel->surface = CreateSolidBrush(RGB(34, 39, 47));
    panel->accent = CreateSolidBrush(RGB(231, 182, 88));
    panel->track = CreateSolidBrush(RGB(62, 68, 79));
    panel->font = CreateFontW(
        -17,
        0,
        0,
        0,
        FW_NORMAL,
        FALSE,
        FALSE,
        FALSE,
        DEFAULT_CHARSET,
        0,
        0,
        CLEARTYPE_QUALITY,
        DEFAULT_PITCH,
        L"Segoe UI"
    );
    panel->title_font = CreateFontW(
        -25,
        0,
        0,
        0,
        FW_SEMIBOLD,
        FALSE,
        FALSE,
        FALSE,
        DEFAULT_CHARSET,
        0,
        0,
        CLEARTYPE_QUALITY,
        DEFAULT_PITCH,
        L"Segoe UI"
    );
    WNDCLASSEXW cls = { 0 };
    cls.cbSize = sizeof cls;
    cls.lpfnWndProc = panel_proc;
    cls.hInstance = instance;
    cls.lpszClassName = L"AsciiWallpaperSettings";
    cls.hCursor = LoadCursorW(NULL, IDC_ARROW);
    cls.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(IDI_ASCII_TREE));
    cls.hIconSm = cls.hIcon;
    cls.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    if (!RegisterClassExW(&cls) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
    {
        panel_close(panel);
        return false;
    }
    RECT rect = { 0,
                  0,
                  settings->show_preview ? 1180 : 380,
                  settings->scene == SCENE_FOREST ? 810 : 666 };
    AdjustWindowRectEx(&rect, WS_OVERLAPPEDWINDOW, FALSE, WS_EX_APPWINDOW);
    panel->window = CreateWindowExW(
        WS_EX_APPWINDOW,
        L"AsciiWallpaperSettings",
        L"AsciiWisp | Settings",
        WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
        CW_USEDEFAULT,
        CW_USEDEFAULT,
        rect.right - rect.left,
        rect.bottom - rect.top,
        NULL,
        NULL,
        instance,
        panel
    );
    if (!panel->window)
    {
        panel_close(panel);
        return false;
    }
    BOOL dark = TRUE;
    DwmSetWindowAttribute(panel->window, 20, &dark, sizeof dark);
    HWND heading = label(panel, L"Appearance", 24, 24, 171, 32);
    SendMessageW(heading, WM_SETFONT, (WPARAM)panel->title_font, TRUE);
    panel->preview_toggle = make_control(
        panel,
        L"BUTTON",
        L"Live preview",
        BS_AUTOCHECKBOX | WS_TABSTOP,
        202,
        10,
        148,
        24,
        CONTROL_PREVIEW
    );
    SetWindowSubclass(panel->preview_toggle, checkbox_proc, 2, (DWORD_PTR)panel);
    panel->static_toggle = make_control(
        panel,
        L"BUTTON",
        L"Static mode",
        BS_AUTOCHECKBOX | WS_TABSTOP,
        202,
        36,
        148,
        24,
        CONTROL_STATIC
    );
    SetWindowSubclass(panel->static_toggle, checkbox_proc, 2, (DWORD_PTR)panel);
    panel->preview_label = label(panel, L"Live preview", 382, 36, 744, 24);
    const WCHAR *scenes[SCENE_COUNT];
    for (int i = 0; i < SCENE_COUNT; i++)
    {
        scenes[i] = scene_name(i);
    }
    const WCHAR *themes[] = { L"Autumn gold", L"Emerald", L"Moonlight" };
    const WCHAR *density[] = { L"Fine characters", L"Normal characters", L"Large characters" };
    const WCHAR *renderers[] = { L"OpenGL 3.3", L"Direct3D 11" };
    const WCHAR *fps[] = { L"30 FPS", L"60 FPS", L"120 FPS", L"180 FPS" };
    const WCHAR *partial[] = { L"15 FPS", L"30 FPS", L"60 FPS", L"90 FPS" };
    const WCHAR *season[] = { L"5 minutes", L"20 minutes", L"60 minutes" };
    label(panel, L"Scene", 24, 68, 326, 20);
    panel->scene_combo = combo(panel, 24, 93, 326, CONTROL_SCENE, scenes, SCENE_COUNT);
    panel->theme_label = label(panel, L"Forest palette", 24, 132, 326, 20);
    panel->theme_combo = combo(panel, 24, 157, 326, CONTROL_THEME, themes, 3);
    panel->density_label = label(panel, L"Character density", 24, 196, 326, 20);
    panel->density_combo = combo(panel, 24, 221, 326, CONTROL_DENSITY, density, 3);
    panel->fps_label = label(panel, L"Visible FPS", 24, 260, 155, 20);
    panel->fps_combo = combo(panel, 24, 285, 153, CONTROL_FPS, fps, 4);
    panel->partial_label = label(panel, L"Partial FPS", 197, 260, 153, 20);
    panel->partial_combo = combo(panel, 197, 285, 153, CONTROL_PARTIAL, partial, 4);
    for (int i = 0; i < 4; i++)
    {
        int y = 326 + i * 57;
        panel->slider_label[i] = label(panel, labels[i], 24, y, 239, 20);
        panel->value[i] = make_control(panel, L"STATIC", L"100%", SS_RIGHT, 280, y, 70, 20, 0);
        panel->slider[i] = make_control(
            panel,
            TRACKBAR_CLASSW,
            L"",
            TBS_HORZ | TBS_NOTICKS | WS_TABSTOP,
            16,
            y + 22,
            342,
            29,
            CONTROL_WIND + i
        );
        int low = i == 2 ? 20 : 0, high = i == 0 ? 250 : i == 2 ? 180 : 200;
        SendMessageW(panel->slider[i], TBM_SETRANGE, TRUE, MAKELPARAM(low, high));
        SendMessageW(panel->slider[i], TBM_SETLINESIZE, 0, 5);
        SetWindowSubclass(panel->slider[i], slider_proc, 3, (DWORD_PTR)panel);
    }
    panel->seasonal = make_control(
        panel,
        L"BUTTON",
        L"Seasonal color cycle",
        BS_AUTOCHECKBOX | WS_TABSTOP,
        24,
        558,
        326,
        28,
        CONTROL_SEASONAL
    );
    SetWindowSubclass(panel->seasonal, checkbox_proc, 2, (DWORD_PTR)panel);
    panel->cycle_label = label(panel, L"Cycle length", 24, 597, 145, 22);
    panel->season_combo = combo(panel, 197, 593, 153, CONTROL_SEASON_LENGTH, season, 3);
    panel->startup = make_control(
        panel,
        L"BUTTON",
        L"Launch when Windows starts",
        BS_AUTOCHECKBOX | WS_TABSTOP,
        24,
        637,
        326,
        28,
        CONTROL_STARTUP
    );
    SetWindowSubclass(panel->startup, checkbox_proc, 2, (DWORD_PTR)panel);
    panel->seed_label = label(panel, L"Saved seeds", 24, 680, 145, 24);
    panel->seed_combo = combo(panel, 197, 675, 153, CONTROL_SEED, NULL, 0);
    panel->renderer_label = label(panel, L"Renderer", 24, 715, 145, 22);
    panel->renderer_combo =
        combo(panel, 197, 710, 153, CONTROL_RENDERER, renderers, RENDERER_BACKEND_COUNT);
    panel->host = make_control(
        panel,
        L"STATIC",
        L"",
        SS_BLACKRECT | WS_CLIPCHILDREN | WS_CLIPSIBLINGS,
        382,
        68,
        744,
        420,
        0
    );
    panel->caption =
        label(panel, L"Changes apply live and are saved automatically.", 382, 578, 650, 24);
    panel->regenerate = make_control(
        panel,
        L"BUTTON",
        L"Regenerate",
        BS_OWNERDRAW | WS_TABSTOP,
        24,
        652,
        103,
        34,
        CONTROL_REGEN
    );
    panel->presets_button = make_control(
        panel,
        L"BUTTON",
        L"Presets...",
        BS_OWNERDRAW | WS_TABSTOP,
        136,
        652,
        103,
        34,
        CONTROL_PRESETS
    );
    panel->done = make_control(
        panel,
        L"BUTTON",
        L"Done",
        BS_OWNERDRAW | WS_TABSTOP,
        964,
        652,
        108,
        34,
        CONTROL_DONE
    );
    RECT client;
    GetClientRect(panel->window, &client);
    layout(panel, client.right, client.bottom);
    panel_sync(panel);
    ShowWindow(panel->window, SW_SHOW);
    UpdateWindow(panel->window);
    return true;
}

void panel_close(Panel *panel)
{
    if (panel->window)
    {
        DestroyWindow(panel->window);
    }
    if (panel->title_font)
    {
        DeleteObject(panel->title_font);
    }
    if (panel->font)
    {
        DeleteObject(panel->font);
    }
    if (panel->background)
    {
        DeleteObject(panel->background);
    }
    if (panel->surface)
    {
        DeleteObject(panel->surface);
    }
    if (panel->accent)
    {
        DeleteObject(panel->accent);
    }
    if (panel->track)
    {
        DeleteObject(panel->track);
    }
    ZeroMemory(panel, sizeof *panel);
}
