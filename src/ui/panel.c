#include "panel.h"
#include "gallery.h"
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
#define CONTROL_LIBRARY 2032
#define CONTROL_APPEARANCE 2033
#define CONTROL_ADVANCED 2034
#define CONTROL_BACK 2035
#define TAB_TIMER 2

static const WCHAR *labels[] = { L"Wind strength", L"Glyph glow", L"Brightness",
                                 L"Cursor influence" };
static const int partial_values[] = { 15, 30, 60, 90 };
static const int season_values[] = { 5, 20, 60 };

bool motion_enabled(void)
{
    BOOL enabled = TRUE;
    SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &enabled, 0);
    return enabled != FALSE;
}

static void panel_motion(Panel *panel)
{
    panel->tab_start = motion_enabled() ? GetTickCount64() : 0;
    if (panel->tab_start)
    {
        SetTimer(panel->window, TAB_TIMER, 16, NULL);
    }
    InvalidateRect(panel->appearance_tab, NULL, FALSE);
    InvalidateRect(panel->advanced_tab, NULL, FALSE);
}

static LRESULT CALLBACK keyboard_proc(HWND window, UINT message, WPARAM wp, LPARAM lp,
                                      UINT_PTR id, DWORD_PTR data)
{
    Panel *panel = (Panel *)data;
    if (message == WM_KEYDOWN && wp == VK_ESCAPE &&
        !SendMessageW(window, CB_GETDROPPEDSTATE, 0, 0))
    {
        panel_browse(panel, true);
        return 0;
    }
    if (message == WM_MOUSEMOVE && (GetWindowLongPtrW(window, GWL_STYLE) & BS_TYPEMASK) == BS_OWNERDRAW)
    {
        if (panel->hovered_button != window)
        {
            TRACKMOUSEEVENT tracking = { sizeof tracking, TME_LEAVE, window, 0 };
            TrackMouseEvent(&tracking);
            panel->hovered_button = window;
            InvalidateRect(window, NULL, FALSE);
        }
    }
    if (message == WM_MOUSELEAVE && panel->hovered_button == window)
    {
        panel->hovered_button = NULL;
        InvalidateRect(window, NULL, FALSE);
    }
    if (message == WM_KEYDOWN && wp == VK_TAB)
    {
        WCHAR class_name[24];
        GetClassNameW(window, class_name, ARRAYSIZE(class_name));
        if (!_wcsicmp(class_name, L"ComboBox") && SendMessageW(window, CB_GETDROPPEDSTATE, 0, 0))
        {
            SendMessageW(window, CB_SHOWDROPDOWN, FALSE, 0);
        }
        bool reverse = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
        HWND next = GetNextDlgTabItem(panel->window, window, reverse);
        if (next)
        {
            SetFocus(next);
        }
        return 0;
    }
    if (message == WM_NCDESTROY)
    {
        RemoveWindowSubclass(window, keyboard_proc, id);
    }
    return DefSubclassProc(window, message, wp, lp);
}

