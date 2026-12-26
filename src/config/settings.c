#include "settings.h"
#include "scene/design.h"
#include "scene/scene.h"
#include <wchar.h>
#include <stdlib.h>
#include <stdio.h>
#include <errno.h>

const DensityPreset settings_densities[SETTINGS_DENSITY_COUNT] = {
    { 7, 11, L"Fine characters" }, { 9, 13, L"Normal characters" }, { 12, 18, L"Large characters" }
};

const int settings_frame_rates[SETTINGS_FPS_COUNT] = { 30, 60, 120, 180 };

int settings_density_index(const Settings *settings)
{
    for (int i = 0; i < SETTINGS_DENSITY_COUNT; i++)
    {
        if (settings->cell_width == settings_densities[i].width &&
            settings->cell_height == settings_densities[i].height)
        {
            return i;
        }
    }
    return SETTINGS_DENSITY_COUNT;
}

void settings_select_density(Settings *settings, int index)
{
    if (index >= 0 && index < SETTINGS_DENSITY_COUNT)
    {
        settings->cell_width = settings_densities[index].width;
        settings->cell_height = settings_densities[index].height;
    }
}

static int clampi(int value, int lo, int hi)
{
    return value < lo ? lo : value > hi ? hi : value;
}

void settings_exe_dir(WCHAR path[MAX_PATH])
{
    GetModuleFileNameW(NULL, path, MAX_PATH);
    WCHAR *slash = wcsrchr(path, L'\\');
    if (slash)
    {
        *slash = 0;
    }
}

static int read_i(const Settings *settings, const WCHAR *key, int fallback, int lo, int hi)
{
    return clampi((int)GetPrivateProfileIntW(L"wallpaper", key, fallback, settings->path), lo, hi);
}

static bool write_i(const WCHAR *path, const WCHAR *key, int value)
{
    WCHAR text[32];
    swprintf(text, 32, L"%d", value);
    return WritePrivateProfileStringW(L"wallpaper", key, text, path) != 0;
}

static void history_path(const Settings *settings, WCHAR path[MAX_PATH])
{
    wcscpy_s(path, MAX_PATH, settings->path);
    WCHAR *slash = wcsrchr(path, L'\\');
    if (slash)
    {
        wcscpy_s(slash + 1, MAX_PATH - (size_t)(slash + 1 - path), L"seed_history.txt");
    }
}

uint32_t *settings_seed_history(const Settings *settings, int scene, size_t *count)
{
    *count = 0;
    size_t capacity = 0;
    uint32_t *values = NULL;
    WCHAR path[MAX_PATH];
    history_path(settings, path);
    FILE *file = _wfopen(path, L"r");
    if (!file)
    {
        return NULL;
    }
    int id;
    unsigned value;
    char line[96];
    while (fgets(line, sizeof line, file))
    {
        if (sscanf(line, "%d %u", &id, &value) != 2 || id != scene_file_id(scene))
        {
            continue;
        }
        bool duplicate = false;
        for (size_t i = 0; i < *count; i++)
        {
            if (values[i] == value)
            {
                duplicate = true;
                break;
            }
        }
        if (duplicate)
        {
            continue;
        }
        if (*count == capacity)
        {
            size_t next = capacity ? capacity * 2 : 32;
            uint32_t *expanded = realloc(values, next * sizeof *values);
            if (!expanded)
            {
                break;
            }
            values = expanded;
            capacity = next;
        }
        values[(*count)++] = (uint32_t)value;
    }
    fclose(file);
    return values;
}

static void record_seed(const Settings *settings, int scene, uint32_t seed)
{
    WCHAR path[MAX_PATH];
    history_path(settings, path);
    FILE *file = _wfopen(path, L"a+");
    if (!file)
    {
        return;
    }
    rewind(file);
    char line[96];
    int id;
    unsigned value;
    while (fgets(line, sizeof line, file))
    {
        if (sscanf(line, "%d %u", &id, &value) == 2 && id == scene_file_id(scene) && value == seed)
        {
            fclose(file);
            return;
        }
    }
    fprintf(file, "%d %u\n", scene_file_id(scene), seed);
    fclose(file);
}

