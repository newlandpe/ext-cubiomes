#include <stdlib.h>
#include <string.h>

#include "seed_finder.h"
#include "structures.h"

static int cb_quad_supported(int kind)
{
    switch (kind) {
        case Swamp_Hut:
        case Feature:
        case Desert_Pyramid:
        case Jungle_Pyramid:
        case Igloo:
        case Village:
        case Outpost:
        case Monument:
        case End_City:
        case Mansion:
        case Fortress:
        case Bastion:
        case Ancient_City:
        case Trail_Ruins:
        case Trial_Chambers:
        case Abandoned_Camp:
        case Ocean_Ruin:
        case Shipwreck:
        case Ruined_Portal:
        case Ruined_Portal_N:
            return 1;
        default:
            return 0;
    }
}

float cb_is_quad_base(const char *type, uint64_t seed, int mc, int radius)
{
    const int kind = cb_structure_kind(type);
    if (kind < 0 || !cb_quad_supported(kind) || radius <= 0) {
        return -1.0f;
    }
    StructureConfig sconf;
    if (!getStructureConfig(kind, mc, &sconf)) {
        return -1.0f;
    }
    return isQuadBase(sconf, seed, radius);
}

int cb_get_quad_hut_cst(uint64_t seed)
{
    return getQuadHutCst(seed);
}

int cb_scan_for_quads(const char *type, uint64_t seed, int mc, int radius,
                      int reg_x, int reg_z, int reg_w, int reg_h,
                      Pos *out, int limit)
{
    if (limit <= 0 || radius <= 0 || reg_w <= 0 || reg_h <= 0) {
        return 0;
    }
    if ((int64_t) reg_w * reg_h > CB_MAX_QUAD_SCAN) {
        return -1;
    }
    const int kind = cb_structure_kind(type);
    if (kind < 0 || !cb_quad_supported(kind)) {
        return -1;
    }
    StructureConfig sconf;
    if (!getStructureConfig(kind, mc, &sconf)) {
        return -1;
    }
    if (kind == Swamp_Hut && radius == 128 && sconf.regionSize == 32 && sconf.chunkRange == 24) {
        return scanForQuads(sconf, radius, seed, low20QuadHutBarely, 20, sconf.salt,
                            reg_x, reg_z, reg_w, reg_h, out, limit);
    }

    int count = 0;
    for (int rz = reg_z; rz < reg_z + reg_h && count < limit; rz++) {
        for (int rx = reg_x; rx < reg_x + reg_w && count < limit; rx++) {
            uint64_t shifted = moveStructure(seed, -rx, -rz);
            if (isQuadBase(sconf, shifted, radius) > 0.0f) {
                out[count++] = (Pos) {rx, rz};
            }
        }
    }
    return count;
}

Pos cb_get_optimal_afk(Pos p[4], int ax, int ay, int az, int *spcnt)
{
    return getOptimalAfk(p, ax, ay, az, spcnt);
}

int cb_check_for_biomes(const TerrainGen *tg, int x, int z, int w, int h,
                        int scale, int y,
                        const int *req, int req_len,
                        const int *exc, int exc_len,
                        const int *any, int any_len)
{
    Generator g;
    setupGenerator(&g, tg->tn.g.mc, tg->flags);

    BiomeFilter bf;
    setupBiomeFilter(&bf, tg->tn.g.mc, 0,
                     req_len > 0 ? req : NULL, req_len,
                     exc_len > 0 ? exc : NULL, exc_len,
                     any_len > 0 ? any : NULL, any_len);

    Range r = {scale, x, z, w, h, y, 1};
    return checkForBiomes(&g, NULL, r, tg->dim, tg->seed, &bf, NULL) > 0;
}

int cb_get_biome_centers(const TerrainGen *tg, int x, int z, int w, int h,
                         int biome_id, int min_size, int tol,
                         Pos *pos_out, int *siz_out, int limit)
{
    if (limit <= 0) {
        return 0;
    }
    Generator g;
    setupGenerator(&g, tg->tn.g.mc, tg->flags);
    applySeed(&g, tg->dim, tg->seed);
    Range r = {4, x, z, w, h, 0, 1};
    return getBiomeCenters(pos_out, siz_out, limit, &g, r, biome_id, min_size, tol, NULL);
}

typedef struct {
    const int *targets;
    int target_len;
} CbMonteCarloCtx;

static int cb_mc_eval(Generator *g, int scale, int x, int y, int z, void *data)
{
    const CbMonteCarloCtx *ctx = (const CbMonteCarloCtx *) data;
    const int id = getBiomeAt(g, scale, x, y, z);
    for (int i = 0; i < ctx->target_len; i++) {
        if (ctx->targets[i] == id) {
            return 1;
        }
    }
    return 0;
}

int cb_monte_carlo_biomes(const TerrainGen *tg, int x, int z, int w, int h,
                          int scale, int y,
                          const int *targets, int target_len,
                          double coverage, double confidence, uint64_t rng_seed)
{
    if (target_len <= 0) {
        return 0;
    }
    Generator g;
    setupGenerator(&g, tg->tn.g.mc, tg->flags);
    applySeed(&g, tg->dim, tg->seed);

    Range r = {scale, x, z, w, h, y, 1};
    uint64_t rng = 0;
    setSeed(&rng, rng_seed);
    CbMonteCarloCtx ctx = {targets, target_len};
    return monteCarloBiomes(&g, r, &rng, coverage, confidence, cb_mc_eval, &ctx) != 0;
}
