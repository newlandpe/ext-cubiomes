<?php

declare(strict_types=1);

namespace CubiomesGen\structure;

use pocketmine\utils\Random;
use function array_fill;
use function count;

/**
 * The woodland mansion plan, which the server has in code instead of data: a
 * floor plan on an 11x11 grid of 8x8 cells and the room templates which fill it.
 * The rules follow the vanilla generator; the random sequence does not, so the
 * rooms differ from a Java world with the same seed.
 *
 * Directions are quarter turns clockwise from east.
 */
final class MansionLayout{

	private const EAST = 0;
	private const SOUTH = 1;
	private const WEST = 2;
	private const NORTH = 3;
	private const UP = 4;
	private const STEP = [[1, 0], [0, 1], [-1, 0], [0, -1]];

	private const SIZE = 11;
	private const ENTRANCE_X = 7;
	private const ENTRANCE_Y = 4;

	//grid cells
	private const CORRIDOR = 1;
	private const ROOM = 2;
	private const START = 3;
	private const BLOCKED = 5;
	//room cells: id in the low bits
	private const ID = 0x0ffff;
	private const TYPE = 0xf0000;
	private const TYPE_1x1 = 0x10000;
	private const TYPE_1x2 = 0x20000;
	private const TYPE_2x2 = 0x40000;
	private const ORIGIN = 0x100000;
	private const DOOR = 0x200000;
	private const STAIRS = 0x400000;
	private const PORCH = 0x800000;

	/** @var list<int> */
	private array $base;
	/** @var list<int> */
	private array $third;
	/** @var array<int, list<int>> */
	private array $floors;
	/** @var list<array{string, int, int, int, int, ?bool}> */
	private array $pieces = [];

	private int $x = 0;
	private int $y = 0;
	private int $z = 0;
	private int $turns = 0;

	private function __construct(private readonly Random $random, private readonly int $rotation){}

	/**
	 * @param int $rotation quarter turns of the whole building
	 * @return list<array{string, int, int, int, int, ?bool}> template name, x, y, z of the
	 * template origin relative to the mansion origin, quarter turns, mirror applied before
	 * the turn (true: x is flipped, false: z is flipped, null: none). Later pieces overwrite
	 * earlier ones.
	 */
	public static function generate(Random $random, int $rotation) : array{
		$layout = new self($random, $rotation & 3);
		$layout->plan();
		$layout->build();
		return $layout->pieces;
	}

	/** @param list<int> $grid */
	private static function get(array $grid, int $x, int $y) : int{
		return $x >= 0 && $y >= 0 && $x < self::SIZE && $y < self::SIZE ? $grid[$y * self::SIZE + $x] : self::BLOCKED;
	}

	/** @param list<int> $grid */
	private static function fill(array &$grid, int $x0, int $y0, int $x1, int $y1, int $value) : void{
		for($y = $y0; $y <= $y1; ++$y){
			for($x = $x0; $x <= $x1; ++$x){
				if($x >= 0 && $y >= 0 && $x < self::SIZE && $y < self::SIZE){
					$grid[$y * self::SIZE + $x] = $value;
				}
			}
		}
	}

	/** @param list<int> $grid */
	private static function setIfEmpty(array &$grid, int $x, int $y, int $value) : void{
		if(self::get($grid, $x, $y) === 0){
			self::fill($grid, $x, $y, $x, $y, $value);
		}
	}

	/** @param list<int> $grid */
	private static function isHouse(array $grid, int $x, int $y) : bool{
		$v = self::get($grid, $x, $y);
		return $v >= self::CORRIDOR && $v < self::BLOCKED;
	}

	private function isRoomId(int $floor, int $x, int $y, int $id) : bool{
		return (self::get($this->floors[$floor], $x, $y) & self::ID) === $id;
	}

	private function direction1x2(int $floor, int $x, int $y, int $id) : ?int{
		foreach(self::STEP as $direction => [$dx, $dy]){
			if($this->isRoomId($floor, $x + $dx, $y + $dy, $id)){
				return $direction;
			}
		}
		return null;
	}

