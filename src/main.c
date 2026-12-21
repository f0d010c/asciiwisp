#include <windows.h>
#include <shellapi.h>
#include <wtsapi32.h>
#include <psapi.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3native.h>
#include "settings.h"
#include "scene.h"
#include "renderer.h"
#include "renderer_backend.h"
#include "desktop.h"
#include "panel.h"
#include "resource.h"

#define TRAY_MESSAGE (WM_APP+10)
#define OPEN_SETTINGS_MESSAGE (WM_APP+11)
#define EXIT_WALLPAPER_HOTKEY 1
#define ID_PAUSE 100
#define ID_FOREST 101
#define ID_COSMOS 102
#define ID_AUTUMN 103
#define ID_EMERALD 104
#define ID_MOON 105
#define ID_REGENERATE 106
#define ID_FPS60 107
#define ID_FPS120 108
#define ID_FPS180 109
#define ID_STARTUP 110
#define ID_RELOAD 111
#define ID_QUIT 112
#define ID_DENSE 113
#define ID_NORMAL 114
#define ID_SOFT 115
#define ID_SETTINGS 116
#define ID_FPS30 117
#define ID_RENDERER_OPENGL 118
#define ID_RENDERER_D3D11 119
#define ID_SCENE_BASE 300

typedef struct {
    Settings settings;
    Desktop desktop;
    Scene scene;
    Renderer renderer;
    GLFWwindow *window,*panel_window;
    Panel panel;
    Renderer panel_renderer;
    Scene panel_scene;
    HINSTANCE instance;
    HWND controller;
    HPOWERNOTIFY power_notification;
    NOTIFYICONDATAW icon;
    UINT taskbar_created;
    FILE *log;
    bool running,display_on,locked,preview,rebuild,resize_pending;
    bool tray_added,panel_requested,panel_rebuild,settings_dirty,capture,capture_written,redraw_requested,panel_redraw;
    double panel_next,panel_last,settings_changed;
    double resize_time;
    bool emergency_hotkey;
    RendererBackend switch_to,fallback_renderer;
    bool switch_open_settings;
    int width,height;
    double fps;
    int profile_seconds;
} Application;

static Application *app;
static const GUID console_display_state={0x6fe69556,0x704a,0x47a0,{0x8f,0x24,0xc2,0x8d,0x93,0x6f,0xda,0x47}};

