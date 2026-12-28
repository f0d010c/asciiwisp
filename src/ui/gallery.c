#include "gallery.h"
#include "scene/design.h"
#include <windowsx.h>
#include <uxtheme.h>
#include <stdlib.h>
#include <wchar.h>
#include <math.h>

enum
{
    MARGIN = 24,
    GAP = 18,
    TOP = 88,
    FOOTER = 56,
    TIMER = 1,
    CACHE_LIMIT = 24,
    ALL = -2,
    FAVORITES = -3,
    DESIGNS = -4,
    SETTINGS = -5,
    NONE = -1
};

typedef struct
{
    int scene;
    uint32_t seed;
    WCHAR name[101];
    bool favorite;
    bool failed;
    HBITMAP image;
    ULONGLONG used;
    ULONGLONG loaded;
    bool onscreen;
} Card;

typedef struct
{
    Panel *panel;
    HWND window;
    HFONT heading;
    HFONT small;
    HFONT symbol;
    Card *cards;
    int count;
    int capacity;
    int *visible;
    int total;
    int active;
    int focus;
    int hover;
    int pressed;
    bool heart;
    bool pressed_heart;
    bool keyboard_focus;
    int columns;
    int width;
    int height;
    int card_width;
    int card_height;
    int scroll;
    int target_scroll;
    int scroll_origin;
    ULONGLONG scroll_start;
    int maximum;
    int wheel;
    ULONGLONG start;
    ULONGLONG highlight;
    ULONGLONG selected;
    ULONGLONG serial;
    ULONGLONG last_load;
    bool pending;
} Gallery;

static void favorite_key(const Card *card, WCHAR key[410])
{
    if (card->scene != SCENE_DESIGN)
    {
        swprintf_s(key, 410, L"scene_%d_%u", scene_file_id(card->scene), card->seed);
        return;
    }
    // Encode filenames so punctuation and non-ASCII names are safe as INI keys.
    key[0] = L'd';
    for (size_t i = 0; card->name[i]; i++)
    {
        swprintf_s(key + 1 + 4 * i, 5, L"%04x", (unsigned)card->name[i]);
    }
}

static void add_card(Gallery *g, int scene, uint32_t seed, const WCHAR *name)
{
    if (g->count == g->capacity)
    {
        int capacity = g->capacity ? g->capacity * 2 : 16;
        Card *cards = realloc(g->cards, (size_t)capacity * sizeof *cards);
        if (!cards)
        {
            return;
        }
        g->cards = cards;
        g->capacity = capacity;
    }
    Card *card = &g->cards[g->count++];
    *card = (Card){ .scene = scene, .seed = seed };
    wcscpy_s(card->name, ARRAYSIZE(card->name), name);
    WCHAR key[410];
    favorite_key(card, key);
    Settings *s = g->panel->settings;
    card->favorite = GetPrivateProfileIntW(L"favorites", key, 0, s->path) != 0;
    if (scene == s->scene && (scene == SCENE_DESIGN ? !_wcsicmp(name, s->design) : seed == s->seed))
    {
        g->active = g->count - 1;
    }
}

static void add_designs(Gallery *g)
{
    WCHAR pattern[MAX_PATH];
    if (!design_folder(pattern) || wcscat_s(pattern, MAX_PATH, L"\\*"))
    {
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
            wcslen(entry.cFileName) <= 100 && design_supported(entry.cFileName))
        {
            add_card(g, SCENE_DESIGN, 0, entry.cFileName);
        }
    } while (FindNextFileW(search, &entry));
    FindClose(search);
}

static void release_cards(Gallery *g)
{
    for (int i = 0; i < g->count; i++)
    {
        if (g->cards[i].image)
        {
            DeleteObject(g->cards[i].image);
        }
    }
    free(g->cards);
    free(g->visible);
    g->cards = NULL;
    g->visible = NULL;
    g->count = 0;
    g->capacity = 0;
    g->total = 0;
}

static RECT card_rect(const Gallery *g, int index)
{
    int x = MARGIN + (index % g->columns) * (g->card_width + GAP);
    int y = TOP - g->scroll + (index / g->columns) * (g->card_height + GAP);
    return (RECT){ x, y, x + g->card_width, y + g->card_height };
}

