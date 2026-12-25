<?php

declare(strict_types=1);

namespace CubiomesGen\structure;

use pocketmine\block\Block;
use pocketmine\block\utils\BellAttachmentType;
use pocketmine\block\utils\DirtType;
use pocketmine\block\utils\DyeColor;
use pocketmine\block\utils\LeverFacing;
use pocketmine\block\utils\SlabType;
use pocketmine\block\utils\StairShape;
use pocketmine\block\utils\WallConnectionType;
use pocketmine\block\VanillaBlocks;
use pocketmine\math\Axis;
use pocketmine\math\Facing;
use function array_key_exists;
use function constant;
use function defined;
use function explode;
use function method_exists;
use function preg_match;
use function str_contains;
use function str_ends_with;
use function str_replace;
use function str_starts_with;
use function strtoupper;
use function substr;
use function trim;

/**
 * Converts Java Edition block states to PocketMine blocks. The overworld
 * templates shipped with the Bedrock server are in Java's structure format.
 *
 * PocketMine's typed block API is used rather than Bedrock state tags, so the
 * result is always a valid state of the running server.
 */
final class JavaBlockTranslator{

	private const COLORS = "white|orange|magenta|light_blue|yellow|lime|pink|gray|light_gray|cyan|purple|blue|brown|green|red|black";

	private const FACINGS = [
		"north" => Facing::NORTH, "south" => Facing::SOUTH, "west" => Facing::WEST,
		"east" => Facing::EAST, "up" => Facing::UP, "down" => Facing::DOWN,
	];

	/** Java name => VanillaBlocks name, where they differ */
	private const ALIASES = [
		"grass_block" => "grass", "grass" => "tall_grass", "short_grass" => "tall_grass",
		"tall_grass" => "double_tallgrass", "dirt_path" => "grass_path",
		"snow" => "snow_layer", "snow_block" => "snow", "terracotta" => "hardened_clay",
		"vine" => "vines", "lily_pad" => "lily_pad", "cobweb" => "cobweb", "hay_block" => "hay_bale",
		"magma_block" => "magma", "spawner" => "monster_spawner", "iron_block" => "iron",
		"gold_block" => "gold", "diamond_block" => "diamond", "emerald_block" => "emerald",
		"lapis_block" => "lapis_lazuli", "coal_block" => "coal", "redstone_block" => "redstone",
		"quartz_block" => "quartz", "jack_o_lantern" => "lit_pumpkin", "cave_air" => "air",
		"skeleton_skull" => "mob_head", "skeleton_wall_skull" => "mob_head", "cocoa" => "cocoa_pod",
		"stone_brick_slab" => "stone_brick_slab", "nether_wart" => "nether_wart",
		"sugar_cane" => "sugarcane", "slime_block" => "slime", "soul_fire" => "soul_fire",
		"purpur_block" => "purpur", "prismarine_brick_slab" => "prismarine_bricks_slab",
		"prismarine_brick_stairs" => "prismarine_bricks_stairs", "cut_red_sandstone" => "cut_red_sandstone",
		"end_stone_bricks" => "end_stone_bricks", "attached_melon_stem" => "melon_stem",
		"attached_pumpkin_stem" => "pumpkin_stem", "kelp_plant" => "water", "seagrass" => "water",
		"tall_seagrass" => "water", "bubble_column" => "water", "sea_grass" => "water",
		"dripstone_block" => "stone", "rooted_dirt" => "dirt", "suspicious_sand" => "sand",
		"suspicious_gravel" => "gravel", "infested_stone" => "infested_stone",
		"decorated_pot" => "flower_pot",
	];

	/** blocks PocketMine does not implement: left as they are in the world */
	private const UNSUPPORTED = [
		"structure_void", "piston", "sticky_piston", "piston_head", "moving_piston", "observer",
		"dispenser", "dropper", "grindstone", "composter", "scaffolding", "lodestone",
		"sculk_sensor", "calibrated_sculk_sensor", "sculk_shrieker", "sculk_catalyst", "sculk_vein",
		"conduit", "turtle_egg", "target", "beehive", "bee_nest",
	];

	/** @var array<string, Block|false> */
	private static array $cache = [];

	/** Parses "minecraft:name[key=value,...]", as used by jigsaw final_state. */
	public static function fromString(string $state) : ?Block{
		$properties = [];
		if(preg_match('/^([^\[]+)(?:\[(.*)\])?$/D', trim($state), $m) !== 1){
			return null;
		}
		foreach(explode(",", $m[2] ?? "") as $pair){
			if(str_contains($pair, "=")){
				[$key, $value] = explode("=", $pair, 2);
				$properties[trim($key)] = trim($value);
			}
		}
		return self::translate($m[1], $properties);
	}

