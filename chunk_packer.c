/*
 * Packs generated data into pocketmine\world\format\PalettedBlockArray
 * (ext-chunkutils2) through PalettedBlockArray::fromData().
 *
 * Layout: entry index is (x << 8) | (z << 4) | y; entries are stored LSB first
 * in native-endian 32-bit words and never straddle a word boundary.
 */
#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <string.h>

#include "php.h"
#include "zend_exceptions.h"

#include "biome_map.h"
#include "chunk_packer.h"

#define ENTRIES 4096

typedef struct {
    uint32_t values[256];           /* big enough for blocks and biomes */
    uint32_t count;
} Palette;

static uint16_t palette_add(Palette *p, uint32_t value)
{
    for (uint32_t i = 0; i < p->count; i++) {
        if (p->values[i] == value) {
            return (uint16_t) i;
        }
    }
    p->values[p->count] = value;
    return (uint16_t) p->count++;
}

static uint32_t bits_for(uint32_t palette_size)
{
    static const uint8_t allowed[] = {0, 1, 2, 3, 4, 5, 6, 8, 16};
    size_t i = 0;
    while ((1u << allowed[i]) < palette_size) {
        i++;
    }
    return allowed[i];
}

static zend_string *pack_words(const uint16_t *indices, uint32_t bits)
{
    if (bits == 0) {
        return ZSTR_EMPTY_ALLOC();
    }
    const uint32_t per_word = 32 / bits;
    const uint32_t words = (ENTRIES + per_word - 1) / per_word;
    zend_string *str = zend_string_alloc(words * sizeof(uint32_t), 0);
    char *dst = ZSTR_VAL(str);

    for (uint32_t w = 0, i = 0; w < words; w++) {
        uint32_t word = 0;
        for (uint32_t n = 0; n < per_word && i < ENTRIES; n++, i++) {
            word |= (uint32_t) indices[i] << (n * bits);
        }
        memcpy(dst + w * sizeof(word), &word, sizeof(word));
    }
    ZSTR_VAL(str)[ZSTR_LEN(str)] = '\0';
    return str;
}

static zend_result add_paletted_array(zend_class_entry *ce, zend_function *from_data,
                                      zval *target, int sub_y,
                                      const uint16_t *indices, const Palette *palette)
{
    const uint32_t bits = bits_for(palette->count);
    zval params[3], result;

    ZVAL_LONG(&params[0], bits);
    ZVAL_STR(&params[1], pack_words(indices, bits));
    array_init_size(&params[2], palette->count);
    for (uint32_t i = 0; i < palette->count; i++) {
        add_next_index_long(&params[2], (zend_long) palette->values[i]);
    }

    ZVAL_UNDEF(&result);
    zend_call_known_function(from_data, NULL, ce, &result, 3, params, NULL);

    zval_ptr_dtor(&params[1]);
    zval_ptr_dtor(&params[2]);

    if (EG(exception) || Z_TYPE(result) != IS_OBJECT) {
        zval_ptr_dtor(&result);
        if (!EG(exception)) {
            zend_throw_error(NULL, "PalettedBlockArray::fromData() did not return an object");
        }
        return FAILURE;
    }
    zend_hash_index_add_new(Z_ARRVAL_P(target), (zend_ulong) (zend_long) sub_y, &result);
    return SUCCESS;
}

