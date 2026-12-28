#ifndef DESIGN_H
#define DESIGN_H
#include "config/settings.h"

bool design_supported(const WCHAR *name);
bool design_folder(WCHAR folder[MAX_PATH]);
bool design_path(const WCHAR *name, WCHAR path[MAX_PATH]);
bool design_text(const WCHAR *path, WCHAR **text);
bool design_save(const WCHAR *path, const WCHAR *text);
bool design_image_scaled(const WCHAR *path, Scene *scene, unsigned limit);
bool design_image(const WCHAR *path, Scene *scene);
bool design_create(Scene *scene, const Settings *settings, int width, int height);

#endif