	private function plan() : void{
		[$x, $y] = [self::ENTRANCE_X, self::ENTRANCE_Y];
		$base = array_fill(0, self::SIZE * self::SIZE, 0);
		self::fill($base, $x, $y, $x + 1, $y + 1, self::START);
		self::fill($base, $x - 1, $y, $x - 1, $y + 1, self::ROOM);
		self::fill($base, $x + 2, $y - 2, $x + 3, $y + 3, self::BLOCKED);
		self::fill($base, $x + 1, $y - 2, $x + 1, $y - 1, self::CORRIDOR);
		self::fill($base, $x + 1, $y + 2, $x + 1, $y + 3, self::CORRIDOR);
		self::fill($base, $x, $y - 1, $x, $y - 1, self::CORRIDOR);
		self::fill($base, $x, $y + 2, $x, $y + 2, self::CORRIDOR);
		self::fill($base, 0, 0, 10, 1, self::BLOCKED);
		self::fill($base, 0, 9, 10, 10, self::BLOCKED);
		$this->corridor($base, $x, $y - 2, self::WEST, 6);
		$this->corridor($base, $x, $y + 3, self::WEST, 6);
		$this->corridor($base, $x - 2, $y - 1, self::WEST, 3);
		$this->corridor($base, $x - 2, $y + 2, self::WEST, 3);
		while($this->cleanEdges($base));
		$this->base = $base;

		$this->floors = [$this->rooms($base), $this->rooms($base)];
		self::fill($this->floors[0], $x + 1, $y, $x + 1, $y + 1, self::PORCH);
		self::fill($this->floors[1], $x + 1, $y, $x + 1, $y + 1, self::PORCH);
		$this->thirdFloor();
		$this->floors[2] ??= array_fill(0, self::SIZE * self::SIZE, 0);
		$this->floors[2] = $this->rooms($this->third, $this->floors[2]);
	}

	/** @param list<int> $grid */
	private function corridor(array &$grid, int $x, int $y, int $direction, int $length) : void{
		if($length <= 0){
			return;
		}
		[$dx, $dy] = self::STEP[$direction];
		self::fill($grid, $x, $y, $x, $y, self::CORRIDOR);
		self::setIfEmpty($grid, $x + $dx, $y + $dy, self::CORRIDOR);
		for($i = 0; $i < 8; ++$i){
			$next = $this->random->nextBoundedInt(4);
			if($next === (($direction + 2) & 3) || ($next === self::EAST && $this->random->nextBoolean())){
				continue;
			}
			[$nx, $ny] = self::STEP[$next];
			if(self::get($grid, $x + $dx + $nx, $y + $dy + $ny) === 0
					&& self::get($grid, $x + $dx + 2 * $nx, $y + $dy + 2 * $ny) === 0){
				$this->corridor($grid, $x + $dx + $nx, $y + $dy + $ny, $next, $length - 1);
				break;
			}
		}
		foreach([1, 3] as $side){
			[$sx, $sy] = self::STEP[($direction + $side) & 3];
			self::setIfEmpty($grid, $x + $sx, $y + $sy, self::ROOM);
			self::setIfEmpty($grid, $x + $dx + $sx, $y + $dy + $sy, self::ROOM);
			self::setIfEmpty($grid, $x + 2 * $sx, $y + 2 * $sy, self::ROOM);
		}
		self::setIfEmpty($grid, $x + 2 * $dx, $y + 2 * $dy, self::ROOM);
	}

	/** Fills notches in the outline. @param list<int> $grid */
	private function cleanEdges(array &$grid) : bool{
		$changed = false;
		for($y = 0; $y < self::SIZE; ++$y){
			for($x = 0; $x < self::SIZE; ++$x){
				if(self::get($grid, $x, $y) !== 0){
					continue;
				}
				$sides = 0;
				foreach(self::STEP as [$dx, $dy]){
					$sides += self::isHouse($grid, $x + $dx, $y + $dy) ? 1 : 0;
				}
				$fill = $sides >= 3;
				if($sides === 2){
					$diagonals = 0;
					foreach([[1, 1], [-1, 1], [1, -1], [-1, -1]] as [$dx, $dy]){
						$diagonals += self::isHouse($grid, $x + $dx, $y + $dy) ? 1 : 0;
					}
					$fill = $diagonals <= 1;
				}
				if($fill){
					self::fill($grid, $x, $y, $x, $y, self::ROOM);
					$changed = true;
				}
			}
		}
		return $changed;
	}

