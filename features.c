/*
 * Ores, trees and plants.
 *
 * Seamlessness: ore veins and tree canopies cross chunk borders, so each chunk
 * replays every feature that may reach it, including those rooted outside of
 * it. Where a feature goes and what it looks like is a pure function of
 * (seed, world position), never of already generated blocks outside the chunk.
 */
#include <stdlib.h>
#include <string.h>

#include "cubiomes/finders.h"
#include "cubiomes/features/ore.h"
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

typedef struct {
    int ore_type;
    uint8_t block;
    uint8_t is_ore;         /* 1 -> stone/deepslate variant by y < 0 */
    uint8_t filter;         /* 0=any, 1=mountain, 2=badlands, 3=lush, 4=dripstone */
} CbOreEntry;

enum {
    CB_ORE_ANY = 0,
    CB_ORE_MOUNTAIN,
    CB_ORE_BADLANDS,
    CB_ORE_LUSH,
    CB_ORE_DRIPSTONE,
};

static const CbOreEntry CB_OVERWORLD_ORES[] = {
    /* underground rock blobs first so ores can replace them */
    {DirtOre,           CB_DIRT,        0, CB_ORE_ANY},
    {GravelOre,         CB_GRAVEL,      0, CB_ORE_ANY},
    {GraniteOre,        CB_GRANITE,     0, CB_ORE_ANY},
    {UpperGraniteOre,   CB_GRANITE,     0, CB_ORE_ANY},
    {LowerGraniteOre,   CB_GRANITE,     0, CB_ORE_ANY},
    {DioriteOre,        CB_DIORITE,     0, CB_ORE_ANY},
    {UpperDioriteOre,   CB_DIORITE,     0, CB_ORE_ANY},
    {LowerDioriteOre,   CB_DIORITE,     0, CB_ORE_ANY},
    {AndesiteOre,       CB_ANDESITE,    0, CB_ORE_ANY},
    {UpperAndesiteOre,  CB_ANDESITE,    0, CB_ORE_ANY},
    {LowerAndesiteOre,  CB_ANDESITE,    0, CB_ORE_ANY},
    {TuffOre,           CB_TUFF,        0, CB_ORE_ANY},
    {DeepslateOre,      CB_DEEPSLATE,   0, CB_ORE_ANY},
    {ClayOre,           CB_CLAY,        0, CB_ORE_LUSH},
    /* ores */
    {CoalOre,           CB_COAL_ORE,    1, CB_ORE_ANY},
    {UpperCoalOre,      CB_COAL_ORE,    1, CB_ORE_ANY},
    {LowerCoalOre,      CB_COAL_ORE,    1, CB_ORE_ANY},
    {IronOre,           CB_IRON_ORE,    1, CB_ORE_ANY},
    {UpperIronOre,      CB_IRON_ORE,    1, CB_ORE_ANY},
    {MiddleIronOre,     CB_IRON_ORE,    1, CB_ORE_ANY},
    {SmallIronOre,      CB_IRON_ORE,    1, CB_ORE_ANY},
    {GoldOre,           CB_GOLD_ORE,    1, CB_ORE_ANY},
    {LowerGoldOre,      CB_GOLD_ORE,    1, CB_ORE_ANY},
    {ExtraGoldOre,      CB_GOLD_ORE,    1, CB_ORE_BADLANDS},
    {RedstoneOre,       CB_REDSTONE_ORE,1, CB_ORE_ANY},
    {LowerRedstoneOre,  CB_REDSTONE_ORE,1, CB_ORE_ANY},
    {DiamondOre,        CB_DIAMOND_ORE, 1, CB_ORE_ANY},
    {MediumDiamondOre,  CB_DIAMOND_ORE, 1, CB_ORE_ANY},
    {LargeDiamondOre,   CB_DIAMOND_ORE, 1, CB_ORE_ANY},
    {BuriedDiamondOre,  CB_DIAMOND_ORE, 1, CB_ORE_ANY},
    {LapisOre,          CB_LAPIS_ORE,   1, CB_ORE_ANY},
    {BuriedLapisOre,    CB_LAPIS_ORE,   1, CB_ORE_ANY},
    {CopperOre,         CB_COPPER_ORE,  1, CB_ORE_ANY},
    {LargeCopperOre,    CB_COPPER_ORE,  1, CB_ORE_DRIPSTONE},
    {EmeraldOre,        CB_EMERALD_ORE, 1, CB_ORE_MOUNTAIN},
    {InfestedOre,       CB_INFESTED_STONE, 0, CB_ORE_MOUNTAIN},
};

