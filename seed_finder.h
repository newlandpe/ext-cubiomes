/*
 * Seed-finding helpers from xpple/cubiomes (quadbase, biome filters, centers).
 * Pure C, no Zend dependencies.
 */
#ifndef CUBIOMES_SEED_FINDER_H
#define CUBIOMES_SEED_FINDER_H

#include <stdint.h>

#include "cubiomes/finders.h"
#include "cubiomes/quadbase.h"
#include "terrain_gen.h"

#define CB_MAX_BIOME_LIST 64
#define CB_MAX_QUAD_SCAN  16384

float cb_is_quad_base(const char *type, uint64_t seed, int mc, int radius);
int cb_get_quad_hut_cst(uint64_t seed);
int cb_scan_for_quads(const char *type, uint64_t seed, int mc, int radius,
                      int reg_x, int reg_z, int reg_w, int reg_h,
                      Pos *out, int limit);
Pos cb_get_optimal_afk(Pos p[4], int ax, int ay, int az, int *spcnt);

int cb_check_for_biomes(const TerrainGen *tg, int x, int z, int w, int h,
                        int scale, int y,
                        const int *req, int req_len,
                        const int *exc, int exc_len,
                        const int *any, int any_len);

int cb_get_biome_centers(const TerrainGen *tg, int x, int z, int w, int h,
                         int biome_id, int min_size, int tol,
                         Pos *pos_out, int *siz_out, int limit);

int cb_monte_carlo_biomes(const TerrainGen *tg, int x, int z, int w, int h,
                          int scale, int y,
                          const int *targets, int target_len,
                          double coverage, double confidence, uint64_t rng_seed);

#endif
