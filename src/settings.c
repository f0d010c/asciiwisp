#include "settings.h"
#include "scene.h"
#include <wchar.h>
#include <stdlib.h>
#include <stdio.h>
#include <errno.h>

static int clampi(int value,int lo,int hi){return value<lo?lo:value>hi?hi:value;}
void settings_exe_dir(WCHAR path[MAX_PATH]){
    GetModuleFileNameW(NULL,path,MAX_PATH);
    WCHAR *slash=wcsrchr(path,L'\\');if(slash)*slash=0;
}
static int read_i(const Settings *s,const WCHAR *key,int fallback,int lo,int hi){
    return clampi((int)GetPrivateProfileIntW(L"wallpaper",key,fallback,s->path),lo,hi);
}
static bool write_i(const WCHAR *path,const WCHAR *key,int value){
    WCHAR text[32];swprintf(text,32,L"%d",value);return WritePrivateProfileStringW(L"wallpaper",key,text,path)!=0;
}
static void history_path(const Settings *s,WCHAR path[MAX_PATH]){
    wcscpy_s(path,MAX_PATH,s->path);
    WCHAR *slash=wcsrchr(path,L'\\');
    if(slash)wcscpy_s(slash+1,MAX_PATH-(size_t)(slash+1-path),L"seed_history.txt");
}
uint32_t *settings_seed_history(const Settings *s,int scene,size_t *count){
    *count=0;size_t capacity=0;uint32_t *values=NULL;WCHAR path[MAX_PATH];history_path(s,path);
    FILE *file=_wfopen(path,L"r");if(!file)return NULL;
    int id;unsigned value;char line[96];
    while(fgets(line,sizeof line,file)){
        if(sscanf(line,"%d %u",&id,&value)!=2||id!=scene)continue;
        bool duplicate=false;for(size_t i=0;i<*count;i++)if(values[i]==value){duplicate=true;break;}
        if(duplicate)continue;
        if(*count==capacity){
            size_t next=capacity?capacity*2:32;
            uint32_t *expanded=realloc(values,next*sizeof *values);
            if(!expanded)break;
            values=expanded;capacity=next;
        }
        values[(*count)++]=(uint32_t)value;
    }
    fclose(file);return values;
}
static void record_seed(const Settings *s,int scene,uint32_t seed){
    size_t count=0;uint32_t *values=settings_seed_history(s,scene,&count);
    for(size_t i=0;i<count;i++)if(values[i]==seed){free(values);return;}
    free(values);WCHAR path[MAX_PATH];history_path(s,path);
    FILE *file=_wfopen(path,L"a");
    if(file){fprintf(file,"%d %u\n",scene,seed);fclose(file);}
}
void settings_select_seed(Settings *s,uint32_t seed){
    record_seed(s,s->scene,s->seed);s->seed=seed;s->scene_seeds[s->scene]=seed;record_seed(s,s->scene,seed);
}
void settings_select_scene(Settings *s,int scene){
    if(scene<0||scene>=SCENE_COUNT)return;
    record_seed(s,s->scene,s->seed);s->scene_seeds[s->scene]=s->seed;
    s->scene=scene;s->seed=s->scene_seeds[scene];record_seed(s,scene,s->seed);
}
void settings_regenerate(Settings *s){
    LARGE_INTEGER timestamp;QueryPerformanceCounter(&timestamp);
    uint32_t seed=(uint32_t)timestamp.QuadPart^(uint32_t)(timestamp.QuadPart>>32)^s->seed;
    seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;
    if(seed==s->seed)seed+=0x9e3779b9u;
    settings_select_seed(s,seed);
}
static void read_values(Settings *s){
    s->fps=read_i(s,L"fps",180,15,240);s->partial_fps=read_i(s,L"partial_fps",60,10,120);
    s->cell_width=read_i(s,L"cell_width",9,6,24);s->cell_height=read_i(s,L"cell_height",13,9,36);
    s->theme=read_i(s,L"theme",0,0,2);s->scene=read_i(s,L"scene",0,0,SCENE_COUNT-1);
    s->wind=(float)read_i(s,L"wind_percent",100,0,250)/100;
    s->glow=(float)read_i(s,L"glow_percent",80,0,200)/100;
    s->brightness=(float)read_i(s,L"brightness_percent",110,20,180)/100;
    s->idle_seconds=read_i(s,L"idle_seconds",300,0,3600);
    s->mouse=(float)read_i(s,L"mouse_percent",65,0,200)/100;
    s->seasonal=read_i(s,L"seasonal",1,0,1)!=0;
    s->show_preview=read_i(s,L"show_preview",0,0,1)!=0;
    s->static_mode=read_i(s,L"static_mode",0,0,1)!=0;
    s->season_minutes=read_i(s,L"season_minutes",20,1,120);
    uint32_t legacy=(uint32_t)GetPrivateProfileIntW(L"wallpaper",L"seed",182704,s->path);
    for(int i=0;i<SCENE_COUNT;i++){WCHAR key[24];swprintf(key,24,L"seed_%d",i);s->scene_seeds[i]=(uint32_t)GetPrivateProfileIntW(L"wallpaper",key,legacy,s->path);}
    s->seed=s->scene_seeds[s->scene];
}
void settings_load(Settings *s){
    ZeroMemory(s,sizeof *s);settings_exe_dir(s->path);
    wcscat_s(s->path,MAX_PATH,L"\\settings.ini");
    read_values(s);record_seed(s,s->scene,s->seed);
}
static bool write_values(const Settings *s,const WCHAR *path){
    bool ok=true;
    ok &= write_i(path,L"fps",s->fps);ok &= write_i(path,L"partial_fps",s->partial_fps);
    ok &= write_i(path,L"cell_width",s->cell_width);ok &= write_i(path,L"cell_height",s->cell_height);
    ok &= write_i(path,L"theme",s->theme);ok &= write_i(path,L"scene",s->scene);
    ok &= write_i(path,L"wind_percent",(int)(s->wind*100+.5f));ok &= write_i(path,L"glow_percent",(int)(s->glow*100+.5f));
    ok &= write_i(path,L"brightness_percent",(int)(s->brightness*100+.5f));ok &= write_i(path,L"idle_seconds",s->idle_seconds);
    ok &= write_i(path,L"mouse_percent",(int)(s->mouse*100+.5f));ok &= write_i(path,L"seasonal",s->seasonal?1:0);
    ok &= write_i(path,L"season_minutes",s->season_minutes);ok &= write_i(path,L"show_preview",s->show_preview?1:0);
    ok &= write_i(path,L"static_mode",s->static_mode?1:0);
    for(int i=0;i<SCENE_COUNT;i++){
        WCHAR key[24],value[32];swprintf(key,24,L"seed_%d",i);
        swprintf(value,32,L"%u",i==s->scene?s->seed:s->scene_seeds[i]);
        ok &= WritePrivateProfileStringW(L"wallpaper",key,value,path)!=0;
    }
    WCHAR seed[32];swprintf(seed,32,L"%u",s->seed);
    ok &= WritePrivateProfileStringW(L"wallpaper",L"seed",seed,path)!=0;
    return ok;
}
bool settings_save(const Settings *s){return write_values(s,s->path);}
bool settings_save_preset(const Settings *s,const WCHAR *path){
    if(!path||!*path)return false;
    bool ok=write_values(s,path);
    if(ok)ok=WritePrivateProfileStringW(L"preset",L"format",L"Glyphscape 1",path)!=0;
    return ok;
}
static bool has_integer(const WCHAR *path,const WCHAR *key,unsigned long minimum,unsigned long maximum){
    WCHAR text[48],*end=NULL;
    if(!GetPrivateProfileStringW(L"wallpaper",key,L"",text,48,path))return false;
    errno=0;unsigned long value=wcstoul(text,&end,10);
    return text[0]!=L'-'&&errno!=ERANGE&&end!=text&&*end==0&&value>=minimum&&value<=maximum;
}
bool settings_load_preset(Settings *s,const WCHAR *path){
    DWORD attributes=GetFileAttributesW(path);
    if(attributes==INVALID_FILE_ATTRIBUTES||(attributes&FILE_ATTRIBUTE_DIRECTORY))return false;
    if(!has_integer(path,L"scene",0,SCENE_COUNT-1)||!has_integer(path,L"seed",0,UINT32_MAX)||
        !has_integer(path,L"cell_width",6,24)||!has_integer(path,L"cell_height",9,36)||
        !has_integer(path,L"fps",15,240))return false;
    Settings loaded=*s;
    wcscpy_s(loaded.path,MAX_PATH,path);read_values(&loaded);
    wcscpy_s(loaded.path,MAX_PATH,s->path);
    record_seed(s,s->scene,s->seed);
    *s=loaded;
    for(int i=0;i<SCENE_COUNT;i++)record_seed(s,i,s->scene_seeds[i]);
    return true;
}
void settings_presets_dir(WCHAR path[MAX_PATH]){
    WCHAR exe[MAX_PATH],candidate[MAX_PATH],cmake[MAX_PATH];
    settings_exe_dir(exe);
    swprintf(candidate,MAX_PATH,L"%ls\\..\\..\\CMakeLists.txt",exe);
    if(GetFullPathNameW(candidate,MAX_PATH,cmake,NULL)&&GetFileAttributesW(cmake)!=INVALID_FILE_ATTRIBUTES){
        swprintf(candidate,MAX_PATH,L"%ls\\..\\..\\presets",exe);
        if(!GetFullPathNameW(candidate,MAX_PATH,path,NULL))path[0]=0;
    }else{
        swprintf(path,MAX_PATH,L"%ls\\presets",exe);
    }
    if(path[0])CreateDirectoryW(path,NULL);
}