static RECT heart_rect(RECT card)
{
    return (RECT){ card.right - 45, card.bottom - 48, card.right - 7, card.bottom - 9 };
}

static RECT nav_rect(const Gallery *g, int button)
{
    int right = g->width - MARGIN;
    switch (button)
    {
        case SETTINGS:
            return (RECT){ right - 102, 22, right, 60 };
        case DESIGNS:
            return (RECT){ right - 222, 22, right - 112, 60 };
        case FAVORITES:
            return (RECT){ right - 358, 22, right - 242, 60 };
        default:
            return (RECT){ right - 422, 22, right - 366, 60 };
    }
}

static void wake(Gallery *g)
{
    SetTimer(g->window, TIMER, 16, NULL);
    InvalidateRect(g->window, NULL, FALSE);
}

static void set_scroll(Gallery *g, int offset)
{
    g->scroll = max(0, min(g->maximum, offset));
    g->hover = NONE;
    g->panel->gallery_scroll = g->scroll;
    SetScrollPos(g->window, SB_VERT, g->scroll, TRUE);
    g->pending = true;
}

static void scroll_to(Gallery *g, int offset, bool animate)
{
    g->target_scroll = max(0, min(g->maximum, offset));
    g->scroll_origin = g->scroll;
    g->scroll_start = animate && motion_enabled() ? GetTickCount64() : 0;
    if (!g->scroll_start)
    {
        set_scroll(g, g->target_scroll);
    }
    wake(g);
}

static void arrange(Gallery *g)
{
    RECT client;
    GetClientRect(g->window, &client);
    g->width = client.right;
    g->height = client.bottom;
    int available = max(1, g->width - MARGIN * 2);
    int minimum = g->count <= 4 ? 290 : 260;
    g->columns = max(1, min(5, (available + GAP) / (minimum + GAP)));
    g->card_width = (available + GAP) / g->columns - GAP;
    g->card_height = (g->card_width - 4) * 9 / 16 + 58;
    int rows = (g->total + g->columns - 1) / g->columns;
    int content = rows * (g->card_height + GAP) - GAP;
    int page = max(1, g->height - TOP - FOOTER);
    g->maximum = max(0, content - page);
    SCROLLINFO info = { sizeof info, SIF_RANGE | SIF_PAGE | SIF_DISABLENOSCROLL,
                        0, max(0, content - 1), (UINT)page };
    SetScrollInfo(g->window, SB_VERT, &info, TRUE);
    scroll_to(g, g->scroll, false);
}

static void filter(Gallery *g)
{
    g->total = 0;
    g->focus = NONE;
    g->hover = NONE;
    g->pressed = NONE;
    for (int i = 0; i < g->count; i++)
    {
        if (!g->panel->favorites_only || g->cards[i].favorite)
        {
            if (i == g->active)
            {
                g->focus = g->total;
            }
            g->visible[g->total++] = i;
        }
    }
    if (g->focus == NONE && g->total)
    {
        g->focus = 0;
    }
    g->start = motion_enabled() ? GetTickCount64() : 0;
    arrange(g);
}

static void ensure_focus(Gallery *g);

void gallery_refresh(HWND window)
{
    Gallery *g = (Gallery *)GetWindowLongPtrW(window, GWLP_USERDATA);
    if (!g)
    {
        return;
    }
    release_cards(g);
    g->active = NONE;
    Settings *s = g->panel->settings;
    for (int i = 0; i < SCENE_DESIGN; i++)
    {
        if (settings_scene_visible(s, i))
        {
            add_card(g, i, s->scene_seeds[i], scene_name(i));
        }
    }
    add_designs(g);
    for (int i = 0; i < SCENE_DESIGN; i++)
    {
        if (!settings_scene_visible(s, i))
        {
            continue;
        }
        size_t count = 0;
        uint32_t *seeds = settings_seed_history(s, i, &count);
        for (size_t j = count; j > 0; j--)
        {
            if (seeds[j - 1] != s->scene_seeds[i])
            {
                add_card(g, i, seeds[j - 1], scene_name(i));
            }
        }
        free(seeds);
    }
    g->visible = calloc((size_t)g->count, sizeof *g->visible);
    if (!g->visible)
    {
        release_cards(g);
    }
    g->scroll = g->panel->gallery_scroll;
    filter(g);
    if (g->active != NONE && !g->panel->favorites_only)
    {
        ensure_focus(g);
    }
}

