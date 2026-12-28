dnl config.m4 for ext/cubiomes

PHP_ARG_ENABLE([cubiomes],
  [whether to enable the cubiomes world generator],
  [AS_HELP_STRING([--enable-cubiomes], [Enable cubiomes world generator support])],
  [no])

if test "$PHP_CUBIOMES" != "no"; then
  PHP_ADD_LIBRARY(m, 1, CUBIOMES_SHARED_LIBADD)
  PHP_SUBST(CUBIOMES_SHARED_LIBADD)

  dnl -fwrapv is mandatory: cubiomes relies on wrapping signed overflow.
  dnl -fvisibility=hidden keeps cubiomes symbols from clashing with other modules.
  CUBIOMES_CFLAGS="-std=gnu11 -O3 -fwrapv -fvisibility=hidden"

  PHP_NEW_EXTENSION(cubiomes,
    php_cubiomes.c chunk_packer.c terrain_gen.c aquifer.c features.c structures.c loot_gen.c seed_finder.c \
    cubiomes/noise.c cubiomes/biomes.c cubiomes/layers.c \
    cubiomes/biomenoise.c cubiomes/generator.c cubiomes/finders.c cubiomes/quadbase.c \
    cubiomes/terrainnoise.c cubiomes/carver.c cubiomes/sin.c \
    cubiomes/xrms.c cubiomes/util.c \
    cubiomes/features/abandoned_camp.c cubiomes/features/end_city.c \
    cubiomes/features/fortress.c cubiomes/features/mineshaft.c \
    cubiomes/features/ocean_ruin.c cubiomes/features/ore.c \
    cubiomes/features/overworld_fossil.c cubiomes/features/stronghold.c \
    cubiomes/loot/cjson/cJSON.c cubiomes/loot/items.c cubiomes/loot/loot_functions.c \
    cubiomes/loot/loot_table_context.c cubiomes/loot/loot_table_parser.c cubiomes/loot/loot_tables.c \
    cubiomes/loot/loot_tables/barrels/abandoned_camp_barrel_26_3.c cubiomes/loot/loot_tables/chests/abandoned_camp_common_chest_26_3.c cubiomes/loot/loot_tables/chests/abandoned_camp_secret_chest_26_3.c \
    cubiomes/loot/loot_tables/chests/abandoned_mineshaft_1_13.c cubiomes/loot/loot_tables/chests/abandoned_mineshaft_1_17.c cubiomes/loot/loot_tables/chests/abandoned_mineshaft_1_21_1.c \
    cubiomes/loot/loot_tables/chests/abandoned_mineshaft_26_2.c cubiomes/loot/loot_tables/chests/bastion_bridge_1_16_1.c cubiomes/loot/loot_tables/chests/bastion_bridge_1_16_5.c \
    cubiomes/loot/loot_tables/chests/bastion_bridge_1_20.c cubiomes/loot/loot_tables/chests/bastion_other_1_16_1.c cubiomes/loot/loot_tables/chests/bastion_other_1_16_5.c \
    cubiomes/loot/loot_tables/chests/bastion_other_1_20.c cubiomes/loot/loot_tables/chests/bastion_other_1_21_1.c cubiomes/loot/loot_tables/chests/bastion_other_1_21_9.c \
    cubiomes/loot/loot_tables/chests/buried_treasure_1_13.c cubiomes/loot/loot_tables/chests/buried_treasure_1_18.c cubiomes/loot/loot_tables/chests/buried_treasure_1_21_11.c \
    cubiomes/loot/loot_tables/chests/desert_pyramid_1_13.c cubiomes/loot/loot_tables/chests/desert_pyramid_1_20.c cubiomes/loot/loot_tables/chests/desert_pyramid_1_21_11.c \
    cubiomes/loot/loot_tables/chests/desert_pyramid_1_21_6.c cubiomes/loot/loot_tables/chests/desert_pyramid_1_21_9.c cubiomes/loot/loot_tables/chests/end_city_treasure_1_13.c \
    cubiomes/loot/loot_tables/chests/end_city_treasure_1_20.c cubiomes/loot/loot_tables/chests/end_city_treasure_1_21_11.c cubiomes/loot/loot_tables/chests/end_city_treasure_1_21_9.c \
    cubiomes/loot/loot_tables/chests/igloo_chest_1_13.c cubiomes/loot/loot_tables/chests/igloo_chest_26_4.c cubiomes/loot/loot_tables/chests/jungle_temple_1_13.c \
    cubiomes/loot/loot_tables/chests/jungle_temple_1_14.c cubiomes/loot/loot_tables/chests/jungle_temple_1_20.c cubiomes/loot/loot_tables/chests/jungle_temple_1_21_11.c \
    cubiomes/loot/loot_tables/chests/jungle_temple_1_21_6.c cubiomes/loot/loot_tables/chests/jungle_temple_1_21_9.c cubiomes/loot/loot_tables/chests/jungle_temple_dispenser_1_13.c \
    cubiomes/loot/loot_tables/chests/nether_bridge_1_13.c cubiomes/loot/loot_tables/chests/nether_bridge_1_20.c cubiomes/loot/loot_tables/chests/nether_bridge_1_21_9.c \
    cubiomes/loot/loot_tables/chests/pillager_outpost_1_14.c cubiomes/loot/loot_tables/chests/pillager_outpost_1_19_2.c cubiomes/loot/loot_tables/chests/pillager_outpost_1_20.c \
    cubiomes/loot/loot_tables/chests/pillager_outpost_1_21_11.c cubiomes/loot/loot_tables/chests/ruined_portal_1_16_1.c cubiomes/loot/loot_tables/chests/ruined_portal_1_21_5.c \
    cubiomes/loot/loot_tables/chests/shipwreck_map_1_13.c cubiomes/loot/loot_tables/chests/shipwreck_map_1_18.c cubiomes/loot/loot_tables/chests/shipwreck_map_1_20.c \
    cubiomes/loot/loot_tables/chests/shipwreck_map_1_21_11.c cubiomes/loot/loot_tables/chests/shipwreck_supply_1_13.c cubiomes/loot/loot_tables/chests/shipwreck_supply_1_14.c \
    cubiomes/loot/loot_tables/chests/shipwreck_supply_1_17.c cubiomes/loot/loot_tables/chests/shipwreck_supply_1_20.c cubiomes/loot/loot_tables/chests/shipwreck_supply_1_21_11.c \
    cubiomes/loot/loot_tables/chests/shipwreck_treasure_1_13.c cubiomes/loot/loot_tables/chests/shipwreck_treasure_1_20.c cubiomes/loot/loot_tables/chests/shipwreck_treasure_1_21_11.c \
    cubiomes/loot/loot_tables/chests/stronghold_corridor_1_13.c cubiomes/loot/loot_tables/chests/stronghold_corridor_1_18.c cubiomes/loot/loot_tables/chests/stronghold_corridor_1_20.c \
    cubiomes/loot/loot_tables/chests/stronghold_corridor_1_21_6.c cubiomes/loot/loot_tables/chests/stronghold_corridor_1_21_9.c cubiomes/loot/loot_tables/chests/stronghold_crossing_1_13.c \
    cubiomes/loot/loot_tables/chests/stronghold_library_1_13.c cubiomes/loot/loot_tables/chests/stronghold_library_1_14.c cubiomes/loot/loot_tables/chests/stronghold_library_1_20.c \
    cubiomes/loot/loot_tables/chests/stronghold_library_1_21_1.c cubiomes/loot/loot_tables/chests/stronghold_library_1_21_11.c cubiomes/loot/loot_tables/chests/trial_chambers/reward_1_21_1.c \
    cubiomes/loot/loot_tables/chests/trial_chambers/reward_common_1_21_1.c cubiomes/loot/loot_tables/chests/trial_chambers/reward_ominous_1_21_1.c cubiomes/loot/loot_tables/chests/trial_chambers/reward_ominous_common_1_21_1.c \
    cubiomes/loot/loot_tables/chests/trial_chambers/reward_ominous_rare_1_21_1.c cubiomes/loot/loot_tables/chests/trial_chambers/reward_ominous_unique_1_21_1.c cubiomes/loot/loot_tables/chests/trial_chambers/reward_rare_1_21_1.c \
    cubiomes/loot/loot_tables/chests/trial_chambers/reward_unique_1_21_1.c cubiomes/loot/loot_tables/chests/underwater_ruin_big_1_13.c cubiomes/loot/loot_tables/chests/underwater_ruin_big_1_14.c \
    cubiomes/loot/loot_tables/chests/underwater_ruin_big_1_18.c cubiomes/loot/loot_tables/chests/underwater_ruin_big_1_21_1.c cubiomes/loot/loot_tables/chests/underwater_ruin_big_1_21_11.c \
    cubiomes/loot/loot_tables/chests/underwater_ruin_big_26_3.c cubiomes/loot/loot_tables/chests/underwater_ruin_small_1_13.c cubiomes/loot/loot_tables/chests/underwater_ruin_small_1_18.c \
    cubiomes/loot/loot_tables/chests/underwater_ruin_small_1_21_1.c cubiomes/loot/loot_tables/chests/underwater_ruin_small_1_21_11.c cubiomes/loot/loot_tables/chests/underwater_ruin_small_26_3.c,
    $ext_shared,, $CUBIOMES_CFLAGS)

  PHP_ADD_BUILD_DIR($ext_builddir/cubiomes)
  PHP_ADD_BUILD_DIR($ext_builddir/cubiomes/features)
  PHP_ADD_BUILD_DIR($ext_builddir/cubiomes/loot)
  PHP_ADD_BUILD_DIR($ext_builddir/cubiomes/loot/cjson)
  PHP_ADD_BUILD_DIR($ext_builddir/cubiomes/loot/loot_tables)
  PHP_ADD_BUILD_DIR($ext_builddir/cubiomes/loot/loot_tables/barrels)
  PHP_ADD_BUILD_DIR($ext_builddir/cubiomes/loot/loot_tables/chests)
  PHP_ADD_BUILD_DIR($ext_builddir/cubiomes/loot/loot_tables/chests/trial_chambers)
  PHP_ADD_EXTENSION_DEP(cubiomes, chunkutils2)
fi
