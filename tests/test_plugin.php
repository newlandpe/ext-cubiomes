<?php
/**
 * The plugin's structure code against real PocketMine classes.
 *
 *   PM_SRC=/path/to/PocketMine-MP php -d extension=./modules/cubiomes.so \
 *       tests/test_plugin.php [templates directory, default ./structures]
 */
declare(strict_types=1);

require getenv("PM_SRC") . "/vendor/autoload.php";
require __DIR__ . "/common.php";
spl_autoload_register(static function(string $class) : void{
	if(str_starts_with($class, "CubiomesGen\\")){
		require __DIR__ . "/../plugin/src/" . str_replace("\\", "/", substr($class, 12)) . ".php";
	}
});

use CubiomesGen\CubiomesWorldGenerator;
use CubiomesGen\structure\BlockRotator;
use CubiomesGen\structure\JavaBlockTranslator;
use CubiomesGen\structure\StructureLibrary;
use CubiomesGen\structure\StructureTemplate;
use CubiomesGen\structure\TemplateException;
use CubiomesGen\structure\TemplateLoader;
use pocketmine\block\VanillaBlocks;
use pocketmine\math\Facing;
use pocketmine\nbt\BigEndianNbtSerializer;
use pocketmine\nbt\LittleEndianNbtSerializer;
use pocketmine\nbt\NBT;
use pocketmine\nbt\tag\ByteArrayTag;
use pocketmine\nbt\tag\CompoundTag;
use pocketmine\nbt\tag\IntArrayTag;
use pocketmine\nbt\tag\IntTag;
use pocketmine\nbt\tag\ListTag;
use pocketmine\nbt\TreeRoot;
use pocketmine\world\format\io\GlobalBlockStateHandlers;

echo "-- .mcstructure parser\n";

$serializer = GlobalBlockStateHandlers::getSerializer();
$stairs = VanillaBlocks::OAK_STAIRS()->setFacing(Facing::NORTH);
$palette = [];
foreach([VanillaBlocks::AIR(), VanillaBlocks::STONE(), $stairs, VanillaBlocks::CHEST()] as $block){
	$palette[] = $serializer->serialize($block->getStateId())->toNbt();
}
//2x2x3, ZYX order; -1 is void
$indices = [1, 0, 2, 3, -1, 1, 1, 1, 1, 0, 0, -1];

function mcstructure(array $palette, array $indices, int $version, bool $compress = false, int $secondLayer = 1) : string{
	$layers = [];
	foreach([$indices, ...($secondLayer === 1 ? [array_fill(0, count($indices), -1)] : [])] as $layer){
		$layers[] = $version === 2 ? new IntArrayTag($layer)
			: new ListTag(array_map(fn($v) => new IntTag($v), $layer), NBT::TAG_Int);
	}
	$structure = CompoundTag::create()
		->setTag("block_indices", new ListTag($layers))
		->setTag("entities", new ListTag([]))
		->setTag("palette", CompoundTag::create()->setTag("default", CompoundTag::create()
			->setTag("block_palette", new ListTag($palette))
			->setTag("block_position_data", CompoundTag::create())));
	$le = new LittleEndianNbtSerializer();
	$root = CompoundTag::create()
		->setInt("format_version", $version)
		->setTag("size", new ListTag([new IntTag(2), new IntTag(2), new IntTag(3)]))
		->setTag("structure_world_origin", new ListTag([new IntTag(0), new IntTag(0), new IntTag(0)]));
	if($compress){
		$root->setByte("structure_compression_type", 1);
		$root->setTag("structure", new ByteArrayTag(zlib_encode($le->write(new TreeRoot($structure)), ZLIB_ENCODING_DEFLATE)));
	}else{
		$root->setTag("structure", $structure);
	}
	return $le->write(new TreeRoot($root));
}