zend_result cb_pack_chunk(const TerrainChunk *chunk, const uint32_t *state_ids,
                          zval *return_value)
{
    zend_string *name = zend_string_init(ZEND_STRL("pocketmine\\world\\format\\PalettedBlockArray"), 0);
    /* looked up per call: class entries must not be cached across threads */
    zend_class_entry *ce = zend_lookup_class(name);
    zend_string_release(name);

    zend_function *from_data = ce == NULL ? NULL :
        zend_hash_str_find_ptr(&ce->function_table, ZEND_STRL("fromdata"));
    if (from_data == NULL) {
        if (!EG(exception)) {
            zend_throw_error(NULL, "PalettedBlockArray::fromData() is unavailable; is ext-chunkutils2 loaded?");
        }
        return FAILURE;
    }

    zval blocks, biomes;
    array_init_size(&blocks, chunk->subchunks);
    array_init_size(&biomes, chunk->subchunks);

    uint16_t indices[ENTRIES];
    Palette palette;

    for (int s = 0; s < chunk->subchunks; s++) {
        /* blocks: kinds sharing a state id collapse into one palette entry */
        int16_t slot[CB_BLOCK_COUNT];
        memset(slot, -1, sizeof(slot));
        palette.count = 0;

        for (int x = 0; x < 16; x++) {
            for (int z = 0; z < 16; z++) {
                const uint8_t *src = chunk->blocks + CB_COLUMN_INDEX(x, z) + s * 16;
                uint16_t *dst = indices + ((x << 8) | (z << 4));
                for (int y = 0; y < 16; y++) {
                    const uint8_t kind = src[y];
                    if (slot[kind] < 0) {
                        slot[kind] = (int16_t) palette_add(&palette, state_ids[kind]);
                    }
                    dst[y] = (uint16_t) slot[kind];
                }
            }
        }
        if (add_paletted_array(ce, from_data, &blocks, chunk->min_suby + s, indices, &palette) == FAILURE) {
            goto failure;
        }

        /* biomes: exact 3D Voronoi 1:4 -> 1:1 zoom matching vanilla */
        const int qy_base = s * 4;
        const int16_t first = chunk->biomes[0][0][qy_base];
        int uniform = 1;
        for (int ix = 0; ix < CB_BIOME_XZ && uniform; ix++) {
            for (int iz = 0; iz < CB_BIOME_XZ && uniform; iz++) {
                for (int iy = 0; iy < 6; iy++) {
                    if (chunk->biomes[ix][iz][qy_base + iy] != first) {
                        uniform = 0;
                        break;
                    }
                }
            }
        }
        if (uniform) {
            palette.count = 1;
            palette.values[0] = cb_bedrock_biome(first);
        } else {
            const int qx0 = chunk->bx >> 2, qz0 = chunk->bz >> 2;
            const int y0 = chunk->min_y + s * 16;
            const int min_qy = chunk->min_y / 4;
            palette.count = 0;
            for (int ox = 0; ox < 5; ox++) {
                const int x_lo = ox == 0 ? 0 : ox * 4 - 2;
                const int x_hi = ox == 4 ? 15 : ox * 4 + 1;
                for (int oz = 0; oz < 5; oz++) {
                    const int z_lo = oz == 0 ? 0 : oz * 4 - 2;
                    const int z_hi = oz == 4 ? 15 : oz * 4 + 1;
                    for (int oy = 0; oy < 5; oy++) {
                        const int y_lo = oy == 0 ? 0 : oy * 4 - 2;
                        const int y_hi = oy == 4 ? 15 : oy * 4 + 1;
                        const int16_t b000 = chunk->biomes[ox][oz][qy_base + oy];
                        int same = 1;
                        for (int dx = 0; dx < 2 && same; dx++) {
                            for (int dz = 0; dz < 2 && same; dz++) {
                                for (int dy = 0; dy < 2; dy++) {
                                    if (chunk->biomes[ox + dx][oz + dz][qy_base + oy + dy] != b000) {
                                        same = 0;
                                        break;
                                    }
                                }
                            }
                        }
                        if (same) {
                            const uint16_t idx = palette_add(&palette, cb_bedrock_biome(b000));
                            for (int x = x_lo; x <= x_hi; x++) {
                                for (int z = z_lo; z <= z_hi; z++) {
                                    for (int y = y_lo; y <= y_hi; y++) {
                                        indices[(x << 8) | (z << 4) | y] = idx;
                                    }
                                }
                            }
                        } else {
                            for (int x = x_lo; x <= x_hi; x++) {
                                for (int z = z_lo; z <= z_hi; z++) {
                                    for (int y = y_lo; y <= y_hi; y++) {
                                        int x4, y4, z4;
                                        voronoiAccess3D(chunk->biome_sha,
                                            chunk->bx + x, y0 + y, chunk->bz + z,
                                            &x4, &y4, &z4);
                                        const int16_t b = chunk->biomes[x4 - qx0 + 1][z4 - qz0 + 1][y4 - min_qy + 1];
                                        indices[(x << 8) | (z << 4) | y] = palette_add(&palette, cb_bedrock_biome(b));
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
        if (add_paletted_array(ce, from_data, &biomes, chunk->min_suby + s, indices, &palette) == FAILURE) {
            goto failure;
        }
    }

    array_init_size(return_value, 2);
    add_next_index_zval(return_value, &blocks);
    add_next_index_zval(return_value, &biomes);
    return SUCCESS;

failure:
    zval_ptr_dtor(&blocks);
    zval_ptr_dtor(&biomes);
    return FAILURE;
}
