#include "scene_internal.h"
#include <math.h>
#include <string.h>

#define PI 3.14159265358979323846f
enum {
    GLYPH_STAR=3, GLYPH_HAZE=5, GLYPH_WAVE=7, GLYPH_RAIN=8, GLYPH_NEON=9,
    GLYPH_NEBULA=10, GLYPH_LAVA=11, GLYPH_EMBER=12, GLYPH_AURORA=13,
    GLYPH_REFLECTION=14, GLYPH_LIGHTNING=15, GLYPH_SMOKE=16, GLYPH_GALAXY=17
};

typedef struct {
    Scene *scene;
    uint32_t seed;
    int columns,rows;
    float aspect;
} Grid;

typedef struct {
    float x,y,u,v,r,q,n,world_x,world_y;
    int col,row;
} Sample;

static float sq(float x) { return x*x; }
static float smooth(float a,float b,float x) {
    float t=scene_clamp((x-a)/(b-a),0,1);
    return t*t*(3-2*t);
}
static float fractal(float x,float y,uint32_t seed) {
    return .57f*scene_noise(x,y,seed)+.28f*scene_noise(x*2.15f,y*2.15f,seed+7)+
           .15f*scene_noise(x*4.6f,y*4.6f,seed+17);
}
static Sample sample_at(const Grid *grid,int col,int row) {
    Scene *s=grid->scene;
    Sample p={0};
    p.col=col;p.row=row;
    p.x=((float)col+.5f)*s->cell_width;p.y=((float)row+.5f)*s->cell_height;
    p.u=p.x/s->width;p.v=p.y/s->height;
    p.world_x=(p.u-.55f)*grid->aspect;p.world_y=p.v-.5f;
    p.r=scene_cell_noise(col,row,grid->seed);p.q=scene_cell_noise(col,row,grid->seed+17);
    p.n=fractal(p.world_x*9,p.world_y*9,grid->seed);
    return p;
}
static Glyph glyph(const Grid *grid,const Sample *p,const char *symbols,float r,float g,float b,float alpha,float kind,float phase) {
    size_t n=strlen(symbols);
    unsigned k=(unsigned)(scene_hash(p->col,p->row,grid->seed+39)%n);
    return (Glyph){p->x,p->y,(float)(unsigned char)symbols[k],r,g,b,alpha,kind,phase};
}
static bool put_star(const Grid *grid,const Sample *p,float density,float warmth) {
    if(p->r>density)return true;
    float lum=.21f+.7f*p->q*p->q;
    return scene_append(grid->scene,glyph(grid,p,"...+*",lum,lum*(.90f+.07f*warmth),lum*(1-.15f*warmth),
        .42f+.48f*p->q,GLYPH_STAR,p->q*2*PI));
}
static bool append_weather(const Grid *grid,int count,bool ember) {
    Scene *s=grid->scene;
    for(int i=0;i<count;i++){
        float x=scene_cell_noise(i,4,grid->seed+790);
        float y=scene_cell_noise(i,8,grid->seed+791);
        float q=scene_cell_noise(i,9,grid->seed+796);
        Glyph g={x*s->width,y*s->height,'/',.35f,.54f,.72f,.24f+q*.40f,GLYPH_RAIN,q*2*PI};
        if(ember) {
            g.x=(.58f+(x-.5f)*.38f)*s->width;g.y=(.20f+y*.66f)*s->height;
            g.glyph=(float)(unsigned char)".+*o"[i%4];
            g.red=1;g.green=.24f+.55f*q;g.blue=.06f+.10f*q;g.alpha=.42f+.45f*q;g.kind=GLYPH_EMBER;
        }else if(s->scene_id==SCENE_CITY) {
            g.red=.33f+.18f*q;g.green=.55f+.15f*q;g.blue=.84f;g.alpha=.20f+.42f*q;
            g.glyph=(float)(unsigned char)(i%5==0?'|':'/');
        }
        if(!scene_append(s,g))return false;
    }
    return true;
}
static float segment_dist(float x,float y,float ax,float ay,float bx,float by) {
    float dx=bx-ax,dy=by-ay;
    float t=scene_clamp(((x-ax)*dx+(y-ay)*dy)/(dx*dx+dy*dy+.000001f),0,1);
    return sqrtf(sq(x-ax-t*dx)+sq(y-ay-t*dy));
}

