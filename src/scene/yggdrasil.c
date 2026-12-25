#include "scene_internal.h"
#include <math.h>
#include <stdlib.h>

// World units are fractions of the screen height, with the origin at the center.
typedef struct
{
    float x;
    float y;
} Point;

typedef struct
{
    float leaf;
    float wood;
    float vein;
    char stroke;
} Cell;

typedef struct
{
    Cell *cells;
    int columns;
    int rows;
    float dx;
    float dy;
    uint32_t seed;
    int branch;
} Tree;

static Point position(const Tree *tree, int x, int y)
{
    return (Point){ (x - (tree->columns - 1) * .5f) * tree->dx,
                    (y - (tree->rows - 1) * .5f) * tree->dy };
}

static float variation(const Tree *tree, int channel)
{
    return scene_cell_noise(tree->branch, channel, tree->seed) - .5f;
}

static char stroke_for_angle(float angle)
{
    float slope = fabsf(sinf(angle));
    if (slope < .32f)
    {
        return '|';
    }
    if (slope > .91f)
    {
        return '-';
    }
    return sinf(angle) * cosf(angle) > 0 ? '/' : '\\';
}

// Stamp a short section of a limb. The brightest strand follows the curve rather
// than the screen grid, so it can carry a pulse from the roots into the crown.
static void wood(Tree *tree, Point p, float radius, float angle, float light)
{
    int cx = (int)roundf(p.x / tree->dx + (tree->columns - 1) * .5f);
    int cy = (int)roundf(p.y / tree->dy + (tree->rows - 1) * .5f);
    int rx = (int)ceilf(radius / tree->dx);
    int ry = (int)ceilf(radius / tree->dy);
    char stroke = stroke_for_angle(angle);
    for (int y = cy - ry; y <= cy + ry; y++)
    {
        for (int x = cx - rx; x <= cx + rx; x++)
        {
            if (x < 0 || y < 0 || x >= tree->columns || y >= tree->rows)
            {
                continue;
            }
            Point q = position(tree, x, y);
            float distance = hypotf(q.x - p.x, q.y - p.y);
            if (distance > radius)
            {
                continue;
            }
            Cell *cell = &tree->cells[y * tree->columns + x];
            float depth = 1 - distance / radius;
            if (depth > cell->wood)
            {
                cell->wood = depth;
                cell->stroke = stroke;
            }
            float thread = scene_clamp(1 - distance / (tree->dx * .85f), 0, 1);
            cell->vein = fmaxf(cell->vein, thread * light);
        }
    }
}

static void foliage(Tree *tree, Point p, float size)
{
    int cx = (int)roundf(p.x / tree->dx + (tree->columns - 1) * .5f);
    int cy = (int)roundf(p.y / tree->dy + (tree->rows - 1) * .5f);
    int rx = (int)ceilf(size / tree->dx);
    int ry = (int)ceilf(size * .72f / tree->dy);
    for (int y = cy - ry; y <= cy + ry; y++)
    {
        for (int x = cx - rx; x <= cx + rx; x++)
        {
            if (x < 0 || y < 0 || x >= tree->columns || y >= tree->rows)
            {
                continue;
            }
            Point q = position(tree, x, y);
            float distance = hypotf(q.x - p.x, (q.y - p.y) * 1.4f);
            Cell *cell = &tree->cells[y * tree->columns + x];
            cell->leaf = fmaxf(cell->leaf, 1 - distance / size);
        }
    }
}