	/**
	 * Groups the room cells into 2x2, 1x2 and 1x1 rooms and chooses their doors.
	 *
	 * @param list<int>      $from
	 * @param list<int>|null $to
	 * @return list<int>
	 */
	private function rooms(array $from, ?array $to = null) : array{
		$to ??= array_fill(0, self::SIZE * self::SIZE, 0);
		$cells = [];
		foreach($from as $i => $v){
			if($v === self::ROOM){
				$cells[] = [$i % self::SIZE, intdiv($i, self::SIZE)];
			}
		}
		for($i = count($cells) - 1; $i > 0; --$i){
			$j = $this->random->nextBoundedInt($i + 1);
			[$cells[$i], $cells[$j]] = [$cells[$j], $cells[$i]];
		}
		$id = 10;
		foreach($cells as [$x, $y]){
			if(self::get($to, $x, $y) !== 0){
				continue;
			}
			$free = static fn(int $cx, int $cy) : bool => self::get($to, $cx, $cy) === 0 && self::get($from, $cx, $cy) === self::ROOM;
			[$x0, $x1, $y0, $y1, $type] = [$x, $x, $y, $y, self::TYPE_1x1];
			foreach([[1, 1], [-1, 1], [-1, -1]] as [$dx, $dy]){
				if($free($x + $dx, $y) && $free($x, $y + $dy) && $free($x + $dx, $y + $dy)){
					[$x0, $x1] = [min($x, $x + $dx), max($x, $x + $dx)];
					[$y0, $y1] = [min($y, $y + $dy), max($y, $y + $dy)];
					$type = self::TYPE_2x2;
					break;
				}
			}
			if($type === self::TYPE_1x1){
				foreach([[1, 0], [0, 1], [-1, 0], [0, -1]] as [$dx, $dy]){
					if($free($x + $dx, $y + $dy)){
						[$x0, $x1] = [min($x, $x + $dx), max($x, $x + $dx)];
						[$y0, $y1] = [min($y, $y + $dy), max($y, $y + $dy)];
						$type = self::TYPE_1x2;
						break;
					}
				}
			}

			//a door goes on a cell which touches a corridor, if there is one
			$dx = $this->random->nextBoolean() ? $x0 : $x1;
			$dy = $this->random->nextBoolean() ? $y0 : $y1;
			$ox = $x0 + $x1 - $dx;
			$oy = $y0 + $y1 - $dy;
			$door = 0;
			foreach([[$dx, $dy], [$ox, $dy], [$dx, $oy], [$ox, $oy]] as [$cx, $cy]){
				foreach(self::STEP as [$sx, $sy]){
					if(self::get($from, $cx + $sx, $cy + $sy) === self::CORRIDOR){
						[$dx, $dy, $door] = [$cx, $cy, self::DOOR];
						break 2;
					}
				}
			}
			if($door === 0){
				[$dx, $dy] = [$x0, $y0];
			}
			for($cy = $y0; $cy <= $y1; ++$cy){
				for($cx = $x0; $cx <= $x1; ++$cx){
					self::fill($to, $cx, $cy, $cx, $cy, $type | $id | ($cx === $dx && $cy === $dy ? self::ORIGIN | $door : 0));
				}
			}
			++$id;
		}
		return $to;
	}