void settings_select_seed(Settings *settings, uint32_t seed)
{
    record_seed(settings, settings->scene, settings->seed);
    settings->seed = seed;
    settings->scene_seeds[settings->scene] = seed;
    record_seed(settings, settings->scene, seed);
}

bool settings_scene_visible(const Settings *settings, int scene)
{
    return scene >= 0 && scene < SCENE_DESIGN &&
           !(settings->hidden_scenes & (1u << scene_file_id(scene)));
}

int settings_fallback_scene(const Settings *settings)
{
    for (int i = 0; i < SCENE_DESIGN; i++)
    {
        if (settings_scene_visible(settings, i))
        {
            return i;
        }
    }
    return SCENE_DESIGN;
}

void settings_select_scene(Settings *settings, int scene)
{
    if (scene != SCENE_DESIGN && !settings_scene_visible(settings, scene))
    {
        return;
    }
    record_seed(settings, settings->scene, settings->seed);
    settings->scene_seeds[settings->scene] = settings->seed;
    settings->scene = scene;
    settings->seed = settings->scene_seeds[scene];
    record_seed(settings, scene, settings->seed);
}

void settings_regenerate(Settings *settings)
{
    LARGE_INTEGER timestamp;
    QueryPerformanceCounter(&timestamp);
    uint32_t seed =
        (uint32_t)timestamp.QuadPart ^ (uint32_t)(timestamp.QuadPart >> 32) ^ settings->seed;
    seed ^= seed << 13;
    seed ^= seed >> 17;
    seed ^= seed << 5;
    if (seed == settings->seed)
    {
        seed += 0x9e3779b9u;
    }
    settings_select_seed(settings, seed);
}

typedef enum
{
    SETTING_INTEGER,
    SETTING_SCENE,
    SETTING_PERCENT,
    SETTING_TOGGLE
} SettingType;

typedef struct
{
    const WCHAR *key;
    size_t offset;
    SettingType type;
    int default_value;
    int minimum;
    int maximum;
    bool required_in_preset;
} SettingField;

// One definition per INI field supplies defaults, limits, and its storage type.
static const SettingField setting_fields[] = {
    { L"fps", offsetof(Settings, fps), SETTING_INTEGER, 180, 15, 240, true },
    { L"partial_fps", offsetof(Settings, partial_fps), SETTING_INTEGER, 60, 10, 120, false },
    { L"cell_width", offsetof(Settings, cell_width), SETTING_INTEGER, 9, 6, 24, true },
    { L"cell_height", offsetof(Settings, cell_height), SETTING_INTEGER, 13, 9, 36, true },
    { L"theme", offsetof(Settings, theme), SETTING_INTEGER, 0, 0, 2, false },
    { L"scene", offsetof(Settings, scene), SETTING_SCENE, 0, 0, 10, true },
    { L"wind_percent", offsetof(Settings, wind), SETTING_PERCENT, 100, 0, 250, false },
    { L"glow_percent", offsetof(Settings, glow), SETTING_PERCENT, 80, 0, 200, false },
    { L"brightness_percent", offsetof(Settings, brightness), SETTING_PERCENT, 110, 20, 180, false },
    { L"idle_seconds", offsetof(Settings, idle_seconds), SETTING_INTEGER, 300, 0, 3600, false },
    { L"mouse_percent", offsetof(Settings, mouse), SETTING_PERCENT, 65, 0, 200, false },
    { L"seasonal", offsetof(Settings, seasonal), SETTING_TOGGLE, 1, 0, 1, false },
    { L"season_minutes", offsetof(Settings, season_minutes), SETTING_INTEGER, 20, 1, 120, false },
    { L"show_preview", offsetof(Settings, show_preview), SETTING_TOGGLE, 0, 0, 1, false },
    { L"design_fit", offsetof(Settings, design_fit), SETTING_TOGGLE, 0, 0, 1, false },
    { L"static_mode", offsetof(Settings, static_mode), SETTING_TOGGLE, 0, 0, 1, false }
};

