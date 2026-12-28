/*
 * Terrain driven by xpple/cubiomes TerrainNoise across Overworld (1.13+),
 * Nether, and End.
 *
 * For 1.18+ Overworld, terrain shape and noise caves come directly from the
 * vanilla 3D density function in cubiomes/terrainnoise.c, and fluid filling
 * and stone barriers come from the vanilla NoiseBasedAquifer port in aquifer.c.
 * Surface rules are this extension's own approximation.
 *
 * Every value is a pure function of (seed, world position), which keeps chunk
 * borders seamless regardless of generation order or thread.
 */
#include <stdlib.h>
#include <string.h>

#include "terrain_internal.h"

#define LAVA_LEVEL        (-55)
#define LEGACY_LAVA_LEVEL 10
#define NETHER_LAVA_LEVEL 31

/* ---- setup -------------------------------------------------------------- */

void terrain_init(TerrainGen *tg, uint64_t seed, int mc, int dim, int flags)
{
    memset(tg, 0, sizeof(*tg));
    tg->seed = seed;
    tg->dim = dim;
    tg->flags = flags;

    if (dim == DIM_OVERWORLD) {
        if (mc >= MC_1_18) {
            tg->min_y = -64;
            tg->height = 384;
            tg->min_suby = -4;
            tg->subchunks = 24;
        } else {
            tg->min_y = 0;
            tg->height = 256;
            tg->min_suby = 0;
            tg->subchunks = 16;
        }
    } else {
        tg->min_y = 0;
        tg->height = 128;
        tg->min_suby = 0;
        tg->subchunks = 8;
    }

    setupTerrainNoise(&tg->tn, mc, flags & (LARGE_BIOMES | FORCE_OCEAN_VARIANTS));
    initTerrainNoise(&tg->tn, seed, dim);

    if (dim == DIM_OVERWORLD) {
        if (mc >= MC_1_18) {
            cb_aquifer_init(&tg->aquifer, seed);
        }
        tg->has_cave = getCaveCarverConfig(CAVE_CARVER, mc, -1, &tg->cave_cfg);
        tg->has_extra_cave = getCaveCarverConfig(CAVE_EXTRA_UNDERGROUND_CARVER, mc, -1, &tg->extra_cave_cfg);
        tg->has_canyon = getCanyonCarverConfig(CANYON_CARVER, mc, &tg->canyon_cfg);
        if (mc < MC_1_18) {
            tg->has_ocean_cave = getCaveCarverConfig(OCEAN_CAVE_CARVER, mc, -1, &tg->ocean_cave_cfg);
            tg->has_underwater_cave = getCaveCarverConfig(UNDERWATER_CAVE_CARVER, mc, -1, &tg->underwater_cave_cfg);
            tg->has_underwater_canyon = getCanyonCarverConfig(UNDERWATER_CANYON_CARVER, mc, &tg->underwater_canyon_cfg);
        }
    } else if (dim == DIM_NETHER) {
        tg->has_nether_cave = getCaveCarverConfig(NETHER_CAVE_CARVER, mc, -1, &tg->nether_cave_cfg);
    }
}

/* ---- density helpers (1.18+ Overworld) ---------------------------------- */

static void eval_column_params(const TerrainGen *tg, int cell_x, int cell_z,
                               double *depth, double *factor, double *jagged)
{
    float np_param[4];
    sampleNoiseParameters(&tg->tn.g.bn, cell_x, cell_z, np_param);

    *depth = getSpline(tg->tn.g.bn.sp, np_param) - 0.50375f;
    *factor = getSpline(tg->tn.factorSpline, np_param);

    const int x = cell_x * CB_CELL_W;
    const int z = cell_z * CB_CELL_W;
    double j = sampleDoublePerlin(&tg->tn.noises[OTP_JAGGED], x * 1500.0, 0, z * 1500.0);
    j = j >= 0.0 ? j : j / 2.0;
    *jagged = j * getSpline(tg->tn.jaggednessSpline, np_param);
}

static inline double eval_final_density(const TerrainGen *tg, int x, int y, int z,
                                        double sloped_cheese)
{
    const double sr = sampleSpaghettiRoughness(&tg->tn, x, y, z);
    const double ent = sampleEntrances(&tg->tn, x, y, z, sr);
    return sampleFinalDensity(&tg->tn, x, y, z, sr, ent, sloped_cheese);
}

/* Ensures a border noise column in CbArea is populated using exact vanilla
 * density evaluation with the same sky-skipping rule as terrain_generate(). */
static void ensure_area_column(const TerrainGen *tg, CbArea *a, int ci, int ck)
{
    if (a->has_col[ci][ck]) {
        return;
    }
    const int cell_x = a->qx0 + ci - CB_LATTICE_PAD;
    const int cell_z = a->qz0 + ck - CB_LATTICE_PAD;
    sampleNoiseColumn(&tg->tn, cell_x, cell_z, 0, CB_NOISE_YMAX, a->noise_col[ci][ck]);
    a->has_col[ci][ck] = 1;
}