	/** The third floor is a small wing above a second floor 1x2 room which gets the stairs. */
	private function thirdFloor() : void{
		$this->third = array_fill(0, self::SIZE * self::SIZE, self::BLOCKED);
		$candidates = [];
		foreach($this->floors[1] as $i => $v){
			if(($v & self::TYPE) === self::TYPE_1x2 && ($v & self::DOOR) !== 0){
				$candidates[] = $i;
			}
		}
		if($candidates === []){
			return;
		}
		$i = $candidates[$this->random->nextBoundedInt(count($candidates))];
		[$x, $y] = [$i % self::SIZE, intdiv($i, self::SIZE)];
		$room = $this->floors[1][$i];
		$direction = $this->direction1x2(1, $x, $y, $room & self::ID);
		if($direction === null){
			return;
		}
		$ex = $x + self::STEP[$direction][0];
		$ey = $y + self::STEP[$direction][1];
		$third = $this->third;
		$porch = array_fill(0, self::SIZE * self::SIZE, 0);
		for($cy = 0; $cy < self::SIZE; ++$cy){
			for($cx = 0; $cx < self::SIZE; ++$cx){
				if(!self::isHouse($this->base, $cx, $cy)){
					continue;
				}
				$value = 0;
				if($cx === $x && $cy === $y){
					$value = self::START;
				}elseif($cx === $ex && $cy === $ey){
					$value = self::START;
					self::fill($porch, $cx, $cy, $cx, $cy, self::PORCH);
				}
				self::fill($third, $cx, $cy, $cx, $cy, $value);
			}
		}
		$exits = [];
		foreach(self::STEP as $d => [$dx, $dy]){
			if(self::get($third, $ex + $dx, $ey + $dy) === 0){
				$exits[] = $d;
			}
		}
		if($exits === []){
			return;
		}
		$exit = $exits[$this->random->nextBoundedInt(count($exits))];
		$this->corridor($third, $ex + self::STEP[$exit][0], $ey + self::STEP[$exit][1], $exit, 4);
		while($this->cleanEdges($third));
		$this->floors[1][$i] = $room | self::STAIRS;
		$this->floors[2] = $porch;
		$this->third = $third;
	}

	// ---- templates ----

	/** Offset of $east and $south blocks in the mansion's own frame. */
	private function offset(int $east, int $south) : array{
		return match($this->rotation){
			0 => [$east, $south],
			1 => [-$south, $east],
			2 => [-$east, -$south],
			default => [$south, -$east],
		};
	}

	/** @param int $turns relative to the mansion */
	private function add(string $name, int $east, int $up, int $south, int $turns = 0, ?bool $mirror = null) : void{
		[$x, $z] = $this->offset($east, $south);
		$this->pieces[] = [$name, $x, $up, $z, ($this->rotation + $turns) & 3, $mirror];
	}

	/** Moves the outer wall cursor. $direction is relative to the cursor's own turn. */
	private function move(int $direction, int $distance) : void{
		[$dx, $dz] = self::STEP[($this->turns + $direction) & 3];
		$this->x += $dx * $distance;
		$this->z += $dz * $distance;
	}

	private function cursor(string $name) : void{
		$this->pieces[] = [$name, $this->x, $this->y, $this->z, $this->turns, null];
	}

	private function cursorTo(int $east, int $up, int $south) : void{
		[$this->x, $this->z] = $this->offset($east, $south);
		$this->y = $up;
		$this->turns = $this->rotation;
	}

	private function wallPiece(string $type) : void{
		[$x, $z] = [$this->x, $this->z];
		$this->move(self::EAST, 7);
		$this->cursor($type);
		[$this->x, $this->z] = [$x, $z];
		$this->move(self::SOUTH, 8);
	}

	/**
	 * Follows the outline clockwise from one cell until it is back.
	 *
	 * @param list<int> $grid
	 */
	private function outerWalls(array $grid, int $x, int $y, int $endX, int $endY, string $type) : void{
		$direction = $start = self::SOUTH;
		$steps = 0;
		do{
			[$dx, $dy] = self::STEP[$direction];
			$left = ($direction + 3) & 3;
			if(!self::isHouse($grid, $x + $dx, $y + $dy)){
				//outer corner
				$this->move(self::SOUTH, -1);
				$this->cursor("wall_corner");
				$this->move(self::SOUTH, -7);
				$this->move(self::WEST, -6);
				$this->turns = ($this->turns + 1) & 3;
				$direction = ($direction + 1) & 3;
				if($x !== $endX || $y !== $endY || $start !== $direction){
					$this->wallPiece($type);
				}
			}elseif(self::isHouse($grid, $x + $dx + self::STEP[$left][0], $y + $dy + self::STEP[$left][1])){
				//inner corner
				$this->move(self::SOUTH, 6);
				$this->move(self::EAST, 8);
				$this->turns = ($this->turns + 3) & 3;
				$x += $dx;
				$y += $dy;
				$direction = $left;
			}else{
				$x += $dx;
				$y += $dy;
				if($x !== $endX || $y !== $endY || $start !== $direction){
					$this->wallPiece($type);
				}
			}
		}while(($x !== $endX || $y !== $endY || $start !== $direction) && ++$steps < 500);
	}

