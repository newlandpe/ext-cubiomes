<?php
/**
 * Ores, trees and plants.
 *
 *   php -d extension=./modules/cubiomes.so tests/test_features.php
 */
declare(strict_types=1);

require __DIR__ . "/common.php";

use Cubiomes\WorldGenerator;

$map = blockMap();
$nameOf = array_flip($map);
$seed = 12345;
$gen = new WorldGenerator($seed, $map);

/** @return array<string, list<int>> block name => world Y of every occurrence, ores, logs, leaves and plants only */
function scan(WorldGenerator $gen, array $nameOf, int $cx, int $cz, array &$found) : array{
	[$blocks, ] = $gen->generateChunk($cx, $cz);
	$chunk = [];
	foreach($blocks as $sy => $array){
		$interesting = [];
		foreach($array->getPalette() as $id){
			if(preg_match('/_ore$|_log$|_leaves$|^(short_grass|fern|poppy|dandelion|sugar_cane|cactus|dead_bush)$/', $nameOf[$id]) === 1){
				$interesting[$id] = $nameOf[$id];
			}
		}
		if($interesting === []){
			continue;
		}
		for($x = 0; $x < 16; ++$x){
			for($z = 0; $z < 16; ++$z){
				for($y = 0; $y < 16; ++$y){
					$n = $interesting[$array->get($x, $y, $z)] ?? null;
					if($n !== null){
						$found[$n][] = $sy * 16 + $y;
						$chunk["$x:" . ($sy * 16 + $y) . ":$z"] = $n;
					}
				}
			}
		}
	}
	return $chunk;
}

/** first chunk (spiralling out) whose centre has one of the biomes */
function chunksWithBiome(WorldGenerator $gen, array $biomes, int $limit) : array{
	$out = [];
	for($r = 0; $r < 500 && count($out) < $limit; ++$r){
		for($i = -$r; $i <= $r && count($out) < $limit; ++$i){
			foreach([[$i * 5, -$r * 5], [$i * 5, $r * 5], [-$r * 5, $i * 5], [$r * 5, $i * 5]] as [$cx, $cz]){
				$h = $gen->getSurfaceHeight($cx * 16 + 8, $cz * 16 + 8);
				if($h >= 63 && in_array($gen->getJavaBiomeAt($cx * 16 + 8, min(319, $h), $cz * 16 + 8), $biomes, true)){
					$out["$cx:$cz"] = [$cx, $cz];
					if(count($out) >= $limit){
						break;
					}
				}
			}
		}
	}
	return array_values($out);
}

echo "-- Ores\n";
$found = [];
for($cx = 0; $cx < 12; ++$cx){
	for($cz = 0; $cz < 12; ++$cz){
		scan($gen, $nameOf, $cx * 7, $cz * 7, $found);
	}
}
$ys = fn(string $ore) => array_merge($found["{$ore}_ore"] ?? [], $found["deepslate_{$ore}_ore"] ?? []);
$mean = fn(array $a) => array_sum($a) / max(1, count($a));
foreach(["coal", "iron", "gold", "diamond", "redstone", "lapis", "copper"] as $ore){
	$a = $ys($ore);
	check(count($a) > 0, sprintf("%-8s %6.1f per chunk, y %4d..%4d, mean %5.1f", $ore, count($a) / 144,
		$a === [] ? 0 : min($a), $a === [] ? 0 : max($a), $mean($a)));
}
check(max($ys("diamond")) <= 20 && $mean($ys("diamond")) < -25, "diamonds deep, mostly in deepslate");
check(max($ys("redstone")) <= 20 && $mean($ys("redstone")) < -25, "redstone deep, mostly in deepslate");
check(count($ys("diamond")) < count($ys("iron")) && count($ys("iron")) < 4 * count($ys("coal")), "plausible rarity");

$mountain = [];
foreach(chunksWithBiome($gen, [177, 178, 179, 180, 181, 182, 3], 30) as [$cx, $cz]){
	scan($gen, $nameOf, $cx, $cz, $mountain);
}
$emerald = array_merge($mountain["emerald_ore"] ?? [], $mountain["deepslate_emerald_ore"] ?? []);
check($emerald !== [], count($emerald) . " emerald ores in 30 mountain chunks");
// only chunks whose every column is flat country: biome borders cut through chunks
$flat = [];
$clean = 0;
foreach(chunksWithBiome($gen, [1, 2], 200) as [$cx, $cz]){
	for($x = 0; $x < 16; $x += 4){
		for($z = 0; $z < 16; $z += 4){
			$h = min(319, $gen->getSurfaceHeight($cx * 16 + $x, $cz * 16 + $z));
			if(!in_array($gen->getJavaBiomeAt($cx * 16 + $x, $h, $cz * 16 + $z), [1, 2], true)){
				continue 3;
			}
		}
	}
	scan($gen, $nameOf, $cx, $cz, $flat);
	if(++$clean === 30){
		break;
	}
}
check($clean > 10 && !isset($flat["emerald_ore"]) && !isset($flat["deepslate_emerald_ore"]),
	"no emeralds under $clean chunks of plains and desert");