static void ensure_focus(Gallery *g)
{
    if (g->focus < 0)
    {
        return;
    }
    g->scroll_start = 0;
    g->target_scroll = g->scroll;
    RECT rect = card_rect(g, g->focus);
    if (rect.top < TOP)
    {
        scroll_to(g, g->scroll + rect.top - TOP, false);
    }
    else if (rect.bottom > g->height - FOOTER)
    {
        scroll_to(g, g->scroll + rect.bottom - g->height + FOOTER, false);
    }
}

static void favorite(Gallery *g, int index)
{
    Card *card = &g->cards[g->visible[index]];
    WCHAR key[410];
    favorite_key(card, key);
    if (!WritePrivateProfileStringW(L"favorites", key, card->favorite ? NULL : L"1",
                                    g->panel->settings->path))
    {
        MessageBoxW(g->window, L"Could not save your favorite.", L"AsciiWisp", MB_ICONWARNING);
        return;
    }
    card->favorite = !card->favorite;
    if (g->panel->favorites_only)
    {
        filter(g);
        g->focus = min(index, g->total - 1);
        ensure_focus(g);
    }
    wake(g);
}

static void activate(Gallery *g, int target, bool heart)
{
    Panel *panel = g->panel;
    if (target == DESIGNS)
    {
        open_library(panel);
        return;
    }
    if (target == SETTINGS)
    {
        panel_browse(panel, false);
        return;
    }
    if (target == ALL || target == FAVORITES)
    {
        panel->favorites_only = target == FAVORITES;
        g->scroll = 0;
        filter(g);
        g->focus = target;
        return;
    }
    if (target < 0 || target >= g->total)
    {
        return;
    }
    g->focus = target;
    ensure_focus(g);
    if (heart)
    {
        favorite(g, target);
        return;
    }
    int index = g->visible[target];
    Card *card = &g->cards[index];
    if (!card->image && !card->failed)
    {
        card->image = thumbnail_create(panel->settings, card->scene, card->seed, card->name);
        card->failed = !card->image;
    }
    if (card->failed || index == g->active)
    {
        return;
    }
    Settings *s = panel->settings;
    if (card->scene == SCENE_DESIGN)
    {
        wcscpy_s(s->design, ARRAYSIZE(s->design), card->name);
    }
    settings_select_scene(s, card->scene);
    if (card->scene != SCENE_DESIGN && s->seed != card->seed)
    {
        settings_select_seed(s, card->seed);
    }
    g->active = index;
    g->selected = motion_enabled() ? GetTickCount64() : 0;
    panel->changed = true;
    panel->rebuild = true;
    wake(g);
}

static float progress(ULONGLONG start)
{
    if (!start)
    {
        return 1;
    }
    float t = fminf(1, (float)(GetTickCount64() - start) / 170);
    return 1 - (1 - t) * (1 - t);
}

static void label(HDC dc, HFONT font, RECT bounds, const WCHAR *text, COLORREF color, UINT flags)
{
    SelectObject(dc, font);
    SetTextColor(dc, color);
    DrawTextW(dc, text, -1, &bounds, flags | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS |
                                      DT_NOPREFIX);
}

static void paint_nav(Gallery *g, HDC dc)
{
    Panel *panel = g->panel;
    RECT title = { MARGIN, 15, g->width - 455, 66 };
    label(dc, g->heading, title, L"Library", RGB(245, 246, 249), DT_LEFT);
    const WCHAR *labels[] = { L"All", L"Favorites", L"Designs...", L"Settings" };
    for (int i = 0; i < 4; i++)
    {
        int id = ALL - i;
        RECT rect = nav_rect(g, id);
        bool current = id == (panel->favorites_only ? FAVORITES : ALL);
        bool hover = g->hover == id;
        FillRect(dc, &rect, g->pressed == id ? panel->background :
                            hover ? panel->track : panel->surface);
        if (current)
        {
            RECT line = rect;
            line.top = line.bottom - 3;
            line.right = line.left + (int)((line.right - line.left) * progress(g->start));
            FillRect(dc, &line, panel->accent);
        }
        label(dc, panel->font, rect, labels[i], current ? RGB(255, 215, 136) : RGB(232, 235, 240),
              DT_CENTER);
        if (GetFocus() == g->window && g->focus == id)
        {
            FrameRect(dc, &rect, panel->accent);
        }
    }
}

