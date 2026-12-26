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
    float rim;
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
                // Project the surface normal onto the incoming light.
                float rim = (-.8f * (q.x - p.x) - .6f * (q.y - p.y)) / radius;
                cell->rim = rim * light;
            }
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
            foliage(tree, p, depth == 2 ? .068f : .079f);
        }
    }
    if (depth == 0)
    {
        if (!root)
        {
            foliage(tree, p, .068f + variation(tree, 4) * .045f);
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

// The outlying branches form separate shelves of foliage. The curved trunk
// connects them with a few heavy limbs, leaving open sky between the crowns.
typedef struct
{
    Point start;
    Point bend;
    Point end;
    float width;
    float tip;
} Arc;

static void arch(Tree *tree, Arc arc)
{
    for (int i = 0; i <= 160; i++)
    {
        float t = i / 160.0f;
        float u = 1 - t;
        Point p = {
            u * u * arc.start.x + 2 * t * u * arc.bend.x + t * t * arc.end.x,
            u * u * arc.start.y + 2 * t * u * arc.bend.y + t * t * arc.end.y
        };
        float dx = u * (arc.bend.x - arc.start.x) + t * (arc.end.x - arc.bend.x);
        float dy = u * (arc.bend.y - arc.start.y) + t * (arc.end.y - arc.bend.y);
        float width = scene_mix(arc.width, arc.tip, t);
        wood(tree, p, width, atan2f(dx, -dy), .8f);
    }
}

static void grow(Tree *tree)
{
    const Arc limbs[] = {
        { { -.04f, .22f }, { .16f, .12f }, { .02f, -.09f }, .062f, .044f },
        { { .02f, -.09f }, { -.12f, -.24f }, { -.04f, -.35f }, .044f, .012f },
        { { .06f, .04f }, { .21f, -.07f }, { .40f, -.12f }, .036f, .009f },
        { { .05f, -.04f }, { .04f, -.21f }, { .23f, -.30f }, .033f, .009f },
        { { .01f, -.09f }, { -.22f, -.06f }, { -.37f, -.19f }, .033f, .009f },
        { { .03f, .14f }, { -.16f, .00f }, { -.38f, .04f }, .025f, .007f },
        { { .03f, .04f }, { .28f, .19f }, { .50f, .08f }, .023f, .007f },
        { { -.04f, .22f }, { -.21f, .31f }, { -.45f, .29f }, .054f, .011f },
        { { -.04f, .22f }, { .12f, .29f }, { .40f, .30f }, .049f, .009f },
        { { -.04f, .22f }, { -.18f, .24f }, { -.29f, .37f }, .038f, .009f },
        { { -.04f, .22f }, { .21f, .23f }, { .22f, .39f }, .032f, .008f },
        { { -.04f, .22f }, { -.02f, .35f }, { -.08f, .42f }, .029f, .008f }
    };
    const int limb_count = sizeof limbs / sizeof limbs[0];
    for (int i = 0; i < limb_count; i++)
    {
        arch(tree, limbs[i]);
        if (i > 0 && i < 7)
        {
            Arc arc = limbs[i];
            Point fork = { .25f * arc.start.x + .5f * arc.bend.x + .25f * arc.end.x,
                           .25f * arc.start.y + .5f * arc.bend.y + .25f * arc.end.y };
            float angle = arc.end.x > 0 ? .43f : -.58f;
            limb(tree, fork, angle, .068f, .012f, 3, false);
            limb(tree, fork, angle * 2.8f, .067f, .009f, 2, false);
        }
    }

    const struct
    {
        int limb_index;
        float angle;
    } tips[] = {
        { 1, -.26f }, { 3, .64f }, { 2, .98f }, { 4, -.82f }, { 5, -1.23f }, { 6, .97f }
    };
    const int tip_count = sizeof tips / sizeof tips[0];
    for (int i = 0; i < tip_count; i++)
    {
        Point tip = limbs[tips[i].limb_index].end;
        float angle = tips[i].angle;
        float length = i == 0 ? .045f : .082f;
        foliage(tree, tip, .094f);
        limb(tree, tip, angle + .95f, length * .83f, .009f, 2, false);
        limb(tree, tip, angle, length, .012f, 3, false);
        limb(tree, tip, angle - .8f, length * .82f, .009f, 2, false);
    }
    for (int i = 7; i < limb_count; i++)
    {
        float angle = 3.14f + (limbs[i].end.x > 0 ? -.67f : .67f);
        if (i < 9)
        {
            angle = i == 7 ? 4.35f : 1.94f;
        }
        limb(tree, limbs[i].end, angle, i < 9 ? .071f : .034f, .01f, 3, true);
    }
    limb(tree, (Point){ -.14f, .263f }, 3.65f, .061f, .017f, 3, true);
    limb(tree, (Point){ .08f, .255f }, 2.65f, .063f, .017f, 3, true);
    limb(tree, (Point){ .02f, .25f }, 3.22f, .067f, .015f, 3, true);
    limb(tree, (Point){ -.26f, .29f }, 4.18f, .068f, .012f, 3, true);
    limb(tree, (Point){ .25f, .295f }, 2.08f, .059f, .012f, 3, true);
    for (int strand = 0; strand < 4; strand++)
    {
        float offset = strand * 1.57f + variation(tree, 7);
        float previous = 0;
        for (int i = 0; i <= 192; i++)
        {
            float t = i / 192.0f;
            float twist = sinf(offset + t * 7.4f);
            float x = twist * .032f + .062f * sinf(t * 4.8f - .8f);
            Point p = { x, .22f - .34f * t };
            float angle = i ? atan2f(x - previous, .00177f) : 0;
            wood(tree, p, .018f, angle, .82f);
            previous = x;
        }
    }
}

static Glyph ink(char symbol, float kind, float phase)
{
    return (Glyph){ 0, 0, symbol, 1, 1, 1, 1, kind, phase };
}

static Glyph bark(Cell cell, Point p, float grain, float random)
{
    float light = .42f + cell.rim * .72f + (grain - .5f) * .48f;
    char symbol = cell.stroke;
    if (light < .18f)
    {
        symbol = random < .45f ? '.' : ':';
    }
    else if (light > .68f)
    {
        symbol = random < .46f ? '#' : cell.stroke;
    }
    else if (random < .16f)
    {
        symbol = 'Y';
    }
    Glyph g = ink(symbol, 23, p.y * 22 + p.x * 5);
    g.alpha = scene_clamp(.24f + light * .86f, .22f, 1);
    return g;
}

static Glyph leaf(float value, unsigned hash, float phase)
{
    // Group characters by approximate ink coverage, from sparse to dense.
    static const char tones[][4] = {
        ".,.", ":;'", "-~^", "v+*", "xoz", "aey", "%OX", "HNM", "@#W"
    };
    int index = (int)(scene_clamp(value, 0, .999f) * 9);
    return ink(tones[index][hash % 3], 24, phase);
}

// Short trails of light hang from the lower edge of the canopy.
static bool pendants(Scene *scene, const Tree *tree)
{
    for (int x = 0; x < tree->columns; x++)
    {
        float chance = scene_cell_noise(x, 0, tree->seed + 17);
        if (chance > .26f)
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
        float length = .035f + .13f * scene_cell_noise(x, 1, tree->seed);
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
                        symbol, 1, 1, 1, alpha, 26, chance * 35 };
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
            float coverage = cell.leaf + (noise - .5f) * .66f;
            float canopy = scene_noise(p.x * 9, p.y * 12, tree->seed + 11);
            float sun = .42f - p.y * .82f - p.x * .32f;
            float light = sun + (canopy - .5f) * .94f + (noise - .5f) * .52f;
            light += (coverage - .45f) * .32f;
            light = scene_clamp(light, 0, 1);
            float shade = scene_clamp(.5f + .8f * light, 0, 1);
            Glyph g;
            if (cell.wood > 0 && (cell.leaf < .23f || detail > .68f))
            {
                float grain = scene_noise(p.x * 85 + 3 * sinf(p.y * 14), p.y * 8, tree->seed + 5);
                g = bark(cell, p, grain, detail);
            }
            else if (cell.leaf > 0 && coverage > .01f && random < (.48f + coverage * .82f) * shade)
            {
                g = leaf(light, scene_hash(x, y, tree->seed + 3), noise * 6.28f);
                g.alpha = .44f + .56f * light;
            }
            else if (p.y > .275f && random < .4f * noise &&
                     fabsf(p.y - .30f - .03f * sinf(p.x * 9)) < .018f + .07f * canopy)
            {
                float ripple = scene_noise(p.x * 12, p.y * 115, tree->seed + 22);
                g = ink(ripple > .57f ? '-' : '.', 7, detail * 6.28f);
                g.alpha = .22f + .35f * ripple;
            }
            else if (random < .014f && fabsf(p.x) < .56f && p.y > -.32f && p.y < .38f)
            {
                g = ink(detail > .84f ? '+' : '.', 25, detail * 6.28f);
            }
            else if (random < .018f)
            {
                g = ink(detail > .95f ? '*' : '.', 3, detail * 6.28f);
                g.alpha = .22f + .55f * detail;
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

bool make_silverwood(Scene *scene, uint32_t seed)
{
    float scale = fminf(scene->height * .84f, scene->width * .64f);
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
