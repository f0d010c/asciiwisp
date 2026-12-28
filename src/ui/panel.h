#ifndef PANEL_H
#define PANEL_H
#include "config/settings.h"
#include "render/renderer_backend.h"
#include <windows.h>
#include <stdbool.h>

typedef struct
{
    HWND window;
    HWND gallery;
    HWND back;
    bool browsing;
    bool favorites_only;
    int gallery_scroll;
    ULONGLONG tab_start;
    HWND hovered_button;
    HWND host;
    HWND appearance_tab;
    HWND advanced_tab;
    bool advanced;
    HWND scene_label;
    HWND scene_combo;
    HWND library;
    HWND design_label;
    HWND theme_combo;
    HWND density_combo;
    HWND fps_combo;
    HWND partial_combo;
    HWND season_combo;
    HWND seasonal;
    HWND startup;
    HWND slider[4];
    HWND value[4];
    HWND slider_label[4];
    HWND done;
    HWND regenerate;
    HWND preview_label;
    HWND caption;
    HWND theme_label;
    HWND density_label;
    HWND fps_label;
    HWND partial_label;
    HWND cycle_label;
    HWND seed_label;
    HWND seed_combo;
    HWND preview_toggle;
    HWND static_toggle;
    HWND presets_button;
    HWND renderer_label;
    HWND renderer_combo;
    HFONT font;
    HBRUSH background;
    HBRUSH surface;
    HBRUSH accent;
    HBRUSH track;
    Settings *settings;
    bool changed;
    bool rebuild;
    bool close_requested;
    int layout_scene;
    bool layout_preview;
    int compact_width;
    int preview_width;
    RendererBackend requested_renderer;
    int history_scene;
    uint32_t history_seed;
} Panel;

bool panel_open(Panel *panel, Settings *settings, HINSTANCE instance);
void panel_sync(Panel *panel);
void panel_browse(Panel *panel, bool browse);
bool motion_enabled(void);
void open_library(Panel *panel);
void style_checkbox(Panel *panel, HWND window);
void panel_close(Panel *panel);
#endif