static void limb(Tree *tree, Point start, float angle, float length, float radius, int depth, bool root)
{
    tree->branch++;
    float curve = variation(tree, 1) * .8f;
    if (depth == 4)
    {
        curve -= .44f * sinf(angle);
    }
    if (root)
    {
        curve = variation(tree, 1) * .36f + .18f * sinf(angle);
    }
    float spread = .36f + variation(tree, 2) * .4f;
    float light = depth >= 3 ? 1 : .45f;
    int steps = (int)ceilf(length / (tree->dx * .45f));
    Point p = start;
    for (int i = 0; i < steps; i++)
    {
        float t = (float)i / steps;
        float heading = angle + curve * t + .12f * sinf(t * 7);
        if (root)
        {
            heading = scene_clamp(heading, 1.77f, 4.51f);
        }
        p.x += sinf(heading) * length / steps;
        p.y -= cosf(heading) * length / steps;
        if (p.y > .515f || p.y < -.475f || fabsf(p.x) > .69f)
        {
            return;
        }
        wood(tree, p, fmaxf(tree->dx * .68f, radius * (1 - .45f * t)), heading, light);
        if (!root && depth <= 2 && i == steps / 2)
        {
            foliage(tree, p, depth == 2 ? .085f : .092f);
        }
    }
    if (depth == 0)
    {
        if (!root)
        {
            foliage(tree, p, .078f + variation(tree, 4) * .045f);
        }
        return;
    }
    float direction = angle + curve;
    if (root)
    {
        direction = scene_clamp(direction, 2.04f, 4.24f);
    }
    float bias = root ? 0 : -.08f * sinf(direction);
    limb(tree, p, direction + bias - spread, length * .68f, radius * .59f, depth - 1, root);
    limb(tree, p, direction + bias + spread, length * .73f, radius * .55f, depth - 1, root);
}

static void grow(Tree *tree)
{
    float phase = variation(tree, 7) * 2;
    for (int strand = 0; strand < 5; strand++)
    {
        float offset = strand * 1.257f + phase;
        float previous = 0;
        for (int i = 0; i <= 160; i++)
        {
            float t = i / 160.0f;
            float twist = sinf(offset + t * 7.4f);
            float x = twist * (.034f + .035f * (1 - t) * (1 - t)) + .014f * sinf(t * 5);
            Point p = { x, .215f - .32f * t };
            float radius = .019f + .019f * (1 - t) * (1 - t);
            float angle = i ? atan2f(x - previous, .002f) : 0;
            wood(tree, p, radius, angle, .6f + .4f * cosf(offset + t * 7.4f));
            previous = x;
        }
    }
    for (int i = -4; i <= 4; i++)
    {
        float side = fabsf((float)i);
        Point fork = { i * .011f, -.095f + side * .027f };
        float angle = i * .32f + variation(tree, 8) * .16f;
        limb(tree, fork, angle, .106f + side * .018f, .022f, 4, false);
    }
    for (int i = -3; i <= 3; i++)
    {
        Point base = { i * .016f, .19f };
        float angle = 3.14159f + i * .42f;
        float length = .076f + .029f * fabsf((float)i);
        limb(tree, base, angle, length, .027f, 3, true);
    }
}

static Glyph bark(Cell cell, Point p, float grain, float random)
{
    float light = .12f + grain * .32f + cell.wood * .14f;
    float gold = cell.vein * cell.vein * .75f;
    char symbol = cell.stroke;
    if (random >= .72f)
    {
        symbol = random < .9f ? ':' : 'Y';
    }
    if (gold > .6f && random > .87f)
    {
        symbol = '+';
    }
    return (Glyph){ 0, 0, symbol, light + gold * .65f, light * .69f + gold * .57f,
                    light * .45f + gold * .26f, .95f, 23, p.y * 22 + p.x * 5 };
}

static Glyph leaf(Cell cell, Point p, float noise, float random, unsigned hash)
{
    float light = scene_clamp(.21f - p.y + noise * .84f - cell.leaf * .42f, 0, 1);
    float edge = scene_clamp((.36f - cell.leaf) * 2, 0, 1);
    float blue = .38f + .53f * noise;
    float green = .32f + .63f * light;
    float red = .04f + .46f * light;
    if (random > .94f)
    {
        red = .94f;
        green = .96f;
        blue = .81f;
    }
    return (Glyph){ 0, 0, "vyxo*+;Y"[hash % 8], red, green, blue, .72f + edge * .26f,
                    24, noise * 6.28f };
}

