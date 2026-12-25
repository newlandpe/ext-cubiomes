<?php

declare(strict_types=1);

namespace CubiomesGen\structure;

use Cubiomes\WorldGenerator;
use function hash;
use function hexdec;
use function substr;

/**
 * Fossils and coral reefs. They are decorations in the game, not structures, so
 * cubiomes does not place them: each chunk rolls for its own, from the seed.
 * Positions therefore differ from a Java world with the same seed.
 */
final class Features{

	private const DESERT = 2;
	private const DESERT_HILLS = 17;
	private const SWAMP = 6;
	private const MANGROVE_SWAMP = 184;
	private const WARM_OCEAN = 44;

	/** one chunk in this many, in a fitting biome */
	private const RARITY = ["fossil" => 64, "deep_fossil" => 64, "coral" => 4];

	/**
	 * Features which may reach into the chunk: none is wider than one chunk, so
	 * only the direct neighbours matter.
	 *
	 * @return list<array{type: string, x: int, z: int}> like getStructuresForChunk()
	 */
	public static function near(WorldGenerator $native, int $seed, int $chunkX, int $chunkZ) : array{
		$out = [];
		for($cx = $chunkX - 1; $cx <= $chunkX + 1; ++$cx){
			for($cz = $chunkZ - 1; $cz <= $chunkZ + 1; ++$cz){
				$biome = null;
				foreach(self::RARITY as $type => $rarity){
					if(hexdec(substr(hash("xxh64", "$seed:feature:$type:$cx:$cz"), 0, 8)) % $rarity !== 0){
						continue;
					}
					$biome ??= $native->getJavaBiomeAt(($cx << 4) + 8, 63, ($cz << 4) + 8);
					$fits = match($type){
						"coral" => $biome === self::WARM_OCEAN,
						default => $biome === self::DESERT || $biome === self::DESERT_HILLS
							|| $biome === self::SWAMP || $biome === self::MANGROVE_SWAMP,
					};
					if($fits){
						$out[] = ["type" => $type, "x" => $cx << 4, "z" => $cz << 4];
					}
				}
			}
		}
		return $out;
	}
}
