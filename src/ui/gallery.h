#ifndef GALLERY_H
#define GALLERY_H
#include "panel.h"

HWND gallery_create(Panel *panel);
void gallery_refresh(HWND window);
HBITMAP thumbnail_create(const Settings *settings, int scene, uint32_t seed, const WCHAR *design);

#endif
