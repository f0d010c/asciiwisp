#include "scene.h"
#include "scene_internal.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

const wchar_t *scene_name(int id)
{
    static const wchar_t *const names[SCENE_COUNT] = { L"Whispering grove", L"Spiral night",
                                                       L"Tempest sea",      L"Midnight metropolis",
                                                       L"Veil nebula",      L"Ember caldera",
                                                       L"Polar lights",     L"Sakura bloom",
                                                       L"Golden ginkgo", L"Yggdrasil", L"Custom design" };
    return names[id >= 0 && id < SCENE_COUNT ? id : SCENE_FOREST];
}

#define PI 3.14159265358979323846f
#define MAX_BRANCHES 520
#define MAX_CLUSTERS 350
#define LEAF_COUNT 230
#define FIREFLY_COUNT 32

typedef struct
{
    float ax;
    float ay;
    float bx;
    float by;
    float ra;
    float rb;
} Branch;

typedef struct
{
    float x;
    float y;
    float rx;
    float ry;
    float light;
} Cluster;

typedef struct
{
    Branch branches[MAX_BRANCHES];
    Cluster clusters[MAX_CLUSTERS];
    int bn;
    int cn;
    uint32_t rng;
} Tree;

float scene_clamp(float x, float lo, float hi)
{
    return fminf(hi, fmaxf(lo, x));
}

float scene_mix(float a, float b, float t)
{
    return a + (b - a) * t;
}

static uint32_t next_random(uint32_t *s)
{
    uint32_t x = *s ? *s : 0x9e3779b9u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return *s = x;
}

static float randomf(uint32_t *s)
{
    return (float)(next_random(s) >> 8) / 16777216.0f;
}

static float between(uint32_t *s, float a, float b)
{
    return scene_mix(a, b, randomf(s));
}