static bool tempest_sea(const Grid *grid) {
    Scene *s=grid->scene;const float horizon=.425f;
    const float bolt[][2]={{.69f,.04f},{.663f,.14f},{.710f,.145f},{.660f,.25f},{.686f,.263f},{.632f,.420f}};
    for(int row=0;row<grid->rows;row++)for(int col=0;col<grid->columns;col++){
        Sample p=sample_at(grid,col,row);
        Glyph g={0};bool visible=false;
        if(p.v<horizon){
            float cloud=fractal(p.u*8,p.v*13,grid->seed+30);
            float band=.22f+.055f*sinf(p.u*10+.8f)+.04f*sinf(p.u*25);
            float volume=scene_clamp(cloud*.95f+(.26f-fabsf(p.v-band))*1.6f-.43f,0,1);
            if(p.r<volume*.39f){
                float light=.18f+volume*.44f+.09f*p.q;
                g=glyph(grid,&p,"...~:;-=+",light*.50f,light*.65f,light*.87f,.48f,GLYPH_SMOKE,p.q*PI);
                visible=true;
            }
            float distance=10;
            for(size_t i=0;i+1<sizeof bolt/sizeof bolt[0];i++){
                float d=segment_dist(p.u*grid->aspect,p.v,bolt[i][0]*grid->aspect,bolt[i][1],
                    bolt[i+1][0]*grid->aspect,bolt[i+1][1]);
                if(d<distance)distance=d;
            }
            if(distance<.0044f){
                g=glyph(grid,&p,"/\\|",.70f,.86f,1,.98f,GLYPH_LIGHTNING,0);
                visible=true;
            }else if(p.v<horizon-.04f&&!visible&&p.r<.006f){
                g=glyph(grid,&p,".",.30f,.39f,.49f,.65f,GLYPH_STAR,p.q*2*PI);visible=true;
            }
        }else{
            float depth=(p.v-horizon)/(1-horizon);
            float course=17.0f*sqrtf(depth+.018f)+.32f*sinf(p.u*16+depth*8)+.22f*sinf(p.u*37-depth*13);
            float crest=.5f+.5f*cosf(course*2*PI);
            float foam=powf(crest,5.4f);
            float current=fractal(p.u*14,depth*8,grid->seed+31);
            float reflection=expf(-sq((p.u-.66f)/(.025f+.30f*depth)))*(.3f+.7f*foam);
            float density=.10f+.28f*current+.49f*foam;
            if(p.r<density){
                float light=scene_clamp(.17f+.54f*foam+.30f*reflection+.13f*p.q,0,1);
                float r=.055f+light*.50f,gc=.19f+light*.65f,b=.30f+light*.69f;
                g=glyph(grid,&p,foam>.67f?"~--=+o:*":".~_-:;",r,gc,b,.44f+foam*.51f,GLYPH_WAVE,course*.62f+p.q);
                visible=true;
            }
            if(p.v-horizon<.008f&&p.r<.65f){
                g=glyph(grid,&p,"-_.",.25f,.54f,.69f,.55f,GLYPH_WAVE,p.u*12);
                visible=true;
            }
        }
        if(visible&&!scene_append(s,g))return false;
    }
    return append_weather(grid,260,false);
}