echo "-- Trees and plants\n";
foreach([
	"forest" => [[4], ["oak_log", "oak_leaves", "short_grass"]],
	"birch forest" => [[27], ["birch_log", "birch_leaves"]],
	"taiga" => [[5], ["spruce_log", "spruce_leaves", "fern"]],
	"jungle" => [[21], ["jungle_log", "jungle_leaves"]],
	"savanna" => [[35], ["acacia_log", "acacia_leaves", "short_grass"]],
	"dark forest" => [[29], ["dark_oak_log", "dark_oak_leaves"]],
	"cherry grove" => [[185], ["cherry_log", "cherry_leaves"]],
	"mangrove swamp" => [[184], ["mangrove_log", "mangrove_leaves"]],
	"desert" => [[2], ["cactus", "dead_bush"]],
	"plains" => [[1], ["short_grass", "poppy", "dandelion"]],
] as $label => [$biomes, $expected]){
	$f = [];
	$chunks = chunksWithBiome($gen, $biomes, 12);
	foreach($chunks as [$cx, $cz]){
		scan($gen, $nameOf, $cx, $cz, $f);
	}
	$missing = array_values(array_diff($expected, array_keys($f)));
	check($missing === [], "$label (" . count($chunks) . " chunks): " . ($missing === []
		? implode(" ", array_map(fn($n) => "$n=" . count($f[$n]), $expected)) : "missing " . implode(" ", $missing)));
}
$all = [];
for($cx = -20; $cx < 20; ++$cx){
	for($cz = -20; $cz < 20; ++$cz){
		scan($gen, $nameOf, $cx * 3, $cz * 3, $all);
	}
}
check(isset($all["sugar_cane"]), count($all["sugar_cane"] ?? []) . " sugar cane near water");

echo "-- Seams\n";
// A canopy that crosses a chunk border must be continued by the neighbour: every
// leaf block needs a log within reach, possibly in an adjacent chunk.
$orphans = $leafCount = $edge = 0;
foreach(chunksWithBiome($gen, [4, 29, 5, 21], 16) as [$cx, $cz]){
	$area = [];
	$unused = [];
	for($dx = -1; $dx <= 1; ++$dx){
		for($dz = -1; $dz <= 1; ++$dz){
			foreach(scan($gen, $nameOf, $cx + $dx, $cz + $dz, $unused) as $key => $n){
				[$x, $y, $z] = array_map("intval", explode(":", $key));
				$area[($x + $dx * 16) . ":$y:" . ($z + $dz * 16)] = $n;
			}
		}
	}
	foreach($area as $key => $n){
		[$x, $y, $z] = array_map("intval", explode(":", $key));
		if($x < 0 || $x > 15 || $z < 0 || $z > 15 || !str_ends_with($n, "_leaves")){
			continue;
		}
		++$leafCount;
		$edge += $x === 0 || $x === 15 || $z === 0 || $z === 15 ? 1 : 0;
		$log = str_replace("_leaves", "_log", $n);
		$supported = false;
		for($i = -5; $i <= 5 && !$supported; ++$i){
			for($k = -5; $k <= 5 && !$supported; ++$k){
				for($j = -4; $j <= 4 && !$supported; ++$j){
					$supported = ($area[($x + $i) . ":" . ($y + $j) . ":" . ($z + $k)] ?? "") === $log;
				}
			}
		}
		$orphans += $supported ? 0 : 1;
	}
}
check($edge > 50 && $orphans === 0, "$leafCount leaves ($edge on chunk edges), $orphans without a log nearby");

echo "-- Order independence\n";
$a = new WorldGenerator($seed, $map);
$b = new WorldGenerator($seed, $map);
$coords = [[0, 0], [1, 0], [-3, 7], [40, 40]];
$first = array_map(fn($c) => fingerprint($a->generateChunk(...$c)), $coords);
$second = array_reverse(array_map(fn($c) => fingerprint($b->generateChunk(...$c)), array_reverse($coords)));
check($first === $second, "chunks do not depend on generation order");

echo "-- Optional keys\n";
$required = array_slice($map, 0, 10, true);
$bare = new WorldGenerator($seed, $required);
$ids = [];
foreach($bare->generateChunk(3, 3)[0] as $array){
	foreach($array->getPalette() as $id){
		$ids[$id] = true;
	}
}
check(array_diff(array_keys($ids), array_values($required)) === [], "a required-only map uses no other state");

finish();