uint32_t scene_hash(int x, int y, uint32_t seed)
{
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + seed * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

float scene_cell_noise(int x, int y, uint32_t seed)
{
    return (float)(scene_hash(x, y, seed) >> 8) / 16777216.0f;
}

float scene_noise(float x, float y, uint32_t seed)
{
    int ix = (int)floorf(x), iy = (int)floorf(y);
    float tx = x - (float)ix, ty = y - (float)iy;
    tx = tx * tx * (3 - 2 * tx);
    ty = ty * ty * (3 - 2 * ty);
    return scene_mix(
        scene_mix(scene_cell_noise(ix, iy, seed), scene_cell_noise(ix + 1, iy, seed), tx),
        scene_mix(scene_cell_noise(ix, iy + 1, seed), scene_cell_noise(ix + 1, iy + 1, seed), tx),
        ty);
}

bool scene_append(Scene *scene, Glyph glyph)
{
    if (scene->count == scene->capacity)
    {
        size_t new_capacity = scene->capacity ? scene->capacity * 2 : 4096;
        Glyph *expanded = realloc(scene->glyphs, new_capacity * sizeof *expanded);
        if (!expanded)
        {
            return false;
        }
        scene->glyphs = expanded;
        scene->capacity = new_capacity;
    }
    scene->glyphs[scene->count++] = glyph;
    return true;
}

static void cluster(Tree *tree, float x, float y, float radius)
{
    if (tree->cn >= MAX_CLUSTERS)
    {
        return;
    }
    tree->clusters[tree->cn++] =
        (Cluster){ x, y, radius * between(&tree->rng, 0.9f, 1.65f),
                   radius * between(&tree->rng, 0.65f, 1.12f), randomf(&tree->rng) };
}

static void twig(Tree *tree, float x, float y, float angle, float length, float radius, int depth)
{
    if (tree->bn >= MAX_BRANCHES - 2)
    {
        return;
    }
    float bend = between(&tree->rng, -0.22f, 0.22f);
    float mx = x + sinf(angle) * length * 0.5f, my = y + cosf(angle) * length * 0.5f;
    float ex = mx + sinf(angle + bend) * length * 0.5f,
          ey = my + cosf(angle + bend) * length * 0.5f;
    tree->branches[tree->bn++] = (Branch){ x, y, mx, my, radius, radius * 0.68f };
    tree->branches[tree->bn++] = (Branch){ mx, my, ex, ey, radius * 0.68f, radius * 0.3f };
    if (depth <= 0 || length < 0.034f)
    {
        cluster(tree, ex, ey, between(&tree->rng, 0.035f, 0.073f));
        cluster(tree, mx, my + 0.017f, between(&tree->rng, 0.03f, 0.055f));
        return;
    }
    float d = angle > 0 ? 1.0f : -1.0f;
    twig(tree, ex, ey, angle + bend - d * between(&tree->rng, 0.28f, 0.52f),
         length * between(&tree->rng, 0.48f, 0.69f), radius * 0.5f, depth - 1);
    twig(tree, mx, my, angle + d * between(&tree->rng, 0.34f, 0.76f),
         length * between(&tree->rng, 0.45f, 0.61f), radius * 0.43f, depth - 1);
    if (depth <= 2)
    {
        cluster(tree, ex, ey, between(&tree->rng, 0.035f, 0.06f));
    }
}

static void generate_tree(Tree *tree, uint32_t seed, bool sakura)
{
    memset(tree, 0, sizeof *tree);
    tree->rng = seed;
    float px = 0, py = 0;
    for (int i = 1; i <= 11; i++)
    {
        float p = (float)i / 11, x = 0.026f * sinf(p * 3.5f) + 0.014f * p, y = 0.64f * p;
        float ra = 0.036f * powf(1 - (float)(i - 1) / 11, 1.17f) + 0.001f,
              rb = 0.036f * powf(1 - p, 1.17f) + 0.001f;
        if (tree->bn < MAX_BRANCHES)
        {
            tree->branches[tree->bn++] = (Branch){ px, py, x, y, ra, rb };
        }
        if (i >= 3 && i <= 10)
        {
            float side = (i & 1) ? -1.0f : 1.0f;
            float l =
                0.15f + 0.095f * sinf((float)(i - 3) * PI / 7) + between(&tree->rng, -.012f, .02f);
            float a = side * scene_mix(1.12f, 0.60f, (float)(i - 3) / 7);
            twig(tree, x, y, a + between(&tree->rng, -0.12f, 0.12f), l, ra * 0.53f, 3);
            if (i >= 4 && i <= 8)
            {
                twig(tree, x, y, -side * between(&tree->rng, 0.7f, 1.08f), l * 0.83f, ra * 0.46f,
                     2);
            }
        }
        px = x;
        py = y;
    }
    twig(tree, px, py, 0.08f, 0.09f, 0.004f, 2);
    for (int i = 0; i < 8; i++)
    {
        float a = (float)i * PI / 4;
        cluster(tree, 0.055f * cosf(a), 0.61f + 0.07f * sinf(a), 0.047f);
    }
    // Overlap the leaf clusters to fill the canopy without closing every gap.
    for (int i = 0; i < 12; i++)
    {
        float y = .43f + (float)i * .021f;
        float x = between(&tree->rng, -.09f, .09f) + .024f * sinf((float)i * 1.1f);
        cluster(tree, x, y, between(&tree->rng, .065f, .092f));
    }
    for (int i = 0; i < 8; i++)
    {
        float side = (i & 1) ? -1.0f : 1.0f;
        cluster(tree, side * between(&tree->rng, .12f, .25f), between(&tree->rng, .44f, .67f),
                between(&tree->rng, .048f, .074f));
    }
    for (int i = 0; i < 5 && tree->bn < MAX_BRANCHES; i++)
    {
        float d = (float)(i - 2) * 0.024f;
        tree->branches[tree->bn++] = (Branch){ d * 0.6f, 0.06f, d * 2.7f, -0.025f, 0.017f, 0.002f };
    }
    for (int i = 0; i < tree->bn; i++)
    {
        Branch *b = &tree->branches[i];
        float spread = sakura ? 1.43f : 1.08f, height = sakura ? .79f : .88f;
        b->ax *= spread;
        b->bx *= spread;
        b->ay *= height;
        b->by *= height;
    }
    for (int i = 0; i < tree->cn; i++)
    {
        Cluster *c = &tree->clusters[i];
        c->x *= sakura ? 1.43f : 1.08f;
        c->y *= sakura ? .79f : .88f;
        c->rx *= sakura ? 1.29f : 1.04f;
        c->ry *= sakura ? .81f : .92f;
    }
    // Use the full tree bounds so uneven branches do not shift it off center.
    float left = 0, right = 0;
    for (int i = 0; i < tree->bn; i++)
    {
        Branch *b = &tree->branches[i];
        left = fminf(left, fminf(b->ax - b->ra, b->bx - b->rb));
        right = fmaxf(right, fmaxf(b->ax + b->ra, b->bx + b->rb));
    }
    for (int i = 0; i < tree->cn; i++)
    {
        Cluster *c = &tree->clusters[i];
        left = fminf(left, c->x - c->rx);
        right = fmaxf(right, c->x + c->rx);
    }
    float center = (left + right) * .5f;
    for (int i = 0; i < tree->bn; i++)
    {
        tree->branches[i].ax -= center;
        tree->branches[i].bx -= center;
    }
    for (int i = 0; i < tree->cn; i++)
    {
        tree->clusters[i].x -= center;
    }
}

static float distance_branch(float x, float y, const Branch *b, float *edge, bool signed_distance)
{
    float dx = b->bx - b->ax, dy = b->by - b->ay, s = dx * dx + dy * dy;
    if (s < 1e-8f)
    {
        return -1;
    }
    float t = scene_clamp(((x - b->ax) * dx + (y - b->ay) * dy) / s, 0, 1),
          r = scene_mix(b->ra, b->rb, t);
    float ox = x - (b->ax + dx * t), oy = y - (b->ay + dy * t);
    *edge = ox / (r + 0.0001f);
    float distance = sqrtf(ox * ox + oy * oy);
    if (signed_distance)
    {
        return r - distance;
    }
    return 1 - distance / (r + 0.0001f);
}

static void palette(int theme, bool sakura, float l, float *r, float *g, float *b)
{
    l = scene_clamp(l, 0, 1);
    if (sakura)
    {
        *r = scene_mix(.50f, 1.0f, l);
        *g = scene_mix(.12f, .83f, l);
        *b = scene_mix(.33f, .92f, l);
    }
    else if (theme == 1)
    {
        *r = scene_mix(.10f, .68f, l);
        *g = scene_mix(.31f, .95f, l);
        *b = scene_mix(.19f, .52f, l);
    }
    else if (theme == 2)
    {
        *r = scene_mix(.21f, .78f, l);
        *g = scene_mix(.32f, .89f, l);
        *b = scene_mix(.48f, 1, l);
    }
    else
    {
        *r = scene_mix(.48f, 1, l);
        *g = scene_mix(.20f, .89f, l);
        *b = scene_mix(.065f, .49f, l);
    }
}

static float terrain(float x)
{
    return -.018f + .010f * sinf(x * 17) + .009f * sinf(x * 8.2f + 1.4f) +
           .025f * expf(-x * x * 57);
}

static float distant_canopy(float x, float y, uint32_t seed)
{
    float silhouette = 0;
    for (int layer = 0; layer < 2; layer++)
    {
        float frequency = layer == 0 ? 7.2f : 5.0f;
        float u = x * frequency + .43f * (float)layer;
        int cell = (int)floorf(u);
        for (int i = -1; i <= 1; i++)
        {
            int n = cell + i;
            float center = ((float)n + .5f + .25f * (scene_cell_noise(n, layer, seed) - .5f) -
                            .43f * (float)layer) /
                           frequency;
            float h = (layer == 0 ? .09f : .055f) +
                      scene_cell_noise(n, layer + 7, seed) * (layer == 0 ? .14f : .08f);
            float base = layer == 0 ? .018f : -.018f;
            float t = (y - base) / h;
            if (t < 0 || t > 1)
            {
                continue;
            }
            float width = (.048f + .033f * scene_cell_noise(n, layer + 3, seed)) * (1 - t) *
                          (.7f + .3f * cosf(t * 32));
            if (fabsf(x - center) < width)
            {
                silhouette = fmaxf(silhouette, layer == 0 ? .60f : 1.0f);
            }
        }
    }
    return silhouette;
}

// Distances are measured in screen heights, with the origin at the roots.
static void generate_ginkgo(Tree *tree, uint32_t seed)
{
    memset(tree, 0, sizeof *tree);
    tree->rng = seed;
    const Branch limbs[] = {
        { 0, -.025f, -.012f, .15f, .058f, .036f },
        { -.012f, .15f, .004f, .25f, .036f, .034f },
        { .004f, .25f, -.025f, .40f, .034f, .019f },
        { -.025f, .40f, .006f, .59f, .019f, .008f },
        { .006f, .59f, -.02f, .70f, .008f, .003f },
        { .004f, .25f, .11f, .38f, .025f, .013f },
        { .11f, .38f, .19f, .57f, .013f, .005f },
        { .11f, .38f, .31f, .45f, .013f, .006f },
        { .31f, .45f, .49f, .46f, .006f, .002f },
        { .31f, .45f, .39f, .56f, .006f, .003f },
        { .004f, .25f, -.14f, .36f, .023f, .014f },
        { -.14f, .36f, -.24f, .52f, .014f, .006f },
        { -.24f, .52f, -.17f, .64f, .006f, .003f },
        { -.14f, .36f, -.36f, .41f, .013f, .006f },
        { -.36f, .41f, -.52f, .44f, .006f, .002f },
        { -.36f, .41f, -.41f, .54f, .006f, .003f },
        { -.025f, .40f, .07f, .49f, .012f, .006f },
        { .07f, .49f, .10f, .66f, .006f, .003f },
        { -.025f, .40f, -.12f, .53f, .012f, .004f },
        { -.012f, .15f, .18f, .30f, .013f, .006f },
        { .18f, .30f, .36f, .35f, .006f, .002f },
        { -.012f, .15f, -.23f, .32f, .013f, .005f },
        { -.23f, .32f, -.43f, .32f, .005f, .002f },
    };
    for (size_t i = 0; i < sizeof limbs / sizeof limbs[0]; i++)
    {
        Branch limb = limbs[i];
        limb.ax += .025f * (scene_noise(limb.ax * 9, limb.ay * 9, seed) - .5f);
        limb.bx += .025f * (scene_noise(limb.bx * 9, limb.by * 9, seed) - .5f);
        tree->branches[tree->bn++] = limb;
        if (limb.rb <= .006f)
        {
            float direction = limb.bx < 0 ? -1.0f : 1.0f;
            twig(tree, limb.bx, limb.by, direction * between(&tree->rng, .3f, 1.2f),
                 .055f, limb.rb, 1);
        }
    }

    // Overlapping fans of foliage leave openings along the main forks.
    const Cluster fans[] = {
        { -.47f, .39f, .13f, .105f, .4f }, { -.36f, .46f, .15f, .125f, .6f },
        { -.22f, .55f, .14f, .13f, .5f }, { -.11f, .63f, .13f, .10f, .7f },
        { .01f, .69f, .10f, .085f, .8f }, { .15f, .62f, .13f, .11f, .6f },
        { .29f, .54f, .15f, .13f, .5f }, { .43f, .44f, .13f, .13f, .6f },
        { .51f, .37f, .10f, .10f, .4f }, { .33f, .35f, .16f, .09f, .3f },
        { -.33f, .34f, .17f, .085f, .3f }, { -.12f, .45f, .11f, .11f, .4f },
        { .12f, .46f, .12f, .11f, .4f }, { .01f, .55f, .10f, .12f, .5f },
    };
    for (size_t i = 0; i < sizeof fans / sizeof fans[0]; i++)
    {
        Cluster fan = fans[i];
        fan.x += between(&tree->rng, -.024f, .024f);
        fan.y += between(&tree->rng, -.025f, .025f);
        tree->clusters[tree->cn++] = fan;
    }
}

static void ginkgo_gold(float light, float *red, float *green, float *blue)
{
    *red = scene_mix(.54f, 1, light);
    *green = scene_mix(.33f, .92f, light);
    *blue = scene_mix(.10f, .67f, light);
}

static bool make_forest(Scene *scene, uint32_t seed)
{
    bool sakura = scene->scene_id == SCENE_SAKURA;
    Tree tree;
    bool ginkgo = scene->scene_id == SCENE_GINKGO;
    if (ginkgo)
    {
        generate_ginkgo(&tree, seed);
    }
    else
    {
        generate_tree(&tree, seed, sakura);
    }
    int cols = (scene->width + scene->cell_width - 1) / scene->cell_width,
        rows = (scene->height + scene->cell_height - 1) / scene->cell_height;
    float h = (float)scene->height, bx = (float)scene->width * .5f, by = h * 0.875f;
    const char leaves[] = "vxyosXOV*+.;:Ycua", bark[] = "|/\\YV!lI:.;",
               stars[] = "..*+.:", grass[] = ".,'/\\;_";
    for (int row = 0; row < rows; row++)
    {
        for (int col = 0; col < cols; col++)
        {
            float px = (float)(col * scene->cell_width) + 0.5f * (float)scene->cell_width,
                  py = (float)(row * scene->cell_height) + 0.5f * (float)scene->cell_height;
            float x = (px - bx) / h, y = (by - py) / h, r = scene_cell_noise(col, row, seed),
                  q = scene_cell_noise(col, row, seed + 7);
            Glyph g = { px, py, 0, 0, 0, 0, 1, 0, r * 6.283f };
            float cov = -2, lc = 0, bc = -2, be = 0;
            if (x > -.68f && x < .68f && y > -.04f && y < .85f)
            {
                for (int i = 0; i < tree.cn; i++)
                {
                    Cluster *c = &tree.clusters[i];
                    float dx = (x - c->x) / c->rx, dy = (y - c->y) / c->ry;
                    if (fabsf(dx) > 1.5f || fabsf(dy) > 1.5f)
                    {
                        continue;
                    }
                    float d = 1 - sqrtf(dx * dx + dy * dy);
                    if (d > cov)
                    {
                        cov = d;
                        lc = c->light;
                    }
                }
                for (int i = 0; i < tree.bn; i++)
                {
                    Branch *b = &tree.branches[i];
                    float margin = ginkgo ? b->ra + .025f : b->ra;
                    if (x < fminf(b->ax, b->bx) - margin || x > fmaxf(b->ax, b->bx) + margin ||
                        y < fminf(b->ay, b->by) - margin || y > fmaxf(b->ay, b->by) + margin)
                    {
                        continue;
                    }
                    float e = 0;
                    float d = distance_branch(x, y, b, &e, ginkgo);
                    if (d > bc)
                    {
                        bc = d;
                        be = e;
                    }
                }
            }
            float tex = scene_noise(x * 19, y * 24, seed + 2);
            cov += (tex - .44f) * .42f + (scene_noise(x * 63, y * 53, seed + 21) - .5f) * .15f;
            bool foliage = cov > 0 && q < scene_clamp(.44f + cov * .88f, .35f, .97f);
            bool branch = bc > 0 && (bc > .17f || q > .22f);
            if (ginkgo)
            {
                float patch = scene_noise(x * 12, y * 14, seed + 31);
                float density = scene_clamp(.52f + cov * .72f + (patch - .5f) * .5f, 0, .98f);
                foliage = cov > -.04f && q < density && bc < -.005f;
                branch = bc > 0;
            }
            if (branch && (!foliage || bc > .51f || q > .78f))
            {
                float shade =
                    scene_clamp(.20f + .26f * tex + .28f * (1 - fabsf(be)) + .12f * r, 0, 1);
                g.glyph =
                    (float)(unsigned char)bark[scene_hash(col, row, seed + 3) % (sizeof bark - 1)];
                g.red = shade * .92f;
                g.green = shade * (sakura ? .62f : .69f);
                g.blue = shade * (sakura ? .61f : .46f);
                g.alpha = .82f;
                if (ginkgo)
                {
                    g.red = .48f * shade;
                    g.green = .38f * shade;
                    g.blue = .31f * shade;
                }
                g.kind = 1;
            }
            else if (foliage)
            {
                float light = scene_clamp(.60f - .37f * x + .48f * (y - .35f), .1f, 1);
                float bright =
                    scene_clamp(.06f + tex * .47f + lc * .20f + r * .21f + light * .28f, .05f, 1);
                palette(scene->theme, sakura, bright, &g.red, &g.green, &g.blue);
                g.glyph = (float)(unsigned char)
                    leaves[scene_hash(col, row, seed + 9) % (sizeof leaves - 1)];
                g.alpha = scene_mix(.47f, .98f, scene_clamp(cov * 1.8f + q * .44f, 0, 1));
                g.kind = 2;
                if (ginkgo)
                {
                    ginkgo_gold(bright, &g.red, &g.green, &g.blue);
                    g.kind = 18;
                }
            }
            else
            {
                float hill = terrain(x);
                float distant = ginkgo ? 0 : distant_canopy(x, y, seed + 101u);
                float ground_density = .24f * expf((y - hill) * 15);
                if (ginkgo && fabsf(x) < .68f)
                {
                    ground_density += .37f * expf(-fabsf(y - hill) * 28);
                }
                if (y < hill && y > hill - .105f && r < ground_density)
                {
                    float close = scene_clamp(1 + (y - hill) * 10, 0, 1);
                    g.glyph = (float)(unsigned char)
                        grass[scene_hash(col, row, seed + 4) % (sizeof grass - 1)];
                    g.red = scene_mix(.10f, .59f, close * q);
                    g.green = g.red * .61f;
                    g.blue = g.red * .30f;
                    g.alpha = .66f;
                    if (ginkgo && fabsf(x) < .57f)
                    {
                        g.red *= 2.1f;
                        g.green *= 2.1f;
                        g.blue *= 2.4f;
                    }
                    if (sakura && q > .66f && fabsf(x) < .48f)
                    {
                        g.glyph = (float)(unsigned char)".+*o"[scene_hash(col, row, seed + 19) % 4];
                        palette(scene->theme, true, .24f + close * q * .29f, &g.red, &g.green,
                                &g.blue);
                        g.alpha = .52f;
                    }
                }
                else if (distant > 0 && r < distant * .39f)
                {
                    float haze = .12f + .10f * tex;
                    g.glyph = (float)(unsigned char)"-/\\.:|"[scene_hash(col, row, seed + 12) % 6];
                    g.red = haze * .65f;
                    g.green = haze * .89f;
                    g.blue = haze * 1.20f;
                    g.alpha = .61f;
                    g.kind = 5;
                }
                else if (y > 0 && y < .12f && r < .025f * expf(-y * 12))
                {
                    g.glyph = (float)(unsigned char)'.';
                    g.red = .19f;
                    g.green = .24f;
                    g.blue = .29f;
                    g.alpha = .24f;
                    g.kind = 5;
                }
                else if (y > .055f && r < (q > .995f ? .12f : .018f))
                {
                    float b = scene_mix(.19f, .89f, q * q);
                    g.glyph = (float)(unsigned char)
                        stars[scene_hash(col, row, seed + 6) % (sizeof stars - 1)];
                    g.red = b * .94f;
                    g.green = b * .91f;
                    g.blue = b;
                    g.alpha = .58f;
                    g.kind = 3;
                    if (ginkgo && q > .78f && cov < -.13f)
                    {
                        g.kind = 19;
                        g.alpha = .85f;
                    }
                }
            }
            // A second, larger quad gives bright stars and leaves a soft falloff.
            if (ginkgo && (g.kind == 19 || (g.kind == 18 && r > .73f)))
            {
                Glyph halo = g;
                halo.kind = g.kind == 19 ? 20.0f : 21.0f;
                if (!scene_append(scene, halo))
                {
                    return false;
                }
            }
            if (g.glyph != 0 && !scene_append(scene, g))
            {
                return false;
            }
        }
    }
    return true;
}

static void reset_leaf(Scene *scene, Leaf *leaf, bool initial)
{
    float h = (float)scene->height;
    uint32_t *r = &scene->random_state;
    leaf->x = (float)scene->width * .5f + between(r, -.33f, .33f) * h;
    leaf->y = h * between(r, .20f, .52f);
    // Start each falling leaf from a glyph in the canopy.
    if (scene->count)
    {
        for (int tries = 0; tries < 24; tries++)
        {
            const Glyph *g = &scene->glyphs[next_random(r) % scene->count];
            if (g->kind == 2 || g->kind == 18)
            {
                leaf->x = g->x;
                leaf->y = g->y;
                break;
            }
        }
    }
    if (initial)
    {
        leaf->y += between(r, 0, .32f) * h;
    }
    bool sakura = scene->scene_id == SCENE_SAKURA;
    leaf->vx = between(r, -8, 10) * h / 1080;
    leaf->vy = between(r, 14, 34) * h / 1080;
    if (sakura)
    {
        leaf->vy *= .67f;
    }
    leaf->phase = between(r, 0, 2 * PI);
    leaf->spin = between(r, -2.1f, 2.1f);
    leaf->size = between(r, .58f, 1);
    leaf->angle = between(r, -PI, PI);
    leaf->age = 0;
    leaf->settled = false;
    leaf->rest_duration = between(r, 15, 38);
    palette(scene->theme, sakura, between(r, .48f, .96f), &leaf->red, &leaf->green, &leaf->blue);
    if (scene->scene_id == SCENE_GINKGO)
    {
        ginkgo_gold(between(r, .5f, 1), &leaf->red, &leaf->green, &leaf->blue);
    }
    leaf->glyph = (unsigned char)(sakura ? "*+o.:v," : "vx+oY.,")[next_random(r) % 7];
}

static void reset_firefly(Scene *scene, Firefly *firefly)
{
    uint32_t *r = &scene->random_state;
    float h = (float)scene->height;
    firefly->x = (float)scene->width * .5f + between(r, -.46f, .46f) * h;
    firefly->y = between(r, .34f, .85f) * h;
    firefly->phase = between(r, 0, 2 * PI);
    firefly->speed = between(r, .12f, .48f);
    firefly->radius = between(r, 12, 65) * h / 1080;
    firefly->brightness = between(r, .45f, .95f);
}

bool scene_create(Scene *scene, int width, int height, int cell_width, int cell_height,
                  uint32_t seed, int theme, int scene_id)
{
    memset(scene, 0, sizeof *scene);
    scene->width = width;
    scene->height = height;
    scene->cell_width = cell_width;
    scene->cell_height = cell_height;
    scene->random_state = seed ? seed : 1234567;
    scene->theme = theme;
    scene->scene_id = scene_id;
    bool tree_scene = scene_id == SCENE_FOREST || scene_id == SCENE_SAKURA ||
                      scene_id == SCENE_GINKGO;
    bool generated;
    if (scene_id == SCENE_YGGDRASIL)
    {
        generated = make_yggdrasil(scene, seed);
    }
    else
    {
        generated = tree_scene ? make_forest(scene, seed) : environment_create(scene, seed);
    }
    if (!generated)
    {
        scene_destroy(scene);
        return false;
    }
    if (tree_scene)
    {
        scene->leaf_count = LEAF_COUNT;
        scene->firefly_count = FIREFLY_COUNT;
        scene->particle_count = scene->leaf_count + scene->firefly_count;
        scene->leaves = calloc(scene->leaf_count, sizeof *scene->leaves);
        scene->fireflies = calloc(scene->firefly_count, sizeof *scene->fireflies);
        scene->particle_glyphs = calloc(scene->particle_count, sizeof *scene->particle_glyphs);
        if (!scene->leaves || !scene->fireflies || !scene->particle_glyphs)
        {
            scene_destroy(scene);
            return false;
        }
        for (size_t i = 0; i < scene->leaf_count; i++)
        {
            reset_leaf(scene, &scene->leaves[i], true);
        }
        for (size_t i = 0; i < scene->firefly_count; i++)
        {
            reset_firefly(scene, &scene->fireflies[i]);
        }
        scene_update(scene, 0, 1);
    }
    scene->mouse_x = -(float)width;
    scene->mouse_y = -(float)height;
    return true;
}

void scene_set_mouse(Scene *scene, float x, float y, float strength)
{
    scene->mouse_x = x;
    scene->mouse_y = y;
    scene->mouse_strength = strength;
}

void scene_update(Scene *scene, float delta, float wind)
{
    scene->clock += delta;
    if (!scene->particle_count)
    {
        return;
    }
    float h = (float)scene->height, scale = h / 1080;
    float width = (float)scene->width, edge_margin = fminf(h * .12f, width * .15f);
    // Each leaf responds differently to the same gust of wind.
    float gust = 6 + 15 * sinf(scene->clock * .37f) + 7 * sinf(scene->clock * .81f + 1.2f);
    for (size_t i = 0; i < scene->leaf_count; i++)
    {
        Leaf *leaf = &scene->leaves[i];
        float flutter = sinf(scene->clock * (.7f + fabsf(leaf->spin)) + leaf->phase);
        float flow = wind * (gust * (.65f + .55f * leaf->size) + 2.5f * leaf->spin);
        leaf->age += delta;
        if (leaf->settled)
        {
            leaf->vx *= fmaxf(0, 1 - delta * 2.8f);
            leaf->x += leaf->vx * delta * .45f;
        }
        else
        {
            float mx = leaf->x - scene->mouse_x, my = leaf->y - scene->mouse_y;
            float influence =
                fmaxf(0, 1 - sqrtf(mx * mx + my * my) / (h * .10f)) * scene->mouse_strength;
            leaf->vx += (flow + flutter * 18 - leaf->vx) * fminf(delta * .9f, 1) +
                        mx * influence * delta * 1.8f;
            leaf->x += leaf->vx * delta * scale;
            leaf->y += leaf->vy * delta * (.90f + .35f * flutter);
            leaf->angle += delta * (leaf->spin + flutter * .40f + wind * .12f);
        }
        // Find the ground under the leaf after it moves, even if it has settled.
        float ground = h * (.875f - terrain((leaf->x - width * .5f) / h));
        if (leaf->settled)
        {
            leaf->y = ground + (float)scene->cell_height * (.70f + .75f * sinf(leaf->phase));
        }
        else if (leaf->y >= ground)
        {
            leaf->settled = true;
            leaf->age = 0;
            leaf->y = ground;
            leaf->angle *= .6f;
        }
        if (leaf->x < 0 || leaf->x > width || leaf->y > h + 20 ||
            (leaf->settled && leaf->age > leaf->rest_duration))
        {
            reset_leaf(scene, leaf, false);
        }
        float fade = leaf->settled
                         ? scene_clamp((leaf->rest_duration - leaf->age) / 7, 0, 1) * .68f
                         : scene_clamp(leaf->age / 1.5f, 0, 1) * (.78f + .22f * fabsf(flutter));
        float edge = scene_clamp(fminf(leaf->x, width - leaf->x) / edge_margin, 0, 1);
        fade *= edge * edge * (3 - 2 * edge);
        scene->particle_glyphs[i] = (Glyph){ leaf->x,           leaf->y,     (float)leaf->glyph,
                                             leaf->red,         leaf->green, leaf->blue,
                                             fade * leaf->size, 4,           leaf->angle };
    }
    for (size_t i = 0; i < scene->firefly_count; i++)
    {
        Firefly *firefly = &scene->fireflies[i];
        float phase = scene->clock * firefly->speed + firefly->phase;
        float x = firefly->x + firefly->radius * (sinf(phase) + .35f * sinf(phase * 1.83f));
        float y = firefly->y + firefly->radius * .57f * cosf(phase * 1.29f + firefly->phase);
        float blink = .14f + .86f * powf(.5f + .5f * sinf(phase * 3.1f + firefly->phase), 2.6f);
        scene->particle_glyphs[scene->leaf_count + i] =
            (Glyph){ x,
                     y,
                     (float)(unsigned char)(i % 7 == 0 ? '*' : '.'),
                     .95f,
                     .91f,
                     scene->scene_id == SCENE_SAKURA ? .72f : .42f,
                     blink * firefly->brightness,
                     6,
                     firefly->phase };
    }
}

void scene_destroy(Scene *scene)
{
    free(scene->image);
    free(scene->glyphs);
    free(scene->particle_glyphs);
    free(scene->leaves);
    free(scene->fireflies);
    memset(scene, 0, sizeof *scene);
}
