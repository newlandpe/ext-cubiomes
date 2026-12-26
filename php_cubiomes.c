/*
 * cubiomes: native 1.18+ world generator for PocketMine-MP 5.
 *
 * Thread safety: there are no mutable globals. All generator state lives inside
 * the zend_object of Cubiomes\WorldGenerator, so each AsyncWorker that creates
 * its own instance is fully independent.
 */
#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <string.h>

#include "php.h"
#include "ext/standard/info.h"
#include "zend_exceptions.h"

#include "php_cubiomes.h"
#include "terrain_gen.h"
#include "chunk_packer.h"
#include "biome_map.h"
#include "structures.h"
#include "loot_gen.h"
#include "seed_finder.h"

/* generous bound: PocketMine worlds end far before this, and it keeps every
 * block coordinate inside int range */
#define CB_MAX_CHUNK (1 << 24)
#define CB_MAX_BLOCK (CB_MAX_CHUNK * 16)

static const char *const CB_BLOCK_KEYS[CB_BLOCK_COUNT] = {
    "air", "stone", "deepslate", "bedrock", "water", "grass", "dirt", "sand",
    "gravel", "snow", "snow_block", "ice", "packed_ice", "lava", "sandstone",
    "red_sand", "terracotta", "orange_terracotta", "mycelium", "podzol", "mud",
    "calcite", "granite", "diorite", "andesite", "tuff", "clay", "infested_stone",
    "coal_ore", "deepslate_coal_ore", "iron_ore", "deepslate_iron_ore",
    "gold_ore", "deepslate_gold_ore", "diamond_ore", "deepslate_diamond_ore",
    "redstone_ore", "deepslate_redstone_ore", "lapis_ore", "deepslate_lapis_ore",
    "copper_ore", "deepslate_copper_ore", "emerald_ore", "deepslate_emerald_ore",
    "oak_log", "oak_leaves", "birch_log", "birch_leaves", "spruce_log", "spruce_leaves",
    "jungle_log", "jungle_leaves", "acacia_log", "acacia_leaves",
    "dark_oak_log", "dark_oak_leaves", "cherry_log", "cherry_leaves",
    "mangrove_log", "mangrove_leaves",
    "short_grass", "fern", "poppy", "dandelion", "sugar_cane", "cactus", "dead_bush",
    "netherrack", "soul_sand", "soul_soil", "basalt", "blackstone",
    "crimson_nylium", "warped_nylium", "magma",
    "nether_quartz_ore", "nether_gold_ore", "ancient_debris", "end_stone",
};

/* fallback for each optional key; always refers to an earlier entry.
 * Unlisted keys fall back to air, which disables that tree or plant. */
static const uint8_t CB_FALLBACK[CB_BLOCK_COUNT] = {
    [CB_SNOW_BLOCK] = CB_SNOW,        [CB_ICE] = CB_WATER,
    [CB_PACKED_ICE] = CB_ICE,         [CB_LAVA] = CB_AIR,
    [CB_SANDSTONE] = CB_STONE,        [CB_RED_SAND] = CB_SAND,
    [CB_TERRACOTTA] = CB_STONE,       [CB_ORANGE_TERRACOTTA] = CB_TERRACOTTA,
    [CB_MYCELIUM] = CB_GRASS,         [CB_PODZOL] = CB_GRASS,
    [CB_MUD] = CB_DIRT,               [CB_CALCITE] = CB_STONE,
    [CB_GRANITE] = CB_STONE,          [CB_DIORITE] = CB_STONE,
    [CB_ANDESITE] = CB_STONE,         [CB_TUFF] = CB_DEEPSLATE,
    [CB_CLAY] = CB_DIRT,              [CB_INFESTED_STONE] = CB_STONE,
#define ORE(name) [CB_##name##_ORE] = CB_STONE, [CB_DEEPSLATE_##name##_ORE] = CB_DEEPSLATE
    ORE(COAL), ORE(IRON), ORE(GOLD), ORE(DIAMOND), ORE(REDSTONE), ORE(LAPIS),
    ORE(COPPER), ORE(EMERALD),
#undef ORE
    [CB_NETHERRACK] = CB_STONE,       [CB_SOUL_SAND] = CB_SAND,
    [CB_SOUL_SOIL] = CB_DIRT,         [CB_BASALT] = CB_DEEPSLATE,
    [CB_BLACKSTONE] = CB_DEEPSLATE,   [CB_CRIMSON_NYLIUM] = CB_NETHERRACK,
    [CB_WARPED_NYLIUM] = CB_NETHERRACK, [CB_MAGMA] = CB_NETHERRACK,
    [CB_NETHER_QUARTZ_ORE] = CB_NETHERRACK, [CB_NETHER_GOLD_ORE] = CB_NETHERRACK,
    [CB_ANCIENT_DEBRIS] = CB_NETHERRACK, [CB_END_STONE] = CB_STONE,
};

typedef struct {
    TerrainGen *terrain;              /* NULL until __construct succeeds */
    TerrainChunk *chunk;              /* scratch buffers, reused per call */
    uint32_t state_ids[CB_BLOCK_COUNT];
    zend_object std;                  /* must be last */
} cb_object;

static zend_object_handlers cb_handlers; /* written once in MINIT only */

static inline cb_object *cb_from_obj(zend_object *obj)
{
    return (cb_object *) ((char *) obj - XtOffsetOf(cb_object, std));
}

static zend_object *cb_create_object(zend_class_entry *ce)
{
    cb_object *self = zend_object_alloc(sizeof(cb_object), ce);
    memset(self, 0, XtOffsetOf(cb_object, std));
    zend_object_std_init(&self->std, ce);
    object_properties_init(&self->std, ce);
    self->std.handlers = &cb_handlers;
    return &self->std;
}

static void cb_free_object(zend_object *obj)
{
    cb_object *self = cb_from_obj(obj);
    if (self->terrain) {
        efree(self->terrain);
    }
    if (self->chunk) {
        efree(self->chunk);
    }
    zend_object_std_dtor(obj);
}

static cb_object *cb_get_initialized(zval *zv)
{
    cb_object *self = cb_from_obj(Z_OBJ_P(zv));
    if (self->terrain == NULL) {
        zend_throw_error(NULL, "Cubiomes\\WorldGenerator has not been constructed");
        return NULL;
    }
    return self;
}

static zend_result cb_read_block_map(HashTable *map, uint32_t *ids)
{
    zend_string *key;
    zval *value;
    bool given[CB_BLOCK_COUNT] = {0};

    ZEND_HASH_FOREACH_STR_KEY_VAL(map, key, value) {
        int kind = -1;
        for (int i = 0; key && i < CB_BLOCK_COUNT; i++) {
            if (zend_string_equals_cstr(key, CB_BLOCK_KEYS[i], strlen(CB_BLOCK_KEYS[i]))) {
                kind = i;
                break;
            }
        }
        if (kind < 0) {
            zend_argument_value_error(2, "contains unknown key \"%s\"",
                                      key ? ZSTR_VAL(key) : "(integer)");
            return FAILURE;
        }
        ZVAL_DEREF(value);
        if (Z_TYPE_P(value) != IS_LONG || Z_LVAL_P(value) < 0
            || (zend_ulong) Z_LVAL_P(value) > UINT32_MAX) {
            zend_argument_value_error(2, "key \"%s\" must be a block state ID (int 0..4294967295)",
                                      CB_BLOCK_KEYS[kind]);
            return FAILURE;
        }
        ids[kind] = (uint32_t) Z_LVAL_P(value);
        given[kind] = true;
    } ZEND_HASH_FOREACH_END();

    for (int i = 0; i < CB_BLOCK_COUNT; i++) {
        if (given[i]) {
            continue;
        }
        if (i < CB_REQUIRED_BLOCKS) {
            zend_argument_value_error(2, "is missing required key \"%s\"", CB_BLOCK_KEYS[i]);
            return FAILURE;
        }
        ids[i] = ids[CB_FALLBACK[i]];
    }
    return SUCCESS;
}

