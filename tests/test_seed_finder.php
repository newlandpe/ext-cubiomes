<?php
/**
 * Seed-finding utilities (quadbase, biome filters, biome centers, Monte Carlo).
 *
 *   php -n -d extension=chunkutils2 -d extension=./modules/cubiomes.so tests/test_seed_finder.php
 */
declare(strict_types=1);

require __DIR__ . "/common.php";

use Cubiomes\WorldGenerator;

$map = blockMap();
$gen = new WorldGenerator(12345, $map);

echo "-- Quadbase\n";
check(is_float(WorldGenerator::isQuadBase("swamp_hut", 12345)), "isQuadBase returns float");
check(WorldGenerator::isQuadBase("stronghold", 12345) < 0.0, "isQuadBase rejects unsupported structure");
check(is_int(WorldGenerator::getQuadHutConstellation(12345)), "getQuadHutConstellation returns int");
$quads = WorldGenerator::scanForQuads("swamp_hut", 12345, -10, -10, 20, 20);
check(is_array($quads), "scanForQuads runs cleanly on swamp_hut (" . count($quads) . " found)");
$otherQuads = WorldGenerator::scanForQuads("desert_pyramid", 12345, -5, -5, 10, 10);
check(is_array($otherQuads), "scanForQuads runs cleanly on desert_pyramid (" . count($otherQuads) . " found)");
$afk = WorldGenerator::getOptimalAfk([
	["x" => 0, "z" => 0],
	["x" => 128, "z" => 0],
	["x" => 0, "z" => 128],
	["x" => 128, "z" => 128],
], 7, 7, 9);
check(is_int($afk["x"]) && is_int($afk["z"]) && is_int($afk["spaces"]), "getOptimalAfk returns ({$afk["x"]}, {$afk["z"]}) spaces={$afk["spaces"]}");

echo "-- Biome filter & centers\n";
$sampleBiome = $gen->getJavaBiomeAt(0, 64, 0);
check($gen->checkForBiomes(-32, -32, 64, 64, [$sampleBiome], [], [], 4, 16), "checkForBiomes finds biome present at origin (y=16)");
check($gen->checkForBiomes(-32, -32, 64, 64, [], [], [$sampleBiome], 4, 16), "checkForBiomes matchAny works (y=16)");
$centers = $gen->getBiomeCenters(-64, -64, 128, 128, $sampleBiome, 1, 1, 16);
check($centers !== [] && is_int($centers[0]["x"]) && is_int($centers[0]["size"]), "getBiomeCenters found " . count($centers) . " center(s)");
$mc = $gen->monteCarloBiomes(-32, -32, 64, 64, [$sampleBiome], 0.01, 0.90, 4, 16);
check(is_bool($mc), "monteCarloBiomes returns bool (" . ($mc ? "true" : "false") . ")");

echo "-- Constant reflection check\n";
$stubText = file_get_contents(__DIR__ . "/../stubs/cubiomes.stub.php");
preg_match_all('/^const\s+([A-Z0-9_]+)\s*=\s*(-?\d+);/m', $stubText, $matches, PREG_SET_ORDER);
$badConst = 0;
foreach($matches as [, $name, $val]){
	$nsVal = constant("Cubiomes\\$name");
	$clsVal = constant("Cubiomes\\WorldGenerator::$name");
	if($nsVal !== (int) $val || $clsVal !== (int) $val){
		echo "       MISMATCH $name: stub=$val ns=$nsVal cls=$clsVal\n";
		++$badConst;
	}
}
check(count($matches) >= 30 && $badConst === 0, count($matches) . " constants match stub verbatim");

echo "-- Memory\n";
$before = memory_get_usage();
for($i = 0; $i < 200; ++$i){
	$gen->checkForBiomes(-16, -16, 32, 32, [$sampleBiome]);
	$gen->getBiomeCenters(-16, -16, 32, 32, $sampleBiome, 1, 1, 8);
}
check(memory_get_usage() - $before < 4096, "no memory growth over 200 seed-finder calls");

finish();
