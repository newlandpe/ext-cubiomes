<?php

declare(strict_types=1);

namespace CubiomesGen\structure;

use pocketmine\math\Facing;
use pocketmine\utils\Random;
use function array_shift;
use function count;
use function str_contains;
use function str_ends_with;

/**
 * A compact take on the vanilla jigsaw algorithm: breadth-first from a start
 * piece, attaching to every jigsaw a random compatible piece of its pool which
 * does not collide with the others.
 */
final class JigsawAssembler{

	private const MAX_PIECES = 160;
	private const SEA_LEVEL = 62;

	/** pools which only spawn entities or vanilla "features" */
	private const SKIPPED_POOLS = ["villagers", "animals", "cats", "sheep", "iron_golem", "trees"];

	/**
	 * @var list<array{template: StructureTemplate, x: int, y: int, z: int, terrain: bool, depth: int}>
	 */
	private array $pieces = [];

	/**
	 * @param \Closure(int, int) : int $surface world (x, z) => surface height
	 * @param int $radius pieces stay within this distance of the start
	 * @param bool $flat collision by footprint only (heights follow the terrain)
	 */
	public function __construct(
		private readonly StructureLibrary $library,
		private readonly Random $random,
		private readonly \Closure $surface,
		private readonly int $centerX,
		private readonly int $centerZ,
		private readonly int $radius,
		private readonly int $maxDepth,
		private readonly bool $flat
	){}

	/**
	 * @return list<array{template: StructureTemplate, x: int, y: int, z: int, terrain: bool, depth: int}>
	 */
	public function assemble(StructureTemplate $start, int $x, int $y, int $z) : array{
		$this->pieces = [["template" => $start, "x" => $x, "y" => $y, "z" => $z, "terrain" => false, "depth" => 0]];
		$queue = [0];
		while($queue !== [] && count($this->pieces) < self::MAX_PIECES){
			$parentIndex = array_shift($queue);
			$parent = $this->pieces[$parentIndex];
			foreach($this->shuffle($parent["template"]->jigsaws) as $jigsaw){
				$child = $this->attach($parent, $jigsaw);
				if($child !== null && count($this->pieces) < self::MAX_PIECES){
					$this->pieces[] = $child;
					$queue[] = count($this->pieces) - 1;
				}
			}
		}
		return $this->pieces;
	}

	/**
	 * @param array{template: StructureTemplate, x: int, y: int, z: int, terrain: bool, depth: int} $parent
	 * @return array{template: StructureTemplate, x: int, y: int, z: int, terrain: bool, depth: int}|null
	 */
	private function attach(array $parent, Jigsaw $jigsaw) : ?array{
		if($jigsaw->pool === "" || $jigsaw->pool === "minecraft:empty"){
			return null;
		}
		foreach(self::SKIPPED_POOLS as $skipped){
			if(str_ends_with($jigsaw->pool, "/$skipped")){
				return null;
			}
		}
		$depth = $parent["depth"] + 1;
		$pool = $jigsaw->pool;
		if($depth > $this->maxDepth){
			//close open streets with a terminator
			if($depth > $this->maxDepth + 1 || !str_ends_with($pool, "/streets")){
				return null;
			}
			$pool = substr($pool, 0, -7) . "terminators";
		}

		[$dx, $dy, $dz] = [0, 0, 0];
		match($jigsaw->front){
			Facing::DOWN => $dy = -1,
			Facing::UP => $dy = 1,
			Facing::NORTH => $dz = -1,
			Facing::SOUTH => $dz = 1,
			Facing::WEST => $dx = -1,
			default => $dx = 1,
		};
		$sourceX = $parent["x"] + $jigsaw->x;
		$sourceY = $parent["y"] + $jigsaw->y;
		$sourceZ = $parent["z"] + $jigsaw->z;
		$targetX = $sourceX + $dx;
		$targetY = $sourceY + $dy;
		$targetZ = $sourceZ + $dz;
		$inside = self::contains($parent, $targetX, $targetY, $targetZ);
		$vertical = Facing::axis($jigsaw->front) === \pocketmine\math\Axis::Y;

		foreach($this->shuffle($this->library->pool($pool)) as $name){
			$template = $this->library->template($name);
			if($template === null || $template->jigsaws === []){
				continue;
			}
			$terrain = str_contains($name, "/streets/") || str_contains($name, "/terminators/");
			foreach($this->shuffle([0, 1, 2, 3]) as $turns){
				$rotated = $template->rotated($turns);
				foreach($this->shuffle($rotated->jigsaws) as $other){
					if($other->name !== $jigsaw->target || $other->front !== Facing::opposite($jigsaw->front)){
						continue;
					}
					$x = $targetX - $other->x;
					$z = $targetZ - $other->z;
					if($parent["terrain"] && !$terrain){
						//a building next to a street stands on the ground there
						//never below the water line: a house would become a hole in the river
						$ground = ($this->surface)($targetX, $targetZ);
						$y = ($this->flat ? max($ground, self::SEA_LEVEL) : $ground) + 1 - $other->y;
					}elseif($terrain && !$parent["terrain"]){
						$y = $sourceY - 1;
					}else{
						$y = $targetY - $other->y;
					}
					$child = ["template" => $rotated, "x" => $x, "y" => $y, "z" => $z, "terrain" => $terrain, "depth" => $depth];
					if($this->fits($child, $parent, $inside, $vertical)){
						return $child;
					}
					continue 2; //the same position for this rotation would collide again
				}
			}
		}
		return null;
	}

