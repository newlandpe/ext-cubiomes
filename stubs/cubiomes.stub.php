<?php

/**
 * IDE and static-analysis stubs for ext-cubiomes.
 *
 * The native extension registers these symbols at runtime. This file only
 * describes their PHP API and must not be loaded by the application.
 */

namespace Cubiomes;

const MC_1_13 = 16;
const MC_1_14 = 17;
const MC_1_15 = 18;
const MC_1_16_1 = 19;
const MC_1_16 = 20;
const MC_1_17 = 21;
const MC_1_18 = 22;
const MC_1_19_2 = 23;
const MC_1_19 = 24;
const MC_1_20 = 25;
const MC_1_21_1 = 26;
const MC_1_21_3 = 27;
const MC_1_21_4 = 28;
const MC_1_21_5 = 29;
const MC_1_21_6 = 30;
const MC_1_21_9 = 31;
const MC_1_21_11 = 32;
const MC_1_21 = 32;
const MC_26_1 = 33;
const MC_26_2 = 34;
const MC_26_3 = 35;
const MC_26_4 = 36;
const MC_NEWEST = 36;

const DIM_NETHER = -1;
const DIM_OVERWORLD = 0;
const DIM_END = 1;

const LARGE_BIOMES = 1;
const FORCE_OCEAN_VARIANTS = 4;
const NO_TREES = 256;

const CST_NONE = 0;
const CST_IDEAL = 1;
const CST_CLASSIC = 2;
const CST_NORMAL = 3;
const CST_BARELY = 4;

/** Native Cubiomes world generator. Requires ext-cubiomes at runtime. */
final class WorldGenerator{
	public const MC_1_13 = 16;
	public const MC_1_14 = 17;
	public const MC_1_15 = 18;
	public const MC_1_16_1 = 19;
	public const MC_1_16 = 20;
	public const MC_1_17 = 21;
	public const MC_1_18 = 22;
	public const MC_1_19_2 = 23;
	public const MC_1_19 = 24;
	public const MC_1_20 = 25;
	public const MC_1_21_1 = 26;
	public const MC_1_21_3 = 27;
	public const MC_1_21_4 = 28;
	public const MC_1_21_5 = 29;
	public const MC_1_21_6 = 30;
	public const MC_1_21_9 = 31;
	public const MC_1_21_11 = 32;
	public const MC_1_21 = 32;
	public const MC_26_1 = 33;
	public const MC_26_2 = 34;
	public const MC_26_3 = 35;
	public const MC_26_4 = 36;
	public const MC_NEWEST = 36;

	public const DIM_NETHER = -1;
	public const DIM_OVERWORLD = 0;
	public const DIM_END = 1;

	public const LARGE_BIOMES = 1;
	public const FORCE_OCEAN_VARIANTS = 4;
	public const NO_TREES = 256;

	public const CST_NONE = 0;
	public const CST_IDEAL = 1;
	public const CST_CLASSIC = 2;
	public const CST_NORMAL = 3;
	public const CST_BARELY = 4;

	/** @param array<string, int> $blockStateMap */
	public function __construct(int $seed, array $blockStateMap, int $mcVersion = self::MC_1_21, int $dimension = self::DIM_OVERWORLD, int $flags = 0){
	}

	/**
	 * @return array{
	 *     array<int, \pocketmine\world\format\PalettedBlockArray>,
	 *     array<int, \pocketmine\world\format\PalettedBlockArray>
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

	/** @return array{x: int, y: int, z: int} */
	public function getSpawn() : array{
	}

	public function isSlimeChunk(int $chunkX, int $chunkZ) : bool{
	}

	/** @return list<array{type: string, x: int, y: int, z: int, rotation: int, fossilIndex: int, sx: int, sy: int, sz: int, numOreBlocks: int}> */
	public function getFossilsForChunk(int $chunkX, int $chunkZ) : array{
	}

	/**
	 * @return array{abandoned: bool, giant: bool, underground: bool, airpocket: bool, basement: bool, cracked: bool, hasGhast: bool, size: int, start: int, biome: int, rotation: int, mirror: bool, x: int, y: int, z: int, sx: int, sy: int, sz: int}|null
	 */
	public function getStructureVariant(string $type, int $x, int $z) : ?array{
	}

	/**
	 * @return list<array{name: string, x: int, y: int, z: int, bb0x: int, bb0y: int, bb0z: int, bb1x: int, bb1y: int, bb1z: int, rotation: int, type: int, additionalData: int, chests: list<array{x: int, z: int, lootSeed: int, lootTable: string}>}>
	 */
	public function getStructurePieces(string $type, int $x, int $z, int $maxPieces = 256) : array{
	}

	/** @return list<array{x: int, z: int}> */
	public function getStrongholds(int $limit = 128) : array{
	}

	public function isViableEndCityTerrain(int $x, int $z) : bool{
	}

	/** @return list<array{x: int, z: int}> */
	public function getFixedEndGateways() : array{
	}

	/** @return array{chunkX: int, chunkZ: int, x: int, z: int} */
	public function getLinkedEndGateway(int $srcX, int $srcZ) : array{
	}

	/** @return array{small: int, church: int, library: int, woodHut: int, butcher: int, farmLarge: int, farmSmall: int, blacksmith: int, large: int} */
	public function getVillageHouseList(int $chunkX, int $chunkZ) : array{
	}

	/**
	 * @return list<array{item: string, count: int, enchantments: list<array{id: string, level: int}>, effect: ?array{id: string, duration: int}}>
	 */
	public static function generateLoot(string $lootTable, int $lootSeed, int $mcVersion = self::MC_1_21) : array{
	}

	public static function isQuadBase(string $type, int $seed, int $mcVersion = self::MC_1_21, int $radius = 128) : float{
	}

	public static function getQuadHutConstellation(int $seed) : int{
	}

	/** @return list<array{regX: int, regZ: int}> */
	public static function scanForQuads(string $type, int $seed, int $regX, int $regZ, int $regW, int $regH, int $mcVersion = self::MC_1_21, int $radius = 128, int $limit = 64) : array{
	}

	/**
	 * @param list<array{x: int, z: int}> $positions
	 * @return array{x: int, z: int, spaces: int}
	 */
	public static function getOptimalAfk(array $positions, int $ax, int $ay, int $az) : array{
	}

	/**
	 * @param list<int> $required
	 * @param list<int> $excluded
	 * @param list<int> $matchAny
	 */
	public function checkForBiomes(int $x, int $z, int $w, int $h, array $required, array $excluded = [], array $matchAny = [], int $scale = 4, int $y = 0) : bool{
	}

	/** @return list<array{x: int, z: int, size: int}> */
	public function getBiomeCenters(int $x, int $z, int $w, int $h, int $biomeId, int $minSize = 1, int $tolerance = 1, int $limit = 64) : array{
	}

	/** @param list<int> $targetBiomes */
	public function monteCarloBiomes(int $x, int $z, int $w, int $h, array $targetBiomes, float $coverage, float $confidence = 0.95, int $scale = 4, int $y = 0) : bool{
	}

	public static function javaToBedrockBiome(int $javaBiomeId) : int{
	}
}
