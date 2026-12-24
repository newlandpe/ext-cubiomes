<?php

declare(strict_types=1);

namespace CubiomesGen;

use Cubiomes\WorldGenerator;
use pocketmine\block\Block;
use pocketmine\block\utils\DyeColor;
use pocketmine\block\VanillaBlocks;
use pocketmine\math\Vector3;
use pocketmine\world\ChunkManager;
use pocketmine\world\format\Chunk;
use pocketmine\world\format\SubChunk;
use pocketmine\world\generator\Generator;
use pocketmine\world\generator\InvalidGeneratorOptionsException;
use function count;
use function max;

/**
 * PocketMine creates one instance per AsyncWorker thread, so every thread owns
 * an independent native generator.
 *
 * Generator options (preset): "" for the newest supported version, or one of
 * the keys of self::VERSIONS, e.g. "1.20".
 */
final class CubiomesWorldGenerator extends Generator{

	private const VERSIONS = [
		"" => \Cubiomes\MC_1_21,
		"1.18" => \Cubiomes\MC_1_18,
		"1.19" => \Cubiomes\MC_1_19,
		"1.20" => \Cubiomes\MC_1_20,
		"1.21" => \Cubiomes\MC_1_21,
	];

	private WorldGenerator $native;

	public function __construct(int $seed, string $preset){
		parent::__construct($seed, $preset);
		$this->native = new WorldGenerator($seed, self::blockStateMap(), self::parseVersion($preset));
	}

	/** @throws InvalidGeneratorOptionsException */
	public static function parseVersion(string $preset) : int{
		return self::VERSIONS[$preset] ?? throw new InvalidGeneratorOptionsException(
			"Unknown cubiomes generator option \"$preset\" (expected 1.18, 1.19, 1.20, 1.21 or empty)"
		);
	}

	/**
	 * First dry land found walking away from the origin. The height does not
	 * depend on the version, only biomes do.
	 */
	public static function findSpawn(int $seed) : Vector3{
		$native = new WorldGenerator($seed, self::blockStateMap());
		for($radius = 0; $radius <= 4096; $radius += 64){
			foreach([[$radius, 0], [0, $radius], [-$radius, 0], [0, -$radius]] as [$x, $z]){
				$y = $native->getSurfaceHeight($x, $z);
				if($y >= 63){
					return new Vector3($x, $y + 2, $z);
				}
			}
		}
		return new Vector3(0, max(64, $native->getSurfaceHeight(0, 0) + 2), 0);
	}

	/** @return array<string, int> */
	private static function blockStateMap() : array{
		$blocks = [
			"air" => VanillaBlocks::AIR(),
			"stone" => VanillaBlocks::STONE(),
			"deepslate" => VanillaBlocks::DEEPSLATE(),
			"bedrock" => VanillaBlocks::BEDROCK(),
			"water" => VanillaBlocks::WATER(),
			"grass" => VanillaBlocks::GRASS(),
			"dirt" => VanillaBlocks::DIRT(),
			"sand" => VanillaBlocks::SAND(),
			"gravel" => VanillaBlocks::GRAVEL(),
			"snow" => VanillaBlocks::SNOW_LAYER(),
			"snow_block" => VanillaBlocks::SNOW(),
			"ice" => VanillaBlocks::ICE(),
			"packed_ice" => VanillaBlocks::PACKED_ICE(),
			"lava" => VanillaBlocks::LAVA(),
			"sandstone" => VanillaBlocks::SANDSTONE(),
			"red_sand" => VanillaBlocks::RED_SAND(),
			"terracotta" => VanillaBlocks::HARDENED_CLAY(),
			"orange_terracotta" => VanillaBlocks::STAINED_CLAY()->setColor(DyeColor::ORANGE),
			"mycelium" => VanillaBlocks::MYCELIUM(),
			"podzol" => VanillaBlocks::PODZOL(),
			"mud" => VanillaBlocks::MUD(),
			"calcite" => VanillaBlocks::CALCITE(),
		];
		$map = [];
		foreach($blocks as $name => $block){
			$map[$name] = $block->getStateId();
		}
		return $map;
	}

	public function generateChunk(ChunkManager $world, int $chunkX, int $chunkZ) : void{
		[$blocks, $biomes] = $this->native->generateChunk($chunkX, $chunkZ);

		$subChunks = [];
		foreach($blocks as $y => $layer){
			$palette = $layer->getPalette();
			$isAir = count($palette) === 1 && $palette[0] === Block::EMPTY_STATE_ID;
			$subChunks[$y] = new SubChunk(Block::EMPTY_STATE_ID, $isAir ? [] : [$layer], $biomes[$y]);
		}
		$world->setChunk($chunkX, $chunkZ, new Chunk($subChunks, false));
	}

	public function populateChunk(ChunkManager $world, int $chunkX, int $chunkZ) : void{
		//vegetation, ores and structures are not implemented yet
	}
}
