/*
 * Structure positions from cubiomes. Pure C, no Zend dependencies.
 */
#ifndef CUBIOMES_STRUCTURES_H
#define CUBIOMES_STRUCTURES_H

#include "terrain_gen.h"

/* Upper bound on the results for one chunk: every listed type has a region of
 * at least 20 chunks, so no type can contribute more than 4 entries. */
#define CB_MAX_STRUCTURES 64
#define CB_MAX_FOSSILS    18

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

#endif
