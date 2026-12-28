<?php
/**
 * CLI test for ext-cubiomes.
 *
 *   php -d extension=./modules/cubiomes.so tests/test_gen.php
 *
 * Environment: CB_CHUNKS (leak-loop iterations, default 100),
 *              PM_SRC (PocketMine-MP root, enables the BiomeIds cross-check).
 */
declare(strict_types=1);

use Cubiomes\WorldGenerator;
use pocketmine\world\format\PalettedBlockArray;

require __DIR__ . "/common.php";

function throws(string $class, Closure $f, string $what) : void{
	try{
		$f();
		check(false, "$what (nothing thrown)");
	}catch(Throwable $e){
		check($e instanceof $class, "$what: " . get_class($e) . ": " . $e->getMessage());
	}
}
/** @return int[] state IDs of one column, indexed by world Y */
function column(array $blocks, int $x, int $z) : array{
	$out = [];
	for($y = -64; $y < 320; ++$y){
		$out[$y] = $blocks[$y >> 4]->get($x, $y & 15, $z);
	}
	return $out;
}
if(!extension_loaded("cubiomes")){
	fwrite(STDERR, "ext-cubiomes is not loaded\n");
	exit(2);
}

// Arbitrary, distinct fake state IDs: the extension must treat them as opaque.
$map = blockMap();
$logs = array_values(preg_grep('/_log$/', array_keys($map)));
$leaves = array_values(preg_grep('/_leaves$/', array_keys($map)));
$plants = ["short_grass", "fern", "poppy", "dandelion", "sugar_cane", "cactus", "dead_bush"];
$nameOf = array_flip($map);

echo "-- API and argument validation\n";
throws(ValueError::class, fn() => new WorldGenerator(1, array_diff_key($map, ["water" => 0])), "missing required key");
throws(ValueError::class, fn() => new WorldGenerator(1, $map + ["stnoe" => 1]), "unknown key");
throws(ValueError::class, fn() => new WorldGenerator(1, [5] + $map), "integer key");
throws(ValueError::class, fn() => new WorldGenerator(1, ["air" => -1] + $map), "negative state ID");
throws(ValueError::class, fn() => new WorldGenerator(1, ["air" => "0"] + $map), "string state ID");
throws(ValueError::class, fn() => new WorldGenerator(1, $map, Cubiomes\MC_1_13 - 1), "pre-1.13 version");
throws(ValueError::class, fn() => new WorldGenerator(1, $map, 9999), "unknown version");
throws(ValueError::class, fn() => new WorldGenerator(1, $map, Cubiomes\MC_1_21, 99), "unknown dimension");

$gen = new WorldGenerator(12345, $map);
throws(Error::class, fn() => $gen->__construct(1, $map), "double construction");
throws(Error::class, fn() => clone $gen, "clone");
throws(Exception::class, fn() => serialize($gen), "serialize");
throws(ValueError::class, fn() => $gen->generateChunk(PHP_INT_MAX, 0), "chunk X out of range");
throws(ValueError::class, fn() => $gen->getJavaBiomeAt(0, 320, 0), "Y out of range");
new WorldGenerator(1, array_slice($map, 0, 10, true)); // optional keys fall back
new WorldGenerator(PHP_INT_MIN, $map, Cubiomes\MC_1_18);
check(true, "required-only map and extreme seed accepted");