static void paint_card(Gallery *g, HDC dc, HDC source, int index, RECT rect)
{
    Panel *panel = g->panel;
    Card *card = &g->cards[g->visible[index]];
    bool selected = g->visible[index] == g->active;
    bool hover = g->hover == index;
    float lift = hover ? progress(g->highlight) : 0;
    int press = g->pressed == index ? 2 : 0;
    OffsetRect(&rect, 0, (int)(5 * (1 - progress(g->start)) - 3 * lift) + press);
    FillRect(dc, &rect, hover ? panel->track : panel->surface);
    RECT picture = { rect.left + 2, rect.top + 2, rect.right - 2, rect.bottom - 56 };
    if (card->image)
    {
        HGDIOBJ original = SelectObject(source, card->image);
        BITMAP bitmap;
        GetObjectW(card->image, sizeof bitmap, &bitmap);
        int width = picture.right - picture.left;
        int height = picture.bottom - picture.top;
        float opacity = progress(card->loaded);
        if (opacity < 1)
        {
            FillRect(dc, &picture, GetStockObject(BLACK_BRUSH));
            BLENDFUNCTION blend = { AC_SRC_OVER, 0, (BYTE)(255 * opacity), 0 };
            AlphaBlend(dc, picture.left, picture.top, width, height, source, 0, 0, bitmap.bmWidth,
                       bitmap.bmHeight, blend);
        }
        else
        {
            StretchBlt(dc, picture.left, picture.top, width, height, source, 0, 0, bitmap.bmWidth,
                       bitmap.bmHeight, SRCCOPY);
        }
        SelectObject(source, original);
        card->used = ++g->serial;
    }
    else
    {
        FillRect(dc, &picture, GetStockObject(BLACK_BRUSH));
        label(dc, g->small, picture, card->failed ? L"Unavailable" : L"Loading preview...",
              RGB(173, 180, 191), DT_CENTER);
    }
    RECT title = { rect.left + 13, rect.bottom - 53, rect.right - 50, rect.bottom - 28 };
    label(dc, panel->font, title, card->name, RGB(240, 242, 246), DT_LEFT);
    RECT subtitle = { title.left, title.bottom, title.right, rect.bottom - 5 };
    WCHAR detail[64];
    if (card->scene == SCENE_DESIGN)
    {
        bool text = !_wcsicmp(wcsrchr(card->name, L'.'), L".txt");
        wcscpy_s(detail, ARRAYSIZE(detail), text ? L"ASCII drawing" : L"Image");
    }
    else
    {
        swprintf_s(detail, ARRAYSIZE(detail), L"Seed %u", card->seed);
    }
    label(dc, g->small, subtitle, detail, RGB(174, 181, 194), DT_LEFT);
    RECT heart = heart_rect(rect);
    bool highlighted = card->favorite || (hover && g->heart);
    if (hover && g->heart)
    {
        OffsetRect(&heart, 0, (int)(-2 * lift));
    }
    label(dc, g->symbol, heart, card->favorite ? L"\u2665" : L"\u2661",
          highlighted ? RGB(255, 202, 97) : RGB(193, 201, 214), DT_CENTER);
    if (selected)
    {
        FrameRect(dc, &rect, panel->accent);
        InflateRect(&rect, -1, -1);
        FrameRect(dc, &rect, panel->accent);
        RECT badge = { rect.left + 12, rect.top + 12, rect.left + 78, rect.top + 37 };
        OffsetRect(&badge, 0, (int)(5 * (1 - progress(g->selected))));
        FillRect(dc, &badge, panel->accent);
        label(dc, g->small, badge, L"Active", RGB(24, 22, 18), DT_CENTER);
    }
    if (GetFocus() == g->window && g->focus == index && (!selected || g->keyboard_focus))
    {
        InflateRect(&rect, 3, 3);
        FrameRect(dc, &rect, GetStockObject(WHITE_BRUSH));
    }
}

