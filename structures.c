#include <string.h>

#include "cubiomes/finders.h"
#include "cubiomes/features/overworld_fossil.h"
#include "structures.h"

/* reach: how far (in blocks, per axis) a structure may extend from the centre
 * of its start chunk; must cover the plugin's assembly limits */
static const struct {
    int kind;
    int dim;
    int reach;
    const char *name;
} CB_STRUCTURE_KINDS[] = {
    {Village,         DIM_OVERWORLD,  96, "village"},
    {Outpost,         DIM_OVERWORLD,  48, "pillager_outpost"},
    {Ancient_City,    DIM_OVERWORLD, 128, "ancient_city"},
    {Trail_Ruins,     DIM_OVERWORLD,  80, "trail_ruins"},
    {Mansion,         DIM_OVERWORLD,  96, "mansion"},
    {Igloo,           DIM_OVERWORLD,  32, "igloo"},
    {Shipwreck,       DIM_OVERWORLD,  48, "shipwreck"},
    {Ocean_Ruin,      DIM_OVERWORLD,  48, "ocean_ruin"},
    {Ruined_Portal,   DIM_OVERWORLD,  32, "ruined_portal"},
    {Desert_Pyramid,  DIM_OVERWORLD,  32, "desert_pyramid"},
    {Jungle_Temple,   DIM_OVERWORLD,  32, "jungle_temple"},
    {Swamp_Hut,       DIM_OVERWORLD,  32, "swamp_hut"},
    {Monument,        DIM_OVERWORLD,  48, "monument"},
    {Treasure,        DIM_OVERWORLD,  16, "buried_treasure"},
    {Mineshaft,       DIM_OVERWORLD,  96, "mineshaft"},
    {Desert_Well,     DIM_OVERWORLD,  16, "desert_well"},
    {Geode,           DIM_OVERWORLD,  16, "geode"},
    {Trial_Chambers,  DIM_OVERWORLD,  96, "trial_chambers"},
    {Abandoned_Camp,  DIM_OVERWORLD,  32, "abandoned_camp"},
    {Fortress,        DIM_NETHER,     96, "fortress"},
    {Bastion,         DIM_NETHER,     64, "bastion"},
    {Nether_Fossil,   DIM_NETHER,     16, "nether_fossil"},
    {Ruined_Portal_N, DIM_NETHER,     32, "ruined_portal_n"},
    {End_City,        DIM_END,        96, "end_city"},
    {End_Gateway,     DIM_END,        16, "end_gateway"},
    {End_Island,      DIM_END,        32, "end_island"},
};

static const struct {
    int kind;
    const char *name;
} CB_ALL_STRUCTURE_NAMES[] = {
    {Village,         "village"},
    {Outpost,         "pillager_outpost"},
    {Ancient_City,    "ancient_city"},
    {Trail_Ruins,     "trail_ruins"},
    {Mansion,         "mansion"},
    {Igloo,           "igloo"},
    {Shipwreck,       "shipwreck"},
    {Ocean_Ruin,      "ocean_ruin"},
    {Ruined_Portal,   "ruined_portal"},
    {Ruined_Portal_N, "ruined_portal_n"},
    {Desert_Pyramid,  "desert_pyramid"},
    {Jungle_Temple,   "jungle_temple"},
    {Swamp_Hut,       "swamp_hut"},
    {Monument,        "monument"},
    {Treasure,        "buried_treasure"},
    {Mineshaft,       "mineshaft"},
    {Desert_Well,     "desert_well"},
    {Geode,           "geode"},
    {Trial_Chambers,  "trial_chambers"},
    {Abandoned_Camp,  "abandoned_camp"},
    {Stronghold,      "stronghold"},
    {Fortress,        "fortress"},
    {Bastion,         "bastion"},
    {Nether_Fossil,   "nether_fossil"},
    {End_City,        "end_city"},
    {End_Gateway,     "end_gateway"},
    {End_Island,      "end_island"},
};

static inline int floor_div(int a, int b)
{
    return a / b - (a % b != 0 && (a ^ b) < 0);
}