static const WCHAR *run_key=L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
static const WCHAR *run_name=L"AsciiWallpaperEngine";
bool settings_startup_enabled(void){
    HKEY key; if(RegOpenKeyExW(HKEY_CURRENT_USER,run_key,0,KEY_QUERY_VALUE,&key)!=ERROR_SUCCESS)return false;
    LONG result=RegQueryValueExW(key,run_name,NULL,NULL,NULL,NULL);RegCloseKey(key);return result==ERROR_SUCCESS;
}
bool settings_set_startup(bool enabled){
    HKEY key;if(RegOpenKeyExW(HKEY_CURRENT_USER,run_key,0,KEY_SET_VALUE,&key)!=ERROR_SUCCESS)return false;
    LONG result;
    if(enabled){
        WCHAR exe[MAX_PATH],command[MAX_PATH+40];GetModuleFileNameW(NULL,exe,MAX_PATH);
        swprintf(command,MAX_PATH+40,L"\"%ls\" --wallpaper",exe);
        result=RegSetValueExW(key,run_name,0,REG_SZ,(const BYTE *)command,(DWORD)((wcslen(command)+1)*sizeof(WCHAR)));
    }else result=RegDeleteValueW(key,run_name);
    RegCloseKey(key);return result==ERROR_SUCCESS||(!enabled&&result==ERROR_FILE_NOT_FOUND);
}