	/**
	 * @param list<int>      $grid
	 * @param list<int>|null $above the floor which stands on this one
	 */
	private function roof(array $grid, ?array $above, int $up) : void{
		$cells = $walled = [];
		for($y = 0; $y < self::SIZE; ++$y){
			for($x = 0; $x < self::SIZE; ++$x){
				if(self::isHouse($grid, $x, $y)){
					$cell = [$x, $y, ($x - self::ENTRANCE_X - 1) * 8, 8 + ($y - self::ENTRANCE_Y - 1) * 8];
					if($above !== null && self::isHouse($above, $x, $y)){
						$walled[] = $cell;
					}else{
						$cells[] = $cell;
					}
				}
			}
		}
		$out = static fn(int $x, int $y) : bool => !self::isHouse($grid, $x, $y);
		foreach($cells as [$x, $y, $e, $s]){
			$this->add("roof", $e, $up + 3, $s);
			if($out($x + 1, $y)) $this->add("roof_front", $e + 6, $up, $s);
			if($out($x - 1, $y)) $this->add("roof_front", $e, $up, $s + 7, 2);
			if($out($x, $y - 1)) $this->add("roof_front", $e, $up, $s, 3);
			if($out($x, $y + 1)) $this->add("roof_front", $e + 6, $up, $s + 6, 1);
		}
		foreach($walled as [$x, $y, $e, $s]){
			if($out($x + 1, $y)) $this->add("small_wall", $e + 7, $up, $s);
			if($out($x - 1, $y)) $this->add("small_wall", $e - 1, $up, $s + 6, 2);
			if($out($x, $y - 1)) $this->add("small_wall", $e, $up, $s - 1, 3);
			if($out($x, $y + 1)) $this->add("small_wall", $e + 6, $up, $s + 7, 1);
			if($out($x + 1, $y)){
				if($out($x, $y - 1)) $this->add("small_wall_corner", $e + 7, $up, $s - 2);
				if($out($x, $y + 1)) $this->add("small_wall_corner", $e + 8, $up, $s + 7, 1);
			}
			if($out($x - 1, $y)){
				if($out($x, $y - 1)) $this->add("small_wall_corner", $e - 2, $up, $s - 1, 3);
				if($out($x, $y + 1)) $this->add("small_wall_corner", $e - 1, $up, $s + 8, 2);
			}
		}
		foreach($cells as [$x, $y, $e, $s]){
			if($out($x + 1, $y)){
				if($out($x, $y + 1)) $this->add("roof_corner", $e + 6, $up, $s + 6);
				elseif(!$out($x + 1, $y + 1)) $this->add("roof_inner_corner", $e + 6, $up, $s + 5);
				if($out($x, $y - 1)) $this->add("roof_corner", $e + 6, $up, $s, 3);
				elseif(!$out($x + 1, $y - 1)) $this->add("roof_inner_corner", $e + 9, $up, $s - 2, 1);
			}
			if($out($x - 1, $y)){
				if($out($x, $y + 1)) $this->add("roof_corner", $e, $up, $s + 6, 1);
				elseif(!$out($x - 1, $y + 1)) $this->add("roof_inner_corner", $e - 3, $up, $s + 8, 3);
				if($out($x, $y - 1)) $this->add("roof_corner", $e, $up, $s, 2);
				elseif(!$out($x - 1, $y - 1)) $this->add("roof_inner_corner", $e, $up, $s + 1, 2);
			}
		}
	}

	private function build() : void{
		$startX = self::ENTRANCE_X + 1;
		$startY = self::ENTRANCE_Y + 1;

		$this->add("entrance", -9, 0, 0);
		foreach([[0, "wall_flat"], [8, "wall_window"]] as [$up, $type]){
			$this->cursorTo(0, $up, 16);
			$this->outerWalls($this->base, $startX, $startY, $startX, self::ENTRANCE_Y, $type);
		}
		for($y = 0; $y < self::SIZE; ++$y){
			for($x = self::SIZE - 1; $x >= 0; --$x){
				if(self::isHouse($this->third, $x, $y)){
					$this->cursorTo(($x - $startX) * 8, 19, 8 + ($y - $startY) * 8);
					$this->wallPiece("wall_window");
					$this->outerWalls($this->third, $x, $y, $x, $y, "wall_window");
					break 2;
				}
			}
		}
		$this->roof($this->base, $this->third, 16);
		$this->roof($this->third, null, 27);

		for($floor = 0; $floor < 3; ++$floor){
			$this->floor($floor, $floor === 2 ? $this->third : $this->base, 8 * $floor + ($floor === 2 ? 3 : 0));
		}
	}

