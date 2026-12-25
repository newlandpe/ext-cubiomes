/*
 * 1.18+ Overworld terrain driven by xpple/cubiomes TerrainNoise.
 *
 * Terrain shape and noise caves (cheese, spaghetti 2D/3D, noodle, pillars,
 * entrances) come directly from the vanilla 3D density function implemented in
 * cubiomes/terrainnoise.c. Aquifers (simplified to sea-level water and lava
 * below LAVA_LEVEL) and surface rules are this extension's own approximation.
 *
 * Every value is a pure function of (seed, world position), which keeps chunk
 * borders seamless regardless of generation order or thread.
 */
#include <string.h>

#include "terrain_internal.h"

#define LAVA_LEVEL (-55)

/* ---- setup -------------------------------------------------------------- */

void terrain_init(TerrainGen *tg, uint64_t seed, int mc)
{
    memset(tg, 0, sizeof(*tg));
    tg->seed = seed;
    setupTerrainNoise(&tg->tn, mc, 0);
    initTerrainNoise(&tg->tn, seed, DIM_OVERWORLD);
    tg->has_cave = getCaveCarverConfig(CAVE_CARVER, mc, -1, &tg->cave_cfg);
    tg->has_extra_cave = getCaveCarverConfig(CAVE_EXTRA_UNDERGROUND_CARVER, mc, -1, &tg->extra_cave_cfg);
    tg->has_canyon = getCanyonCarverConfig(CANYON_CARVER, mc, &tg->canyon_cfg);
}

/* ---- density helpers ---------------------------------------------------- */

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
                 * finalDensity <= 0. Only skip when every adjacent cell corner
                 * is also non-positive so trilinear interpolation is unchanged. */
                int need = cy < 3;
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
                const int y = CB_MIN_Y + cy * CB_CELL_H;
                area->noise_col[ci][ck][cy] = need
                    ? eval_final_density(tg, wx, y, wz, sc[i][k][cy])
                    : -1.0;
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
    const int top_air = generateColumn(NULL,
        a->noise_col[ci][ck],     a->noise_col[ci][ck + 1],
        a->noise_col[ci + 1][ck], a->noise_col[ci + 1][ck + 1],
        0, CB_NOISE_YMAX, CB_CELL_H, fx, fz, INTERP_1_18, CB_MIN_Y, 1);
    const int h = top_air > CB_MIN_Y ? top_air - 1 : CB_MIN_Y;
    a->height[ax][az] = (int16_t) h;
    a->has_h[ax][az] = 1;
    return h;
}

int terrain_surface_height(const TerrainGen *tg, int x, int z)
{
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
    int x4, y4, z4;
    voronoiAccess3D(tg->tn.g.sha, x, y, z, &x4, &y4, &z4);
    return sampleBiomeNoise(&tg->tn.g.bn, NULL, x4, y4, z4, NULL, 0);
}

