<?php

declare(strict_types=1);

namespace CubiomesProbe;

use pocketmine\block\VanillaBlocks;
use pocketmine\plugin\PluginBase;
use pocketmine\scheduler\ClosureTask;
use function array_keys;
use function count;
use function implode;

/** Populates a grid of chunks through the real async pipeline, checks them, stops the server. */
final class Main extends PluginBase{

	protected function onEnable() : void{
		$this->getScheduler()->scheduleDelayedTask(new ClosureTask(fn() => $this->probe()), 1);
	}

	private function probe() : void{
		$world = $this->getServer()->getWorldManager()->getDefaultWorld();
		$this->getLogger()->info("PROBE generator=" . $world->getProvider()->getWorldData()->getGenerator()
			. " seed=" . $world->getSeed() . " spawn=" . $world->getSpawnLocation()->asVector3());

		$pending = 0;
		$done = 0;
		$bad = 0;
		$biomes = [];
		$start = hrtime(true);
		$finish = function() use (&$pending, &$done, &$bad, &$biomes, $start) : void{
			if(--$pending > 0){
				return;
			}
			$this->getLogger()->info(sprintf("PROBE RESULT populated=%d bad=%d biomes=[%s] seconds=%.1f",
				$done, $bad, implode(",", array_keys($biomes)), (hrtime(true) - $start) / 1e9));
			$this->probeStructures();
		};
		$coords = [];
		foreach([[0, 0], [200, -200], [-500, 300]] as [$ox, $oz]){
			for($x = 0; $x < 10; ++$x){
				for($z = 0; $z < 10; ++$z){
					$coords[] = [$ox + $x, $oz + $z];
				}
			}
		}
		$pending = count($coords);
		foreach($coords as [$x, $z]){
			//a loader keeps the chunk in memory until it has been checked
			$loader = new class implements \pocketmine\world\ChunkLoader{};
			$world->registerChunkLoader($loader, $x, $z);
			$world->orderChunkPopulation($x, $z, $loader)->onCompletion(
				function() use ($world, $x, $z, $loader, $finish, &$done, &$bad, &$biomes) : void{
					$chunk = $world->getChunk($x, $z);
					$ok = $chunk !== null
						&& $chunk->getBlockStateId(5, -64, 5) === VanillaBlocks::BEDROCK()->getStateId()
						&& $chunk->getBlockStateId(5, 319, 5) === VanillaBlocks::AIR()->getStateId()
						&& $chunk->getHighestBlockAt(5, 5) !== null;
					++$done;
					$bad += $ok ? 0 : 1;
					if($chunk !== null){
						$biomes[$chunk->getBiomeId(5, 70, 5)] = true;
					}
					$world->unregisterChunkLoader($loader, $x, $z);
					$finish();
				},
				function() use (&$bad, $finish) : void{
					++$bad;
					$finish();
				}
			);
		}
	}

	/** Populates the surroundings of the nearest village and pillager outpost. */
	private function probeStructures() : void{
		$world = $this->getServer()->getWorldManager()->getDefaultWorld();
		$dir = $this->getServer()->getDataPath() . "plugin_data/CubiomesGenerator/structures";
		if(!is_dir("$dir/village")){
			$this->getServer()->shutdown();
			return;
		}
		$native = new \Cubiomes\WorldGenerator($world->getSeed(), self::requiredMap());
		$targets = [];
		for($r = 0; $r < 200 && count($targets) < 3; $r += 3){
			foreach([[$r, $r], [-$r, $r], [$r, -$r], [-$r, -$r], [$r, 0], [0, $r], [-$r, 0], [0, -$r]] as [$cx, $cz]){
				foreach($native->getStructuresForChunk($cx, $cz) as $s){
					if(in_array($s["type"], ["village", "pillager_outpost", "igloo", "mansion"], true)){
						$targets[$s["type"]] ??= $s;
					}
				}
			}
		}
		//mansions are too rare for the rays above: look everywhere, once
		for($cx = -1200; $cx <= 1200 && !isset($targets["mansion"]); $cx += 10){
			for($cz = -1200; $cz <= 1200 && !isset($targets["mansion"]); $cz += 10){
				foreach($native->getStructuresForChunk($cx, $cz) as $s){
					if($s["type"] === "mansion"){
						$targets["mansion"] = $s;
					}
				}
			}
		}
		foreach($targets as $s){
			$this->getLogger()->info("PROBE TARGET {$s["type"]} {$s["x"]} {$s["z"]}");
		}
		$coords = [];
		foreach($targets as $type => $s){
			$radius = match($type){ "village", "mansion" => 5, default => 1 };
			for($x = -$radius; $x <= $radius; ++$x){
				for($z = -$radius; $z <= $radius; ++$z){
					$coords[] = [($s["x"] >> 4) + $x, ($s["z"] >> 4) + $z];
				}
			}
		}
		$pending = count($coords);
		$loader = new class implements \pocketmine\world\ChunkLoader{};
		$start = hrtime(true);
		$done = function() use (&$pending, $coords, $world, $start) : void{
			if(--$pending > 0){
				return;
			}
			$tiles = $missing = $beds = $coloured = $paths = 0;
			foreach($coords as [$cx, $cz]){
				$chunk = $world->getChunk($cx, $cz);
				foreach($chunk?->getSubChunks() ?? [] as $sy => $sub){
					for($i = 0; $i < 4096; ++$i){
						[$x, $y, $z] = [$i >> 8, $i & 15, ($i >> 4) & 15];
						$id = $sub->getBlockStateId($x, $y, $z);
						$paths += $id === VanillaBlocks::GRASS_PATH()->getStateId() ? 1 : 0;
						$block = \pocketmine\block\RuntimeBlockStateRegistry::getInstance()->fromStateId($id);
						if($block->getIdInfo()->getTileClass() === null){
							continue;
						}
						++$tiles;
						$pos = [$cx * 16 + $x, $sy * 16 + $y, $cz * 16 + $z];
						$missing += $world->getTileAt(...$pos) === null ? 1 : 0;
						if($block instanceof \pocketmine\block\Bed){
							++$beds;
							$coloured += $world->getBlockAt(...$pos)->getColor() !== \pocketmine\block\utils\DyeColor::RED ? 1 : 0;
						}
					}
				}
			}
			$this->getLogger()->info(sprintf("PROBE STRUCTURES chunks=%d paths=%d tileBlocks=%d missingTiles=%d beds=%d nonRed=%d seconds=%.1f",
				count($coords), $paths, $tiles, $missing, $beds, $coloured, (hrtime(true) - $start) / 1e9));
			$this->getServer()->shutdown();
		};
		foreach($coords as [$x, $z]){
			$world->registerChunkLoader($loader, $x, $z);
			$world->orderChunkPopulation($x, $z, $loader)->onCompletion($done, function() : void{
				$this->getLogger()->error("PROBE population failed");
				$this->getServer()->shutdown();
			});
		}
	}

	/** @return array<string, int> */
	private static function requiredMap() : array{
		$names = ["air", "stone", "deepslate", "bedrock", "water", "grass", "dirt", "sand", "gravel", "snow"];
		return array_combine($names, array_keys($names));
	}
}
