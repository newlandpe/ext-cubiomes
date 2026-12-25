<?php

declare(strict_types=1);

namespace CubiomesGen\structure;

use Cubiomes\WorldGenerator;
use pocketmine\block\RuntimeBlockStateRegistry;
use pocketmine\block\utils\CoralType;
use pocketmine\block\VanillaBlocks;
use pocketmine\utils\Random;
use function array_key_first;
use function count;
use function hash;
use function hexdec;
use function max;
use function min;
use function substr;

/**
 * Decides which pieces make up a structure and where they go. The result is a
 * pure function of (seed, type, position), so every chunk which a structure
 * touches arrives at the same plan on its own.
 */
final class StructurePlanner{

	private const SEA_LEVEL = 62;
	private const CACHE_SIZE = 64;

	/** @var array<string, list<PlacedPiece>> */
	private array $cache = [];

	public function __construct(
		private readonly StructureLibrary $library,
		private readonly WorldGenerator $native,
		private readonly int $seed
	){}

	/**
	 * @param array{type: string, x: int, z: int} $structure an entry of getStructuresForChunk()
	 * @return list<PlacedPiece> empty for structures without templates
	 */
	public function plan(array $structure) : array{
		["type" => $type, "x" => $x, "z" => $z] = $structure;
		$key = "$type:$x:$z";
		if(!isset($this->cache[$key])){
			if(count($this->cache) >= self::CACHE_SIZE){
				unset($this->cache[array_key_first($this->cache)]);
			}
			$random = new Random((int) hexdec(substr(hash("xxh64", "$this->seed:$key"), 0, 8)) & 0x7fffffff);
			$this->cache[$key] = match($type){
				"village" => $this->village($random, $x, $z),
				"pillager_outpost" => $this->outpost($random, $x, $z),
				"trail_ruins" => $this->trailRuins($random, $x, $z),
				"ancient_city" => $this->ancientCity($random, $x, $z),
				"igloo" => $this->igloo($random, $x, $z),
				"shipwreck" => $this->shipwreck($random, $x, $z),
				"ocean_ruin" => $this->oceanRuin($random, $x, $z),
				"ruined_portal" => $this->ruinedPortal($random, $x, $z),
				"mansion" => $this->mansion($random, $x, $z),
				"fossil" => $this->fossil($random, $x, $z, false),
				"deep_fossil" => $this->fossil($random, $x, $z, true),
				"coral" => $this->coral($random, $x, $z),
				default => [], //hard-coded in the server: no template files
			};
		}
		return $this->cache[$key];
	}

	private function surface(int $x, int $z) : int{
		return $this->native->getSurfaceHeight($x, $z);
	}

	private function biome(int $x, int $z) : int{
		return $this->native->getJavaBiomeAt($x, max(self::SEA_LEVEL, $this->surface($x, $z)), $z);
	}

	/** @param list<string> $names */
	private function pick(Random $random, array $names) : ?StructureTemplate{
		return $names === [] ? null : $this->library->template($names[$random->nextBoundedInt(count($names))]);
	}

	/** A single rotated template centred on the start chunk. */
	private function single(Random $random, ?StructureTemplate $template, int $x, int $z, int $sink, int $flags, bool $onSea = false) : array{
		if($template === null){
			return [];
		}
		$template = $template->rotated($random->nextBoundedInt(4));
		$px = $x + 8 - ($template->sizeX >> 1);
		$pz = $z + 8 - ($template->sizeZ >> 1);
		$ground = $this->surface($x + 8, $z + 8);
		if($onSea){
			$ground = max($ground, self::SEA_LEVEL);
		}
		if($ground < self::SEA_LEVEL){
			$flags = ($flags & ~(PlacedPiece::CLEAR | PlacedPiece::FOUNDATION)) | PlacedPiece::FLOOD;
		}
		return [new PlacedPiece($template, $px, $ground - $sink, $pz, $flags, VanillaBlocks::DIRT()->getStateId())];
	}