echo "-- Chunk structure and contents\n";
$counts = [];
$shape = $bedrockFloor = $deepslateRule = $waterRule = $surface = $snowRule = true;
$biomeMismatch = $biomeTotal = $underground = $carved = 0;
$time = 0.0;
$coords = [[0, 0], [-1, -1], [1, 0], [37, -81], [-200, 150], [1000, 1000], [-5000, 12], [63, 64]];
// add chunks from snowy biomes so snow layers over cave mouths are exercised
$snowy = [12, 30, 178, 179];
for($cx = -300; $cx < 300 && count($coords) < 72; $cx += 3){
	for($cz = -300; $cz < 300 && count($coords) < 72; $cz += 37){
		if(in_array($gen->getJavaBiomeAt($cx * 16 + 8, 100, $cz * 16 + 8), $snowy, true)){
			$coords[] = [$cx, $cz];
		}
	}
}
foreach($coords as [$cx, $cz]){
	$t = hrtime(true);
	[$blocks, $biomes] = $gen->generateChunk($cx, $cz);
	$time += (hrtime(true) - $t) / 1e6;

	foreach([$blocks, $biomes] as $set){
		$shape = $shape && array_keys($set) === range(-4, 19);
		foreach($set as $array){
			$shape = $shape && $array instanceof PalettedBlockArray
				&& strlen($array->getWordArray()) === PalettedBlockArray::getExpectedWordArraySize($array->getBitsPerBlock());
		}
	}
	for($x = 0; $x < 16; ++$x){
		for($z = 0; $z < 16; ++$z){
			$col = column($blocks, $x, $z);
			$h = $gen->getSurfaceHeight($cx * 16 + $x, $cz * 16 + $z);
			$bedrockFloor = $bedrockFloor && $col[-64] === $map["bedrock"];
			foreach($col as $y => $id){
				$n = $nameOf[$id];
				$feature = in_array($n, $logs, true) || in_array($n, $leaves, true) || in_array($n, $plants, true);
				$snowRule = $snowRule && !($n === "snow" && $col[$y - 1] === $map["air"]);
				$counts[$n] = ($counts[$n] ?? 0) + 1;
				$deepslateRule = $deepslateRule && !($n === "deepslate" && $y >= 0) && !($n === "stone" && $y < 0)
					&& !(str_ends_with($n, "_ore") && str_starts_with($n, "deepslate_") !== ($y < 0));
				$waterRule = $waterRule && !($n === "ice" && ($y !== 62 || $y <= $h));
				if($y > $h + 1){
					// Sea-level aquifer barriers can reach y=63 (with snow at y=64) above pre-aquifer surface height.
					$surface = $surface && ($n === "air" || $y <= 64 || $feature);
				}
				if($y > -60 && $y <= $h){
					++$underground;
					$carved += ($n === "air" || $n === "lava") ? 1 : 0;
				}
			}
		}
	}
	for($i = 0; $i < 64 * 6; ++$i){
		$x = ($i * 5) % 16;
		$z = ($i * 11) % 16;
		$y = -64 + (($i * 13) % 384);
		$expected = WorldGenerator::javaToBedrockBiome($gen->getJavaBiomeAt($cx * 16 + $x, $y, $cz * 16 + $z));
		$biomeMismatch += $biomes[$y >> 4]->get($x, $y & 15, $z) === $expected ? 0 : 1;
		++$biomeTotal;
	}
}
check($shape, "24 block + 24 biome PalettedBlockArrays keyed -4..19 with exact word array sizes");
check($snowRule, "no snow layer floating over air");
check($bedrockFloor, "bedrock floor at y=-64");
check($deepslateRule, "deepslate below y=0, stone only at y>=0");
check($waterRule, "ice only at sea level (y=62) above the terrain");
check($surface, "nothing but water, snow, trees and plants above the surface height");
check($biomeMismatch <= $biomeTotal / 500, "biomes agree with direct cubiomes sampling ($biomeMismatch/$biomeTotal differ)");
$ratio = $carved / max(1, $underground);
check($ratio > 0.03 && $ratio < 0.25, sprintf("cave volume %.1f%% of underground", $ratio * 100));
arsort($counts);
echo "       blocks: " . implode(" ", array_map(fn($k, $v) => "$k=$v", array_keys($counts), $counts)) . "\n";
printf("       %.2f ms per chunk\n", $time / count($coords));