static inline int is_base_stone(uint8_t b)
{
    return b == CB_STONE || b == CB_DEEPSLATE
        || b == CB_GRANITE || b == CB_DIORITE
        || b == CB_ANDESITE || b == CB_TUFF;
}

static inline int is_exposed_fluid_or_air(uint8_t b)
{
    return b == CB_AIR || b == CB_WATER || b == CB_LAVA;
}

static int is_air_exposed(const TerrainGen *tg, const TerrainChunk *out, int x, int y, int z)
{
    const int idx = CB_COLUMN_INDEX(x, z) + y - tg->min_y;
    if (y > tg->min_y && is_exposed_fluid_or_air(out->blocks[idx - 1])) return 1;
    if (y + 1 < tg->min_y + tg->height && is_exposed_fluid_or_air(out->blocks[idx + 1])) return 1;
    if (x > 0 && is_exposed_fluid_or_air(out->blocks[idx - 16 * CB_HEIGHT])) return 1;
    if (x < 15 && is_exposed_fluid_or_air(out->blocks[idx + 16 * CB_HEIGHT])) return 1;
    if (z > 0 && is_exposed_fluid_or_air(out->blocks[idx - CB_HEIGHT])) return 1;
    if (z < 15 && is_exposed_fluid_or_air(out->blocks[idx + CB_HEIGHT])) return 1;
    return 0;
}

static int is_mountain_biome(int biome)
{
    switch (biome) {
        case meadow: case grove: case snowy_slopes: case jagged_peaks:
        case frozen_peaks: case stony_peaks: case cherry_grove: case mountains:
        case mountain_edge: case wooded_mountains: case gravelly_mountains:
        case modified_gravelly_mountains:
            return 1;
        default:
            return 0;
    }
}

static int is_badlands_biome(int biome)
{
    return biome == badlands || biome == eroded_badlands
        || biome == wooded_badlands_plateau || biome == badlands_plateau
        || biome == modified_wooded_badlands_plateau || biome == modified_badlands_plateau;
}

#define CB_ORE_PI 3.14159265358979323846
#define CB_AY_PAD 8
#define CB_AY_DIM 20

static float approx_height_at(const TerrainGen *tg, int qx0, int qz0,
                              uint8_t has_ay[CB_AY_DIM][CB_AY_DIM],
                              float ay[CB_AY_DIM][CB_AY_DIM], int qx, int qz)
{
    const int ix = qx - qx0 + CB_AY_PAD;
    const int iz = qz - qz0 + CB_AY_PAD;
    const SurfaceNoise *sn = tg->tn.g.mc < MC_1_18 ? &tg->tn.sn : NULL;
    if (ix >= 0 && ix < CB_AY_DIM && iz >= 0 && iz < CB_AY_DIM) {
        if (!has_ay[ix][iz]) {
            mapApproxHeight(&ay[ix][iz], NULL, &tg->tn.g, sn, qx, qz, 1, 1);
            has_ay[ix][iz] = 1;
        }
        return ay[ix][iz];
    }
    float y;
    mapApproxHeight(&y, NULL, &tg->tn.g, sn, qx, qz, 1, 1);
    return y;
}