	/**
	 * @param array<string, string> $p block state properties
	 * @return Block|null null if the position should be left untouched
	 */
	public static function translate(string $javaName, array $p) : ?Block{
		[$name, $p] = self::modernize(str_replace("minecraft:", "", $javaName), $p);
		$key = $name . ($p === [] ? "" : ":" . http_build_query($p));
		if(!array_key_exists($key, self::$cache)){
			$block = self::create($name, $p);
			self::$cache[$key] = $block === null ? false : self::apply($block, $name, $p);
		}
		$block = self::$cache[$key];
		return $block === false ? null : clone $block;
	}

	public static function isUnsupported(string $javaName) : bool{
		return in_array(str_replace("minecraft:", "", $javaName), self::UNSUPPORTED, true);
	}

	private static function vanilla(string $name) : ?Block{
		$constant = strtoupper($name);
		return method_exists(VanillaBlocks::class, $constant) || defined(VanillaBlocks::class . "::$constant")
			? VanillaBlocks::$constant() : null;
	}

	private static function color(string $name) : DyeColor{
		/** @var DyeColor $color */
		$color = constant(DyeColor::class . "::" . strtoupper($name));
		return $color;
	}

	/**
	 * Some templates (igloo, mansion, shipwreck) still use pre-1.13 names with a
	 * "variant" property.
	 *
	 * @param array<string, string> $p
	 * @return array{string, array<string, string>}
	 */
	private static function modernize(string $name, array $p) : array{
		$variant = $p["variant"] ?? $p["type"] ?? null;
		if(isset($p["color"]) && ($name === "wool" || $name === "carpet")){
			return [($p["color"] === "silver" ? "light_gray" : $p["color"]) . "_$name", []];
		}
		return match($name){
			"stone" => [$p["variant"] ?? "stone", []],
			"dirt" => [$p["variant"] ?? "dirt", $p],
			"smooth_andesite" => ["polished_andesite", []],
			"planks" => [($variant ?? "oak") . "_planks", $p],
			"log", "log2" => [($variant ?? ($name === "log" ? "oak" : "dark_oak")) . "_log", $p],
			"leaves", "leaves2" => [($variant ?? ($name === "leaves" ? "oak" : "dark_oak")) . "_leaves",
				["persistent" => "true"]],
			"sapling" => [($p["type"] ?? "oak") . "_sapling", []],
			"wooden_slab", "double_wooden_slab" => [($variant ?? "oak") . "_slab",
				["type" => $name === "double_wooden_slab" ? "double" : ($p["half"] ?? "bottom")]],
			"stone_slab", "double_stone_slab" => isset($p["variant"]) || $name === "double_stone_slab" ? [match($p["variant"] ?? ""){
				"cobblestone" => "cobblestone_slab",
				"sandstone" => "sandstone_slab",
				"brick" => "brick_slab",
				"stone_brick" => "stone_brick_slab",
				default => "smooth_stone_slab",
			}, ["type" => $name === "double_stone_slab" ? "double" : ($p["half"] ?? "bottom")]] : [$name, $p],
			"stonebrick" => [match($variant){
				"mossy_stonebrick" => "mossy_stone_bricks",
				"cracked_stonebrick" => "cracked_stone_bricks",
				"chiseled_stonebrick" => "chiseled_stone_bricks",
				default => "stone_bricks",
			}, []],
			"monster_egg" => [match($variant){
				"cobblestone" => "infested_cobblestone",
				"mossy_brick" => "infested_mossy_stone_brick",
				"cracked_brick" => "infested_cracked_stone_brick",
				"chiseled_brick" => "infested_chiseled_stone_brick",
				"stone_brick" => "infested_stone_brick",
				default => "infested_stone",
			}, []],
			"wall_sign" => ["oak_wall_sign", $p],
			"fence" => ["oak_fence", $p],
			"trapdoor" => ["oak_trapdoor", $p],
			"wooden_door" => ["oak_door", $p],
			"web" => ["cobweb", $p],
			"waterlily" => ["lily_pad", $p],
			"melon_block" => ["melon", $p],
			"mob_spawner" => ["spawner", $p],
			default => [$name, $p],
		};
	}

