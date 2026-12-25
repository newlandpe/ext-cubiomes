<?php

declare(strict_types=1);

namespace CubiomesGen\structure;

use pocketmine\block\Block;

/**
 * An immutable structure piece. Positions are relative to its minimum corner;
 * a position without an entry is "void" and leaves the world untouched.
 */
final class StructureTemplate{

	/** @var array<int, StructureTemplate> */
	private array $rotations = [];
	/** @var array<int, StructureTemplate> */
	private array $mirrors = [];

	/**
	 * @param array<int, int>   $blocks     index() => block state ID
	 * @param array<int, Block> $tileBlocks index() => block which needs a tile entity
	 * @param list<Jigsaw>      $jigsaws
	 * @param list<int>         $markers    index() of places marked for decoration
	 */
	public function __construct(
		public readonly int $sizeX,
		public readonly int $sizeY,
		public readonly int $sizeZ,
		public readonly array $blocks,
		public readonly array $tileBlocks = [],
		public readonly array $jigsaws = [],
		public readonly array $markers = []
	){}

	public function index(int $x, int $y, int $z) : int{
		return ($x * $this->sizeY + $y) * $this->sizeZ + $z;
	}

	/** @return array{int, int, int} */
	public function position(int $index) : array{
		$z = $index % $this->sizeZ;
		$rest = intdiv($index, $this->sizeZ);
		return [intdiv($rest, $this->sizeY), $rest % $this->sizeY, $z];
	}

	/** This template turned clockwise (seen from above) by $turns * 90 degrees. */
	public function rotated(int $turns) : self{
		$turns &= 3;
		return $turns === 0 ? $this : ($this->rotations[$turns] ??= $this->rotate($turns));
	}

	private function rotate(int $turns) : self{
		[$sizeX, $sizeZ] = ($turns & 1) === 1 ? [$this->sizeZ, $this->sizeX] : [$this->sizeX, $this->sizeZ];
		$map = fn(int $x, int $z) : array => match($turns){
			1 => [$this->sizeZ - 1 - $z, $x],
			2 => [$this->sizeX - 1 - $x, $this->sizeZ - 1 - $z],
			default => [$z, $this->sizeX - 1 - $x],
		};
		$newIndex = function(int $index) use ($map, $sizeZ) : int{
			[$x, $y, $z] = $this->position($index);
			[$rx, $rz] = $map($x, $z);
			return ($rx * $this->sizeY + $y) * $sizeZ + $rz;
		};

		$blocks = [];
		$cache = [];
		foreach($this->blocks as $index => $id){
			$blocks[$newIndex($index)] = $cache[$id] ??= BlockRotator::rotateStateId($id, $turns);
		}
		$tiles = [];
		foreach($this->tileBlocks as $index => $block){
			$tiles[$newIndex($index)] = BlockRotator::rotate($block, $turns);
		}
		$jigsaws = [];
		foreach($this->jigsaws as $j){
			[$rx, $rz] = $map($j->x, $j->z);
			$jigsaws[] = new Jigsaw($rx, $j->y, $rz, BlockRotator::facing($j->front, $turns), $j->name, $j->target, $j->pool);
		}
		return new self($sizeX, $this->sizeY, $sizeZ, $blocks, $tiles, $jigsaws, array_map($newIndex, $this->markers));
	}

	/** This template reflected: west to east if $flipX, else north to south. */
	public function mirrored(bool $flipX) : self{
		return $this->mirrors[(int) $flipX] ??= $this->mirror($flipX);
	}

	private function mirror(bool $flipX) : self{
		$newIndex = function(int $index) use ($flipX) : int{
			[$x, $y, $z] = $this->position($index);
			return $flipX ? $this->index($this->sizeX - 1 - $x, $y, $z) : $this->index($x, $y, $this->sizeZ - 1 - $z);
		};
		$blocks = [];
		$cache = [];
		foreach($this->blocks as $index => $id){
			$blocks[$newIndex($index)] = $cache[$id] ??= BlockRotator::mirrorStateId($id, $flipX);
		}
		$tiles = [];
		foreach($this->tileBlocks as $index => $block){
			$tiles[$newIndex($index)] = BlockRotator::mirror($block, $flipX);
		}
		return new self($this->sizeX, $this->sizeY, $this->sizeZ, $blocks, $tiles);
	}

	/**
	 * Several templates combined into one. Later parts overwrite earlier ones.
	 *
	 * @param list<array{StructureTemplate, int, int, int}> $parts template and its offset
	 */
	public static function merge(array $parts) : self{
		$min = $max = [0, 0, 0];
		foreach($parts as [$t, $x, $y, $z]){
			$min = [min($min[0], $x), min($min[1], $y), min($min[2], $z)];
			$max = [max($max[0], $x + $t->sizeX), max($max[1], $y + $t->sizeY), max($max[2], $z + $t->sizeZ)];
		}
		[$sx, $sy, $sz] = [$max[0] - $min[0], $max[1] - $min[1], $max[2] - $min[2]];
		$blocks = $tiles = [];
		foreach($parts as [$t, $x, $y, $z]){
			foreach($t->blocks as $index => $id){
				[$bx, $by, $bz] = $t->position($index);
				$key = (($bx + $x - $min[0]) * $sy + $by + $y - $min[1]) * $sz + $bz + $z - $min[2];
				$blocks[$key] = $id;
				unset($tiles[$key]);
				if(isset($t->tileBlocks[$index])){
					$tiles[$key] = $t->tileBlocks[$index];
				}
			}
		}
		return new self($sx, $sy, $sz, $blocks, $tiles);
	}
}
