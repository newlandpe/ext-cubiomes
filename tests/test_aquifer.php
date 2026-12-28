<?php
/**
 * Aquifer regression test for 1.18+ Overworld NoiseBasedAquifer port.
 *
 *   php -d extension=./modules/cubiomes.so tests/test_aquifer.php
 */
declare(strict_types=1);

use Cubiomes\WorldGenerator;

require __DIR__ . "/common.php";

if(!extension_loaded("cubiomes")){
	fwrite(STDERR, "ext-cubiomes is not loaded\n");
	exit(2);
}

$map = blockMap();
$AIR = $map["air"];
$WATER = $map["water"];
$ICE = $map["ice"];
$LAVA = $map["lava"];

echo "-- Seed 913997947 around (-559, 2320)\n";
$genUser = new WorldGenerator(913997947, $map);
$cx0 = -35;
$cz0 = 145;
$rad = 2;
$chunks = [];
for($cx = $cx0 - $rad; $cx <= $cx0 + $rad; ++$cx){
	for($cz = $cz0 - $rad; $cz <= $cz0 + $rad; ++$cz){
		[$blocks, ] = $genUser->generateChunk($cx, $cz);
		$chunks["$cx,$cz"] = $blocks;
	}
}
$getBlock = static function(array &$chunks, int $wx, int $wy, int $wz) : ?int{
	$key = ($wx >> 4) . "," . ($wz >> 4);
	if(!isset($chunks[$key])){
		return null;
	}
	return $chunks[$key][$wy >> 4]->get($wx & 15, $wy & 15, $wz & 15);
};

$shaftWater = 0;
$shaftIce = 0;
for($y = 24; $y <= 79; ++$y){
	$b = $getBlock($chunks, -559, $y, 2320);
	if($b === $WATER){
		++$shaftWater;
	}elseif($b === $ICE){
		++$shaftIce;
	}
}
check($shaftWater === 0 && $shaftIce === 0, "cave shaft at (-559, 24..79, 2320) stays dry (water=$shaftWater, ice=$shaftIce)");

$userFaces = 0;
for($wx = ($cx0 - $rad) * 16; $wx < ($cx0 + $rad + 1) * 16; ++$wx){
	for($wz = ($cz0 - $rad) * 16; $wz < ($cz0 + $rad + 1) * 16; ++$wz){
		for($y = 0; $y <= 62; ++$y){
			if($getBlock($chunks, $wx, $y, $wz) !== $WATER){
				continue;
			}
			foreach([[1, 0], [-1, 0], [0, 1], [0, -1]] as [$ox, $oz]){
				if($getBlock($chunks, $wx + $ox, $y, $wz + $oz) === $AIR){
					++$userFaces;
				}
			}
		}
	}
}
check($userFaces < 100, "low horizontal water-air faces (y=0..62) around (-35, 145): $userFaces");

echo "-- Seed 12345 10x10 chunks (-4..5)^2\n";
$gen = new WorldGenerator(12345, $map);
$chunks = [];
for($cx = -4; $cx <= 5; ++$cx){
	for($cz = -4; $cz <= 5; ++$cz){
		[$blocks, ] = $gen->generateChunk($cx, $cz);
		$chunks["$cx,$cz"] = $blocks;
	}
}
$water = $underRockWater = $lavaDeep = $lavaAquifer = $faces062 = 0;
for($wx = -64; $wx < 96; ++$wx){
	for($wz = -64; $wz < 96; ++$wz){
		$seenSolid = false;
		for($y = 128; $y >= -64; --$y){
			$b = $getBlock($chunks, $wx, $y, $wz);
			if($b === $WATER){
				++$water;
				if($seenSolid){
					++$underRockWater;
				}
				if($y >= 0 && $y <= 62){
					foreach([[1, 0], [-1, 0], [0, 1], [0, -1]] as [$ox, $oz]){
						if($getBlock($chunks, $wx + $ox, $y, $wz + $oz) === $AIR){
							++$faces062;
						}
					}
				}
			}elseif($b === $LAVA){
				if($y <= -55){
					++$lavaDeep;
				}else{
					++$lavaAquifer;
				}
			}elseif($b !== $AIR && $b !== $ICE){
				$seenSolid = true;
			}
		}
	}
}
check($water > 100000, "surface/ocean water present ($water)");
check($underRockWater > 10000, "underground water aquifers present ($underRockWater)");
check($lavaDeep > 0 && $lavaAquifer > 0, "deep and aquifer lava present (deep=$lavaDeep, aquifer=$lavaAquifer)");
check($faces062 < 100, "dramatically reduced horizontal water-air faces (y=0..62): $faces062");

echo "-- Cold-biome surface ice\n";
$snowy = [12, 30, 178, 179];
$iceTotal = $iceUnder = $iceBadY = 0;
$checkedCold = 0;
for($cx = -300; $cx < 300 && $checkedCold < 24; $cx += 3){
	for($cz = -300; $cz < 300 && $checkedCold < 24; $cz += 37){
		if(!in_array($gen->getJavaBiomeAt($cx * 16 + 8, 100, $cz * 16 + 8), $snowy, true)){
			continue;
		}
		++$checkedCold;
		[$blocks, ] = $gen->generateChunk($cx, $cz);
		for($x = 0; $x < 16; ++$x){
			for($z = 0; $z < 16; ++$z){
				$h = $gen->getSurfaceHeight($cx * 16 + $x, $cz * 16 + $z);
				for($y = 319; $y >= -64; --$y){
					$b = $blocks[$y >> 4]->get($x, $y & 15, $z);
					if($b === $ICE){
						++$iceTotal;
						if($y <= $h){
							++$iceUnder;
						}
						if($y !== 62){
							++$iceBadY;
						}
					}
				}
			}
		}
	}
}
check($iceTotal > 0, "cold-biome surface ice present ($iceTotal)");
check($iceUnder === 0 && $iceBadY === 0, "ice only at y=62 above terrain (under=$iceUnder, badY=$iceBadY)");

echo "-- Determinism\n";
$a = new WorldGenerator(913997947, $map);
$b = new WorldGenerator(913997947, $map);
$b->generateChunk(250, -310);
check(fingerprint($a->generateChunk(-35, 145)) === fingerprint($b->generateChunk(-35, 145)), "aquifer chunk is deterministic across instances");

finish();
