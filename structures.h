/*
 * Structure positions from cubiomes. Pure C, no Zend dependencies.
 */
#ifndef CUBIOMES_STRUCTURES_H
#define CUBIOMES_STRUCTURES_H

#include "cubiomes/finders.h"
#include "terrain_gen.h"

/* Upper bound on the results for one chunk across all Overworld types. */
#define CB_MAX_STRUCTURES 128
#define CB_MAX_FOSSILS    18
#define CB_MAX_STRONGHOLDS 128

typedef struct {
    const char *type;
    int kind;           /* cubiomes enum StructureType */
    int x, z;           /* block coordinates of the start chunk */
} CbStructure;

typedef struct {
    const char *type;   /* "coal_fossil" or "diamond_fossil" */
    int x, y, z;
    int rotation;
    int fossil_index;   /* 0..3 spines, 4..7 skulls */
    int sx, sy, sz;
    int num_ore_blocks;
} CbFossil;

/*
 * Overworld structures whose start lies close enough to the chunk for their
 * blocks to reach into it (see CB_STRUCTURE_KINDS in structures.c).
 */
int cb_find_structures(const TerrainGen *tg, int chunk_x, int chunk_z,
                       CbStructure out[CB_MAX_STRUCTURES]);

int cb_find_fossils(const TerrainGen *tg, int chunk_x, int chunk_z,
                    CbFossil out[CB_MAX_FOSSILS]);

int cb_is_slime_chunk(uint64_t seed, int chunk_x, int chunk_z);

int cb_structure_kind(const char *type);

int cb_get_structure_variant(const TerrainGen *tg, const char *type,
                             int x, int z, StructureVariant *out);

int cb_get_structure_variant_ex(const TerrainGen *tg, const char *type,
                                int x, int z, StructureVariant *out, int *has_ghast);

int cb_is_viable_end_city_terrain(const TerrainGen *tg, int x, int z);

void cb_get_fixed_end_gateways(const TerrainGen *tg, Pos out[20]);

int cb_get_linked_end_gateway(const TerrainGen *tg, int src_x, int src_z,
                              Pos *chunk_out, Pos *pos_out);

void cb_get_village_houses(uint64_t seed, int chunk_x, int chunk_z, int out[HOUSE_NUM]);

int cb_get_structure_pieces(const TerrainGen *tg, const char *type,
                            int x, int z, Piece *out, int buf_cap, int limit);

int cb_get_strongholds(const TerrainGen *tg, Pos *out, int limit);

#endif