$v1 = TemplateLoader::parseBedrock(mcstructure($palette, $indices, 1));
check([$v1->sizeX, $v1->sizeY, $v1->sizeZ] === [2, 2, 3], "version 1: size");
check(count($v1->blocks) === 10 && $v1->blocks[$v1->index(0, 0, 0)] === VanillaBlocks::STONE()->getStateId()
	&& $v1->blocks[$v1->index(0, 0, 2)] === $stairs->getStateId(), "version 1: blocks and ZYX order, -1 skipped");
check(array_keys($v1->tileBlocks) === [$v1->index(0, 1, 0)], "chest is recorded as a tile block");
foreach(["version 2" => mcstructure($palette, $indices, 2), "version 2, one layer" => mcstructure($palette, $indices, 2, secondLayer: 0),
	"version 2, compressed" => mcstructure($palette, $indices, 2, true)] as $label => $data){
	check(TemplateLoader::parseBedrock($data)->blocks === $v1->blocks, "$label matches version 1");
}
foreach(["version 3" => mcstructure($palette, $indices, 3), "truncated" => substr(mcstructure($palette, $indices, 1), 0, 60),
	"short index list" => mcstructure($palette, [0, 1], 1), "garbage" => "not nbt at all"] as $label => $data){
	$tmp = tempnam(sys_get_temp_dir(), "cb") . ".mcstructure";
	file_put_contents($tmp, $data);
	try{
		TemplateLoader::load($tmp);
		check(false, "$label is rejected");
	}catch(TemplateException $e){
		check(true, "$label is rejected");
	}
	unlink($tmp);
}

echo "-- Rotation\n";
$r = $v1->rotated(1);
check([$r->sizeX, $r->sizeY, $r->sizeZ] === [3, 2, 2], "size is swapped");
//(x, z) -> (sizeZ - 1 - z, x): the north-facing stairs at (0,0,2) end up at (0,0,0) facing east
check($r->blocks[$r->index(0, 0, 0)] === VanillaBlocks::OAK_STAIRS()->setFacing(Facing::EAST)->getStateId(), "positions and facing turn together");
$back = $v1->rotated(1)->rotated(1)->rotated(1)->rotated(1)->blocks;
$original = $v1->blocks;
ksort($back);
ksort($original);
check($back === $original, "four quarter turns are the identity");
$log = VanillaBlocks::OAK_LOG()->setAxis(\pocketmine\math\Axis::X);
check(BlockRotator::rotate($log, 1)->getAxis() === \pocketmine\math\Axis::Z, "log axis");
check(BlockRotator::rotate(VanillaBlocks::OAK_SIGN()->setRotation(14), 1)->getRotation() === 2, "sign rotation");
$fence = VanillaBlocks::OAK_FENCE();
$fence->setConnectedAt(Facing::NORTH, true);
$turned = BlockRotator::rotate($fence, 1);
check($turned->isConnectedAt(Facing::EAST) && !$turned->isConnectedAt(Facing::NORTH), "fence connections");

echo "-- Java blocks\n";
$t = JavaBlockTranslator::fromString("minecraft:oak_stairs[facing=east,half=top,shape=outer_left]");
check($t->getFacing() === Facing::EAST && $t->isUpsideDown(), "final_state string");
check(JavaBlockTranslator::translate("minecraft:grass", [])->getTypeId() === VanillaBlocks::TALL_GRASS()->getTypeId()
	&& JavaBlockTranslator::translate("minecraft:snow_block", [])->getTypeId() === VanillaBlocks::SNOW()->getTypeId()
	&& JavaBlockTranslator::translate("minecraft:cyan_bed", ["part" => "head", "facing" => "west"])->isHeadPart(), "renamed and coloured blocks");

$directory = $argv[1] ?? __DIR__ . "/../structures";
if(!is_dir($directory)){
	echo "\n(no templates in $directory: skipping the tests which need them)\n";
	finish();
}