static void place_ore_chunk(const TerrainGen *tg, TerrainChunk *out,
                            const CbOreEntry *entry, const OreConfig *oconf,
                            int qx0, int qz0, int bx, int bz,
                            uint8_t has_ay[CB_AY_DIM][CB_AY_DIM],
                            float ay[CB_AY_DIM][CB_AY_DIM],
                            int cx, int cz, Pos3List *pos3s)
{
    const int mc = tg->tn.g.mc;
    const int ore_type = entry->ore_type;
    const uint64_t pop_seed = getPopulationSeed(mc, tg->seed, cx << 4, cz << 4);
    RandomSource rnd = {.type = mc <= MC_1_17 ? JAVA_RANDOM : XOROSHIRO_J};
    absSetSeed(&rnd, pop_seed + oconf->index + 10000 * oconf->step);

    int repeat_count;
    if (ore_type == LargeDiamondOre || ore_type == UpperAndesiteOre
        || ore_type == UpperDioriteOre || ore_type == UpperGraniteOre) {
        repeat_count = absNextFloat(&rnd) < 1.0F / oconf->repeatCount;
    } else if (ore_type == LowerGoldOre) {
        repeat_count = absNextIntBetween(&rnd, 0, 1);
    } else {
        repeat_count = oconf->repeatCount;
    }

    for (int i = 0; i < repeat_count; i++) {
        const Pos3 base_pos = generateBaseOrePosition(mc, oconf, cx, cz, &rnd);
        if (entry->filter != CB_ORE_ANY || mc >= MC_26_4) {
            const int biome = terrain_java_biome(tg, base_pos.x, base_pos.y, base_pos.z);
            if (!isViableOreBiome(mc, ore_type, biome)) {
                continue;
            }
            if (mc >= MC_26_4) {
                OreConfig local;
                if (!getOreConfig(ore_type, mc, biome, &local)
                    || local.index != oconf->index || local.step != oconf->step) {
                    continue;
                }
            }
        }

        if (mc >= MC_26_4 && oconf->dim == DIM_OVERWORLD
            && oconf->oreBlock != GRAVEL && oconf->oreBlock != ANDESITE
            && oconf->oreBlock != DIORITE) {
            OreConfig normal;
            if (getOreConfig(ore_type, mc, plains, &normal)
                && oconf->index != normal.index) {
                absNextFloat(&rnd);
                absNextInt(&rnd, 3);
                absNextInt(&rnd, 3);
                absSkipN(&rnd, 40);
            }
        }

        const float angle = absNextFloat(&rnd) * (float) CB_ORE_PI;
        const float size = (float) oconf->size / 8.0F;
        const int amortized_size = (int) ceil(((float) oconf->size / 16.0F * 2.0F + 1.0F) / 2.0F);
        const double ox_pos = (double) base_pos.x + sin(angle) * (double) size;
        const double ox_neg = (double) base_pos.x - sin(angle) * (double) size;
        const double oz_pos = (double) base_pos.z + cos(angle) * (double) size;
        const double oz_neg = (double) base_pos.z - cos(angle) * (double) size;
        const double oy_pos = base_pos.y + absNextInt(&rnd, 3) - 2;
        const double oy_neg = base_pos.y + absNextInt(&rnd, 3) - 2;
        const int start_x = base_pos.x - (int) ceil(size) - amortized_size;
        const int start_y = base_pos.y - 2 - amortized_size;
        const int start_z = base_pos.z - (int) ceil(size) - amortized_size;
        const int ore_size = 2 * ((int) ceil(size) + amortized_size);
        const int radius = 2 * (2 + amortized_size);
        const int end_x = start_x + ore_size - (mc >= MC_26_4);
        const int end_z = start_z + ore_size - (mc >= MC_26_4);

        int below_surface = 0;
        for (int qx = start_x >> 2; qx <= end_x >> 2 && !below_surface; qx++) {
            for (int qz = start_z >> 2; qz <= end_z >> 2; qz++) {
                const float y = approx_height_at(tg, qx0, qz0, has_ay, ay, qx, qz);
                if (start_y <= (int) floor(y)) {
                    below_surface = 1;
                    break;
                }
            }
        }
        if (!below_surface) {
            continue;
        }

        pos3s->size = 0;
        generateVeinPart(mc, oconf, &rnd, ox_pos, ox_neg, oz_pos, oz_neg,
                         oy_pos, oy_neg, start_x, start_y, start_z,
                         ore_size, radius, pos3s);

        for (int j = 0; j < pos3s->size; j++) {
            const Pos3 p = pos3s->pos3s[j];
            const int lx = p.x - bx;
            const int lz = p.z - bz;
            if (lx < 0 || lx > 15 || lz < 0 || lz > 15
                || p.y < tg->min_y || p.y >= tg->min_y + tg->height) {
                continue;
            }
            uint8_t *b = &out->blocks[CB_COLUMN_INDEX(lx, lz) + p.y - tg->min_y];
            if (!is_base_stone(*b)) {
                continue;
            }
            if (oconf->discardChanceOnAirExposure > 0.0f
                && is_air_exposed(tg, out, lx, p.y, lz)) {
                if (oconf->discardChanceOnAirExposure >= 1.0f) {
                    continue;
                }
                const double r = (double) (pos_hash(tg->seed ^ (uint64_t) ore_type,
                                                    p.x, p.y, p.z) >> 11)
                               / 9007199254740992.0;
                if (r < (double) oconf->discardChanceOnAirExposure) {
                    continue;
                }
            }
            *b = entry->is_ore ? (uint8_t) (entry->block + (p.y < 0)) : entry->block;
        }
    }
}