	/** @param array<string, string> $p */
	private static function create(string $name, array $p) : ?Block{
		if(self::isUnsupported($name) || $name === "jigsaw"){
			return null;
		}
		if($name === "structure_block"){
			return VanillaBlocks::AIR();
		}
		switch($name){
			case "coarse_dirt":
				return VanillaBlocks::DIRT()->setDirtType(DirtType::COARSE);
			case "damaged_anvil":
				return VanillaBlocks::ANVIL()->setDamage(2);
			case "chipped_anvil":
				return VanillaBlocks::ANVIL()->setDamage(1);
			case "illager_captain_wall_banner":
				return VanillaBlocks::OMINOUS_WALL_BANNER();
			case "repeater":
				return VanillaBlocks::REDSTONE_REPEATER();
			case "comparator":
				return VanillaBlocks::REDSTONE_COMPARATOR();
		}
		if(str_starts_with($name, "stripped_")){
			$wood = self::vanilla(substr($name, 9));
			return $wood !== null && method_exists($wood, "setStripped") ? $wood->setStripped(true) : $wood;
		}
		$colors = self::COLORS;
		if(preg_match("/^($colors)_(wool|carpet|bed|stained_glass|stained_glass_pane|terracotta|glazed_terracotta|concrete|concrete_powder|banner|wall_banner|shulker_box|candle)$/D", $name, $m) === 1){
			$block = match($m[2]){
				"wool" => VanillaBlocks::WOOL(),
				"carpet" => VanillaBlocks::CARPET(),
				"bed" => VanillaBlocks::BED(),
				"stained_glass" => VanillaBlocks::STAINED_GLASS(),
				"stained_glass_pane" => VanillaBlocks::STAINED_GLASS_PANE(),
				"terracotta" => VanillaBlocks::STAINED_CLAY(),
				"glazed_terracotta" => VanillaBlocks::GLAZED_TERRACOTTA(),
				"concrete" => VanillaBlocks::CONCRETE(),
				"concrete_powder" => VanillaBlocks::CONCRETE_POWDER(),
				"banner" => VanillaBlocks::BANNER(),
				"wall_banner" => VanillaBlocks::WALL_BANNER(),
				"shulker_box" => VanillaBlocks::DYED_SHULKER_BOX(),
				default => VanillaBlocks::DYED_CANDLE(),
			};
			return $block->setColor(self::color($m[1]));
		}
		if(str_starts_with($name, "potted_")){
			$plant = self::vanilla(match($plantName = substr($name, 7)){
				"azalea_bush" => "azalea",
				"flowering_azalea_bush" => "flowering_azalea",
				default => $plantName,
			});
			$pot = VanillaBlocks::FLOWER_POT();
			if($plant !== null && $pot->canAddPlant($plant)){
				$pot->setPlant($plant);
			}
			return $pot;
		}
		if($name === "wall_torch"){
			return VanillaBlocks::TORCH();
		}
		foreach(["_wall_torch" => "_torch", "_wall_sign" => "_wall_sign", "_wall_hanging_sign" => "_wall_hanging_sign",
			"_hanging_sign" => "_ceiling_center_hanging_sign"] as $suffix => $replacement){
			if(str_ends_with($name, $suffix)){
				return self::vanilla(substr($name, 0, -strlen($suffix)) . $replacement);
			}
		}
		if($name === "iron_chain"){
			return self::vanilla("chain") ?? self::vanilla("iron_chain");
		}
		if(str_starts_with($name, "waxed_")){
			return self::vanilla(substr($name, 6));
		}
		return self::vanilla(self::ALIASES[$name] ?? $name);
	}

