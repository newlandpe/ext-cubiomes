<?php

declare(strict_types=1);

namespace CubiomesGen\structure;

use pocketmine\block\Block;
use pocketmine\block\RuntimeBlockStateRegistry;
use pocketmine\block\VanillaBlocks;
use pocketmine\math\Facing;
use pocketmine\nbt\BigEndianNbtSerializer;
use pocketmine\nbt\LittleEndianNbtSerializer;
use pocketmine\nbt\tag\ByteArrayTag;
use pocketmine\nbt\tag\CompoundTag;
use pocketmine\nbt\tag\IntArrayTag;
use pocketmine\nbt\tag\ListTag;
use pocketmine\nbt\tag\StringTag;
use pocketmine\world\format\io\GlobalBlockStateHandlers;
use function count;
use function str_ends_with;
use function str_replace;
use function str_starts_with;
use function zlib_decode;

/**
 * Reads .mcstructure (Bedrock, little-endian, format_version 1 and 2) and
 * .nbt (Java structure format, big-endian, usually gzipped) templates.
 */
final class TemplateLoader{

	private const MAX_BYTES = 64 * 1024 * 1024;
	private const MAX_AXIS = 512;
	private const MAX_VOLUME = 4 * 1024 * 1024;
	private const MAX_DEPTH = 64;

	/** @throws TemplateException */
	public static function load(string $path) : StructureTemplate{
		$data = @file_get_contents($path);
		if($data === false || $data === ""){
			throw new TemplateException("Cannot read $path");
		}
		try{
			return str_ends_with($path, ".mcstructure") ? self::parseBedrock($data) : self::parseJava($data);
		}catch(TemplateException $e){
			throw $e;
		}catch(\Exception $e){
			//NBT decoding, unexpected tag types and block state errors
			throw new TemplateException("$path: " . $e->getMessage(), 0, $e);
		}
	}

	private static function inflate(string $data) : string{
		$result = @zlib_decode($data, self::MAX_BYTES);
		return $result !== false ? $result : throw new TemplateException("Corrupt or oversized compressed data");
	}

	/** @return array{int, int, int} */
	private static function size(ListTag $tag) : array{
		$v = [];
		foreach($tag as $entry){
			$v[] = (int) $entry->getValue();
		}
		if(count($v) !== 3 || min($v) < 1 || max($v) > self::MAX_AXIS || $v[0] * $v[1] * $v[2] > self::MAX_VOLUME){
			throw new TemplateException("Invalid structure size");
		}
		return $v;
	}

	private static function list(CompoundTag $tag, string $name) : ListTag{
		return $tag->getListTag($name) ?? throw new TemplateException("Missing list \"$name\"");
	}

	private static function compound(CompoundTag $tag, string $name) : CompoundTag{
		return $tag->getCompoundTag($name) ?? throw new TemplateException("Missing compound \"$name\"");
	}

	private static function hasTile(Block $block) : bool{
		return $block->getIdInfo()->getTileClass() !== null;
	}

