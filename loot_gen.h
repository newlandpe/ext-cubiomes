/*
 * Thread-safe wrapper around xpple/cubiomes built-in loot tables.
 * Pure C, no Zend dependencies. Call cb_loot_minit() once before threads start.
 */
#ifndef CUBIOMES_LOOT_GEN_H
#define CUBIOMES_LOOT_GEN_H

#include <stdint.h>

#include "cubiomes/loot/loot_table_context.h"

void cb_loot_minit(void);
const char *cb_enchantment_name(int ench);
const char *cb_mob_effect_name(int effect);
int cb_generate_loot(const char *table_name, uint64_t loot_seed, int mc,
                     const LootTableContext **out_ctx, LootTableState *out_state);

#endif
