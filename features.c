/*
 * Ores, trees and plants.
 *
 * Seamlessness: ore veins and tree canopies cross chunk borders, so each chunk
 * replays every feature that may reach it, including those rooted outside of
 * it. Where a feature goes and what it looks like is a pure function of
 * (seed, world position), never of already generated blocks outside the chunk.
 */
#include <stdlib.h>

#include "cubiomes/finders.h"
#include "structures.h"
#include "terrain_internal.h"

typedef struct {
    uint64_t state;
} Rng;

static inline uint32_t rng_next(Rng *r)
{
    return (uint32_t) (cb_mix(r->state += 0x9E3779B97F4A7C15ULL) >> 32);
}

static inline int rng_int(Rng *r, int bound)
{
    return (int) (rng_next(r) % (uint32_t) bound);
}

static inline double rng_double(Rng *r)
{
    return rng_next(r) / 4294967296.0;
}

/* ---- ores --------------------------------------------------------------- */

enum { ANYWHERE, MOUNTAINS, BADLANDS };
enum { UNIFORM, TRIANGLE };

typedef struct {
    uint8_t ore;            /* stone variant; deepslate is ore + 1 */
    uint8_t shape, where;
    int16_t min_y, max_y;   /* may exceed the world: those attempts are lost */
    uint8_t attempts, rarity, size;
} Vein;

/* the 1.18+ vanilla placement table */
static const Vein VEINS[] = {
    {CB_COAL_ORE,     UNIFORM,  ANYWHERE,  136, 319, 30, 1, 17},
    {CB_COAL_ORE,     TRIANGLE, ANYWHERE,    0, 192, 20, 1, 17},
    {CB_IRON_ORE,     TRIANGLE, ANYWHERE,   80, 384, 90, 1,  9},
    {CB_IRON_ORE,     TRIANGLE, ANYWHERE,  -24,  56, 10, 1,  9},
    {CB_IRON_ORE,     UNIFORM,  ANYWHERE,  -64,  72, 10, 1,  4},
    {CB_GOLD_ORE,     TRIANGLE, ANYWHERE,  -64,  32,  4, 1,  9},
    {CB_GOLD_ORE,     UNIFORM,  ANYWHERE,  -64, -48,  1, 2,  9},
    {CB_GOLD_ORE,     UNIFORM,  BADLANDS,   32, 256, 50, 1,  9},
    {CB_REDSTONE_ORE, UNIFORM,  ANYWHERE,  -64,  15,  4, 1,  8},
    {CB_REDSTONE_ORE, TRIANGLE, ANYWHERE,  -96, -32,  8, 1,  8},
    {CB_DIAMOND_ORE,  TRIANGLE, ANYWHERE, -144,  16,  7, 1,  4},
    {CB_DIAMOND_ORE,  TRIANGLE, ANYWHERE, -144,  16,  4, 1,  8},
    {CB_DIAMOND_ORE,  TRIANGLE, ANYWHERE, -144,  16,  1, 9, 12},
    {CB_LAPIS_ORE,    TRIANGLE, ANYWHERE,  -32,  32,  2, 1,  7},
    {CB_LAPIS_ORE,    UNIFORM,  ANYWHERE,  -64,  64,  4, 1,  7},
    {CB_COPPER_ORE,   TRIANGLE, ANYWHERE,  -16, 112, 16, 1, 10},
    {CB_EMERALD_ORE,  TRIANGLE, MOUNTAINS, -16, 480, 100, 1, 3},
};

static int is_mountain(int biome)
{
    switch (biome) {
        case meadow: case grove: case snowy_slopes: case jagged_peaks:
        case frozen_peaks: case stony_peaks: case cherry_grove: case mountains:
        case wooded_mountains: case gravelly_mountains:
        case modified_gravelly_mountains:
            return 1;
        default:
            return 0;
    }
}

static int is_badlands(int biome)
{
    return biome == badlands || biome == eroded_badlands
        || biome == wooded_badlands_plateau || biome == badlands_plateau;
}