PHP_METHOD(Cubiomes_WorldGenerator, __construct)
{
    zend_long seed, mc = MC_1_21, dim = DIM_OVERWORLD, flags = 0;
    HashTable *map;

    ZEND_PARSE_PARAMETERS_START(2, 5)
        Z_PARAM_LONG(seed)
        Z_PARAM_ARRAY_HT(map)
        Z_PARAM_OPTIONAL
        Z_PARAM_LONG(mc)
        Z_PARAM_LONG(dim)
        Z_PARAM_LONG(flags)
    ZEND_PARSE_PARAMETERS_END();

    cb_object *self = cb_from_obj(Z_OBJ_P(ZEND_THIS));
    if (self->terrain) {
        zend_throw_error(NULL, "Cubiomes\\WorldGenerator is already constructed");
        RETURN_THROWS();
    }
    if (mc < MC_1_13 || mc > MC_NEWEST) {
        zend_argument_value_error(3, "must be between MC_1_13 (%d) and MC_NEWEST (%d)",
                                  (int) MC_1_13, (int) MC_NEWEST);
        RETURN_THROWS();
    }
    if (dim != DIM_OVERWORLD && dim != DIM_NETHER && dim != DIM_END) {
        zend_argument_value_error(4, "must be DIM_NETHER (%d), DIM_OVERWORLD (%d), or DIM_END (%d)",
                                  (int) DIM_NETHER, (int) DIM_OVERWORLD, (int) DIM_END);
        RETURN_THROWS();
    }
    if ((flags & ~(LARGE_BIOMES | FORCE_OCEAN_VARIANTS | CB_FLAG_NO_TREES)) != 0) {
        zend_argument_value_error(5, "contains unsupported generator flags");
        RETURN_THROWS();
    }
    if (cb_read_block_map(map, self->state_ids) == FAILURE) {
        RETURN_THROWS();
    }

    self->chunk = emalloc(sizeof(TerrainChunk));
    self->terrain = emalloc(sizeof(TerrainGen));
    memset(self->terrain, 0, sizeof(TerrainGen));
    terrain_init(self->terrain, (uint64_t) seed, (int) mc, (int) dim, (int) flags);
}

PHP_METHOD(Cubiomes_WorldGenerator, generateChunk)
{
    zend_long x, z;

    ZEND_PARSE_PARAMETERS_START(2, 2)
        Z_PARAM_LONG(x)
        Z_PARAM_LONG(z)
    ZEND_PARSE_PARAMETERS_END();

    cb_object *self = cb_get_initialized(ZEND_THIS);
    if (!self) {
        RETURN_THROWS();
    }
    if (x < -CB_MAX_CHUNK || x >= CB_MAX_CHUNK) {
        zend_argument_value_error(1, "is out of range");
        RETURN_THROWS();
    }
    if (z < -CB_MAX_CHUNK || z >= CB_MAX_CHUNK) {
        zend_argument_value_error(2, "is out of range");
        RETURN_THROWS();
    }

    terrain_generate(self->terrain, self->chunk, (int) x, (int) z);
    if (cb_pack_chunk(self->chunk, self->state_ids, return_value) == FAILURE) {
        RETURN_THROWS();
    }
}

PHP_METHOD(Cubiomes_WorldGenerator, getJavaBiomeAt)
{
    zend_long x, y, z;

    ZEND_PARSE_PARAMETERS_START(3, 3)
        Z_PARAM_LONG(x)
        Z_PARAM_LONG(y)
        Z_PARAM_LONG(z)
    ZEND_PARSE_PARAMETERS_END();

    cb_object *self = cb_get_initialized(ZEND_THIS);
    if (!self) {
        RETURN_THROWS();
    }
    if (x < -CB_MAX_BLOCK || x >= CB_MAX_BLOCK || z < -CB_MAX_BLOCK || z >= CB_MAX_BLOCK
        || y < self->terrain->min_y || y >= self->terrain->min_y + self->terrain->height) {
        zend_value_error("Coordinates are out of range");
        RETURN_THROWS();
    }
    RETURN_LONG(terrain_java_biome(self->terrain, (int) x, (int) y, (int) z));
}

PHP_METHOD(Cubiomes_WorldGenerator, getSurfaceHeight)
{
    zend_long x, z;

    ZEND_PARSE_PARAMETERS_START(2, 2)
        Z_PARAM_LONG(x)
        Z_PARAM_LONG(z)
    ZEND_PARSE_PARAMETERS_END();

    cb_object *self = cb_get_initialized(ZEND_THIS);
    if (!self) {
        RETURN_THROWS();
    }
    if (x < -CB_MAX_BLOCK || x >= CB_MAX_BLOCK || z < -CB_MAX_BLOCK || z >= CB_MAX_BLOCK) {
        zend_value_error("Coordinates are out of range");
        RETURN_THROWS();
    }
    RETURN_LONG(terrain_surface_height(self->terrain, (int) x, (int) z));
}

PHP_METHOD(Cubiomes_WorldGenerator, getStructuresForChunk)
{
    zend_long x, z;

    ZEND_PARSE_PARAMETERS_START(2, 2)
        Z_PARAM_LONG(x)
        Z_PARAM_LONG(z)
    ZEND_PARSE_PARAMETERS_END();

    cb_object *self = cb_get_initialized(ZEND_THIS);
    if (!self) {
        RETURN_THROWS();
    }
    if (x < -CB_MAX_CHUNK || x >= CB_MAX_CHUNK) {
        zend_argument_value_error(1, "is out of range");
        RETURN_THROWS();
    }
    if (z < -CB_MAX_CHUNK || z >= CB_MAX_CHUNK) {
        zend_argument_value_error(2, "is out of range");
        RETURN_THROWS();
    }

    CbStructure found[CB_MAX_STRUCTURES];
    const int count = cb_find_structures(self->terrain, (int) x, (int) z, found);

    array_init_size(return_value, count);
    for (int i = 0; i < count; i++) {
        zval entry;
        array_init_size(&entry, 3);
        add_assoc_string(&entry, "type", found[i].type);
        add_assoc_long(&entry, "x", found[i].x);
        add_assoc_long(&entry, "z", found[i].z);
        add_next_index_zval(return_value, &entry);
    }
}

PHP_METHOD(Cubiomes_WorldGenerator, getSpawn)
{
    ZEND_PARSE_PARAMETERS_NONE();

    cb_object *self = cb_get_initialized(ZEND_THIS);
    if (!self) {
        RETURN_THROWS();
    }
    int x, y, z;
    terrain_get_spawn(self->terrain, &x, &y, &z);
    array_init_size(return_value, 3);
    add_assoc_long(return_value, "x", x);
    add_assoc_long(return_value, "y", y);
    add_assoc_long(return_value, "z", z);
}

