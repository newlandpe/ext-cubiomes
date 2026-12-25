/*
 * Shared by terrain_gen.c and features.c. Pure C, no Zend dependencies.
 */
#ifndef CUBIOMES_TERRAIN_INTERNAL_H
#define CUBIOMES_TERRAIN_INTERNAL_H

#include "terrain_gen.h"

#define CB_BEDROCK_TOP (-60)

/* features rooted this many blocks outside a chunk may still reach into it */
#define CB_FEATURE_MARGIN 7

/* quart lattice around a chunk: cells -3..6 cover the margin, Voronoi -2 offset and interpolation */
#define CB_LATTICE_PAD 3
#define CB_LATTICE     10

#define CB_CELL_W      4
#define CB_CELL_H      8
/* cellY = 0..40 covers Y = -64..256. Above Y = 256, slideOverworld forces
 * finalDensity < 0, so Y = 256..319 is always air in 1.18+ Overworld. */
#define CB_NOISE_YMAX  40
#define CB_NOISE_NY    (CB_NOISE_YMAX + 1)
#define CB_AREA_SPAN   (16 + 2 * CB_FEATURE_MARGIN)

typedef struct {
    int bx, bz;                             /* block origin of the chunk */
    int qx0, qz0;                           /* cell origin (bx >> 2, bz >> 2) */
    int biome[CB_LATTICE][CB_LATTICE];      /* surface biome per quart cell */
    uint8_t has_col[CB_LATTICE][CB_LATTICE];
    double noise_col[CB_LATTICE][CB_LATTICE][CB_NOISE_NY];
    uint8_t has_h[CB_AREA_SPAN][CB_AREA_SPAN];
    int16_t height[CB_AREA_SPAN][CB_AREA_SPAN];
} CbArea;

typedef struct {
    uint8_t top, filler, under_water;
    uint8_t depth;          /* number of filler blocks below the top one */
    uint8_t cold;           /* snow cover and surface ice */
} CbSurface;

static inline double lerpd(double t, double a, double b)
{
    return a + t * (b - a);
}

static inline uint64_t cb_mix(uint64_t h)
{
    h = (h ^ (h >> 30)) * 0xBF58476D1CE4E5B9ULL;
    h = (h ^ (h >> 27)) * 0x94D049BB133111EBULL;
    return h ^ (h >> 31);
}

/* splitmix64 finalizer: positional randomness without any state */
static inline uint64_t pos_hash(uint64_t seed, int x, int y, int z)
{
    uint64_t h = seed;
    h ^= (uint64_t) (int64_t) x * 0x9E3779B97F4A7C15ULL;
    h ^= (uint64_t) (int64_t) y * 0xC2B2AE3D27D4EB4FULL;
    h ^= (uint64_t) (int64_t) z * 0x165667B19E3779F9ULL;
    return cb_mix(h);
}

CbSurface cb_surface_for(int biome);

/* The cb_area_* functions take chunk-relative block coordinates within
 * [-CB_FEATURE_MARGIN, 15 + CB_FEATURE_MARGIN]. */
int cb_area_height(const TerrainGen *tg, CbArea *a, int x, int z);

static inline int cb_area_biome(const TerrainGen *tg, const CbArea *a, int x, int y, int z)
{
    const int px = ((x - 2) >> 2) + CB_LATTICE_PAD;
    const int pz = ((z - 2) >> 2) + CB_LATTICE_PAD;
    const int b00 = a->biome[px][pz];
    if (b00 == a->biome[px][pz + 1]
        && b00 == a->biome[px + 1][pz]
        && b00 == a->biome[px + 1][pz + 1]) {
        return b00;
    }
    int x4, y4, z4;
    voronoiAccess3D(tg->tn.g.sha, a->bx + x, y, a->bz + z, &x4, &y4, &z4);
    return a->biome[x4 - a->qx0 + CB_LATTICE_PAD][z4 - a->qz0 + CB_LATTICE_PAD];
}

void cb_place_ores(const TerrainGen *tg, TerrainChunk *out, const CbArea *area);
void cb_place_nether_ores(const TerrainGen *tg, TerrainChunk *out);
void cb_place_trees(const TerrainGen *tg, TerrainChunk *out, CbArea *area);
void cb_place_plants(const TerrainGen *tg, TerrainChunk *out, CbArea *area);

#endif