static void ore_block(const TerrainGen *tg, TerrainChunk *out, const CbArea *area, const Vein *v,
                      int x, int y, int z)
{
    uint8_t *b = &out->blocks[CB_COLUMN_INDEX(x, z) + y - CB_MIN_Y];
    if (*b != CB_STONE && *b != CB_DEEPSLATE) {
        return;
    }
    if (v->where != ANYWHERE) {
        const int biome = cb_area_biome(tg, area, x, y, z);
        if (v->where == MOUNTAINS ? !is_mountain(biome) : !is_badlands(biome)) {
            return;
        }
    }
    *b = (uint8_t) (v->ore + (*b == CB_DEEPSLATE));
}

/* (ox, oy, oz): vein origin relative to the chunk being generated */
static void place_vein(const TerrainGen *tg, TerrainChunk *out, const CbArea *area, const Vein *v,
                       Rng *rng, int ox, int oy, int oz)
{
    const double angle = rng_double(rng) * 3.14159265358979323846;
    const double sx = sin(angle) * v->size / 8.0, sz = cos(angle) * v->size / 8.0;
    const double y0 = oy + rng_int(rng, 3) - 1, y1 = oy + rng_int(rng, 3) - 1;

    for (int i = 0; i < v->size; i++) {
        const double t = v->size > 1 ? (double) i / (v->size - 1) : 0.5;
        const double px = ox + 0.5 + lerpd(t, sx, -sx);
        const double py = lerpd(t, y0, y1) + 0.5;
        const double pz = oz + 0.5 + lerpd(t, sz, -sz);
        const double r = ((sin(3.14159265358979323846 * t) + 1.0)
                          * rng_double(rng) * v->size / 16.0 + 1.0) / 2.0;

        const int x_hi = (int) floor(px + r), y_hi = (int) floor(py + r), z_hi = (int) floor(pz + r);
        for (int x = (int) floor(px - r); x <= x_hi; x++) {
            const double dx = (x + 0.5 - px) / r;
            if (x < 0 || x > 15 || dx * dx >= 1.0) {
                continue;
            }
            for (int y = (int) floor(py - r); y <= y_hi; y++) {
                const double dy = (y + 0.5 - py) / r;
                if (y < CB_MIN_Y || y >= CB_MIN_Y + CB_HEIGHT || dx * dx + dy * dy >= 1.0) {
                    continue;
                }
                for (int z = (int) floor(pz - r); z <= z_hi; z++) {
                    const double dz = (z + 0.5 - pz) / r;
                    if (z >= 0 && z <= 15 && dx * dx + dy * dy + dz * dz < 1.0) {
                        ore_block(tg, out, area, v, x, y, z);
                    }
                }
            }
        }
    }
}

void cb_place_ores(const TerrainGen *tg, TerrainChunk *out, const CbArea *area)
{
    const int cx = area->bx / 16, cz = area->bz / 16;

    for (size_t n = 0; n < sizeof(VEINS) / sizeof(*VEINS); n++) {
        const Vein *v = &VEINS[n];
        const int reach = v->size / 8 + v->size / 16 + 2;

        for (int dx = -1; dx <= 1; dx++) {
            for (int dz = -1; dz <= 1; dz++) {
                const uint64_t base = pos_hash(tg->seed ^ 0x6F72657665696E73ULL,
                                               cx + dx, (int) n, cz + dz);
                for (int a = 0; a < v->attempts; a++) {
                    /* every attempt has its own stream, so skipping one that
                     * cannot reach this chunk does not disturb the others */
                    Rng rng = {cb_mix(base + (uint64_t) a * 0xD1B54A32D192ED03ULL)};

                    if (v->rarity > 1 && rng_int(&rng, v->rarity) != 0) {
                        continue;
                    }
                    const int ox = dx * 16 + rng_int(&rng, 16);
                    const int oz = dz * 16 + rng_int(&rng, 16);
                    if (ox < -reach || ox > 15 + reach || oz < -reach || oz > 15 + reach) {
                        continue;
                    }
                    const int range = v->max_y - v->min_y;
                    const int oy = v->shape == UNIFORM
                        ? v->min_y + rng_int(&rng, range + 1)
                        : v->min_y + rng_int(&rng, range / 2 + 1) + rng_int(&rng, range - range / 2 + 1);
                    if (oy < CB_MIN_Y || oy >= CB_MIN_Y + CB_HEIGHT) {
                        continue;
                    }
                    place_vein(tg, out, area, v, &rng, ox, oy, oz);
                }
            }
        }
    }
}

