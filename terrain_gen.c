/*
 * 1.18+ terrain built on the cubiomes climate noise.
 *
 * Large-scale height comes from the vanilla offset spline that cubiomes
 * evaluates for the "depth" parameter: depth(y) = depth(0) - y/128, so the
 * surface (depth == 0) is at y = 128 * depth(0). Detail noise, rivers, caves
 * and surface rules are this extension's own approximation of vanilla.
 *
 * Every value is a pure function of (seed, world position), which keeps chunk
 * borders seamless regardless of generation order or thread.
 */
#include <math.h>
#include <string.h>

#include "terrain_internal.h"

#define LAVA_LEVEL  (-55)
#define CAVE_NY     (CB_HEIGHT / 4 + 1)

/* ---- helpers ------------------------------------------------------------ */

static inline double clampd(double v, double lo, double hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

static inline double smooth(double v, double edge0, double edge1)
{
    double t = clampd((v - edge0) / (edge1 - edge0), 0.0, 1.0);
    return t * t * (3.0 - 2.0 * t);
}

/* ---- setup -------------------------------------------------------------- */

static void init_noise(OctaveNoise *n, PerlinNoise *oct, uint64_t seed,
                       uint64_t salt, int omin, int len)
{
    static const double amplitudes[4] = {1.0, 1.0, 1.0, 1.0};
    Xoroshiro xr;
    xSetSeed(&xr, seed ^ salt);
    xOctaveInit(n, &xr, oct, amplitudes, omin, len, -1);
}

void terrain_init(TerrainGen *tg, uint64_t seed, int mc)
{
    tg->seed = seed;
    setupGenerator(&tg->gen, mc, 0);
    applySeed(&tg->gen, DIM_OVERWORLD, seed);

    init_noise(&tg->hill,   tg->hill_oct,   seed, 0x68696C6C6E6F6973ULL, -7, 4);
    init_noise(&tg->ridge,  tg->ridge_oct,  seed, 0x72696467656E6F69ULL, -7, 3);
    init_noise(&tg->cheese, tg->cheese_oct, seed, 0x636865657365636BULL, -6, 2);
    init_noise(&tg->spag_a, tg->spag_a_oct, seed, 0x7370616768657441ULL, -6, 2);
    init_noise(&tg->spag_b, tg->spag_b_oct, seed, 0x7370616768657442ULL, -6, 2);
}

/* ---- climate & height --------------------------------------------------- */

/* (qx, qz) are quart (1:4) coordinates. */
static Climate sample_climate(const TerrainGen *tg, int qx, int qz, int64_t np[6])
{
    Climate cl;
    sampleBiomeNoise(&tg->gen.bn, np, qx, 0, qz, NULL, SAMPLE_NO_BIOME);
    cl.c = np[NP_CONTINENTALNESS] / 10000.0;
    cl.e = np[NP_EROSION] / 10000.0;
    cl.w = np[NP_WEIRDNESS] / 10000.0;
    cl.base = np[NP_DEPTH] / 10000.0 * 128.0;
    return cl;
}

double cb_column_height(const TerrainGen *tg, const Climate *cl, int x, int z)
{
    double pv = 1.0 - fabs(3.0 * fabs(cl->w) - 2.0);
    double inland = smooth(cl->c, -0.11, 0.3);
    double rugged = smooth(-cl->e, -0.2, 0.6);
    double amp = lerpd(inland, 4.0, lerpd(rugged, 4.0, 22.0));
    double h = cl->base + sampleOctave(&tg->hill, x, 0, z) * amp;

    double mountain = smooth(cl->c, 0.0, 0.35) * smooth(-cl->e, 0.25, 0.65)
                    * smooth(pv, 0.2, 0.9);
    if (mountain > 0.0) {
        h += mountain * fabs(sampleOctave(&tg->ridge, x, 0, z)) * 55.0;
    }

    /* rivers follow the zero line of weirdness, except through mountains */
    double riverness = (1.0 - smooth(fabs(cl->w), 0.02, 0.09))
                 * smooth(cl->c, -0.19, -0.11)
                 * smooth(cl->e, -0.45, -0.25);
    if (riverness > 0.0 && h > 57.0) {
        h = lerpd(riverness, h, 57.0);
    }
    return clampd(h, -48.0, 310.0);
}

int terrain_surface_height(const TerrainGen *tg, int x, int z)
{
    Climate q[5][5];
    int64_t np[6];
    int lx = x & 15, lz = z & 15;
    int ix = lx >> 2, iz = lz >> 2;
    int qx0 = (x - lx) >> 2, qz0 = (z - lz) >> 2;

    memset(q, 0, sizeof(q));
    for (int i = ix; i <= ix + 1; i++) {
        for (int k = iz; k <= iz + 1; k++) {
            q[i][k] = sample_climate(tg, qx0 + i, qz0 + k, np);
        }
    }
    Climate cl = cb_climate_lerp(&q[0][0], 5, lx, lz);
    return (int) floor(cb_column_height(tg, &cl, x, z));
}

int terrain_java_biome(const TerrainGen *tg, int x, int y, int z)
{
    return sampleBiomeNoise(&tg->gen.bn, NULL, x >> 2, y >> 2, z >> 2, NULL, 0);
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

static void fill_column(const TerrainGen *tg, uint8_t *col, int x, int z,
                        int height, int biome)
{
    CbSurface s = cb_surface_for(biome);
    int submerged = height < CB_SEA_LEVEL;

    for (int y = CB_MIN_Y; y <= height; y++) {
        uint8_t b = y < 0 ? CB_DEEPSLATE : CB_STONE;

        if (y >= height - s.depth) {
            if (submerged) {
                b = s.under_water;
            } else {
                b = y == height ? s.top : s.filler;
            }
        }
        if (s.top == CB_RED_SAND) {
            if (y < height - s.depth && y >= height - 24 && y >= 0) {
                /* terracotta bands */
                b = ((y + (int) (tg->seed & 15)) % 7) < 3 ? CB_ORANGE_TERRACOTTA
                                                           : CB_TERRACOTTA;
            }
        } else if (s.top == CB_SAND && s.depth == 4 && !submerged
                   && y < height - s.depth && y >= height - 8) {
            b = CB_SANDSTONE;
        }

        if (y == CB_MIN_Y
            || (y <= CB_BEDROCK_TOP && pos_hash(tg->seed, x, y, z) % 5 >= (uint64_t) (y - CB_MIN_Y))) {
            b = CB_BEDROCK;
        }
        col[y - CB_MIN_Y] = b;
    }

    for (int y = height + 1; y <= CB_SEA_LEVEL; y++) {
        col[y - CB_MIN_Y] = (s.cold && y == CB_SEA_LEVEL) ? CB_ICE : CB_WATER;
    }

    if (s.cold && height >= CB_SEA_LEVEL && s.top != CB_PACKED_ICE) {
        col[height + 1 - CB_MIN_Y] = CB_SNOW;
    }
}

/* ---- caves -------------------------------------------------------------- */

typedef struct {
    float cheese[5][5][CAVE_NY];
    float a[5][5][CAVE_NY];
    float b[5][5][CAVE_NY];
} CaveLattice;

static void sample_caves(const TerrainGen *tg, CaveLattice *lat, int bx, int bz, int ny)
{
    for (int i = 0; i < 5; i++) {
        for (int k = 0; k < 5; k++) {
            double x = bx + i * 4, z = bz + k * 4;
            for (int j = 0; j < ny; j++) {
                double y = CB_MIN_Y + j * 4;
                lat->cheese[i][k][j] = (float) sampleOctave(&tg->cheese, x, y * 1.6, z);
                lat->a[i][k][j] = (float) sampleOctave(&tg->spag_a, x, y * 1.3, z);
                lat->b[i][k][j] = (float) sampleOctave(&tg->spag_b, x, y * 1.3, z);
            }
        }
    }
}

static inline double trilerp(const float v[5][5][CAVE_NY], int ix, int iz, int j,
                             double fx, double fz, double fy)
{
#define EDGE(i, k) lerpd(fy, v[i][k][j], v[i][k][j + 1])
    return lerpd(fx, lerpd(fz, EDGE(ix, iz), EDGE(ix, iz + 1)),
                     lerpd(fz, EDGE(ix + 1, iz), EDGE(ix + 1, iz + 1)));
#undef EDGE
}

/* y must be in (CB_BEDROCK_TOP, height] */
static inline int under_water_lid(int y, int height, int near_water)
{
    /* keep a lid under oceans and rivers so no dry pockets open into water */
    return near_water && y > (height < CB_SEA_LEVEL ? height : CB_SEA_LEVEL) - 8;
}

static inline double cave_threshold(int y, int height)
{
    /* large caverns get rarer close to the surface */
    return 0.38 + (height - y < 24 ? (24 - (height - y)) * 0.015 : 0.0);
}

static void carve_column(const CaveLattice *lat, uint8_t *col, int x, int z,
                         int height, int near_water)
{
    int ix = x >> 2, iz = z >> 2;
    double fx = (x & 3) / 4.0, fz = (z & 3) / 4.0;

    for (int y = CB_BEDROCK_TOP + 1; y <= height; y++) {
        if (under_water_lid(y, height, near_water)) {
            break;
        }
        int j = (y - CB_MIN_Y) >> 2;
        double fy = ((y - CB_MIN_Y) & 3) / 4.0;

        int carve = trilerp(lat->cheese, ix, iz, j, fx, fz, fy) > cave_threshold(y, height);
        if (!carve) {
            double a = trilerp(lat->a, ix, iz, j, fx, fz, fy);
            double b = trilerp(lat->b, ix, iz, j, fx, fz, fy);
            carve = a * a + b * b < 0.0080;
        }
        if (carve) {
            col[y - CB_MIN_Y] = y <= LAVA_LEVEL ? CB_LAVA : CB_AIR;
        }
    }

    /* a snow layer must not float over a cave mouth */
    if (col[height - CB_MIN_Y] == CB_AIR && col[height + 1 - CB_MIN_Y] == CB_SNOW) {
        col[height + 1 - CB_MIN_Y] = CB_AIR;
    }
}

/* Same answer as carve_column() for one block anywhere in the world. */
int cb_is_carved(const TerrainGen *tg, int x, int y, int z, int height, int near_water)
{
    if (y <= CB_BEDROCK_TOP || y > height || under_water_lid(y, height, near_water)) {
        return 0;
    }
    const int x0 = x - (x & 3), z0 = z - (z & 3), y0 = y - ((y - CB_MIN_Y) & 3);
    const double fx = (x & 3) / 4.0, fz = (z & 3) / 4.0, fy = ((y - CB_MIN_Y) & 3) / 4.0;
    const OctaveNoise *noise[3] = {&tg->cheese, &tg->spag_a, &tg->spag_b};
    const double scale[3] = {1.6, 1.3, 1.3};
    double v[3];

    for (int n = 0; n < 3; n++) {
        double edge[2][2];
        for (int i = 0; i < 2; i++) {
            for (int k = 0; k < 2; k++) {
                double lo = (float) sampleOctave(noise[n], x0 + i * 4, y0 * scale[n], z0 + k * 4);
                double hi = (float) sampleOctave(noise[n], x0 + i * 4, (y0 + 4) * scale[n], z0 + k * 4);
                edge[i][k] = lerpd(fy, lo, hi);
            }
        }
        v[n] = lerpd(fx, lerpd(fz, edge[0][0], edge[0][1]), lerpd(fz, edge[1][0], edge[1][1]));
        if (n == 0 && v[0] > cave_threshold(y, height)) {
            return 1;
        }
    }
    return v[1] * v[1] + v[2] * v[2] < 0.0080;
}

/* ---- chunk -------------------------------------------------------------- */

void terrain_generate(const TerrainGen *tg, TerrainChunk *out, int chunk_x, int chunk_z)
{
    const int bx = chunk_x * 16, bz = chunk_z * 16;
    const int qx0 = chunk_x * 4, qz0 = chunk_z * 4;
    CbArea area;
    int64_t np[6];
    int heights[16][16];
    CaveLattice lat;

    area.bx = bx;
    area.bz = bz;

    /* 2D climate and surface biomes on the quart lattice, including a margin
     * for features rooted in neighbouring chunks; 3D biomes for the chunk */
    for (int i = 0; i < CB_LATTICE; i++) {
        for (int k = 0; k < CB_LATTICE; k++) {
            const int qi = i - CB_LATTICE_PAD, qk = k - CB_LATTICE_PAD;
            area.q[i][k] = sample_climate(tg, qx0 + qi, qz0 + qk, np);

            const int64_t depth0 = np[NP_DEPTH];
            uint64_t dat = 0;

            np[NP_DEPTH] = 0;
            area.biome[i][k] = climateToBiome(tg->gen.mc, (const uint64_t *) np, NULL);

            if (qi < 0 || qi >= 4 || qk < 0 || qk >= 4) {
                continue;
            }
            for (int j = 0; j < CB_BIOME_QY; j++) {
                int qy = CB_MIN_Y / 4 + j;
                /* one quart is 4 blocks: depth changes by 10000 * 4 / 128 */
                np[NP_DEPTH] = depth0 - (int64_t) (qy * 312.5);
                out->biomes[qi][qk][j] = (int16_t) climateToBiome(
                    tg->gen.mc, (const uint64_t *) np, &dat);
            }
        }
    }

    int max_height = CB_SEA_LEVEL;
    for (int x = 0; x < 16; x++) {
        for (int z = 0; z < 16; z++) {
            heights[x][z] = cb_area_height(tg, &area, x, z);
            if (heights[x][z] > max_height) {
                max_height = heights[x][z];
            }
        }
    }

    sample_caves(tg, &lat, bx, bz, (max_height - CB_MIN_Y) / 4 + 2);

    memset(out->blocks, CB_AIR, sizeof(out->blocks));
    for (int x = 0; x < 16; x++) {
        for (int z = 0; z < 16; z++) {
            uint8_t *col = out->blocks + CB_COLUMN_INDEX(x, z);
            int h = heights[x][z];
            fill_column(tg, col, bx + x, bz + z, h, cb_area_biome(&area, x, z));
            carve_column(&lat, col, x, z, h, cb_area_near_water(&area, x, z, h));
        }
    }

    cb_place_ores(tg, out, &area);
    cb_place_trees(tg, out, &area);
    cb_place_plants(tg, out, &area);
}
