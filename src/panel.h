#ifndef PANEL_H
#define PANEL_H
#include "settings.h"
#include "renderer_backend.h"
#include <windows.h>
#include <stdbool.h>

typedef struct {
    HWND window,host,scene_combo,theme_combo,density_combo,fps_combo,partial_combo,season_combo,seasonal,startup;
    HWND slider[4],value[4],slider_label[4],done,regenerate,preview_label,caption;
    HWND theme_label,density_label,fps_label,partial_label,cycle_label,startup_label,seed_label,seed_combo,preview_toggle,static_toggle,presets_button;
    HWND renderer_label,renderer_combo;
    HFONT font,title_font;
    HBRUSH background,surface,accent,track;
    Settings *settings;
    bool changed,rebuild,close_requested;
    RendererBackend requested_renderer;
    int history_scene;
    uint32_t history_seed;
} Panel;

bool panel_open(Panel *,Settings *,HINSTANCE);
void panel_sync(Panel *);
void panel_close(Panel *);
#endif
