#include "renderer.h"
#include <windows.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#define TILE_W 24
#define TILE_H 32
#define ATLAS_W (TILE_W*16)
#define ATLAS_H (TILE_H*6)

static const char *vertex_shader=
    "#version 330 core\n"
    "layout(location=0) in vec3 positionGlyph;\n"
    "layout(location=1) in vec4 tint;\n"
    "layout(location=2) in vec2 kindPhase;\n"
    "uniform vec2 resolution;uniform vec2 cell;uniform float clockTime;uniform float wind;\n"
    "uniform vec2 mousePos;uniform float mouseStrength;uniform vec3 seasonTint;uniform float seasonMix;\n"
    "out vec2 uv;out vec4 color;flat out float kind;\n"
    "const vec2 corners[4]=vec2[4](vec2(0,0),vec2(1,0),vec2(0,1),vec2(1,1));\n"
    "void main(){\n"
    " vec2 corner=corners[gl_VertexID];vec2 pos=positionGlyph.xy;"
    " kind=kindPhase.x;float phase=kindPhase.y;float height=clamp(0.875-pos.y/resolution.y,0.0,0.8);\n"
    " if(kind>0.5&&kind<2.5){float gust=sin(clockTime*0.52-pos.x/resolution.y*5.7+pos.y/resolution.y*4.2)"
    " +0.45*sin(clockTime*1.1-pos.x/resolution.y*7.0);"
    " pos.x+=gust*height*height*resolution.y*0.018*wind;"
    " vec2 fromMouse=pos-mousePos;float proximity=max(0.0,1.0-length(fromMouse)/(resolution.y*.14));"
    " pos+=fromMouse*proximity*proximity*mouseStrength*0.035*height;"
    " if(kind>1.5)pos.y+=sin(clockTime*1.13+phase)*0.55*wind;}\n"
    " float motionTime=clockTime*wind;float normalizedY=pos.y/resolution.y;"
    " if(kind==7.0){float travel=sin(motionTime*1.35-pos.x/resolution.x*12.0+normalizedY*23.0+phase*.21);"
    " pos.y+=travel*cell.y*(.24+.32*normalizedY);pos.x+=sin(motionTime*.7+phase)*cell.x*.14;}"
    " if(kind==8.0){float speed=.48+.35*(.5+.5*sin(phase));"
    " pos.y=mod(pos.y+motionTime*resolution.y*speed,resolution.y);"
    " pos.x=mod(pos.x-motionTime*resolution.y*(.025+.015*sin(phase)),resolution.x);}"
    " if(kind==10.0||kind==16.0){pos.x+=sin(motionTime*.17+pos.y/resolution.y*5.7+phase*.38)*cell.x*1.20;"
    " pos.y+=sin(motionTime*.13+phase+pos.x/resolution.x*4.4)*cell.y*.60;}"
    " if(kind==12.0){pos.y=resolution.y*.14+mod(pos.y-resolution.y*.14-motionTime*resolution.y*(.052+.02*sin(phase)),resolution.y*.70);"
    " pos.x+=sin(motionTime*.78+phase+pos.y/resolution.y*8.0)*resolution.y*.045;}"
    " if(kind==13.0){float ribbon=sin(motionTime*.36-pos.x/resolution.x*8.0+phase*.16)+.40*sin(motionTime*.68+pos.x/resolution.x*17.0);"
    " pos.y+=ribbon*resolution.y*.016;pos.x+=sin(motionTime*.19+pos.y/resolution.y*4.6)*cell.x*.9;}"
    " if(kind==14.0)pos.x+=sin(motionTime*1.3+phase)*cell.x*.22;"
    " if(kind==17.0){float angle=motionTime*.014;"
    " vec2 center=vec2(resolution.x*.50,resolution.y*.50);float c=cos(angle),s=sin(angle);"
    " vec2 offsetFromCenter=pos-center;"
    " vec2 disk=vec2(dot(offsetFromCenter,vec2(.9781476,.2079117)),dot(offsetFromCenter,vec2(-.2079117,.9781476))*1.90);"
    " disk=mat2(c,s,-s,c)*disk;disk.y/=1.90;"
    " pos=center+mat2(.9781476,.2079117,-.2079117,.9781476)*disk;}"
    " if(kind==7.0||kind==10.0||kind==13.0||kind==17.0){vec2 away=pos-mousePos;"
    " float nearMouse=max(0.0,1.0-length(away)/(resolution.y*.12));pos+=away*nearMouse*nearMouse*mouseStrength*.05;}"
    " vec2 scale=cell*vec2(1.38,1.35);if(kind==8.0)scale*=vec2(.90,1.55);"
    " vec2 offset=(corner-0.5)*scale;"
    " if(kind>3.5&&kind<4.5){float c=cos(phase),s=sin(phase);offset=mat2(c,s,-s,c)*offset*.91;}"
    " if(kind==6.0||kind==12.0)offset*=1.5;"
    " vec2 pixel=pos+offset;"
    " gl_Position=vec4(pixel.x/resolution.x*2.0-1.0,1.0-pixel.y/resolution.y*2.0,0,1);"
    " float ch=clamp(positionGlyph.z-32.0,0.0,95.0);vec2 tile=vec2(mod(ch,16.0),floor(ch/16.0));"
    " uv=(tile+mix(vec2(0.02),vec2(0.98),corner))/vec2(16.0,6.0);"
    " color=tint; if(kind>1.5&&kind<2.5){color.a*=0.93+0.07*sin(clockTime*1.1+phase);"
    " color.rgb*=0.94+0.12*sin(clockTime*0.65+phase*2.3);}"
    " if((kind>1.5&&kind<2.5)||(kind>3.5&&kind<4.5)){float lum=max(color.r,max(color.g,color.b));"
    " color.rgb=mix(color.rgb,seasonTint*lum,seasonMix);}"
    " if(kind>2.5&&kind<3.5){float star=sin(clockTime*(0.6+0.15*sin(phase))+phase);color.a*=0.58+0.42*star*star;}"
    " if(kind==7.0){float crest=.5+.5*sin(motionTime*1.4+phase+pos.x/resolution.x*15.0);color.rgb*=.78+.32*crest;}"
    " if(kind==8.0){color.a*=.78+.22*sin(motionTime+phase);}"
    " if(kind==9.0){color.a*=.84+.16*abs(sin(clockTime*.67+phase));}"
    " if(kind==10.0||kind==16.0){color.a*=.82+.18*sin(motionTime*.32+phase);}"
    " if(kind==11.0){float heat=.66+.34*sin(motionTime*2.7-normalizedY*21.0+phase*.17);"
    " color.rgb*=.78+.32*heat;color.a*=.87+.13*heat;}"
    " if(kind==12.0){float y=pos.y/resolution.y;color.a*=smoothstep(.14,.28,y)*(1.0-smoothstep(.72,.84,y));"
    " color.a*=.68+.32*abs(sin(clockTime*2.3+phase));}"
    " if(kind==13.0){float pulse=.5+.5*sin(motionTime*.55-pos.x/resolution.x*10.0+normalizedY*8.0);"
    " color.rgb*=.84+.25*pulse;color.a*=.72+.28*pulse;}"
    " if(kind==14.0)color.a*=.71+.29*abs(sin(motionTime*1.5+phase));"
    " if(kind==15.0){float flash=pow(max(0.0,sin(motionTime*.43+.9)),64.0);color.a*=flash;}"
    " if(kind==17.0){color.a*=.86+.14*abs(sin(motionTime*.7+phase));}"
    "}\n";