PHP_METHOD(Cubiomes_WorldGenerator, isSlimeChunk)
{
    zend_long x, z;

    ZEND_PARSE_PARAMETERS_START(2, 2)
        Z_PARAM_LONG(x)
        Z_PARAM_LONG(z)
    ZEND_PARSE_PARAMETERS_END();

    cb_object *self = cb_get_initialized(ZEND_THIS);
    if (!self) {
        RETURN_THROWS();
    }
    if (x < -CB_MAX_CHUNK || x >= CB_MAX_CHUNK) {
        zend_argument_value_error(1, "is out of range");
        RETURN_THROWS();
    }
    if (z < -CB_MAX_CHUNK || z >= CB_MAX_CHUNK) {
        zend_argument_value_error(2, "is out of range");
        RETURN_THROWS();
    }
    RETURN_BOOL(cb_is_slime_chunk(self->terrain->seed, (int) x, (int) z) != 0);
}

PHP_METHOD(Cubiomes_WorldGenerator, getFossilsForChunk)
{
    zend_long x, z;

    ZEND_PARSE_PARAMETERS_START(2, 2)
        Z_PARAM_LONG(x)
        Z_PARAM_LONG(z)
    ZEND_PARSE_PARAMETERS_END();

    cb_object *self = cb_get_initialized(ZEND_THIS);
    if (!self) {
        RETURN_THROWS();
    }
    if (x < -CB_MAX_CHUNK || x >= CB_MAX_CHUNK) {
        zend_argument_value_error(1, "is out of range");
        RETURN_THROWS();
    }
    if (z < -CB_MAX_CHUNK || z >= CB_MAX_CHUNK) {
        zend_argument_value_error(2, "is out of range");
        RETURN_THROWS();
    }

    CbFossil found[CB_MAX_FOSSILS];
    const int count = cb_find_fossils(self->terrain, (int) x, (int) z, found);

    array_init_size(return_value, count);
    for (int i = 0; i < count; i++) {
        zval entry;
        array_init_size(&entry, 10);
        add_assoc_string(&entry, "type", found[i].type);
        add_assoc_long(&entry, "x", found[i].x);
        add_assoc_long(&entry, "y", found[i].y);
        add_assoc_long(&entry, "z", found[i].z);
        add_assoc_long(&entry, "rotation", found[i].rotation);
        add_assoc_long(&entry, "fossilIndex", found[i].fossil_index);
        add_assoc_long(&entry, "sx", found[i].sx);
        add_assoc_long(&entry, "sy", found[i].sy);
        add_assoc_long(&entry, "sz", found[i].sz);
        add_assoc_long(&entry, "numOreBlocks", found[i].num_ore_blocks);
        add_next_index_zval(return_value, &entry);
    }
}

PHP_METHOD(Cubiomes_WorldGenerator, getStructureVariant)
{
    zend_string *type;
    zend_long x, z;

    ZEND_PARSE_PARAMETERS_START(3, 3)
        Z_PARAM_STR(type)
        Z_PARAM_LONG(x)
        Z_PARAM_LONG(z)
    ZEND_PARSE_PARAMETERS_END();

    cb_object *self = cb_get_initialized(ZEND_THIS);
    if (!self) {
        RETURN_THROWS();
    }
    if (x < -CB_MAX_BLOCK || x >= CB_MAX_BLOCK || z < -CB_MAX_BLOCK || z >= CB_MAX_BLOCK) {
        zend_value_error("Coordinates are out of range");
        RETURN_THROWS();
    }

    StructureVariant sv;
    int has_ghast = 0;
    if (!cb_get_structure_variant_ex(self->terrain, ZSTR_VAL(type), (int) x, (int) z, &sv, &has_ghast)) {
        RETURN_NULL();
    }
    array_init_size(return_value, 18);
    add_assoc_bool(return_value, "abandoned", sv.abandoned != 0);
    add_assoc_bool(return_value, "giant", sv.giant != 0);
    add_assoc_bool(return_value, "underground", sv.underground != 0);
    add_assoc_bool(return_value, "airpocket", sv.airpocket != 0);
    add_assoc_bool(return_value, "basement", sv.basement != 0);
    add_assoc_bool(return_value, "cracked", sv.cracked != 0);
    add_assoc_bool(return_value, "hasGhast", has_ghast != 0);
    add_assoc_long(return_value, "size", sv.size);
    add_assoc_long(return_value, "start", sv.start);
    add_assoc_long(return_value, "biome", sv.biome);
    add_assoc_long(return_value, "rotation", sv.rotation);
    add_assoc_bool(return_value, "mirror", sv.mirror != 0);
    add_assoc_long(return_value, "x", sv.x);
    add_assoc_long(return_value, "y", sv.y);
    add_assoc_long(return_value, "z", sv.z);
    add_assoc_long(return_value, "sx", sv.sx);
    add_assoc_long(return_value, "sy", sv.sy);
    add_assoc_long(return_value, "sz", sv.sz);
}

PHP_METHOD(Cubiomes_WorldGenerator, getStructurePieces)
{
    zend_string *type;
    zend_long x, z, max_pieces = 256;

    ZEND_PARSE_PARAMETERS_START(3, 4)
        Z_PARAM_STR(type)
        Z_PARAM_LONG(x)
        Z_PARAM_LONG(z)
        Z_PARAM_OPTIONAL
        Z_PARAM_LONG(max_pieces)
    ZEND_PARSE_PARAMETERS_END();

    cb_object *self = cb_get_initialized(ZEND_THIS);
    if (!self) {
        RETURN_THROWS();
    }
    if (x < -CB_MAX_BLOCK || x >= CB_MAX_BLOCK || z < -CB_MAX_BLOCK || z >= CB_MAX_BLOCK) {
        zend_value_error("Coordinates are out of range");
        RETURN_THROWS();
    }
    if (max_pieces < 1 || max_pieces > 4096) {
        zend_argument_value_error(4, "must be between 1 and 4096");
        RETURN_THROWS();
    }

    const int buf_cap = (int) max_pieces < 256 ? 256 : (int) max_pieces;
    Piece *pieces = ecalloc((size_t) buf_cap, sizeof(Piece));
    const int count = cb_get_structure_pieces(self->terrain, ZSTR_VAL(type),
                                              (int) x, (int) z, pieces,
                                              buf_cap, (int) max_pieces);
    array_init_size(return_value, count);
    for (int i = 0; i < count; i++) {
        const Piece *p = &pieces[i];
        zval entry, chests;
        array_init_size(&entry, 12);
        add_assoc_string(&entry, "name", p->name ? p->name : "");
        add_assoc_long(&entry, "x", p->pos.x);
        add_assoc_long(&entry, "y", p->pos.y);
        add_assoc_long(&entry, "z", p->pos.z);
        add_assoc_long(&entry, "bb0x", p->bb0.x);
        add_assoc_long(&entry, "bb0y", p->bb0.y);
        add_assoc_long(&entry, "bb0z", p->bb0.z);
        add_assoc_long(&entry, "bb1x", p->bb1.x);
        add_assoc_long(&entry, "bb1y", p->bb1.y);
        add_assoc_long(&entry, "bb1z", p->bb1.z);
        add_assoc_long(&entry, "rotation", p->rot);
        add_assoc_long(&entry, "type", p->type);
        add_assoc_long(&entry, "additionalData", p->additionalData);

        const int ccount = p->chestCount < 0 ? 0 : (p->chestCount > 4 ? 4 : p->chestCount);
        array_init_size(&chests, ccount);
        for (int c = 0; c < ccount; c++) {
            zval ce;
            array_init_size(&ce, 4);
            add_assoc_long(&ce, "x", p->chestPoses[c].x);
            add_assoc_long(&ce, "z", p->chestPoses[c].z);
            add_assoc_long(&ce, "lootSeed", (zend_long) p->lootSeeds[c]);
            add_assoc_string(&ce, "lootTable", p->lootTables[c] ? p->lootTables[c] : "");
            add_next_index_zval(&chests, &ce);
        }
        add_assoc_zval(&entry, "chests", &chests);
        add_next_index_zval(return_value, &entry);
    }
    efree(pieces);
}