echo "-- Every overworld template\n";
$count = $failed = 0;
$unknown = [];
$iterator = new RecursiveIteratorIterator(new RecursiveDirectoryIterator($directory, FilesystemIterator::SKIP_DOTS));
foreach($iterator as $file){
	$path = $file->getPathname();
	$relative = substr($path, strlen($directory) + 1);
	if(!preg_match('/\.(nbt|mcstructure)$/', $relative) || preg_match('~^(bastion|endcity|nether_fossils)/~', $relative)){
		continue;
	}
	++$count;
	try{
		TemplateLoader::load($path);
	}catch(TemplateException $e){
		++$failed;
		echo "       {$e->getMessage()}\n";
		continue;
	}
	if(str_ends_with($relative, ".nbt")){
		$data = file_get_contents($path);
		$data = str_starts_with($data, "\x1f\x8b") ? zlib_decode($data) : $data;
		$root = (new BigEndianNbtSerializer())->read($data)->mustGetCompoundTag();
		$list = $root->getListTag("palette") ?? $root->getListTag("palettes")->first();
		foreach($list as $entry){
			$name = $entry->getString("Name");
			if($name !== "minecraft:jigsaw" && !JavaBlockTranslator::isUnsupported($name)
				&& JavaBlockTranslator::translate($name, []) === null){
				$unknown[$name] = true;
			}
		}
	}
}
check($count > 500 && $failed === 0, "$count templates parsed, $failed failures");
check($unknown === [], "every block translates" . ($unknown === [] ? "" : ": " . implode(" ", array_keys($unknown))));

check(JavaBlockTranslator::translate("minecraft:planks", ["variant" => "birch"])->getTypeId() === VanillaBlocks::BIRCH_PLANKS()->getTypeId()
	&& JavaBlockTranslator::translate("minecraft:stripped_oak_log", ["axis" => "x"])->isStripped(), "legacy and stripped names");

echo "-- Mirroring\n";
$stair = VanillaBlocks::OAK_STAIRS()->setFacing(Facing::EAST)->setShape(pocketmine\block\utils\StairShape::INNER_LEFT);
$flipped = BlockRotator::mirror($stair, true);
check($flipped->getFacing() === Facing::WEST && $flipped->getShape() === pocketmine\block\utils\StairShape::INNER_RIGHT,
	"stairs turn round and swap sides");
check(BlockRotator::mirror($stair, false)->getFacing() === Facing::EAST, "the other mirror keeps east");
check(BlockRotator::mirror(VanillaBlocks::OAK_DOOR(), true)->isHingeRight(), "door hinges swap");

