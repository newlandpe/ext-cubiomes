<?php

/**
 * IDE and static-analysis stubs for ext-cubiomes.
 *
 * The native extension registers these symbols at runtime. This file only
 * describes their PHP API and must not be loaded by the application.
 */

namespace Cubiomes;

const MC_1_18 = 22;
const MC_1_19_2 = 23;
const MC_1_19 = 24;
const MC_1_20 = 25;
const MC_1_21_1 = 26;
const MC_1_21_3 = 27;
const MC_1_21 = 28;

/** Native Cubiomes world generator. Requires ext-cubiomes at runtime. */
final class WorldGenerator{
	public const MC_1_18 = 22;
	public const MC_1_19_2 = 23;
	public const MC_1_19 = 24;
	public const MC_1_20 = 25;
	public const MC_1_21_1 = 26;
	public const MC_1_21_3 = 27;
	public const MC_1_21 = 28;

	/** @param array<string, int> $blockStateMap */
	public function __construct(int $seed, array $blockStateMap, int $mcVersion = self::MC_1_21){
	}

	/**
	 * @return array{
	 *     array<int, \\pocketmine\\world\\format\\PalettedBlockArray>,
	 *     array<int, \\pocketmine\\world\\format\\PalettedBlockArray>
	 * }
	 */
	public function generateChunk(int $chunkX, int $chunkZ) : array{
	}

	public function getJavaBiomeAt(int $x, int $y, int $z) : int{
	}

	public function getSurfaceHeight(int $x, int $z) : int{
	}

	/** @return list<array{type: string, x: int, z: int}> */
	public function getStructuresForChunk(int $chunkX, int $chunkZ) : array{
	}

	public static function javaToBedrockBiome(int $javaBiomeId) : int{
	}
}
