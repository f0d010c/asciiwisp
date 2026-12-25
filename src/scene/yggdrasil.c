#include "scene_internal.h"
#include <math.h>
#include <stdlib.h>

// World coordinates are relative to the center of the screen and its height.
typedef struct
{
    float x;
    float y;
} Point;

typedef struct
{
    Point start;
    Point end;
    float radius;
    int depth;
} Limb;

typedef struct
{
    Limb limbs[512];
    int count;
    uint32_t seed;
} WorldTree;

static void grow(WorldTree *tree, Point start, float angle, float length, float radius, int depth)
{
    if (tree->count >= 512)
    {
        return;
    }
    Point end = { start.x + sinf(angle) * length, start.y - cosf(angle) * length };
    int index = tree->count++;
    tree->limbs[index] = (Limb){ start, end, radius, depth };
    if (!depth)
    {
        return;
    }
    float bend = scene_cell_noise(index, depth, tree->seed) - .5f;
    float spread = .38f + .38f * scene_cell_noise(index, 9, tree->seed);
    grow(tree, end, angle + bend * .5f - spread, length * .73f, radius * .62f, depth - 1);
    grow(tree, end, angle + bend * .5f + spread, length * .68f, radius * .57f, depth - 1);
}

static float distance_to_limb(Point p, Limb limb)
{
    float dx = limb.end.x - limb.start.x;
    float dy = limb.end.y - limb.start.y;
    float x = p.x - limb.start.x;
    float y = p.y - limb.start.y;
    float t = scene_clamp((x * dx + y * dy) / (dx * dx + dy * dy), 0, 1);
    return hypotf(x - dx * t, y - dy * t) - limb.radius * (1 - .38f * t);
}

static void grow_world_tree(WorldTree *tree)
{
    // Three strands weave together through the trunk and split into roots.
    for (int strand = 0; strand < 3; strand++)
    {
        Point previous = { (strand - 1) * .035f, .20f };
        for (int i = 1; i <= 24; i++)
        {
            float t = i / 24.0f;
            float twist = .039f * sinf(t * 8 + strand * 2.094f);
            Point next = { twist + .016f * sinf(t * 6), .20f - t * .32f };
            float radius = .019f + .012f * (1 - t);
            tree->limbs[tree->count++] = (Limb){ previous, next, radius, 9 };
            previous = next;
        }
    }
    for (int i = -3; i <= 3; i++)
    {
        Point fork = { i * .011f, -.10f + fabsf((float)i) * .024f };
        grow(tree, fork, i * .41f, .108f + .018f * abs(i), .020f, 4);
    }
    for (int i = -2; i <= 2; i++)
    {
        Point base = { i * .018f, .18f };
        grow(tree, base, 3.14159f + i * .60f, .096f + .043f * abs(i), .031f, 4);
    }
}

bool make_yggdrasil(Scene *scene, uint32_t seed)
{
    WorldTree tree = { .seed = seed };
    grow_world_tree(&tree);
    float scale = fminf(scene->height * .92f, scene->width / 1.45f);
    for (int y = 0; y < scene->height; y += scene->cell_height)
    {
        for (int x = 0; x < scene->width; x += scene->cell_width)
        {
            Point p = { (x - scene->width * .5f) / scale, (y - scene->height * .5f) / scale };
            float random = scene_cell_noise(x, y, seed);
            float detail = scene_cell_noise(x, y, seed + 2);
            float trunk = 1;
            float crown = 1;
            if (fabsf(p.x) < .74f && fabsf(p.y) < .49f)
            {
                for (int i = 0; i < tree.count; i++)
                {
                    Limb limb = tree.limbs[i];
                    float margin = limb.depth < 2 ? .072f : limb.radius;
                    if (p.x < fminf(limb.start.x, limb.end.x) - margin ||
                        p.x > fmaxf(limb.start.x, limb.end.x) + margin ||
                        p.y < fminf(limb.start.y, limb.end.y) - margin ||
                        p.y > fmaxf(limb.start.y, limb.end.y) + margin)
                    {
                        continue;
                    }
                    float distance = distance_to_limb(p, limb);
                    trunk = fminf(trunk, distance);
                    if (limb.depth < 2 && limb.end.y < .10f)
                    {
                        crown = fminf(crown, distance);
                    }
                }
            }
            float noise = scene_noise(p.x * 26, p.y * 28, seed);
            float density = .052f + .040f * (noise - .5f);
            Glyph g = { (float)x, (float)y, '.', .55f, .68f, .92f, .55f, 3, detail * 6.28f };
            if (trunk <= 0)
            {
                g.glyph = "|/\\Y!:"[scene_hash(x, y, seed) % 6];
                g.kind = 0;
                float grain = scene_noise(p.x * 80 + 4 * sinf(p.y * 13), p.y * 8, seed + 5);
                g.red = .28f + grain * .58f;
                g.green = .20f + grain * .41f;
                g.blue = .12f + grain * .22f;
                g.alpha = .95f;
                if (grain > .68f && detail > .5f)
                {
                    g.red = 1;
                    g.green = .86f;
                    g.blue = .51f;
                    g.kind = 19;
                }
            }
            else if (crown < density && random < .88f - crown * 9)
            {
                g.glyph = "vxo*+;Y"[scene_hash(x, y, seed) % 7];
                g.kind = 18;
                g.red = .16f + noise * .43f;
                g.green = .60f + detail * .40f;
                g.blue = .47f + noise * .5f;
                g.alpha = .45f + noise * .55f;
            }
            else if (random < .004f && detail > .75f)
            {
                g.kind = 19;
                g.glyph = '*';
                g.red = .85f;
                g.green = .91f;
                g.blue = 1;
                g.alpha = .8f;
            }
            else if (random > .018f)
            {
                continue;
            }
            if (g.kind == 18 && detail > .80f)
            {
                Glyph halo = g;
                halo.kind = 21;
                if (!scene_append(scene, halo))
                {
                    return false;
                }
            }
            if (!scene_append(scene, g))
            {
                return false;
            }
        }
    }
    return true;
}