static void paint(Gallery *g, HDC target)
{
    HDC dc = CreateCompatibleDC(target);
    HDC source = CreateCompatibleDC(target);
    HBITMAP buffer = CreateCompatibleBitmap(target, g->width, g->height);
    if (!dc || !source || !buffer)
    {
        DeleteDC(dc);
        DeleteDC(source);
        DeleteObject(buffer);
        return;
    }
    HGDIOBJ original = SelectObject(dc, buffer);
    RECT client = { 0, 0, g->width, g->height };
    FillRect(dc, &client, g->panel->background);
    SetBkMode(dc, TRANSPARENT);
    SetStretchBltMode(dc, HALFTONE);
    paint_nav(g, dc);
    int clip = SaveDC(dc);
    IntersectClipRect(dc, 0, TOP - 5, g->width, g->height - FOOTER + 4);
    if (!g->total)
    {
        RECT message = { MARGIN, TOP, g->width - MARGIN, g->height - FOOTER };
        const WCHAR *text = g->panel->favorites_only ? L"Open All and select a heart to save a favorite."
                                                    : L"Open Designs to restore a scene or import art.";
        label(dc, g->panel->font, message, text, RGB(200, 206, 218), DT_CENTER);
    }
    for (int i = 0; i < g->total; i++)
    {
        RECT rect = card_rect(g, i);
        if (rect.bottom > TOP && rect.top < g->height - FOOTER)
        {
            paint_card(g, dc, source, i, rect);
        }
    }
    RestoreDC(dc, clip);
    RECT footer = { MARGIN, g->height - FOOTER, g->width - MARGIN, g->height };
    WCHAR status[140];
    if (g->active >= 0)
    {
        const Card *active = &g->cards[g->active];
        if (active->scene == SCENE_DESIGN)
        {
            swprintf_s(status, ARRAYSIZE(status), L"Now showing   %ls", active->name);
        }
        else
        {
            swprintf_s(status, ARRAYSIZE(status), L"Now showing   %ls  \u00b7  Seed %u", active->name,
                       active->seed);
        }
    }
    else
    {
        wcscpy_s(status, ARRAYSIZE(status), L"No wallpaper selected");
    }
    RECT current = footer;
    current.right -= 250;
    label(dc, g->small, current, status, RGB(189, 197, 211), DT_LEFT);
    footer.left = footer.right - 235;
    label(dc, g->small, footer, L"Enter to apply     F to favorite", RGB(156, 166, 181), DT_RIGHT);
    BitBlt(target, 0, 0, g->width, g->height, dc, 0, 0, SRCCOPY);
    SelectObject(dc, original);
    DeleteObject(buffer);
    DeleteDC(source);
    DeleteDC(dc);
}

static bool load_next(Gallery *g)
{
    Card *oldest = NULL;
    int cached = 0;
    for (int i = 0; i < g->count; i++)
    {
        g->cards[i].onscreen = false;
    }
    for (int i = 0; i < g->total; i++)
    {
        RECT rect = card_rect(g, i);
        g->cards[g->visible[i]].onscreen = rect.bottom > TOP && rect.top < g->height - FOOTER;
    }
    for (int i = 0; i < g->count; i++)
    {
        Card *card = &g->cards[i];
        if (card->image)
        {
            cached++;
            if (!card->onscreen && (!oldest || card->used < oldest->used))
            {
                oldest = card;
            }
        }
    }
    for (int i = 0; i < g->total; i++)
    {
        Card *card = &g->cards[g->visible[i]];
        if (!card->onscreen || card->image || card->failed)
        {
            continue;
        }
        // Keep all visible cards, even when a large display exceeds the cache target.
        if (cached >= CACHE_LIMIT && oldest)
        {
            DeleteObject(oldest->image);
            oldest->image = NULL;
        }
        card->image = thumbnail_create(g->panel->settings, card->scene, card->seed, card->name);
        card->failed = !card->image;
        card->loaded = motion_enabled() ? GetTickCount64() : 0;
        g->last_load = card->loaded;
        card->used = ++g->serial;
        return true;
    }
    return false;
}

static int hit_test(Gallery *g, POINT point, bool *heart)
{
    *heart = false;
    for (int id = ALL; id >= SETTINGS; id--)
    {
        RECT rect = nav_rect(g, id);
        if (PtInRect(&rect, point))
        {
            return id;
        }
    }
    if (point.y < TOP || point.y >= g->height - FOOTER)
    {
        return NONE;
    }
    for (int i = 0; i < g->total; i++)
    {
        RECT rect = card_rect(g, i);
        if (PtInRect(&rect, point))
        {
            RECT button = heart_rect(rect);
            *heart = PtInRect(&button, point);
            return i;
        }
    }
    return NONE;
}