static void fill_chunk_noise(const TerrainGen *tg, CbArea *area)
{
    double sc[5][5][CB_NOISE_NY];
    double depth[5][5], factor[5][5], jagged[5][5];

    for (int i = 0; i < 5; i++) {
        for (int k = 0; k < 5; k++) {
            const int cell_x = area->qx0 + i;
            const int cell_z = area->qz0 + k;
            const int wx = cell_x * CB_CELL_W;
            const int wz = cell_z * CB_CELL_W;
            eval_column_params(tg, cell_x, cell_z, &depth[i][k], &factor[i][k], &jagged[i][k]);
            for (int cy = 0; cy < CB_NOISE_NY; cy++) {
                const int y = CB_MIN_Y + cy * CB_CELL_H;
                sc[i][k][cy] = sampleSlopedCheese(&tg->tn, wx, y, wz,
                                                  depth[i][k], factor[i][k], jagged[i][k]);
            }
        }
    }

    for (int i = 0; i < 5; i++) {
        for (int k = 0; k < 5; k++) {
            const int ci = i + CB_LATTICE_PAD;
            const int ck = k + CB_LATTICE_PAD;
            const int wx = (area->qx0 + i) * CB_CELL_W;
            const int wz = (area->qz0 + k) * CB_CELL_W;
            const int ni_lo = i > 0 ? i - 1 : 0;
            const int ni_hi = i < 4 ? i + 1 : 4;
            const int nk_lo = k > 0 ? k - 1 : 0;
            const int nk_hi = k < 4 ? k + 1 : 4;

            for (int cy = 0; cy < CB_NOISE_NY; cy++) {
                /* For cellY >= 3 (y >= -40), slopedCheese <= 0 guarantees
                 * finalDensity <= 0. Keep exact densities near sea level and
                 * whenever slopedCheese > -1.5625 so aquifers get accurate
                 * negative densities for barrier pressure checks. */
                const int y = CB_MIN_Y + cy * CB_CELL_H;
                int need = cy < 3 || y <= 72 || sc[i][k][cy] > -1.5625;
                if (!need) {
                    const int cy_lo = cy - 1;
                    const int cy_hi = cy < CB_NOISE_YMAX ? cy + 1 : CB_NOISE_YMAX;
                    for (int ni = ni_lo; ni <= ni_hi && !need; ni++) {
                        for (int nk = nk_lo; nk <= nk_hi && !need; nk++) {
                            for (int ncy = cy_lo; ncy <= cy_hi; ncy++) {
                                if (sc[ni][nk][ncy] > 0.0) {
                                    need = 1;
                                    break;
                                }
                            }
                        }
                    }
                }
                area->noise_col[ci][ck][cy] = need
                    ? eval_final_density(tg, wx, y, wz, sc[i][k][cy])
                    : (-11.0 / 24.0);
            }
            area->has_col[ci][ck] = 1;
        }
    }
}

int cb_area_height(const TerrainGen *tg, CbArea *a, int x, int z)
{
    const int ax = x + CB_FEATURE_MARGIN;
    const int az = z + CB_FEATURE_MARGIN;
    if (a->has_h[ax][az]) {
        return a->height[ax][az];
    }

    const int ci = (x >> 2) + CB_LATTICE_PAD;
    const int ck = (z >> 2) + CB_LATTICE_PAD;
    ensure_area_column(tg, a, ci,     ck);
    ensure_area_column(tg, a, ci,     ck + 1);
    ensure_area_column(tg, a, ci + 1, ck);
    ensure_area_column(tg, a, ci + 1, ck + 1);

    const double fx = (x & 3) / 4.0;
    const double fz = (z & 3) / 4.0;
    const int ymax = tg->tn.g.mc >= MC_1_18 ? CB_NOISE_YMAX : 32;
    const int interp = tg->tn.g.mc >= MC_1_18 ? INTERP_1_18 : INTERP_PRE_1_18;
    const int top_air = generateColumn(NULL,
        a->noise_col[ci][ck],     a->noise_col[ci][ck + 1],
        a->noise_col[ci + 1][ck], a->noise_col[ci + 1][ck + 1],
        0, ymax, CB_CELL_H, fx, fz, interp, tg->min_y, 1);
    const int h = top_air > tg->min_y ? top_air - 1 : tg->min_y;
    a->height[ax][az] = (int16_t) h;
    a->has_h[ax][az] = 1;
    return h;
}

static int surface_height_simple(const TerrainGen *tg, int x, int z)
{
    const int cell_w = tg->dim == DIM_END ? 8 : 4;
    const int cell_h = tg->dim == DIM_END ? 4 : 8;
    const int col_ymax = tg->dim == DIM_NETHER ? 16 : 32;
    const int interp = (tg->dim == DIM_NETHER && tg->tn.g.mc >= MC_1_18)
        ? INTERP_1_18 : INTERP_PRE_1_18;
    const int cx0 = tg->dim == DIM_END ? (x >> 3) : (x >> 2);
    const int cz0 = tg->dim == DIM_END ? (z >> 3) : (z >> 2);
    const double fx = (x & (cell_w - 1)) / (double) cell_w;
    const double fz = (z & (cell_w - 1)) / (double) cell_w;
    double col[4][33];

    for (int dx = 0; dx < 2; dx++) {
        for (int dz = 0; dz < 2; dz++) {
            sampleNoiseColumn(&tg->tn, cx0 + dx, cz0 + dz, 0, col_ymax, col[dx * 2 + dz]);
        }
    }
    const int top_air = generateColumn(NULL, col[0], col[1], col[2], col[3],
                                       0, col_ymax, cell_h, fx, fz, interp, tg->min_y, 1);
    return top_air > tg->min_y ? top_air - 1 : tg->min_y;
}