/* ---- trees -------------------------------------------------------------- */

typedef enum {
    OAK, BIRCH, SPRUCE, PINE, JUNGLE, JUNGLE_BUSH, ACACIA, DARK_OAK, CHERRY, MANGROVE,
} Tree;

static inline int is_plant(uint8_t b)
{
    return b >= CB_SHORT_GRASS && b <= CB_DEAD_BUSH;
}

static inline int is_leaves(uint8_t b)
{
    return b >= CB_OAK_LOG && b <= CB_MANGROVE_LEAVES && ((b - CB_OAK_LOG) & 1);
}

/* Leaves only fill free space and logs win over leaves, so the result does not
 * depend on which of two overlapping trees is placed first. */
static void leaf(TerrainChunk *out, int x, int y, int z, uint8_t kind)
{
    if (x < 0 || x > 15 || z < 0 || z > 15 || y >= CB_MIN_Y + CB_HEIGHT) {
        return;
    }
    uint8_t *b = &out->blocks[CB_COLUMN_INDEX(x, z) + y - CB_MIN_Y];
    if (*b == CB_AIR || *b == CB_SNOW) {
        *b = kind;
    }
}

static void trunk(TerrainChunk *out, int x, int y, int z, uint8_t kind)
{
    if (x < 0 || x > 15 || z < 0 || z > 15 || y >= CB_MIN_Y + CB_HEIGHT) {
        return;
    }
    uint8_t *b = &out->blocks[CB_COLUMN_INDEX(x, z) + y - CB_MIN_Y];
    if (*b == CB_AIR || *b == CB_SNOW || *b == CB_WATER || is_leaves(*b) || is_plant(*b)) {
        *b = kind;
    }
}

/* the soil under a trunk */
static void roots(TerrainChunk *out, int x, int y, int z)
{
    if (x >= 0 && x <= 15 && z >= 0 && z <= 15) {
        uint8_t *b = &out->blocks[CB_COLUMN_INDEX(x, z) + y - CB_MIN_Y];
        if (*b == CB_GRASS || *b == CB_PODZOL || *b == CB_MYCELIUM) {
            *b = CB_DIRT;
        }
    }
}

/* a horizontal disc; corners of the square are dropped at random */
static void disc(TerrainChunk *out, Rng *rng, int x, int y, int z, int radius, uint8_t kind)
{
    for (int dx = -radius; dx <= radius; dx++) {
        for (int dz = -radius; dz <= radius; dz++) {
            const int corner = radius > 0 && abs(dx) == radius && abs(dz) == radius;
            /* draw even when outside the chunk: the stream must not diverge */
            const int drop = corner && (radius > 1 || rng_int(rng, 2) == 0);
            if (!drop) {
                leaf(out, x + dx, y, z + dz, kind);
            }
        }
    }
}