	/** @param array<string, string> $p */
	private static function apply(Block $block, string $name, array $p) : Block{
		$facing = isset($p["facing"]) ? (self::FACINGS[$p["facing"]] ?? null) : null;
		$horizontal = $facing !== null && Facing::axis($facing) !== Axis::Y;

		if($name === "lever"){
			$x = $horizontal && Facing::axis($facing) === Axis::X;
			$block->setFacing(match($p["face"] ?? "wall"){
				"floor" => $x ? LeverFacing::UP_AXIS_X : LeverFacing::UP_AXIS_Z,
				"ceiling" => $x ? LeverFacing::DOWN_AXIS_X : LeverFacing::DOWN_AXIS_Z,
				default => match($facing){
					Facing::SOUTH => LeverFacing::SOUTH,
					Facing::WEST => LeverFacing::WEST,
					Facing::EAST => LeverFacing::EAST,
					default => LeverFacing::NORTH,
				},
			});
			$block->setActivated(($p["powered"] ?? "") === "true");
			return $block;
		}
		if(str_ends_with($name, "_button") && isset($p["face"])){
			$block->setFacing(match($p["face"]){
				"floor" => Facing::UP,
				"ceiling" => Facing::DOWN,
				default => $facing ?? Facing::NORTH,
			});
			return $block;
		}
		if($name === "repeater" || $name === "comparator"){
			//PocketMine's facing is the side of the input, as in Java
			if($horizontal){
				$block->setFacing($facing);
			}
			if($name === "repeater"){
				$block->setDelay(max(1, min(4, (int) ($p["delay"] ?? 1))));
			}else{
				$block->setSubtractMode(($p["mode"] ?? "") === "subtract");
			}
			return $block;
		}
		if($name === "bell"){
			$block->setAttachmentType(match($p["attachment"] ?? "floor"){
				"ceiling" => BellAttachmentType::CEILING,
				"single_wall" => BellAttachmentType::ONE_WALL,
				"double_wall" => BellAttachmentType::TWO_WALLS,
				default => BellAttachmentType::FLOOR,
			});
		}

		if($facing !== null && method_exists($block, "setFacing")){
			try{
				$block->setFacing($facing);
			}catch(\InvalidArgumentException){
				//e.g. an "up" facing on a horizontal-only block
			}
		}
		if(isset($p["axis"]) && method_exists($block, "setAxis")){
			$block->setAxis(match($p["axis"]){ "x" => Axis::X, "z" => Axis::Z, default => Axis::Y });
		}
		if(isset($p["rotation"]) && method_exists($block, "setRotation")){
			$block->setRotation((int) $p["rotation"] & 15);
		}
		if(isset($p["type"]) && method_exists($block, "setSlabType")){
			$block->setSlabType(match($p["type"]){ "top" => SlabType::TOP, "double" => SlabType::DOUBLE, default => SlabType::BOTTOM });
		}
		if(method_exists($block, "setUpsideDown")){
			$block->setUpsideDown(($p["half"] ?? "") === "top");
			$block->setShape(match($p["shape"] ?? ""){
				"inner_left" => StairShape::INNER_LEFT, "inner_right" => StairShape::INNER_RIGHT,
				"outer_left" => StairShape::OUTER_LEFT, "outer_right" => StairShape::OUTER_RIGHT,
				default => StairShape::STRAIGHT,
			});
		}elseif(method_exists($block, "setTop") && isset($p["half"])){
			//trapdoors use top/bottom, doors and double plants upper/lower
			$block->setTop($p["half"] === "top" || $p["half"] === "upper");
		}
		if(isset($p["open"]) && method_exists($block, "setOpen")){
			$block->setOpen($p["open"] === "true");
		}
		if(isset($p["hinge"]) && method_exists($block, "setHingeRight")){
			$block->setHingeRight($p["hinge"] === "right");
		}
		if(isset($p["part"]) && method_exists($block, "setHead")){
			$block->setHead($p["part"] === "head");
		}
		if(isset($p["hanging"]) && method_exists($block, "setHanging")){
			$block->setHanging($p["hanging"] === "true");
		}
		if(isset($p["lit"]) && method_exists($block, "setLit")){
			$block->setLit($p["lit"] === "true");
		}elseif(isset($p["lit"]) && method_exists($block, "setPowered")){
			$block->setPowered($p["lit"] === "true");
		}
		if(isset($p["layers"]) && method_exists($block, "setLayers")){
			$block->setLayers((int) $p["layers"]);
		}
		if(isset($p["age"]) && method_exists($block, "setAge")){
			try{
				$block->setAge((int) $p["age"]);
			}catch(\InvalidArgumentException){
				//Java has a longer growth range for a few plants
			}
		}
		if(($p["persistent"] ?? "") === "true" && method_exists($block, "setNoDecay")){
			$block->setNoDecay(true);
		}

		if(isset($p["north"]) || isset($p["east"]) || isset($p["south"]) || isset($p["west"])){
			foreach(["north", "south", "west", "east"] as $side){
				$value = $p[$side] ?? "false";
				$face = self::FACINGS[$side];
				if(str_ends_with($name, "_wall")){
					$block->setConnection($face, match($value){
						"tall" => WallConnectionType::TALL,
						"low", "true" => WallConnectionType::SHORT,
						default => null,
					});
				}elseif(method_exists($block, "setConnectedAt")){
					$block->setConnectedAt($face, $value === "true");
				}elseif(method_exists($block, "setFace")){
					$block->setFace($face, $value === "true");
				}
			}
		}
		if(isset($p["up"]) && str_ends_with($name, "_wall")){
			$block->setPost($p["up"] === "true");
		}
		return $block;
	}
}