	private function village(Random $random, int $x, int $z) : array{
		$style = match($this->biome($x + 8, $z + 8)){
			2, 17, 130 => "desert",
			35, 36, 163, 164 => "savanna",
			12, 13, 26, 30, 31, 140 => "snowy",
			5, 19, 133 => "taiga",
			default => "plains",
		};
		$start = $this->pick($random, $this->library->pool("village/$style/town_centers"));
		if($start === null){
			return [];
		}
		$start = $start->rotated($random->nextBoundedInt(4));
		$px = $x + 8 - ($start->sizeX >> 1);
		$pz = $z + 8 - ($start->sizeZ >> 1);
		$y = max(self::SEA_LEVEL, $this->surface($x + 8, $z + 8));
		$assembler = new JigsawAssembler($this->library, $random, $this->surface(...), $x + 8, $z + 8, 88, 6, true);
		$foundation = ($style === "desert" ? VanillaBlocks::SANDSTONE() : VanillaBlocks::DIRT())->getStateId();

		$pieces = [];
		foreach($assembler->assemble($start, $px, $y, $pz) as $p){
			$flags = $p["terrain"] ? PlacedPiece::TERRAIN : PlacedPiece::CLEAR | PlacedPiece::FOUNDATION;
			$pieces[] = new PlacedPiece($p["template"], $p["x"], $p["y"], $p["z"], $flags, $foundation);
		}
		return $pieces;
	}

	private function outpost(Random $random, int $x, int $z) : array{
		$tower = $this->library->template("pillageroutpost/watchtower");
		$flags = PlacedPiece::CLEAR | PlacedPiece::FOUNDATION;
		$pieces = $this->single($random, $tower, $x, $z, 0, $flags, true);
		if($pieces === []){
			return [];
		}
		$features = ["feature_cage1", "feature_cage2", "feature_logs", "feature_targets", "feature_tent1", "feature_tent2"];
		//one feature in up to three of the four directions around the tower
		foreach([[-18, -4], [14, -4], [-4, -18], [-4, 14]] as $i => [$dx, $dz]){
			if($i === 3 || $random->nextBoundedInt(2) === 0){
				continue;
			}
			$feature = $this->library->template("pillageroutpost/" . $features[$random->nextBoundedInt(count($features))]);
			if($feature !== null){
				$fx = $x + 8 + $dx;
				$fz = $z + 8 + $dz;
				$pieces[] = new PlacedPiece($feature, $fx, max(self::SEA_LEVEL, $this->surface($fx + 4, $fz + 4)), $fz,
					$flags, VanillaBlocks::DIRT()->getStateId());
			}
		}
		return $pieces;
	}

	/** @return list<PlacedPiece> */
	private function buried(Random $random, ?StructureTemplate $start, int $x, int $y, int $z, int $radius, int $depth) : array{
		if($start === null){
			return [];
		}
		$assembler = new JigsawAssembler($this->library, $random, $this->surface(...), $x + 8, $z + 8, $radius, $depth, false);
		$pieces = [];
		foreach($assembler->assemble($start, $x + 8 - ($start->sizeX >> 1), $y, $z + 8 - ($start->sizeZ >> 1)) as $p){
			$pieces[] = new PlacedPiece($p["template"], $p["x"], $p["y"], $p["z"]);
		}
		return $pieces;
	}

	private function trailRuins(Random $random, int $x, int $z) : array{
		$start = $this->pick($random, ["trail_ruins/tower/tower_1", "trail_ruins/tower/tower_2",
			"trail_ruins/tower/tower_3", "trail_ruins/tower/tower_4", "trail_ruins/tower/tower_5"]);
		return $this->buried($random, $start?->rotated($random->nextBoundedInt(4)), $x, $this->surface($x + 8, $z + 8) - 15, $z, 72, 7);
	}

	private function ancientCity(Random $random, int $x, int $z) : array{
		$start = $this->pick($random, $this->library->pool("ancient_city/city_center"));
		//vanilla puts the city anchor, 24 blocks above the floor, at y = -27
		return $this->buried($random, $start?->rotated($random->nextBoundedInt(4)), $x, -51, $z, 116, 7);
	}

	private function igloo(Random $random, int $x, int $z) : array{
		$basement = $random->nextBoundedInt(2) === 0;
		$template = $this->library->template($basement ? "igloo/igloo_top_trapdoor" : "igloo/igloo_top_no_trapdoor");
		if($basement && $template !== null){
			$template = $this->iglooWithBasement($template, 4 + $random->nextBoundedInt(8));
		}
		if($template === null){
			return [];
		}
		//no flooded huts where the biome edge dips below the water line
		if($this->surface($x + 8, $z + 8) < self::SEA_LEVEL){
			return [];
		}
		$sink = 0;
		if($basement){
			//keep the lab above bedrock
			$ground = $this->surface($x + 8, $z + 8);
			$top = $this->library->template("igloo/igloo_top_trapdoor");
			$sink = $template->sizeY - ($top?->sizeY ?? 0);
			if($ground - $sink < -50){
				return [];
			}
		}
		return $this->single($random, $template, $x, $z, $sink, PlacedPiece::CLEAR);
	}