	/** @param list<int> $grid */
	private function floor(int $floor, array $grid, int $up) : void{
		$rooms = $this->floors[$floor];
		$suffix = $floor === 0 ? "" : "_2";
		$cellEast = static fn(int $x) : int => ($x - self::ENTRANCE_X - 1) * 8;
		$cellSouth = static fn(int $y) : int => 8 + ($y - self::ENTRANCE_Y - 1) * 8;

		$open = static fn(int $x, int $y) : bool => self::get($grid, $x, $y) === self::CORRIDOR
			|| (self::get($rooms, $x, $y) & self::PORCH) !== 0;
		for($y = 0; $y < self::SIZE; ++$y){
			for($x = 0; $x < self::SIZE; ++$x){
				if(self::get($grid, $x, $y) !== self::CORRIDOR){
					continue;
				}
				[$e, $s] = [$cellEast($x), $cellSouth($y)];
				$this->add("corridor_floor", $e, $up, $s);
				if($open($x, $y - 1)) $this->add("carpet_north", $e + 1, $up + 1, $s);
				if($open($x + 1, $y)) $this->add("carpet_east", $e + 5, $up + 1, $s + 1);
				//the passage into the entrance hall needs its strip of floor, too
				if($open($x, $y + 1) || ($floor < 2 && self::get($grid, $x, $y + 1) === self::START)){
					$this->add("carpet_south$suffix", $e - 1, $up, $s + 5);
				}
				if($open($x - 1, $y)) $this->add("carpet_west$suffix", $e - 1, $up, $s - 1);
			}
		}

		for($y = 0; $y < self::SIZE; ++$y){
			for($x = 0; $x < self::SIZE; ++$x){
				$value = self::get($grid, $x, $y);
				$stairwell = $floor === 2 && $value === self::START;
				if($value !== self::ROOM && !$stairwell){
					continue;
				}
				$room = self::get($rooms, $x, $y);
				$type = $room & self::TYPE;
				$id = $room & self::ID;
				$stairwell = $stairwell && ($room & self::PORCH) !== 0;

				$doors = [];
				if(($room & self::DOOR) !== 0){
					foreach(self::STEP as $d => [$dx, $dy]){
						if(self::get($grid, $x + $dx, $y + $dy) === self::CORRIDOR){
							$doors[] = $d;
						}
					}
				}
				$door = $doors !== [] ? $doors[$this->random->nextBoundedInt(count($doors))]
					: (($room & self::ORIGIN) !== 0 ? self::UP : null);

				$e = $cellEast($x) - 1;
				$s = $cellSouth($y);
				$wall = fn(int $side) : string => ($door === $side ? "indoors_door" : "indoors_wall") . $suffix;
				if(self::isHouse($grid, $x - 1, $y) && !$this->isRoomId($floor, $x - 1, $y, $id)){
					$this->add($wall(self::WEST), $e, $up, $s);
				}
				if(self::get($grid, $x + 1, $y) === self::CORRIDOR && !$stairwell){
					$this->add($wall(self::EAST), $e + 8, $up, $s);
				}
				if(self::isHouse($grid, $x, $y + 1) && !$this->isRoomId($floor, $x, $y + 1, $id)){
					$this->add($wall(self::SOUTH), $e + 7, $up, $s + 7, 1);
				}
				if(self::get($grid, $x, $y - 1) === self::CORRIDOR && !$stairwell){
					$this->add($wall(self::NORTH), $e + 7, $up, $s - 1, 1);
				}

				if($type === self::TYPE_1x1){
					$this->room1x1($floor, $e, $up, $s, $door);
				}elseif($type === self::TYPE_1x2 && $door !== null){
					$other = $this->direction1x2($floor, $x, $y, $id);
					if($other !== null){
						$this->room1x2($floor, $e, $up, $s, $other, $door, ($room & self::STAIRS) !== 0);
					}
				}elseif($type === self::TYPE_2x2 && $door !== null){
					if($door === self::UP){
						$this->add("2x2_s1", $e + 1, $up, $s);
					}else{
						$other = ($door + 1) & 3;
						if(!$this->isRoomId($floor, $x + self::STEP[$other][0], $y + self::STEP[$other][1], $id)){
							$other = ($other + 2) & 3;
						}
						$this->room2x2($floor, $e, $up, $s, $other, $door);
					}
				}
			}
		}
	}

