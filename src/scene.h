#ifndef SCENE_H
#define SCENE_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <wchar.h>
typedef enum { SCENE_FOREST, SCENE_GALAXY, SCENE_OCEAN, SCENE_CITY, SCENE_NEBULA, SCENE_VOLCANO, SCENE_AURORA, SCENE_SAKURA, SCENE_COUNT } SceneId;
const wchar_t *scene_name(int id);
typedef struct {
    float x,y,glyph;
    float red,green,blue,alpha;
    float kind,phase;
} Glyph;
typedef struct {
    float x,y,vx,vy,spin,phase,size,red,green,blue,angle,age,rest_duration;
    unsigned glyph;
    bool settled;
} Leaf;
typedef struct {
    float x,y,phase,speed,radius,brightness;
} Firefly;
typedef struct {
    Glyph *glyphs,*particle_glyphs;
    Leaf *leaves;
    Firefly *fireflies;
    size_t count,capacity,particle_count,leaf_count,firefly_count;
    uint32_t random_state;
    int width,height,cell_width,cell_height,theme,scene_id;
    float clock,mouse_x,mouse_y,mouse_strength;
} Scene;
bool scene_create(Scene *,int,int,int,int,uint32_t,int,int);
void scene_update(Scene *,float,float);
void scene_set_mouse(Scene *,float,float,float);
void scene_destroy(Scene *);
#endif