static void read_values(Settings *settings)
{
    for (size_t i = 0; i < ARRAYSIZE(setting_fields); i++)
    {
        const SettingField *field = &setting_fields[i];
        void *member = (unsigned char *)settings + field->offset;
        int value =
            read_i(settings, field->key, field->default_value, field->minimum, field->maximum);

        switch (field->type)
        {
            case SETTING_INTEGER:
                *(int *)member = value;
                break;
            case SETTING_SCENE:
                settings->scene = scene_from_file_id(value);
                break;
            case SETTING_PERCENT:
                *(float *)member = (float)value / 100;
                break;
            case SETTING_TOGGLE:
                *(bool *)member = value != 0;
                break;
        }
    }

    GetPrivateProfileStringW(L"wallpaper", L"design", L"", settings->design,
                             ARRAYSIZE(settings->design), settings->path);
    WCHAR path[MAX_PATH];
    if (!design_path(settings->design, path) || GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES)
    {
        settings->design[0] = 0;
    }
    bool valid_design = settings->scene == SCENE_DESIGN && settings->design[0];
    if (!valid_design && !settings_scene_visible(settings, settings->scene))
    {
        settings->scene = settings_fallback_scene(settings);
    }
    uint32_t legacy =
        (uint32_t)GetPrivateProfileIntW(L"wallpaper", L"seed", 182704, settings->path);
    for (int i = 0; i < SCENE_COUNT; i++)
    {
        WCHAR key[24];
        swprintf(key, 24, L"seed_%d", scene_file_id(i));
        settings->scene_seeds[i] =
            (uint32_t)GetPrivateProfileIntW(L"wallpaper", key, legacy, settings->path);
    }
    settings->seed = settings->scene_seeds[settings->scene];
}

void settings_load(Settings *settings)
{
    ZeroMemory(settings, sizeof *settings);
    settings_exe_dir(settings->path);
    wcscat_s(settings->path, MAX_PATH, L"\\settings.ini");
    settings->hidden_scenes =
        GetPrivateProfileIntW(L"library", L"hidden_scenes", 0, settings->path);
    read_values(settings);
    record_seed(settings, settings->scene, settings->seed);
}

static bool write_values(const Settings *settings, const WCHAR *path)
{
    bool ok = true;
    for (size_t i = 0; i < ARRAYSIZE(setting_fields); i++)
    {
        const SettingField *field = &setting_fields[i];
        const void *member = (const unsigned char *)settings + field->offset;
        int value = 0;
        switch (field->type)
        {
            case SETTING_INTEGER:
                value = *(const int *)member;
                break;
            case SETTING_SCENE:
                value = scene_file_id(settings->scene);
                break;
            case SETTING_PERCENT:
                value = (int)(*(const float *)member * 100 + .5f);
                break;
            case SETTING_TOGGLE:
                value = *(const bool *)member ? 1 : 0;
                break;
        }
        ok &= write_i(path, field->key, value);
    }

    for (int i = 0; i < SCENE_COUNT; i++)
    {
        WCHAR key[24], value[32];
        swprintf(key, 24, L"seed_%d", scene_file_id(i));
        swprintf(value, 32, L"%u",
                 i == settings->scene ? settings->seed : settings->scene_seeds[i]);
        ok &= WritePrivateProfileStringW(L"wallpaper", key, value, path) != 0;
    }
    ok &= WritePrivateProfileStringW(L"wallpaper", L"design", settings->design, path);
    WCHAR seed[32];
    swprintf(seed, 32, L"%u", settings->seed);
    ok &= WritePrivateProfileStringW(L"wallpaper", L"seed", seed, path) != 0;
    return ok;
}

bool settings_save(const Settings *settings)
{
    bool ok = write_values(settings, settings->path);
    WCHAR value[24];
    swprintf(value, ARRAYSIZE(value), L"%u", settings->hidden_scenes);
    return WritePrivateProfileStringW(L"library", L"hidden_scenes", value, settings->path) && ok;
}