PHP_METHOD(Cubiomes_WorldGenerator, getStrongholds)
{
    zend_long limit = CB_MAX_STRONGHOLDS;

    ZEND_PARSE_PARAMETERS_START(0, 1)
        Z_PARAM_OPTIONAL
        Z_PARAM_LONG(limit)
    ZEND_PARSE_PARAMETERS_END();

    cb_object *self = cb_get_initialized(ZEND_THIS);
    if (!self) {
        RETURN_THROWS();
    }
    if (limit < 1 || limit > CB_MAX_STRONGHOLDS) {
        zend_argument_value_error(1, "must be between 1 and %d", CB_MAX_STRONGHOLDS);
        RETURN_THROWS();
    }

    Pos found[CB_MAX_STRONGHOLDS];
    const int count = cb_get_strongholds(self->terrain, found, (int) limit);
    array_init_size(return_value, count);
    for (int i = 0; i < count; i++) {
        zval entry;
        array_init_size(&entry, 2);
        add_assoc_long(&entry, "x", found[i].x);
        add_assoc_long(&entry, "z", found[i].z);
        add_next_index_zval(return_value, &entry);
    }
}

PHP_METHOD(Cubiomes_WorldGenerator, isViableEndCityTerrain)
{
    zend_long x, z;

    ZEND_PARSE_PARAMETERS_START(2, 2)
        Z_PARAM_LONG(x)
        Z_PARAM_LONG(z)
    ZEND_PARSE_PARAMETERS_END();

    cb_object *self = cb_get_initialized(ZEND_THIS);
    if (!self) {
        RETURN_THROWS();
    }
    if (x < -CB_MAX_BLOCK || x >= CB_MAX_BLOCK || z < -CB_MAX_BLOCK || z >= CB_MAX_BLOCK) {
        zend_value_error("Coordinates are out of range");
        RETURN_THROWS();
    }
    RETURN_BOOL(cb_is_viable_end_city_terrain(self->terrain, (int) x, (int) z) != 0);
}

PHP_METHOD(Cubiomes_WorldGenerator, getFixedEndGateways)
{
    ZEND_PARSE_PARAMETERS_NONE();

    cb_object *self = cb_get_initialized(ZEND_THIS);
    if (!self) {
        RETURN_THROWS();
    }
    Pos gateways[20];
    cb_get_fixed_end_gateways(self->terrain, gateways);
    array_init_size(return_value, 20);
    for (int i = 0; i < 20; i++) {
        zval entry;
        array_init_size(&entry, 2);
        add_assoc_long(&entry, "x", gateways[i].x);
        add_assoc_long(&entry, "z", gateways[i].z);
        add_next_index_zval(return_value, &entry);
    }
}

PHP_METHOD(Cubiomes_WorldGenerator, getLinkedEndGateway)
{
    zend_long src_x, src_z;

    ZEND_PARSE_PARAMETERS_START(2, 2)
        Z_PARAM_LONG(src_x)
        Z_PARAM_LONG(src_z)
    ZEND_PARSE_PARAMETERS_END();

    cb_object *self = cb_get_initialized(ZEND_THIS);
    if (!self) {
        RETURN_THROWS();
    }
    if (src_x < -CB_MAX_BLOCK || src_x >= CB_MAX_BLOCK || src_z < -CB_MAX_BLOCK || src_z >= CB_MAX_BLOCK) {
        zend_value_error("Coordinates are out of range");
        RETURN_THROWS();
    }
    Pos chunk_out, pos_out;
    if (!cb_get_linked_end_gateway(self->terrain, (int) src_x, (int) src_z, &chunk_out, &pos_out)) {
        zend_value_error("getLinkedEndGateway() requires DIM_END");
        RETURN_THROWS();
    }
    array_init_size(return_value, 4);
    add_assoc_long(return_value, "chunkX", chunk_out.x);
    add_assoc_long(return_value, "chunkZ", chunk_out.z);
    add_assoc_long(return_value, "x", pos_out.x);
    add_assoc_long(return_value, "z", pos_out.z);
}

PHP_METHOD(Cubiomes_WorldGenerator, getVillageHouseList)
{
    zend_long cx, cz;

    ZEND_PARSE_PARAMETERS_START(2, 2)
        Z_PARAM_LONG(cx)
        Z_PARAM_LONG(cz)
    ZEND_PARSE_PARAMETERS_END();

    cb_object *self = cb_get_initialized(ZEND_THIS);
    if (!self) {
        RETURN_THROWS();
    }
    if (cx < -CB_MAX_CHUNK || cx >= CB_MAX_CHUNK || cz < -CB_MAX_CHUNK || cz >= CB_MAX_CHUNK) {
        zend_value_error("Chunk coordinates are out of range");
        RETURN_THROWS();
    }
    int houses[HOUSE_NUM];
    cb_get_village_houses(self->terrain->seed, (int) cx, (int) cz, houses);
    array_init_size(return_value, HOUSE_NUM);
    add_assoc_long(return_value, "small", houses[HouseSmall]);
    add_assoc_long(return_value, "church", houses[Church]);
    add_assoc_long(return_value, "library", houses[Library]);
    add_assoc_long(return_value, "woodHut", houses[WoodHut]);
    add_assoc_long(return_value, "butcher", houses[Butcher]);
    add_assoc_long(return_value, "farmLarge", houses[FarmLarge]);
    add_assoc_long(return_value, "farmSmall", houses[FarmSmall]);
    add_assoc_long(return_value, "blacksmith", houses[Blacksmith]);
    add_assoc_long(return_value, "large", houses[HouseLarge]);
}

PHP_METHOD(Cubiomes_WorldGenerator, generateLoot)
{
    zend_string *table;
    zend_long loot_seed, mc = MC_1_21;

    ZEND_PARSE_PARAMETERS_START(2, 3)
        Z_PARAM_STR(table)
        Z_PARAM_LONG(loot_seed)
        Z_PARAM_OPTIONAL
        Z_PARAM_LONG(mc)
    ZEND_PARSE_PARAMETERS_END();

    if (mc < MC_1_13 || mc > MC_NEWEST) {
        zend_argument_value_error(3, "must be between MC_1_13 (%d) and MC_NEWEST (%d)",
                                  (int) MC_1_13, (int) MC_NEWEST);
        RETURN_THROWS();
    }

    const LootTableContext *ctx = NULL;
    LootTableState state;
    if (!cb_generate_loot(ZSTR_VAL(table), (uint64_t) loot_seed, (int) mc, &ctx, &state)) {
        zend_argument_value_error(1, "unsupported loot table \"%s\" for version %d",
                                  ZSTR_VAL(table), (int) mc);
        RETURN_THROWS();
    }

    array_init_size(return_value, state.generated_item_count);
    for (int i = 0; i < state.generated_item_count; i++) {
        const ItemStack *item = &state.generated_items[i];
        const char *item_name = get_item_name(ctx, item->item);
        if (!item_name) {
            continue;
        }
        zval stack, enchs;
        array_init_size(&stack, 4);
        add_assoc_string(&stack, "item", item_name);
        add_assoc_long(&stack, "count", item->count);

        array_init_size(&enchs, item->enchantment_count);
        for (int e = 0; e < item->enchantment_count; e++) {
            zval ee;
            array_init_size(&ee, 2);
            add_assoc_string(&ee, "id", cb_enchantment_name(item->enchantments[e].enchantment));
            add_assoc_long(&ee, "level", item->enchantments[e].level);
            add_next_index_zval(&enchs, &ee);
        }
        add_assoc_zval(&stack, "enchantments", &enchs);

        const char *effect_name = cb_mob_effect_name(item->mob_effect.effect);
        if (effect_name != NULL) {
            zval eff;
            array_init_size(&eff, 2);
            add_assoc_string(&eff, "id", effect_name);
            add_assoc_long(&eff, "duration", item->mob_effect.duration);
            add_assoc_zval(&stack, "effect", &eff);
        } else {
            add_assoc_null(&stack, "effect");
        }
        add_next_index_zval(return_value, &stack);
    }
}