int cb_find_structures(const TerrainGen *tg, int chunk_x, int chunk_z,
                       CbStructure out[CB_MAX_STRUCTURES])
{
    /* cubiomes does not take a const Generator, but for 1.18+ overworld
     * queries it only reads it; every PHP object owns its own anyway */
    Generator *g = (Generator *) &tg->tn.g;
    const int cx = chunk_x * 16 + 8, cz = chunk_z * 16 + 8;
    int count = 0;

    for (size_t i = 0; i < sizeof(CB_STRUCTURE_KINDS) / sizeof(*CB_STRUCTURE_KINDS); i++) {
        if (CB_STRUCTURE_KINDS[i].dim != tg->dim) {
            continue;
        }
        const int kind = CB_STRUCTURE_KINDS[i].kind;
        const int reach = CB_STRUCTURE_KINDS[i].reach + 8;
        StructureConfig sc;

        if (!getStructureConfig(kind, g->mc, &sc)) {
            continue;       /* does not exist in this version */
        }
        const int region = sc.regionSize * 16;
        /* start chunks sit at (region origin + offset), so only regions that
         * overlap the search window can contribute */
        for (int rx = floor_div(cx - reach - 8, region); rx <= floor_div(cx + reach - 8, region); rx++) {
            for (int rz = floor_div(cz - reach - 8, region); rz <= floor_div(cz + reach - 8, region); rz++) {
                Pos p;
                if (!getStructurePos(kind, g->mc, tg->seed, rx, rz, &p)) {
                    continue;
                }
                const int dx = p.x + 8 - cx, dz = p.z + 8 - cz;
                if (dx > reach || dx < -reach || dz > reach || dz < -reach
                    || !isViableStructurePos(kind, g, p.x, p.z, 0)
                    || (kind == End_City && !isViableEndCityTerrain(g, &tg->tn.sn, p.x, p.z))
                    || count >= CB_MAX_STRUCTURES) {
                    continue;
                }
                out[count++] = (CbStructure) {CB_STRUCTURE_KINDS[i].name, kind, p.x, p.z};
            }
        }
    }
    return count;
}

int cb_find_fossils(const TerrainGen *tg, int chunk_x, int chunk_z,
                    CbFossil out[CB_MAX_FOSSILS])
{
    static const struct { int type; const char *name; } kinds[2] = {
        {Coal_Fossil,    "coal_fossil"},
        {Diamond_Fossil, "diamond_fossil"},
    };
    int count = 0;

    for (int k = 0; k < 2; k++) {
        StructureSaltConfig ssconf;
        if (!getOverworldFossilSalt(kinds[k].type, tg->tn.g.mc, -1, &ssconf)) {
            continue;
        }
        for (int dx = -1; dx <= 1; dx++) {
            for (int dz = -1; dz <= 1; dz++) {
                FossilVariant v;
                if (!isViableOverworldFossil(chunk_x + dx, chunk_z + dz,
                                             kinds[k].type, &tg->tn, ssconf, &v)) {
                    continue;
                }
                if (count >= CB_MAX_FOSSILS) {
                    return count;
                }
                out[count++] = (CbFossil) {
                    .type = kinds[k].name,
                    .x = v.pos.x,
                    .y = v.pos.y,
                    .z = v.pos.z,
                    .rotation = v.rot,
                    .fossil_index = v.fossilIndex,
                    .sx = v.sx,
                    .sy = v.sy,
                    .sz = v.sz,
                    .num_ore_blocks = v.numOreBlocks,
                };
            }
        }
    }
    return count;
}

int cb_is_slime_chunk(uint64_t seed, int chunk_x, int chunk_z)
{
    return isSlimeChunk(seed, chunk_x, chunk_z);
}

int cb_structure_kind(const char *type)
{
    for (size_t i = 0; i < sizeof(CB_ALL_STRUCTURE_NAMES) / sizeof(*CB_ALL_STRUCTURE_NAMES); i++) {
        if (strcmp(type, CB_ALL_STRUCTURE_NAMES[i].name) == 0) {
            return CB_ALL_STRUCTURE_NAMES[i].kind;
        }
    }
    return -1;
}