static void place_tree(TerrainChunk *out, Rng *rng, Tree tree, int x, int ground, int z)
{
    int y = ground + 1;
    const int top_room = CB_MIN_Y + CB_HEIGHT - 2;

#define TRUNK(log, height) \
    for (int i = 0; i < (height); i++) { trunk(out, x, y + i, z, (log)); }

    switch (tree) {
        case OAK: case BIRCH: case JUNGLE: {
            const uint8_t log = tree == OAK ? CB_OAK_LOG : tree == BIRCH ? CB_BIRCH_LOG : CB_JUNGLE_LOG;
            const int h = tree == OAK ? 4 + rng_int(rng, 3)
                        : tree == BIRCH ? 5 + rng_int(rng, 3) : 7 + rng_int(rng, 6);
            if (y + h > top_room) {
                return;
            }
            roots(out, x, ground, z);
            TRUNK(log, h)
            disc(out, rng, x, y + h - 3, z, 2, log + 1);
            disc(out, rng, x, y + h - 2, z, 2, log + 1);
            disc(out, rng, x, y + h - 1, z, 1, log + 1);
            disc(out, rng, x, y + h, z, 1, log + 1);
            break;
        }
        case SPRUCE: case PINE: {
            const int h = tree == PINE ? 8 + rng_int(rng, 5) : 6 + rng_int(rng, 4);
            const int bare = tree == PINE ? h - 4 : 1 + rng_int(rng, 2);
            if (y + h + 1 > top_room) {
                return;
            }
            roots(out, x, ground, z);
            TRUNK(CB_SPRUCE_LOG, h)
            leaf(out, x, y + h, z, CB_SPRUCE_LEAVES);
            for (int i = h - 1, step = 0; i >= bare; i--, step++) {
                const int radius = step == 0 ? 1 : 1 + (step % 2 == 0) - (step == 1);
                disc(out, rng, x, y + i, z, radius, CB_SPRUCE_LEAVES);
            }
            break;
        }
        case JUNGLE_BUSH:
            trunk(out, x, y, z, CB_JUNGLE_LOG);
            disc(out, rng, x, y, z, 2, CB_JUNGLE_LEAVES);
            disc(out, rng, x, y + 1, z, 1, CB_JUNGLE_LEAVES);
            break;
        case ACACIA: {
            static const int DIR[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
            const int h = 5 + rng_int(rng, 3), d = rng_int(rng, 4), bend = 2 + rng_int(rng, 2);
            if (y + h + 1 > top_room) {
                return;
            }
            roots(out, x, ground, z);
            int tx = x, tz = z;
            for (int i = 0; i < h; i++) {
                if (i >= h - bend) {
                    tx += DIR[d][0];
                    tz += DIR[d][1];
                }
                trunk(out, tx, y + i, tz, CB_ACACIA_LOG);
            }
            disc(out, rng, tx, y + h - 1, tz, 3, CB_ACACIA_LEAVES);
            disc(out, rng, tx, y + h, tz, 1, CB_ACACIA_LEAVES);
            break;
        }
        case DARK_OAK: {
            const int h = 6 + rng_int(rng, 3);
            if (y + h + 1 > top_room) {
                return;
            }
            for (int dx = 0; dx < 2; dx++) {
                for (int dz = 0; dz < 2; dz++) {
                    roots(out, x + dx, ground, z + dz);
                    /* on a downhill side the trunk reaches down to the ground */
                    for (int i = -2; i < h; i++) {
                        trunk(out, x + dx, y + i, z + dz, CB_DARK_OAK_LOG);
                    }
                }
            }
            for (int dx = 0; dx < 2; dx++) {
                for (int dz = 0; dz < 2; dz++) {
                    disc(out, rng, x + dx, y + h - 2, z + dz, 3, CB_DARK_OAK_LEAVES);
                    disc(out, rng, x + dx, y + h - 1, z + dz, 2, CB_DARK_OAK_LEAVES);
                    disc(out, rng, x + dx, y + h, z + dz, 1, CB_DARK_OAK_LEAVES);
                }
            }
            break;
        }
        case CHERRY: {
            const int h = 5 + rng_int(rng, 3);
            if (y + h + 2 > top_room) {
                return;
            }
            roots(out, x, ground, z);
            TRUNK(CB_CHERRY_LOG, h)
            disc(out, rng, x, y + h - 2, z, 3, CB_CHERRY_LEAVES);
            disc(out, rng, x, y + h - 1, z, 4, CB_CHERRY_LEAVES);
            disc(out, rng, x, y + h, z, 3, CB_CHERRY_LEAVES);
            disc(out, rng, x, y + h + 1, z, 1, CB_CHERRY_LEAVES);
            break;
        }
        case MANGROVE: {
            const int h = 6 + rng_int(rng, 4);
            if (y + h + 1 > top_room) {
                return;
            }
            TRUNK(CB_MANGROVE_LOG, h)
            /* stubby prop roots */
            trunk(out, x + 1, y, z, CB_MANGROVE_LOG);
            trunk(out, x - 1, y, z, CB_MANGROVE_LOG);
            trunk(out, x, y, z + 1, CB_MANGROVE_LOG);
            trunk(out, x, y, z - 1, CB_MANGROVE_LOG);
            disc(out, rng, x, y + h - 2, z, 2, CB_MANGROVE_LEAVES);
            disc(out, rng, x, y + h - 1, z, 3, CB_MANGROVE_LEAVES);
            disc(out, rng, x, y + h, z, 2, CB_MANGROVE_LEAVES);
            break;
        }
    }
#undef TRUNK
}

/* Chance (per mille) of a tree in a 4x4 cell, and which one. */
static int tree_chance(int biome, int roll, Tree *tree)
{
    *tree = OAK;
    switch (biome) {
        case forest: case wooded_hills:
            *tree = roll < 20 ? BIRCH : OAK; return 500;
        case flower_forest:
            *tree = roll < 40 ? BIRCH : OAK; return 300;
        case birch_forest: case birch_forest_hills: case tall_birch_forest: case tall_birch_hills:
            *tree = BIRCH; return 500;
        case dark_forest: case dark_forest_hills: case pale_garden:
            *tree = roll < 80 ? DARK_OAK : roll < 90 ? BIRCH : OAK; return 800;
        case taiga: case taiga_hills: case taiga_mountains:
        case snowy_taiga: case snowy_taiga_hills: case snowy_taiga_mountains:
            *tree = roll < 30 ? PINE : SPRUCE; return 500;
        case giant_tree_taiga: case giant_tree_taiga_hills:
        case giant_spruce_taiga: case giant_spruce_taiga_hills:
            *tree = roll < 60 ? PINE : SPRUCE; return 550;
        case grove:
            *tree = SPRUCE; return 400;
        case jungle: case jungle_hills: case modified_jungle: case bamboo_jungle:
        case bamboo_jungle_hills:
            *tree = roll < 50 ? JUNGLE : roll < 90 ? JUNGLE_BUSH : OAK; return 800;
        case jungle_edge: case modified_jungle_edge:
            *tree = roll < 60 ? JUNGLE : OAK; return 150;
        case savanna: case savanna_plateau: case shattered_savanna: case shattered_savanna_plateau:
            *tree = roll < 80 ? ACACIA : OAK; return 70;
        case swamp: case swamp_hills:
            return 100;
        case mangrove_swamp:
            *tree = MANGROVE; return 500;
        case cherry_grove:
            *tree = CHERRY; return 150;
        case wooded_mountains: case mountains:
            *tree = roll < 60 ? SPRUCE : OAK; return 150;
        case wooded_badlands_plateau:
            return 80;
        case meadow:
            *tree = roll < 50 ? BIRCH : OAK; return 6;
        case plains: case sunflower_plains: case river:
            return 5;
        case snowy_tundra:
            *tree = SPRUCE; return 6;
        default:
            return 0;
    }
}

/* structures that trees must not grow through */
static int clearance(int kind)
{
    switch (kind) {
        case Village:       return 64;
        case Outpost:       return 24;
        case Mansion:       return 0;       /* the forest grows up to its walls */
        case Igloo:         return 10;
        case Shipwreck:     return 14;
        case Ruined_Portal: return 10;
        default:            return 0;
    }
}

void cb_place_trees(const TerrainGen *tg, TerrainChunk *out, CbArea *area)
{
    CbStructure near[CB_MAX_STRUCTURES];
    int near_count = -1;    /* looked up once the first tree needs it */

    const int lo = -CB_FEATURE_MARGIN, hi = 15 + CB_FEATURE_MARGIN;
    /* world-aligned 4x4 cells with one candidate each; increasing order makes
     * the placement order of any two trees the same in every chunk */
    for (int cx = (area->bx + lo) >> 2; cx <= (area->bx + hi) >> 2; cx++) {
        for (int cz = (area->bz + lo) >> 2; cz <= (area->bz + hi) >> 2; cz++) {
            Rng rng = {pos_hash(tg->seed ^ 0x7472656573656564ULL, cx, 0, cz)};
            const int x = cx * 4 + rng_int(&rng, 3) - area->bx;
            const int z = cz * 4 + rng_int(&rng, 3) - area->bz;
            const int chance = rng_int(&rng, 1000);
            const int roll = rng_int(&rng, 100);
            Tree tree;

            if (x < lo || x > hi || z < lo || z > hi) {
                continue;
            }
            const int px = ((x - 2) >> 2) + CB_LATTICE_PAD;
            const int pz = ((z - 2) >> 2) + CB_LATTICE_PAD;
            if (chance >= tree_chance(area->biome[px][pz], roll, &tree)
                && chance >= tree_chance(area->biome[px][pz + 1], roll, &tree)
                && chance >= tree_chance(area->biome[px + 1][pz], roll, &tree)
                && chance >= tree_chance(area->biome[px + 1][pz + 1], roll, &tree)) {
                continue;
            }
            const int h = cb_area_height(tg, area, x, z);
            const int biome = cb_area_biome(tg, area, x, h, z);
            if (chance >= tree_chance(biome, roll, &tree)) {
                continue;
            }
            const CbSurface s = cb_surface_for(biome);
            const int min_h = tree == MANGROVE ? CB_SEA_LEVEL - 2 : CB_SEA_LEVEL;
            const int soil = s.top == CB_GRASS || s.top == CB_PODZOL || s.top == CB_MUD
                          || s.top == CB_MYCELIUM
                          || (tree == SPRUCE && s.top == CB_SNOW_BLOCK);
            if (h < min_h || !soil) {
                continue;
            }

            if (near_count < 0) {
                near_count = cb_find_structures(tg, area->bx >> 4, area->bz >> 4, near);
            }
            int blocked = 0;
            for (int i = 0; i < near_count && !blocked; i++) {
                const int c = clearance(near[i].kind);
                blocked = c > 0 && abs(area->bx + x - near[i].x - 8) <= c
                                && abs(area->bz + z - near[i].z - 8) <= c;
            }
            if (!blocked) {
                place_tree(out, &rng, tree, x, h, z);
            }
        }
    }
}

/* ---- plants ------------------------------------------------------------- */

typedef struct {
    int grass, fern, flower, dead_bush, cactus, cane;   /* per mille */
} Flora;

static Flora flora_for(int biome)
{
    Flora f = {40, 0, 5, 0, 0, 60};

    switch (biome) {
        case plains: case sunflower_plains: case meadow:
            f.grass = 220; f.flower = 25; break;
        case flower_forest:
            f.grass = 150; f.flower = 200; break;
        case savanna: case savanna_plateau: case shattered_savanna: case shattered_savanna_plateau:
            f.grass = 300; f.flower = 3; break;
        case jungle: case jungle_hills: case jungle_edge: case modified_jungle:
        case modified_jungle_edge: case bamboo_jungle: case bamboo_jungle_hills:
            f.grass = 200; f.fern = 120; f.cane = 120; break;
        case taiga: case taiga_hills: case taiga_mountains: case snowy_taiga:
        case snowy_taiga_hills: case snowy_taiga_mountains: case giant_tree_taiga:
        case giant_tree_taiga_hills: case giant_spruce_taiga: case giant_spruce_taiga_hills:
            f.grass = 30; f.fern = 130; f.flower = 2; break;
        case swamp: case swamp_hills:
            f.grass = 80; f.cane = 200; break;
        case desert: case desert_hills: case desert_lakes:
            f = (Flora) {0, 0, 0, 12, 10, 100}; break;
        case badlands: case badlands_plateau: case eroded_badlands: case wooded_badlands_plateau:
            f = (Flora) {0, 0, 0, 15, 4, 40}; break;
        default:
            break;
    }
    return f;
}

static int water_beside(const TerrainGen *tg, CbArea *area, int x, int z)
{
    /* any lower neighbour is flooded up to sea level */
    return cb_area_height(tg, area, x - 1, z) < CB_SEA_LEVEL
        || cb_area_height(tg, area, x + 1, z) < CB_SEA_LEVEL
        || cb_area_height(tg, area, x, z - 1) < CB_SEA_LEVEL
        || cb_area_height(tg, area, x, z + 1) < CB_SEA_LEVEL;
}

void cb_place_plants(const TerrainGen *tg, TerrainChunk *out, CbArea *area)
{
    for (int x = 0; x < 16; x++) {
        for (int z = 0; z < 16; z++) {
            uint8_t *col = out->blocks + CB_COLUMN_INDEX(x, z);
            const int h = cb_area_height(tg, area, x, z);
            if (h < CB_SEA_LEVEL || h + 5 >= CB_MIN_Y + CB_HEIGHT) {
                continue;
            }
            uint8_t *above = col + (h + 1 - CB_MIN_Y);
            const uint8_t ground = col[h - CB_MIN_Y];
            /* nothing may touch a cactus; later columns check earlier ones */
            if (*above != CB_AIR
                || (x > 0 && out->blocks[CB_COLUMN_INDEX(x - 1, z) + h + 1 - CB_MIN_Y] == CB_CACTUS)
                || (z > 0 && out->blocks[CB_COLUMN_INDEX(x, z - 1) + h + 1 - CB_MIN_Y] == CB_CACTUS)) {
                continue;
            }
            const int grassy = ground == CB_GRASS || ground == CB_PODZOL;
            const int sandy = ground == CB_SAND || ground == CB_RED_SAND;
            if (!grassy && !sandy && ground != CB_DIRT) {
                continue;
            }

            const int biome = cb_area_biome(tg, area, x, h, z);
            const Flora f = flora_for(biome);
            const CbSurface s = cb_surface_for(biome);
            Rng rng = {pos_hash(tg->seed ^ 0x706C616E74736565ULL, area->bx + x, 1, area->bz + z)};
            const int roll = rng_int(&rng, 1000);

            if (h == CB_SEA_LEVEL && !s.cold && rng_int(&rng, 1000) < f.cane
                && water_beside(tg, area, x, z)) {
                for (int i = 0, n = 1 + rng_int(&rng, 3); i < n && above[i] == CB_AIR; i++) {
                    above[i] = CB_SUGAR_CANE;
                }
                continue;
            }

            if (sandy) {
                /* cacti need free sides; staying off the chunk edge lets us
                 * check them, and a checkerboard keeps cacti apart */
                if (roll < f.cactus * 2 && x > 0 && x < 15 && z > 0 && z < 15 && ((x + z) & 1) == 0) {
                    for (int i = 0, n = 1 + rng_int(&rng, 3); i < n; i++) {
                        const int y = h + 1 + i - CB_MIN_Y;
                        if (out->blocks[CB_COLUMN_INDEX(x - 1, z) + y] != CB_AIR
                            || out->blocks[CB_COLUMN_INDEX(x + 1, z) + y] != CB_AIR
                            || out->blocks[CB_COLUMN_INDEX(x, z - 1) + y] != CB_AIR
                            || out->blocks[CB_COLUMN_INDEX(x, z + 1) + y] != CB_AIR) {
                            break;
                        }
                        /* terrain of columns not yet visited is final already */
                        above[i] = CB_CACTUS;
                    }
                } else if (roll >= 100 && roll < 100 + f.dead_bush) {
                    *above = CB_DEAD_BUSH;
                }
            } else if (grassy) {
                if (roll < f.flower) {
                    *above = rng_int(&rng, 2) ? CB_POPPY : CB_DANDELION;
                } else if (roll < f.flower + f.grass) {
                    *above = CB_SHORT_GRASS;
                } else if (roll < f.flower + f.grass + f.fern) {
                    *above = CB_FERN;
                }
            }
        }
    }
}