int terrain_surface_height(const TerrainGen *tg, int x, int z)
{
    if (tg->dim != DIM_OVERWORLD || tg->tn.g.mc < MC_1_18) {
        return surface_height_simple(tg, x, z);
    }

    const int cx0 = x >> 2;
    const int cz0 = z >> 2;
    const double fx = (x & 3) / 4.0;
    const double fz = (z & 3) / 4.0;

    int wx[4], wz[4];
    double depth[4], factor[4], jagged[4];
    for (int dx = 0; dx < 2; dx++) {
        for (int dz = 0; dz < 2; dz++) {
            const int c = dx * 2 + dz;
            wx[c] = (cx0 + dx) * CB_CELL_W;
            wz[c] = (cz0 + dz) * CB_CELL_W;
            eval_column_params(tg, cx0 + dx, cz0 + dz, &depth[c], &factor[c], &jagged[c]);
        }
    }

    double sc_hi[4], fd_hi[4];
    int has_fd_hi = 0;
    const int y_top = CB_MIN_Y + CB_NOISE_YMAX * CB_CELL_H;
    for (int c = 0; c < 4; c++) {
        sc_hi[c] = sampleSlopedCheese(&tg->tn, wx[c], y_top, wz[c],
                                      depth[c], factor[c], jagged[c]);
    }

    for (int cell_y = CB_NOISE_YMAX - 1; cell_y >= 0; cell_y--) {
        const int y_lo = CB_MIN_Y + cell_y * CB_CELL_H;
        double sc_lo[4];
        int any_pos = 0;
        for (int c = 0; c < 4; c++) {
            sc_lo[c] = sampleSlopedCheese(&tg->tn, wx[c], y_lo, wz[c],
                                          depth[c], factor[c], jagged[c]);
            if (sc_lo[c] > 0.0 || sc_hi[c] > 0.0) {
                any_pos = 1;
            }
        }

        if (cell_y < 3 || any_pos) {
            const int y_hi = y_lo + CB_CELL_H;
            double fd_lo[4];
            if (!has_fd_hi) {
                for (int c = 0; c < 4; c++) {
                    fd_hi[c] = eval_final_density(tg, wx[c], y_hi, wz[c], sc_hi[c]);
                }
            }
            for (int c = 0; c < 4; c++) {
                fd_lo[c] = eval_final_density(tg, wx[c], y_lo, wz[c], sc_lo[c]);
            }

            const double pair00[2] = {fd_lo[0], fd_hi[0]};
            const double pair01[2] = {fd_lo[1], fd_hi[1]};
            const double pair10[2] = {fd_lo[2], fd_hi[2]};
            const double pair11[2] = {fd_lo[3], fd_hi[3]};
            const int top_air = generateColumn(NULL, pair00, pair01, pair10, pair11,
                                               cell_y, cell_y + 1, CB_CELL_H,
                                               fx, fz, INTERP_1_18, CB_MIN_Y, 1);
            if (top_air > CB_MIN_Y) {
                return top_air - 1;
            }
            for (int c = 0; c < 4; c++) {
                fd_hi[c] = fd_lo[c];
            }
            has_fd_hi = 1;
        } else {
            has_fd_hi = 0;
        }

        for (int c = 0; c < 4; c++) {
            sc_hi[c] = sc_lo[c];
        }
    }
    return CB_MIN_Y;
}

int terrain_java_biome(const TerrainGen *tg, int x, int y, int z)
{
    if (tg->dim == DIM_OVERWORLD && tg->tn.g.mc >= MC_1_18) {
        int x4, y4, z4;
        voronoiAccess3D(tg->tn.g.sha, x, y, z, &x4, &y4, &z4);
        return sampleBiomeNoise(&tg->tn.g.bn, NULL, x4, y4, z4, NULL, 0);
    }
    return getBiomeAt(&tg->tn.g, 1, x, y, z);
}

void terrain_get_spawn(const TerrainGen *tg, int *x, int *y, int *z)
{
    if (tg->dim != DIM_OVERWORLD) {
        *x = 0;
        *z = 0;
        *y = terrain_surface_height(tg, 0, 0);
        return;
    }
    const Pos p = getSpawn(&tg->tn.g);
    *x = p.x;
    *z = p.z;
    *y = terrain_surface_height(tg, p.x, p.z);
}

/* ---- surface rules ------------------------------------------------------ */

CbSurface cb_surface_for(int biome)
{
    CbSurface s = {CB_GRASS, CB_DIRT, CB_DIRT, 3, 0};

    switch (biome) {
        case desert: case desert_hills: case desert_lakes:
            s.top = s.filler = s.under_water = CB_SAND; s.depth = 4; break;
        case badlands: case badlands_plateau: case wooded_badlands_plateau:
        case eroded_badlands:
            s.top = s.filler = s.under_water = CB_RED_SAND; s.depth = 1; break;
        case beach: case warm_ocean: case lukewarm_ocean: case deep_lukewarm_ocean:
        case deep_warm_ocean:
            s.top = s.filler = s.under_water = CB_SAND; break;
        case snowy_beach:
            s.top = s.filler = s.under_water = CB_SAND; s.cold = 1; break;
        case ocean: case deep_ocean: case cold_ocean: case deep_cold_ocean:
            s.under_water = CB_GRAVEL; break;
        case frozen_ocean: case deep_frozen_ocean:
            s.under_water = CB_GRAVEL; s.cold = 1; break;
        case river:
            s.under_water = CB_SAND; break;
        case frozen_river:
            s.under_water = CB_SAND; s.cold = 1; break;
        case stone_shore: case stony_peaks:
            s.top = s.filler = s.under_water = CB_STONE;
            if (biome == stony_peaks) s.filler = CB_CALCITE;
            break;
        case gravelly_mountains: case modified_gravelly_mountains:
            s.top = s.filler = s.under_water = CB_GRAVEL; break;
        case mushroom_fields: case mushroom_field_shore:
            s.top = CB_MYCELIUM; break;
        case mangrove_swamp:
            s.top = s.filler = s.under_water = CB_MUD; break;
        case giant_tree_taiga: case giant_spruce_taiga:
            s.top = CB_PODZOL; break;
        case snowy_tundra: case snowy_taiga: case snowy_taiga_mountains:
        case snowy_mountains: case snowy_taiga_hills:
            s.cold = 1; break;
        case ice_spikes: case snowy_slopes:
            s.top = s.filler = CB_SNOW_BLOCK; s.cold = 1; break;
        case grove:
            s.top = CB_SNOW_BLOCK; s.cold = 1; break;
        case jagged_peaks:
            s.top = CB_SNOW_BLOCK; s.filler = CB_STONE; s.cold = 1; break;
        case frozen_peaks:
            s.top = s.filler = CB_PACKED_ICE; s.cold = 1; break;
        default:
            break;
    }
    return s;
}