typedef struct {float left,right,top,bottom;uint32_t tone;} Building;
static int build_skyline(Building *buildings,int max,uint32_t seed,bool distant) {
    float x=-.03f;int n=0;
    while(x<1.035f&&n<max){
        float width=.021f+scene_cell_noise(n,distant?11:21,seed)*(.046f);
        float gap=distant?.004f:.006f+scene_cell_noise(n,25,seed)*.006f;
        float height=distant?.11f+scene_cell_noise(n,14,seed)*.26f:.19f+scene_cell_noise(n,16,seed)*.46f;
        buildings[n]=(Building){x,x+width,.762f-height,.762f,scene_hash(n,distant?7:13,seed)};
        x+=width+gap;n++;
    }
    return n;
}
static const Building *find_building(const Building *buildings,int count,float x,float y) {
    for(int i=0;i<count;i++)if(x>=buildings[i].left&&x<=buildings[i].right&&y>=buildings[i].top&&y<=buildings[i].bottom)return &buildings[i];
    return NULL;
}
static bool city_light(const Grid *grid,const Sample *p,const Building *b,float v,bool reflect,Glyph *out) {
    float local=(p->u-b->left)*grid->columns;
    float height=(v-b->top)*grid->rows;
    int cx=(int)local,cy=(int)height;
    bool sign=(b->tone%4u==0u&&cx<2&&cy>2&&cy<11);
    bool window=(cx%3==1&&cy%3==1&&scene_cell_noise(cx,cy,b->tone)>.23f);
    bool stripe=(b->tone%6u==1u&&cy==2);
    bool edge=local<1.15f||(b->right-p->u)*grid->columns<1.15f||height<1.2f;
    float base=reflect?.47f:1;
    if(sign||stripe||window){
        int palette=(int)(b->tone%4u);
        const float color[][3]={{.21f,.86f,1},{1,.27f,.61f},{.95f,.61f,.26f},{.63f,.41f,1}};
        float r=color[palette][0],g=color[palette][1],blue=color[palette][2];
        float intensity=sign||stripe?1:.60f+.40f*p->q;
        const char *symbols=reflect?"|:;.'":sign?"OX+*#":stripe?"=~+-":"oO:[]";
        *out=glyph(grid,p,symbols,r*intensity,g*intensity,blue*intensity,base*(sign?.96f:.75f),(float)(reflect?GLYPH_REFLECTION:GLYPH_NEON),(float)(b->tone%200u)*.04f+p->q);
        return true;
    }
    if(!reflect&&(edge||p->r<.12f)){
        float l=edge?.35f:.17f;
        *out=glyph(grid,p,edge?"|_+":"..:|",l*.67f,l*.82f,l*.97f,.57f,0,p->q);
        return true;
    }
    return false;
}
static bool midnight_city(const Grid *grid) {
    Scene *s=grid->scene;Building back[80],front[80];
    int back_count=build_skyline(back,80,grid->seed+27,true);
    int front_count=build_skyline(front,80,grid->seed+91,false);
    for(int row=0;row<grid->rows;row++)for(int col=0;col<grid->columns;col++){
        Sample p=sample_at(grid,col,row);Glyph g={0};bool visible=false;
        if(p.v<.762f){
            const Building *b=find_building(front,front_count,p.u,p.v);
            if(b)visible=city_light(grid,&p,b,p.v,false,&g);
            else{
                b=find_building(back,back_count,p.u,p.v);
                if(b&&p.r<.32f){
                    float l=.14f+.19f*p.q;
                    g=glyph(grid,&p,".:|+",l*.61f,l*.78f,l,.70f,0,p.q);visible=true;
                }else if(!b&&p.r<.007f) {
                    if(!put_star(grid,&p,.007f,0))return false;
                }
            }
        }else{
            float depth=(p.v-.762f)/.238f;
            float y=.762f-depth*.45f;
            float ripple=.010f*sinf(depth*51+p.u*18)+.004f*sinf(depth*121);
            const Building *b=find_building(front,front_count,p.u+ripple,y);
            if(b&&p.r<.55f&&city_light(grid,&p,b,y,true,&g)){
                g.alpha*=1-depth*.43f;visible=true;
            }else if(p.r<.13f){
                float l=.13f+.23f*p.n;
                g=glyph(grid,&p,"-~_ .",l*.63f,l*.75f,l,.36f,GLYPH_REFLECTION,p.u*18+depth*18);visible=true;
            }
            if(p.v<.773f&&p.r<.72f){
                g=glyph(grid,&p,"-_.",.24f,.37f,.50f,.65f,0,p.q);visible=true;
            }
        }
        if(visible&&!scene_append(s,g))return false;
    }
    return append_weather(grid,430,false);
}