static zend_result cb_read_int_list(HashTable *ht, int *out, int max_len, int *out_len, uint32_t arg_num)
{
    zval *val;
    int count = 0;
    ZEND_HASH_FOREACH_VAL(ht, val) {
        if (count >= max_len) {
            zend_argument_value_error(arg_num, "must contain at most %d entries", max_len);
            return FAILURE;
        }
        ZVAL_DEREF(val);
        if (Z_TYPE_P(val) != IS_LONG) {
            zend_argument_value_error(arg_num, "must contain only integers");
            return FAILURE;
        }
        out[count++] = (int) Z_LVAL_P(val);
    } ZEND_HASH_FOREACH_END();
    *out_len = count;
    return SUCCESS;
}

PHP_METHOD(Cubiomes_WorldGenerator, isQuadBase)
{
    zend_string *type;
    zend_long seed, mc = MC_1_21, radius = 128;

    ZEND_PARSE_PARAMETERS_START(2, 4)
        Z_PARAM_STR(type)
        Z_PARAM_LONG(seed)
        Z_PARAM_OPTIONAL
        Z_PARAM_LONG(mc)
        Z_PARAM_LONG(radius)
    ZEND_PARSE_PARAMETERS_END();

    if (mc < MC_1_13 || mc > MC_NEWEST) {
        zend_argument_value_error(3, "must be between MC_1_13 (%d) and MC_NEWEST (%d)",
                                  (int) MC_1_13, (int) MC_NEWEST);
        RETURN_THROWS();
    }
    RETURN_DOUBLE((double) cb_is_quad_base(ZSTR_VAL(type), (uint64_t) seed, (int) mc, (int) radius));
}

PHP_METHOD(Cubiomes_WorldGenerator, getQuadHutConstellation)
{
    zend_long seed;

    ZEND_PARSE_PARAMETERS_START(1, 1)
        Z_PARAM_LONG(seed)
    ZEND_PARSE_PARAMETERS_END();

    RETURN_LONG(cb_get_quad_hut_cst((uint64_t) seed));
}

PHP_METHOD(Cubiomes_WorldGenerator, scanForQuads)
{
    zend_string *type;
    zend_long seed, reg_x, reg_z, reg_w, reg_h;
    zend_long mc = MC_1_21, radius = 128, limit = 64;

    ZEND_PARSE_PARAMETERS_START(6, 9)
        Z_PARAM_STR(type)
        Z_PARAM_LONG(seed)
        Z_PARAM_LONG(reg_x)
        Z_PARAM_LONG(reg_z)
        Z_PARAM_LONG(reg_w)
        Z_PARAM_LONG(reg_h)
        Z_PARAM_OPTIONAL
        Z_PARAM_LONG(mc)
        Z_PARAM_LONG(radius)
        Z_PARAM_LONG(limit)
    ZEND_PARSE_PARAMETERS_END();

    if (reg_w <= 0 || reg_h <= 0 || (int64_t) reg_w * reg_h > CB_MAX_QUAD_SCAN) {
        zend_value_error("Region area must be positive and at most %d regions", CB_MAX_QUAD_SCAN);
        RETURN_THROWS();
    }
    if (mc < MC_1_13 || mc > MC_NEWEST) {
        zend_argument_value_error(7, "must be between MC_1_13 (%d) and MC_NEWEST (%d)",
                                  (int) MC_1_13, (int) MC_NEWEST);
        RETURN_THROWS();
    }
    if (limit < 1 || limit > 256) {
        zend_argument_value_error(9, "must be between 1 and 256");
        RETURN_THROWS();
    }

    Pos *found = ecalloc((size_t) limit, sizeof(Pos));
    const int count = cb_scan_for_quads(ZSTR_VAL(type), (uint64_t) seed, (int) mc, (int) radius,
                                        (int) reg_x, (int) reg_z, (int) reg_w, (int) reg_h,
                                        found, (int) limit);
    if (count < 0) {
        efree(found);
        zend_argument_value_error(1, "unsupported structure type \"%s\" for quad scanning", ZSTR_VAL(type));
        RETURN_THROWS();
    }
    array_init_size(return_value, count);
    for (int i = 0; i < count; i++) {
        zval entry;
        array_init_size(&entry, 2);
        add_assoc_long(&entry, "regX", found[i].x);
        add_assoc_long(&entry, "regZ", found[i].z);
        add_next_index_zval(return_value, &entry);
    }
    efree(found);
}

PHP_METHOD(Cubiomes_WorldGenerator, getOptimalAfk)
{
    HashTable *positions;
    zend_long ax, ay, az;

    ZEND_PARSE_PARAMETERS_START(4, 4)
        Z_PARAM_ARRAY_HT(positions)
        Z_PARAM_LONG(ax)
        Z_PARAM_LONG(ay)
        Z_PARAM_LONG(az)
    ZEND_PARSE_PARAMETERS_END();

    if (zend_hash_num_elements(positions) != 4) {
        zend_argument_value_error(1, "must contain exactly 4 positions");
        RETURN_THROWS();
    }
    Pos p[4];
    int idx = 0;
    zval *entry;
    ZEND_HASH_FOREACH_VAL(positions, entry) {
        ZVAL_DEREF(entry);
        if (Z_TYPE_P(entry) != IS_ARRAY) {
            zend_argument_value_error(1, "each entry must be an array{x: int, z: int}");
            RETURN_THROWS();
        }
        zval *zx = zend_hash_str_find(Z_ARRVAL_P(entry), "x", 1);
        zval *zz = zend_hash_str_find(Z_ARRVAL_P(entry), "z", 1);
        if (!zx || !zz || Z_TYPE_P(zx) != IS_LONG || Z_TYPE_P(zz) != IS_LONG) {
            zend_argument_value_error(1, "each entry must contain integer keys \"x\" and \"z\"");
            RETURN_THROWS();
        }
        p[idx].x = (int) Z_LVAL_P(zx);
        p[idx].z = (int) Z_LVAL_P(zz);
        idx++;
    } ZEND_HASH_FOREACH_END();

    int spaces = 0;
    Pos afk = cb_get_optimal_afk(p, (int) ax, (int) ay, (int) az, &spaces);
    array_init_size(return_value, 3);
    add_assoc_long(return_value, "x", afk.x);
    add_assoc_long(return_value, "z", afk.z);
    add_assoc_long(return_value, "spaces", spaces);
}

