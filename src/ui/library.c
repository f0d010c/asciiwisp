#include "panel.h"
#include "scene/design.h"
#include <commdlg.h>
#include <dwmapi.h>
#include <uxtheme.h>
#include <shellapi.h>
#include <stdlib.h>
#include <wchar.h>

enum
{
    LIST = 3100,
    NAME,
    DRAWING,
    NEW_DESIGN,
    IMPORT_DESIGN,
    REMOVE_DESIGN,
    FIT_IMAGE,
    APPLY_DESIGN,
    PHOTO,
    ART_LABEL,
    BUILTIN_BASE
};

typedef struct
{
    Panel *panel;
    HWND dialog;
    HFONT mono;
    WCHAR current[101];
    WCHAR source[MAX_PATH];
    bool image;
    Scene photo;
    bool dirty;
    bool loading;
} Library;

static void warn(Library *library, const WCHAR *message)
{
    MessageBoxW(library->dialog, message, L"Design library", MB_ICONWARNING);
}

static bool discard(Library *library)
{
    return !library->dirty ||
           MessageBoxW(library->dialog, L"Discard unsaved changes?", L"Design library",
                       MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) == IDYES;
}

static bool supported(const WCHAR *name)
{
    const WCHAR *extension = wcsrchr(name, L'.');
    return extension && (!_wcsicmp(extension, L".txt") || !_wcsicmp(extension, L".png") ||
                         !_wcsicmp(extension, L".jpg") || !_wcsicmp(extension, L".jpeg") ||
                         !_wcsicmp(extension, L".bmp"));
}

static void list_designs(Library *library)
{
    WCHAR pattern[MAX_PATH];
    if (!design_folder(pattern) || wcscat_s(pattern, MAX_PATH, L"\\*"))
    {
        warn(library, L"Could not open the designs folder.");
        return;
    }
    WIN32_FIND_DATAW entry;
    HANDLE search = FindFirstFileW(pattern, &entry);
    if (search == INVALID_HANDLE_VALUE)
    {
        return;
    }
    do
    {
        if (!(entry.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) &&
            wcslen(entry.cFileName) <= 100 && supported(entry.cFileName))
        {
            SendDlgItemMessageW(library->dialog, LIST, LB_ADDSTRING, 0, (LPARAM)entry.cFileName);
        }
    } while (FindNextFileW(search, &entry));
    FindClose(search);
}

static void select_design(Library *library, const WCHAR *name, const WCHAR *source)
{
    HWND dialog = library->dialog;
    bool image = source && _wcsicmp(wcsrchr(source, L'.'), L".txt") != 0;
    WCHAR *text = NULL;
    if (source && !image && !design_text(source, &text))
    {
        warn(library, L"Use plain ASCII text, up to 240 columns and 120 rows.");
        return;
    }
    Scene photo = { 0 };
    if (image && !design_image(source, &photo))
    {
        warn(library, L"Unable to read this image. Choose a PNG, JPEG or BMP up to 32 megapixels.");
        return;
    }
    scene_destroy(&library->photo);
    library->photo = photo;
    // GDI expects BGRA, while the wallpaper textures use RGBA.
    for (int i = 0; i < photo.image_width * photo.image_height; i++)
    {
        unsigned char *pixel = photo.image + 4 * i;
        unsigned char red = pixel[0];
        pixel[0] = pixel[2];
        pixel[2] = red;
    }
    ShowWindow(GetDlgItem(dialog, PHOTO), image ? SW_SHOW : SW_HIDE);
    ShowWindow(GetDlgItem(dialog, DRAWING), image ? SW_HIDE : SW_SHOW);
    InvalidateRect(GetDlgItem(dialog, PHOTO), NULL, TRUE);
    library->loading = true;
    library->image = image;
    wcscpy_s(library->current, ARRAYSIZE(library->current), name ? name : L"");
    wcscpy_s(library->source, MAX_PATH, source ? source : L"");
    WCHAR title[101];
    const WCHAR *filename = source ? wcsrchr(source, L'\\') + 1 : L"Untitled.txt";
    wcsncpy_s(title, ARRAYSIZE(title), filename, 94);
    WCHAR *extension = wcsrchr(title, L'.');
    if (extension)
    {
        *extension = 0;
    }
    SetDlgItemTextW(dialog, NAME, title);
    EnableWindow(GetDlgItem(dialog, NAME), !name);
    EnableWindow(GetDlgItem(dialog, REMOVE_DESIGN), name != NULL);
    ShowWindow(GetDlgItem(dialog, FIT_IMAGE), image ? SW_SHOW : SW_HIDE);
    CheckDlgButton(dialog, FIT_IMAGE,
                   library->panel->settings->design_fit ? BST_CHECKED : BST_UNCHECKED);
    SetDlgItemTextW(dialog, ART_LABEL, image ? L"Image preview" : L"ASCII drawing");
    if (!image)
    {
        SetDlgItemTextW(dialog, DRAWING, text ? text : L"");
        free(text);
    }
    SendDlgItemMessageW(dialog, LIST, LB_SETCURSEL, (WPARAM)-1, 0);
    if (name)
    {
        LRESULT index =
            SendDlgItemMessageW(dialog, LIST, LB_FINDSTRINGEXACT, (WPARAM)-1, (LPARAM)name);
        SendDlgItemMessageW(dialog, LIST, LB_SETCURSEL, index, 0);
    }
    library->loading = false;
    library->dirty = source && !name;
}

