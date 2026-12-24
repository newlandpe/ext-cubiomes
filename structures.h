/*
 * Structure positions from cubiomes. Pure C, no Zend dependencies.
 */
#ifndef CUBIOMES_STRUCTURES_H
#define CUBIOMES_STRUCTURES_H

#include "terrain_gen.h"

/* Upper bound on the results for one chunk: every listed type has a region of
 * at least 20 chunks, so no type can contribute more than 4 entries. */
#define CB_MAX_STRUCTURES 64

typedef struct {
    const char *type;
    int kind;           /* cubiomes enum StructureType */
    int x, z;           /* block coordinates of the start chunk */
} CbStructure;

/*
 * Overworld structures whose start lies close enough to the chunk for their
 * blocks to reach into it (see CB_STRUCTURE_KINDS in structures.c).
 */
int cb_find_structures(const TerrainGen *tg, int chunk_x, int chunk_z,
                       CbStructure out[CB_MAX_STRUCTURES]);

#endif
