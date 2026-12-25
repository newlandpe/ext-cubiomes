<?php
/**
 * getStructuresForChunk().
 *
 *   php -d extension=./modules/cubiomes.so tests/test_structures.php
 */
declare(strict_types=1);

require __DIR__ . "/common.php";

use Cubiomes\WorldGenerator;

$map = blockMap();
$gen = new WorldGenerator(12345, $map);

$start = hrtime(true);
$seen = [];
$perChunk = [];
for($cx = -200; $cx <= 200; $cx += 4){
	for($cz = -200; $cz <= 200; $cz += 4){
		$list = $gen->getStructuresForChunk($cx, $cz);
		foreach($list as $s){
			$key = "{$s["type"]}:{$s["x"]}:{$s["z"]}";
			$seen[$s["type"]][$key] = [$s["x"], $s["z"]];
			$perChunk["$cx:$cz"][$key] = true;
		}
	}
}
$ms = (hrtime(true) - $start) / 1e6 / (101 * 101);
ksort($seen);
echo "       " . implode(" ", array_map(fn($t, $l) => "$t=" . count($l), array_keys($seen), $seen)) . "\n";
printf("       %.3f ms per query\n", $ms);

foreach(["village", "pillager_outpost", "igloo", "shipwreck", "ocean_ruin", "ruined_portal",
	"ancient_city", "trail_ruins", "desert_pyramid", "monument"] as $type){
	check(isset($seen[$type]), "$type found");
}

//mansions are rare: look further
$mansion = false;
for($cx = -1200; $cx <= 1200 && !$mansion; $cx += 10){
	for($cz = -1200; $cz <= 1200 && !$mansion; $cz += 10){
		$mansion = in_array("mansion", array_column($gen->getStructuresForChunk($cx, $cz), "type"), true);
	}
}
check($mansion, "mansion found");

$aligned = $reported = true;
foreach($seen as $type => $list){
	foreach($list as $key => [$x, $z]){
		if(!in_array($type, ["geode", "desert_well", "buried_treasure"], true)){
			$aligned = $aligned && ($x & 15) === 0 && ($z & 15) === 0;
		}
		//the start chunk itself must always report the structure
		$here = array_map(fn($s) => "{$s["type"]}:{$s["x"]}:{$s["z"]}", $gen->getStructuresForChunk($x >> 4, $z >> 4));
		$reported = $reported && in_array($key, $here, true);
	}
}
check($aligned, "chunk-based structure positions are chunk origins");
check($reported, "every structure is reported by its own start chunk");

[$x, $z] = array_values($seen["village"])[0];
$key = "village:$x:$z";
$around = true;
for($dx = -5; $dx <= 5; ++$dx){
	for($dz = -5; $dz <= 5; ++$dz){
		$keys = array_map(fn($s) => "{$s["type"]}:{$s["x"]}:{$s["z"]}",
			$gen->getStructuresForChunk(($x >> 4) + $dx, ($z >> 4) + $dz));
		$around = $around && in_array($key, $keys, true);
	}
}
check($around, "a village is reported by every chunk within 5 chunks of its start");
check($gen->getStructuresForChunk(3, 3) === (new WorldGenerator(12345, $map))->getStructuresForChunk(3, 3), "deterministic");

//cubiomes decides at its own sample point, so allow a few biome-border cases
$good = 0;
foreach($seen["village"] as [$x, $z]){
	$h = max(62, $gen->getSurfaceHeight($x + 8, $z + 8));
	//plains, sunflower plains, meadow, desert, savanna, taiga, snowy plains, snowy taiga
	$good += in_array($gen->getJavaBiomeAt($x + 8, $h, $z + 8), [1, 129, 177, 2, 35, 5, 12, 30], true) ? 1 : 0;
}
check($good >= 0.85 * count($seen["village"]), "$good/" . count($seen["village"]) . " villages start in a village biome");

$old = new WorldGenerator(12345, $map, Cubiomes\MC_1_18);
$oldTypes = [];
for($c = -300; $c <= 300; $c += 6){
	foreach($old->getStructuresForChunk($c, -$c) as $s){
		$oldTypes[$s["type"]] = true;
	}
}
check(!isset($oldTypes["ancient_city"]) && !isset($oldTypes["trail_ruins"]), "1.18 has no ancient cities or trail ruins");

foreach([[1 << 24, 0], [0, PHP_INT_MIN]] as $bad){
	try{
		$gen->getStructuresForChunk(...$bad);
		check(false, "out of range accepted");
	}catch(ValueError){
		check(true, "out of range rejected");
	}
}
$gen->getStructuresForChunk((1 << 24) - 1, -(1 << 24));
check(true, "extreme chunk coordinates");

$before = memory_get_usage();
for($i = 0; $i < 3000; ++$i){
	$gen->getStructuresForChunk($i, $i);
}
check(memory_get_usage() - $before < 4096, "no memory growth over 3000 queries");

echo "-- Spawn, slime chunks and fossils\n";
$spawn = $gen->getSpawn();
check(is_int($spawn["x"]) && is_int($spawn["y"]) && is_int($spawn["z"]) && $spawn["y"] >= -64 && $spawn["y"] < 320,
	"getSpawn() returns valid coordinates ({$spawn["x"]}, {$spawn["y"]}, {$spawn["z"]})");