static void keyboard(Gallery *g, WPARAM key)
{
    g->keyboard_focus = true;
    if (key == VK_ESCAPE)
    {
        PostMessageW(g->panel->window, WM_CLOSE, 0, 0);
        return;
    }
    if (key == VK_RETURN || key == VK_SPACE || key == 'F')
    {
        if (key != 'F' || g->focus >= 0)
        {
            activate(g, g->focus, key == 'F');
        }
        return;
    }
    if (key == VK_TAB)
    {
        int position = g->focus < 0 ? ALL - g->focus : 4 + g->focus;
        int direction = GetKeyState(VK_SHIFT) < 0 ? -1 : 1;
        int count = 4 + g->total;
        position = (position + direction + count) % count;
        g->focus = position < 4 ? ALL - position : position - 4;
    }
    else if (g->total)
    {
        int index = max(0, g->focus);
        switch (key)
        {
            case VK_HOME:
                index = 0;
                break;
            case VK_END:
                index = g->total - 1;
                break;
            case VK_LEFT:
                index--;
                break;
            case VK_RIGHT:
                index++;
                break;
            case VK_UP:
                index -= g->columns;
                break;
            case VK_DOWN:
                index += g->columns;
                break;
            case VK_PRIOR:
            case VK_NEXT:
                index += (key == VK_PRIOR ? -1 : 1) * g->columns *
                         max(1, (g->height - TOP - FOOTER) / (g->card_height + GAP));
                break;
            default:
                return;
        }
        g->focus = max(0, min(index, g->total - 1));
    }
    ensure_focus(g);
    InvalidateRect(g->window, NULL, FALSE);
}