static void log_message(const char *message){
    if(app&&app->log){fprintf(app->log,"%s\n",message);fflush(app->log);}
}
static void error_callback(int code,const char *description){
    if(app&&app->log){fprintf(app->log,"GLFW %d: %s\n",code,description);fflush(app->log);}
}
static void tray_add(Application *a){
    ZeroMemory(&a->icon,sizeof a->icon);a->icon.cbSize=sizeof a->icon;
    a->icon.hWnd=a->controller;a->icon.uID=1;a->icon.uFlags=NIF_MESSAGE|NIF_ICON|NIF_TIP;
    a->icon.uCallbackMessage=TRAY_MESSAGE;a->icon.hIcon=(HICON)LoadImageW(a->instance,MAKEINTRESOURCEW(IDI_ASCII_TREE),IMAGE_ICON,
        GetSystemMetrics(SM_CXSMICON),GetSystemMetrics(SM_CYSMICON),LR_SHARED);
    wcscpy_s(a->icon.szTip,128,L"Glyphscape");
    a->tray_added=Shell_NotifyIconW(NIM_ADD,&a->icon)!=0;
}
static void tray_tip(Application *a,const WCHAR *state){
    if(!a->tray_added)return;
    a->icon.uFlags=NIF_TIP;
    swprintf(a->icon.szTip,128,L"Glyphscape | %ls | %ls | %ls",
        renderer_backend_name(renderer_backend_current()),scene_name(a->settings.scene),state);
    Shell_NotifyIconW(NIM_MODIFY,&a->icon);
}
static bool request_renderer(Application *a,RendererBackend backend,bool open_settings){
    if(backend==renderer_backend_current())return false;
    WCHAR path[MAX_PATH];
    if(!renderer_backend_path(backend,path)){
        MessageBoxW(a->panel.window?a->panel.window:a->controller,L"The selected renderer executable is missing.",L"Glyphscape",MB_ICONWARNING);
        return false;
    }
    if(!settings_save(&a->settings)){
        MessageBoxW(a->panel.window?a->panel.window:a->controller,L"Unable to save settings before switching renderers.",L"Glyphscape",MB_ICONWARNING);
        return false;
    }
    a->settings_dirty=false;a->switch_to=backend;a->switch_open_settings=open_settings;a->running=false;
    return true;
}
static void tray_command(Application *a,UINT id){
    if(id>=ID_SCENE_BASE&&id<ID_SCENE_BASE+SCENE_COUNT){settings_select_scene(&a->settings,(int)(id-ID_SCENE_BASE));a->rebuild=true;settings_save(&a->settings);if(a->panel.window){a->panel_rebuild=true;panel_sync(&a->panel);}return;}
    switch(id){
    case ID_SETTINGS:a->panel_requested=true;return;
    case ID_RENDERER_OPENGL:request_renderer(a,RENDERER_BACKEND_OPENGL,a->panel.window!=NULL);return;
    case ID_RENDERER_D3D11:request_renderer(a,RENDERER_BACKEND_D3D11,a->panel.window!=NULL);return;
    case ID_PAUSE:a->settings.static_mode=!a->settings.static_mode;a->redraw_requested=true;a->panel_redraw=true;break;
    case ID_FOREST:settings_select_scene(&a->settings,SCENE_FOREST);a->rebuild=true;break;
    case ID_COSMOS:settings_select_scene(&a->settings,SCENE_GALAXY);a->rebuild=true;break;
    case ID_AUTUMN:a->settings.theme=0;settings_select_scene(&a->settings,SCENE_FOREST);a->rebuild=true;break;
    case ID_EMERALD:a->settings.theme=1;settings_select_scene(&a->settings,SCENE_FOREST);a->rebuild=true;break;
    case ID_MOON:a->settings.theme=2;settings_select_scene(&a->settings,SCENE_FOREST);a->rebuild=true;break;
    case ID_REGENERATE:settings_regenerate(&a->settings);a->rebuild=true;break;
    case ID_FPS30:a->settings.fps=30;break;
    case ID_FPS60:a->settings.fps=60;break;
    case ID_FPS120:a->settings.fps=120;break;
    case ID_FPS180:a->settings.fps=180;break;
    case ID_DENSE:a->settings.cell_width=7;a->settings.cell_height=11;a->rebuild=true;break;
    case ID_NORMAL:a->settings.cell_width=9;a->settings.cell_height=13;a->rebuild=true;break;
    case ID_SOFT:a->settings.cell_width=12;a->settings.cell_height=18;a->rebuild=true;break;
    case ID_STARTUP:
        if(!settings_set_startup(!settings_startup_enabled())) MessageBoxW(a->controller,L"Unable to change startup setting.",L"Glyphscape",MB_ICONWARNING);
        break;
    case ID_RELOAD:settings_load(&a->settings);a->rebuild=true;a->panel_rebuild=true;a->redraw_requested=true;a->panel_redraw=true;panel_sync(&a->panel);return;
    case ID_QUIT:a->running=false;return;
    default:return;
    }
    settings_save(&a->settings);
}
static void popup_menu(Application *a){
    HMENU menu=CreatePopupMenu(),themes=CreatePopupMenu(),rates=CreatePopupMenu(),density=CreatePopupMenu(),scenes=CreatePopupMenu(),renderers=CreatePopupMenu();
    if(!menu||!themes||!rates||!density||!scenes||!renderers){if(menu)DestroyMenu(menu);if(themes)DestroyMenu(themes);if(rates)DestroyMenu(rates);if(density)DestroyMenu(density);if(scenes)DestroyMenu(scenes);if(renderers)DestroyMenu(renderers);return;}
    AppendMenuW(menu,MF_STRING,ID_SETTINGS,L"Settings...");
    WCHAR path[MAX_PATH];
    AppendMenuW(renderers,MF_STRING|(renderer_backend_path(RENDERER_BACKEND_OPENGL,path)?0:MF_GRAYED),ID_RENDERER_OPENGL,L"OpenGL 3.3");
    AppendMenuW(renderers,MF_STRING|(renderer_backend_path(RENDERER_BACKEND_D3D11,path)?0:MF_GRAYED),ID_RENDERER_D3D11,L"Direct3D 11");
    CheckMenuRadioItem(renderers,ID_RENDERER_OPENGL,ID_RENDERER_D3D11,
        renderer_backend_current()==RENDERER_BACKEND_D3D11?ID_RENDERER_D3D11:ID_RENDERER_OPENGL,MF_BYCOMMAND);
    AppendMenuW(menu,MF_POPUP,(UINT_PTR)renderers,L"Renderer");
    AppendMenuW(menu,MF_STRING,ID_PAUSE,a->settings.static_mode?L"Resume animation":L"Static wallpaper");
    AppendMenuW(menu,MF_SEPARATOR,0,NULL);
    for(int i=0;i<SCENE_COUNT;i++)AppendMenuW(scenes,MF_STRING|(a->settings.scene==i?MF_CHECKED:0),ID_SCENE_BASE+i,scene_name(i));
    AppendMenuW(menu,MF_POPUP,(UINT_PTR)scenes,L"Scenes");
    AppendMenuW(themes,MF_STRING|(a->settings.theme==0?MF_CHECKED:0),ID_AUTUMN,L"Autumn gold");
    AppendMenuW(themes,MF_STRING|(a->settings.theme==1?MF_CHECKED:0),ID_EMERALD,L"Emerald");
    AppendMenuW(themes,MF_STRING|(a->settings.theme==2?MF_CHECKED:0),ID_MOON,L"Moonlight");
    if(a->settings.scene==SCENE_FOREST)AppendMenuW(menu,MF_POPUP,(UINT_PTR)themes,L"Forest colors");else DestroyMenu(themes);
    AppendMenuW(menu,MF_STRING,ID_REGENERATE,L"Regenerate scene");
    AppendMenuW(rates,MF_STRING|(a->settings.fps==30?MF_CHECKED:0),ID_FPS30,L"30 FPS");
    AppendMenuW(rates,MF_STRING|(a->settings.fps==60?MF_CHECKED:0),ID_FPS60,L"60 FPS");
    AppendMenuW(rates,MF_STRING|(a->settings.fps==120?MF_CHECKED:0),ID_FPS120,L"120 FPS");
    AppendMenuW(rates,MF_STRING|(a->settings.fps==180?MF_CHECKED:0),ID_FPS180,L"180 FPS");
    AppendMenuW(menu,MF_POPUP,(UINT_PTR)rates,L"Maximum frame rate");
    AppendMenuW(density,MF_STRING,ID_DENSE,L"Fine characters");
    AppendMenuW(density,MF_STRING,ID_NORMAL,L"Normal characters");
    AppendMenuW(density,MF_STRING,ID_SOFT,L"Large characters");
    AppendMenuW(menu,MF_POPUP,(UINT_PTR)density,L"Character density");
    AppendMenuW(menu,MF_SEPARATOR,0,NULL);
    AppendMenuW(menu,MF_STRING|(settings_startup_enabled()?MF_CHECKED:0),ID_STARTUP,L"Start with Windows");
    AppendMenuW(menu,MF_STRING,ID_RELOAD,L"Reload settings.ini");
    AppendMenuW(menu,MF_STRING,ID_QUIT,a->emergency_hotkey?L"Exit wallpaper (Ctrl+Alt+Shift+G)":L"Exit wallpaper");
    POINT point;GetCursorPos(&point);SetForegroundWindow(a->controller);
    UINT chosen=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_RIGHTBUTTON,point.x,point.y,0,a->controller,NULL);
    DestroyMenu(menu);PostMessageW(a->controller,WM_NULL,0,0);
    if(chosen)tray_command(a,chosen);
}
static LRESULT CALLBACK controller_proc(HWND window,UINT message,WPARAM wp,LPARAM lp){
    Application *a=app;
    if(!a)return DefWindowProcW(window,message,wp,lp);
    if(message==a->taskbar_created&&message!=0){tray_add(a);return 0;}
    switch(message){
    case TRAY_MESSAGE:
        if((UINT)lp==WM_RBUTTONUP)popup_menu(a);
        else if((UINT)lp==WM_LBUTTONUP)a->panel_requested=true;
        return 0;
    case OPEN_SETTINGS_MESSAGE:a->panel_requested=true;return 0;
    case WM_HOTKEY:
        if(wp==EXIT_WALLPAPER_HOTKEY){a->running=false;return 0;}
        break;
    case WM_POWERBROADCAST:
        if(wp==PBT_POWERSETTINGCHANGE){
            const POWERBROADCAST_SETTING *p=(const POWERBROADCAST_SETTING *)lp;
            if(p&&IsEqualGUID(&p->PowerSetting,&console_display_state)&&p->DataLength>=sizeof(DWORD))
                a->display_on=*(const DWORD *)p->Data!=0;
        }else if(wp==PBT_APMSUSPEND)a->display_on=false;
        else if(wp==PBT_APMRESUMEAUTOMATIC)a->display_on=true;
        return TRUE;
    case WM_WTSSESSION_CHANGE:
        if(wp==WTS_SESSION_LOCK||wp==WTS_REMOTE_DISCONNECT)a->locked=true;
        if(wp==WTS_SESSION_UNLOCK||wp==WTS_REMOTE_CONNECT)a->locked=false;
        return 0;
    case WM_CLOSE:a->running=false;return 0;
    }
    return DefWindowProcW(window,message,wp,lp);
}
static bool create_controller(Application *a,HINSTANCE instance){
    WNDCLASSW cls={0};cls.lpfnWndProc=controller_proc;cls.hInstance=instance;
    cls.lpszClassName=L"DesktopWallpaperController";cls.hIcon=LoadIconW(instance,MAKEINTRESOURCEW(IDI_ASCII_TREE));
    if(!RegisterClassW(&cls)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)return false;
    a->controller=CreateWindowExW(WS_EX_TOOLWINDOW,L"DesktopWallpaperController",a->preview?L"ASCII Preview Controller":L"ASCII Wallpaper Controller",
        WS_POPUP,0,0,0,0,NULL,NULL,instance,NULL);
    if(!a->controller)return false;
    a->taskbar_created=RegisterWindowMessageW(L"TaskbarCreated");
    WTSRegisterSessionNotification(a->controller,NOTIFY_FOR_THIS_SESSION);
    a->power_notification=RegisterPowerSettingNotification(a->controller,&console_display_state,DEVICE_NOTIFY_WINDOW_HANDLE);
    if(!a->preview){
        tray_add(a);
        a->emergency_hotkey=RegisterHotKey(a->controller,EXIT_WALLPAPER_HOTKEY,
            MOD_CONTROL|MOD_ALT|MOD_SHIFT|MOD_NOREPEAT,'G')!=0;
        log_message(a->emergency_hotkey?"Emergency exit: Ctrl+Alt+Shift+G.":"Emergency hotkey could not be registered.");
    }
    return true;
}
static void resize_callback(GLFWwindow *window,int w,int h){
    if(w>0&&h>0){app->width=w;app->height=h;app->resize_pending=true;app->resize_time=glfwGetTime();}
}
static bool rebuild_scene(Application *a){
    int w,h;glfwGetFramebufferSize(a->window,&w,&h);if(w<=0||h<=0)return true;
    if(w>16384||h>16384)return false;
    int cw=a->settings.cell_width,ch=a->settings.cell_height;
    if(a->preview){
        cw=(int)fmax(6.0,(double)cw*h/1440.0);ch=(int)fmax(9.0,(double)ch*h/1440.0);
    }
    Scene next;
    if(!scene_create(&next,w,h,cw,ch,a->settings.seed,a->settings.theme,a->settings.scene))return false;
    if(!renderer_upload(&a->renderer,&next)){scene_destroy(&next);return false;}
    next.clock=a->scene.clock;
    scene_destroy(&a->scene);a->scene=next;a->width=w;a->height=h;
    a->rebuild=false;a->resize_pending=false;a->redraw_requested=true;
    if(a->log){fprintf(a->log,"Scene %d: %dx%d, %zu glyphs, %zu particles, cell %dx%d\n",
        a->settings.scene,w,h,next.count,next.particle_count,cw,ch);fflush(a->log);}
    return true;
}
static void key_callback(GLFWwindow *window,int key,int scancode,int action,int mods){
    if(key==GLFW_KEY_F1&&action==GLFW_PRESS)app->panel_requested=true;
}
static void update_cursor(Scene *scene,GLFWwindow *window,float delta,float strength){
    POINT pointer;RECT client;
    HWND hwnd=glfwGetWin32Window(window);
    if(!GetCursorPos(&pointer)||!ScreenToClient(hwnd,&pointer)||!GetClientRect(hwnd,&client)||
       client.right<=0||client.bottom<=0)return;
    bool inside=pointer.x>=0&&pointer.y>=0&&pointer.x<client.right&&pointer.y<client.bottom;
    float target=inside?strength:0;
    float blend=fminf(1,delta*8);
    float x=(float)pointer.x*(float)scene->width/(float)client.right;
    float y=(float)pointer.y*(float)scene->height/(float)client.bottom;
    if(scene->mouse_strength<.01f){scene->mouse_x=x;scene->mouse_y=y;}
    scene_set_mouse(scene,scene->mouse_x+(x-scene->mouse_x)*blend,
        scene->mouse_y+(y-scene->mouse_y)*blend,scene->mouse_strength+(target-scene->mouse_strength)*blend);
}
static void destroy_panel_surface(Application *a){
    if(a->panel_window){
        scene_destroy(&a->panel_scene);renderer_destroy(&a->panel_renderer);
        glfwDestroyWindow(a->panel_window);a->panel_window=NULL;
    }
}
static void close_panel_preview(Application *a){destroy_panel_surface(a);panel_close(&a->panel);}
static bool build_panel_scene(Application *a){
    int w,h;glfwGetFramebufferSize(a->panel_window,&w,&h);
    if(w<80||h<80)return true;
    int cw=(int)fmax(5,(double)a->settings.cell_width*h/1080.0);
    int ch=(int)fmax(7,(double)a->settings.cell_height*h/1080.0);
    Scene next;
    if(!scene_create(&next,w,h,cw,ch,a->settings.seed,a->settings.theme,a->settings.scene))return false;
    if(!renderer_upload(&a->panel_renderer,&next)){scene_destroy(&next);return false;}
    next.clock=a->scene.clock;scene_destroy(&a->panel_scene);a->panel_scene=next;
    a->panel_rebuild=false;a->panel_redraw=true;return true;
}
static bool open_panel_surface(Application *a){
    if(a->panel_window)return true;
    RECT rect;GetClientRect(a->panel.host,&rect);
    renderer_window_hints();
    glfwWindowHint(GLFW_VISIBLE,GLFW_FALSE);glfwWindowHint(GLFW_DECORATED,GLFW_FALSE);
    glfwWindowHint(GLFW_FOCUS_ON_SHOW,GLFW_FALSE);glfwWindowHint(GLFW_RESIZABLE,GLFW_FALSE);
    a->panel_window=glfwCreateWindow(rect.right,rect.bottom,"Glyphscape settings preview",NULL,NULL);
    if(!a->panel_window)return false;
    HWND hwnd=glfwGetWin32Window(a->panel_window);
    SetWindowLongPtrW(hwnd,GWL_STYLE,WS_CHILD|WS_CLIPSIBLINGS|WS_VISIBLE);
    SetWindowLongPtrW(hwnd,GWL_EXSTYLE,WS_EX_NOACTIVATE);
    SetLastError(0);HWND old_parent=SetParent(hwnd,a->panel.host);
    if(!old_parent&&GetLastError()!=0){glfwDestroyWindow(a->panel_window);a->panel_window=NULL;return false;}
    SetWindowPos(hwnd,HWND_TOP,0,0,rect.right,rect.bottom,SWP_NOACTIVATE|SWP_SHOWWINDOW|SWP_FRAMECHANGED);
    bool ok=renderer_create(&a->panel_renderer,a->panel_window,a->log)&&build_panel_scene(a);
    if(!ok){destroy_panel_surface(a);return false;}
    a->panel_next=glfwGetTime();a->panel_last=a->panel_next;
    log_message("Live settings preview opened.");
    return true;
}
static void tick_panel(Application *a,double now){
    if(a->panel_requested){
        a->panel_requested=false;
        if(!panel_open(&a->panel,&a->settings,a->instance))log_message("Could not open settings.");
    }
    if(!a->panel.window)return;
    if(a->panel.requested_renderer!=RENDERER_BACKEND_NONE){
        RendererBackend requested=a->panel.requested_renderer;a->panel.requested_renderer=RENDERER_BACKEND_NONE;
        if(request_renderer(a,requested,true))return;
        panel_sync(&a->panel);
    }
    if(a->panel.close_requested){
        close_panel_preview(a);
        if(a->settings_dirty){settings_save(&a->settings);a->settings_dirty=false;}
        return;
    }
    if(a->settings.show_preview&&!a->panel_window){
        if(!open_panel_surface(a)){a->settings.show_preview=false;a->panel.changed=true;panel_sync(&a->panel);log_message("Could not create settings preview.");}
    }else if(!a->settings.show_preview&&a->panel_window){destroy_panel_surface(a);log_message("Live settings preview released.");}
    if(a->panel.changed){
        a->settings_dirty=true;a->settings_changed=now;a->panel.changed=false;
        a->redraw_requested=true;a->panel_redraw=true;
        if(a->panel.rebuild){a->rebuild=true;a->panel_rebuild=true;a->panel.rebuild=false;}
    }
    if(a->settings_dirty&&now-a->settings_changed>=.45){settings_save(&a->settings);a->settings_dirty=false;}
    if(!a->panel_window||!IsWindowVisible(a->panel.window)||IsIconic(a->panel.window)||now<a->panel_next)return;
    a->panel_next=now+1.0/30;
    RECT rect;GetClientRect(a->panel.host,&rect);
    int width,height;glfwGetFramebufferSize(a->panel_window,&width,&height);
    if(rect.right!=width||rect.bottom!=height){
        SetWindowPos(glfwGetWin32Window(a->panel_window),NULL,0,0,rect.right,rect.bottom,SWP_NOACTIVATE|SWP_NOZORDER);
        a->panel_rebuild=true;
    }
    float delta=(float)fmin(.1,now-a->panel_last);a->panel_last=now;
    if(a->settings.static_mode&&!a->panel_redraw&&!a->panel_rebuild)return;
    if(a->panel_rebuild&&!build_panel_scene(a))return;
    if(!a->settings.static_mode){update_cursor(&a->panel_scene,a->panel_window,delta,a->settings.mouse);scene_update(&a->panel_scene,delta,a->settings.wind);}
    if(!renderer_draw(&a->panel_renderer,&a->panel_scene,&a->settings)||!renderer_present(&a->panel_renderer)){
        destroy_panel_surface(a);a->settings.show_preview=false;a->panel.changed=true;panel_sync(&a->panel);return;
    }
    a->panel_redraw=false;
}
static HANDLE create_timer(void){
    HANDLE timer=CreateWaitableTimerExW(NULL,NULL,0x00000002,TIMER_ALL_ACCESS);
    if(!timer)timer=CreateWaitableTimerW(NULL,FALSE,NULL);
    return timer;
}
static void wait_for_render(HANDLE timer,double seconds){
    if(seconds<=0)return;
    if(!timer){glfwWaitEventsTimeout(seconds);return;}
    LARGE_INTEGER delay;delay.QuadPart=-(LONGLONG)fmax(1.0,seconds*10000000.0);
    if(SetWaitableTimer(timer,&delay,0,NULL,NULL,FALSE)){
        MsgWaitForMultipleObjectsEx(1,&timer,INFINITE,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
    }else glfwWaitEventsTimeout(seconds);
}
static uint64_t filetime_value(FILETIME t){return ((uint64_t)t.dwHighDateTime<<32)|t.dwLowDateTime;}
static uint64_t cpu_time(void){
    FILETIME creation,exit,kernel,user;if(!GetProcessTimes(GetCurrentProcess(),&creation,&exit,&kernel,&user))return 0;
    return filetime_value(kernel)+filetime_value(user);
}
static void report_stats(Application *a,double seconds,uint64_t start_cpu,size_t frames){
    if(!a->log||seconds<=0)return;
    PROCESS_MEMORY_COUNTERS_EX mem={0};mem.cb=sizeof mem;
    GetProcessMemoryInfo(GetCurrentProcess(),(PROCESS_MEMORY_COUNTERS *)&mem,sizeof mem);
    SYSTEM_INFO system;GetSystemInfo(&system);
    double cpu=(double)(cpu_time()-start_cpu)/10000000.0/seconds*100.0/(double)system.dwNumberOfProcessors;
    fprintf(a->log,"Profile: %.2f sec | %zu frames | %.2f FPS | CPU %.2f%% (whole system capacity) | working set %.2f MiB | private bytes %.2f MiB\n",
        seconds,frames,(double)frames/seconds,cpu,(double)mem.WorkingSetSize/1048576.0,(double)mem.PrivateUsage/1048576.0);
    fflush(a->log);
}
static void capture_frame(Application *a){
    int w=a->renderer.width,h=a->renderer.height;
    if(w<=0||h<=0||w>16384||h>16384)return;
    size_t stride=((size_t)w*3+3u)&~3u;
    size_t bytes=stride*(size_t)h;unsigned char *pixels=malloc(bytes);if(!pixels)return;
    if(!renderer_read_bgr(&a->renderer,pixels,stride)){free(pixels);return;}
    WCHAR path[MAX_PATH],filename[40];settings_exe_dir(path);swprintf(filename,40,L"\\capture_%d.bmp",a->settings.scene);
    wcscat_s(path,MAX_PATH,filename);
    FILE *file=_wfopen(path,L"wb");
    if(file){
        BITMAPFILEHEADER f={0};f.bfType=0x4d42;f.bfOffBits=sizeof f+sizeof(BITMAPINFOHEADER);f.bfSize=f.bfOffBits+(DWORD)bytes;
        BITMAPINFOHEADER b={0};b.biSize=sizeof b;b.biWidth=w;b.biHeight=h;b.biPlanes=1;b.biBitCount=24;b.biSizeImage=(DWORD)bytes;
        fwrite(&f,sizeof f,1,file);fwrite(&b,sizeof b,1,file);fwrite(pixels,1,bytes,file);fclose(file);
        a->capture_written=true;
    }
    free(pixels);
}
static int run(Application *a,HINSTANCE instance){
    glfwSetErrorCallback(error_callback);if(!glfwInit()){log_message("GLFW initialization failed");return 1;}
    GLFWmonitor *monitor=glfwGetPrimaryMonitor();const GLFWvidmode *mode=monitor?glfwGetVideoMode(monitor):NULL;
    if(!mode){glfwTerminate();return 1;}
    int refresh=mode->refreshRate;
    renderer_window_hints();glfwWindowHint(GLFW_VISIBLE,GLFW_FALSE);
    glfwWindowHint(GLFW_DECORATED,a->preview?GLFW_TRUE:GLFW_FALSE);
    glfwWindowHint(GLFW_FOCUS_ON_SHOW,a->preview?GLFW_TRUE:GLFW_FALSE);
    int w=a->preview?1280:mode->width,h=a->preview?(a->capture?720:800):mode->height;
    a->window=glfwCreateWindow(w,h,"Glyphscape | Whispering grove",NULL,NULL);
    if(!a->window){glfwTerminate();return 1;}
    if(a->log){fprintf(a->log,"Primary display %dx%d @ %d Hz\n",mode->width,mode->height,refresh);fflush(a->log);}
    HWND native=glfwGetWin32Window(a->window);
    HICON icon=LoadIconW(instance,MAKEINTRESOURCEW(IDI_ASCII_TREE));
    SendMessageW(native,WM_SETICON,ICON_BIG,(LPARAM)icon);SendMessageW(native,WM_SETICON,ICON_SMALL,(LPARAM)icon);
    if(!a->preview){
        if(!desktop_attach(&a->desktop,native)){
            if(a->fallback_renderer!=RENDERER_BACKEND_NONE){
                log_message("Desktop attachment failed during renderer switch.");glfwDestroyWindow(a->window);glfwTerminate();return 1;
            }
            log_message("Desktop attachment unavailable; opening fallback preview.");
            a->preview=true;glfwSetWindowAttrib(a->window,GLFW_DECORATED,GLFW_TRUE);glfwSetWindowSize(a->window,1280,800);
            glfwSetWindowPos(a->window,100,100);
        }else log_message(a->desktop.raised?"Attached to the raised Explorer wallpaper layer.":"Attached to the Explorer wallpaper layer.");
    }
    if(!renderer_create(&a->renderer,a->window,a->log)||!rebuild_scene(a)||!create_controller(a,instance)){
        log_message("Renderer or controller initialization failed.");
        if(a->desktop.attached)desktop_detach(&a->desktop,native);
        scene_destroy(&a->scene);renderer_destroy(&a->renderer);glfwDestroyWindow(a->window);glfwTerminate();return 1;
    }
    glfwSetFramebufferSizeCallback(a->window,resize_callback);glfwSetKeyCallback(a->window,key_callback);
    if(a->preview&&!a->capture)glfwShowWindow(a->window);
    bool failed=!renderer_draw(&a->renderer,&a->scene,&a->settings);
    if(!failed&&a->capture&&a->settings.static_mode)capture_frame(a);
    if(failed||!renderer_present(&a->renderer)){failed=true;a->running=false;log_message("Initial frame presentation failed.");}
    if(!failed&&!a->preview&&!renderer_backend_save_preference(renderer_backend_current()))log_message("Unable to save renderer preference.");
    a->redraw_requested=false;
    HANDLE timer=create_timer();
    double begin=glfwGetTime(),last_frame=begin,next_frame=begin,last_check=-1,last_report=begin;
    uint64_t start_cpu=cpu_time();size_t all_frames=0,report_frames=0;
    DesktopVisibility visibility=DESKTOP_VISIBLE;
    bool attachment_safe=true;
    int previous_target=-1;bool previous_static_visible=false,last_static=a->settings.static_mode;
    while(a->running&&!glfwWindowShouldClose(a->window)){
        glfwPollEvents();double now=glfwGetTime();
        if(!a->running)break;
        tick_panel(a,now);
        if(!a->running)break;
        if(a->profile_seconds>0&&now-begin>=(double)a->profile_seconds)break;
        if(now-last_check>=.25||last_check<0){
            bool safe=desktop_maintain(&a->desktop,native);
            if(safe!=attachment_safe){
                log_message(safe?"Desktop attachment safe; wallpaper restored.":"Unsafe desktop attachment; wallpaper hidden.");
                attachment_safe=safe;
            }
            visibility=safe?desktop_visibility(&a->desktop,native):DESKTOP_HIDDEN;last_check=now;
        }
        bool blocked=a->locked||!a->display_on||(!a->preview&&desktop_idle(a->settings.idle_seconds))||
            visibility==DESKTOP_HIDDEN||(a->preview&&glfwGetWindowAttrib(a->window,GLFW_ICONIFIED));
        bool static_visible=a->settings.static_mode&&!blocked;
        bool suspend=blocked||a->settings.static_mode;
        if(last_static!=a->settings.static_mode){
            last_static=a->settings.static_mode;a->redraw_requested=true;a->panel_redraw=true;
            if(a->log){fprintf(a->log,"Static wallpaper %s at animation time %.3f seconds\n",
                last_static?"enabled":"disabled",a->scene.clock);fflush(a->log);}
        }
        int target=suspend?0:visibility==DESKTOP_PARTIAL?a->settings.partial_fps:a->settings.fps;
        if(refresh>0&&target>refresh)target=refresh;
        if(target!=previous_target||static_visible!=previous_static_visible){
            if(static_visible&&!previous_static_visible)a->redraw_requested=true;
            WCHAR status[64];
            if(target)swprintf(status,64,L"Target %d FPS",target);
            else wcscpy_s(status,64,static_visible?L"Static wallpaper":L"Suspended");
            tray_tip(a,status);
            if(a->preview&&!target){
                WCHAR title[128];swprintf(title,128,L"Glyphscape | %ls | %ls",scene_name(a->settings.scene),status);
                SetWindowTextW(native,title);
            }
            if(a->log){fprintf(a->log,"Adaptive target: %d FPS%s\n",target,static_visible?" (static)":"");fflush(a->log);}
            previous_target=target;previous_static_visible=static_visible;
            last_frame=now;next_frame=now;last_report=now;report_frames=0;
        }
        if(a->resize_pending&&now-a->resize_time>.15)a->rebuild=true;
        if(a->rebuild&&!blocked){
            if(!rebuild_scene(a)){log_message("Scene regeneration failed");failed=true;a->running=false;break;}
        }
        if(static_visible&&a->redraw_requested){
            if(!renderer_draw(&a->renderer,&a->scene,&a->settings)||!renderer_present(&a->renderer)){log_message("Frame presentation failed.");failed=true;a->running=false;break;}
            all_frames++;a->redraw_requested=false;
        }
        if(suspend){glfwWaitEventsTimeout(a->panel_window&&!a->settings.static_mode?1.0/30:.25);continue;}
        if(now<next_frame){double wake=next_frame-now;if(a->panel_window)wake=fmin(wake,1.0/30);wait_for_render(timer,wake);continue;}
        float delta=(float)fmin(.1,now-last_frame);last_frame=now;
        update_cursor(&a->scene,a->window,delta,a->settings.mouse);
        scene_update(&a->scene,delta,a->settings.wind);
        if(!renderer_draw(&a->renderer,&a->scene,&a->settings)){log_message("Frame rendering failed.");failed=true;a->running=false;break;}
        if(a->capture&&!a->capture_written&&now-begin>1.3)capture_frame(a);
        if(!renderer_present(&a->renderer)){log_message("Frame presentation failed.");failed=true;a->running=false;break;}
        all_frames++;report_frames++;a->redraw_requested=false;
        double interval=1.0/(double)target;
        next_frame+=interval;if(next_frame<now-interval)next_frame=now+interval;
        double after=glfwGetTime();
        if(after-last_report>=1){
            a->fps=(double)report_frames/(after-last_report);last_report=after;report_frames=0;
            if(a->preview){WCHAR title[120];swprintf(title,120,L"Glyphscape | %ls | %.0f FPS",scene_name(a->settings.scene),a->fps);SetWindowTextW(native,title);}
            else {WCHAR status[64];swprintf(status,64,L"%.0f FPS",a->fps);tray_tip(a,status);}
        }
    }
    if(a->desktop.attached)desktop_hide(&a->desktop,native);
    report_stats(a,glfwGetTime()-begin,start_cpu,all_frames);
    if(a->panel.window)close_panel_preview(a);
    if(a->settings_dirty)settings_save(&a->settings);
    if(timer)CloseHandle(timer);
    if(a->tray_added)Shell_NotifyIconW(NIM_DELETE,&a->icon);
    if(a->emergency_hotkey)UnregisterHotKey(a->controller,EXIT_WALLPAPER_HOTKEY);
    if(a->power_notification)UnregisterPowerSettingNotification(a->power_notification);
    WTSUnRegisterSessionNotification(a->controller);DestroyWindow(a->controller);
    scene_destroy(&a->scene);renderer_destroy(&a->renderer);
    if(a->desktop.attached)desktop_detach(&a->desktop,native);
    glfwDestroyWindow(a->window);glfwTerminate();return failed?1:0;
}

static RendererBackend renderer_argument(const char *command,const char *prefix){
    const char *value=strstr(command,prefix);if(!value)return RENDERER_BACKEND_NONE;
    value+=strlen(prefix);
    if(!strncmp(value,"opengl",6)&&(value[6]==0||value[6]==' '||value[6]=='\t'))return RENDERER_BACKEND_OPENGL;
    if(!strncmp(value,"d3d11",5)&&(value[5]==0||value[5]==' '||value[5]=='\t'))return RENDERER_BACKEND_D3D11;
    return RENDERER_BACKEND_NONE;
}
static bool launch_renderer(RendererBackend backend,RendererBackend fallback,bool preview,bool capture,bool open_settings,int profile,int scene){
    WCHAR path[MAX_PATH],directory[MAX_PATH],command[MAX_PATH+256],option[64];
    if(!renderer_backend_path(backend,path))return false;
    settings_exe_dir(directory);
    swprintf_s(command,MAX_PATH+256,L"\"%ls\" --renderer=%ls %ls%ls%ls",path,renderer_backend_argument(backend),
        preview?L"--preview":L"--wallpaper",capture?L" --capture":L"",open_settings?L" --settings":L"");
    if(profile>0){swprintf_s(option,64,L" --profile=%d",profile);wcscat_s(command,MAX_PATH+256,option);}
    if(scene>=0){swprintf_s(option,64,L" --scene=%d",scene);wcscat_s(command,MAX_PATH+256,option);}
    if(fallback!=RENDERER_BACKEND_NONE){swprintf_s(option,64,L" --fallback-renderer=%ls",renderer_backend_argument(fallback));wcscat_s(command,MAX_PATH+256,option);}
    STARTUPINFOW startup={0};startup.cb=sizeof startup;
    PROCESS_INFORMATION process={0};
    if(!CreateProcessW(path,command,NULL,NULL,FALSE,0,NULL,directory,&startup,&process))return false;
    CloseHandle(process.hThread);CloseHandle(process.hProcess);return true;
}

int WINAPI WinMain(HINSTANCE instance,HINSTANCE previous,LPSTR command,int show){
    Application a={0};app=&a;a.running=true;a.display_on=true;a.instance=instance;
    a.switch_to=RENDERER_BACKEND_NONE;
    if(strstr(command,"--stop")){HWND controller=FindWindowW(L"DesktopWallpaperController",L"ASCII Wallpaper Controller");if(controller)PostMessageW(controller,WM_CLOSE,0,0);return 0;}
    a.panel_requested=strstr(command,"--settings")!=NULL;
    a.capture=strstr(command,"--capture")!=NULL;
    a.preview=strstr(command,"--preview")!=NULL||a.capture;
    const char *profile=strstr(command,"--profile=");
    if(profile)a.profile_seconds=atoi(profile+10);
    if(a.capture&&a.profile_seconds<=0)a.profile_seconds=2;
    const char *selected_scene=strstr(command,"--scene=");
    int scene=selected_scene?atoi(selected_scene+8):-1;
    if(scene<0||scene>=SCENE_COUNT)scene=-1;
    bool original_preview=a.preview;
    RendererBackend current=renderer_backend_current();
    RendererBackend requested=renderer_argument(command,"--renderer=");
    a.fallback_renderer=renderer_argument(command,"--fallback-renderer=");
    if(a.fallback_renderer==current)a.fallback_renderer=RENDERER_BACKEND_NONE;
    RendererBackend desired=requested!=RENDERER_BACKEND_NONE?requested:(a.preview?current:renderer_backend_preference());
    if(desired!=current){
        if(launch_renderer(desired,current,a.preview,a.capture,a.panel_requested,a.profile_seconds,scene))return 0;
        if(!profile&&requested!=RENDERER_BACKEND_NONE)
            MessageBoxW(NULL,L"Unable to launch the selected renderer. Starting the available renderer instead.",L"Glyphscape",MB_ICONWARNING);
    }
    HANDLE singleton=NULL;
    if(!a.preview){singleton=CreateMutexW(NULL,FALSE,L"Local\\AsciiWallpaperEngine");if(!singleton||GetLastError()==ERROR_ALREADY_EXISTS){
        if(singleton)CloseHandle(singleton);
        HWND controller=FindWindowW(L"DesktopWallpaperController",L"ASCII Wallpaper Controller");
        if(a.panel_requested&&controller)PostMessageW(controller,OPEN_SETTINGS_MESSAGE,0,0);
        else MessageBoxW(NULL,L"The wallpaper is already running. Use the tray icon to control it.",L"Glyphscape",MB_OK);return 0;}}
    settings_load(&a.settings);if(GetFileAttributesW(a.settings.path)==INVALID_FILE_ATTRIBUTES)settings_save(&a.settings);
    if(scene>=0)settings_select_scene(&a.settings,scene);
    WCHAR path[MAX_PATH];settings_exe_dir(path);wcscat_s(path,MAX_PATH,a.preview?L"\\preview.log":L"\\engine.log");
    a.log=_wfopen(path,L"w");int result=run(&a,instance);
    if(a.log)fclose(a.log);if(singleton)CloseHandle(singleton);
    if(a.switch_to!=RENDERER_BACKEND_NONE){
        if(launch_renderer(a.switch_to,current,original_preview,a.capture,a.switch_open_settings,a.profile_seconds,-1))return 0;
        bool restored=launch_renderer(current,RENDERER_BACKEND_NONE,original_preview,a.capture,a.switch_open_settings,a.profile_seconds,-1);
        if(!profile)MessageBoxW(NULL,restored?L"Unable to switch renderers. The previous renderer was restarted.":L"Unable to switch renderers or restart the previous renderer.",L"Glyphscape",MB_ICONWARNING);
        return restored?0:1;
    }
    if(result!=0&&a.fallback_renderer!=RENDERER_BACKEND_NONE){
        bool restored=launch_renderer(a.fallback_renderer,RENDERER_BACKEND_NONE,original_preview,a.capture,strstr(command,"--settings")!=NULL,a.profile_seconds,-1);
        if(restored){if(!profile)MessageBoxW(NULL,L"The selected renderer failed to initialize. The previous renderer was restarted.",L"Glyphscape",MB_ICONWARNING);return 0;}
    }
    if(result!=0&&!profile)MessageBoxW(NULL,L"Unable to initialize the wallpaper. See engine.log or preview.log beside the executable.",L"Glyphscape",MB_ICONERROR);
    return result;
}
