#ifndef DESKTOP_H
#define DESKTOP_H
#include <windows.h>
#include <stdbool.h>

typedef enum
{
    DESKTOP_HIDDEN = 0,
    DESKTOP_PARTIAL = 1,
    DESKTOP_VISIBLE = 2
} DesktopVisibility;

typedef struct
{
    HWND worker;
    HWND parent;
    HWND host;
    RECT monitor;
    ULONGLONG repair_after;
    bool attached;
    bool raised;
} Desktop;

bool desktop_attach(Desktop *desktop, HWND window);
void desktop_detach(Desktop *desktop, HWND window);
void desktop_hide(const Desktop *desktop, HWND window);
DesktopVisibility desktop_visibility(const Desktop *desktop, HWND window);
bool desktop_maintain(Desktop *desktop, HWND window);
bool desktop_idle(int seconds);
#endif
