<?php
/** Helpers shared by the CLI tests. */
declare(strict_types=1);

$failures = 0;

function check(bool $ok, string $what) : void{
	global $failures;
	echo ($ok ? "  ok   " : "  FAIL ") . $what . "\n";
	$failures += $ok ? 0 : 1;
}

function finish() : never{
	global $failures;
	echo $failures === 0 ? "\nALL TESTS PASSED\n" : "\n$failures FAILURE(S)\n";
	exit($failures === 0 ? 0 : 1);
}

function fingerprint(array $result) : string{
	$data = "";
	foreach($result as $set){
		foreach($set as $array){
			$data .= implode(",", $array->getPalette()) . ":" . $array->getWordArray() . ";";
		}
	}
	return hash("sha256", $data);
}

/** @return array<string, int> arbitrary, distinct fake state IDs for every key */
function blockMap() : array{
	$names = ["air", "stone", "deepslate", "bedrock", "water", "grass", "dirt", "sand", "gravel", "snow",
		"snow_block", "ice", "packed_ice", "lava", "sandstone", "red_sand", "terracotta",
		"orange_terracotta", "mycelium", "podzol", "mud", "calcite",
		"granite", "diorite", "andesite", "tuff", "clay", "infested_stone"];
	foreach(["coal", "iron", "gold", "diamond", "redstone", "lapis", "copper", "emerald"] as $ore){
		array_push($names, "{$ore}_ore", "deepslate_{$ore}_ore");
	}
	foreach(["oak", "birch", "spruce", "jungle", "acacia", "dark_oak", "cherry", "mangrove"] as $wood){
		array_push($names, "{$wood}_log", "{$wood}_leaves");
	}
	array_push($names, "short_grass", "fern", "poppy", "dandelion", "sugar_cane", "cactus", "dead_bush",
		"netherrack", "soul_sand", "soul_soil", "basalt", "blackstone",
		"crimson_nylium", "warped_nylium", "magma",
		"nether_quartz_ore", "nether_gold_ore", "ancient_debris", "end_stone");
	$map = [];
	foreach($names as $i => $n){
		$map[$n] = 1000 + $i * 7;
	}
	return $map;
}