bool settings_save_preset(const Settings *settings, const WCHAR *path)
{
    if (!path || !*path)
    {
        return false;
    }
    bool ok = write_values(settings, path);
    if (ok)
    {
        ok = WritePrivateProfileStringW(L"preset", L"format", L"AsciiWisp 1", path) != 0;
    }
    return ok;
}

static bool has_integer(const WCHAR *path, const WCHAR *key, unsigned long minimum,
                        unsigned long maximum)
{
    WCHAR text[48], *end = NULL;
    if (!GetPrivateProfileStringW(L"wallpaper", key, L"", text, 48, path))
    {
        return false;
    }
    errno = 0;
    unsigned long value = wcstoul(text, &end, 10);
    return text[0] != L'-' && errno != ERANGE && end != text && *end == 0 && value >= minimum &&
           value <= maximum;
}

bool settings_load_preset(Settings *settings, const WCHAR *path)
{
    DWORD attributes = GetFileAttributesW(path);
    if (attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_DIRECTORY))
    {
        return false;
    }
    for (size_t i = 0; i < ARRAYSIZE(setting_fields); i++)
    {
        const SettingField *field = &setting_fields[i];
        if (field->required_in_preset &&
            !has_integer(path, field->key, field->minimum, field->maximum))
        {
            return false;
        }
    }
    if (!has_integer(path, L"seed", 0, UINT32_MAX))
    {
        return false;
    }
    Settings loaded = *settings;
    wcscpy_s(loaded.path, MAX_PATH, path);
    int scene = scene_from_file_id(GetPrivateProfileIntW(L"wallpaper", L"scene", 0, path));
    read_values(&loaded);
    if (loaded.scene != scene)
    {
        return false;
    }
    wcscpy_s(loaded.path, MAX_PATH, settings->path);
    record_seed(settings, settings->scene, settings->seed);
    *settings = loaded;
    for (int i = 0; i < SCENE_COUNT; i++)
    {
        record_seed(settings, i, settings->scene_seeds[i]);
    }
    return true;
}

void settings_presets_dir(WCHAR path[MAX_PATH])
{
    WCHAR exe[MAX_PATH], candidate[MAX_PATH], cmake[MAX_PATH];
    settings_exe_dir(exe);
    swprintf(candidate, MAX_PATH, L"%ls\\..\\..\\CMakeLists.txt", exe);
    if (GetFullPathNameW(candidate, MAX_PATH, cmake, NULL) &&
        GetFileAttributesW(cmake) != INVALID_FILE_ATTRIBUTES)
    {
        swprintf(candidate, MAX_PATH, L"%ls\\..\\..\\presets", exe);
        if (!GetFullPathNameW(candidate, MAX_PATH, path, NULL))
        {
            path[0] = 0;
        }
    }
    else
    {
        swprintf(path, MAX_PATH, L"%ls\\presets", exe);
    }
    if (path[0])
    {
        CreateDirectoryW(path, NULL);
    }
}

static const WCHAR *run_key = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
static const WCHAR *run_name = L"AsciiWallpaperEngine";

bool settings_startup_enabled(void)
{
    HKEY key;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, run_key, 0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS)
    {
        return false;
    }
    LONG result = RegQueryValueExW(key, run_name, NULL, NULL, NULL, NULL);
    RegCloseKey(key);
    return result == ERROR_SUCCESS;
}

bool settings_set_startup(bool enabled)
{
    HKEY key;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, run_key, 0, KEY_SET_VALUE, &key) != ERROR_SUCCESS)
    {
        return false;
    }
    LONG result;
    if (enabled)
    {
        WCHAR exe[MAX_PATH], command[MAX_PATH + 40];
        GetModuleFileNameW(NULL, exe, MAX_PATH);
        swprintf(command, MAX_PATH + 40, L"\"%ls\" --wallpaper", exe);
        result = RegSetValueExW(key, run_name, 0, REG_SZ, (const BYTE *)command,
                                (DWORD)((wcslen(command) + 1) * sizeof(WCHAR)));
    }
    else
    {
        result = RegDeleteValueW(key, run_name);
    }
    RegCloseKey(key);
    return result == ERROR_SUCCESS || (!enabled && result == ERROR_FILE_NOT_FOUND);
}