echo "-- Planning\n";
StructureLibrary::setDirectory($directory);
$generator = new CubiomesWorldGenerator(12345, "");
$library = StructureLibrary::get();
$native = new Cubiomes\WorldGenerator(12345, blockMap());
$planner = new CubiomesGen\structure\StructurePlanner($library, $native, 12345);
$found = [];
for($cx = -200; $cx <= 200; $cx += 5){
	for($cz = -200; $cz <= 200; $cz += 5){
		foreach($native->getStructuresForChunk($cx, $cz) as $s){
			$found[$s["type"]]["{$s["x"]}:{$s["z"]}"] = $s;
		}
	}
}
foreach(["village", "pillager_outpost", "igloo", "shipwreck", "ocean_ruin", "ruined_portal", "ancient_city", "trail_ruins"] as $type){
	$sizes = [];
	$ms = 0;
	$reach = 0;
	foreach(array_slice($found[$type] ?? [], 0, 8) as $s){
		$start = hrtime(true);
		$pieces = $planner->plan($s);
		$ms += (hrtime(true) - $start) / 1e6;
		$sizes[] = count($pieces);
		foreach($pieces as $p){
			$reach = max($reach, abs($p->x - $s["x"] - 8), abs($p->x + $p->template->sizeX - $s["x"] - 8),
				abs($p->z - $s["z"] - 8), abs($p->z + $p->template->sizeZ - $s["z"] - 8));
		}
	}
	$limit = ["village" => 96, "pillager_outpost" => 48, "igloo" => 32, "shipwreck" => 48, "ocean_ruin" => 48,
		"ruined_portal" => 32, "ancient_city" => 128, "trail_ruins" => 80][$type];
	check($sizes !== [] && max($sizes) > 0 && $reach <= $limit,
		sprintf("%-16s pieces %s, reach %d <= %d, %.0f ms", $type, implode(",", $sizes), $reach, $limit, $ms));
}
//mansions are rare: look further
$mansions = [];
for($cx = -1200; $cx <= 1200 && count($mansions) < 4; $cx += 10){
	for($cz = -1200; $cz <= 1200 && count($mansions) < 4; $cz += 10){
		foreach($native->getStructuresForChunk($cx, $cz) as $s){
			if($s["type"] === "mansion" && $planner->plan($s) !== []){
				$mansions["{$s["x"]}:{$s["z"]}"] = $s;
			}
		}
	}
}
$sizes = [];
$reach = $chests = 0;
foreach($mansions as $s){
	$pieces = $planner->plan($s);
	$sizes[] = count($pieces);
	foreach($pieces as $p){
		$chests += count(array_filter($p->template->tileBlocks, static fn($b) => $b instanceof pocketmine\block\Chest));
		$reach = max($reach, abs($p->x - $s["x"] - 8), abs($p->x + $p->template->sizeX - $s["x"] - 8),
			abs($p->z - $s["z"] - 8), abs($p->z + $p->template->sizeZ - $s["z"] - 8));
	}
}
check($sizes !== [] && min($sizes) > 100 && $reach <= 96,
	sprintf("%-16s pieces %s, reach %d <= 96", "mansion", implode(",", $sizes), $reach));
check($chests > 0, "mansion rooms have chests");

//the floor has no gaps, whichever way the mansion is turned
$holes = 0;
for($layout = 0; $layout < 200; ++$layout){
	$floor = [];
	foreach(CubiomesGen\structure\MansionLayout::generate(new pocketmine\utils\Random($layout), $layout & 3) as [$name, $px, $py, $pz, $turns, $mirror]){
		$t = $library->template("mansion/$name");
		[$fx, $fz] = [$t->sizeX - 1, $t->sizeZ - 1];
		if($mirror !== null){
			$t = $t->mirrored($mirror);
			$mirror ? $fx = -$fx : $fz = -$fz;
		}
		[$fx, $fz] = match($turns){ 0 => [$fx, $fz], 1 => [-$fz, $fx], 2 => [-$fx, -$fz], default => [$fz, -$fx] };
		$t = $t->rotated($turns);
		foreach($t->blocks as $index => $id){
			[$x, $y, $z] = $t->position($index);
			if($py + $y === 0){
				$floor[$px + min(0, $fx) + $x][$pz + min(0, $fz) + $z] = true;
			}
		}
	}
	foreach($floor as $x => $column){
		foreach($column as $z => $_){
			$holes += !isset($column[$z + 1]) && isset($column[$z + 2]) ? 1 : 0;
			$holes += !isset($floor[$x + 1][$z]) && isset($floor[$x + 2][$z]) ? 1 : 0;
		}
	}
}
check($holes === 0, "no one-block gaps in mansion floors ($holes)");

$features = [];
for($cx = -3000; $cx <= 3000 && count($features) < 3; $cx += 3){
	for($cz = -3000; $cz <= 3000 && count($features) < 3; $cz += 3){
		foreach(CubiomesGen\structure\Features::near($native, 12345, $cx, $cz) as $s){
			if(!isset($features[$s["type"]]) && $planner->plan($s) !== []){
				$features[$s["type"]] = $s;
			}
		}
	}
}
foreach(["fossil", "deep_fossil", "coral"] as $type){
	check(isset($features[$type]), "$type is found" . (isset($features[$type]) ? " at {$features[$type]["x"]} {$features[$type]["z"]}" : ""));
}

