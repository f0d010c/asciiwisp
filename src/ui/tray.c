#include "app/application.h"
#include "resource.h"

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

static const UINT rate_ids[SETTINGS_FPS_COUNT] = { ID_FPS30, ID_FPS60, ID_FPS120, ID_FPS180 };
static const WCHAR *const theme_names[] = { L"Autumn gold", L"Emerald", L"Moonlight" };

void tray_add(Application *application)
{
    ZeroMemory(&application->icon, sizeof application->icon);
    application->icon.cbSize = sizeof application->icon;
    application->icon.hWnd = application->controller;
    application->icon.uID = 1;
    application->icon.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    application->icon.uCallbackMessage = TRAY_MESSAGE;
    application->icon.hIcon =
        (HICON)LoadImageW(application->instance, MAKEINTRESOURCEW(IDI_ASCII_TREE), IMAGE_ICON,
                          GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_SHARED);
    wcscpy_s(application->icon.szTip, 128, L"AsciiWisp");
    application->tray_added = Shell_NotifyIconW(NIM_ADD, &application->icon) != 0;
}

void tray_tip(Application *application, const WCHAR *state)
{
    if (!application->tray_added)
    {
        return;
    }
    application->icon.uFlags = NIF_TIP;
    swprintf(application->icon.szTip, 128, L"AsciiWisp | %ls | %ls | %ls",
             renderer_backend_name(renderer_backend_current()),
             scene_name(application->settings.scene), state);
    Shell_NotifyIconW(NIM_MODIFY, &application->icon);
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
    if (id >= ID_AUTUMN && id <= ID_MOON)
    {
        application->settings.theme = (int)(id - ID_AUTUMN);
        settings_select_scene(&application->settings, SCENE_FOREST);
        application->rebuild = true;
        settings_save(&application->settings);
        if (application->panel.window)
        {
            application->panel_rebuild = true;
            panel_sync(&application->panel);
        }
        return;
    }
    if (id >= ID_DENSE && id <= ID_SOFT)
    {
        settings_select_density(&application->settings, (int)(id - ID_DENSE));
        application->rebuild = true;
        settings_save(&application->settings);
        return;
    }
    for (int i = 0; i < SETTINGS_FPS_COUNT; i++)
    {
        if (id == rate_ids[i])
        {
            application->settings.fps = settings_frame_rates[i];
            settings_save(&application->settings);
            return;
        }
    }
    switch (id)
    {
        case ID_SETTINGS:
            application->panel_requested = true;
            return;
        case ID_RENDERER_OPENGL:
        case ID_RENDERER_D3D11:
            application_request_renderer(application, (RendererBackend)(id - ID_RENDERER_OPENGL),
                                         application->panel.window != NULL);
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
        case ID_REGENERATE:
            settings_regenerate(&application->settings);
            application->rebuild = true;
            break;
        case ID_STARTUP:
            if (!settings_set_startup(!settings_startup_enabled()))
            {
                MessageBoxW(application->controller, L"Unable to change startup setting.",
                            L"AsciiWisp", MB_ICONWARNING);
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
    if (application->panel.window)
    {
        application->panel_rebuild |= application->rebuild;
        panel_sync(&application->panel);
    }
}

void tray_show_menu(Application *application)
{
    HMENU menus[6];
    for (size_t i = 0; i < ARRAYSIZE(menus); i++)
    {
        menus[i] = CreatePopupMenu();
        if (!menus[i])
        {
            while (i > 0)
            {
                DestroyMenu(menus[--i]);
            }
            return;
        }
    }
    HMENU menu = menus[0], themes = menus[1], rates = menus[2];
    HMENU density = menus[3], scenes = menus[4], renderers = menus[5];
    AppendMenuW(menu, MF_STRING, ID_SETTINGS, L"Open AsciiWisp...");
    WCHAR path[MAX_PATH];
    for (int i = 0; i < RENDERER_BACKEND_COUNT; i++)
    {
        RendererBackend backend = (RendererBackend)i;
        UINT flags = MF_STRING | (renderer_backend_path(backend, path) ? 0 : MF_GRAYED);
        AppendMenuW(renderers, flags, ID_RENDERER_OPENGL + i, renderer_backend_name(backend));
    }
    CheckMenuRadioItem(renderers, ID_RENDERER_OPENGL, ID_RENDERER_D3D11,
                       ID_RENDERER_OPENGL + renderer_backend_current(), MF_BYCOMMAND);
    AppendMenuW(menu, MF_POPUP, (UINT_PTR)renderers, L"Renderer");
    AppendMenuW(menu, MF_STRING | (application->settings.scene == SCENE_DESIGN ? MF_GRAYED : 0),
                ID_PAUSE,
                application->settings.static_mode ? L"Resume animation" : L"Static wallpaper");
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    for (int i = 0; i < SCENE_DESIGN; i++)
    {
        if (!settings_scene_visible(&application->settings, i))
        {
            continue;
        }
        AppendMenuW(scenes, MF_STRING | (application->settings.scene == i ? MF_CHECKED : 0),
                    ID_SCENE_BASE + i, scene_name(i));
    }
    if (GetMenuItemCount(scenes))
    {
        AppendMenuW(menu, MF_POPUP, (UINT_PTR)scenes, L"Scenes");
    }
    else
    {
        DestroyMenu(scenes);
    }
    for (int i = 0; i < (int)ARRAYSIZE(theme_names); i++)
    {
        AppendMenuW(themes, MF_STRING | (application->settings.theme == i ? MF_CHECKED : 0),
                    ID_AUTUMN + i, theme_names[i]);
    }
    if (application->settings.scene == SCENE_FOREST)
    {
        AppendMenuW(menu, MF_POPUP, (UINT_PTR)themes, L"Forest colors");
    }
    else
    {
        DestroyMenu(themes);
    }
    if (application->settings.scene != SCENE_DESIGN)
    {
        AppendMenuW(menu, MF_STRING, ID_REGENERATE, L"Regenerate scene");
    }
    for (int i = 0; i < SETTINGS_FPS_COUNT; i++)
    {
        WCHAR label[24];
        swprintf(label, ARRAYSIZE(label), L"%d FPS", settings_frame_rates[i]);
        AppendMenuW(rates,
                    MF_STRING |
                        (application->settings.fps == settings_frame_rates[i] ? MF_CHECKED : 0),
                    rate_ids[i], label);
    }
    AppendMenuW(menu, MF_POPUP, (UINT_PTR)rates, L"Maximum frame rate");
    for (int i = 0; i < SETTINGS_DENSITY_COUNT; i++)
    {
        AppendMenuW(density, MF_STRING, ID_DENSE + i, settings_densities[i].label);
    }
    AppendMenuW(menu, MF_POPUP | (application->settings.scene == SCENE_DESIGN ? MF_GRAYED : 0),
                (UINT_PTR)density, L"Character density");
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(menu, MF_STRING | (settings_startup_enabled() ? MF_CHECKED : 0), ID_STARTUP,
                L"Start with Windows");
    AppendMenuW(menu, MF_STRING, ID_RELOAD, L"Reload settings.ini");
    AppendMenuW(menu, MF_STRING, ID_QUIT,
                application->emergency_hotkey ? L"Exit wallpaper (Ctrl+Alt+Shift+G)"
                                              : L"Exit wallpaper");
    POINT point;
    GetCursorPos(&point);
    SetForegroundWindow(application->controller);
    UINT chosen = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, point.x, point.y, 0,
                                 application->controller, NULL);
    DestroyMenu(menu);
    PostMessageW(application->controller, WM_NULL, 0, 0);
    if (chosen)
    {
        tray_command(application, chosen);
    }
}

void tray_remove(Application *application)
{
    if (application->tray_added)
    {
        Shell_NotifyIconW(NIM_DELETE, &application->icon);
    }
}
