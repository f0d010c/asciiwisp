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
static HWND get_wallpaper_worker(HWND progman){
    HWND worker=FindWindowExW(progman,NULL,L"WorkerW",NULL);
    if(worker&&IsWindowVisible(worker))return worker;
    worker=NULL;EnumWindows(find_worker,(LPARAM)&worker);
    if(worker)return worker;
    DWORD_PTR result=0;
    SendMessageTimeoutW(progman,0x052C,0xD,1,SMTO_NORMAL,1000,&result);
    SendMessageTimeoutW(progman,0x052C,0,0,SMTO_NORMAL,1000,&result);
    worker=FindWindowExW(progman,NULL,L"WorkerW",NULL);
    if(worker&&IsWindowVisible(worker))return worker;
    worker=NULL;EnumWindows(find_worker,(LPARAM)&worker);
    return worker;
}
static bool raised_order_valid(HWND parent,HWND worker,HWND window){
    HWND icons=FindWindowExW(parent,NULL,L"SHELLDLL_DefView",NULL);
    if(!icons)return false;
    bool behind_icons=false,behind_window=false;
    for(HWND sibling=GetWindow(parent,GW_CHILD);sibling;sibling=GetWindow(sibling,GW_HWNDNEXT)){
        if(sibling==icons)behind_icons=true;
        if(sibling==window){if(!behind_icons)return false;behind_window=true;}
        if(sibling==worker)return behind_window;
    }
    return false;
}
static bool desktop_occludes_foreground(HWND parent){
    HWND root=GetAncestor(parent,GA_ROOT);
    HWND foreground=GetForegroundWindow();
    if(!root||!foreground)return false;
    foreground=GetAncestor(foreground,GA_ROOT);
    if(!foreground||foreground==root)return false;
    for(HWND above=GetWindow(foreground,GW_HWNDPREV);above;above=GetWindow(above,GW_HWNDPREV)){
        if(above==root)return true;
    }
    return false;
}
static LRESULT CALLBACK wallpaper_host_proc(HWND window,UINT message,WPARAM wp,LPARAM lp){
    switch(message){
    case WM_ERASEBKGND:return 1;
    case WM_NCHITTEST:return HTTRANSPARENT;
    case WM_MOUSEACTIVATE:return MA_NOACTIVATE;
    default:return DefWindowProcW(window,message,wp,lp);
    }
}
static HWND create_wallpaper_host(HWND parent,RECT monitor){
    HINSTANCE instance=GetModuleHandleW(NULL);
    const WCHAR *name=L"GlyphscapeWallpaperHost";
    WNDCLASSW cls={0};cls.lpfnWndProc=wallpaper_host_proc;cls.hInstance=instance;cls.lpszClassName=name;
    if(!RegisterClassW(&cls)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)return NULL;
    HWND host=CreateWindowExW(WS_EX_LAYERED|WS_EX_TRANSPARENT|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,
        name,L"Glyphscape Wallpaper Host",WS_POPUP|WS_CLIPCHILDREN|WS_CLIPSIBLINGS|WS_DISABLED,
        monitor.left,monitor.top,monitor.right-monitor.left,monitor.bottom-monitor.top,NULL,NULL,instance,NULL);
    if(!host)return NULL;
    SetWindowLongPtrW(host,GWL_STYLE,WS_CHILD|WS_CLIPCHILDREN|WS_CLIPSIBLINGS|WS_DISABLED);
    SetLastError(0);HWND previous=SetParent(host,parent);
    bool parent_failed=!previous&&GetLastError()!=0;
    POINT top={monitor.left,monitor.top};MapWindowPoints(HWND_DESKTOP,parent,&top,1);
    HWND icons=FindWindowExW(parent,NULL,L"SHELLDLL_DefView",NULL);
    if(parent_failed||!icons||!SetLayeredWindowAttributes(host,0,255,LWA_ALPHA)||
        !SetWindowPos(host,icons,top.x,top.y,monitor.right-monitor.left,monitor.bottom-monitor.top,
            SWP_NOOWNERZORDER|SWP_NOACTIVATE|SWP_HIDEWINDOW|SWP_FRAMECHANGED)){
        DestroyWindow(host);return NULL;
    }
    return host;
}
bool desktop_attach(Desktop *d,HWND window){
    HWND progman=FindWindowW(L"Progman",NULL);if(!progman)return false;
    HWND worker=get_wallpaper_worker(progman);if(!worker)return false;
    bool raised=GetParent(worker)==progman&&
        (GetWindowLongPtrW(progman,GWL_EXSTYLE)&WS_EX_NOREDIRECTIONBITMAP)&&
        FindWindowExW(progman,NULL,L"SHELLDLL_DefView",NULL);
    HWND parent=raised?progman:worker;
    MONITORINFO m={sizeof m};if(!GetMonitorInfoW(MonitorFromWindow(window,MONITOR_DEFAULTTOPRIMARY),&m))return false;
    d->monitor=m.rcMonitor;
    // GLFW uses CS_OWNDC, which Windows does not support on layered windows.
    HWND host=raised?create_wallpaper_host(parent,m.rcMonitor):NULL;
    if(raised&&!host)return false;
    HWND render_parent=host?host:parent;
    LONG_PTR style=GetWindowLongPtrW(window,GWL_STYLE);
    SetWindowLongPtrW(window,GWL_STYLE,(style&~(WS_POPUP|WS_CAPTION|WS_THICKFRAME|WS_SYSMENU))|WS_CHILD|WS_CLIPSIBLINGS|WS_DISABLED);
    LONG_PTR ex=GetWindowLongPtrW(window,GWL_EXSTYLE);
    SetWindowLongPtrW(window,GWL_EXSTYLE,(ex&~WS_EX_APPWINDOW)|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE|WS_EX_TRANSPARENT);
    SetLastError(0);HWND previous=SetParent(window,render_parent);
    if(!previous&&GetLastError()!=0){
        SetWindowLongPtrW(window,GWL_STYLE,style);SetWindowLongPtrW(window,GWL_EXSTYLE,ex);
        if(host)DestroyWindow(host);
        return false;
    }
    POINT top={m.rcMonitor.left,m.rcMonitor.top};MapWindowPoints(HWND_DESKTOP,render_parent,&top,1);
    bool positioned=SetWindowPos(window,HWND_BOTTOM,
            top.x,top.y,m.rcMonitor.right-m.rcMonitor.left,m.rcMonitor.bottom-m.rcMonitor.top,
            SWP_NOACTIVATE|SWP_NOOWNERZORDER|SWP_FRAMECHANGED|(host?SWP_SHOWWINDOW:SWP_HIDEWINDOW))&&
        (!host||raised_order_valid(parent,worker,host));
    if(!positioned||GetParent(window)!=render_parent){
        ShowWindow(window,SW_HIDE);SetParent(window,previous);
        SetWindowLongPtrW(window,GWL_STYLE,style);SetWindowLongPtrW(window,GWL_EXSTYLE,ex);
        if(host)DestroyWindow(host);
        return false;
    }
    d->worker=worker;d->parent=parent;d->host=host;d->attached=true;d->raised=raised;
    return true;
}
bool desktop_maintain(Desktop *d,HWND window){
    if(!d->attached)return true;
    HWND surface=d->host?d->host:window;
    HWND render_parent=d->host?d->host:d->parent;
    bool safe=IsWindow(d->parent)&&GetParent(window)==render_parent&&IsWindowVisible(d->parent);
    if(safe&&d->raised){
        // Explorer owns the surrounding windows. Observe their ordering without moving them.
        d->worker=FindWindowExW(d->parent,NULL,L"WorkerW",NULL);
        safe=d->worker&&GetParent(d->host)==d->parent&&raised_order_valid(d->parent,d->worker,surface);
    }
    if(safe)safe=IsWindow(d->worker)&&!desktop_occludes_foreground(d->parent);
    bool shown=(GetWindowLongPtrW(surface,GWL_STYLE)&WS_VISIBLE)!=0;
    if(!safe&&shown)ShowWindow(surface,SW_HIDE);
    if(!safe&&GetParent(window)!=render_parent)ShowWindow(window,SW_HIDE);
    if(safe&&d->host&&!(GetWindowLongPtrW(window,GWL_STYLE)&WS_VISIBLE))
        safe=SetWindowPos(window,NULL,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE|SWP_NOOWNERZORDER|SWP_SHOWWINDOW)!=0;
    if(safe&&!shown)safe=SetWindowPos(surface,NULL,0,0,0,0,
        SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE|SWP_NOOWNERZORDER|SWP_SHOWWINDOW)!=0;
    return safe;
}
void desktop_hide(const Desktop *d,HWND window){
    if(d->host)ShowWindow(d->host,SW_HIDE);
    ShowWindow(window,SW_HIDE);
}
void desktop_detach(Desktop *d,HWND window){
    if(!d->attached)return;
    desktop_hide(d,window);
    SetParent(window,NULL);
    SetWindowLongPtrW(window,GWL_STYLE,WS_OVERLAPPEDWINDOW);
    SetWindowLongPtrW(window,GWL_EXSTYLE,WS_EX_APPWINDOW);
    if(d->host)DestroyWindow(d->host);
    d->attached=false;d->worker=NULL;d->parent=NULL;d->host=NULL;d->raised=false;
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