	/** Stacks laboratory, ladder shaft and hut so that ladders meet the trapdoor. */
	private function iglooWithBasement(StructureTemplate $top, int $segments) : StructureTemplate{
		$middle = $this->library->template("igloo/igloo_middle");
		$bottom = $this->library->template("igloo/igloo_bottom");
		$trapdoor = self::find($top, static fn(int $id) => self::isA($id, "Trapdoor"));
		$shaft = $middle === null ? null : self::find($middle, static fn(int $id) => self::isA($id, "Ladder"));
		$exit = $bottom === null ? null : self::find($bottom, static fn(int $id) => self::isA($id, "Ladder"));
		if($trapdoor === null || $shaft === null || $exit === null){
			return $top;
		}
		[$x, , $z] = $trapdoor;
		$parts = [[$bottom, $x - $exit[0], -$segments * $middle->sizeY - $bottom->sizeY, $z - $exit[2]]];
		for($i = 1; $i <= $segments; ++$i){
			$parts[] = [$middle, $x - $shaft[0], -$i * $middle->sizeY, $z - $shaft[2]];
		}
		$parts[] = [$top, 0, 0, 0];
		return StructureTemplate::merge($parts);
	}

	private static function isA(int $stateId, string $class) : bool{
		$block = \pocketmine\block\RuntimeBlockStateRegistry::getInstance()->fromStateId($stateId);
		return $block instanceof ("pocketmine\\block\\$class");
	}

	/**
	 * @param \Closure(int) : bool $matches
	 * @return array{int, int, int}|null
	 */
	private static function find(StructureTemplate $t, \Closure $matches) : ?array{
		foreach($t->blocks as $index => $id){
			if($matches($id)){
				return $t->position($index);
			}
		}
		return null;
	}

	private function shipwreck(Random $random, int $x, int $z) : array{
		$ships = $this->library->pool("shipwreck");
		$beached = $this->surface($x + 8, $z + 8) >= self::SEA_LEVEL - 2;
		if($beached){
			$ships = array_values(array_filter($ships, static fn(string $n) => !str_contains($n, "upsidedown")));
		}
		return $this->single($random, $this->pick($random, $ships), $x, $z, $beached ? 3 : 1, PlacedPiece::FLOOD);
	}

	private function oceanRuin(Random $random, int $x, int $z) : array{
		//warm_ocean, lukewarm_ocean, deep_lukewarm_ocean, deep_warm_ocean
		$warm = in_array($this->biome($x + 8, $z + 8), [44, 45, 47, 48], true);
		$big = $random->nextBoundedInt(10) < 3;
		$ruins = array_values(array_filter($this->library->pool("ruin"), static function(string $n) use ($warm, $big) : bool{
			return str_contains($n, "warm") === $warm && str_contains($n, "big") === $big
				&& ($warm || str_ends_with($n, "_brick"));
		}));
		return $this->single($random, $this->pick($random, $ruins), $x, $z, 1, PlacedPiece::FLOOD);
	}

	private function ruinedPortal(Random $random, int $x, int $z) : array{
		$giant = $random->nextBoundedInt(20) === 0;
		$name = "ruined_portal/" . ($giant ? "giant_portal_" . (1 + $random->nextBoundedInt(3))
			: "portal_" . (1 + $random->nextBoundedInt(10)));
		return $this->single($random, $this->library->template($name), $x, $z, 2, PlacedPiece::CLEAR);
	}

	private function mansion(Random $random, int $x, int $z) : array{
		$rotation = $random->nextBoundedInt(4);
		$ox = $x + 7;
		$oz = $z + 7;
		//as in vanilla: stand on the lowest of four points, and not in water
		[$dx, $dz] = [[5, 5], [-5, 5], [-5, -5], [5, -5]][$rotation];
		$ground = min($this->surface($ox, $oz), $this->surface($ox + $dx, $oz),
			$this->surface($ox, $oz + $dz), $this->surface($ox + $dx, $oz + $dz));
		if($ground < 60){
			return [];
		}
		$foundation = VanillaBlocks::COBBLESTONE()->getStateId();
		$pieces = [];
		foreach(MansionLayout::generate($random, $rotation) as [$name, $px, $py, $pz, $turns, $mirror]){
			$template = $this->library->template("mansion/$name");
			if($template === null){
				return []; //half a mansion is worse than none
			}
			//the far corner, mirrored and turned about the origin like every block
			[$fx, $fz] = [$template->sizeX - 1, $template->sizeZ - 1];
			if($mirror !== null){
				$template = $template->mirrored($mirror);
				$mirror ? $fx = -$fx : $fz = -$fz;
			}
			[$fx, $fz] = match($turns){
				0 => [$fx, $fz],
				1 => [-$fz, $fx],
				2 => [-$fx, -$fz],
				default => [$fz, -$fx],
			};
			$flags = PlacedPiece::CLEAR | ($py === 0 ? PlacedPiece::FOUNDATION : 0);
			$pieces[] = new PlacedPiece($template->rotated($turns), $ox + $px + min(0, $fx), $ground + 1 + $py,
				$oz + $pz + min(0, $fz), $flags, $foundation);
		}
		return $pieces;
	}