void terrain_get_spawn(const TerrainGen *tg, int *x, int *y, int *z)
{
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

static void fill_column(const TerrainGen *tg, uint8_t *col, const uint8_t *solid,
                        int x, int z, int height, int biome)
{
    CbSurface s = cb_surface_for(biome);
    const int submerged = height < CB_SEA_LEVEL;
    int depth = -1;

    for (int y = height; y >= CB_MIN_Y; y--) {
        if (!solid[y - CB_MIN_Y]) {
            depth = -1;
            if (y <= LAVA_LEVEL && y > CB_MIN_Y) {
                col[y - CB_MIN_Y] = CB_LAVA;
            }
            continue;
        }
        depth++;

        uint8_t b = y < 0 ? CB_DEEPSLATE : CB_STONE;
        if (y >= 0) {
            if (depth <= s.depth && (y >= height - 24 || y >= CB_SEA_LEVEL)) {
                if (submerged && y >= height - s.depth) {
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
        col[y - CB_MIN_Y] = b;
    }

    col[0] = CB_BEDROCK;
    for (int y = CB_MIN_Y + 1; y <= CB_BEDROCK_TOP; y++) {
        if (pos_hash(tg->seed, x, y, z) % 5 >= (uint64_t) (y - CB_MIN_Y)) {
            col[y - CB_MIN_Y] = CB_BEDROCK;
        }
    }

    for (int y = height + 1; y <= CB_SEA_LEVEL; y++) {
        col[y - CB_MIN_Y] = (s.cold && y == CB_SEA_LEVEL) ? CB_ICE : CB_WATER;
    }

    if (s.cold && height >= CB_SEA_LEVEL && s.top != CB_PACKED_ICE
        && col[height - CB_MIN_Y] != CB_AIR && col[height - CB_MIN_Y] != CB_LAVA
        && height + 1 < CB_MIN_Y + CB_HEIGHT) {
        col[height + 1 - CB_MIN_Y] = CB_SNOW;
    }
}

/* ---- carvers ------------------------------------------------------------ */

/* Water fills y in (height, CB_SEA_LEVEL]. Avoid carving any block with water
 * directly above or horizontally adjacent so static water never hangs in air,
 * without creating an abrupt vertical wall under shorelines. */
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
                          const int heights[16][16], int chunk_x, int chunk_z)
{
    if (!tg->has_cave && !tg->has_extra_cave && !tg->has_canyon) {
        return;
    }
    const int bx = chunk_x * 16, bz = chunk_z * 16;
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
            || p.y <= CB_BEDROCK_TOP || p.y >= CB_MIN_Y + CB_HEIGHT) {
            continue;
        }
        const int h = heights[lx][lz];
        /* Keep the top surface block aligned with getSurfaceHeight(), snow,
         * border trees and structures, and never expose static water directly. */
        if (p.y >= h || touches_water(tg, area, lx, p.y, lz)) {
            continue;
        }
        uint8_t *b = &out->blocks[CB_COLUMN_INDEX(lx, lz) + p.y - CB_MIN_Y];
        if (*b == CB_AIR || *b == CB_LAVA || *b == CB_WATER || *b == CB_ICE || *b == CB_BEDROCK) {
            continue;
        }
        *b = p.y <= LAVA_LEVEL ? CB_LAVA : CB_AIR;
    }

    freePos3List(&carved);
}

/* ---- chunk -------------------------------------------------------------- */

void terrain_generate(const TerrainGen *tg, TerrainChunk *out, int chunk_x, int chunk_z)
{
    const int bx = chunk_x * 16, bz = chunk_z * 16;
    const int qx0 = chunk_x * 4, qz0 = chunk_z * 4;
    CbArea area;
    int64_t np[6];
    int heights[16][16];
    uint8_t col_solid[CB_NOISE_YMAX * CB_CELL_H];

    area.bx = bx;
    area.bz = bz;
    area.qx0 = qx0;
    area.qz0 = qz0;
    memset(area.has_col, 0, sizeof(area.has_col));
    memset(area.has_h, 0, sizeof(area.has_h));

    out->biome_sha = tg->tn.g.sha;
    out->bx = bx;
    out->bz = bz;

    /* 2D surface biomes on the quart lattice (with feature & Voronoi margin)
     * and 3D biomes on the padded quart grid for 1:1 Voronoi zoom */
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

    memset(out->blocks, CB_AIR, sizeof(out->blocks));
    for (int x = 0; x < 16; x++) {
        const int ci = (x >> 2) + CB_LATTICE_PAD;
        const double fx = (x & 3) / 4.0;
        for (int z = 0; z < 16; z++) {
            const int ck = (z >> 2) + CB_LATTICE_PAD;
            const double fz = (z & 3) / 4.0;
            generateColumn(col_solid,
                area.noise_col[ci][ck],     area.noise_col[ci][ck + 1],
                area.noise_col[ci + 1][ck], area.noise_col[ci + 1][ck + 1],
                0, CB_NOISE_YMAX, CB_CELL_H, fx, fz, INTERP_1_18, CB_MIN_Y, 0);

            int h = CB_MIN_Y;
            for (int y = CB_MIN_Y + CB_NOISE_YMAX * CB_CELL_H - 1; y >= CB_MIN_Y; y--) {
                if (col_solid[y - CB_MIN_Y]) {
                    h = y;
                    break;
                }
            }
            heights[x][z] = h;
            area.height[x + CB_FEATURE_MARGIN][z + CB_FEATURE_MARGIN] = (int16_t) h;
            area.has_h[x + CB_FEATURE_MARGIN][z + CB_FEATURE_MARGIN] = 1;

            uint8_t *col = out->blocks + CB_COLUMN_INDEX(x, z);
            fill_column(tg, col, col_solid, bx + x, bz + z, h, cb_area_biome(tg, &area, x, h, z));
        }
    }

    apply_carvers(tg, out, &area, heights, chunk_x, chunk_z);
    cb_place_ores(tg, out, &area);
    cb_place_trees(tg, out, &area);
    cb_place_plants(tg, out, &area);
}