int cb_get_structure_variant_ex(const TerrainGen *tg, const char *type,
                                int x, int z, StructureVariant *out, int *has_ghast)
{
    if (has_ghast) {
        *has_ghast = 0;
    }
    const int kind = cb_structure_kind(type);
    if (kind < 0) {
        return 0;
    }
    memset(out, 0, sizeof(*out));
    const int biome = terrain_java_biome(tg, x + 8, 64, z + 8);
    if (!getVariant(out, kind, tg->tn.g.mc, tg->seed, x, z, biome)) {
        return 0;
    }
    if (kind == Nether_Fossil && tg->dim == DIM_NETHER) {
        if (!isViableNetherFossilTerrain(x >> 4, z >> 4, out,
                                         (BlendedNoise *) &tg->tn.base3dNoise, tg->tn.g.mc)) {
            return 0;
        }
        if (has_ghast) {
            *has_ghast = netherFossilHasGhast(x >> 4, z >> 4, tg->seed, out);
        }
    }
    return 1;
}

int cb_get_structure_variant(const TerrainGen *tg, const char *type,
                             int x, int z, StructureVariant *out)
{
    return cb_get_structure_variant_ex(tg, type, x, z, out, NULL);
}

int cb_is_viable_end_city_terrain(const TerrainGen *tg, int x, int z)
{
    if (tg->dim != DIM_END) {
        return 0;
    }
    return isViableEndCityTerrain((Generator *) &tg->tn.g, &tg->tn.sn, x, z);
}

void cb_get_fixed_end_gateways(const TerrainGen *tg, Pos out[20])
{
    getFixedEndGateways(tg->tn.g.mc, tg->seed, out);
}

int cb_get_linked_end_gateway(const TerrainGen *tg, int src_x, int src_z,
                              Pos *chunk_out, Pos *pos_out)
{
    if (tg->dim != DIM_END) {
        return 0;
    }
    Pos src = {src_x, src_z};
    *chunk_out = getLinkedGatewayChunk(&tg->tn.g.en, &tg->tn.sn, tg->seed, src, NULL);
    *pos_out = getLinkedGatewayPos(&tg->tn.g.en, &tg->tn.sn, tg->seed, src);
    return 1;
}

void cb_get_village_houses(uint64_t seed, int chunk_x, int chunk_z, int out[HOUSE_NUM])
{
    getHouseList(out, seed, chunk_x, chunk_z);
}

int cb_get_structure_pieces(const TerrainGen *tg, const char *type,
                            int x, int z, Piece *out, int buf_cap, int limit)
{
    const int kind = cb_structure_kind(type);
    if (kind < 0 || limit <= 0 || buf_cap <= 0) {
        return 0;
    }
    const int biome = terrain_java_biome(tg, x + 8, 64, z + 8);
    StructureSaltConfig ssconf;
    memset(&ssconf, 0, sizeof(ssconf));
    if (!getStructureSaltConfig(kind, tg->tn.g.mc, biome, &ssconf)) {
        return 0;
    }
    StructureVariant sv;
    memset(&sv, 0, sizeof(sv));
    const int has_variant = getVariant(&sv, kind, tg->tn.g.mc, tg->seed, x, z, biome);
    if (!has_variant && (kind == Igloo || kind == Shipwreck || kind == Ocean_Ruin
                         || kind == Ruined_Portal || kind == Ruined_Portal_N
                         || kind == Bastion || kind == Abandoned_Camp)) {
        return 0;
    }
    if (kind == Igloo && sv.basement && sv.size + 2 > buf_cap) {
        return 0;
    }
    const int gen_limit = limit < buf_cap ? limit : buf_cap;
    memset(out, 0, sizeof(Piece) * (size_t) buf_cap);
    const int count = getStructurePieces(out, gen_limit, kind, ssconf, &sv,
                                         tg->tn.g.mc, tg->seed, x, z);
    if (count <= 0) {
        return 0;
    }
    return count < limit ? count : limit;
}

int cb_get_strongholds(const TerrainGen *tg, Pos *out, int limit)
{
    if (limit <= 0) {
        return 0;
    }
    if (limit > CB_MAX_STRONGHOLDS) {
        limit = CB_MAX_STRONGHOLDS;
    }
    StrongholdIter sh;
    initFirstStronghold(&sh, tg->tn.g.mc, tg->seed);
    int count = 0;
    while (count < limit && nextStronghold(&sh, &tg->tn.g) > 0) {
        out[count++] = sh.pos;
    }
    return count;
}