static const char *fragment_shader=
    "#version 330 core\n"
    "in vec2 uv;in vec4 color;flat in float kind;out vec4 FragColor;\n"
    "uniform sampler2D atlas;uniform float glow;uniform float brightness;\n"
    "void main(){vec2 mask=texture(atlas,uv).rg;"
    " float strength=kind==6.0?1.8:kind==5.0?0.25:kind==8.0?0.45:kind==16.0?0.46:kind==15.0?1.9:kind>1.5?1.12:0.42;"
    " float halo=mask.g*glow*strength;"
    " float opacity=clamp(mask.r+halo,0.0,1.0)*color.a;"
    " vec3 rgb=clamp(color.rgb*brightness*(0.76+0.38*mask.r),0.0,1.0);"
    " FragColor=vec4(rgb,opacity);}\n";
static GLuint compile_shader(GLenum type,const char *source,FILE *log)
{
    GLuint shader=glCreateShader(type);
    glShaderSource(shader,1,&source,NULL);glCompileShader(shader);
    GLint ok=0;glGetShaderiv(shader,GL_COMPILE_STATUS,&ok);
    if(!ok){char message[2048];glGetShaderInfoLog(shader,sizeof message,NULL,message);
        if(log)fprintf(log,"Shader error: %s\n",message);glDeleteShader(shader);return 0;}
    return shader;
}

