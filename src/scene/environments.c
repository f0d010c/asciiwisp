#include "scene_internal.h"
#include <math.h>
#include <string.h>

#define PI 3.14159265358979323846f

enum
{
    GLYPH_STAR = 3,
    GLYPH_GALAXY = 17
};

typedef struct
{
    Scene *scene;
    uint32_t seed;
    int columns;
    int rows;
    float aspect;
} Grid;

typedef struct
{
    float x;
    float y;
    float u;
    float v;
    float r;
    float q;
    float n;
    float world_x;
    float world_y;
    int col;
    int row;
} Sample;

static float sq(float x)
{
    return x * x;
}

static float smooth(float a, float b, float x)
{
    float t = scene_clamp((x - a) / (b - a), 0, 1);
    return t * t * (3 - 2 * t);
}

static float fractal(float x, float y, uint32_t seed)
{
    return .57f * scene_noise(x, y, seed) + .28f * scene_noise(x * 2.15f, y * 2.15f, seed + 7) +
           .15f * scene_noise(x * 4.6f, y * 4.6f, seed + 17);
}

static Sample sample_at(const Grid *grid, int col, int row)
{
    Scene *s = grid->scene;
    Sample sample = { 0 };
    sample.col = col;
    sample.row = row;
    sample.x = ((float)col + .5f) * s->cell_width;
    sample.y = ((float)row + .5f) * s->cell_height;
    sample.u = sample.x / s->width;
    sample.v = sample.y / s->height;
    sample.world_x = (sample.u - .50f) * grid->aspect;
    sample.world_y = sample.v - .5f;
    sample.r = scene_cell_noise(col, row, grid->seed);
    sample.q = scene_cell_noise(col, row, grid->seed + 17);
    sample.n = fractal(sample.world_x * 9, sample.world_y * 9, grid->seed);
    return sample;
}

static Glyph glyph(const Grid *grid, const Sample *sample, const char *symbols, float r, float g,
                   float b, float alpha, float kind, float phase)
{
    size_t n = strlen(symbols);
    unsigned k = (unsigned)(scene_hash(sample->col, sample->row, grid->seed + 39) % n);
    return (Glyph){ sample->x, sample->y, (float)(unsigned char)symbols[k], r, g, b, alpha,
                    kind,      phase };
}

static Glyph star(const Grid *grid, const Sample *sample, float density, float warmth)
{
    if (sample->r > density)
    {
        return (Glyph){ 0 };
    }
    float lum = .21f + .7f * sample->q * sample->q;
    return glyph(grid, sample, "...+*", lum, lum * (.90f + .07f * warmth),
                 lum * (1 - .15f * warmth), .42f + .48f * sample->q, GLYPH_STAR,
                 sample->q * 2 * PI);
}

static Glyph spiral_night_cell(const Grid *grid, Sample sample)
{
    float x = sample.world_x, y = sample.world_y;
    // Flatten the galaxy disk along its vertical axis to give it a tilted appearance.
    float rot_x = x * .9781476f + y * .2079117f, rot_y = (-x * .2079117f + y * .9781476f) * 1.90f;
    float radius = fminf(.73f, grid->aspect * .42f);
    float r = sqrtf(rot_x * rot_x + rot_y * rot_y) / radius, angle = atan2f(rot_y, rot_x);
    float dust = fractal(rot_x * 18, rot_y * 18, grid->seed + 3);
    float phase = angle * 2 + r * 11 + (.5f - dust) * .72f;
    float arm = powf(.5f + .5f * cosf(phase), 2.6f);
    float envelope = expf(-r * 1.12f) * (1 - smooth(.70f, 1.0f, r));
    float core = expf(-sq(r / .18f));
    float lane = smooth(.24f, .43f, dust);
    float intensity =
        scene_clamp((.07f + arm * .95f) * envelope * (.66f + .34f * lane) + core * .92f, 0, 1);
    float density = scene_clamp(intensity * 1.35f + core * .53f, 0, .98f);
    if (sample.r < density)
    {
        float lum = scene_clamp(.30f + intensity * 1.05f + sample.q * .22f, 0, 1);
        float gold = smooth(.12f, .85f, core), blue = .7f + .27f * sample.n;
        float cr = scene_mix(.55f, 1.0f, gold) * lum;
        float cg = scene_mix(.70f, .90f, gold) * lum;
        float cb = scene_mix(blue, .70f, gold) * lum;
        return glyph(grid, &sample, core > .55f ? "*+oOX0" : "..:*+xv", cr, cg, cb,
                     .64f + intensity * .35f, GLYPH_GALAXY, sample.q * 2 * PI);
    }
    return star(grid, &sample, .017f, .2f);
}

bool make_spiral(Scene *scene, uint32_t seed)
{
    Grid grid = { scene, seed, (scene->width + scene->cell_width - 1) / scene->cell_width,
                  (scene->height + scene->cell_height - 1) / scene->cell_height,
                  (float)scene->width / scene->height };
    for (int row = 0; row < grid.rows; row++)
    {
        for (int col = 0; col < grid.columns; col++)
        {
            Glyph g = spiral_night_cell(&grid, sample_at(&grid, col, row));
            if (g.glyph != 0 && !scene_append(scene, g))
            {
                return false;
            }
        }
    }
    return true;
}