static void interpolate_column_density(double density[CB_HEIGHT],
                                       const double *ds00, const double *ds01,
                                       const double *ds10, const double *ds11,
                                       double fx, double fz)
{
    for (int cell_y = 0; cell_y < CB_NOISE_YMAX; cell_y++) {
        const double d000 = ds00[cell_y];
        const double d001 = ds01[cell_y];
        const double d100 = ds10[cell_y];
        const double d101 = ds11[cell_y];
        const double d010 = ds00[cell_y + 1];
        const double d011 = ds01[cell_y + 1];
        const double d110 = ds10[cell_y + 1];
        const double d111 = ds11[cell_y + 1];
        const int base = cell_y * CB_CELL_H;
        for (int rel_y = 0; rel_y < CB_CELL_H; rel_y++) {
            const double fy = rel_y / (double) CB_CELL_H;
            density[base + rel_y] = lerp3(fx, fy, fz,
                                          d000, d100, d010, d110,
                                          d001, d101, d011, d111);
        }
    }
    for (int i = CB_NOISE_YMAX * CB_CELL_H; i < CB_HEIGHT; i++) {
        density[i] = -1.0;
    }
}

static void fill_column_118(const TerrainGen *tg, uint8_t *col, const uint8_t *base,
                            int col_blocks, int x, int z, int height, int biome)
{
    CbSurface s = cb_surface_for(biome);
    const int min_y = tg->min_y;
    const int bedrock_top = min_y + 4;
    int submerged = 0;
    int top = height;
    int depth = -1;

    for (int y = min_y + col_blocks - 1; y >= min_y; y--) {
        const int idx = y - min_y;
        if (base[idx] != CB_STONE) {
            depth = -1;
            if (s.cold && y == CB_SEA_LEVEL && y > height && base[idx] == CB_WATER) {
                col[idx] = CB_ICE;
            } else {
                col[idx] = base[idx];
            }
            continue;
        }
        depth++;
        if (depth == 0) {
            top = y;
            submerged = (y + 1 < min_y + col_blocks)
                && (col[idx + 1] == CB_WATER || col[idx + 1] == CB_ICE);
        }

        uint8_t b = y < 0 ? CB_DEEPSLATE : CB_STONE;
        if (y >= 0) {
            if (depth <= s.depth && (y >= height - 24 || y >= CB_SEA_LEVEL)) {
                if (submerged && y >= top - s.depth) {
                    b = s.under_water;
                } else if (!submerged || y >= CB_SEA_LEVEL) {
                    b = depth == 0 ? s.top : s.filler;
                }
            } else if (s.top == CB_RED_SAND && depth > s.depth && y >= height - 24) {
                b = ((y + (int) (tg->seed & 15)) % 7) < 3 ? CB_ORANGE_TERRACOTTA
                                                           : CB_TERRACOTTA;
            } else if (s.top == CB_SAND && s.depth == 4 && !submerged
                       && depth > s.depth && depth <= s.depth + 4) {
                b = CB_SANDSTONE;
            }
        }
        col[idx] = b;
    }

    col[0] = CB_BEDROCK;
    for (int y = min_y + 1; y <= bedrock_top; y++) {
        if (pos_hash(tg->seed, x, y, z) % 5 >= (uint64_t) (y - min_y)) {
            col[y - min_y] = CB_BEDROCK;
        }
    }

    if (s.cold && height >= CB_SEA_LEVEL && s.top != CB_PACKED_ICE
        && col[height - min_y] != CB_AIR && col[height - min_y] != CB_LAVA
        && height + 1 < min_y + tg->height
        && col[height + 1 - min_y] == CB_AIR) {
        col[height + 1 - min_y] = CB_SNOW;
    }
}

