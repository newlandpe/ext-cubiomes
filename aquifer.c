/*
 * Vanilla 1.18+ NoiseBasedAquifer port for Overworld terrain and carvers.
 */
#include <limits.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "aquifer.h"
#include "terrain_gen.h"

#define AQ_X_SPACING    16
#define AQ_Y_SPACING    12
#define AQ_Z_SPACING    16
#define AQ_X_RANGE      10
#define AQ_Y_RANGE      9
#define AQ_Z_RANGE      10
#define AQ_SEA_LEVEL    63       /* vanilla exclusive: water occupies y <= 62 */
#define AQ_LAVA_LEVEL   (-54)    /* vanilla exclusive: lava occupies y <= -55 */
#define AQ_EMPTY_LEVEL  (-4096)  /* safe WAY_BELOW_MIN_Y without int overflow */

typedef struct {
    int32_t level;
    uint8_t type;
} CbFluidStatus;

static inline double aq_clamp(double v, double lo, double hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

static inline double aq_clamped_map(double v, double in_lo, double in_hi,
                                    double out_lo, double out_hi)
{
    const double t = aq_clamp((v - in_lo) / (in_hi - in_lo), 0.0, 1.0);
    return out_lo + t * (out_hi - out_lo);
}

static inline int aq_quantize(double v, int factor)
{
    return (int) floor(v / (double) factor) * factor;
}

static inline double aq_similarity(int d1, int d2)
{
    return 1.0 - (double) abs(d2 - d1) / 25.0;
}

static inline CbFluidStatus global_fluid(int y)
{
    CbFluidStatus fs;
    if (y < AQ_LAVA_LEVEL) {
        fs.level = AQ_LAVA_LEVEL;
        fs.type = CB_LAVA;
    } else {
        fs.level = AQ_SEA_LEVEL;
        fs.type = CB_WATER;
    }
    return fs;
}

static inline uint8_t fluid_at(CbFluidStatus fs, int y)
{
    return y < fs.level ? fs.type : CB_AIR;
}

static inline int aq_cell_index(const CbAquifer *aq, int gx, int gy, int gz)
{
    const int ix = gx - aq->min_gx;
    const int iy = gy - aq->min_gy;
    const int iz = gz - aq->min_gz;
    return (iy * CB_AQ_GRID_XZ + ix) * CB_AQ_GRID_XZ + iz;
}

static int init_single_dpn(DoublePerlinNoise *dpn, const Xoroshiro xr,
                           const uint64_t md5[2], PerlinNoise *oct, int first_octave)
{
    static const double amp[1] = {1.0};
    Xoroshiro x = {xr.lo ^ md5[0], xr.hi ^ md5[1]};
    return xDoublePerlinInit(dpn, &x, oct, amp, first_octave, 1, -1);
}

void cb_aquifer_init(CbAquiferParams *params, uint64_t seed)
{
    static const uint64_t md5_aquifer[2]     = {0x7bb15cc403c6ace6ULL, 0x0bdd56bc9d232691ULL};
    static const uint64_t md5_barrier[2]     = {0xe170fda6c51d093fULL, 0x134f3e4bc3f40b0cULL};
    static const uint64_t md5_floodedness[2] = {0x1b5d4f85fdc2d89eULL, 0x22c7e3e611bf67c6ULL};
    static const uint64_t md5_spread[2]      = {0x08f136f47cd9aaa2ULL, 0x3666182f5fa0ac6fULL};
    static const uint64_t md5_lava[2]        = {0x0e5121277ab51b72ULL, 0x2724d8c56aa005baULL};

    memset(params, 0, sizeof(*params));

    Xoroshiro wsx;
    xSetSeed(&wsx, seed);
    const uint64_t lo = xNextLong(&wsx);
    const uint64_t hi = xNextLong(&wsx);
    const Xoroshiro xr = {lo, hi};

    Xoroshiro aq_src = {xr.lo ^ md5_aquifer[0], xr.hi ^ md5_aquifer[1]};
    params->positional.lo = xNextLong(&aq_src);
    params->positional.hi = xNextLong(&aq_src);

    int n = 0;
    n += init_single_dpn(&params->barrier,     xr, md5_barrier,     params->oct + n, -3);
    n += init_single_dpn(&params->floodedness, xr, md5_floodedness, params->oct + n, -7);
    n += init_single_dpn(&params->spread,      xr, md5_spread,      params->oct + n, -5);
    (void) init_single_dpn(&params->lava,      xr, md5_lava,        params->oct + n, -1);
}

void cb_aquifer_begin_chunk(CbAquifer *aq, const CbAquiferParams *params,
                            const TerrainNoise *tn, int chunk_x, int chunk_z)
{
    aq->params = params;
    aq->tn = tn;
    aq->min_gx = chunk_x - 1;
    aq->min_gy = CB_AQ_MIN_GY;
    aq->min_gz = chunk_z - 1;
    memset(aq->cells, 0, sizeof(aq->cells));

    const int bx = chunk_x * 16;
    const int bz = chunk_z * 16;
    int max_prelim = CB_MIN_Y;
    for (int dx = -16; dx <= 32; dx += 16) {
        for (int dz = -16; dz <= 32; dz += 16) {
            const int p = samplePreliminarySurfaceLevel(tn, (bx + dx) & ~3, (bz + dz) & ~3);
            if (p > max_prelim) {
                max_prelim = p;
            }
        }
    }
    const int skip = max_prelim + 64;
    aq->skip_above_y = skip > AQ_SEA_LEVEL ? skip : AQ_SEA_LEVEL;
}

static int compute_randomized_level(const CbAquifer *aq, int bx, int by, int bz,
                                    int lowest_prelim)
{
    const int i = floordiv(bx, 16);
    const int j = floordiv(by, 40);
    const int k = floordiv(bz, 16);
    const int mid_y = j * 40 + 20;
    const double spread = sampleDoublePerlin(
        &aq->params->spread, (double) i, (double) j * (5.0 / 7.0), (double) k) * 10.0;
    const int level = mid_y + aq_quantize(spread, 3);
    return level < lowest_prelim ? level : lowest_prelim;
}

static int compute_surface_level(const CbAquifer *aq, int bx, int by, int bz,
                                 CbFluidStatus global_status, int lowest_prelim,
                                 int center_below_global)
{
    const int dist_below_surface = lowest_prelim + 8 - by;
    const double t = center_below_global
        ? aq_clamped_map((double) dist_below_surface, 0.0, 64.0, 1.0, 0.0)
        : 0.0;
    const double floodedness = aq_clamp(
        sampleDoublePerlin(&aq->params->floodedness,
                           (double) bx, (double) by * 0.67, (double) bz),
        -1.0, 1.0);
    const double fully_flooded = -0.3 + (1.0 - t) * (0.8 - (-0.3));
    if (floodedness > fully_flooded) {
        return global_status.level;
    }
    const double empty_thresh = -0.8 + (1.0 - t) * (0.4 - (-0.8));
    if (floodedness > empty_thresh) {
        return compute_randomized_level(aq, bx, by, bz, lowest_prelim);
    }
    return AQ_EMPTY_LEVEL;
}

static uint8_t compute_fluid_type(const CbAquifer *aq, int bx, int by, int bz,
                                  CbFluidStatus global_status, int level)
{
    if (level == AQ_EMPTY_LEVEL) {
        return CB_AIR;
    }
    if (level <= -10) {
        const int i = floordiv(bx, 64);
        const int j = floordiv(by, 40);
        const int k = floordiv(bz, 64);
        const double lava = sampleDoublePerlin(
            &aq->params->lava, (double) i, (double) j, (double) k);
        if (fabs(lava) > 0.3) {
            return CB_LAVA;
        }
    }
    return global_status.type;
}

static CbFluidStatus compute_fluid(const CbAquifer *aq, int bx, int by, int bz)
{
    static const int off[13][2] = {
        {0, 0},
        {-2, -1}, {-1, -1}, {0, -1}, {1, -1},
        {-3, 0}, {-2, 0}, {-1, 0}, {1, 0},
        {-2, 1}, {-1, 1}, {0, 1}, {1, 1}
    };

    const CbFluidStatus global_status = global_fluid(by);
    const int top_of_cell = by + AQ_Y_SPACING;
    const int bottom_of_cell = by - AQ_Y_SPACING;
    int lowest_prelim = INT_MAX;
    int center_below_global = 0;

    for (int i = 0; i < 13; i++) {
        const int sx = bx + off[i][0] * AQ_X_SPACING;
        const int sz = bz + off[i][1] * AQ_Z_SPACING;
        const int prelim = samplePreliminarySurfaceLevel(aq->tn, sx & ~3, sz & ~3);
        const int adjusted = prelim + 8;
        const int is_center = (off[i][0] == 0 && off[i][1] == 0);

        if (is_center && bottom_of_cell > adjusted) {
            return global_status;
        }

        const int top_above_surface = top_of_cell > adjusted;
        if (top_above_surface || is_center) {
            const CbFluidStatus surf_global = global_fluid(adjusted);
            if (fluid_at(surf_global, adjusted) != CB_AIR) {
                if (is_center) {
                    center_below_global = 1;
                }
                if (top_above_surface) {
                    return surf_global;
                }
            }
        }

        if (prelim < lowest_prelim) {
            lowest_prelim = prelim;
        }
    }

    const int level = compute_surface_level(aq, bx, by, bz, global_status,
                                            lowest_prelim, center_below_global);
    CbFluidStatus res;
    res.level = level;
    res.type = compute_fluid_type(aq, bx, by, bz, global_status, level);
    return res;
}

static CbFluidStatus aq_get_fluid(CbAquifer *aq, int idx)
{
    CbAquiferCell *cell = &aq->cells[idx];
    if (!cell->fluid_valid) {
        const CbFluidStatus fs = compute_fluid(aq, cell->cx, cell->cy, cell->cz);
        cell->fluid_level = fs.level;
        cell->fluid_type = fs.type;
        cell->fluid_valid = 1;
    }
    CbFluidStatus res;
    res.level = cell->fluid_level;
    res.type = cell->fluid_type;
    return res;
}

static double calculate_pressure(const CbAquifer *aq, int x, int y, int z,
                                 double *barrier_cache, int *has_barrier,
                                 CbFluidStatus s1, CbFluidStatus s2)
{
    const uint8_t b1 = fluid_at(s1, y);
    const uint8_t b2 = fluid_at(s2, y);
    if ((b1 == CB_LAVA && b2 == CB_WATER) || (b1 == CB_WATER && b2 == CB_LAVA)) {
        return 2.0;
    }

    const int level_diff = abs(s1.level - s2.level);
    if (level_diff == 0) {
        return 0.0;
    }

    const double avg_level = 0.5 * ((double) s1.level + (double) s2.level);
    const double dist_from_avg = (double) y + 0.5 - avg_level;
    const double d = (double) level_diff * 0.5 - fabs(dist_from_avg);
    double q;
    if (dist_from_avg > 0.0) {
        const double r = d;
        q = r > 0.0 ? r / 1.5 : r / 2.5;
    } else {
        const double r = 3.0 + d;
        q = r > 0.0 ? r / 3.0 : r / 10.0;
    }

    double barrier = 0.0;
    if (q >= -2.0 && q <= 2.0) {
        if (!*has_barrier) {
            *barrier_cache = sampleDoublePerlin(
                &aq->params->barrier, (double) x, (double) y * 0.5, (double) z);
            *has_barrier = 1;
        }
        barrier = *barrier_cache;
    }
    return 2.0 * (barrier + q);
}

uint8_t cb_aquifer_compute(CbAquifer *aq, int x, int y, int z, double density)
{
    if (density > 0.0) {
        return CB_STONE;
    }
    if (y > aq->skip_above_y) {
        return CB_AIR;
    }
    if (fluid_at(global_fluid(y), y) == CB_LAVA) {
        return CB_LAVA;
    }

    const int gx0 = floordiv(x - 5, AQ_X_SPACING);
    const int gy0 = floordiv(y + 1, AQ_Y_SPACING);
    const int gz0 = floordiv(z - 5, AQ_Z_SPACING);

    int d1 = INT_MAX, d2 = INT_MAX, d3 = INT_MAX;
    int idx1 = -1, idx2 = -1, idx3 = -1;

    for (int dx = 0; dx <= 1; dx++) {
        const int gx = gx0 + dx;
        for (int dy = -1; dy <= 1; dy++) {
            const int gy = gy0 + dy;
            for (int dz = 0; dz <= 1; dz++) {
                const int gz = gz0 + dz;
                const int idx = aq_cell_index(aq, gx, gy, gz);
                CbAquiferCell *cell = &aq->cells[idx];
                if (!cell->pos_valid) {
                    Xoroshiro rng = xAtPos(aq->params->positional, gx, gy, gz);
                    cell->cx = gx * AQ_X_SPACING + xNextInt(&rng, AQ_X_RANGE);
                    cell->cy = gy * AQ_Y_SPACING + xNextInt(&rng, AQ_Y_RANGE);
                    cell->cz = gz * AQ_Z_SPACING + xNextInt(&rng, AQ_Z_RANGE);
                    cell->pos_valid = 1;
                }
                const int ox = cell->cx - x;
                const int oy = cell->cy - y;
                const int oz = cell->cz - z;
                const int dist_sq = ox * ox + oy * oy + oz * oz;

                if (dist_sq <= d1) {
                    d3 = d2; idx3 = idx2;
                    d2 = d1; idx2 = idx1;
                    d1 = dist_sq; idx1 = idx;
                } else if (dist_sq <= d2) {
                    d3 = d2; idx3 = idx2;
                    d2 = dist_sq; idx2 = idx;
                } else if (dist_sq <= d3) {
                    d3 = dist_sq; idx3 = idx;
                }
            }
        }
    }

    const CbFluidStatus s1 = aq_get_fluid(aq, idx1);
    const uint8_t block1 = fluid_at(s1, y);

    const double sim12 = aq_similarity(d1, d2);
    if (sim12 <= 0.0) {
        return block1;
    }

    double barrier_cache = 0.0;
    int has_barrier = 0;

    const CbFluidStatus s2 = aq_get_fluid(aq, idx2);
    const double p12 = sim12 * calculate_pressure(aq, x, y, z, &barrier_cache, &has_barrier, s1, s2);
    if (density + p12 > 0.0) {
        return CB_STONE;
    }

    const CbFluidStatus s3 = aq_get_fluid(aq, idx3);
    const double sim13 = aq_similarity(d1, d3);
    if (sim13 > 0.0) {
        const double p13 = sim12 * sim13 * calculate_pressure(aq, x, y, z, &barrier_cache, &has_barrier, s1, s3);
        if (density + p13 > 0.0) {
            return CB_STONE;
        }
    }
    const double sim23 = aq_similarity(d2, d3);
    if (sim23 > 0.0) {
        const double p23 = sim12 * sim23 * calculate_pressure(aq, x, y, z, &barrier_cache, &has_barrier, s2, s3);
        if (density + p23 > 0.0) {
            return CB_STONE;
        }
    }

    return block1;
}