	/** @param array{template: StructureTemplate, x: int, y: int, z: int} $piece */
	private static function contains(array $piece, int $x, int $y, int $z) : bool{
		$t = $piece["template"];
		return $x >= $piece["x"] && $x < $piece["x"] + $t->sizeX
			&& $y >= $piece["y"] && $y < $piece["y"] + $t->sizeY
			&& $z >= $piece["z"] && $z < $piece["z"] + $t->sizeZ;
	}

	/**
	 * @param array{template: StructureTemplate, x: int, y: int, z: int, terrain: bool, depth: int} $child
	 * @param array{template: StructureTemplate, x: int, y: int, z: int, terrain: bool, depth: int} $parent
	 */
	private function fits(array $child, array $parent, bool $inside, bool $vertical) : bool{
		$t = $child["template"];
		if($child["x"] < $this->centerX - $this->radius || $child["x"] + $t->sizeX > $this->centerX + $this->radius
			|| $child["z"] < $this->centerZ - $this->radius || $child["z"] + $t->sizeZ > $this->centerZ + $this->radius){
			return false;
		}
		foreach($this->pieces as $piece){
			//decorations standing on, or placed inside of, their parent
			if(($inside || ($vertical && $this->flat)) && $piece === $parent){
				continue;
			}
			$o = $piece["template"];
			if($child["x"] >= $piece["x"] + $o->sizeX || $child["x"] + $t->sizeX <= $piece["x"]
				|| $child["z"] >= $piece["z"] + $o->sizeZ || $child["z"] + $t->sizeZ <= $piece["z"]){
				continue;
			}
			if(!$this->flat && ($child["y"] >= $piece["y"] + $o->sizeY || $child["y"] + $t->sizeY <= $piece["y"])){
				continue;
			}
			//a piece placed inside of its parent may overlap the parent's ancestors too
			if($inside && self::contains($piece, $parent["x"], $parent["y"], $parent["z"])){
				continue;
			}
			return false;
		}
		return true;
	}

	/**
	 * @template T
	 * @param array<T> $items
	 * @return list<T>
	 */
	private function shuffle(array $items) : array{
		$items = array_values($items);
		for($i = count($items) - 1; $i > 0; --$i){
			$j = $this->random->nextBoundedInt($i + 1);
			[$items[$i], $items[$j]] = [$items[$j], $items[$i]];
		}
		return $items;
	}
}