// Short trails of light hang from the lower edge of the canopy.
static bool pendants(Scene *scene, const Tree *tree)
{
    for (int x = 0; x < tree->columns; x++)
    {
        float chance = scene_cell_noise(x, 0, tree->seed + 17);
        if (chance > .18f)
        {
            continue;
        }
        int bottom = -1;
        for (int y = 0; y < tree->rows; y++)
        {
            if (tree->cells[y * tree->columns + x].leaf > .15f)
            {
                bottom = y;
            }
        }
        if (bottom < 0 || fabsf(position(tree, x, bottom).x) < .13f)
        {
            continue;
        }
        float length = .035f + .11f * scene_cell_noise(x, 1, tree->seed);
        int count = (int)(length / tree->dy);
        for (int i = 1; i <= count && bottom + i < tree->rows; i++)
        {
            Cell cell = tree->cells[(bottom + i) * tree->columns + x];
            if (cell.wood > 0)
            {
                break;
            }
            Point p = position(tree, x, bottom + i);
            char symbol = i % 3 == 0 ? ':' : '.';
            if (i == count)
            {
                symbol = '*';
            }
            float alpha = i == count ? .94f : .45f;
            Glyph g = { scene->width * .5f + p.x / tree->dx * scene->cell_width,
                        scene->height * .5f + p.y / tree->dy * scene->cell_height,
                        symbol, .87f, .84f, .51f, alpha, 26, chance * 35 };
            if (!scene_append(scene, g))
            {
                return false;
            }
        }
    }
    return true;
}

static bool paint(Scene *scene, const Tree *tree)
{
    for (int y = 0; y < tree->rows; y++)
    {
        for (int x = 0; x < tree->columns; x++)
        {
            Point p = position(tree, x, y);
            Cell cell = tree->cells[y * tree->columns + x];
            float random = scene_cell_noise(x, y, tree->seed);
            float detail = scene_cell_noise(x, y, tree->seed + 2);
            float noise = scene_noise(p.x * 24, p.y * 29, tree->seed);
            float coverage = cell.leaf + (noise - .5f) * .55f;
            float canopy = scene_noise(p.x * 9, p.y * 12, tree->seed + 11);
            float light = .55f * noise + .45f * canopy;
            float height = .46f - fabsf(p.x) * .52f;
            float shade = scene_clamp((height + p.y) * 4, 0, 1);
            light *= 1 - .5f * shade;
            Glyph g;
            if (cell.wood > 0 && (cell.leaf < .25f || detail > .52f || cell.vein > .6f))
            {
                float grain = scene_noise(p.x * 85 + 3 * sinf(p.y * 14), p.y * 8, tree->seed + 5);
                g = bark(cell, p, grain, detail);
            }
            else if (cell.leaf > 0 && coverage > .05f && random < .42f + coverage * .72f)
            {
                g = leaf(cell, p, light, detail, scene_hash(x, y, tree->seed + 3));
            }
            else if (random < .012f && fabsf(p.x) < .56f && p.y > -.32f && p.y < .38f)
            {
                g = (Glyph){ 0, 0, (float)(detail > .88f ? '+' : '.'), 1, .84f, .48f, .86f, 25, detail * 6.28f };
            }
            else if (random < .026f + .12f * canopy * canopy && p.y > .18f &&
                     fabsf(p.x) < .68f && noise > .42f)
            {
                g = (Glyph){ 0, 0, '.', .16f, .52f, .59f, .42f * canopy, 3, detail * 6.28f };
            }
            else if (random < .026f)
            {
                g = (Glyph){ 0, 0, (float)(detail > .94f ? '*' : '.'), .58f, .73f, 1, .22f + .48f * detail,
                             detail > .94f ? 19.0f : 3.0f, detail * 6.28f };
            }
            else
            {
                continue;
            }
            g.x = scene->width * .5f + p.x / tree->dx * scene->cell_width;
            g.y = scene->height * .5f + p.y / tree->dy * scene->cell_height;
            if (!scene_append(scene, g))
            {
                return false;
            }
        }
    }
    return true;
}

bool make_yggdrasil(Scene *scene, uint32_t seed)
{
    float scale = fminf(scene->height * .85f, scene->width * .64f);
    Tree tree = {
        .columns = scene->width / scene->cell_width,
        .rows = scene->height / scene->cell_height,
        .dx = scene->cell_width / scale,
        .dy = scene->cell_height / scale,
        .seed = seed
    };
    tree.cells = calloc((size_t)tree.columns * tree.rows, sizeof *tree.cells);
    if (!tree.cells)
    {
        return false;
    }
    grow(&tree);
    bool success = paint(scene, &tree) && pendants(scene, &tree);
    free(tree.cells);
    return success;
}