	/** Buried bones with a few ores in them: coal near the surface, diamonds deep down. */
	private function fossil(Random $random, int $x, int $z, bool $deep) : array{
		$name = $random->nextBoundedInt(2) === 0 ? "fossil_skull_0" : "fossil_spine_0";
		$template = $this->library->template("fossils/$name" . (1 + $random->nextBoundedInt(4)));
		if($template === null){
			return [];
		}
		//BDS has the bones only: add the ores and let a few blocks go missing
		$ore = ($deep ? VanillaBlocks::DEEPSLATE_DIAMOND_ORE() : VanillaBlocks::COAL_ORE())->getStateId();
		$blocks = [];
		foreach($template->blocks as $index => $id){
			$roll = $random->nextBoundedInt(20);
			if($roll >= 2){
				$blocks[$index] = $roll < 4 ? $ore : $id;
			}
		}
		$bones = (new StructureTemplate($template->sizeX, $template->sizeY, $template->sizeZ, $blocks))
			->rotated($random->nextBoundedInt(4));
		$y = $deep ? -55 + $random->nextBoundedInt(40) : $this->surface($x + 8, $z + 8) - 15 - $random->nextBoundedInt(10);
		return [new PlacedPiece($bones, $x + $random->nextBoundedInt(8), $y, $z + $random->nextBoundedInt(8))];
	}

	/**
	 * A coral crust: the template gives its shape in dead coral and marks where
	 * plants may grow; it gets one colour and random decorations.
	 */
	private function coral(Random $random, int $x, int $z) : array{
		$name = $random->nextBoundedInt(2) === 0 ? "crust" . (1 + $random->nextBoundedInt(5))
			: "outcropping" . (1 + $random->nextBoundedInt(6));
		$template = $this->library->template("coralcrust/$name");
		if($template === null){
			return [];
		}
		$px = $x + $random->nextBoundedInt(8);
		$pz = $z + $random->nextBoundedInt(8);
		$y = $this->surface($px + ($template->sizeX >> 1), $pz + ($template->sizeZ >> 1)) - 1;
		if($y + $template->sizeY >= self::SEA_LEVEL){
			return []; //must stay under water
		}
		$types = CoralType::cases();
		$type = $types[$random->nextBoundedInt(count($types))];
		$dead = VanillaBlocks::CORAL_BLOCK()->getTypeId();
		$live = VanillaBlocks::CORAL_BLOCK()->setCoralType($type)->setDead(false)->getStateId();
		$registry = RuntimeBlockStateRegistry::getInstance();

		$blocks = [];
		foreach($template->blocks as $index => $id){
			$blocks[$index] = $registry->fromStateId($id)->getTypeId() === $dead ? $live : $id;
		}
		foreach($template->markers as $index){
			[, $my] = $template->position($index);
			//index() grows by sizeZ with every step up
			$below = $my > 0 ? ($blocks[$index - $template->sizeZ] ?? null) : null;
			if($below !== $live){
				continue;
			}
			$roll = $random->nextBoundedInt(20);
			$plant = match(true){
				$roll < 8 => VanillaBlocks::CORAL()->setCoralType($types[$random->nextBoundedInt(count($types))])->setDead(false),
				$roll < 12 => VanillaBlocks::CORAL_FAN()->setCoralType($types[$random->nextBoundedInt(count($types))])->setDead(false),
				$roll < 14 => VanillaBlocks::SEA_PICKLE()->setCount(1 + $random->nextBoundedInt(4))->setUnderwater(true),
				default => null,
			};
			if($plant !== null){
				$blocks[$index] = $plant->getStateId();
			}
		}
		$reef = (new StructureTemplate($template->sizeX, $template->sizeY, $template->sizeZ, $blocks))
			->rotated($random->nextBoundedInt(4));
		return [new PlacedPiece($reef, $px, $y, $pz, PlacedPiece::FLOOD)];
	}
}