static void fill_column_legacy(const TerrainGen *tg, uint8_t *col, const uint8_t *solid,
                               int x, int z, int height, int biome)
{
    CbSurface s = cb_surface_for(biome);
    const int min_y = tg->min_y;
    const int lava_level = min_y < 0 ? LAVA_LEVEL : LEGACY_LAVA_LEVEL;
    const int bedrock_top = min_y + 4;
    int submerged = height < CB_SEA_LEVEL;
    int top = height;   /* top of the current solid run */
    int depth = -1;

    for (int y = height; y >= min_y; y--) {
        if (!solid[y - min_y]) {
            depth = -1;
            if (y <= lava_level && y > min_y) {
                col[y - min_y] = CB_LAVA;
            } else if (y <= CB_SEA_LEVEL) {
                col[y - min_y] = CB_WATER;
            }
            continue;
        }
        depth++;
        if (depth == 0) {
            top = y;
            submerged = y < height ? col[y + 1 - min_y] == CB_WATER : height < CB_SEA_LEVEL;
        }

        uint8_t b = (min_y < 0 && y < 0) ? CB_DEEPSLATE : CB_STONE;
        if (min_y >= 0 || y >= 0) {
            if (depth <= s.depth && (y >= height - 24 || y >= CB_SEA_LEVEL)) {
                if (submerged && y >= top - s.depth) {
                    b = s.under_water;
                } else if (!submerged || y >= CB_SEA_LEVEL) {
                    b = depth == 0 ? s.top : s.filler;
                }
            } else if (s.top == CB_RED_SAND && depth > s.depth && y >= height - 24) {
                b = ((y + (int) (tg->seed & 15)) % 7) < 3 ? CB_ORANGE_TERRACOTTA
                                                           : CB_TERRACOTTA;
            } else if (s.top == CB_SAND && s.depth == 4 && !submerged
                       && depth > s.depth && depth <= s.depth + 4) {
                b = CB_SANDSTONE;
            }
        }
        col[y - min_y] = b;
    }

    col[0] = CB_BEDROCK;
    for (int y = min_y + 1; y <= bedrock_top; y++) {
        if (pos_hash(tg->seed, x, y, z) % 5 >= (uint64_t) (y - min_y)) {
            col[y - min_y] = CB_BEDROCK;
        }
    }

    for (int y = height + 1; y <= CB_SEA_LEVEL; y++) {
        col[y - min_y] = (s.cold && y == CB_SEA_LEVEL) ? CB_ICE : CB_WATER;
    }

    if (s.cold && height >= CB_SEA_LEVEL && s.top != CB_PACKED_ICE
        && col[height - min_y] != CB_AIR && col[height - min_y] != CB_LAVA
        && height + 1 < min_y + tg->height) {
        col[height + 1 - min_y] = CB_SNOW;
    }
}

/* ---- carvers ------------------------------------------------------------ */

static int touches_water(const TerrainGen *tg, CbArea *area, int lx, int y, int lz)
{
    if (y > CB_SEA_LEVEL) {
        return 0;
    }
    if (y < CB_SEA_LEVEL && y + 1 > cb_area_height(tg, area, lx, lz)) {
        return 1;
    }
    return y > cb_area_height(tg, area, lx - 1, lz)
        || y > cb_area_height(tg, area, lx + 1, lz)
        || y > cb_area_height(tg, area, lx, lz - 1)
        || y > cb_area_height(tg, area, lx, lz + 1);
}

static void apply_carvers(const TerrainGen *tg, TerrainChunk *out, CbArea *area,
                          const int heights[16][16], CbAquifer *aq,
                          int chunk_x, int chunk_z)
{
    const int has_uw = aq == NULL
        && (tg->has_ocean_cave || tg->has_underwater_cave || tg->has_underwater_canyon);
    if (!tg->has_cave && !tg->has_extra_cave && !tg->has_canyon && !has_uw) {
        return;
    }
    const int bx = chunk_x * 16, bz = chunk_z * 16;
    const int min_y = tg->min_y;
    const int bedrock_top = min_y + 4;
    const int lava_level = min_y < 0 ? LAVA_LEVEL : LEGACY_LAVA_LEVEL;
    int dummy_biomes[17][17];
    Pos3List carved;
    memset(dummy_biomes, 0, sizeof(dummy_biomes));
    createPos3List(&carved, 1024);

    if (tg->has_cave) {
        carveCave(tg->seed, tg->tn.g.mc, chunk_x, chunk_z,
                  &tg->cave_cfg, CAVE_CARVER, dummy_biomes, &carved);
    }
    if (tg->has_extra_cave) {
        carveCave(tg->seed, tg->tn.g.mc, chunk_x, chunk_z,
                  &tg->extra_cave_cfg, CAVE_EXTRA_UNDERGROUND_CARVER, dummy_biomes, &carved);
    }
    if (tg->has_canyon) {
        carveCanyon(tg->seed, tg->tn.g.mc, chunk_x, chunk_z,
                    &tg->canyon_cfg, CANYON_CARVER, dummy_biomes, &carved);
    }

    for (int i = 0; i < carved.size; i++) {
        const Pos3 p = carved.pos3s[i];
        const int lx = p.x - bx;
        const int lz = p.z - bz;
        if (lx < 0 || lx >= 16 || lz < 0 || lz >= 16
            || p.y <= bedrock_top || p.y >= min_y + tg->height) {
            continue;
        }
        const int h = heights[lx][lz];
        if (p.y >= h) {
            continue;
        }
        uint8_t *b = &out->blocks[CB_COLUMN_INDEX(lx, lz) + p.y - min_y];
        if (*b == CB_AIR || *b == CB_LAVA || *b == CB_WATER || *b == CB_ICE || *b == CB_BEDROCK) {
            continue;
        }
        if (aq != NULL) {
            const uint8_t carved_block = cb_aquifer_compute(aq, p.x, p.y, p.z, 0.0);
            if (carved_block == CB_STONE) {
                continue;
            }
            *b = carved_block;
        } else {
            if (touches_water(tg, area, lx, p.y, lz)) {
                continue;
            }
            *b = p.y <= lava_level ? CB_LAVA : CB_AIR;
        }
    }

    freePos3List(&carved);

    if (has_uw) {
        int biomes16[17][17];
        Generator *g = (Generator *) &tg->tn.g;
        Layer *saved_entry = g->entry;
        Range r = {16, chunk_x - 8, chunk_z - 8, 17, 17, 0, 1};
        int *cache = allocCache(g, r);
        genBiomes(g, cache, r);
        for (int z = 0; z < 17; z++) {
            for (int x = 0; x < 17; x++) {
                biomes16[z][x] = cache[z * 17 + x];
            }
        }
        free(cache);
        g->entry = saved_entry;

        Pos3List uw_carved;
        createPos3List(&uw_carved, 512);
        if (tg->has_ocean_cave) {
            carveCave(tg->seed, tg->tn.g.mc, chunk_x, chunk_z,
                      &tg->ocean_cave_cfg, OCEAN_CAVE_CARVER, biomes16, &uw_carved);
        }
        if (tg->has_underwater_cave) {
            carveCave(tg->seed, tg->tn.g.mc, chunk_x, chunk_z,
                      &tg->underwater_cave_cfg, UNDERWATER_CAVE_CARVER, biomes16, &uw_carved);
        }
        if (tg->has_underwater_canyon) {
            carveCanyon(tg->seed, tg->tn.g.mc, chunk_x, chunk_z,
                        &tg->underwater_canyon_cfg, UNDERWATER_CANYON_CARVER, biomes16, &uw_carved);
        }

        for (int i = 0; i < uw_carved.size; i++) {
            const Pos3 p = uw_carved.pos3s[i];
            const int lx = p.x - bx;
            const int lz = p.z - bz;
            if (lx < 0 || lx >= 16 || lz < 0 || lz >= 16
                || p.y <= bedrock_top || p.y >= min_y + tg->height) {
                continue;
            }
            if (p.y >= heights[lx][lz]) {
                continue;
            }
            uint8_t *b = &out->blocks[CB_COLUMN_INDEX(lx, lz) + p.y - min_y];
            if (*b == CB_AIR || *b == CB_LAVA || *b == CB_WATER || *b == CB_ICE || *b == CB_BEDROCK) {
                continue;
            }
            *b = p.y <= lava_level ? CB_LAVA : (p.y <= CB_SEA_LEVEL ? CB_WATER : CB_AIR);
        }
        freePos3List(&uw_carved);
    }
}

