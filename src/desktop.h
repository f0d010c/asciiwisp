#ifndef DESKTOP_H
#define DESKTOP_H
#include <windows.h>
#include <stdbool.h>
typedef enum { DESKTOP_HIDDEN=0, DESKTOP_PARTIAL=1, DESKTOP_VISIBLE=2 } DesktopVisibility;
typedef struct { HWND worker; RECT monitor; bool attached; } Desktop;
bool desktop_attach(Desktop *,HWND window);
void desktop_detach(Desktop *,HWND window);
DesktopVisibility desktop_visibility(const Desktop *,HWND window);
bool desktop_idle(int seconds);
#endif
