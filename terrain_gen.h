/*
 * Terrain generation. Pure C, no Zend dependencies and no mutable globals:
 * everything lives in a caller-owned TerrainGen.
 */
#ifndef CUBIOMES_TERRAIN_GEN_H
#define CUBIOMES_TERRAIN_GEN_H

#include <stdint.h>

#include "aquifer.h"
#include "cubiomes/carver.h"
#include "cubiomes/terrainnoise.h"

#define CB_MIN_Y       (-64)
#define CB_HEIGHT      384
#define CB_MIN_SUBY    (-4)
#define CB_SUBCHUNKS   24
#define CB_SEA_LEVEL   62      /* highest water block */
#define CB_BIOME_QY    (CB_HEIGHT / 4)
#define CB_BIOME_XZ    6                 /* quart cells -1..4 per horizontal axis */
#define CB_BIOME_NY    (CB_BIOME_QY + 2) /* quart cells -17..80 vertically */

/* Order matters: must match CB_BLOCK_KEYS in php_cubiomes.c */
typedef enum {
    CB_AIR, CB_STONE, CB_DEEPSLATE, CB_BEDROCK, CB_WATER, CB_GRASS, CB_DIRT,
    CB_SAND, CB_GRAVEL, CB_SNOW,
    /* optional from here on */
    CB_SNOW_BLOCK, CB_ICE, CB_PACKED_ICE, CB_LAVA, CB_SANDSTONE, CB_RED_SAND,
    CB_TERRACOTTA, CB_ORANGE_TERRACOTTA, CB_MYCELIUM, CB_PODZOL, CB_MUD,
    CB_CALCITE, CB_GRANITE, CB_DIORITE, CB_ANDESITE, CB_TUFF, CB_CLAY, CB_INFESTED_STONE,
    /* ores: every stone variant is directly followed by its deepslate one */
    CB_COAL_ORE, CB_DEEPSLATE_COAL_ORE, CB_IRON_ORE, CB_DEEPSLATE_IRON_ORE,
    CB_GOLD_ORE, CB_DEEPSLATE_GOLD_ORE, CB_DIAMOND_ORE, CB_DEEPSLATE_DIAMOND_ORE,
    CB_REDSTONE_ORE, CB_DEEPSLATE_REDSTONE_ORE, CB_LAPIS_ORE, CB_DEEPSLATE_LAPIS_ORE,
    CB_COPPER_ORE, CB_DEEPSLATE_COPPER_ORE, CB_EMERALD_ORE, CB_DEEPSLATE_EMERALD_ORE,
    /* trees: every log is directly followed by its leaves */
    CB_OAK_LOG, CB_OAK_LEAVES, CB_BIRCH_LOG, CB_BIRCH_LEAVES,
    CB_SPRUCE_LOG, CB_SPRUCE_LEAVES, CB_JUNGLE_LOG, CB_JUNGLE_LEAVES,
    CB_ACACIA_LOG, CB_ACACIA_LEAVES, CB_DARK_OAK_LOG, CB_DARK_OAK_LEAVES,
    CB_CHERRY_LOG, CB_CHERRY_LEAVES, CB_MANGROVE_LOG, CB_MANGROVE_LEAVES,
    /* plants */
    CB_SHORT_GRASS, CB_FERN, CB_POPPY, CB_DANDELION, CB_SUGAR_CANE, CB_CACTUS,
    CB_DEAD_BUSH,
    /* Nether and End */
    CB_NETHERRACK, CB_SOUL_SAND, CB_SOUL_SOIL, CB_BASALT, CB_BLACKSTONE,
    CB_CRIMSON_NYLIUM, CB_WARPED_NYLIUM, CB_MAGMA,
    CB_NETHER_QUARTZ_ORE, CB_NETHER_GOLD_ORE, CB_ANCIENT_DEBRIS, CB_END_STONE,
    CB_BLOCK_COUNT
} CbBlock;

#define CB_REQUIRED_BLOCKS CB_SNOW_BLOCK

/* Extension-only generator flag; kept outside cubiomes' LARGE_BIOMES / FORCE_OCEAN_VARIANTS bits. */
#define CB_FLAG_NO_TREES 0x100

#define CB_COLUMN_INDEX(x, z) ((((x) << 4) | (z)) * CB_HEIGHT)

typedef struct {
    TerrainNoise tn;        /* embeds Generator g; self-referential: never memcpy */
    uint64_t seed;
    int dim;
    int flags;
    int min_y, height, min_suby, subchunks;
    CaveCarverConfig cave_cfg, extra_cave_cfg, nether_cave_cfg;
    CaveCarverConfig ocean_cave_cfg, underwater_cave_cfg;
    CanyonCarverConfig canyon_cfg, underwater_canyon_cfg;
    int has_cave, has_extra_cave, has_nether_cave, has_canyon;
    int has_ocean_cave, has_underwater_cave, has_underwater_canyon;
    CbAquiferParams aquifer;
} TerrainGen;

/* Per-chunk scratch and output buffers. */
typedef struct {
    uint8_t blocks[16 * 16 * CB_HEIGHT];                 /* CbBlock, [CB_COLUMN_INDEX + y - min_y] */
    int16_t biomes[CB_BIOME_XZ][CB_BIOME_XZ][CB_BIOME_NY]; /* Java biome id, [qi+1][qk+1][qy-min_qy+1] */
    uint64_t biome_sha;
    int bx, bz;                                          /* world block origin of the chunk */
    int min_y, height, min_suby, subchunks;
} TerrainChunk;

void terrain_init(TerrainGen *tg, uint64_t seed, int mc, int dim, int flags);
void terrain_generate(const TerrainGen *tg, TerrainChunk *out, int chunk_x, int chunk_z);
int terrain_surface_height(const TerrainGen *tg, int x, int z);
int terrain_java_biome(const TerrainGen *tg, int x, int y, int z);
void terrain_get_spawn(const TerrainGen *tg, int *x, int *y, int *z);

#endif
