<?php

declare(strict_types=1);

namespace CubiomesGen\structure;

use pocketmine\block\Block;
use pocketmine\block\Door;
use pocketmine\block\Lever;
use pocketmine\block\RuntimeBlockStateRegistry;
use pocketmine\block\utils\LeverFacing;
use pocketmine\block\Stair;
use pocketmine\block\utils\MultiAnyFacingTrait;
use pocketmine\block\utils\StairShape;
use pocketmine\block\Vine;
use pocketmine\block\Wall;
use pocketmine\math\Axis;
use pocketmine\math\Facing;
use function class_uses;
use function method_exists;

/** Turns blocks clockwise around the Y axis, whatever property holds their direction. */
final class BlockRotator{

	private const HORIZONTAL = [Facing::NORTH, Facing::EAST, Facing::SOUTH, Facing::WEST];

	public static function facing(int $facing, int $turns) : int{
		for($i = 0; $i < ($turns & 3) && Facing::axis($facing) !== Axis::Y; ++$i){
			$facing = Facing::rotateY($facing, true);
		}
		return $facing;
	}

	public static function rotateStateId(int $stateId, int $turns) : int{
		return self::rotate(RuntimeBlockStateRegistry::getInstance()->fromStateId($stateId), $turns)->getStateId();
	}

	public static function rotate(Block $block, int $turns) : Block{
		$turns &= 3;
		if($turns === 0){
			return $block;
		}
		$block = clone $block;

		if($block instanceof Lever){
			$facing = $block->getFacing();
			$odd = ($turns & 1) === 1;
			$block->setFacing(match($facing){
				LeverFacing::UP_AXIS_X => $odd ? LeverFacing::UP_AXIS_Z : $facing,
				LeverFacing::UP_AXIS_Z => $odd ? LeverFacing::UP_AXIS_X : $facing,
				LeverFacing::DOWN_AXIS_X => $odd ? LeverFacing::DOWN_AXIS_Z : $facing,
				LeverFacing::DOWN_AXIS_Z => $odd ? LeverFacing::DOWN_AXIS_X : $facing,
				default => self::leverWall(self::facing($facing->getFacing(), $turns)),
			});
		}elseif($block instanceof Wall){
			$connections = [];
			foreach($block->getConnections() as $face => $type){
				$connections[self::facing($face, $turns)] = $type;
			}
			$block->setConnections($connections);
		}elseif(method_exists($block, "isConnectedAt") && method_exists($block, "setConnectedAt")){
			$connected = [];
			foreach(self::HORIZONTAL as $face){
				$connected[self::facing($face, $turns)] = $block->isConnectedAt($face);
			}
			foreach($connected as $face => $value){
				$block->setConnectedAt($face, $value);
			}
		}elseif($block instanceof Vine || isset((class_uses($block) ?: [])[MultiAnyFacingTrait::class])){
			$faces = [];
			foreach($block->getFaces() as $face){
				$faces[] = self::facing($face, $turns);
			}
			$block->setFaces($faces);
		}elseif(method_exists($block, "getFacing") && method_exists($block, "setFacing")){
			$facing = $block->getFacing();
			if(is_int($facing)){
				$block->setFacing(self::facing($facing, $turns));
			}
		}elseif(method_exists($block, "getRotation") && method_exists($block, "setRotation")){
			$block->setRotation(($block->getRotation() + $turns * 4) % 16);
		}elseif(method_exists($block, "getAxis") && method_exists($block, "setAxis")){
			$axis = $block->getAxis();
			if(($turns & 1) === 1 && $axis !== Axis::Y){
				$block->setAxis($axis === Axis::X ? Axis::Z : Axis::X);
			}
		}
		return $block;
	}

	public static function mirrorStateId(int $stateId, bool $flipX) : int{
		return self::mirror(RuntimeBlockStateRegistry::getInstance()->fromStateId($stateId), $flipX)->getStateId();
	}

	/** Reflects a block: west to east if $flipX, else north to south. */
	public static function mirror(Block $block, bool $flipX) : Block{
		$block = clone $block;
		$axis = $flipX ? Axis::X : Axis::Z;
		$face = static fn(int $f) : int => Facing::axis($f) === $axis ? Facing::opposite($f) : $f;

		if($block instanceof Lever){
			$facing = $block->getFacing();
			if(Facing::axis($facing->getFacing()) !== Axis::Y){
				$block->setFacing(self::leverWall($face($facing->getFacing())));
			}
		}elseif($block instanceof Wall){
			$connections = [];
			foreach($block->getConnections() as $side => $type){
				$connections[$face($side)] = $type;
			}
			$block->setConnections($connections);
		}elseif(method_exists($block, "isConnectedAt") && method_exists($block, "setConnectedAt")){
			$connected = [];
			foreach(self::HORIZONTAL as $side){
				$connected[$face($side)] = $block->isConnectedAt($side);
			}
			foreach($connected as $side => $value){
				$block->setConnectedAt($side, $value);
			}
		}elseif($block instanceof Vine || isset((class_uses($block) ?: [])[MultiAnyFacingTrait::class])){
			$block->setFaces(array_map($face, array_values($block->getFaces())));
		}elseif(method_exists($block, "getFacing") && method_exists($block, "setFacing")){
			$facing = $block->getFacing();
			if(is_int($facing)){
				$block->setFacing($face($facing));
			}
		}elseif(method_exists($block, "getRotation") && method_exists($block, "setRotation")){
			$block->setRotation((($flipX ? 16 : 8) - $block->getRotation() + 16) % 16);
		}
		//left and right change places
		if($block instanceof Stair){
			$block->setShape(match($block->getShape()){
				StairShape::INNER_LEFT => StairShape::INNER_RIGHT,
				StairShape::INNER_RIGHT => StairShape::INNER_LEFT,
				StairShape::OUTER_LEFT => StairShape::OUTER_RIGHT,
				StairShape::OUTER_RIGHT => StairShape::OUTER_LEFT,
				default => StairShape::STRAIGHT,
			});
		}elseif($block instanceof Door){
			$block->setHingeRight(!$block->isHingeRight());
		}
		return $block;
	}

	private static function leverWall(int $facing) : LeverFacing{
		return match($facing){
			Facing::NORTH => LeverFacing::NORTH,
			Facing::SOUTH => LeverFacing::SOUTH,
			Facing::WEST => LeverFacing::WEST,
			default => LeverFacing::EAST,
		};
	}
}