static const CbOreEntry CB_NETHER_ORES[] = {
    {SoulSandOre,     CB_SOUL_SAND,        0, CB_ORE_ANY},
    {NetherGravelOre, CB_GRAVEL,           0, CB_ORE_ANY},
    {BlackstoneOre,   CB_BLACKSTONE,       0, CB_ORE_ANY},
    {MagmaOre,        CB_MAGMA,            0, CB_ORE_ANY},
    {NetherQuartzOre, CB_NETHER_QUARTZ_ORE,0, CB_ORE_ANY},
    {DeltasQuartzOre, CB_NETHER_QUARTZ_ORE,0, CB_ORE_ANY},
    {NetherGoldOre,   CB_NETHER_GOLD_ORE,  0, CB_ORE_ANY},
    {DeltasGoldOre,   CB_NETHER_GOLD_ORE,  0, CB_ORE_ANY},
    {LargeDebrisOre,  CB_ANCIENT_DEBRIS,   0, CB_ORE_ANY},
    {SmallDebrisOre,  CB_ANCIENT_DEBRIS,   0, CB_ORE_ANY},
};

void cb_place_nether_ores(const TerrainGen *tg, TerrainChunk *out)
{
    const int bx = out->bx, bz = out->bz;
    const int cx = bx >> 4, cz = bz >> 4;
    const int mc = tg->tn.g.mc;

    for (size_t n = 0; n < sizeof(CB_NETHER_ORES) / sizeof(*CB_NETHER_ORES); n++) {
        const CbOreEntry *entry = &CB_NETHER_ORES[n];
        const int center_biome = terrain_java_biome(tg, bx + 8, 64, bz + 8);
        OreConfig oconf;
        if (!getOreConfig(entry->ore_type, mc, center_biome, &oconf)) {
            continue;
        }
        for (int dx = -1; dx <= 1; dx++) {
            for (int dz = -1; dz <= 1; dz++) {
                Pos3List pos3s = generateOres(&tg->tn.g, NULL, &oconf, cx + dx, cz + dz);
                for (int i = 0; i < pos3s.size; i++) {
                    const Pos3 p = pos3s.pos3s[i];
                    const int lx = p.x - bx;
                    const int lz = p.z - bz;
                    if (lx < 0 || lx > 15 || lz < 0 || lz > 15 || p.y < 1 || p.y > 122) {
                        continue;
                    }
                    uint8_t *b = &out->blocks[CB_COLUMN_INDEX(lx, lz) + p.y];
                    if (*b != CB_NETHERRACK && *b != CB_BLACKSTONE && *b != CB_BASALT) {
                        continue;
                    }
                    *b = entry->block;
                }
                freePos3List(&pos3s);
            }
        }
    }
}

