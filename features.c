/*
 * Ores.
 *
 * Seamlessness: ore veins cross chunk borders, so each chunk replays every
 * feature that may reach it, including those rooted outside of it. Where a
 * feature goes and what it looks like is a pure function of (seed, world
 * position), never of already generated blocks outside the chunk.
 */
#include <stdlib.h>
#include <string.h>

#include "cubiomes/finders.h"
#include "cubiomes/features/ore.h"
#include "terrain_internal.h"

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