PHP_METHOD(Cubiomes_WorldGenerator, checkForBiomes)
{
    zend_long x, z, w, h, scale = 4, y = 0;
    HashTable *req_ht, *exc_ht = NULL, *any_ht = NULL;

    ZEND_PARSE_PARAMETERS_START(5, 9)
        Z_PARAM_LONG(x)
        Z_PARAM_LONG(z)
        Z_PARAM_LONG(w)
        Z_PARAM_LONG(h)
        Z_PARAM_ARRAY_HT(req_ht)
        Z_PARAM_OPTIONAL
        Z_PARAM_ARRAY_HT_OR_NULL(exc_ht)
        Z_PARAM_ARRAY_HT_OR_NULL(any_ht)
        Z_PARAM_LONG(scale)
        Z_PARAM_LONG(y)
    ZEND_PARSE_PARAMETERS_END();

    cb_object *self = cb_get_initialized(ZEND_THIS);
    if (!self) {
        RETURN_THROWS();
    }
    if (w <= 0 || h <= 0 || w > 4096 || h > 4096) {
        zend_value_error("Area width and height must be between 1 and 4096");
        RETURN_THROWS();
    }
    if (scale != 1 && scale != 4 && scale != 16 && scale != 64 && scale != 256) {
        zend_argument_value_error(8, "must be one of 1, 4, 16, 64, 256");
        RETURN_THROWS();
    }

    int req[CB_MAX_BIOME_LIST], exc[CB_MAX_BIOME_LIST], any[CB_MAX_BIOME_LIST];
    int req_len = 0, exc_len = 0, any_len = 0;
    if (cb_read_int_list(req_ht, req, CB_MAX_BIOME_LIST, &req_len, 5) == FAILURE
        || (exc_ht && cb_read_int_list(exc_ht, exc, CB_MAX_BIOME_LIST, &exc_len, 6) == FAILURE)
        || (any_ht && cb_read_int_list(any_ht, any, CB_MAX_BIOME_LIST, &any_len, 7) == FAILURE)) {
        RETURN_THROWS();
    }

    RETURN_BOOL(cb_check_for_biomes(self->terrain, (int) x, (int) z, (int) w, (int) h,
                                    (int) scale, (int) y, req, req_len, exc, exc_len, any, any_len) != 0);
}

PHP_METHOD(Cubiomes_WorldGenerator, getBiomeCenters)
{
    zend_long x, z, w, h, biome_id, min_size = 1, tol = 1, limit = 64;

    ZEND_PARSE_PARAMETERS_START(5, 8)
        Z_PARAM_LONG(x)
        Z_PARAM_LONG(z)
        Z_PARAM_LONG(w)
        Z_PARAM_LONG(h)
        Z_PARAM_LONG(biome_id)
        Z_PARAM_OPTIONAL
        Z_PARAM_LONG(min_size)
        Z_PARAM_LONG(tol)
        Z_PARAM_LONG(limit)
    ZEND_PARSE_PARAMETERS_END();

    cb_object *self = cb_get_initialized(ZEND_THIS);
    if (!self) {
        RETURN_THROWS();
    }
    if (w <= 0 || h <= 0 || w > 1024 || h > 1024) {
        zend_value_error("Area width and height must be between 1 and 1024");
        RETURN_THROWS();
    }
    if (limit < 1 || limit > 256) {
        zend_argument_value_error(8, "must be between 1 and 256");
        RETURN_THROWS();
    }

    Pos *pos = ecalloc((size_t) limit, sizeof(Pos));
    int *siz = ecalloc((size_t) limit, sizeof(int));
    const int count = cb_get_biome_centers(self->terrain, (int) x, (int) z, (int) w, (int) h,
                                           (int) biome_id, (int) min_size, (int) tol,
                                           pos, siz, (int) limit);
    array_init_size(return_value, count);
    for (int i = 0; i < count; i++) {
        zval entry;
        array_init_size(&entry, 3);
        add_assoc_long(&entry, "x", pos[i].x);
        add_assoc_long(&entry, "z", pos[i].z);
        add_assoc_long(&entry, "size", siz[i]);
        add_next_index_zval(return_value, &entry);
    }
    efree(pos);
    efree(siz);
}

PHP_METHOD(Cubiomes_WorldGenerator, monteCarloBiomes)
{
    zend_long x, z, w, h, scale = 4, y = 0;
    HashTable *targets_ht;
    double coverage, confidence = 0.95;

    ZEND_PARSE_PARAMETERS_START(6, 9)
        Z_PARAM_LONG(x)
        Z_PARAM_LONG(z)
        Z_PARAM_LONG(w)
        Z_PARAM_LONG(h)
        Z_PARAM_ARRAY_HT(targets_ht)
        Z_PARAM_DOUBLE(coverage)
        Z_PARAM_OPTIONAL
        Z_PARAM_DOUBLE(confidence)
        Z_PARAM_LONG(scale)
        Z_PARAM_LONG(y)
    ZEND_PARSE_PARAMETERS_END();

    cb_object *self = cb_get_initialized(ZEND_THIS);
    if (!self) {
        RETURN_THROWS();
    }
    if (w <= 0 || h <= 0 || w > 4096 || h > 4096) {
        zend_value_error("Area width and height must be between 1 and 4096");
        RETURN_THROWS();
    }
    if (scale != 1 && scale != 4 && scale != 16 && scale != 64 && scale != 256) {
        zend_argument_value_error(8, "must be one of 1, 4, 16, 64, 256");
        RETURN_THROWS();
    }
    int targets[CB_MAX_BIOME_LIST];
    int target_len = 0;
    if (cb_read_int_list(targets_ht, targets, CB_MAX_BIOME_LIST, &target_len, 5) == FAILURE) {
        RETURN_THROWS();
    }
    RETURN_BOOL(cb_monte_carlo_biomes(self->terrain, (int) x, (int) z, (int) w, (int) h,
                                      (int) scale, (int) y, targets, target_len,
                                      coverage, confidence, self->terrain->seed ^ 0x9E3779B97F4A7C15ULL) != 0);
}

PHP_METHOD(Cubiomes_WorldGenerator, javaToBedrockBiome)
{
    zend_long id;

    ZEND_PARSE_PARAMETERS_START(1, 1)
        Z_PARAM_LONG(id)
    ZEND_PARSE_PARAMETERS_END();

    RETURN_LONG(cb_bedrock_biome(id < 0 || id > 255 ? -1 : (int) id));
}

