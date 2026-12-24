/*
 * Shared by terrain_gen.c and features.c. Pure C, no Zend dependencies.
 */
#ifndef CUBIOMES_TERRAIN_INTERNAL_H
#define CUBIOMES_TERRAIN_INTERNAL_H

#include <math.h>

#include "terrain_gen.h"

#define CB_BEDROCK_TOP (-60)

/* features rooted this many blocks outside a chunk may still reach into it */
#define CB_FEATURE_MARGIN 7

/* quart lattice around a chunk: cells -2..5 are needed to cover the margin,
 * plus one more point for interpolation */
#define CB_LATTICE_PAD 2
#define CB_LATTICE     9

typedef struct {
    double c, e, w, base;
} Climate;

typedef struct {
    int bx, bz;                             /* block origin of the chunk */
    Climate q[CB_LATTICE][CB_LATTICE];
    int biome[CB_LATTICE][CB_LATTICE];      /* surface biome per quart cell */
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

/* (x, z) are relative to the lattice origin of the array q */
static inline Climate cb_climate_lerp(const Climate *q, int stride, int x, int z)
{
    const int ix = x >> 2, iz = z >> 2;
    const double fx = (x & 3) / 4.0, fz = (z & 3) / 4.0;
    Climate r;
#define BILERP(f) lerpd(fx, lerpd(fz, q[ix * stride + iz].f, q[ix * stride + iz + 1].f), \
                            lerpd(fz, q[(ix + 1) * stride + iz].f, q[(ix + 1) * stride + iz + 1].f))
    r.c = BILERP(c);
    r.e = BILERP(e);
    r.w = BILERP(w);
    r.base = BILERP(base);
#undef BILERP
    return r;
}

double cb_column_height(const TerrainGen *tg, const Climate *cl, int x, int z);
CbSurface cb_surface_for(int biome);
int cb_is_carved(const TerrainGen *tg, int x, int y, int z, int height, int near_water);

/* The cb_area_* functions take chunk-relative block coordinates within
 * [-CB_FEATURE_MARGIN, 15 + CB_FEATURE_MARGIN]. */
static inline int cb_area_height(const TerrainGen *tg, const CbArea *a, int x, int z)
{
    const Climate cl = cb_climate_lerp(&a->q[0][0], CB_LATTICE,
                                       x + CB_LATTICE_PAD * 4, z + CB_LATTICE_PAD * 4);
    return (int) floor(cb_column_height(tg, &cl, a->bx + x, a->bz + z));
}

static inline int cb_area_biome(const CbArea *a, int x, int z)
{
    return a->biome[(x >> 2) + CB_LATTICE_PAD][(z >> 2) + CB_LATTICE_PAD];
}

static inline int cb_area_near_water(const CbArea *a, int x, int z, int height)
{
    const int i = (x >> 2) + CB_LATTICE_PAD, k = (z >> 2) + CB_LATTICE_PAD;
    return height < 68
        || fmin(fmin(a->q[i][k].base, a->q[i + 1][k].base),
                fmin(a->q[i][k + 1].base, a->q[i + 1][k + 1].base)) < 68.0;
}

void cb_place_ores(const TerrainGen *tg, TerrainChunk *out, const CbArea *area);
void cb_place_trees(const TerrainGen *tg, TerrainChunk *out, const CbArea *area);
void cb_place_plants(const TerrainGen *tg, TerrainChunk *out, const CbArea *area);

#endif