static void import_design(Library *library)
{
    WCHAR path[MAX_PATH] = { 0 };
    OPENFILENAMEW dialog = { sizeof dialog };
    dialog.hwndOwner = library->dialog;
    dialog.lpstrFilter =
        L"Artwork (*.png;*.jpg;*.jpeg;*.bmp;*.txt)\0*.png;*.jpg;*.jpeg;*.bmp;*.txt\0\0";
    dialog.lpstrFile = path;
    dialog.nMaxFile = MAX_PATH;
    dialog.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST;
    if (GetOpenFileNameW(&dialog) && supported(path) && discard(library))
    {
        select_design(library, NULL, path);
    }
}

static void apply_design(Library *library)
{
    HWND dialog = library->dialog;
    WCHAR name[101];
    WCHAR path[MAX_PATH];
    if (library->current[0])
    {
        wcscpy_s(name, ARRAYSIZE(name), library->current);
    }
    else
    {
        GetDlgItemTextW(dialog, NAME, name, 95);
        const WCHAR *extension = library->image ? wcsrchr(library->source, L'.') : L".txt";
        if (!name[0] || wcscat_s(name, ARRAYSIZE(name), extension))
        {
            warn(library, L"Enter a name for your design.");
            return;
        }
    }
    if (!design_path(name, path))
    {
        warn(library, L"Use a short filename without slashes or special characters.");
        return;
    }
    if (!library->current[0] && GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES)
    {
        warn(library, L"A design with this name already exists. Choose a different name.");
        return;
    }
    if (library->image)
    {
        if (!library->current[0] && !CopyFileW(library->source, path, TRUE))
        {
            warn(library, L"Could not import this image.");
            return;
        }
    }
    else
    {
        int length = GetWindowTextLengthW(GetDlgItem(dialog, DRAWING));
        WCHAR *text = calloc((size_t)length + 1, sizeof *text);
        if (!text)
        {
            return;
        }
        GetDlgItemTextW(dialog, DRAWING, text, length + 1);
        bool saved = design_save(path, text);
        free(text);
        if (!saved)
        {
            warn(
                library,
                L"Check the name and drawing. Use printable ASCII, up to 240 columns and 120 rows.");
            return;
        }
    }
    Settings *settings = library->panel->settings;
    wcscpy_s(settings->design, ARRAYSIZE(settings->design), name);
    settings->design_fit = IsDlgButtonChecked(dialog, FIT_IMAGE) == BST_CHECKED;
    settings_select_scene(settings, SCENE_DESIGN);
    library->panel->changed = true;
    library->panel->rebuild = true;
    EndDialog(dialog, IDOK);
}