static bool veil_nebula(const Grid *grid) {
    Scene *s=grid->scene;
    for(int row=0;row<grid->rows;row++)for(int col=0;col<grid->columns;col++){
        Sample p=sample_at(grid,col,row);
        float x=p.world_x,y=p.world_y;
        float warp=fractal(x*4.1f+7,y*4.1f-3,grid->seed+2);
        float a=y+.30f*x+.10f*sinf(x*6)+.19f*(warp-.5f);
        float envelope=fmaxf(expf(-sq(a/.29f)-sq(x/.78f)),.86f*expf(-sq((a-.16f)/.24f)-sq((x+.21f)/.60f)));
        float texture=fractal(x*8.4f+warp*2.7f,y*10.4f,grid->seed+11);
        float ridge=fractal(x*20+5,y*20-2,grid->seed+17);
        float dust=smooth(.22f,.52f,texture),bright=envelope*dust*(.48f+.65f*ridge);
        float core=expf(-sq((x-.04f)/.25f)-sq((a+.01f)/.083f))*.8f;
        float density=scene_clamp(envelope*.09f+bright*.84f+core*.46f,.0f,.91f);
        if(p.r<density){
            float color_mix=.5f+.5f*sinf(x*6-y*5+texture*3);
            float intensity=scene_clamp(.30f+bright*.88f+core*.44f+p.q*.20f,0,1);
            float r=scene_mix(.35f,.97f,color_mix)*intensity;
            float g=scene_mix(.74f,.38f,color_mix)*intensity;
            float b=scene_mix(1.0f,.84f,color_mix)*intensity;
            if(core>.42f){r=scene_mix(r,intensity,.35f);g=scene_mix(g,intensity*.84f,.30f);}
            Glyph gph=glyph(grid,&p,".:*+o%Xv",r,g,b,.60f+bright*.39f,GLYPH_NEBULA,texture*5+p.q);
            if(!scene_append(s,gph))return false;
        }else if(!put_star(grid,&p,.019f,.04f))return false;
    }
    return true;
}

static bool spiral_night(const Grid *grid) {
    Scene *s=grid->scene;
    for(int row=0;row<grid->rows;row++)for(int col=0;col<grid->columns;col++){
        Sample p=sample_at(grid,col,row);
        float x=p.world_x,y=p.world_y;
        // Project a circular galaxy onto a fixed, shallow viewing angle.
        float rot_x=x*.9781476f+y*.2079117f,rot_y=(-x*.2079117f+y*.9781476f)*1.90f;
        float radius=fminf(.73f,grid->aspect*.42f);
        float r=sqrtf(rot_x*rot_x+rot_y*rot_y)/radius,angle=atan2f(rot_y,rot_x);
        float dust=fractal(rot_x*18,rot_y*18,grid->seed+3);
        float phase=angle*2+r*11+(.5f-dust)*.72f;
        float arm=powf(.5f+.5f*cosf(phase),2.6f);
        float envelope=expf(-r*1.12f)*(1-smooth(.70f,1.0f,r));
        float core=expf(-sq(r/.18f));
        float lane=smooth(.24f,.43f,dust);
        float intensity=scene_clamp((.07f+arm*.95f)*envelope*(.66f+.34f*lane)+core*.92f,0,1);
        float density=scene_clamp(intensity*1.35f+core*.53f,0,.98f);
        if(p.r<density){
            float lum=scene_clamp(.30f+intensity*1.05f+p.q*.22f,0,1);
            float gold=smooth(.12f,.85f,core),blue=.7f+.27f*p.n;
            float cr=scene_mix(.55f,1.0f,gold)*lum;
            float cg=scene_mix(.70f,.90f,gold)*lum;
            float cb=scene_mix(blue,.70f,gold)*lum;
            Glyph g=glyph(grid,&p,core>.55f?"*+oOX0":"..:*+xv",cr,cg,cb,.64f+intensity*.35f,GLYPH_GALAXY,p.q*2*PI);
            if(!scene_append(s,g))return false;
        }else if(!put_star(grid,&p,.017f,.2f))return false;
    }
    return true;
}

