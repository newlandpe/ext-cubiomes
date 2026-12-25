#include "cubiomes/finders.h"
#include "cubiomes/features/overworld_fossil.h"
#include "structures.h"

/* reach: how far (in blocks, per axis) a structure may extend from the centre
 * of its start chunk; must cover the plugin's assembly limits */
static const struct {
    int kind;
    int reach;
    const char *name;
} CB_STRUCTURE_KINDS[] = {
    {Village,        96, "village"},
    {Outpost,        48, "pillager_outpost"},
    {Ancient_City,  128, "ancient_city"},
    {Trail_Ruins,    80, "trail_ruins"},
    {Mansion,        96, "mansion"},
    {Igloo,          32, "igloo"},
    {Shipwreck,      48, "shipwreck"},
    {Ocean_Ruin,     48, "ocean_ruin"},
    {Ruined_Portal,  32, "ruined_portal"},
    {Desert_Pyramid, 32, "desert_pyramid"},
    {Jungle_Temple,  32, "jungle_temple"},
    {Swamp_Hut,      32, "swamp_hut"},
    {Monument,       48, "monument"},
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