	private function variant(string $prefix, int $count) : string{
		return $prefix . (1 + $this->random->nextBoundedInt($count));
	}

	private function room1x1(int $floor, int $e, int $up, int $s, ?int $door) : void{
		//the templates open to the east
		if($door === null || $door === self::UP){
			$this->add($this->variant("1x1_as", 4), $e + 1, $up, $s);
			return;
		}
		$name = $floor === 0 ? $this->variant("1x1_a", 5) : $this->variant("1x1_b", 5);
		//keep the 7x7 footprint in place while turning
		[$de, $ds] = [[0, 0], [6, 0], [6, 6], [0, 6]][$door];
		$this->add($name, $e + 1 + $de, $up, $s + $ds, $door);
	}

	private function room1x2(int $floor, int $e, int $up, int $s, int $other, int $door, bool $stairs) : void{
		$upper = $floor !== 0;
		if($door === self::UP){
			$name = $upper ? "1x2_se1" : $this->variant("1x2_s", 2);
			//the room starts at its west or north cell, so it runs east or south
			$other === self::EAST ? $this->add($name, $e + 15, $up, $s, 1) : $this->add($name, $e + 1, $up, $s);
			return;
		}
		if($door === $other || $door === (($other + 2) & 3)){
			//door at the end of the long side
			$name = !$upper ? $this->variant("1x2_b", 5) : ($stairs ? "1x2_d_stairs" : $this->variant("1x2_d", 5));
			match($other){
				self::NORTH => $this->add($name, $e + 1, $up, $s - 8),
				self::SOUTH => $this->add($name, $e + 7, $up, $s + 14, 2),
				self::EAST => $this->add($name, $e + 15, $up, $s, 1),
				default => $this->add($name, $e - 7, $up, $s + 6, 3),
			};
			return;
		}
		$name = !$upper ? $this->variant("1x2_a", 9) : ($stairs ? "1x2_c_stairs" : $this->variant("1x2_c", 4));
		match([$door, $other]){
			[self::EAST, self::SOUTH] => $this->add($name, $e + 1, $up, $s),
			[self::EAST, self::NORTH] => $this->add($name, $e + 1, $up, $s + 6, 0, false),
			[self::WEST, self::NORTH] => $this->add($name, $e + 7, $up, $s + 6, 2),
			[self::WEST, self::SOUTH] => $this->add($name, $e + 7, $up, $s, 0, true),
			[self::SOUTH, self::EAST] => $this->add($name, $e + 1, $up, $s, 1, false),
			[self::SOUTH, self::WEST] => $this->add($name, $e + 7, $up, $s, 1),
			[self::NORTH, self::WEST] => $this->add($name, $e + 7, $up, $s + 6, 1, true),
			[self::NORTH, self::EAST] => $this->add($name, $e + 1, $up, $s + 6, 3),
		};
	}

	private function room2x2(int $floor, int $e, int $up, int $s, int $other, int $door) : void{
		$name = $floor === 0 ? $this->variant("2x2_a", 4) : $this->variant("2x2_b", 5);
		[$de, $ds, $turns, $mirror] = match([$door, $other]){
			[self::EAST, self::SOUTH] => [-7, 0, 0, null],
			[self::EAST, self::NORTH] => [-7, 6, 0, false],
			[self::NORTH, self::EAST] => [1, 14, 3, null],
			[self::NORTH, self::WEST] => [7, 14, 3, false],
			[self::SOUTH, self::WEST] => [7, -8, 1, null],
			[self::SOUTH, self::EAST] => [1, -8, 1, false],
			[self::WEST, self::NORTH] => [15, 6, 2, null],
			[self::WEST, self::SOUTH] => [15, 0, 0, true],
		};
		$this->add($name, $e + $de, $up, $s + $ds, $turns, $mirror);
	}
}