static float volcano_slope(float x,float noise) {
    return .295f+.525f*powf(fabsf(x)/.63f,.87f)+.085f*(noise-.5f);
}
static bool ember_caldera(const Grid *grid) {
    Scene *s=grid->scene;
    for(int row=0;row<grid->rows;row++)for(int col=0;col<grid->columns;col++){
        Sample p=sample_at(grid,col,row);
        float x=(p.u-.58f)*grid->aspect,y=p.v;
        float ridge=fractal(x*12,2.4f,grid->seed+6);
        float slope=volcano_slope(x,ridge);
        float t=scene_clamp((y-.294f)/.55f,0,1);
        float river1=.05f*t+.12f*t*sinf(t*7.7f+1.5f)+.05f*t*sinf(t*19);
        float river2=-.31f*t+.065f*t*sinf(t*14.1f);
        float width=.010f+.024f*t;
        float d1=fabsf(x-river1),d2=fabsf(x-river2);
        float lava=fmaxf(1-d1/width, (1-d2/(width*.53f))*(t>.13f?1:0));
        bool inside=y>=slope&&y<=.84f;
        Glyph g={0};bool visible=false;
        if((inside&&lava>-.45f)||(fabsf(x)<.065f&&fabsf(y-.301f)<.016f)){
            float heat=scene_clamp(lava*.75f+.40f+p.n*.14f,0,1);
            float a=.50f+heat*.49f;
            if(p.r<a){
                g=glyph(grid,&p,"/\\Yv*+:#",.45f+.55f*heat,.08f+.71f*heat*heat,.025f+.18f*heat,
                    .64f+heat*.35f,GLYPH_LAVA,t*16+p.q);visible=true;
            }
        }else if(inside){
            float strata=fractal(x*20,y*21,grid->seed+14);
            float edge=smooth(.04f,0,y-slope);
            if(p.r<.21f+.36f*strata+.30f*edge){
                float heat=.19f+.23f*p.n+.19f*edge;
                g=glyph(grid,&p,"#%/\\^.:",heat*.95f,heat*.67f,heat*.62f,.77f,0,p.q);visible=true;
            }
        }else if(y<.31f){
            float plume=.06f+(.31f-y)*.34f;
            float center=.12f*(.31f-y)+.045f*sinf(y*22+.6f);
            float smoke=expf(-sq((x-center)/plume))*smooth(.03f,.28f,y);
            float cloud=smoke*fractal(x*15,y*21,grid->seed+7);
            if(p.r<cloud*.52f){
                float b=.24f+.46f*cloud;
                g=glyph(grid,&p,".:o~%",b*.8f,b*.52f,b*.44f,.56f,GLYPH_SMOKE,p.q*PI);visible=true;
            }else if(p.r<.009f){
                if(!put_star(grid,&p,.009f,.35f))return false;
            }
        }else if(y>.84f&&p.r<.13f){
            float l=.16f+.18f*p.n;
            g=glyph(grid,&p,".-_~",l*.97f,l*.50f,l*.32f,.57f,0,p.q);visible=true;
        }
        if(visible&&!scene_append(s,g))return false;
    }
    return append_weather(grid,185,true);
}
static bool polar_lights(const Grid *grid) {
    Scene *s=grid->scene;
    for(int row=0;row<grid->rows;row++)for(int col=0;col<grid->columns;col++){
        Sample p=sample_at(grid,col,row);
        float x=p.u,y=p.v;
        float ridge=.70f-.16f*fractal(x*8,3,grid->seed+51)-.07f*fractal(x*20,7,grid->seed+54);
        float far_ridge=ridge-.04f-.078f*scene_noise(x*13,9,grid->seed+71);
        Glyph g={0};bool visible=false;
        if(y<far_ridge){
            float center=.32f+.073f*sinf(x*8+1.1f)+.046f*sinf(x*16+2.6f);
            float center2=.44f+.070f*sinf(x*6.2f-.9f)+.022f*sinf(x*19);
            float thickness=.16f+.05f*sinf(x*11+1.7f);
            float a=(y-center)/thickness,b=(y-center2)/.085f;
            float ray=.45f+.55f*fractal(x*77,y*2,grid->seed+20);
            float envelope=smooth(.03f,.22f,x)*(1-smooth(.82f,.99f,x));
            float curtain=expf(-sq((a-.08f)/.80f))*ray*envelope;
            float second=expf(-sq(b/.76f))*(.55f+.45f*p.n)*envelope*.76f;
            float lower=expf(-sq((a-.55f)/.24f))*envelope*.40f;
            float luminous=scene_clamp(curtain+second+lower,0,1);
            if(p.r<luminous*.94f){
                float violet=smooth(.18f,.76f,y)*.55f+smooth(.4f,.9f,x)*.32f;
                float light=scene_clamp(.36f+luminous*.81f+p.q*.12f,0,1);
                float r=scene_mix(.14f,.68f,violet)*light,gr=scene_mix(1.0f,.42f,violet)*light;
                float blue=scene_mix(.56f,1.0f,violet)*light;
                if(lower>curtain*.8f){gr=fmaxf(gr,.80f*light);blue=fmaxf(blue,.74f*light);}
                g=glyph(grid,&p,ray>.7f?"|i:;!":"..:*+",r,gr,blue,.52f+.47f*luminous,GLYPH_AURORA,x*7);
                visible=true;
            }else if(!put_star(grid,&p,.018f,.0f))return false;
        }else if(y<.80f){
            bool foreground=y>=ridge;
            float d=foreground?y-ridge:y-far_ridge;
            if(p.r<(foreground?.27f:.31f)){
                float l=(foreground?.14f:.25f)+.16f*(1-smooth(0,.08f,d))+.14f*p.n;
                g=glyph(grid,&p,foreground?"^/\\.#":"^/\\.:",l*.62f,l*.76f,l,.74f,0,p.q);visible=true;
            }
        }else if(p.r<.17f){
            float ref=expf(-sq((x-.54f)/.32f))*(1-smooth(.80f,1,y));
            float l=.12f+.27f*ref*p.n;
            g=glyph(grid,&p,"-~_.",l*.26f,l*.76f,l*.94f,.49f,GLYPH_REFLECTION,x*11+y*15);visible=true;
        }
        if(visible&&!scene_append(s,g))return false;
    }
    return true;
}

bool environment_create(Scene *scene,uint32_t seed) {
    Grid grid={scene,seed,(scene->width+scene->cell_width-1)/scene->cell_width,
        (scene->height+scene->cell_height-1)/scene->cell_height,(float)scene->width/scene->height};
    switch(scene->scene_id){
    case SCENE_GALAXY:return spiral_night(&grid);
    case SCENE_OCEAN:return tempest_sea(&grid);
    case SCENE_CITY:return midnight_city(&grid);
    case SCENE_NEBULA:return veil_nebula(&grid);
    case SCENE_VOLCANO:return ember_caldera(&grid);
    case SCENE_AURORA:return polar_lights(&grid);
    default:return false;
    }
}
