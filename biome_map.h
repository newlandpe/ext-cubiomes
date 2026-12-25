/*
 * Java biome id (cubiomes enum BiomeID) -> Bedrock biome id
 * (pocketmine\data\bedrock\BiomeIds / BedrockData biome_id_map.json).
 */
#ifndef CUBIOMES_BIOME_MAP_H
#define CUBIOMES_BIOME_MAP_H

#include <stdint.h>
#include "cubiomes/biomes.h"

#define CB_BEDROCK_PLAINS 1

/* id 0 is a valid Bedrock biome (ocean), so entries store bedrock_id + 1 and
 * zero marks "unmapped". */
#define B(java, bedrock) [java] = (bedrock) + 1

static const uint16_t JAVA_TO_BEDROCK_BIOME[256] = {
    B(ocean, 0), B(plains, 1), B(desert, 2), B(mountains, 3), B(forest, 4),
    B(taiga, 5), B(swamp, 6), B(river, 7), B(nether_wastes, 8), B(the_end, 9),
    B(frozen_ocean, 46), B(frozen_river, 11), B(snowy_tundra, 12),
    B(snowy_mountains, 13), B(mushroom_fields, 14), B(mushroom_field_shore, 15),
    B(beach, 16), B(desert_hills, 17), B(wooded_hills, 18), B(taiga_hills, 19),
    B(mountain_edge, 20), B(jungle, 21), B(jungle_hills, 22), B(jungle_edge, 23),
    B(deep_ocean, 24), B(stone_shore, 25), B(snowy_beach, 26),
    B(birch_forest, 27), B(birch_forest_hills, 28), B(dark_forest, 29),
    B(snowy_taiga, 30), B(snowy_taiga_hills, 31), B(giant_tree_taiga, 32),
    B(giant_tree_taiga_hills, 33), B(wooded_mountains, 34), B(savanna, 35),
    B(savanna_plateau, 36), B(badlands, 37), B(wooded_badlands_plateau, 38),
    B(badlands_plateau, 39),
    /* the End: Bedrock only has a single the_end biome */
    B(small_end_islands, 9), B(end_midlands, 9), B(end_highlands, 9),
    B(end_barrens, 9),
    B(warm_ocean, 40), B(lukewarm_ocean, 42), B(cold_ocean, 44),
    B(deep_warm_ocean, 41), B(deep_lukewarm_ocean, 43), B(deep_cold_ocean, 45),
    B(deep_frozen_ocean, 47),
    /* Beta-only biomes have no Bedrock counterpart */
    B(seasonal_forest, 4), B(rainforest, 21), B(shrubland, 1),
    B(the_void, 1),
    B(sunflower_plains, 129), B(desert_lakes, 130), B(gravelly_mountains, 131),
    B(flower_forest, 132), B(taiga_mountains, 133), B(swamp_hills, 134),
    B(ice_spikes, 140), B(modified_jungle, 149), B(modified_jungle_edge, 151),
    B(tall_birch_forest, 155), B(tall_birch_hills, 156),
    B(dark_forest_hills, 157), B(snowy_taiga_mountains, 158),
    B(giant_spruce_taiga, 160), B(giant_spruce_taiga_hills, 161),
    B(modified_gravelly_mountains, 162), B(shattered_savanna, 163),
    B(shattered_savanna_plateau, 164), B(eroded_badlands, 165),
    B(modified_wooded_badlands_plateau, 166), B(modified_badlands_plateau, 167),
    B(bamboo_jungle, 48), B(bamboo_jungle_hills, 49),
    B(soul_sand_valley, 178), B(crimson_forest, 179), B(warped_forest, 180),
    B(basalt_deltas, 181),
    B(dripstone_caves, 188), B(lush_caves, 187),
    B(meadow, 186), B(grove, 185), B(snowy_slopes, 184), B(jagged_peaks, 182),
    B(frozen_peaks, 183), B(stony_peaks, 189),
    B(deep_dark, 190), B(mangrove_swamp, 191), B(cherry_grove, 192),
    B(pale_garden, 193),
    B(sulfur_caves, 188), B(dappled_forest, 4), B(ice_caves, 12),
};

#undef B

static inline uint32_t cb_bedrock_biome(int java_id)
{
    if (java_id < 0 || java_id > 255 || JAVA_TO_BEDROCK_BIOME[java_id] == 0) {
        return CB_BEDROCK_PLAINS;
    }
    return (uint32_t) JAVA_TO_BEDROCK_BIOME[java_id] - 1;
}

#endif