static LRESULT CALLBACK gallery_proc(HWND window, UINT msg, WPARAM wp, LPARAM lp)
{
    Gallery *g = (Gallery *)GetWindowLongPtrW(window, GWLP_USERDATA);
    if (msg == WM_NCCREATE)
    {
        const CREATESTRUCTW *create = (const CREATESTRUCTW *)lp;
        g = calloc(1, sizeof *g);
        if (!g)
        {
            return FALSE;
        }
        g->panel = create->lpCreateParams;
        g->window = window;
        SetWindowLongPtrW(window, GWLP_USERDATA, (LONG_PTR)g);
    }
    if (!g)
    {
        return DefWindowProcW(window, msg, wp, lp);
    }
    switch (msg)
    {
        case WM_SIZE:
            if (g->panel->browsing)
            {
                arrange(g);
            }
            return 0;
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT:
        {
            PAINTSTRUCT ps;
            HDC dc = BeginPaint(window, &ps);
            paint(g, dc);
            EndPaint(window, &ps);
            return 0;
        }
        case WM_PRINTCLIENT:
            paint(g, (HDC)wp);
            return 0;
        case WM_TIMER:
        {
            if (g->scroll_start)
            {
                float t = progress(g->scroll_start);
                set_scroll(g, g->scroll_origin + (int)roundf((g->target_scroll - g->scroll_origin) * t));
                if (t >= 1)
                {
                    g->scroll_start = 0;
                }
            }
            if (g->pending)
            {
                g->pending = load_next(g);
            }
            if (!g->pending && progress(g->start) >= 1 && progress(g->highlight) >= 1 &&
                progress(g->selected) >= 1 && progress(g->last_load) >= 1)
            {
                KillTimer(window, TIMER);
            }
            InvalidateRect(window, NULL, FALSE);
            return 0;
        }
        case WM_MOUSEMOVE:
        case WM_LBUTTONDOWN:
        case WM_LBUTTONUP:
        {
            POINT point = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
            bool heart;
            int target = hit_test(g, point, &heart);
            if (msg == WM_LBUTTONDOWN)
            {
                g->keyboard_focus = false;
                SetFocus(window);
                SetCapture(window);
                g->pressed = target;
                g->pressed_heart = heart;
                InvalidateRect(window, NULL, FALSE);
            }
            else if (msg == WM_LBUTTONUP)
            {
                bool clicked = target == g->pressed && heart == g->pressed_heart;
                ReleaseCapture();
                if (clicked)
                {
                    activate(g, target, heart);
                }
                return 0;
            }
            if (target != g->hover || heart != g->heart)
            {
                TRACKMOUSEEVENT tracking = { sizeof tracking, TME_LEAVE, window, 0 };
                TrackMouseEvent(&tracking);
                g->hover = target;
                g->heart = heart;
                g->highlight = motion_enabled() ? GetTickCount64() : 0;
                wake(g);
            }
            return 0;
        }
        case WM_CAPTURECHANGED:
            g->pressed = NONE;
            InvalidateRect(window, NULL, FALSE);
            return 0;
        case WM_MOUSELEAVE:
            g->hover = NONE;
            InvalidateRect(window, NULL, FALSE);
            return 0;
        case WM_SETCURSOR:
            if (LOWORD(lp) == HTCLIENT && g->hover != NONE)
            {
                SetCursor(LoadCursorW(NULL, IDC_HAND));
                return TRUE;
            }
            break;
        case WM_MOUSEWHEEL:
            g->wheel += GET_WHEEL_DELTA_WPARAM(wp);
            scroll_to(g, g->target_scroll - (g->wheel / WHEEL_DELTA) * 110, true);
            g->wheel %= WHEEL_DELTA;
            return 0;
        case WM_VSCROLL:
        {
            int offset = g->scroll;
            switch (LOWORD(wp))
            {
                case SB_LINEUP:
                    offset -= 48;
                    break;
                case SB_LINEDOWN:
                    offset += 48;
                    break;
                case SB_PAGEUP:
                    offset -= g->height - TOP - FOOTER;
                    break;
                case SB_PAGEDOWN:
                    offset += g->height - TOP - FOOTER;
                    break;
                case SB_THUMBTRACK:
                case SB_THUMBPOSITION:
                {
                    SCROLLINFO info = { sizeof info, SIF_TRACKPOS };
                    GetScrollInfo(window, SB_VERT, &info);
                    offset = info.nTrackPos;
                    break;
                }
            }
            scroll_to(g, offset, false);
            return 0;
        }
        case WM_KEYDOWN:
            keyboard(g, wp);
            return 0;
        case WM_SETFOCUS:
        case WM_KILLFOCUS:
            InvalidateRect(window, NULL, FALSE);
            return 0;
        case WM_SHOWWINDOW:
            if (!wp)
            {
                KillTimer(window, TIMER);
                release_cards(g);
            }
            return 0;
        case WM_NCDESTROY:
            release_cards(g);
            DeleteObject(g->heading);
            DeleteObject(g->small);
            DeleteObject(g->symbol);
            free(g);
            SetWindowLongPtrW(window, GWLP_USERDATA, 0);
            break;
    }
    return DefWindowProcW(window, msg, wp, lp);
}

HWND gallery_create(Panel *panel)
{
    HINSTANCE instance = (HINSTANCE)GetWindowLongPtrW(panel->window, GWLP_HINSTANCE);
    WNDCLASSW cls = { 0 };
    cls.hInstance = instance;
    cls.lpszClassName = L"AsciiWispGallery";
    cls.lpfnWndProc = gallery_proc;
    cls.hCursor = LoadCursorW(NULL, IDC_ARROW);
    if (!RegisterClassW(&cls) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
    {
        return NULL;
    }
    HWND window = CreateWindowW(cls.lpszClassName, L"Library", WS_CHILD | WS_VSCROLL, 0, 0, 0, 0,
                                panel->window, NULL, instance, panel);
    if (!window)
    {
        return NULL;
    }
    Gallery *g = (Gallery *)GetWindowLongPtrW(window, GWLP_USERDATA);
    SetWindowTheme(window, L"DarkMode_Explorer", NULL);
    g->heading = CreateFontW(-27, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0,
                             CLEARTYPE_QUALITY, 0, L"Segoe UI");
    g->small = CreateFontW(-15, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0,
                           CLEARTYPE_QUALITY, 0, L"Segoe UI");
    g->symbol = CreateFontW(-23, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0,
                            CLEARTYPE_QUALITY, 0, L"Segoe UI Symbol");
    return window;
}
