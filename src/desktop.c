#include "desktop.h"
#include <dwmapi.h>
#include <wchar.h>

static BOOL CALLBACK find_worker(HWND window,LPARAM data){
    HWND view=FindWindowExW(window,NULL,L"SHELLDLL_DefView",NULL);
    if(view){
        HWND worker=FindWindowExW(NULL,window,L"WorkerW",NULL);
        if(worker&&IsWindowVisible(worker)){*(HWND *)data=worker;return FALSE;}
    }
    return TRUE;
}
static HWND get_wallpaper_worker(void){
    HWND progman=FindWindowW(L"Progman",NULL);if(!progman)return NULL;
    DWORD_PTR result=0;
    SendMessageTimeoutW(progman,0x052C,0xD,1,SMTO_NORMAL,1000,&result);
    SendMessageTimeoutW(progman,0x052C,0,0,SMTO_NORMAL,1000,&result);
    HWND worker=FindWindowExW(progman,NULL,L"WorkerW",NULL);
    if(worker&&IsWindowVisible(worker))return worker;
    worker=NULL;EnumWindows(find_worker,(LPARAM)&worker);
    return worker;
}
bool desktop_attach(Desktop *d,HWND window){
    HWND worker=get_wallpaper_worker();if(!worker)return false;
    MONITORINFO m={sizeof m};if(!GetMonitorInfoW(MonitorFromWindow(window,MONITOR_DEFAULTTOPRIMARY),&m))return false;
    d->monitor=m.rcMonitor;
    LONG_PTR style=GetWindowLongPtrW(window,GWL_STYLE);
    SetWindowLongPtrW(window,GWL_STYLE,(style&~(WS_POPUP|WS_CAPTION|WS_THICKFRAME|WS_SYSMENU))|WS_CHILD|WS_CLIPSIBLINGS);
    LONG_PTR ex=GetWindowLongPtrW(window,GWL_EXSTYLE);
    SetWindowLongPtrW(window,GWL_EXSTYLE,(ex&~WS_EX_APPWINDOW)|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE|WS_EX_TRANSPARENT);
    SetLastError(0);HWND previous=SetParent(window,worker);
    if(!previous&&GetLastError()!=0){
        SetWindowLongPtrW(window,GWL_STYLE,style);SetWindowLongPtrW(window,GWL_EXSTYLE,ex);return false;
    }
    POINT top={m.rcMonitor.left,m.rcMonitor.top};MapWindowPoints(HWND_DESKTOP,worker,&top,1);
    SetWindowPos(window,HWND_BOTTOM,top.x,top.y,m.rcMonitor.right-m.rcMonitor.left,
                 m.rcMonitor.bottom-m.rcMonitor.top,SWP_NOACTIVATE|SWP_SHOWWINDOW|SWP_FRAMECHANGED);
    d->worker=worker;d->attached=true;
    return GetParent(window)==worker;
}
void desktop_detach(Desktop *d,HWND window){
    if(!d->attached)return;
    ShowWindow(window,SW_HIDE);
    SetParent(window,NULL);
    SetWindowLongPtrW(window,GWL_STYLE,WS_OVERLAPPEDWINDOW);
    SetWindowLongPtrW(window,GWL_EXSTYLE,WS_EX_APPWINDOW);
    d->attached=false;d->worker=NULL;
}
typedef struct { HWND own; RECT monitor; HRGN remaining; bool overlapped; } VisibilityQuery;
static BOOL CALLBACK subtract_window(HWND window,LPARAM data){
    VisibilityQuery *q=(VisibilityQuery *)data;
    if(window==q->own||!IsWindowVisible(window)||IsIconic(window))return TRUE;
    WCHAR name[128];GetClassNameW(window,name,128);
    if(!wcscmp(name,L"Progman")||!wcscmp(name,L"WorkerW")||!wcscmp(name,L"Shell_TrayWnd")||
        !wcscmp(name,L"Shell_SecondaryTrayWnd")||!wcscmp(name,L"DesktopWallpaperController"))return TRUE;
    LONG_PTR ex=GetWindowLongPtrW(window,GWL_EXSTYLE);
    if(ex&WS_EX_TRANSPARENT)return TRUE;
    DWORD cloaked=0;
    if(SUCCEEDED(DwmGetWindowAttribute(window,DWMWA_CLOAKED,&cloaked,sizeof cloaked))&&cloaked)return TRUE;
    RECT rect,intersect;
    if(FAILED(DwmGetWindowAttribute(window,DWMWA_EXTENDED_FRAME_BOUNDS,&rect,sizeof rect))&&!GetWindowRect(window,&rect))return TRUE;
    if(!IntersectRect(&intersect,&rect,&q->monitor))return TRUE;
    HRGN covered=CreateRectRgnIndirect(&intersect);if(!covered)return TRUE;
    int result=CombineRgn(q->remaining,q->remaining,covered,RGN_DIFF);
    DeleteObject(covered);q->overlapped=true;
    return result!=NULLREGION;
}
DesktopVisibility desktop_visibility(const Desktop *d,HWND window){
    if(!d->attached)return DESKTOP_VISIBLE;
    if(!IsWindow(d->worker))return DESKTOP_HIDDEN;
    MONITORINFO info={sizeof info};if(!GetMonitorInfoW(MonitorFromRect(&d->monitor,MONITOR_DEFAULTTOPRIMARY),&info))return DESKTOP_VISIBLE;
    VisibilityQuery q={window,info.rcWork,CreateRectRgnIndirect(&info.rcWork),false};
    if(!q.remaining)return DESKTOP_PARTIAL;
    EnumWindows(subtract_window,(LPARAM)&q);
    RECT result;int type=GetRgnBox(q.remaining,&result);DeleteObject(q.remaining);
    if(type==NULLREGION)return DESKTOP_HIDDEN;
    return q.overlapped?DESKTOP_PARTIAL:DESKTOP_VISIBLE;
}
bool desktop_idle(int seconds){
    if(seconds<=0)return false;LASTINPUTINFO info={sizeof info};if(!GetLastInputInfo(&info))return false;
    return (DWORD)(GetTickCount()-info.dwTime)>=(DWORD)seconds*1000u;
}
