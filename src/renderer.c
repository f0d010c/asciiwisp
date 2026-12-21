#include "renderer.h"
#include "render_common.h"
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <windows.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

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
    unsigned char *atlas=renderer_atlas_pixels();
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

void renderer_window_hints(void)
{
    glfwWindowHint(GLFW_CLIENT_API,GLFW_OPENGL_API);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR,3);glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR,3);
    glfwWindowHint(GLFW_OPENGL_PROFILE,GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_DEPTH_BITS,0);glfwWindowHint(GLFW_STENCIL_BITS,0);glfwWindowHint(GLFW_SAMPLES,0);
}
static void make_current(Renderer *r)
{
    if(glfwGetCurrentContext()!=r->window)glfwMakeContextCurrent(r->window);
}
bool renderer_create(Renderer *r,GLFWwindow *window,FILE *log)
{
    memset(r,0,sizeof *r);
    r->window=window;make_current(r);
    int version=gladLoadGL((GLADloadfunc)glfwGetProcAddress);
    if(!version){if(log)fprintf(log,"OpenGL loader failed.\n");return false;}
    if(log)fprintf(log,"OpenGL %d.%d | %s\n",GLAD_VERSION_MAJOR(version),GLAD_VERSION_MINOR(version),(const char *)glGetString(GL_RENDERER));
    glfwSwapInterval(0);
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
    make_current(r);
    r->width=s->width;r->height=s->height;r->cell_width=s->cell_width;r->cell_height=s->cell_height;
    r->static_count=s->count;r->particle_count=s->particle_count;
    glBindBuffer(GL_ARRAY_BUFFER,r->vbo[0]);
    glBufferData(GL_ARRAY_BUFFER,(GLsizeiptr)(s->count*sizeof(Glyph)),s->glyphs,GL_STATIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER,r->vbo[1]);
    glBufferData(GL_ARRAY_BUFFER,(GLsizeiptr)(s->particle_count*sizeof(Glyph)),NULL,GL_STREAM_DRAW);
    return glGetError()==GL_NO_ERROR;
}

bool renderer_draw(Renderer *r,const Scene *s,const Settings *options)
{
    make_current(r);
    glViewport(0,0,r->width,r->height);
    float clear_color[4];renderer_clear_color(clear_color,s->scene_id);
    glClearColor(clear_color[0],clear_color[1],clear_color[2],clear_color[3]);
    glClear(GL_COLOR_BUFFER_BIT);
    RenderUniforms u;renderer_frame_uniforms(&u,s,options);
    glUseProgram(r->program);glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,r->atlas);
    glUniform2fv(r->res,1,u.resolution);glUniform2fv(r->cell,1,u.cell);
    glUniform1f(r->time,u.clock);glUniform1f(r->wind,u.wind);
    glUniform1f(r->glow,u.glow);glUniform1f(r->brightness,u.brightness);
    glUniform2fv(r->mouse_pos,1,u.mouse_pos);glUniform1f(r->mouse_strength,u.mouse_strength);
    glUniform3fv(r->season_tint,1,u.season_tint);glUniform1f(r->season_mix,u.season_mix);
    glBindVertexArray(r->vao[0]);glDrawArraysInstanced(GL_TRIANGLE_STRIP,0,4,(GLsizei)r->static_count);
    if(r->particle_count){
        glBindVertexArray(r->vao[1]);glBindBuffer(GL_ARRAY_BUFFER,r->vbo[1]);
        glBufferSubData(GL_ARRAY_BUFFER,0,(GLsizeiptr)(r->particle_count*sizeof(Glyph)),s->particle_glyphs);
        glDrawArraysInstanced(GL_TRIANGLE_STRIP,0,4,(GLsizei)r->particle_count);
    }
    return true;
}

bool renderer_present(Renderer *r){make_current(r);glfwSwapBuffers(r->window);return true;}

bool renderer_read_bgr(Renderer *r,unsigned char *pixels,size_t stride)
{
    if(stride!=(((size_t)r->width*3+3u)&~3u))return false;
    make_current(r);glPixelStorei(GL_PACK_ALIGNMENT,4);
    glReadBuffer(GL_BACK);glReadPixels(0,0,r->width,r->height,GL_BGR,GL_UNSIGNED_BYTE,pixels);
    return glGetError()==GL_NO_ERROR;
}

void renderer_destroy(Renderer *r)
{
    if(!r->window)return;
    make_current(r);
    if(r->program)glDeleteProgram(r->program);
    if(r->atlas)glDeleteTextures(1,&r->atlas);
    if(r->vbo[0]||r->vbo[1])glDeleteBuffers(2,r->vbo);
    if(r->vao[0]||r->vao[1])glDeleteVertexArrays(2,r->vao);
    memset(r,0,sizeof *r);
}