$slimeCount = 0;
for($cx = 0; $cx < 20; ++$cx){
	for($cz = 0; $cz < 20; ++$cz){
		$slimeCount += $gen->isSlimeChunk($cx, $cz) ? 1 : 0;
	}
}
check($slimeCount > 15 && $slimeCount < 75, "$slimeCount/400 slime chunks (~10%)");
$fossilTypes = [];
for($cx = -400; $cx <= 400 && count($fossilTypes) < 2; $cx += 3){
	for($cz = -400; $cz <= 400 && count($fossilTypes) < 2; $cz += 3){
		foreach($gen->getFossilsForChunk($cx, $cz) as $f){
			$fossilTypes[$f["type"]] = $f;
		}
	}
}
check(isset($fossilTypes["coal_fossil"]) && isset($fossilTypes["diamond_fossil"]),
	"both coal_fossil and diamond_fossil found via cubiomes");

echo "-- Extended structures, variants, pieces and strongholds\n";
foreach(["buried_treasure", "mineshaft", "geode", "trial_chambers"] as $type){
	check(isset($seen[$type]), "extended type $type found");
}
[$vx, $vz] = array_values($seen["village"])[0];
$vv = $gen->getStructureVariant("village", $vx, $vz);
check($vv !== null && is_bool($vv["abandoned"]) && is_int($vv["rotation"]), "village variant returned");
[$rx, $rz] = array_values($seen["ocean_ruin"])[0];
$ruinPieces = $gen->getStructurePieces("ocean_ruin", $rx, $rz);
check($ruinPieces !== [] && isset($ruinPieces[0]["name"], $ruinPieces[0]["chests"]),
	"ocean_ruin returned " . count($ruinPieces) . " piece(s)");
[$mx, $mz] = array_values($seen["mineshaft"])[0];
$minePieces = $gen->getStructurePieces("mineshaft", $mx, $mz, 64);
check($minePieces !== [], "mineshaft returned " . count($minePieces) . " piece(s)");
$strongholds = $gen->getStrongholds(3);
check(count($strongholds) === 3 && is_int($strongholds[0]["x"]) && is_int($strongholds[0]["z"]),
	"getStrongholds(3) returned 3 strongholds");
$shPieces = $gen->getStructurePieces("stronghold", $strongholds[0]["x"], $strongholds[0]["z"], 128);
check($shPieces !== [], "stronghold returned " . count($shPieces) . " piece(s)");
check($gen->getStructureVariant("unknown_type", 0, 0) === null, "unknown variant returns null");

echo "-- Nether and End structures\n";
$netherGen = new WorldGenerator(12345, $map, Cubiomes\MC_1_21, Cubiomes\DIM_NETHER);
$nTypes = [];
for($cx = -60; $cx <= 60; $cx += 4){
	for($cz = -60; $cz <= 60; $cz += 4){
		foreach($netherGen->getStructuresForChunk($cx, $cz) as $s){
			$nTypes[$s["type"]] = $s;
		}
	}
}
check(isset($nTypes["fortress"]) && isset($nTypes["bastion"]), "Nether fortress and bastion found");

$endGen = new WorldGenerator(12345, $map, Cubiomes\MC_1_21, Cubiomes\DIM_END);
$eTypes = [];
for($cx = -100; $cx <= 100 && !isset($eTypes["end_city"]); $cx += 4){
	for($cz = -100; $cz <= 100 && !isset($eTypes["end_city"]); $cz += 4){
		foreach($endGen->getStructuresForChunk($cx, $cz) as $s){
			$eTypes[$s["type"]] = $s;
		}
	}
}
check(isset($eTypes["end_city"]), "End city found");
$ec = $eTypes["end_city"];
check($endGen->isViableEndCityTerrain($ec["x"], $ec["z"]), "isViableEndCityTerrain() true for reported end_city");

$gateways = $endGen->getFixedEndGateways();
check(count($gateways) === 20 && is_int($gateways[0]["x"]) && is_int($gateways[0]["z"]), "getFixedEndGateways() returned 20 positions");
$linked = $endGen->getLinkedEndGateway($gateways[0]["x"], $gateways[0]["z"]);
check(is_int($linked["chunkX"]) && is_int($linked["chunkZ"]) && is_int($linked["x"]) && is_int($linked["z"]),
	"getLinkedEndGateway() returned ({$linked["x"]}, {$linked["z"]})");

$fossilChecked = false;
for($cx = -60; $cx <= 60 && !$fossilChecked; $cx += 4){
	for($cz = -60; $cz <= 60 && !$fossilChecked; $cz += 4){
		foreach($netherGen->getStructuresForChunk($cx, $cz) as $s){
			if($s["type"] === "nether_fossil"){
				$fv = $netherGen->getStructureVariant("nether_fossil", $s["x"], $s["z"]);
				if($fv !== null){
					check(is_bool($fv["hasGhast"]) && $fv["y"] >= 32 && $fv["y"] <= 125, "nether_fossil terrain-validated y={$fv["y"]} hasGhast=" . (int) $fv["hasGhast"]);
					$fossilChecked = true;
					break;
				}
			}
		}
	}
}
check($fossilChecked, "found terrain-viable nether_fossil");

$houses = $gen->getVillageHouseList(0, 0);
check(count($houses) === 9 && isset($houses["small"], $houses["blacksmith"], $houses["large"]), "getVillageHouseList() returns 9 house counts");

finish();