	/** @throws \Exception */
	public static function parseBedrock(string $data) : StructureTemplate{
		$serializer = new LittleEndianNbtSerializer();
		$offset = 0;
		$root = $serializer->read($data, $offset, self::MAX_DEPTH)->mustGetCompoundTag();

		$version = $root->getInt("format_version");
		if($version !== 1 && $version !== 2){
			throw new TemplateException("Unsupported .mcstructure format_version $version");
		}
		[$sx, $sy, $sz] = self::size(self::list($root, "size"));
		$volume = $sx * $sy * $sz;

		$structure = $root->getTag("structure");
		if($structure instanceof ByteArrayTag){
			//format 2 may store the whole compound zlib-compressed
			if($version !== 2 || $root->getByte("structure_compression_type", 0) !== 1){
				throw new TemplateException("Unsupported structure compression");
			}
			$offset = 0;
			$structure = $serializer->read(self::inflate($structure->getValue()), $offset, self::MAX_DEPTH)->mustGetCompoundTag();
		}
		if(!$structure instanceof CompoundTag){
			throw new TemplateException("Missing structure");
		}

		$layers = [];
		foreach(self::list($structure, "block_indices") as $layer){
			if($layer instanceof IntArrayTag){
				$layers[] = $layer->getValue();
			}elseif($layer instanceof ListTag){
				$values = [];
				foreach($layer as $entry){
					$values[] = (int) $entry->getValue();
				}
				$layers[] = $values;
			}else{
				throw new TemplateException("Invalid block_indices");
			}
		}
		if($layers === [] || count($layers[0]) !== $volume){
			throw new TemplateException("block_indices does not match the size");
		}

		$palette = self::compound(self::compound($structure, "palette"), "default");
		$upgrader = GlobalBlockStateHandlers::getUpgrader();
		$deserializer = GlobalBlockStateHandlers::getDeserializer();
		$ids = [];
		$jigsawEntries = [];
		foreach(self::list($palette, "block_palette") as $i => $entry){
			if(!$entry instanceof CompoundTag){
				throw new TemplateException("Invalid block_palette");
			}
			$name = $entry->getString("name");
			if($name === "minecraft:jigsaw"){
				$jigsawEntries[$i] = self::compound($entry, "states");
				$ids[$i] = null;
			}elseif($name === "minecraft:structure_void"){
				$ids[$i] = null;
			}elseif($name === "minecraft:structure_block"){
				$ids[$i] = Block::EMPTY_STATE_ID;
			}else{
				try{
					$ids[$i] = $deserializer->deserialize($upgrader->upgradeBlockStateNbt($entry));
				}catch(\Exception){
					$ids[$i] = null; //a block this server does not implement
				}
			}
		}

		$extra = $palette->getCompoundTag("block_position_data");
		$registry = RuntimeBlockStateRegistry::getInstance();
		$blocks = $tiles = $jigsaws = [];
		foreach($layers[0] as $index => $paletteIndex){
			//ZYX order, which is exactly StructureTemplate::index()
			if(isset($jigsawEntries[$paletteIndex])){
				$entity = $extra?->getCompoundTag((string) $index)?->getCompoundTag("block_entity_data");
				if($entity === null){
					continue;
				}
				$x = intdiv($index, $sy * $sz);
				$y = intdiv($index, $sz) % $sy;
				$z = $index % $sz;
				$states = $jigsawEntries[$paletteIndex];
				$front = match($states->getInt("facing_direction", 2)){
					0 => Facing::DOWN, 1 => Facing::UP, 3 => Facing::SOUTH, 4 => Facing::WEST, 5 => Facing::EAST,
					default => Facing::NORTH,
				};
				$jigsaws[] = new Jigsaw($x, $y, $z, $front, $entity->getString("name", ""),
					$entity->getString("target", ""), $entity->getString("target_pool", ""));
				$final = JavaBlockTranslator::fromString($entity->getString("final_state", "minecraft:air"));
				if($final !== null){
					$blocks[$index] = $final->getStateId();
				}
				continue;
			}
			$id = $ids[$paletteIndex] ?? null;
			if($id === null){
				continue; //-1 (void), or nothing we can place
			}
			$blocks[$index] = $id;
			$block = $registry->fromStateId($id);
			if(self::hasTile($block)){
				$tiles[$index] = $block;
			}
		}
		return new StructureTemplate($sx, $sy, $sz, $blocks, $tiles, $jigsaws);
	}

