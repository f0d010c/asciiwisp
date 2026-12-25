#ifndef SCENE_H
#define SCENE_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <wchar.h>

typedef enum
{
    SCENE_FOREST,
    SCENE_GALAXY,
    SCENE_OCEAN,
    SCENE_CITY,
    SCENE_NEBULA,
    SCENE_VOLCANO,
    SCENE_AURORA,
    SCENE_SAKURA,
    SCENE_GINKGO,
    SCENE_YGGDRASIL,
    SCENE_DESIGN,
    SCENE_COUNT
} SceneId;

const wchar_t *scene_name(int id);

typedef struct
{
    float x;
    float y;
    float glyph;
    float red;
    float green;
    float blue;
    float alpha;
    float kind;
    float phase;
} Glyph;

typedef struct
{
    float x;
    float y;
    float vx;
    float vy;
    float spin;
    float phase;
    float size;
    float red;
    float green;
    float blue;
    float angle;
    float age;
    float rest_duration;
    unsigned glyph;
    bool settled;
} Leaf;

typedef struct
{
    float x;
    float y;
    float phase;
    float speed;
    float radius;
    float brightness;
} Firefly;

typedef struct
{
    unsigned char *image;
    int image_width;
    int image_height;
    Glyph *glyphs;
    Glyph *particle_glyphs;
    Leaf *leaves;
    Firefly *fireflies;
    size_t count;
    size_t capacity;
    size_t particle_count;
    size_t leaf_count;
    size_t firefly_count;
    uint32_t random_state;
    int width;
    int height;
    int cell_width;
    int cell_height;
    int theme;
    int scene_id;
    float clock;
    float mouse_x;
    float mouse_y;
    float mouse_strength;
} Scene;

bool scene_create(Scene *scene, int width, int height, int cell_width, int cell_height,
                  uint32_t seed, int theme, int scene_id);
void scene_update(Scene *scene, float delta, float wind);
void scene_set_mouse(Scene *scene, float x, float y, float strength);
void scene_destroy(Scene *scene);
#endif