$village = array_values($found["village"])[0];
$again = new CubiomesGen\structure\StructurePlanner($library, $native, 12345);
$key = fn(array $pieces) => array_map(fn($p) => [$p->x, $p->y, $p->z, $p->template->sizeX, $p->template->sizeY, $p->flags], $pieces);
check($key($planner->plan($village)) === $key($again->plan($village)), "plans are deterministic");

echo "-- Population\n";
/** @return array<string, string> chunk => hash of all block states after populating in the given order */
function populate(array $coords) : array{
	$generator = new CubiomesWorldGenerator(12345, "");
	$world = new pocketmine\world\SimpleChunkManager(-64, 320);
	foreach($coords as [$x, $z]){
		$generator->generateChunk($world, $x, $z);
	}
	$out = [];
	foreach($coords as [$x, $z]){
		$generator->populateChunk($world, $x, $z);
	}
	foreach($coords as [$x, $z]){
		$data = "";
		foreach($world->getChunk($x, $z)->getSubChunks() as $sub){
			foreach($sub->getBlockLayers() as $layer){
				$data .= implode(",", $layer->getPalette()) . ":" . $layer->getWordArray() . ";";
			}
		}
		$out["$x:$z"] = hash("xxh64", $data);
	}
	ksort($out);
	return $out;
}
$coords = [];
for($x = -3; $x <= 3; ++$x){
	for($z = -3; $z <= 3; ++$z){
		$coords[] = [($village["x"] >> 4) + $x, ($village["z"] >> 4) + $z];
	}
}
$forward = populate($coords);
foreach($features as $type => $s){
	$around = [];
	for($x = -1; $x <= 2; ++$x){
		for($z = -1; $z <= 2; ++$z){
			$around[] = [($s["x"] >> 4) + $x, ($s["z"] >> 4) + $z];
		}
	}
	check(populate($around) === populate(array_reverse($around)), "$type does not depend on the chunk order");
}
//plants of a reef must have water in their own block
$reef = $features["coral"];
$world = new pocketmine\world\SimpleChunkManager(-64, 320);
$plants = $dry = 0;
for($x = -1; $x <= 2; ++$x){
	for($z = -1; $z <= 2; ++$z){
		[$cx, $cz] = [($reef["x"] >> 4) + $x, ($reef["z"] >> 4) + $z];
		$generator->generateChunk($world, $cx, $cz);
		$generator->populateChunk($world, $cx, $cz);
		for($bx = 0; $bx < 16; ++$bx){
			for($bz = 0; $bz < 16; ++$bz){
				for($y = 0; $y < 62; ++$y){
					$block = pocketmine\block\RuntimeBlockStateRegistry::getInstance()->fromStateId($world->getChunk($cx, $cz)->getBlockStateId($bx, $y, $bz));
					if($block instanceof pocketmine\block\Coral || $block instanceof pocketmine\block\FloorCoralFan || $block instanceof pocketmine\block\SeaPickle){
						++$plants;
						$layers = $world->getChunk($cx, $cz)->getSubChunk($y >> 4)->getBlockLayers();
						$dry += isset($layers[1]) && $layers[1]->get($bx, $y & 15, $bz) === VanillaBlocks::WATER()->getStateId() ? 0 : 1;
					}
				}
			}
		}
	}
}
check($plants > 0 && $dry === 0, "$plants reef plants, $dry without water");

check($forward === populate(array_reverse($coords)), "a village is identical whatever order its chunks are populated in");
$generator = new CubiomesWorldGenerator(12345, "");
check($generator->structurePieces($village["x"] >> 4, $village["z"] >> 4) !== [], "the village has pieces in its start chunk");
$mansion = array_values($mansions)[0];
$coords = [];
for($x = -5; $x <= 5; ++$x){
	for($z = -5; $z <= 5; ++$z){
		$coords[] = [($mansion["x"] >> 4) + $x, ($mansion["z"] >> 4) + $z];
	}
}
check(populate($coords) === populate(array_reverse($coords)), "a mansion is identical whatever order its chunks are populated in");

finish();