static GLuint make_program(FILE *log)
{
    GLuint vertex=compile_shader(GL_VERTEX_SHADER,vertex_shader,log);
    GLuint fragment=compile_shader(GL_FRAGMENT_SHADER,fragment_shader,log);
    if(!vertex||!fragment){if(vertex)glDeleteShader(vertex);if(fragment)glDeleteShader(fragment);return 0;}
    GLuint program=glCreateProgram();glAttachShader(program,vertex);glAttachShader(program,fragment);glLinkProgram(program);
    glDeleteShader(vertex);glDeleteShader(fragment);
    GLint ok;glGetProgramiv(program,GL_LINK_STATUS,&ok);
    if(!ok){char message[2048];glGetProgramInfoLog(program,sizeof message,NULL,message);
        if(log)fprintf(log,"Link error: %s\n",message);glDeleteProgram(program);return 0;}
    return program;
}

static GLuint make_atlas(void)
{
    BITMAPINFO info={0};
    info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);info.bmiHeader.biWidth=ATLAS_W;
    info.bmiHeader.biHeight=-ATLAS_H;info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;
    info.bmiHeader.biCompression=BI_RGB;
    HDC dc=CreateCompatibleDC(NULL);if(!dc)return 0;
    void *pixels=NULL;HBITMAP bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&pixels,NULL,0);
    if(!bitmap||!pixels){if(bitmap)DeleteObject(bitmap);DeleteDC(dc);return 0;}
    HGDIOBJ old_bitmap=SelectObject(dc,bitmap);
    HFONT font=CreateFontW(-23,0,0,0,FW_MEDIUM,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,
        CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,FIXED_PITCH|FF_MODERN,L"Consolas");
    if(!font){SelectObject(dc,old_bitmap);DeleteObject(bitmap);DeleteDC(dc);return 0;}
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
    if(!atlas)return 0;
    GLuint texture;glGenTextures(1,&texture);glBindTexture(GL_TEXTURE_2D,texture);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
    glPixelStorei(GL_UNPACK_ALIGNMENT,1);
    glTexImage2D(GL_TEXTURE_2D,0,GL_RG8,ATLAS_W,ATLAS_H,0,GL_RG,GL_UNSIGNED_BYTE,atlas);
    free(atlas);return texture;
}

bool renderer_create(Renderer *r,FILE *log)
{
    memset(r,0,sizeof *r);
    r->program=make_program(log);r->atlas=make_atlas();
    if(!r->program||!r->atlas){renderer_destroy(r);return false;}
    glGenVertexArrays(2,r->vao);glGenBuffers(2,r->vbo);
    for(int i=0;i<2;i++){
        glBindVertexArray(r->vao[i]);glBindBuffer(GL_ARRAY_BUFFER,r->vbo[i]);
        glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,sizeof(Glyph),(void *)offsetof(Glyph,x));
        glVertexAttribPointer(1,4,GL_FLOAT,GL_FALSE,sizeof(Glyph),(void *)offsetof(Glyph,red));
        glVertexAttribPointer(2,2,GL_FLOAT,GL_FALSE,sizeof(Glyph),(void *)offsetof(Glyph,kind));
        for(GLuint a=0;a<3;a++){glEnableVertexAttribArray(a);glVertexAttribDivisor(a,1);}
    }
    glUseProgram(r->program);
    glUniform1i(glGetUniformLocation(r->program,"atlas"),0);
    r->res=glGetUniformLocation(r->program,"resolution");r->cell=glGetUniformLocation(r->program,"cell");
    r->time=glGetUniformLocation(r->program,"clockTime");r->wind=glGetUniformLocation(r->program,"wind");
    r->glow=glGetUniformLocation(r->program,"glow");r->brightness=glGetUniformLocation(r->program,"brightness");
    r->mouse_pos=glGetUniformLocation(r->program,"mousePos");r->mouse_strength=glGetUniformLocation(r->program,"mouseStrength");
    r->season_tint=glGetUniformLocation(r->program,"seasonTint");r->season_mix=glGetUniformLocation(r->program,"seasonMix");
    glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_DEPTH_TEST);glDisable(GL_CULL_FACE);return glGetError()==GL_NO_ERROR;
}

