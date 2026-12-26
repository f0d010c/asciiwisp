#ifndef SETTINGS_H
#define SETTINGS_H
#include <windows.h>
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include "scene/scene.h"

typedef struct
{
    int fps;
    int partial_fps;
    int cell_width;
    int cell_height;
    int theme;
    int scene;
    unsigned hidden_scenes;
    int idle_seconds;
    int season_minutes;
    bool seasonal;
    bool show_preview;
    bool static_mode;
    float wind;
    float glow;
    float brightness;
    float mouse;
    uint32_t seed;
    uint32_t scene_seeds[SCENE_COUNT];
    bool design_fit;
    WCHAR design[101];
    WCHAR path[MAX_PATH];
} Settings;

typedef struct
{
    int width;
    int height;
    const WCHAR *label;
} DensityPreset;

enum
{
    SETTINGS_DENSITY_COUNT = 3,
    SETTINGS_FPS_COUNT = 4
};

extern const DensityPreset settings_densities[SETTINGS_DENSITY_COUNT];
extern const int settings_frame_rates[SETTINGS_FPS_COUNT];
int settings_density_index(const Settings *settings);
void settings_select_density(Settings *settings, int index);

void settings_load(Settings *settings);
bool settings_save(const Settings *settings);
bool settings_save_preset(const Settings *settings, const WCHAR *path);
bool settings_load_preset(Settings *settings, const WCHAR *path);
void settings_presets_dir(WCHAR path[MAX_PATH]);
bool settings_scene_visible(const Settings *settings, int scene);
int settings_fallback_scene(const Settings *settings);
void settings_select_scene(Settings *settings, int scene);
void settings_select_seed(Settings *settings, uint32_t seed);
void settings_regenerate(Settings *settings);
uint32_t *settings_seed_history(const Settings *settings, int scene, size_t *count);
bool settings_startup_enabled(void);
bool settings_set_startup(bool enabled);
void settings_exe_dir(WCHAR path[MAX_PATH]);
#endif