/* ---- biome grid helper -------------------------------------------------- */

static void fill_biomes_from_generator(const TerrainGen *tg, TerrainChunk *out,
                                       int qx0, int qz0)
{
    const int min_qy = tg->min_y / 4 - 1;
    const int sy = tg->height / 4 + 2;
    Range r = {4, qx0 - 1, qz0 - 1, CB_BIOME_XZ, CB_BIOME_XZ, min_qy, sy};
    int *cache = allocCache(&tg->tn.g, r);
    genBiomes(&tg->tn.g, cache, r);

    for (int iy = 0; iy < sy; iy++) {
        for (int iz = 0; iz < CB_BIOME_XZ; iz++) {
            for (int ix = 0; ix < CB_BIOME_XZ; ix++) {
                out->biomes[ix][iz][iy] = (int16_t) cache[(iy * CB_BIOME_XZ + iz) * CB_BIOME_XZ + ix];
            }
        }
    }
    free(cache);
}

/* ---- Nether & End ------------------------------------------------------- */

static void generate_nether(const TerrainGen *tg, TerrainChunk *out, int chunk_x, int chunk_z)
{
    const int bx = chunk_x * 16, bz = chunk_z * 16;
    const int qx0 = chunk_x * 4, qz0 = chunk_z * 4;
    const int interp = tg->tn.g.mc >= MC_1_18 ? INTERP_1_18 : INTERP_PRE_1_18;
    double n_col[5][5][17];
    uint8_t col_solid[128];

    fill_biomes_from_generator(tg, out, qx0, qz0);

    for (int i = 0; i < 5; i++) {
        for (int k = 0; k < 5; k++) {
            sampleNoiseColumn(&tg->tn, qx0 + i, qz0 + k, 0, 16, n_col[i][k]);
        }
    }

    memset(out->blocks, CB_AIR, sizeof(out->blocks));
    for (int x = 0; x < 16; x++) {
        const int ix = x >> 2;
        const double fx = (x & 3) / 4.0;
        for (int z = 0; z < 16; z++) {
            const int iz = z >> 2;
            const double fz = (z & 3) / 4.0;
            generateColumn(col_solid, n_col[ix][iz], n_col[ix][iz + 1],
                           n_col[ix + 1][iz], n_col[ix + 1][iz + 1],
                           0, 16, 8, fx, fz, interp, 0, 0);

            uint8_t *col = out->blocks + CB_COLUMN_INDEX(x, z);
            const int biome = out->biomes[ix + 1][iz + 1][17]; /* ~y=64 */
            for (int y = 0; y < 128; y++) {
                if (!col_solid[y]) {
                    col[y] = y <= NETHER_LAVA_LEVEL ? CB_LAVA : CB_AIR;
                    continue;
                }
                const int exposed_above = y < 127 && !col_solid[y + 1];
                uint8_t b = CB_NETHERRACK;
                if (biome == soul_sand_valley) {
                    b = exposed_above ? CB_SOUL_SAND : CB_SOUL_SOIL;
                } else if (biome == basalt_deltas) {
                    b = exposed_above ? CB_BASALT : CB_BLACKSTONE;
                } else if (biome == crimson_forest && exposed_above && y > NETHER_LAVA_LEVEL) {
                    b = CB_CRIMSON_NYLIUM;
                } else if (biome == warped_forest && exposed_above && y > NETHER_LAVA_LEVEL) {
                    b = CB_WARPED_NYLIUM;
                }
                col[y] = b;
            }
            col[0] = CB_BEDROCK;
            col[127] = CB_BEDROCK;
            for (int y = 1; y <= 4; y++) {
                if (pos_hash(tg->seed, bx + x, y, bz + z) % 5 >= (uint64_t) y) {
                    col[y] = CB_BEDROCK;
                }
            }
            for (int y = 123; y <= 126; y++) {
                if (pos_hash(tg->seed, bx + x, y, bz + z) % 5 >= (uint64_t) (127 - y)) {
                    col[y] = CB_BEDROCK;
                }
            }
        }
    }

    if (tg->has_nether_cave) {
        int dummy_biomes[17][17];
        Pos3List carved;
        memset(dummy_biomes, 0, sizeof(dummy_biomes));
        createPos3List(&carved, 512);
        carveCave(tg->seed, tg->tn.g.mc, chunk_x, chunk_z,
                  &tg->nether_cave_cfg, NETHER_CAVE_CARVER, dummy_biomes, &carved);
        for (int i = 0; i < carved.size; i++) {
            const Pos3 p = carved.pos3s[i];
            const int lx = p.x - bx, lz = p.z - bz;
            if (lx < 0 || lx >= 16 || lz < 0 || lz >= 16 || p.y <= 4 || p.y >= 123) {
                continue;
            }
            uint8_t *b = &out->blocks[CB_COLUMN_INDEX(lx, lz) + p.y];
            if (*b != CB_AIR && *b != CB_LAVA && *b != CB_BEDROCK) {
                *b = p.y <= NETHER_LAVA_LEVEL ? CB_LAVA : CB_AIR;
            }
        }
        freePos3List(&carved);
    }

    cb_place_nether_ores(tg, out);
}