void cb_place_ores(const TerrainGen *tg, TerrainChunk *out, const CbArea *area)
{
    const int bx = area->bx, bz = area->bz;
    const int cx = bx >> 4, cz = bz >> 4;
    const int qx0 = bx >> 2, qz0 = bz >> 2;
    int has_filter[5] = {1, 0, 0, 0, 0};

    for (int i = 0; i < CB_LATTICE; i++) {
        for (int k = 0; k < CB_LATTICE; k++) {
            const int b = area->biome[i][k];
            if (is_mountain_biome(b)) has_filter[CB_ORE_MOUNTAIN] = 1;
            if (is_badlands_biome(b)) has_filter[CB_ORE_BADLANDS] = 1;
        }
    }
        const int ny = tg->height / 4 + 2;
        for (int ix = 0; ix < CB_BIOME_XZ; ix++) {
            for (int iz = 0; iz < CB_BIOME_XZ; iz++) {
                for (int iy = 0; iy < ny; iy++) {
                const int b = out->biomes[ix][iz][iy];
                if (b == lush_caves) has_filter[CB_ORE_LUSH] = 1;
                if (b == dripstone_caves || (tg->tn.g.mc <= MC_1_19_2 && b == deep_dark)) {
                    has_filter[CB_ORE_DRIPSTONE] = 1;
                }
                if (is_mountain_biome(b)) has_filter[CB_ORE_MOUNTAIN] = 1;
                if (is_badlands_biome(b)) has_filter[CB_ORE_BADLANDS] = 1;
            }
        }
    }

    uint8_t has_ay[CB_AY_DIM][CB_AY_DIM];
    float ay[CB_AY_DIM][CB_AY_DIM];
    memset(has_ay, 0, sizeof(has_ay));

    Pos3List pos3s;
    createPos3List(&pos3s, 512);

    for (size_t n = 0; n < sizeof(CB_OVERWORLD_ORES) / sizeof(*CB_OVERWORLD_ORES); n++) {
        const CbOreEntry *entry = &CB_OVERWORLD_ORES[n];
        if (!has_filter[entry->filter]) {
            continue;
        }
        OreConfig oconf;
        if (!getOreConfig(entry->ore_type, tg->tn.g.mc, -1, &oconf)) {
            continue;
        }
        for (int dx = -1; dx <= 1; dx++) {
            for (int dz = -1; dz <= 1; dz++) {
                place_ore_chunk(tg, out, entry, &oconf, qx0, qz0, bx, bz,
                                has_ay, ay, cx + dx, cz + dz, &pos3s);
            }
        }
    }
    freePos3List(&pos3s);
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
    if (x < 0 || x > 15 || z < 0 || z > 15 || y < out->min_y || y >= out->min_y + out->height) {
        return;
    }
    uint8_t *b = &out->blocks[CB_COLUMN_INDEX(x, z) + y - out->min_y];
    if (*b == CB_AIR || *b == CB_SNOW) {
        *b = kind;
    }
}

static void trunk(TerrainChunk *out, int x, int y, int z, uint8_t kind)
{
    if (x < 0 || x > 15 || z < 0 || z > 15 || y < out->min_y || y >= out->min_y + out->height) {
        return;
    }
    uint8_t *b = &out->blocks[CB_COLUMN_INDEX(x, z) + y - out->min_y];
    if (*b == CB_AIR || *b == CB_SNOW || *b == CB_WATER || is_leaves(*b) || is_plant(*b)) {
        *b = kind;
    }
}

/* the soil under a trunk */
static void roots(TerrainChunk *out, int x, int y, int z)
{
    if (x >= 0 && x <= 15 && z >= 0 && z <= 15 && y >= out->min_y && y < out->min_y + out->height) {
        uint8_t *b = &out->blocks[CB_COLUMN_INDEX(x, z) + y - out->min_y];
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
    const int top_room = out->min_y + out->height - 2;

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
            if (h < CB_SEA_LEVEL || h + 5 >= out->min_y + out->height) {
                continue;
            }
            uint8_t *above = col + (h + 1 - out->min_y);
            const uint8_t ground = col[h - out->min_y];
            /* nothing may touch a cactus; later columns check earlier ones */
            if (*above != CB_AIR
                || (x > 0 && out->blocks[CB_COLUMN_INDEX(x - 1, z) + h + 1 - out->min_y] == CB_CACTUS)
                || (z > 0 && out->blocks[CB_COLUMN_INDEX(x, z - 1) + h + 1 - out->min_y] == CB_CACTUS)) {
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
                        const int y = h + 1 + i - out->min_y;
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