static HWND make_control(Panel *panel, const WCHAR *cls, const WCHAR *name, DWORD style, int x,
                         int y, int w, int h, int id)
{
    HWND control = CreateWindowExW(
        0, cls, name, WS_CHILD | WS_VISIBLE | style, x, y, w, h, panel->window, (HMENU)(INT_PTR)id,
        (HINSTANCE)GetWindowLongPtrW(panel->window, GWLP_HINSTANCE), NULL);
    if (control && panel->font)
    {
        SendMessageW(control, WM_SETFONT, (WPARAM)panel->font, TRUE);
    }
    if (control)
    {
        SetWindowTheme(control, L"DarkMode_Explorer", NULL);
        if (style & WS_TABSTOP)
        {
            SetWindowSubclass(control, keyboard_proc, 4, (DWORD_PTR)panel);
        }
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
    bool open = SendMessageW(window, CB_GETDROPPEDSTATE, 0, 0) != 0;
    HBRUSH border = open || GetFocus() == window ? panel->accent : panel->track;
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
    int direction = open ? -1 : 1;
    MoveToEx(dc, x - 4, y - 2 * direction, NULL);
    LineTo(dc, x, y + 2 * direction);
    LineTo(dc, x + 5, y - 2 * direction);
    SelectObject(dc, old);
    DeleteObject(pen);
}

static LRESULT CALLBACK combo_proc(HWND window, UINT message, WPARAM wp, LPARAM lp, UINT_PTR id,
                                   DWORD_PTR data)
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

static LRESULT CALLBACK checkbox_proc(HWND window, UINT message, WPARAM wp, LPARAM lp, UINT_PTR id,
                                      DWORD_PTR data)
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
            FrameRect(dc, &rect, panel->accent);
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
    HWND result = make_control(panel, L"COMBOBOX", L"",
                               CBS_DROPDOWNLIST | CBS_OWNERDRAWFIXED | CBS_HASSTRINGS | WS_TABSTOP |
                                   WS_VSCROLL,
                               x, y, w, 200, id);
    for (int i = 0; i < count; i++)
    {
        SendMessageW(result, CB_ADDSTRING, 0, (LPARAM)items[i]);
    }
    SetWindowLongPtrW(result, GWL_STYLE, GetWindowLongPtrW(result, GWL_STYLE) & ~WS_BORDER);
    SetWindowLongPtrW(result, GWL_EXSTYLE,
                      GetWindowLongPtrW(result, GWL_EXSTYLE) &
                          ~(WS_EX_CLIENTEDGE | WS_EX_STATICEDGE));
    SetWindowPos(result, NULL, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    SendMessageW(result, CB_SETITEMHEIGHT, (WPARAM)-1, 24);
    COMBOBOXINFO info = { sizeof info };
    if (GetComboBoxInfo(result, &info))
    {
        SetWindowTheme(info.hwndList, L"DarkMode_Explorer", NULL);
    }
    SetWindowSubclass(result, combo_proc, 1, (DWORD_PTR)panel);
    return result;
}

void style_checkbox(Panel *panel, HWND window)
{
    SetWindowSubclass(window, checkbox_proc, 2, (DWORD_PTR)panel);
}

static HWND checkbox(Panel *panel, const WCHAR *text, int x, int y, int width, int height, int id)
{
    HWND window =
        make_control(panel, L"BUTTON", text, BS_AUTOCHECKBOX | WS_TABSTOP, x, y, width, height, id);
    style_checkbox(panel, window);
    return window;
}

static HWND button(Panel *panel, const WCHAR *text, int x, int y, int width, int height, int id)
{
    return make_control(panel, L"BUTTON", text, BS_OWNERDRAW | WS_TABSTOP, x, y, width, height, id);
}

static void set_checked(HWND window, bool checked)
{
    SendMessageW(window, BM_SETCHECK, checked ? BST_CHECKED : BST_UNCHECKED, 0);
}

static HWND number_combo(Panel *panel, int x, int y, int width, int id, const int *values,
                         int count, const WCHAR *unit)
{
    HWND window = combo(panel, x, y, width, id, NULL, 0);
    for (int i = 0; i < count; i++)
    {
        WCHAR label[50];
        swprintf(label, ARRAYSIZE(label), L"%d %ls", values[i], unit);
        SendMessageW(window, CB_ADDSTRING, 0, (LPARAM)label);
    }
    return window;
}

static void apply_number_choice(int choice, const int *values, int count, int *setting)
{
    if (choice >= 0 && choice < count)
    {
        *setting = values[choice];
    }
}

static float *slider_setting(Settings *settings, int index)
{
    float *values[] = { &settings->wind, &settings->glow, &settings->brightness, &settings->mouse };
    return values[index];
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

static int add_seed(HWND combo, uint32_t seed)
{
    WCHAR text[32];
    swprintf(text, ARRAYSIZE(text), L"%u", seed);
    int index = (int)SendMessageW(combo, CB_ADDSTRING, 0, (LPARAM)text);
    if (index >= 0)
    {
        SendMessageW(combo, CB_SETITEMDATA, index, (LPARAM)seed);
    }
    return index;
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
        int index = add_seed(panel->seed_combo, seed);
        if (index >= 0 && seed == s->seed)
        {
            selected = index;
        }
    }
    free(values);
    if (selected < 0)
    {
        selected = add_seed(panel->seed_combo, s->seed);
    }
    SendMessageW(panel->seed_combo, CB_SETCURSEL, selected, 0);
    panel->history_scene = s->scene;
    panel->history_seed = s->seed;
}

enum
{
    PANEL_MARGIN = 24,
    PANEL_GAP = 20,
    COMPACT_WIDTH = 380,
    PREVIEW_WIDTH = 1180,
    FOREST_HEIGHT = 600,
    OTHER_HEIGHT = 532,
    MIN_FOREST_HEIGHT = 540,
    MIN_OTHER_HEIGHT = 470,
    MIN_PREVIEW_WIDTH = 960,
    GALLERY_WIDTH = 886,
    GALLERY_HEIGHT = 726,
    MIN_GALLERY_WIDTH = 630,
    MIN_GALLERY_HEIGHT = 410
};

static int min_int(int a, int b)
{
    return a < b ? a : b;
}

static int max_int(int a, int b)
{
    return a > b ? a : b;
}

static RECT window_bounds(int width, int height)
{
    RECT rect = { 0, 0, width, height };
    AdjustWindowRectEx(&rect, WS_OVERLAPPEDWINDOW, FALSE, WS_EX_APPWINDOW);
    return rect;
}

static void place_dropdown(HWND combo, int x, int y, int width)
{
    int count = (int)SendMessageW(combo, CB_GETCOUNT, 0, 0);
    int row = (int)SendMessageW(combo, CB_GETITEMHEIGHT, 0, 0);
    int visible = min_int(12, max_int(1, count));
    RECT field;
    GetWindowRect(combo, &field);
    int height = field.bottom - field.top;
    // Windows chooses the side with room for the list when the field is near a screen edge.
    MoveWindow(combo, x, y, width, height + row * visible + 4, TRUE);
    SendMessageW(combo, CB_SETDROPPEDWIDTH, width, 0);
}

static void move_combo(HWND label, HWND combo, int x, int y, int width)
{
    MoveWindow(label, x, y, width, 24, TRUE);
    place_dropdown(combo, x, y + 24, width);
}

static void move_inline_combo(HWND label, HWND combo, int x, int y, int width)
{
    int half = (width - PANEL_GAP) / 2;
    MoveWindow(label, x, y + 3, half, 25, TRUE);
    place_dropdown(combo, x + half + PANEL_GAP, y, width - half - PANEL_GAP);
}

static int panel_layout_id(int scene)
{
    if (scene == SCENE_FOREST || scene == SCENE_DESIGN)
    {
        return scene;
    }
    return SCENE_GALAXY;
}

static int minimum_height(int layout_id)
{
    if (layout_id == SCENE_DESIGN)
    {
        return 330;
    }
    return layout_id == SCENE_FOREST ? MIN_FOREST_HEIGHT : MIN_OTHER_HEIGHT;
}

static const WCHAR *height_key(int layout_id)
{
    if (layout_id == SCENE_DESIGN)
    {
        return L"design_height";
    }
    return layout_id == SCENE_FOREST ? L"forest_height" : L"panel_height";
}

static void show_controls(const HWND *controls, size_t count, bool visible)
{
    for (size_t i = 0; i < count; i++)
    {
        ShowWindow(controls[i], visible ? SW_SHOW : SW_HIDE);
    }
}

static void move_slider(Panel *panel, int i, int x, int y, int width)
{
    MoveWindow(panel->slider_label[i], x, y, width - 80, 24, TRUE);
    MoveWindow(panel->value[i], x + width - 70, y, 70, 24, TRUE);
    MoveWindow(panel->slider[i], x - 8, y + 24, width + 16, 27, TRUE);
}

static void layout(Panel *panel, int width, int height)
{
    if (!panel->done || !panel->settings || width <= 0 || height <= 0)
    {
        return;
    }
    if (panel->browsing)
    {
        if (panel->gallery)
        {
            MoveWindow(panel->gallery, 0, 0, width, height, TRUE);
        }
        return;
    }
    bool forest = panel->settings->scene == SCENE_FOREST;
    bool preview = panel->settings->show_preview;
    int form_width = width - 2 * PANEL_MARGIN;
    if (preview)
    {
        form_width = min_int(420, 326 + max_int(0, width - MIN_PREVIEW_WIDTH) / 6);
    }
    else
    {
        form_width = min_int(720, form_width);
    }
    int x = preview ? PANEL_MARGIN : (width - form_width) / 2;
    int right = x + form_width;
    int half = (form_width - PANEL_GAP) / 2;
    int second = x + half + PANEL_GAP;
    bool custom = panel->settings->scene == SCENE_DESIGN;
    bool advanced = panel->advanced;
    bool animated = !custom;
    HWND basic[] = { panel->scene_label, panel->scene_combo, panel->library,
                     panel->preview_toggle, panel->static_toggle, panel->startup };
    HWND details[] = { panel->density_label, panel->density_combo, panel->fps_label,
                       panel->fps_combo, panel->partial_label, panel->partial_combo,
                       panel->seed_label, panel->seed_combo };
    HWND palette[] = { panel->theme_label, panel->theme_combo };
    HWND season[] = { panel->seasonal, panel->cycle_label, panel->season_combo };
    HWND renderer[] = { panel->renderer_label, panel->renderer_combo };
    show_controls(basic, ARRAYSIZE(basic), !advanced);
    show_controls(details, ARRAYSIZE(details), advanced && animated);
    show_controls(palette, ARRAYSIZE(palette), forest && !advanced);
    show_controls(season, ARRAYSIZE(season), forest && advanced);
    show_controls(renderer, ARRAYSIZE(renderer), advanced);
    ShowWindow(panel->design_label, custom && !advanced ? SW_SHOW : SW_HIDE);
    ShowWindow(panel->regenerate, animated ? SW_SHOW : SW_HIDE);
    for (int i = 0; i < 4; i++)
    {
        bool motion_control = i == 0 || i == 3;
        bool visible = animated && (advanced == motion_control);
        HWND slider[] = { panel->slider_label[i], panel->value[i], panel->slider[i] };
        show_controls(slider, ARRAYSIZE(slider), visible);
    }

    int tab_width = (form_width - 92) / 2;
    MoveWindow(panel->back, x, 18, 74, 38, TRUE);
    MoveWindow(panel->appearance_tab, x + 83, 18, tab_width, 38, TRUE);
    MoveWindow(panel->advanced_tab, right - tab_width, 18, tab_width, 38, TRUE);
    int y = 76;
    int footer_y = height - 58;
    if (advanced)
    {
        if (animated)
        {
            int content_height = forest ? 328 : 270;
            int gap = min_int(28, max_int(4, (footer_y - y - content_height) / (forest ? 8 : 6)));
            move_combo(panel->density_label, panel->density_combo, x, y, form_width);
            y += 54 + gap;
            move_combo(panel->fps_label, panel->fps_combo, x, y, half);
            move_combo(panel->partial_label, panel->partial_combo, second, y, right - second);
            y += 54 + gap;
            move_slider(panel, 0, x, y, form_width);
            y += 51 + gap;
            move_slider(panel, 3, x, y, form_width);
            y += 51 + gap;
            if (forest)
            {
                MoveWindow(panel->seasonal, x, y, form_width, 28, TRUE);
                y += 28 + gap;
                move_inline_combo(panel->cycle_label, panel->season_combo, x, y, form_width);
                y += 30 + gap;
            }
            move_inline_combo(panel->seed_label, panel->seed_combo, x, y, form_width);
            y += 30 + gap;
        }
        move_inline_combo(panel->renderer_label, panel->renderer_combo, x, y, form_width);
    }
    else
    {
        int content_height = forest ? 266 : 212;
        int gap = min_int(36, max_int(8, (footer_y - y - content_height) / (forest ? 6 : 5)));
        move_combo(panel->scene_label, panel->scene_combo, x, y, form_width - 114);
        MoveWindow(panel->library, right - 104, y + 24, 104, 30, TRUE);
        y += 54 + gap;
        if (forest)
        {
            move_combo(panel->theme_label, panel->theme_combo, x, y, form_width);
            y += 54 + gap;
        }
        if (custom)
        {
            MoveWindow(panel->design_label, x, y, form_width, 54, TRUE);
            y += 54 + gap;
        }
        else
        {
            move_slider(panel, 2, x, y, form_width);
            y += 51 + gap;
            move_slider(panel, 1, x, y, form_width);
            y += 51 + gap;
        }
        MoveWindow(panel->preview_toggle, x, y, half, 28, TRUE);
        MoveWindow(panel->static_toggle, second, y, right - second, 28, TRUE);
        y += 28 + gap;
        MoveWindow(panel->startup, x, y, form_width, 28, TRUE);
    }

    if (preview)
    {
        int preview_x = right + 32;
        int available_width = width - preview_x - PANEL_MARGIN;
        int w = available_width, h = w * 9 / 16;
        int max_h = height - 168;
        if (h > max_h)
        {
            h = max_h;
            w = h * 16 / 9;
        }
        if (w >= 80 && h >= 80)
        {
            int image_x = preview_x + (available_width - w) / 2;
            MoveWindow(panel->host, image_x, 68, w, h, TRUE);
            // Resize the existing preview surface during the native sizing loop.
            HWND child = GetWindow(panel->host, GW_CHILD);
            if (child)
            {
                SetWindowPos(child, NULL, 0, 0, w, h, SWP_NOACTIVATE | SWP_NOZORDER);
            }
            MoveWindow(panel->preview_label, preview_x, 36, available_width, 24, TRUE);
            MoveWindow(panel->caption, preview_x, 68 + h + 18, available_width, 24, TRUE);
        }
        MoveWindow(panel->regenerate, x, footer_y, half, 34, TRUE);
        MoveWindow(panel->presets_button, custom ? x : second, footer_y,
                   custom ? form_width : right - second, 34, TRUE);
        MoveWindow(panel->done, width - PANEL_MARGIN - 108, footer_y, 108, 34, TRUE);
    }
    else
    {
        int button_width = custom ? half : (form_width - 20) / 3;
        MoveWindow(panel->regenerate, x, footer_y, button_width, 34, TRUE);
        MoveWindow(panel->presets_button, custom ? x : x + button_width + 10, footer_y,
                   button_width, 34, TRUE);
        MoveWindow(panel->done, right - button_width, footer_y, button_width, 34, TRUE);
    }
    ShowWindow(panel->host, preview ? SW_SHOW : SW_HIDE);
    ShowWindow(panel->preview_label, preview ? SW_SHOW : SW_HIDE);
    ShowWindow(panel->caption, preview ? SW_SHOW : SW_HIDE);
}

// Keep separate dimensions for the compact and preview layouts.
static void save_dimension(Panel *panel, const WCHAR *key, int number);

static void resize_panel(Panel *panel, int width, int height)
{
    RECT rect = window_bounds(width, height);
    RECT old;
    GetWindowRect(panel->window, &old);
    MONITORINFO info = { sizeof info };
    GetMonitorInfoW(MonitorFromWindow(panel->window, MONITOR_DEFAULTTONEAREST), &info);
    int w = min_int(rect.right - rect.left, info.rcWork.right - info.rcWork.left);
    int h = min_int(rect.bottom - rect.top, info.rcWork.bottom - info.rcWork.top);
    int x = max_int(info.rcWork.left, min_int(old.left, info.rcWork.right - w));
    int y = max_int(info.rcWork.top, min_int(old.top, info.rcWork.bottom - h));
    SetWindowPos(panel->window, NULL, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
}

static void resize_mode(Panel *panel)
{
    int layout_id = panel_layout_id(panel->settings->scene);
    bool preview = panel->settings->show_preview;
    if (layout_id == panel->layout_scene && preview == panel->layout_preview)
    {
        return;
    }
    RECT client;
    GetClientRect(panel->window, &client);
    int width = client.right;
    int height = client.bottom;
    bool maximized = IsZoomed(panel->window);
    if (preview != panel->layout_preview)
    {
        if (!maximized)
        {
            if (panel->layout_preview)
            {
                panel->preview_width = width;
            }
            else
            {
                panel->compact_width = width;
            }
        }
        width = preview ? panel->preview_width : panel->compact_width;
    }
    if (layout_id != panel->layout_scene)
    {
        if (!maximized)
        {
            save_dimension(panel, height_key(panel->layout_scene), height);
        }
        int default_height = layout_id == SCENE_FOREST ? FOREST_HEIGHT : OTHER_HEIGHT;
        if (layout_id == SCENE_DESIGN)
        {
            default_height = preview ? 620 : 370;
        }
        height = GetPrivateProfileIntW(L"windows", height_key(layout_id), default_height,
                                      panel->settings->path);
    }
    panel->layout_scene = layout_id;
    panel->layout_preview = preview;
    if (maximized)
    {
        return;
    }
    width = max_int(width, preview ? MIN_PREVIEW_WIDTH : COMPACT_WIDTH);
    height = max_int(height, minimum_height(layout_id));
    resize_panel(panel, width, height);
}

void panel_sync(Panel *panel)
{
    if (!panel->window)
    {
        return;
    }
    Settings *s = panel->settings;
    if (panel->browsing)
    {
        gallery_refresh(panel->gallery);
        return;
    }
    resize_mode(panel);
    bool custom = s->scene == SCENE_DESIGN;
    SendMessageW(panel->scene_combo, CB_RESETCONTENT, 0, 0);
    for (int i = 0; i < SCENE_COUNT; i++)
    {
        if (!settings_scene_visible(s, i) && !(custom && i == SCENE_DESIGN))
        {
            continue;
        }
        const WCHAR *name = scene_name(i);
        if (i == SCENE_DESIGN)
        {
            name = s->design[0] ? s->design : L"No scene";
        }
        LRESULT row = SendMessageW(panel->scene_combo, CB_ADDSTRING, 0, (LPARAM)name);
        if (row >= 0)
        {
            SendMessageW(panel->scene_combo, CB_SETITEMDATA, row, i);
            if (i == s->scene)
            {
                SendMessageW(panel->scene_combo, CB_SETCURSEL, row, 0);
            }
        }
    }
    EnableWindow(panel->scene_combo,
                 !custom || SendMessageW(panel->scene_combo, CB_GETCOUNT, 0, 0) > 1);
    SetWindowTextW(panel->design_label, s->design[0] ?
                   L"Static design\nOpen Designs to edit or choose another." :
                   L"Open Designs to restore a scene or add your own.");
    EnableWindow(panel->regenerate, !custom);
    EnableWindow(panel->seed_combo, !custom);
    EnableWindow(panel->static_toggle, !custom);
    EnableWindow(panel->density_combo, !custom);
    for (int i = 0; i < 4; i++)
    {
        EnableWindow(panel->slider[i], !custom);
    }
    SendMessageW(panel->theme_combo, CB_SETCURSEL, s->theme, 0);
    int density = settings_density_index(s);
    if (SendMessageW(panel->density_combo, CB_GETCOUNT, 0, 0) > SETTINGS_DENSITY_COUNT)
    {
        SendMessageW(panel->density_combo, CB_DELETESTRING, SETTINGS_DENSITY_COUNT, 0);
    }
    if (density == SETTINGS_DENSITY_COUNT)
    {
        WCHAR text[50];
        swprintf(text, 50, L"%d x %d pixels", s->cell_width, s->cell_height);
        SendMessageW(panel->density_combo, CB_ADDSTRING, 0, (LPARAM)text);
    }
    SendMessageW(panel->density_combo, CB_SETCURSEL, density, 0);
    select_number(panel->fps_combo, settings_frame_rates, SETTINGS_FPS_COUNT, s->fps, L"FPS");
    select_number(panel->partial_combo, partial_values, 4, s->partial_fps, L"FPS");
    select_number(panel->season_combo, season_values, 3, s->season_minutes, L"minutes");
    set_checked(panel->seasonal, s->seasonal);
    set_checked(panel->startup, settings_startup_enabled());
    set_checked(panel->preview_toggle, s->show_preview);
    set_checked(panel->static_toggle, s->static_mode || custom);
    RendererBackend current = renderer_backend_current();
    WCHAR other[MAX_PATH];
    SendMessageW(panel->renderer_combo, CB_SETCURSEL, current, 0);
    EnableWindow(panel->renderer_combo,
                 renderer_backend_path(current == RENDERER_BACKEND_OPENGL ? RENDERER_BACKEND_D3D11
                                                                          : RENDERER_BACKEND_OPENGL,
                                       other));
    for (int i = 0; i < (int)ARRAYSIZE(panel->slider); i++)
    {
        set_percent(panel, i, *slider_setting(s, i));
    }
    WCHAR name[128];
    swprintf(name, 128, L"%ls  |  Live preview", custom && s->design[0] ? s->design : scene_name(s->scene));
    SetWindowTextW(panel->preview_label, name);
    SetWindowTextW(panel->slider_label[0],
                   s->scene == SCENE_GALAXY ? L"Spiral motion" : L"Wind strength");
    if (!custom)
    {
        sync_history(panel);
    }
    RECT client;
    GetClientRect(panel->window, &client);
    layout(panel, client.right, client.bottom);
}

static void change_combo(Panel *panel, int id, HWND control)
{
    Settings *s = panel->settings;
    int choice = (int)SendMessageW(control, CB_GETCURSEL, 0, 0);
    switch (id)
    {
        case CONTROL_RENDERER:
            if (choice >= 0 && choice < RENDERER_BACKEND_COUNT &&
                (RendererBackend)choice != renderer_backend_current())
            {
                panel->requested_renderer = (RendererBackend)choice;
            }
            return;
        case CONTROL_SCENE:
            choice = (int)SendMessageW(control, CB_GETITEMDATA, choice, 0);
            if (settings_scene_visible(s, choice))
            {
                settings_select_scene(s, choice);
                panel->rebuild = true;
            }
            break;
        case CONTROL_THEME:
            if (choice >= 0 && choice <= 2)
            {
                s->theme = choice;
                panel->rebuild = true;
            }
            break;
        case CONTROL_DENSITY:
            if (choice >= 0 && choice < SETTINGS_DENSITY_COUNT)
            {
                settings_select_density(s, choice);
                panel->rebuild = true;
            }
            break;
        case CONTROL_FPS:
            apply_number_choice(choice, settings_frame_rates, SETTINGS_FPS_COUNT, &s->fps);
            break;
        case CONTROL_PARTIAL:
            apply_number_choice(choice, partial_values, ARRAYSIZE(partial_values), &s->partial_fps);
            break;
        case CONTROL_SEASON_LENGTH:
            apply_number_choice(choice, season_values, ARRAYSIZE(season_values),
                                &s->season_minutes);
            break;
        case CONTROL_SEED:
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
    bool tab = item->CtlID == CONTROL_APPEARANCE || item->CtlID == CONTROL_ADVANCED;
    bool active = tab && (panel->advanced == (item->CtlID == CONTROL_ADVANCED));
    bool hovered = item->hwndItem == panel->hovered_button;
    HBRUSH fill = done ? panel->accent : (selected || hovered ? panel->track : panel->surface);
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
        if (selected)
        {
            SetTextColor(dc, RGB(255, 215, 136));
            RECT marker = rect;
            marker.right = marker.left + 3;
            FillRect(dc, &marker, panel->accent);
        }
        rect.left += 10;
        rect.right -= 8;
        DrawTextW(dc, text, -1, &rect, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    }
    else if (item->CtlType == ODT_BUTTON)
    {
        if (active)
        {
            SetTextColor(dc, RGB(255, 215, 136));
            RECT underline = rect;
            underline.top = underline.bottom - 3;
            if (panel->tab_start)
            {
                float t = (float)(GetTickCount64() - panel->tab_start) / 160;
                int inset = (int)((rect.right - rect.left) * .5f * (1 - t) * (1 - t));
                if (t < 1)
                {
                    InflateRect(&underline, -inset, 0);
                }
            }
            FillRect(dc, &underline, panel->accent);
        }
        GetWindowTextW(item->hwndItem, text, 128);
        if (item->itemState & ODS_DISABLED)
        {
            SetTextColor(dc, RGB(128, 136, 148));
        }
        if (selected)
        {
            OffsetRect(&rect, 0, 1);
        }
        DrawTextW(dc, text, -1, &rect, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
    if (item->itemState & ODS_FOCUS)
    {
        RECT focus = item->rcItem;
        InflateRect(&focus, -1, -1);
        FrameRect(dc, &focus, done ? panel->background : panel->accent);
    }
}

static LRESULT CALLBACK slider_proc(HWND window, UINT message, WPARAM wp, LPARAM lp, UINT_PTR id,
                                    DWORD_PTR data)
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
            FrameRect(dc, &focus, panel->accent);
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
            MessageBoxW(panel->window,
                        L"Could not save this preset. Check the file path and permissions.",
                        L"AsciiWisp", MB_ICONWARNING);
        }
    }
    else if (GetOpenFileNameW(&dialog))
    {
        if (settings_load_preset(panel->settings, file))
        {
            panel->changed = true;
            panel->rebuild = true;
            panel->history_scene = -1;
            panel_sync(panel);
        }
        else
        {
            MessageBoxW(panel->window, L"Check the preset and make sure its scene is available in Designs.",
                        L"AsciiWisp", MB_ICONWARNING);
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
    UINT chosen = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_LEFTALIGN | TPM_BOTTOMALIGN, rect.left,
                                 rect.top, 0, panel->window, NULL);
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
            RECT minimum = panel->browsing ? window_bounds(MIN_GALLERY_WIDTH, MIN_GALLERY_HEIGHT) :
                           window_bounds(
                panel->settings->show_preview ? MIN_PREVIEW_WIDTH : COMPACT_WIDTH,
                minimum_height(panel_layout_id(panel->settings->scene)));
            mi->ptMinTrackSize.x = minimum.right - minimum.left;
            mi->ptMinTrackSize.y = minimum.bottom - minimum.top;
            return 0;
        }
        case WM_TIMER:
            if (wp == TAB_TIMER)
            {
                if (GetTickCount64() - panel->tab_start >= 160)
                {
                    KillTimer(hwnd, TAB_TIMER);
                    panel->tab_start = 0;
                }
                InvalidateRect(panel->appearance_tab, NULL, FALSE);
                InvalidateRect(panel->advanced_tab, NULL, FALSE);
            }
            return 0;
        case WM_SETFOCUS:
            if (panel->browsing && panel->gallery)
            {
                SetFocus(panel->gallery);
            }
            return 0;
        case WM_SIZE:
            if (wp != SIZE_MINIMIZED)
            {
                layout(panel, LOWORD(lp), HIWORD(lp));
            }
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
                item->itemHeight = 26;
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
                *slider_setting(panel->settings, i) = value;
                set_percent(panel, i, value);
                panel->changed = true;
            }
            return 0;
        }
        case WM_COMMAND:
        {
            int id = LOWORD(wp), notification = HIWORD(wp);
            if (notification == CBN_DROPDOWN || notification == CBN_CLOSEUP)
            {
                InvalidateRect((HWND)lp, NULL, FALSE);
                return 0;
            }
            if (notification == CBN_SELCHANGE)
            {
                change_combo(panel, id, (HWND)lp);
                return 0;
            }
            if (notification == BN_CLICKED)
            {
                switch (id)
                {
                    case CONTROL_BACK:
                        panel_browse(panel, true);
                        return 0;
                    case CONTROL_APPEARANCE:
                    case CONTROL_ADVANCED:
                    {
                        panel->advanced = id == CONTROL_ADVANCED;
                        RECT client;
                        GetClientRect(hwnd, &client);
                        layout(panel, client.right, client.bottom);
                        panel_motion(panel);
                        return 0;
                    }
                    case CONTROL_SEASONAL:
                        panel->settings->seasonal =
                            SendMessageW((HWND)lp, BM_GETCHECK, 0, 0) == BST_CHECKED;
                        panel->changed = true;
                        return 0;
                    case CONTROL_STARTUP:
                    {
                        bool enabled = SendMessageW((HWND)lp, BM_GETCHECK, 0, 0) == BST_CHECKED;
                        if (!settings_set_startup(enabled))
                        {
                            MessageBoxW(hwnd, L"Unable to change startup setting.", L"AsciiWisp",
                                        MB_ICONWARNING);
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
                            SendMessageW((HWND)lp, BM_GETCHECK, 0, 0) == BST_CHECKED;
                        panel->changed = true;
                        return 0;
                    case CONTROL_LIBRARY:
                        open_library(panel);
                        return 0;
                    case CONTROL_PRESETS:
                        open_presets(panel);
                        return 0;
                    case CONTROL_PREVIEW:
                        panel->settings->show_preview =
                            SendMessageW((HWND)lp, BM_GETCHECK, 0, 0) == BST_CHECKED;
                        panel->changed = true;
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

static HFONT panel_font(int height, int weight)
{
    return CreateFontW(height, 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0,
                       CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
}

bool panel_open(Panel *panel, Settings *settings, HINSTANCE instance)
{
    if (panel->window)
    {
        ShowWindow(panel->window, IsIconic(panel->window) ? SW_RESTORE : SW_SHOW);
        SetForegroundWindow(panel->window);
        return true;
    }
    ZeroMemory(panel, sizeof *panel);
    panel->settings = settings;
    panel->browsing = true;
    panel->layout_scene = panel_layout_id(settings->scene);
    panel->layout_preview = settings->show_preview;
    panel->compact_width = GetPrivateProfileIntW(L"windows", L"compact_width", COMPACT_WIDTH,
                                                settings->path);
    panel->preview_width = GetPrivateProfileIntW(L"windows", L"wide_width", PREVIEW_WIDTH,
                                                settings->path);
    panel->compact_width = max_int(COMPACT_WIDTH, min_int(4096, panel->compact_width));
    panel->preview_width = max_int(MIN_PREVIEW_WIDTH, min_int(4096, panel->preview_width));
    panel->history_scene = -1;
    panel->requested_renderer = RENDERER_BACKEND_NONE;
    INITCOMMONCONTROLSEX init = { sizeof init, ICC_BAR_CLASSES | ICC_STANDARD_CLASSES };
    InitCommonControlsEx(&init);
    panel->background = CreateSolidBrush(RGB(21, 24, 30));
    panel->surface = CreateSolidBrush(RGB(34, 39, 47));
    panel->accent = CreateSolidBrush(RGB(231, 182, 88));
    panel->track = CreateSolidBrush(RGB(62, 68, 79));
    panel->font = panel_font(-17, FW_NORMAL);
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
    int width = GetPrivateProfileIntW(L"windows", L"gallery_width", GALLERY_WIDTH, settings->path);
    int height = GetPrivateProfileIntW(L"windows", L"gallery_height", GALLERY_HEIGHT, settings->path);
    RECT rect = window_bounds(max_int(MIN_GALLERY_WIDTH, min_int(4096, width)),
                              max_int(MIN_GALLERY_HEIGHT, min_int(4096, height)));
    RECT work;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    int outer_width = min_int(rect.right - rect.left, work.right - work.left);
    int outer_height = min_int(rect.bottom - rect.top, work.bottom - work.top);
    panel->window = CreateWindowExW(WS_EX_APPWINDOW, L"AsciiWallpaperSettings",
                                    L"AsciiWisp | Library", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                                    CW_USEDEFAULT, CW_USEDEFAULT, outer_width,
                                    outer_height, NULL, NULL, instance, panel);
    if (!panel->window)
    {
        panel_close(panel);
        return false;
    }
    BOOL dark = TRUE;
    DwmSetWindowAttribute(panel->window, 20, &dark, sizeof dark);
    panel->back = button(panel, L"Library", 24, 18, 74, 38, CONTROL_BACK);
    panel->appearance_tab = button(panel, L"Appearance", 24, 18, 156, 38, CONTROL_APPEARANCE);
    panel->advanced_tab = button(panel, L"Advanced", 200, 18, 156, 38, CONTROL_ADVANCED);
    panel->preview_toggle = checkbox(panel, L"Live preview", 202, 10, 148, 24, CONTROL_PREVIEW);
    panel->static_toggle = checkbox(panel, L"Static mode", 202, 36, 148, 24, CONTROL_STATIC);
    panel->preview_label = label(panel, L"Live preview", 382, 36, 744, 24);
    const WCHAR *themes[] = { L"Autumn gold", L"Emerald", L"Moonlight" };
    const WCHAR *density[SETTINGS_DENSITY_COUNT];
    for (int i = 0; i < SETTINGS_DENSITY_COUNT; i++)
    {
        density[i] = settings_densities[i].label;
    }
    const WCHAR *renderers[RENDERER_BACKEND_COUNT];
    for (int i = 0; i < RENDERER_BACKEND_COUNT; i++)
    {
        renderers[i] = renderer_backend_name((RendererBackend)i);
    }
    panel->scene_label = label(panel, L"Scene", 24, 68, 326, 20);
    panel->design_label = label(panel, L"Static design\nOpen Designs to edit or choose another.",
                                24, 130, 326, 62);
    panel->scene_combo = combo(panel, 24, 93, 212, CONTROL_SCENE, NULL, 0);
    panel->library = button(panel, L"Designs...", 246, 93, 104, 30, CONTROL_LIBRARY);
    panel->theme_label = label(panel, L"Forest palette", 24, 132, 326, 20);
    panel->theme_combo = combo(panel, 24, 157, 326, CONTROL_THEME, themes, 3);
    panel->density_label = label(panel, L"Character density", 24, 196, 326, 20);
    panel->density_combo =
        combo(panel, 24, 221, 326, CONTROL_DENSITY, density, SETTINGS_DENSITY_COUNT);
    panel->fps_label = label(panel, L"Visible FPS", 24, 260, 155, 20);
    panel->fps_combo = number_combo(panel, 24, 285, 153, CONTROL_FPS, settings_frame_rates,
                                    SETTINGS_FPS_COUNT, L"FPS");
    panel->partial_label = label(panel, L"Partial FPS", 197, 260, 153, 20);
    panel->partial_combo = number_combo(panel, 197, 285, 153, CONTROL_PARTIAL, partial_values,
                                        ARRAYSIZE(partial_values), L"FPS");
    for (int i = 0; i < 4; i++)
    {
        int y = 326 + i * 57;
        panel->slider_label[i] = label(panel, labels[i], 24, y, 239, 20);
        panel->value[i] = make_control(panel, L"STATIC", L"100%", SS_RIGHT, 280, y, 70, 20, 0);
        panel->slider[i] =
            make_control(panel, TRACKBAR_CLASSW, L"", TBS_HORZ | TBS_NOTICKS | WS_TABSTOP, 16,
                         y + 22, 342, 29, CONTROL_WIND + i);
        int low = i == 2 ? 20 : 0, high = i == 0 ? 250 : i == 2 ? 180 : 200;
        SendMessageW(panel->slider[i], TBM_SETRANGE, TRUE, MAKELPARAM(low, high));
        SendMessageW(panel->slider[i], TBM_SETLINESIZE, 0, 5);
        SetWindowSubclass(panel->slider[i], slider_proc, 3, (DWORD_PTR)panel);
    }
    panel->seasonal = checkbox(panel, L"Seasonal color cycle", 24, 558, 326, 28, CONTROL_SEASONAL);
    panel->cycle_label = label(panel, L"Cycle length", 24, 597, 145, 22);
    panel->season_combo = number_combo(panel, 197, 593, 153, CONTROL_SEASON_LENGTH, season_values,
                                       ARRAYSIZE(season_values), L"minutes");
    panel->startup =
        checkbox(panel, L"Launch when Windows starts", 24, 637, 326, 28, CONTROL_STARTUP);
    panel->seed_label = label(panel, L"Saved seeds", 24, 680, 145, 24);
    panel->seed_combo = combo(panel, 197, 675, 153, CONTROL_SEED, NULL, 0);
    panel->renderer_label = label(panel, L"Renderer", 24, 715, 145, 22);
    panel->renderer_combo =
        combo(panel, 197, 710, 153, CONTROL_RENDERER, renderers, RENDERER_BACKEND_COUNT);
    panel->host =
        make_control(panel, L"STATIC", L"", SS_BLACKRECT | WS_CLIPCHILDREN | WS_CLIPSIBLINGS, 382,
                     68, 744, 420, 0);
    panel->caption =
        label(panel, L"Changes apply live and are saved automatically.", 382, 578, 650, 24);
    panel->regenerate = button(panel, L"Regenerate", 24, 652, 103, 34, CONTROL_REGEN);
    panel->presets_button = button(panel, L"Presets...", 136, 652, 103, 34, CONTROL_PRESETS);
    panel->done = button(panel, L"Done", 964, 652, 108, 34, CONTROL_DONE);
    panel->gallery = gallery_create(panel);
    if (!panel->gallery)
    {
        panel_close(panel);
        return false;
    }
    panel_browse(panel, true);
    ShowWindow(panel->window, SW_SHOW);
    SetFocus(panel->gallery);
    UpdateWindow(panel->window);
    return true;
}

static void save_dimension(Panel *panel, const WCHAR *key, int number)
{
    WCHAR value[24];
    swprintf_s(value, ARRAYSIZE(value), L"%d", number);
    WritePrivateProfileStringW(L"windows", key, value, panel->settings->path);
}

static void save_size(Panel *panel)
{
    if (!panel->window || !panel->done || IsZoomed(panel->window) || IsIconic(panel->window))
    {
        return;
    }
    RECT client;
    GetClientRect(panel->window, &client);
    if (panel->browsing)
    {
        save_dimension(panel, L"gallery_width", client.right);
        save_dimension(panel, L"gallery_height", client.bottom);
        return;
    }
    if (panel->layout_preview)
    {
        panel->preview_width = client.right;
    }
    else
    {
        panel->compact_width = client.right;
    }
    save_dimension(panel, L"compact_width", panel->compact_width);
    save_dimension(panel, L"wide_width", panel->preview_width);
    save_dimension(panel, height_key(panel->layout_scene), client.bottom);
}

void panel_browse(Panel *panel, bool browse)
{
    bool switching = panel->browsing != browse;
    if (switching)
    {
        save_size(panel);
    }
    panel->browsing = browse;
    Settings *s = panel->settings;
    int width = GetPrivateProfileIntW(L"windows", L"gallery_width", GALLERY_WIDTH, s->path);
    int height = GetPrivateProfileIntW(L"windows", L"gallery_height", GALLERY_HEIGHT, s->path);
    if (browse)
    {
        HWND child = GetWindow(panel->window, GW_CHILD);
        while (child)
        {
            if (child != panel->gallery)
            {
                ShowWindow(child, SW_HIDE);
            }
            child = GetWindow(child, GW_HWNDNEXT);
        }
        SetWindowTextW(panel->window, L"AsciiWisp | Library");
        width = max_int(MIN_GALLERY_WIDTH, width);
        height = max_int(MIN_GALLERY_HEIGHT, height);
    }
    else
    {
        ShowWindow(panel->gallery, SW_HIDE);
        panel->layout_scene = panel_layout_id(s->scene);
        panel->layout_preview = s->show_preview;
        width = s->show_preview ? panel->preview_width : panel->compact_width;
        int initial = panel->layout_scene == SCENE_FOREST ? FOREST_HEIGHT : OTHER_HEIGHT;
        if (s->scene == SCENE_DESIGN)
        {
            initial = s->show_preview ? 620 : 370;
        }
        height = GetPrivateProfileIntW(L"windows", height_key(panel->layout_scene), initial, s->path);
        height = max_int(minimum_height(panel->layout_scene), height);
        SetWindowTextW(panel->window, L"AsciiWisp | Settings");
        ShowWindow(panel->back, SW_SHOW);
        ShowWindow(panel->appearance_tab, SW_SHOW);
        ShowWindow(panel->advanced_tab, SW_SHOW);
        ShowWindow(panel->presets_button, SW_SHOW);
        ShowWindow(panel->done, SW_SHOW);
    }
    if (switching && !IsZoomed(panel->window))
    {
        resize_panel(panel, min_int(width, 4096), min_int(height, 4096));
    }
    if (browse)
    {
        RECT client;
        GetClientRect(panel->window, &client);
        MoveWindow(panel->gallery, 0, 0, client.right, client.bottom, TRUE);
        ShowWindow(panel->gallery, SW_SHOW);
        SetFocus(panel->gallery);
    }
    else
    {
        SetFocus(panel->appearance_tab);
        panel_motion(panel);
    }
    panel_sync(panel);
}

void panel_close(Panel *panel)
{
    save_size(panel);
    if (panel->window)
    {
        DestroyWindow(panel->window);
    }
    HGDIOBJ objects[] = { panel->font, panel->background,
                          panel->surface,    panel->accent, panel->track };
    for (size_t i = 0; i < ARRAYSIZE(objects); i++)
    {
        if (objects[i])
        {
            DeleteObject(objects[i]);
        }
    }
    ZeroMemory(panel, sizeof *panel);
}