ZEND_BEGIN_ARG_INFO_EX(arginfo_construct, 0, 0, 2)
    ZEND_ARG_TYPE_INFO(0, seed, IS_LONG, 0)
    ZEND_ARG_TYPE_INFO(0, blockStateMap, IS_ARRAY, 0)
    ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, mcVersion, IS_LONG, 0, "Cubiomes\\MC_1_21")
    ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, dimension, IS_LONG, 0, "Cubiomes\\DIM_OVERWORLD")
    ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, flags, IS_LONG, 0, "0")
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_generateChunk, 0, 2, IS_ARRAY, 0)
    ZEND_ARG_TYPE_INFO(0, chunkX, IS_LONG, 0)
    ZEND_ARG_TYPE_INFO(0, chunkZ, IS_LONG, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_getJavaBiomeAt, 0, 3, IS_LONG, 0)
    ZEND_ARG_TYPE_INFO(0, x, IS_LONG, 0)
    ZEND_ARG_TYPE_INFO(0, y, IS_LONG, 0)
    ZEND_ARG_TYPE_INFO(0, z, IS_LONG, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_getSurfaceHeight, 0, 2, IS_LONG, 0)
    ZEND_ARG_TYPE_INFO(0, x, IS_LONG, 0)
    ZEND_ARG_TYPE_INFO(0, z, IS_LONG, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_getStructuresForChunk, 0, 2, IS_ARRAY, 0)
    ZEND_ARG_TYPE_INFO(0, chunkX, IS_LONG, 0)
    ZEND_ARG_TYPE_INFO(0, chunkZ, IS_LONG, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_getSpawn, 0, 0, IS_ARRAY, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_isSlimeChunk, 0, 2, _IS_BOOL, 0)
    ZEND_ARG_TYPE_INFO(0, chunkX, IS_LONG, 0)
    ZEND_ARG_TYPE_INFO(0, chunkZ, IS_LONG, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_getFossilsForChunk, 0, 2, IS_ARRAY, 0)
    ZEND_ARG_TYPE_INFO(0, chunkX, IS_LONG, 0)
    ZEND_ARG_TYPE_INFO(0, chunkZ, IS_LONG, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_getStructureVariant, 0, 3, IS_ARRAY, 1)
    ZEND_ARG_TYPE_INFO(0, type, IS_STRING, 0)
    ZEND_ARG_TYPE_INFO(0, x, IS_LONG, 0)
    ZEND_ARG_TYPE_INFO(0, z, IS_LONG, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_getStructurePieces, 0, 3, IS_ARRAY, 0)
    ZEND_ARG_TYPE_INFO(0, type, IS_STRING, 0)
    ZEND_ARG_TYPE_INFO(0, x, IS_LONG, 0)
    ZEND_ARG_TYPE_INFO(0, z, IS_LONG, 0)
    ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, maxPieces, IS_LONG, 0, "256")
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_getStrongholds, 0, 0, IS_ARRAY, 0)
    ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, limit, IS_LONG, 0, "128")
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_isViableEndCityTerrain, 0, 2, _IS_BOOL, 0)
    ZEND_ARG_TYPE_INFO(0, x, IS_LONG, 0)
    ZEND_ARG_TYPE_INFO(0, z, IS_LONG, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_getFixedEndGateways, 0, 0, IS_ARRAY, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_getLinkedEndGateway, 0, 2, IS_ARRAY, 0)
    ZEND_ARG_TYPE_INFO(0, srcX, IS_LONG, 0)
    ZEND_ARG_TYPE_INFO(0, srcZ, IS_LONG, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_getVillageHouseList, 0, 2, IS_ARRAY, 0)
    ZEND_ARG_TYPE_INFO(0, chunkX, IS_LONG, 0)
    ZEND_ARG_TYPE_INFO(0, chunkZ, IS_LONG, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_generateLoot, 0, 2, IS_ARRAY, 0)
    ZEND_ARG_TYPE_INFO(0, lootTable, IS_STRING, 0)
    ZEND_ARG_TYPE_INFO(0, lootSeed, IS_LONG, 0)
    ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, mcVersion, IS_LONG, 0, "Cubiomes\\MC_1_21")
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_isQuadBase, 0, 2, IS_DOUBLE, 0)
    ZEND_ARG_TYPE_INFO(0, type, IS_STRING, 0)
    ZEND_ARG_TYPE_INFO(0, seed, IS_LONG, 0)
    ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, mcVersion, IS_LONG, 0, "Cubiomes\\MC_1_21")
    ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, radius, IS_LONG, 0, "128")
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_getQuadHutConstellation, 0, 1, IS_LONG, 0)
    ZEND_ARG_TYPE_INFO(0, seed, IS_LONG, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_scanForQuads, 0, 6, IS_ARRAY, 0)
    ZEND_ARG_TYPE_INFO(0, type, IS_STRING, 0)
    ZEND_ARG_TYPE_INFO(0, seed, IS_LONG, 0)
    ZEND_ARG_TYPE_INFO(0, regX, IS_LONG, 0)
    ZEND_ARG_TYPE_INFO(0, regZ, IS_LONG, 0)
    ZEND_ARG_TYPE_INFO(0, regW, IS_LONG, 0)
    ZEND_ARG_TYPE_INFO(0, regH, IS_LONG, 0)
    ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, mcVersion, IS_LONG, 0, "Cubiomes\\MC_1_21")
    ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, radius, IS_LONG, 0, "128")
    ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, limit, IS_LONG, 0, "64")
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_getOptimalAfk, 0, 4, IS_ARRAY, 0)
    ZEND_ARG_TYPE_INFO(0, positions, IS_ARRAY, 0)
    ZEND_ARG_TYPE_INFO(0, ax, IS_LONG, 0)
    ZEND_ARG_TYPE_INFO(0, ay, IS_LONG, 0)
    ZEND_ARG_TYPE_INFO(0, az, IS_LONG, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_checkForBiomes, 0, 5, _IS_BOOL, 0)
    ZEND_ARG_TYPE_INFO(0, x, IS_LONG, 0)
    ZEND_ARG_TYPE_INFO(0, z, IS_LONG, 0)
    ZEND_ARG_TYPE_INFO(0, w, IS_LONG, 0)
    ZEND_ARG_TYPE_INFO(0, h, IS_LONG, 0)
    ZEND_ARG_TYPE_INFO(0, required, IS_ARRAY, 0)
    ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, excluded, IS_ARRAY, 0, "[]")
    ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, matchAny, IS_ARRAY, 0, "[]")
    ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, scale, IS_LONG, 0, "4")
    ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, y, IS_LONG, 0, "0")
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_getBiomeCenters, 0, 5, IS_ARRAY, 0)
    ZEND_ARG_TYPE_INFO(0, x, IS_LONG, 0)
    ZEND_ARG_TYPE_INFO(0, z, IS_LONG, 0)
    ZEND_ARG_TYPE_INFO(0, w, IS_LONG, 0)
    ZEND_ARG_TYPE_INFO(0, h, IS_LONG, 0)
    ZEND_ARG_TYPE_INFO(0, biomeId, IS_LONG, 0)
    ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, minSize, IS_LONG, 0, "1")
    ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, tolerance, IS_LONG, 0, "1")
    ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, limit, IS_LONG, 0, "64")
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_monteCarloBiomes, 0, 6, _IS_BOOL, 0)
    ZEND_ARG_TYPE_INFO(0, x, IS_LONG, 0)
    ZEND_ARG_TYPE_INFO(0, z, IS_LONG, 0)
    ZEND_ARG_TYPE_INFO(0, w, IS_LONG, 0)
    ZEND_ARG_TYPE_INFO(0, h, IS_LONG, 0)
    ZEND_ARG_TYPE_INFO(0, targetBiomes, IS_ARRAY, 0)
    ZEND_ARG_TYPE_INFO(0, coverage, IS_DOUBLE, 0)
    ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, confidence, IS_DOUBLE, 0, "0.95")
    ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, scale, IS_LONG, 0, "4")
    ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, y, IS_LONG, 0, "0")
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_javaToBedrockBiome, 0, 1, IS_LONG, 0)
    ZEND_ARG_TYPE_INFO(0, javaBiomeId, IS_LONG, 0)
ZEND_END_ARG_INFO()

