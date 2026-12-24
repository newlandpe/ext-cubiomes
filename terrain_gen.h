/*
 * Terrain generation. Pure C, no Zend dependencies and no mutable globals:
 * everything lives in a caller-owned TerrainGen.
 */
#ifndef CUBIOMES_TERRAIN_GEN_H
#define CUBIOMES_TERRAIN_GEN_H

#include <stdint.h>

#include "generator.h"

#define CB_MIN_Y       (-64)
#define CB_HEIGHT      384
#define CB_MIN_SUBY    (-4)
#define CB_SUBCHUNKS   24
#define CB_SEA_LEVEL   62      /* highest water block */
#define CB_BIOME_QY    (CB_HEIGHT / 4)

/* Order matters: must match CB_BLOCK_KEYS in php_cubiomes.c */
typedef enum {
    CB_AIR, CB_STONE, CB_DEEPSLATE, CB_BEDROCK, CB_WATER, CB_GRASS, CB_DIRT,
    CB_SAND, CB_GRAVEL, CB_SNOW,
    /* optional from here on */
    CB_SNOW_BLOCK, CB_ICE, CB_PACKED_ICE, CB_LAVA, CB_SANDSTONE, CB_RED_SAND,
    CB_TERRACOTTA, CB_ORANGE_TERRACOTTA, CB_MYCELIUM, CB_PODZOL, CB_MUD,
    CB_CALCITE,
    CB_BLOCK_COUNT
} CbBlock;

#define CB_REQUIRED_BLOCKS CB_SNOW_BLOCK

#define CB_COLUMN_INDEX(x, z) ((((x) << 4) | (z)) * CB_HEIGHT)

typedef struct {
    Generator gen;          /* self-referential: never memcpy this struct */
    uint64_t seed;

    OctaveNoise hill, ridge, cheese, spag_a, spag_b;
    PerlinNoise hill_oct[4], ridge_oct[3], cheese_oct[2], spag_a_oct[2], spag_b_oct[2];
} TerrainGen;

/* Per-chunk scratch and output buffers. */
typedef struct {
    uint8_t blocks[16 * 16 * CB_HEIGHT];   /* CbBlock, [CB_COLUMN_INDEX + y - CB_MIN_Y] */
    int16_t biomes[4][4][CB_BIOME_QY];     /* Java biome id, [qx][qz][qy] */
} TerrainChunk;

void terrain_init(TerrainGen *tg, uint64_t seed, int mc);
void terrain_generate(const TerrainGen *tg, TerrainChunk *out, int chunk_x, int chunk_z);
int terrain_surface_height(const TerrainGen *tg, int x, int z);
int terrain_java_biome(const TerrainGen *tg, int x, int y, int z);

#endif
