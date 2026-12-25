#include <string.h>

#include "cubiomes/biomes.h"
#include "cubiomes/loot/loot_tables.h"
#include "loot_gen.h"

static const char *const CB_LOOT_TABLES[] = {
    "barrels/abandoned_camp_barrel",
    "chests/abandoned_camp_common_chest",
    "chests/abandoned_camp_secret_chest",
    "chests/abandoned_mineshaft",
    "chests/bastion_bridge",
    "chests/bastion_other",
    "chests/buried_treasure",
    "chests/desert_pyramid",
    "chests/end_city_treasure",
    "chests/igloo_chest",
    "chests/jungle_temple",
    "chests/jungle_temple_dispenser",
    "chests/nether_bridge",
    "chests/pillager_outpost",
    "chests/ruined_portal",
    "chests/shipwreck_map",
    "chests/shipwreck_supply",
    "chests/shipwreck_treasure",
    "chests/stronghold_corridor",
    "chests/stronghold_crossing",
    "chests/stronghold_library",
    "chests/trial_chambers/reward",
    "chests/trial_chambers/reward_common",
    "chests/trial_chambers/reward_ominous",
    "chests/trial_chambers/reward_ominous_common",
    "chests/trial_chambers/reward_ominous_rare",
    "chests/trial_chambers/reward_ominous_unique",
    "chests/trial_chambers/reward_rare",
    "chests/trial_chambers/reward_unique",
    "chests/underwater_ruin_big",
    "chests/underwater_ruin_small",
};

void cb_loot_minit(void)
{
    for (size_t i = 0; i < sizeof(CB_LOOT_TABLES) / sizeof(*CB_LOOT_TABLES); i++) {
        for (int mc = MC_1_13; mc <= MC_NEWEST; mc++) {
            const LootTableContext *ctx = NULL;
            init_loot_table_name(&ctx, CB_LOOT_TABLES[i], mc);
        }
    }
}

const char *cb_enchantment_name(int ench)
{
    switch (ench) {
        case PROTECTION:             return "protection";
        case FIRE_PROTECTION:        return "fire_protection";
        case BLAST_PROTECTION:       return "blast_protection";
        case PROJECTILE_PROTECTION:  return "projectile_protection";
        case RESPIRATION:            return "respiration";
        case AQUA_AFFINITY:          return "aqua_affinity";
        case THORNS:                 return "thorns";
        case SWIFT_SNEAK:            return "swift_sneak";
        case FEATHER_FALLING:        return "feather_falling";
        case DEPTH_STRIDER:          return "depth_strider";
        case FROST_WALKER:           return "frost_walker";
        case SOUL_SPEED:             return "soul_speed";
        case SHARPNESS:              return "sharpness";
        case SMITE:                  return "smite";
        case BANE_OF_ARTHROPODS:     return "bane_of_arthropods";
        case KNOCKBACK:              return "knockback";
        case FIRE_ASPECT:            return "fire_aspect";
        case LOOTING:                return "looting";
        case SWEEPING_EDGE:          return "sweeping_edge";
        case EFFICIENCY:             return "efficiency";
        case SILK_TOUCH:             return "silk_touch";
        case FORTUNE:                return "fortune";
        case LUCK_OF_THE_SEA:        return "luck_of_the_sea";
        case LURE:                   return "lure";
        case POWER:                  return "power";
        case PUNCH:                  return "punch";
        case FLAME:                  return "flame";
        case INFINITY_ENCHANTMENT:   return "infinity";
        case QUICK_CHARGE:           return "quick_charge";
        case MULTISHOT:              return "multishot";
        case PIERCING:               return "piercing";
        case IMPALING:               return "impaling";
        case RIPTIDE:                return "riptide";
        case LOYALTY:                return "loyalty";
        case CHANNELING:             return "channeling";
        case DENSITY:                return "density";
        case BREACH:                 return "breach";
        case WIND_BURST:             return "wind_burst";
        case MENDING:                return "mending";
        case UNBREAKING:             return "unbreaking";
        case CURSE_OF_VANISHING:     return "vanishing_curse";
        case CURSE_OF_BINDING:       return "binding_curse";
        case LUNGE:                  return "lunge";
        default:                     return "unknown";
    }
}

const char *cb_mob_effect_name(int effect)
{
    if (effect < 0 || effect >= EFFECT_NUM) {
        return NULL;
    }
    return MOB_EFFECTS[effect].effect_name;
}

int cb_generate_loot(const char *table_name, uint64_t loot_seed, int mc,
                     const LootTableContext **out_ctx, LootTableState *out_state)
{
    const char *name = table_name;
    if (strncmp(name, "minecraft:", 10) == 0) {
        name += 10;
    }
    if (!init_loot_table_name(out_ctx, name, mc) || *out_ctx == NULL) {
        return 0;
    }
    memset(out_state, 0, sizeof(*out_state));
    set_loot_prng_type(out_state, JAVA_RANDOM);
    set_loot_seed(out_state, loot_seed);
    generate_loot(*out_ctx, out_state);
    return 1;
}