static const zend_function_entry cb_methods[] = {
    PHP_ME(Cubiomes_WorldGenerator, __construct, arginfo_construct, ZEND_ACC_PUBLIC)
    PHP_ME(Cubiomes_WorldGenerator, generateChunk, arginfo_generateChunk, ZEND_ACC_PUBLIC)
    PHP_ME(Cubiomes_WorldGenerator, getJavaBiomeAt, arginfo_getJavaBiomeAt, ZEND_ACC_PUBLIC)
    PHP_ME(Cubiomes_WorldGenerator, getSurfaceHeight, arginfo_getSurfaceHeight, ZEND_ACC_PUBLIC)
    PHP_ME(Cubiomes_WorldGenerator, getStructuresForChunk, arginfo_getStructuresForChunk, ZEND_ACC_PUBLIC)
    PHP_ME(Cubiomes_WorldGenerator, getSpawn, arginfo_getSpawn, ZEND_ACC_PUBLIC)
    PHP_ME(Cubiomes_WorldGenerator, isSlimeChunk, arginfo_isSlimeChunk, ZEND_ACC_PUBLIC)
    PHP_ME(Cubiomes_WorldGenerator, getFossilsForChunk, arginfo_getFossilsForChunk, ZEND_ACC_PUBLIC)
    PHP_ME(Cubiomes_WorldGenerator, getStructureVariant, arginfo_getStructureVariant, ZEND_ACC_PUBLIC)
    PHP_ME(Cubiomes_WorldGenerator, getStructurePieces, arginfo_getStructurePieces, ZEND_ACC_PUBLIC)
    PHP_ME(Cubiomes_WorldGenerator, getStrongholds, arginfo_getStrongholds, ZEND_ACC_PUBLIC)
    PHP_ME(Cubiomes_WorldGenerator, isViableEndCityTerrain, arginfo_isViableEndCityTerrain, ZEND_ACC_PUBLIC)
    PHP_ME(Cubiomes_WorldGenerator, getFixedEndGateways, arginfo_getFixedEndGateways, ZEND_ACC_PUBLIC)
    PHP_ME(Cubiomes_WorldGenerator, getLinkedEndGateway, arginfo_getLinkedEndGateway, ZEND_ACC_PUBLIC)
    PHP_ME(Cubiomes_WorldGenerator, getVillageHouseList, arginfo_getVillageHouseList, ZEND_ACC_PUBLIC)
    PHP_ME(Cubiomes_WorldGenerator, generateLoot, arginfo_generateLoot, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
    PHP_ME(Cubiomes_WorldGenerator, isQuadBase, arginfo_isQuadBase, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
    PHP_ME(Cubiomes_WorldGenerator, getQuadHutConstellation, arginfo_getQuadHutConstellation, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
    PHP_ME(Cubiomes_WorldGenerator, scanForQuads, arginfo_scanForQuads, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
    PHP_ME(Cubiomes_WorldGenerator, getOptimalAfk, arginfo_getOptimalAfk, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
    PHP_ME(Cubiomes_WorldGenerator, checkForBiomes, arginfo_checkForBiomes, ZEND_ACC_PUBLIC)
    PHP_ME(Cubiomes_WorldGenerator, getBiomeCenters, arginfo_getBiomeCenters, ZEND_ACC_PUBLIC)
    PHP_ME(Cubiomes_WorldGenerator, monteCarloBiomes, arginfo_monteCarloBiomes, ZEND_ACC_PUBLIC)
    PHP_ME(Cubiomes_WorldGenerator, javaToBedrockBiome, arginfo_javaToBedrockBiome, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
    PHP_FE_END
};

static PHP_MINIT_FUNCTION(cubiomes)
{
    static const struct { const char *name; int value; } versions[] = {
        {"MC_1_13", MC_1_13}, {"MC_1_14", MC_1_14}, {"MC_1_15", MC_1_15},
        {"MC_1_16_1", MC_1_16_1}, {"MC_1_16", MC_1_16}, {"MC_1_17", MC_1_17},
        {"MC_1_18", MC_1_18}, {"MC_1_19_2", MC_1_19_2}, {"MC_1_19", MC_1_19},
        {"MC_1_20", MC_1_20}, {"MC_1_21_1", MC_1_21_1}, {"MC_1_21_3", MC_1_21_3},
        {"MC_1_21_4", MC_1_21_4}, {"MC_1_21_5", MC_1_21_5}, {"MC_1_21_6", MC_1_21_6},
        {"MC_1_21_9", MC_1_21_9}, {"MC_1_21_11", MC_1_21_11}, {"MC_1_21", MC_1_21},
        {"MC_26_1", MC_26_1}, {"MC_26_2", MC_26_2}, {"MC_26_3", MC_26_3},
        {"MC_26_4", MC_26_4}, {"MC_NEWEST", MC_NEWEST},
        {"DIM_NETHER", DIM_NETHER}, {"DIM_OVERWORLD", DIM_OVERWORLD}, {"DIM_END", DIM_END},
        {"LARGE_BIOMES", LARGE_BIOMES}, {"FORCE_OCEAN_VARIANTS", FORCE_OCEAN_VARIANTS},
        {"NO_TREES", CB_FLAG_NO_TREES},
        {"CST_NONE", CST_NONE}, {"CST_IDEAL", CST_IDEAL}, {"CST_CLASSIC", CST_CLASSIC},
        {"CST_NORMAL", CST_NORMAL}, {"CST_BARELY", CST_BARELY},
    };
    zend_class_entry ce;

    INIT_NS_CLASS_ENTRY(ce, "Cubiomes", "WorldGenerator", cb_methods);
    zend_class_entry *cb_ce = zend_register_internal_class_ex(&ce, NULL);
    cb_ce->ce_flags |= ZEND_ACC_FINAL | ZEND_ACC_NOT_SERIALIZABLE | ZEND_ACC_NO_DYNAMIC_PROPERTIES;
    cb_ce->create_object = cb_create_object;

    memcpy(&cb_handlers, &std_object_handlers, sizeof(zend_object_handlers));
    cb_handlers.offset = XtOffsetOf(cb_object, std);
    cb_handlers.free_obj = cb_free_object;
    cb_handlers.clone_obj = NULL;

    for (size_t i = 0; i < sizeof(versions) / sizeof(*versions); i++) {
        char full[64];
        int len = snprintf(full, sizeof(full), "Cubiomes\\%s", versions[i].name);
        zend_register_long_constant(full, len, versions[i].value,
                                    CONST_PERSISTENT, module_number);
        zend_declare_class_constant_long(cb_ce, versions[i].name,
                                         strlen(versions[i].name), versions[i].value);
    }
    cb_loot_minit();
    return SUCCESS;
}

static PHP_MINFO_FUNCTION(cubiomes)
{
    php_info_print_table_start();
    php_info_print_table_row(2, "cubiomes support", "enabled");
    php_info_print_table_row(2, "version", PHP_CUBIOMES_VERSION);
    php_info_print_table_end();
}

static const zend_module_dep cb_deps[] = {
    ZEND_MOD_REQUIRED("chunkutils2")
    ZEND_MOD_END
};

zend_module_entry cubiomes_module_entry = {
    STANDARD_MODULE_HEADER_EX, NULL,
    cb_deps,
    "cubiomes",
    NULL,                       /* functions */
    PHP_MINIT(cubiomes),
    NULL,                       /* MSHUTDOWN */
    NULL,                       /* RINIT */
    NULL,                       /* RSHUTDOWN */
    PHP_MINFO(cubiomes),
    PHP_CUBIOMES_VERSION,
    STANDARD_MODULE_PROPERTIES
};

#ifdef COMPILE_DL_CUBIOMES
ZEND_GET_MODULE(cubiomes)
#endif