	/** @throws \Exception */
	public static function parseJava(string $data) : StructureTemplate{
		if(str_starts_with($data, "\x1f\x8b")){
			$data = self::inflate($data);
		}
		$offset = 0;
		$root = (new BigEndianNbtSerializer())->read($data, $offset, self::MAX_DEPTH)->mustGetCompoundTag();
		[$sx, $sy, $sz] = self::size(self::list($root, "size"));

		//some templates carry several equivalent palettes; take the first
		$palettes = $root->getListTag("palettes");
		$paletteTag = $palettes !== null ? $palettes->first() : self::list($root, "palette");
		if(!$paletteTag instanceof ListTag){
			throw new TemplateException("Missing palette");
		}
		//before the 1.13 flattening "stone_stairs" meant the cobblestone ones
		$legacy = $root->getInt("DataVersion", 0) < 1451;
		$palette = [];
		foreach($paletteTag as $entry){
			if(!$entry instanceof CompoundTag){
				throw new TemplateException("Invalid palette");
			}
			$properties = [];
			foreach($entry->getCompoundTag("Properties") ?? [] as $key => $value){
				if($value instanceof StringTag){
					$properties[(string) $key] = $value->getValue();
				}
			}
			$name = $entry->getString("Name");
			$palette[] = [$name, $properties, $name === "minecraft:jigsaw" ? null : JavaBlockTranslator::translate(
				$legacy && $name === "minecraft:stone_stairs" ? "minecraft:cobblestone_stairs" : $name, $properties)];
		}

		$blocks = $tiles = $jigsaws = $markers = [];
		foreach(self::list($root, "blocks") as $entry){
			if(!$entry instanceof CompoundTag){
				throw new TemplateException("Invalid block list");
			}
			[$x, $y, $z] = [0, 0, 0];
			$i = 0;
			$pos = [];
			foreach(self::list($entry, "pos") as $value){
				$pos[$i++] = (int) $value->getValue();
			}
			[$x, $y, $z] = $pos + [-1, -1, -1];
			if($x < 0 || $y < 0 || $z < 0 || $x >= $sx || $y >= $sy || $z >= $sz){
				throw new TemplateException("Block outside the structure");
			}
			[$name, $properties, $block] = $palette[$entry->getInt("state")] ?? throw new TemplateException("Bad palette index");

			if($name === "minecraft:jigsaw"){
				$nbt = self::compound($entry, "nbt");
				//1.14-1.15: "facing" + "attachement_type"; 1.16+: "orientation" + name/target/pool
				$direction = $properties["facing"] ?? explode("_", $properties["orientation"] ?? "north_up")[0];
				$front = match($direction){
					"down" => Facing::DOWN, "up" => Facing::UP, "south" => Facing::SOUTH,
					"west" => Facing::WEST, "east" => Facing::EAST, default => Facing::NORTH,
				};
				$old = $nbt->getString("attachement_type", "");
				$jigsaws[] = new Jigsaw($x, $y, $z, $front, $nbt->getString("name", $old),
					$nbt->getString("target", $old), $nbt->getString("pool", $nbt->getString("target_pool", "")));
				$final = JavaBlockTranslator::fromString($nbt->getString("final_state", "minecraft:air"));
				$block = $final;
			}
			//mansion rooms mark their chests with data structure blocks
			if($name === "minecraft:structure_block"){
				$marker = $entry->getCompoundTag("nbt")?->getString("metadata", "") ?? "";
				//coral crusts mark where plants may grow ("blockMarker", "blockMarkers")
				if(str_starts_with($marker, "blockMarker")){
					$markers[] = ($x * $sy + $y) * $sz + $z;
				}
				$chest = match($marker){
					"ChestNorth" => Facing::NORTH, "ChestSouth" => Facing::SOUTH,
					"ChestWest" => Facing::WEST, "ChestEast" => Facing::EAST, default => null,
				};
				if($chest !== null){
					$block = VanillaBlocks::CHEST()->setFacing($chest);
				}
			}
			if($block === null){
				continue;
			}
			$index = ($x * $sy + $y) * $sz + $z;
			$blocks[$index] = $block->getStateId();
			if(self::hasTile($block)){
				$tiles[$index] = clone $block;
			}
		}
		return new StructureTemplate($sx, $sy, $sz, $blocks, $tiles, $jigsaws, $markers);
	}
}
