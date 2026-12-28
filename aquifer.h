/*
 * Vanilla 1.18+ NoiseBasedAquifer port for ext-cubiomes.
 *
 * Pure C, no Zend dependencies and no mutable globals. Shared noise parameters
 * live in CbAquiferParams inside TerrainGen; per-chunk Voronoi cell caches live
 * in a stack-allocated CbAquifer.
 */
#ifndef CUBIOMES_AQUIFER_H
#define CUBIOMES_AQUIFER_H

#include <stdint.h>

#include "cubiomes/noise.h"
#include "cubiomes/terrainnoise.h"

#define CB_AQ_GRID_XZ  3
#define CB_AQ_MIN_GY   (-7)
#define CB_AQ_MAX_GY   27
#define CB_AQ_GRID_Y   35
#define CB_AQ_CELLS    (CB_AQ_GRID_XZ * CB_AQ_GRID_Y * CB_AQ_GRID_XZ)

typedef struct {
    DoublePerlinNoise barrier;
    DoublePerlinNoise floodedness;
    DoublePerlinNoise spread;
    DoublePerlinNoise lava;
    PerlinNoise oct[8];
    Xoroshiro positional;
} CbAquiferParams;

typedef struct {
    int32_t cx, cy, cz;
    int32_t fluid_level;
    uint8_t fluid_type;
    uint8_t pos_valid;
    uint8_t fluid_valid;
} CbAquiferCell;

typedef struct {
    const CbAquiferParams *params;
    const TerrainNoise *tn;
    int min_gx, min_gy, min_gz;
    int skip_above_y;
    CbAquiferCell cells[CB_AQ_CELLS];
} CbAquifer;

void cb_aquifer_init(CbAquiferParams *params, uint64_t seed);
void cb_aquifer_begin_chunk(CbAquifer *aq, const CbAquiferParams *params,
                            const TerrainNoise *tn, int chunk_x, int chunk_z);
uint8_t cb_aquifer_compute(CbAquifer *aq, int x, int y, int z, double density);

#endif