static void remove_design(Library *library)
{
    WCHAR path[MAX_PATH + 1] = { 0 };
    if (!library->current[0] || !design_path(library->current, path) ||
        MessageBoxW(library->dialog, L"Move this library copy to the Recycle Bin?",
                    L"Remove design", MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES)
    {
        return;
    }
    SHFILEOPSTRUCTW operation = { 0 };
    operation.hwnd = library->dialog;
    operation.wFunc = FO_DELETE;
    operation.pFrom = path;
    operation.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_SILENT;
    if (SHFileOperationW(&operation) || operation.fAnyOperationsAborted)
    {
        warn(library, L"Unable to remove the design.");
        return;
    }
    Settings *settings = library->panel->settings;
    if (!_wcsicmp(settings->design, library->current))
    {
        settings->design[0] = 0;
        if (settings->scene == SCENE_DESIGN)
        {
            settings_select_scene(settings, settings_fallback_scene(settings));
            library->panel->rebuild = true;
        }
        library->panel->changed = true;
    }
    int index = (int)SendDlgItemMessageW(library->dialog, LIST, LB_FINDSTRINGEXACT, (WPARAM)-1,
                                         (LPARAM)library->current);
    SendDlgItemMessageW(library->dialog, LIST, LB_DELETESTRING, index, 0);
    select_design(library, NULL, NULL);
}

static HWND control(Library *library, const WCHAR *type, const WCHAR *label, DWORD style, int x,
                    int y, int width, int height, int id)
{
    HWND child = CreateWindowExW(0, type, label, WS_CHILD | WS_VISIBLE | style, x, y, width, height,
                                 library->dialog, (HMENU)(INT_PTR)id, NULL, NULL);
    SendMessageW(child, WM_SETFONT, (WPARAM)library->panel->font, TRUE);
    SetWindowTheme(child, L"DarkMode_Explorer", NULL);
    return child;
}

static void create_controls(Library *library)
{
    HWND dialog = library->dialog;
    BOOL dark = TRUE;
    DwmSetWindowAttribute(dialog, 20, &dark, sizeof dark);
    control(library, L"STATIC", L"Saved designs", 0, 20, 16, 200, 26, 0);
    control(library, L"LISTBOX", L"",
            WS_TABSTOP | WS_VSCROLL | LBS_NOTIFY | LBS_SORT | LBS_NOINTEGRALHEIGHT, 20, 46, 206,
            300, LIST);
    control(library, L"BUTTON", L"New", WS_TABSTOP | BS_OWNERDRAW, 20, 358, 96, 34, NEW_DESIGN);
    control(library, L"BUTTON", L"Import...", WS_TABSTOP | BS_OWNERDRAW, 126, 358, 100, 34,
            IMPORT_DESIGN);
    control(library, L"BUTTON", L"Remove", WS_TABSTOP | BS_OWNERDRAW, 20, 404, 206, 34,
            REMOVE_DESIGN);
    control(library, L"STATIC", L"Name", 0, 246, 16, 100, 26, 0);
    control(library, L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL, 246, 46, 494, 30, NAME);
    SendDlgItemMessageW(dialog, NAME, EM_SETLIMITTEXT, 94, 0);
    SendDlgItemMessageW(dialog, NAME, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN,
                        MAKELPARAM(8, 8));
    control(library, L"STATIC", L"ASCII drawing", 0, 246, 89, 400, 26, ART_LABEL);
    HWND editor = control(library, L"EDIT", L"",
                          WS_TABSTOP | WS_HSCROLL | WS_VSCROLL | ES_MULTILINE | ES_AUTOHSCROLL |
                              ES_AUTOVSCROLL | ES_WANTRETURN,
                          246, 120, 494, 226, DRAWING);
    library->mono = CreateFontW(-17, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                FIXED_PITCH | FF_MODERN, L"Consolas");
    SendMessageW(editor, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(8, 8));
    SendMessageW(editor, WM_SETFONT, (WPARAM)library->mono, TRUE);
    control(library, L"STATIC", L"", SS_OWNERDRAW, 246, 120, 494, 226, PHOTO);
    SendMessageW(editor, EM_SETLIMITTEXT, 32768, 0);
    control(library, L"BUTTON", L"Fit entire image", WS_TABSTOP | BS_AUTOCHECKBOX, 246, 358, 300,
            34, FIT_IMAGE);
    control(library, L"BUTTON", L"Close", WS_TABSTOP | BS_OWNERDRAW, 462, 404, 108, 34, IDCANCEL);
    control(library, L"BUTTON", L"Save and apply", WS_TABSTOP | BS_OWNERDRAW, 580, 404, 160, 34,
            APPLY_DESIGN);
    control(library, L"STATIC", L"Built-in scenes", 0, 20, 458, 150, 26, 0);
    control(library, L"STATIC", L"Uncheck a scene to remove it from the picker and tray.",
            0, 190, 458, 550, 26, 0);
    for (int i = 0; i < SCENE_DESIGN; i++)
    {
        HWND toggle = control(library, L"BUTTON", scene_name(i), WS_TABSTOP | BS_AUTOCHECKBOX,
                              20 + i * 184, 490, 180, 28, BUILTIN_BASE + i);
        style_checkbox(library->panel, toggle);
        CheckDlgButton(dialog, BUILTIN_BASE + i,
                       settings_scene_visible(library->panel->settings, i) ? BST_CHECKED
                                                                           : BST_UNCHECKED);
    }
    list_designs(library);
    const WCHAR *name = library->panel->settings->design;
    WCHAR path[MAX_PATH];
    select_design(library, NULL, NULL);
    if (design_path(name, path) && GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES)
    {
        select_design(library, name, path);
    }
}

static INT_PTR CALLBACK library_proc(HWND dialog, UINT message, WPARAM wp, LPARAM lp)
{
    Library *library = (Library *)GetWindowLongPtrW(dialog, DWLP_USER);
    if (message == WM_INITDIALOG)
    {
        library = (Library *)lp;
        library->dialog = dialog;
        SetWindowLongPtrW(dialog, DWLP_USER, lp);
        SetWindowTextW(dialog, L"AsciiWisp | Design library");
        RECT bounds = { 0, 0, 760, 540 };
        AdjustWindowRect(&bounds, WS_CAPTION | WS_SYSMENU, FALSE);
        SetWindowPos(dialog, NULL, 0, 0, bounds.right - bounds.left, bounds.bottom - bounds.top,
                     SWP_NOMOVE | SWP_NOZORDER);
        create_controls(library);
        return TRUE;
    }
    if (!library)
    {
        return FALSE;
    }
    Panel *panel = library->panel;
    if (message == WM_ERASEBKGND)
    {
        RECT client;
        GetClientRect(dialog, &client);
        FillRect((HDC)wp, &client, panel->background);
        return TRUE;
    }
    if (message == WM_CTLCOLORSTATIC || message == WM_CTLCOLORBTN || message == WM_CTLCOLOREDIT ||
        message == WM_CTLCOLORLISTBOX)
    {
        bool field = message == WM_CTLCOLOREDIT || message == WM_CTLCOLORLISTBOX ||
                     (HWND)lp == GetDlgItem(dialog, DRAWING);
        SetTextColor((HDC)wp, RGB(227, 230, 236));
        SetBkColor((HDC)wp, field ? RGB(34, 39, 47) : RGB(21, 24, 30));
        return (INT_PTR)(field ? panel->surface : panel->background);
    }
    if (message == WM_DRAWITEM)
    {
        DRAWITEMSTRUCT *item = (DRAWITEMSTRUCT *)lp;
        if (item->CtlID == PHOTO)
        {
            Scene *photo = &library->photo;
            FillRect(item->hDC, &item->rcItem, panel->surface);
            if (photo->image)
            {
                BITMAPINFO info = { 0 };
                info.bmiHeader.biSize = sizeof info.bmiHeader;
                info.bmiHeader.biWidth = photo->image_width;
                info.bmiHeader.biHeight = -photo->image_height;
                info.bmiHeader.biPlanes = 1;
                info.bmiHeader.biBitCount = 32;
                int width = item->rcItem.right;
                int height = item->rcItem.bottom;
                double ratio =
                    min((double)width / photo->image_width, (double)height / photo->image_height);
                int w = (int)(ratio * photo->image_width);
                int h = (int)(ratio * photo->image_height);
                SetStretchBltMode(item->hDC, HALFTONE);
                StretchDIBits(item->hDC, (width - w) / 2, (height - h) / 2, w, h, 0, 0,
                              photo->image_width, photo->image_height, photo->image, &info,
                              DIB_RGB_COLORS, SRCCOPY);
            }
            return TRUE;
        }
        bool primary = item->CtlID == APPLY_DESIGN;
        HBRUSH fill = primary ? panel->accent : panel->surface;
        FillRect(item->hDC, &item->rcItem, fill);
        SetBkMode(item->hDC, TRANSPARENT);
        SetTextColor(item->hDC, primary ? RGB(24, 22, 18) : RGB(227, 230, 236));
        if (item->itemState & ODS_DISABLED)
        {
            SetTextColor(item->hDC, RGB(128, 136, 148));
        }
        WCHAR title[48];
        GetWindowTextW(item->hwndItem, title, ARRAYSIZE(title));
        DrawTextW(item->hDC, title, -1, &item->rcItem, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        if (item->itemState & ODS_FOCUS)
        {
            RECT focus = item->rcItem;
            InflateRect(&focus, -1, -1);
            FrameRect(item->hDC, &focus, primary ? panel->background : panel->accent);
        }
        return TRUE;
    }
    if (message == WM_CLOSE || (message == WM_COMMAND && LOWORD(wp) == IDCANCEL))
    {
        if (discard(library))
        {
            EndDialog(dialog, IDCANCEL);
        }
        return TRUE;
    }
    if (message != WM_COMMAND || library->loading)
    {
        return FALSE;
    }
    int id = LOWORD(wp);
    if (id >= BUILTIN_BASE && id < BUILTIN_BASE + SCENE_DESIGN && HIWORD(wp) == BN_CLICKED)
    {
        Settings *settings = panel->settings;
        int scene = id - BUILTIN_BASE;
        unsigned bit = 1u << scene_file_id(scene);
        if (IsDlgButtonChecked(dialog, id) == BST_CHECKED)
        {
            settings->hidden_scenes &= ~bit;
            if (settings->scene == SCENE_DESIGN && !settings->design[0])
            {
                settings_select_scene(settings, scene);
                panel->rebuild = true;
            }
        }
        else
        {
            settings->hidden_scenes |= bit;
            if (settings->scene == scene)
            {
                settings_select_scene(settings, settings_fallback_scene(settings));
                panel->rebuild = true;
            }
        }
        panel->changed = true;
        return TRUE;
    }
    if (id == LIST && HIWORD(wp) == LBN_SELCHANGE)
    {
        int index = (int)SendDlgItemMessageW(dialog, LIST, LB_GETCURSEL, 0, 0);
        WCHAR name[101];
        WCHAR path[MAX_PATH];
        if (index >= 0 && discard(library))
        {
            SendDlgItemMessageW(dialog, LIST, LB_GETTEXT, index, (LPARAM)name);
            if (design_path(name, path))
            {
                select_design(library, name, path);
            }
        }
        SendDlgItemMessageW(dialog, LIST, LB_SETCURSEL, (WPARAM)-1, 0);
        if (library->current[0])
        {
            LRESULT selected = SendDlgItemMessageW(dialog, LIST, LB_FINDSTRINGEXACT, (WPARAM)-1,
                                                   (LPARAM)library->current);
            SendDlgItemMessageW(dialog, LIST, LB_SETCURSEL, selected, 0);
        }
    }
    else if (id == NEW_DESIGN && discard(library))
    {
        select_design(library, NULL, NULL);
        SetFocus(GetDlgItem(dialog, NAME));
    }
    else if (id == IMPORT_DESIGN)
    {
        import_design(library);
    }
    else if (id == REMOVE_DESIGN)
    {
        remove_design(library);
    }
    else if (id == APPLY_DESIGN)
    {
        apply_design(library);
    }
    else if (((id == NAME || id == DRAWING) && HIWORD(wp) == EN_CHANGE) || id == FIT_IMAGE)
    {
        library->dirty = true;
    }
    return TRUE;
}

void open_library(Panel *panel)
{
    Library library = { .panel = panel };

    struct
    {
        DLGTEMPLATE dialog;
        WORD menu;
        WORD class_name;
        WORD title;
    } layout = { 0 };

    layout.dialog.style = WS_POPUP | WS_CAPTION | WS_SYSMENU | DS_MODALFRAME | DS_CENTER;
    layout.dialog.cx = 360;
    layout.dialog.cy = 220;
    DialogBoxIndirectParamW(GetModuleHandleW(NULL), &layout.dialog, panel->window, library_proc,
                            (LPARAM)&library);
    scene_destroy(&library.photo);
    if (library.mono)
    {
        DeleteObject(library.mono);
    }
    panel_sync(panel);
}
