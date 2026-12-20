#include "scene.h"
#include "scene_internal.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

const wchar_t *scene_name(int id){
    static const wchar_t *const names[SCENE_COUNT]={
        L"Whispering grove",L"Spiral night",L"Tempest sea",L"Midnight metropolis",
        L"Veil nebula",L"Ember caldera",L"Polar lights",L"Sakura bloom"
    };
    return names[id>=0&&id<SCENE_COUNT?id:SCENE_FOREST];
}
#define PI 3.14159265358979323846f
#define MAX_BRANCHES 520
#define MAX_CLUSTERS 350
#define LEAF_COUNT 230
#define FIREFLY_COUNT 32

typedef struct { float ax,ay,bx,by,ra,rb; } Branch;
typedef struct { float x,y,rx,ry,light; } Cluster;
typedef struct { Branch branches[MAX_BRANCHES]; Cluster clusters[MAX_CLUSTERS]; int bn,cn; uint32_t rng; } Tree;

float scene_clamp(float x,float lo,float hi) { return fminf(hi,fmaxf(lo,x)); }
float scene_mix(float a,float b,float t) { return a+(b-a)*t; }
static uint32_t next_random(uint32_t *s) {
    uint32_t x=*s?*s:0x9e3779b9u;
    x^=x<<13; x^=x>>17; x^=x<<5; return *s=x;
}
static float randomf(uint32_t *s) { return (float)(next_random(s)>>8)/16777216.0f; }
static float between(uint32_t *s,float a,float b) { return scene_mix(a,b,randomf(s)); }
uint32_t scene_hash(int x,int y,uint32_t seed) {
    uint32_t h=(uint32_t)x*374761393u+(uint32_t)y*668265263u+seed*2246822519u;
    h=(h^(h>>13))*1274126177u; return h^(h>>16);
}
float scene_cell_noise(int x,int y,uint32_t seed) { return (float)(scene_hash(x,y,seed)>>8)/16777216.0f; }
float scene_noise(float x,float y,uint32_t seed) {
    int ix=(int)floorf(x),iy=(int)floorf(y);float tx=x-(float)ix,ty=y-(float)iy;
    tx=tx*tx*(3-2*tx);ty=ty*ty*(3-2*ty);
    return scene_mix(scene_mix(scene_cell_noise(ix,iy,seed),scene_cell_noise(ix+1,iy,seed),tx),
                scene_mix(scene_cell_noise(ix,iy+1,seed),scene_cell_noise(ix+1,iy+1,seed),tx),ty);
}
bool scene_append(Scene *s,Glyph g) {
    if(s->count==s->capacity) {
        size_t n=s->capacity?s->capacity*2:4096;
        Glyph *p=realloc(s->glyphs,n*sizeof *p); if(!p) return false;
        s->glyphs=p;s->capacity=n;
    }
    s->glyphs[s->count++]=g;return true;
}
static void cluster(Tree *t,float x,float y,float radius) {
    if(t->cn>=MAX_CLUSTERS)return;
    t->clusters[t->cn++]=(Cluster){x,y,radius*between(&t->rng,0.9f,1.65f),
          radius*between(&t->rng,0.65f,1.12f),randomf(&t->rng)};
}
static void twig(Tree *t,float x,float y,float angle,float length,float radius,int depth) {
    if(t->bn>=MAX_BRANCHES-2)return;
    float bend=between(&t->rng,-0.22f,0.22f);
    float mx=x+sinf(angle)*length*0.5f,my=y+cosf(angle)*length*0.5f;
    float ex=mx+sinf(angle+bend)*length*0.5f,ey=my+cosf(angle+bend)*length*0.5f;
    t->branches[t->bn++]=(Branch){x,y,mx,my,radius,radius*0.68f};
    t->branches[t->bn++]=(Branch){mx,my,ex,ey,radius*0.68f,radius*0.3f};
    if(depth<=0||length<0.034f) {
        cluster(t,ex,ey,between(&t->rng,0.035f,0.073f));
        cluster(t,mx,my+0.017f,between(&t->rng,0.03f,0.055f));return;
    }
    float d=angle>0?1.0f:-1.0f;
    twig(t,ex,ey,angle+bend-d*between(&t->rng,0.28f,0.52f),length*between(&t->rng,0.48f,0.69f),radius*0.5f,depth-1);
    twig(t,mx,my,angle+d*between(&t->rng,0.34f,0.76f),length*between(&t->rng,0.45f,0.61f),radius*0.43f,depth-1);
    if(depth<=2)cluster(t,ex,ey,between(&t->rng,0.035f,0.06f));
}
static void generate_tree(Tree *t,uint32_t seed,bool sakura) {
    memset(t,0,sizeof *t);t->rng=seed;
    float px=0,py=0;
    for(int i=1;i<=11;i++) {
        float p=(float)i/11,x=0.026f*sinf(p*3.5f)+0.014f*p,y=0.64f*p;
        float ra=0.036f*powf(1-(float)(i-1)/11,1.17f)+0.001f,rb=0.036f*powf(1-p,1.17f)+0.001f;
        if(t->bn<MAX_BRANCHES)t->branches[t->bn++]=(Branch){px,py,x,y,ra,rb};
        if(i>=3&&i<=10) {
            float side=(i&1)?-1.0f:1.0f;
            float l=0.15f+0.095f*sinf((float)(i-3)*PI/7)+between(&t->rng,-.012f,.02f);
            float a=side*scene_mix(1.12f,0.60f,(float)(i-3)/7);
            twig(t,x,y,a+between(&t->rng,-0.12f,0.12f),l,ra*0.53f,3);
            if(i>=4&&i<=8)twig(t,x,y,-side*between(&t->rng,0.7f,1.08f),l*0.83f,ra*0.46f,2);
        }
        px=x;py=y;
    }
    twig(t,px,py,0.08f,0.09f,0.004f,2);
    for(int i=0;i<8;i++){float a=(float)i*PI/4;cluster(t,0.055f*cosf(a),0.61f+0.07f*sinf(a),0.047f);}
    // Overlapping groups fill the interior while leaving natural gaps between limbs.
    for(int i=0;i<12;i++){
        float y=.43f+(float)i*.021f;
        float x=between(&t->rng,-.09f,.09f)+.024f*sinf((float)i*1.1f);
        cluster(t,x,y,between(&t->rng,.065f,.092f));
    }
    for(int i=0;i<8;i++){
        float side=(i&1)?-1.0f:1.0f;
        cluster(t,side*between(&t->rng,.12f,.25f),between(&t->rng,.44f,.67f),between(&t->rng,.048f,.074f));
    }
    for(int i=0;i<5&&t->bn<MAX_BRANCHES;i++){
        float d=(float)(i-2)*0.024f;
        t->branches[t->bn++]=(Branch){d*0.6f,0.06f,d*2.7f,-0.025f,0.017f,0.002f};
    }
    for(int i=0;i<t->bn;i++){
        Branch *b=&t->branches[i];float spread=sakura?1.43f:1.08f,height=sakura?.79f:.88f;
        b->ax*=spread;b->bx*=spread;b->ay*=height;b->by*=height;
    }
    for(int i=0;i<t->cn;i++){
        Cluster *c=&t->clusters[i];c->x*=sakura?1.43f:1.08f;c->y*=sakura?.79f:.88f;
        c->rx*=sakura?1.29f:1.04f;c->ry*=sakura?.81f:.92f;
    }
    // Center the generated silhouette, including asymmetric branches and clusters.
    float left=0,right=0;
    for(int i=0;i<t->bn;i++){
        Branch *b=&t->branches[i];
        left=fminf(left,fminf(b->ax-b->ra,b->bx-b->rb));
        right=fmaxf(right,fmaxf(b->ax+b->ra,b->bx+b->rb));
    }
    for(int i=0;i<t->cn;i++){
        Cluster *c=&t->clusters[i];
        left=fminf(left,c->x-c->rx);right=fmaxf(right,c->x+c->rx);
    }
    float center=(left+right)*.5f;
    for(int i=0;i<t->bn;i++){t->branches[i].ax-=center;t->branches[i].bx-=center;}
    for(int i=0;i<t->cn;i++)t->clusters[i].x-=center;
}
static float distance_branch(float x,float y,const Branch *b,float *edge) {
    float dx=b->bx-b->ax,dy=b->by-b->ay,s=dx*dx+dy*dy;if(s<1e-8f)return -1;
    float t=scene_clamp(((x-b->ax)*dx+(y-b->ay)*dy)/s,0,1),r=scene_mix(b->ra,b->rb,t);
    float ox=x-(b->ax+dx*t),oy=y-(b->ay+dy*t);*edge=ox/(r+0.0001f);
    return 1-sqrtf(ox*ox+oy*oy)/(r+0.0001f);
}
static void palette(int theme,bool sakura,float l,float *r,float *g,float *b) {
    l=scene_clamp(l,0,1);
    if(sakura){
        *r=scene_mix(.50f,1.0f,l);*g=scene_mix(.12f,.83f,l);*b=scene_mix(.33f,.92f,l);
    }else if(theme==1){*r=scene_mix(.10f,.68f,l);*g=scene_mix(.31f,.95f,l);*b=scene_mix(.19f,.52f,l);}
    else if(theme==2){*r=scene_mix(.21f,.78f,l);*g=scene_mix(.32f,.89f,l);*b=scene_mix(.48f,1,l);}
    else {*r=scene_mix(.48f,1,l);*g=scene_mix(.20f,.89f,l);*b=scene_mix(.065f,.49f,l);}
}
static float terrain(float x){
    return -.018f+.010f*sinf(x*17)+.009f*sinf(x*8.2f+1.4f)+.025f*expf(-x*x*57);
}
static float distant_canopy(float x,float y,uint32_t seed){
    float silhouette=0;
    for(int layer=0;layer<2;layer++){
        float frequency=layer==0?7.2f:5.0f;
        float u=x*frequency+.43f*(float)layer;
        int cell=(int)floorf(u);
        for(int i=-1;i<=1;i++){
            int n=cell+i;
            float center=((float)n+.5f+.25f*(scene_cell_noise(n,layer,seed)-.5f)-.43f*(float)layer)/frequency;
            float h=(layer==0?.09f:.055f)+scene_cell_noise(n,layer+7,seed)*(layer==0?.14f:.08f);
            float base=layer==0?.018f:-.018f;
            float t=(y-base)/h;
            if(t<0||t>1)continue;
            float width=(.048f+.033f*scene_cell_noise(n,layer+3,seed))*(1-t)*(.7f+.3f*cosf(t*32));
            if(fabsf(x-center)<width)silhouette=fmaxf(silhouette,layer==0?.60f:1.0f);
        }
    }
    return silhouette;
}
static bool make_forest(Scene *s,uint32_t seed) {
    bool sakura=s->scene_id==SCENE_SAKURA;
    Tree t;generate_tree(&t,seed,sakura);
    int cols=(s->width+s->cell_width-1)/s->cell_width,rows=(s->height+s->cell_height-1)/s->cell_height;
    float h=(float)s->height,bx=(float)s->width*.5f,by=h*0.875f;
    const char leaves[]="vxyosXOV*+.;:Ycua",bark[]="|/\\YV!lI:.;",stars[]="..*+.:",grass[]=".,'/\\;_";
    for(int row=0;row<rows;row++)for(int col=0;col<cols;col++){
        float px=(float)(col*s->cell_width)+0.5f*(float)s->cell_width,py=(float)(row*s->cell_height)+0.5f*(float)s->cell_height;
        float x=(px-bx)/h,y=(by-py)/h,r=scene_cell_noise(col,row,seed),q=scene_cell_noise(col,row,seed+7);
        Glyph g={px,py,0,0,0,0,1,0,r*6.283f};
        float cov=-2,lc=0,bc=-2,be=0;
        if(x>-.68f&&x<.68f&&y>-.04f&&y<.85f){
            for(int i=0;i<t.cn;i++){
                Cluster *c=&t.clusters[i];float dx=(x-c->x)/c->rx,dy=(y-c->y)/c->ry;
                if(fabsf(dx)>1.5f||fabsf(dy)>1.5f)continue;
                float d=1-sqrtf(dx*dx+dy*dy);if(d>cov){cov=d;lc=c->light;}
            }
            for(int i=0;i<t.bn;i++){
                Branch *b=&t.branches[i];
                if(x<fminf(b->ax,b->bx)-b->ra||x>fmaxf(b->ax,b->bx)+b->ra||
                    y<fminf(b->ay,b->by)-b->ra||y>fmaxf(b->ay,b->by)+b->ra)continue;
                float e=0,d=distance_branch(x,y,b,&e);if(d>bc){bc=d;be=e;}
            }
        }
        float tex=scene_noise(x*19,y*24,seed+2);
        cov+=(tex-.44f)*.42f+(scene_noise(x*63,y*53,seed+21)-.5f)*.15f;
        bool foliage=cov>0&&q<scene_clamp(.44f+cov*.88f,.35f,.97f);
        bool branch=bc>0&&(bc>.17f||q>.22f);
        if(branch&&(!foliage||bc>.51f||q>.78f)){
            float shade=scene_clamp(.20f+.26f*tex+.28f*(1-fabsf(be))+.12f*r,0,1);
            g.glyph=(float)(unsigned char)bark[scene_hash(col,row,seed+3)%(sizeof bark-1)];
            g.red=shade*.92f;g.green=shade*(sakura?.62f:.69f);g.blue=shade*(sakura?.61f:.46f);g.alpha=.82f;g.kind=1;
        }else if(foliage){
            float light=scene_clamp(.60f-.37f*x+.48f*(y-.35f),.1f,1);
            float bright=scene_clamp(.06f+tex*.47f+lc*.20f+r*.21f+light*.28f,.05f,1);
            palette(s->theme,sakura,bright,&g.red,&g.green,&g.blue);
            g.glyph=(float)(unsigned char)leaves[scene_hash(col,row,seed+9)%(sizeof leaves-1)];
            g.alpha=scene_mix(.47f,.98f,scene_clamp(cov*1.8f+q*.44f,0,1));g.kind=2;
        }else{
            float hill=terrain(x);
            float distant=distant_canopy(x,y,seed+101u);
            if(y<hill&&y>hill-.105f&&r<.24f*expf((y-hill)*15)){
                float close=scene_clamp(1+(y-hill)*10,0,1);
                g.glyph=(float)(unsigned char)grass[scene_hash(col,row,seed+4)%(sizeof grass-1)];
                g.red=scene_mix(.10f,.59f,close*q);g.green=g.red*.61f;g.blue=g.red*.30f;g.alpha=.66f;
                if(sakura&&q>.66f&&fabsf(x)<.48f){
                    g.glyph=(float)(unsigned char)".+*o"[scene_hash(col,row,seed+19)%4];
                    palette(s->theme,true,.24f+close*q*.29f,&g.red,&g.green,&g.blue);
                    g.alpha=.52f;
                }
            }else if(distant>0&&r<distant*.39f){
                float haze=.12f+.10f*tex;
                g.glyph=(float)(unsigned char)"-/\\.:|"[scene_hash(col,row,seed+12)%6];
                g.red=haze*.65f;g.green=haze*.89f;g.blue=haze*1.20f;g.alpha=.61f;g.kind=5;
            }else if(y>0&&y<.12f&&r<.025f*expf(-y*12)){
                g.glyph=(float)(unsigned char)'.';g.red=.19f;g.green=.24f;g.blue=.29f;g.alpha=.24f;g.kind=5;
            }else if(y>.055f&&r<(q>.995f?.12f:.018f)){
                float b=scene_mix(.19f,.89f,q*q);
                g.glyph=(float)(unsigned char)stars[scene_hash(col,row,seed+6)%(sizeof stars-1)];
                g.red=b*.94f;g.green=b*.91f;g.blue=b;g.alpha=.58f;g.kind=3;
            }
        }
        if(g.glyph!=0&&!scene_append(s,g))return false;
    }
    return true;
}
static void reset_leaf(Scene *s,Leaf *l,bool initial) {
    float h=(float)s->height;uint32_t *r=&s->random_state;
    l->x=(float)s->width*.5f+between(r,-.33f,.33f)*h;l->y=h*between(r,.20f,.52f);
    // Choose a real foliage cell as the point a leaf detaches from.
    if(s->count)for(int tries=0;tries<24;tries++){
        const Glyph *g=&s->glyphs[next_random(r)%s->count];
        if(g->kind==2){l->x=g->x;l->y=g->y;break;}
    }
    if(initial)l->y+=between(r,0,.32f)*h;
    bool sakura=s->scene_id==SCENE_SAKURA;
    l->vx=between(r,-8,10)*h/1080;l->vy=between(r,14,34)*h/1080;
    if(sakura)l->vy*=.67f;
    l->phase=between(r,0,2*PI);l->spin=between(r,-2.1f,2.1f);l->size=between(r,.58f,1);
    l->angle=between(r,-PI,PI);l->age=0;l->settled=false;l->rest_duration=between(r,15,38);
    palette(s->theme,sakura,between(r,.48f,.96f),&l->red,&l->green,&l->blue);
    l->glyph=(unsigned char)(sakura?"*+o.:v,":"vx+oY.,")[next_random(r)%7];
}
static void reset_firefly(Scene *s,Firefly *f){
    uint32_t *r=&s->random_state;float h=(float)s->height;
    f->x=(float)s->width*.5f+between(r,-.46f,.46f)*h;
    f->y=between(r,.34f,.85f)*h;f->phase=between(r,0,2*PI);
    f->speed=between(r,.12f,.48f);f->radius=between(r,12,65)*h/1080;
    f->brightness=between(r,.45f,.95f);
}
bool scene_create(Scene *s,int w,int h,int cw,int ch,uint32_t seed,int theme,int scene_id) {
    memset(s,0,sizeof *s);s->width=w;s->height=h;s->cell_width=cw;s->cell_height=ch;s->random_state=seed?seed:1234567;
    s->theme=theme;s->scene_id=scene_id;
    bool tree_scene=scene_id==SCENE_FOREST||scene_id==SCENE_SAKURA;
    bool generated=tree_scene?make_forest(s,seed):environment_create(s,seed);
    if(!generated){scene_destroy(s);return false;}
    if(tree_scene){
        s->leaf_count=LEAF_COUNT;s->firefly_count=FIREFLY_COUNT;s->particle_count=s->leaf_count+s->firefly_count;
        s->leaves=calloc(s->leaf_count,sizeof *s->leaves);
        s->fireflies=calloc(s->firefly_count,sizeof *s->fireflies);
        s->particle_glyphs=calloc(s->particle_count,sizeof *s->particle_glyphs);
        if(!s->leaves||!s->fireflies||!s->particle_glyphs){scene_destroy(s);return false;}
        for(size_t i=0;i<s->leaf_count;i++)reset_leaf(s,&s->leaves[i],true);
        for(size_t i=0;i<s->firefly_count;i++)reset_firefly(s,&s->fireflies[i]);
        scene_update(s,0,1);
    }
    s->mouse_x=-(float)w;s->mouse_y=-(float)h;
    return true;
}
void scene_set_mouse(Scene *s,float x,float y,float strength){
    s->mouse_x=x;s->mouse_y=y;s->mouse_strength=strength;
}
void scene_update(Scene *s,float d,float wind) {
    s->clock+=d;
    if(!s->particle_count)return;
    float h=(float)s->height,scale=h/1080;
    float width=(float)s->width,edge_margin=fminf(h*.12f,width*.15f);
    // Shared gusts vary with time; individual leaves drift at different speeds.
    float gust=6+15*sinf(s->clock*.37f)+7*sinf(s->clock*.81f+1.2f);
    for(size_t i=0;i<s->leaf_count;i++){
        Leaf *l=&s->leaves[i];float flutter=sinf(s->clock*(.7f+fabsf(l->spin))+l->phase);
        float flow=wind*(gust*(.65f+.55f*l->size)+2.5f*l->spin);
        l->age+=d;
        if(l->settled){
            l->vx*=fmaxf(0,1-d*2.8f);l->x+=l->vx*d*.45f;
        }else{
            float mx=l->x-s->mouse_x,my=l->y-s->mouse_y;
            float influence=fmaxf(0,1-sqrtf(mx*mx+my*my)/(h*.10f))*s->mouse_strength;
            l->vx+=(flow+flutter*18-l->vx)*fminf(d*.9f,1)+mx*influence*d*1.8f;
            l->x+=l->vx*d*scale;l->y+=l->vy*d*(.90f+.35f*flutter);
            l->angle+=d*(l->spin+flutter*.40f+wind*.12f);
        }
        // Query the ground at the updated position, including settled leaves.
        float ground=h*(.875f-terrain((l->x-width*.5f)/h));
        if(l->settled){
            l->y=ground+(float)s->cell_height*(.70f+.75f*sinf(l->phase));
        }else if(l->y>=ground){
            l->settled=true;l->age=0;l->y=ground;l->angle*=.6f;
        }
        if(l->x<0||l->x>width||l->y>h+20||(l->settled&&l->age>l->rest_duration))
            reset_leaf(s,l,false);
        float fade=l->settled?scene_clamp((l->rest_duration-l->age)/7,0,1)*.68f:
                 scene_clamp(l->age/1.5f,0,1)*(.78f+.22f*fabsf(flutter));
        float edge=scene_clamp(fminf(l->x,width-l->x)/edge_margin,0,1);
        fade*=edge*edge*(3-2*edge);
        s->particle_glyphs[i]=(Glyph){l->x,l->y,(float)l->glyph,l->red,l->green,l->blue,
            fade*l->size,4,l->angle};
    }
    for(size_t i=0;i<s->firefly_count;i++){
        Firefly *f=&s->fireflies[i];float phase=s->clock*f->speed+f->phase;
        float x=f->x+f->radius*(sinf(phase)+.35f*sinf(phase*1.83f));
        float y=f->y+f->radius*.57f*cosf(phase*1.29f+f->phase);
        float blink=.14f+.86f*powf(.5f+.5f*sinf(phase*3.1f+f->phase),2.6f);
        s->particle_glyphs[s->leaf_count+i]=(Glyph){x,y,(float)(unsigned char)(i%7==0?'*':'.'),.95f,.91f,s->scene_id==SCENE_SAKURA?.72f:.42f,
            blink*f->brightness,6,f->phase};
    }
}
void scene_destroy(Scene *s) {
    free(s->glyphs);free(s->particle_glyphs);free(s->leaves);free(s->fireflies);memset(s,0,sizeof *s);
}