bool renderer_upload(Renderer *r,const Scene *s)
{
    r->width=s->width;r->height=s->height;r->cell_width=s->cell_width;r->cell_height=s->cell_height;
    r->static_count=s->count;r->particle_count=s->particle_count;
    glBindBuffer(GL_ARRAY_BUFFER,r->vbo[0]);
    glBufferData(GL_ARRAY_BUFFER,(GLsizeiptr)(s->count*sizeof(Glyph)),s->glyphs,GL_STATIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER,r->vbo[1]);
    glBufferData(GL_ARRAY_BUFFER,(GLsizeiptr)(s->particle_count*sizeof(Glyph)),NULL,GL_STREAM_DRAW);
    return glGetError()==GL_NO_ERROR;
}

void renderer_draw(Renderer *r,const Scene *s,const Settings *options)
{
    glViewport(0,0,r->width,r->height);
    switch(s->scene_id){
    case SCENE_GALAXY:case SCENE_NEBULA:glClearColor(.008f,.009f,.021f,1);break;
    case SCENE_OCEAN:glClearColor(.006f,.015f,.024f,1);break;
    case SCENE_CITY:glClearColor(.009f,.010f,.018f,1);break;
    case SCENE_VOLCANO:glClearColor(.018f,.008f,.010f,1);break;
    case SCENE_AURORA:glClearColor(.005f,.012f,.021f,1);break;
    case SCENE_SAKURA:glClearColor(.018f,.008f,.017f,1);break;
    default:glClearColor(.009f,.0095f,.014f,1);break;
    }
    glClear(GL_COLOR_BUFFER_BIT);
    glUseProgram(r->program);glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,r->atlas);
    glUniform2f(r->res,(float)r->width,(float)r->height);
    glUniform2f(r->cell,(float)r->cell_width,(float)r->cell_height);
    glUniform1f(r->time,s->clock);glUniform1f(r->wind,options->wind);
    glUniform1f(r->glow,options->glow);glUniform1f(r->brightness,options->brightness);
    glUniform2f(r->mouse_pos,s->mouse_x,s->mouse_y);
    glUniform1f(r->mouse_strength,s->mouse_strength);
    const float palette[4][3]={{1,.77f,.35f},{.70f,.86f,1},{.69f,.95f,.48f},{.38f,.76f,.37f}};
    float phase=fmodf(s->clock/((float)options->season_minutes*60)*4+(float)(s->theme==1?2:s->theme==2?1:0),4);
    int current=(int)phase,next=(current+1)%4;float blend=phase-(float)current;
    blend=blend*blend*(3-2*blend);
    float seasonal_color[3];
    for(int i=0;i<3;i++)seasonal_color[i]=palette[current][i]+(palette[next][i]-palette[current][i])*blend;
    glUniform3fv(r->season_tint,1,seasonal_color);
    glUniform1f(r->season_mix,options->seasonal&&s->scene_id==SCENE_FOREST?.64f:0);
    glBindVertexArray(r->vao[0]);glDrawArraysInstanced(GL_TRIANGLE_STRIP,0,4,(GLsizei)r->static_count);
    if(r->particle_count){
        glBindVertexArray(r->vao[1]);glBindBuffer(GL_ARRAY_BUFFER,r->vbo[1]);
        glBufferSubData(GL_ARRAY_BUFFER,0,(GLsizeiptr)(r->particle_count*sizeof(Glyph)),s->particle_glyphs);
        glDrawArraysInstanced(GL_TRIANGLE_STRIP,0,4,(GLsizei)r->particle_count);
    }
}

void renderer_destroy(Renderer *r)
{
    if(r->program)glDeleteProgram(r->program);
    if(r->atlas)glDeleteTextures(1,&r->atlas);
    glDeleteBuffers(2,r->vbo);glDeleteVertexArrays(2,r->vao);memset(r,0,sizeof *r);
}
