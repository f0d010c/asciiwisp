#ifndef SETTINGS_H
#define SETTINGS_H
#include <windows.h>
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include "scene.h"
typedef struct {
    int fps,partial_fps,cell_width,cell_height,theme,scene,idle_seconds,season_minutes;
    bool seasonal,show_preview,static_mode;
    float wind,glow,brightness,mouse;
    uint32_t seed,scene_seeds[SCENE_COUNT];
    WCHAR path[MAX_PATH];
} Settings;
void settings_load(Settings *);
void settings_save(const Settings *);
bool settings_save_preset(const Settings *,const WCHAR *path);
bool settings_load_preset(Settings *,const WCHAR *path);
void settings_presets_dir(WCHAR path[MAX_PATH]);
void settings_select_scene(Settings *,int);
void settings_select_seed(Settings *,uint32_t);
void settings_regenerate(Settings *);
uint32_t *settings_seed_history(const Settings *,int,size_t *count);
bool settings_startup_enabled(void);
bool settings_set_startup(bool enabled);
void settings_exe_dir(WCHAR path[MAX_PATH]);
#endif