static void generate_end(const TerrainGen *tg, TerrainChunk *out, int chunk_x, int chunk_z)
{
    const int bx = chunk_x * 16, bz = chunk_z * 16;
    const int qx0 = chunk_x * 4, qz0 = chunk_z * 4;
    const int ex0 = bx >> 3, ez0 = bz >> 3;
    double e_col[3][3][33];
    uint8_t col_solid[128];

    fill_biomes_from_generator(tg, out, qx0, qz0);

    for (int i = 0; i < 3; i++) {
        for (int k = 0; k < 3; k++) {
            sampleNoiseColumn(&tg->tn, ex0 + i, ez0 + k, 0, 32, e_col[i][k]);
        }
    }

    memset(out->blocks, CB_AIR, sizeof(out->blocks));
    for (int x = 0; x < 16; x++) {
        const int ix = x >> 3;
        const double fx = (x & 7) / 8.0;
        for (int z = 0; z < 16; z++) {
            const int iz = z >> 3;
            const double fz = (z & 7) / 8.0;
            generateColumn(col_solid, e_col[ix][iz], e_col[ix][iz + 1],
                           e_col[ix + 1][iz], e_col[ix + 1][iz + 1],
                           0, 32, 4, fx, fz, INTERP_PRE_1_18, 0, 0);
            uint8_t *col = out->blocks + CB_COLUMN_INDEX(x, z);
            for (int y = 0; y < 128; y++) {
                col[y] = col_solid[y] ? CB_END_STONE : CB_AIR;
            }
        }
    }
}

/* ---- chunk -------------------------------------------------------------- */

