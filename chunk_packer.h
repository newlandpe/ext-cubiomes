#ifndef CUBIOMES_CHUNK_PACKER_H
#define CUBIOMES_CHUNK_PACKER_H

#include "php.h"
#include "terrain_gen.h"

/*
 * Fills `return_value` with [array $blockSubChunks, array $biomeSubChunks],
 * both keyed by subchunk Y (-4..19), holding PalettedBlockArray objects.
 * Returns FAILURE with an exception pending on error.
 */
zend_result cb_pack_chunk(const TerrainChunk *chunk, const uint32_t *state_ids,
                          zval *return_value);

#endif
