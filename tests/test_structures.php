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
		$aligned = $aligned && ($x & 15) === 0 && ($z & 15) === 0;
		//the start chunk itself must always report the structure
		$here = array_map(fn($s) => "{$s["type"]}:{$s["x"]}:{$s["z"]}", $gen->getStructuresForChunk($x >> 4, $z >> 4));
		$reported = $reported && in_array($key, $here, true);
	}
}
check($aligned, "positions are chunk origins");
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

finish();