void terrain_generate(const TerrainGen *tg, TerrainChunk *out, int chunk_x, int chunk_z)
{
    const int bx = chunk_x * 16, bz = chunk_z * 16;
    const int qx0 = chunk_x * 4, qz0 = chunk_z * 4;

    out->biome_sha = tg->tn.g.sha;
    out->bx = bx;
    out->bz = bz;
    out->min_y = tg->min_y;
    out->height = tg->height;
    out->min_suby = tg->min_suby;
    out->subchunks = tg->subchunks;

    if (tg->dim == DIM_NETHER) {
        generate_nether(tg, out, chunk_x, chunk_z);
        return;
    }
    if (tg->dim == DIM_END) {
        generate_end(tg, out, chunk_x, chunk_z);
        return;
    }

    CbArea area;
    int heights[16][16];
    uint8_t col_solid[CB_HEIGHT];

    area.bx = bx;
    area.bz = bz;
    area.qx0 = qx0;
    area.qz0 = qz0;
    memset(area.has_col, 0, sizeof(area.has_col));
    memset(area.has_h, 0, sizeof(area.has_h));

    if (tg->tn.g.mc >= MC_1_18) {
        int64_t np[6];
        for (int i = 0; i < CB_LATTICE; i++) {
            for (int k = 0; k < CB_LATTICE; k++) {
                const int qi = i - CB_LATTICE_PAD, qk = k - CB_LATTICE_PAD;
                sampleBiomeNoise(&tg->tn.g.bn, np, qx0 + qi, 0, qz0 + qk, NULL, SAMPLE_NO_BIOME);

                const int64_t depth0 = np[NP_DEPTH];
                uint64_t dat = 0;

                np[NP_DEPTH] = 0;
                area.biome[i][k] = climateToBiome(tg->tn.g.mc, (const uint64_t *) np, NULL);

                if (qi < -1 || qi > 4 || qk < -1 || qk > 4) {
                    continue;
                }
                for (int j = 0; j < CB_BIOME_NY; j++) {
                    const int qy = CB_MIN_Y / 4 - 1 + j;
                    /* one quart is 4 blocks: depth changes by 10000 * 4 / 128 */
                    np[NP_DEPTH] = depth0 - (int64_t) (qy * 312.5);
                    out->biomes[qi + 1][qk + 1][j] = (int16_t) climateToBiome(
                        tg->tn.g.mc, (const uint64_t *) np, &dat);
                }
            }
        }
        fill_chunk_noise(tg, &area);
    } else {
        Range r = {4, qx0 - CB_LATTICE_PAD, qz0 - CB_LATTICE_PAD, CB_LATTICE, CB_LATTICE, 0, 1};
        int *cache = allocCache(&tg->tn.g, r);
        genBiomes(&tg->tn.g, cache, r);
        for (int k = 0; k < CB_LATTICE; k++) {
            for (int i = 0; i < CB_LATTICE; i++) {
                area.biome[i][k] = cache[k * CB_LATTICE + i];
            }
        }
        free(cache);
        fill_biomes_from_generator(tg, out, qx0, qz0);

        for (int i = 0; i < 5; i++) {
            for (int k = 0; k < 5; k++) {
                const int ci = i + CB_LATTICE_PAD;
                const int ck = k + CB_LATTICE_PAD;
                sampleNoiseColumn(&tg->tn, qx0 + i, qz0 + k, 0, 32, area.noise_col[ci][ck]);
                area.has_col[ci][ck] = 1;
            }
        }
    }

    const int is_118 = tg->tn.g.mc >= MC_1_18;
    const int ymax = is_118 ? CB_NOISE_YMAX : 32;
    const int col_blocks = ymax * CB_CELL_H;

    memset(out->blocks, CB_AIR, sizeof(out->blocks));
    if (is_118) {
        CbAquifer aq;
        double col_density[CB_HEIGHT];
        uint8_t col_base[CB_HEIGHT];
        cb_aquifer_begin_chunk(&aq, &tg->aquifer, &tg->tn, chunk_x, chunk_z);

        for (int x = 0; x < 16; x++) {
            const int ci = (x >> 2) + CB_LATTICE_PAD;
            const double fx = (x & 3) / 4.0;
            for (int z = 0; z < 16; z++) {
                const int ck = (z >> 2) + CB_LATTICE_PAD;
                const double fz = (z & 3) / 4.0;
                interpolate_column_density(col_density,
                    area.noise_col[ci][ck],     area.noise_col[ci][ck + 1],
                    area.noise_col[ci + 1][ck], area.noise_col[ci + 1][ck + 1],
                    fx, fz);

                int h = CB_MIN_Y;
                for (int y = CB_MIN_Y; y < CB_MIN_Y + col_blocks; y++) {
                    const int idx = y - CB_MIN_Y;
                    const uint8_t b = cb_aquifer_compute(&aq, bx + x, y, bz + z, col_density[idx]);
                    col_base[idx] = b;
                    if (b == CB_STONE && y > h) {
                        h = y;
                    }
                }
                heights[x][z] = h;
                area.height[x + CB_FEATURE_MARGIN][z + CB_FEATURE_MARGIN] = (int16_t) h;
                area.has_h[x + CB_FEATURE_MARGIN][z + CB_FEATURE_MARGIN] = 1;

                uint8_t *col = out->blocks + CB_COLUMN_INDEX(x, z);
                fill_column_118(tg, col, col_base, col_blocks, bx + x, bz + z, h,
                                cb_area_biome(tg, &area, x, h, z));
            }
        }

        apply_carvers(tg, out, &area, heights, &aq, chunk_x, chunk_z);
    } else {
        for (int x = 0; x < 16; x++) {
            const int ci = (x >> 2) + CB_LATTICE_PAD;
            const double fx = (x & 3) / 4.0;
            for (int z = 0; z < 16; z++) {
                const int ck = (z >> 2) + CB_LATTICE_PAD;
                const double fz = (z & 3) / 4.0;
                generateColumn(col_solid,
                    area.noise_col[ci][ck],     area.noise_col[ci][ck + 1],
                    area.noise_col[ci + 1][ck], area.noise_col[ci + 1][ck + 1],
                    0, ymax, CB_CELL_H, fx, fz, INTERP_PRE_1_18, tg->min_y, 0);

                int h = tg->min_y;
                for (int y = tg->min_y + col_blocks - 1; y >= tg->min_y; y--) {
                    if (col_solid[y - tg->min_y]) {
                        h = y;
                        break;
                    }
                }
                heights[x][z] = h;
                area.height[x + CB_FEATURE_MARGIN][z + CB_FEATURE_MARGIN] = (int16_t) h;
                area.has_h[x + CB_FEATURE_MARGIN][z + CB_FEATURE_MARGIN] = 1;

                uint8_t *col = out->blocks + CB_COLUMN_INDEX(x, z);
                fill_column_legacy(tg, col, col_solid, bx + x, bz + z, h,
                                   cb_area_biome(tg, &area, x, h, z));
            }
        }

        apply_carvers(tg, out, &area, heights, NULL, chunk_x, chunk_z);
    }
    cb_place_ores(tg, out, &area);
    if ((tg->flags & CB_FLAG_NO_TREES) == 0) {
        cb_place_trees(tg, out, &area);
    }
    cb_place_plants(tg, out, &area);
}
