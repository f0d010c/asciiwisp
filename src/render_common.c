#include "render_common.h"
#include <windows.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

unsigned char *renderer_atlas_pixels(void)
{
    BITMAPINFO info={0};
    info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);info.bmiHeader.biWidth=ATLAS_W;
    info.bmiHeader.biHeight=-ATLAS_H;info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;
    info.bmiHeader.biCompression=BI_RGB;
    HDC dc=CreateCompatibleDC(NULL);if(!dc)return NULL;
    void *pixels=NULL;HBITMAP bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&pixels,NULL,0);
    if(!bitmap||!pixels){if(bitmap)DeleteObject(bitmap);DeleteDC(dc);return NULL;}
    HGDIOBJ old_bitmap=SelectObject(dc,bitmap);
    HFONT font=CreateFontW(-23,0,0,0,FW_MEDIUM,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,
        CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,FIXED_PITCH|FF_MODERN,L"Consolas");
    if(!font){SelectObject(dc,old_bitmap);DeleteObject(bitmap);DeleteDC(dc);return NULL;}
    HGDIOBJ old_font=SelectObject(dc,font);
    memset(pixels,0,(size_t)ATLAS_W*ATLAS_H*4);
    SetBkMode(dc,TRANSPARENT);SetTextColor(dc,RGB(255,255,255));
    for(int i=0;i<96;i++){
        WCHAR ch=(WCHAR)(i+32);SIZE size={0};GetTextExtentPoint32W(dc,&ch,1,&size);
        int x=(i%16)*TILE_W+(TILE_W-size.cx)/2,y=(i/16)*TILE_H+(TILE_H-size.cy)/2;
        TextOutW(dc,x,y,&ch,1);
    }
    GdiFlush();
    unsigned char *rgba=(unsigned char *)pixels;
    unsigned char *atlas=malloc((size_t)ATLAS_W*ATLAS_H*2);
    if(atlas) {
        for(int y=0;y<ATLAS_H;y++)for(int x=0;x<ATLAS_W;x++){
            int base_x=x/TILE_W*TILE_W,base_y=y/TILE_H*TILE_H;
            int idx=y*ATLAS_W+x;float value=0,weights=0;
            for(int dy=-3;dy<=3;dy++)for(int dx=-3;dx<=3;dx++){
                int sx=x+dx,sy=y+dy;if(sx<base_x||sx>=base_x+TILE_W||sy<base_y||sy>=base_y+TILE_H)continue;
                float w=expf(-(float)(dx*dx+dy*dy)/5.5f);
                value+=(float)rgba[(sy*ATLAS_W+sx)*4]*w;weights+=w;
            }
            atlas[idx*2]=rgba[idx*4];atlas[idx*2+1]=(unsigned char)fminf(255,value/weights*2.5f);
        }
    }
    SelectObject(dc,old_font);SelectObject(dc,old_bitmap);DeleteObject(font);DeleteObject(bitmap);DeleteDC(dc);
    return atlas;
}

void renderer_frame_uniforms(RenderUniforms *u,const Scene *s,const Settings *options)
{
    memset(u,0,sizeof *u);
    u->resolution[0]=(float)s->width;u->resolution[1]=(float)s->height;
    u->cell[0]=(float)s->cell_width;u->cell[1]=(float)s->cell_height;
    u->clock=s->clock;u->wind=options->wind;u->glow=options->glow;u->brightness=options->brightness;
    u->mouse_pos[0]=s->mouse_x;u->mouse_pos[1]=s->mouse_y;u->mouse_strength=s->mouse_strength;
    const float palette[4][3]={{1,.77f,.35f},{.70f,.86f,1},{.69f,.95f,.48f},{.38f,.76f,.37f}};
    float phase=fmodf(s->clock/((float)options->season_minutes*60)*4+(float)(s->theme==1?2:s->theme==2?1:0),4);
    int current=(int)phase,next=(current+1)%4;float blend=phase-(float)current;
    blend=blend*blend*(3-2*blend);
    for(int i=0;i<3;i++)u->season_tint[i]=palette[current][i]+(palette[next][i]-palette[current][i])*blend;
    u->season_mix=options->seasonal&&s->scene_id==SCENE_FOREST?.64f:0;
}

void renderer_clear_color(float color[4],int scene)
{
    const float colors[SCENE_COUNT][3]={
        {.009f,.0095f,.014f},{.008f,.009f,.021f},{.006f,.015f,.024f},{.009f,.010f,.018f},
        {.008f,.009f,.021f},{.018f,.008f,.010f},{.005f,.012f,.021f},{.018f,.008f,.017f}
    };
    if(scene<0||scene>=SCENE_COUNT)scene=SCENE_FOREST;
    memcpy(color,colors[scene],3*sizeof(float));color[3]=1;
}