echo "-- Determinism\n";
$a = new WorldGenerator(12345, $map);
$b = new WorldGenerator(12345, $map);
$b->generateChunk(500, -500); // different history must not matter
check(fingerprint($a->generateChunk(3, 4)) === fingerprint($b->generateChunk(3, 4)), "same seed, same chunk");
check(fingerprint($a->generateChunk(3, 4)) !== fingerprint((new WorldGenerator(54321, $map))->generateChunk(3, 4)), "other seed, other chunk");

echo "-- World-scale variety\n";
$seen = [];
$minH = PHP_INT_MAX;
$maxH = PHP_INT_MIN;
for($x = -8000; $x <= 8000; $x += 250){
	for($z = -8000; $z <= 8000; $z += 250){
		$h = $gen->getSurfaceHeight($x, $z);
		$minH = min($minH, $h);
		$maxH = max($maxH, $h);
		$seen[$gen->getJavaBiomeAt($x, max(-64, min(319, $h)), $z)] = true;
	}
}
check(count($seen) >= 25, count($seen) . " distinct surface biomes");
check($minH < 45 && $maxH > 120, "surface height range $minH..$maxH");

echo "-- Biome ID map\n";
check(WorldGenerator::javaToBedrockBiome(10) === 46 && WorldGenerator::javaToBedrockBiome(174) === 188
	&& WorldGenerator::javaToBedrockBiome(177) === 186 && WorldGenerator::javaToBedrockBiome(-5) === 1
	&& WorldGenerator::javaToBedrockBiome(9999) === 1, "spot checks and unknown-ID fallback");
$pm = getenv("PM_SRC");
if($pm !== false){
	require "$pm/generated/data/bedrock/BiomeIds.php";
	$valid = array_flip((new ReflectionClass(\pocketmine\data\bedrock\BiomeIds::class))->getConstants());
	$bad = [];
	for($i = 0; $i < 256; ++$i){
		if(!isset($valid[WorldGenerator::javaToBedrockBiome($i)])){
			$bad[] = $i;
		}
	}
	check($bad === [], "every mapped ID exists in PocketMine BiomeIds");
}

echo "-- Memory\n";
$iterations = (int) (getenv("CB_CHUNKS") ?: 100);
$run = function(int $from, int $to) use ($map) : void{
	for($i = $from; $i < $to; ++$i){
		$g = new WorldGenerator($i, $map);
		$g->generateChunk($i, -$i);
		try{
			new WorldGenerator($i, ["air" => 0]);
		}catch(ValueError){
		}
	}
	gc_collect_cycles();
};
$run(0, 5);
$before = memory_get_usage();
$run(5, 5 + $iterations);
$delta = memory_get_usage() - $before;
check($delta < 4096, "memory delta after $iterations create/generate/destroy cycles: $delta bytes");

echo "-- Nether, End and pre-1.18 Overworld\n";
$nether = new WorldGenerator(12345, $map, Cubiomes\MC_1_21, Cubiomes\DIM_NETHER);
[$nb, $nbi] = $nether->generateChunk(0, 0);
check(array_keys($nb) === range(0, 7) && array_keys($nbi) === range(0, 7), "Nether subchunks keyed 0..7");
check($nb[0]->get(0, 0, 0) === $map["bedrock"] && $nb[7]->get(0, 15, 0) === $map["bedrock"], "Nether bedrock floor and ceiling");

$end = new WorldGenerator(12345, $map, Cubiomes\MC_1_21, Cubiomes\DIM_END);
[$eb, $ebi] = $end->generateChunk(0, 0);
check(array_keys($eb) === range(0, 7) && array_keys($ebi) === range(0, 7), "End subchunks keyed 0..7");
$endSolid = 0;
foreach($eb as $arr){
	if(in_array($map["end_stone"], $arr->getPalette(), true)){
		$endSolid++;
	}
}
check($endSolid > 0, "End main island contains end_stone ($endSolid subchunk(s))");

