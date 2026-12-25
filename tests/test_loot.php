<?php
/**
 * WorldGenerator::generateLoot().
 *
 *   php -n -d extension=chunkutils2 -d extension=./modules/cubiomes.so tests/test_loot.php
 */
declare(strict_types=1);

require __DIR__ . "/common.php";

use Cubiomes\WorldGenerator;

$tables = [
	"chests/buried_treasure",
	"chests/shipwreck_treasure",
	"chests/underwater_ruin_big",
	"chests/igloo_chest",
	"chests/stronghold_library",
	"chests/ruined_portal",
	"chests/abandoned_mineshaft",
];

$enchanted = 0;
foreach($tables as $table){
	$a = WorldGenerator::generateLoot($table, 123456789);
	$b = WorldGenerator::generateLoot($table, 123456789);
	check($a === $b && $a !== [], "$table deterministic with " . count($a) . " stack(s)");
	foreach($a as $stack){
		check(is_string($stack["item"]) && $stack["count"] > 0 && is_array($stack["enchantments"]),
			"valid stack in $table: {$stack["item"]} x{$stack["count"]}");
		$enchanted += count($stack["enchantments"]);
	}
}

$foundBook = false;
for($s = 1; $s <= 20 && !$foundBook; ++$s){
	foreach(WorldGenerator::generateLoot("chests/stronghold_library", $s) as $stack){
		if($stack["enchantments"] !== []){
			$e = $stack["enchantments"][0];
			$foundBook = is_string($e["id"]) && $e["id"] !== "unknown" && $e["level"] > 0;
			break;
		}
	}
}
check($foundBook, "enchanted loot decoded with valid id and level");

$foundPotionEffect = $foundStewEffect = $foundNullEffect = false;
for($s = 1; $s <= 30; ++$s){
	foreach(WorldGenerator::generateLoot("chests/buried_treasure", $s) as $stack){
		if($stack["effect"] === null){
			$foundNullEffect = true;
		}elseif($stack["item"] === "minecraft:potion"){
			$foundPotionEffect = is_string($stack["effect"]["id"]) && $stack["effect"]["duration"] > 0;
		}
	}
	foreach(WorldGenerator::generateLoot("chests/shipwreck_supply", $s) as $stack){
		if($stack["item"] === "minecraft:suspicious_stew" && $stack["effect"] !== null){
			$foundStewEffect = is_string($stack["effect"]["id"]) && $stack["effect"]["duration"] > 0;
		}
	}
}
check($foundNullEffect && $foundPotionEffect, "buried_treasure includes potion effect metadata and null for plain items");
check($foundStewEffect, "shipwreck_supply includes suspicious_stew effect metadata");

foreach([
	["chests/does_not_exist", 1, Cubiomes\MC_1_21],
	["chests/buried_treasure", 1, 9999],
] as $args){
	try{
		WorldGenerator::generateLoot(...$args);
		check(false, "invalid loot call rejected");
	}catch(ValueError){
		check(true, "invalid loot call rejected");
	}
}

$before = memory_get_usage();
for($i = 0; $i < 2000; ++$i){
	WorldGenerator::generateLoot("chests/buried_treasure", $i);
}
check(memory_get_usage() - $before < 4096, "no memory growth over 2000 loot calls");

finish();