$legacy = new WorldGenerator(12345, $map, Cubiomes\MC_1_16, Cubiomes\DIM_OVERWORLD);
[$lb, $lbi] = $legacy->generateChunk(0, 0);
check(array_keys($lb) === range(0, 15) && array_keys($lbi) === range(0, 15), "1.16 Overworld subchunks keyed 0..15");
check($lb[0]->get(0, 0, 0) === $map["bedrock"], "1.16 Overworld bedrock floor at y=0");

echo "-- Flags and 1.17 underwater carvers/ores\n";
throws(ValueError::class, fn() => new WorldGenerator(1, $map, Cubiomes\MC_1_21, Cubiomes\DIM_OVERWORLD, 0x10), "unknown flag rejected");
$normal = new WorldGenerator(12345, $map, Cubiomes\MC_1_21, Cubiomes\DIM_OVERWORLD, 0);
$large = new WorldGenerator(12345, $map, Cubiomes\MC_1_21, Cubiomes\DIM_OVERWORLD, Cubiomes\LARGE_BIOMES);
$diffLarge = 0;
for($x = 0; $x < 2000; $x += 200){
	if($normal->getJavaBiomeAt($x, 64, $x) !== $large->getJavaBiomeAt($x, 64, $x)){
		++$diffLarge;
	}
}
check($diffLarge > 0, "LARGE_BIOMES changes biome layout ($diffLarge diffs)");
$oceanVar = new WorldGenerator(12345, $map, Cubiomes\MC_1_16, Cubiomes\DIM_OVERWORLD, Cubiomes\FORCE_OCEAN_VARIANTS);
check(is_array($oceanVar->generateChunk(0, 0)), "FORCE_OCEAN_VARIANTS accepted on 1.16");
$mc117 = new WorldGenerator(12345, $map, Cubiomes\MC_1_17, Cubiomes\DIM_OVERWORLD);
[$b117, ] = $mc117->generateChunk(0, 0);
check(array_keys($b117) === range(0, 15), "1.17 Overworld with underwater carvers and DeepslateOre generates");

$noTrees = new WorldGenerator(12345, $map, Cubiomes\MC_1_21, Cubiomes\DIM_OVERWORLD, Cubiomes\NO_TREES);
check(WorldGenerator::NO_TREES === Cubiomes\NO_TREES && Cubiomes\NO_TREES === 256, "NO_TREES constant exposed");
$forestChunk = null;
for($cx = -20; $cx <= 20 && $forestChunk === null; ++$cx){
	for($cz = -20; $cz <= 20; ++$cz){
		[$bDef, ] = $normal->generateChunk($cx, $cz);
		$hasTree = false;
		foreach($bDef as $arr){
			foreach($arr->getPalette() as $id){
				if(in_array($nameOf[$id], $logs, true) || in_array($nameOf[$id], $leaves, true)){
					$hasTree = true;
					break 2;
				}
			}
		}
		if($hasTree){
			$forestChunk = [$cx, $cz];
			break;
		}
	}
}
check($forestChunk !== null, "found chunk with built-in trees");
if($forestChunk !== null){
	[$bNo, ] = $noTrees->generateChunk($forestChunk[0], $forestChunk[1]);
	$foundTree = false;
	foreach($bNo as $arr){
		foreach($arr->getPalette() as $id){
			if(in_array($nameOf[$id], $logs, true) || in_array($nameOf[$id], $leaves, true)){
				$foundTree = true;
				break 2;
			}
		}
	}
	check(!$foundTree, "NO_TREES suppresses all logs and leaves");
	[$bDef, ] = $normal->generateChunk($forestChunk[0], $forestChunk[1]);
	$stoneMatch = true;
	for($x = 0; $x < 16 && $stoneMatch; ++$x){
		for($z = 0; $z < 16 && $stoneMatch; ++$z){
			$stoneMatch = $bDef[-4]->get($x, 10, $z) === $bNo[-4]->get($x, 10, $z);
		}
	}
	check($stoneMatch, "NO_TREES preserves underlying terrain");
}

finish();
