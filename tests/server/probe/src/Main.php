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
			$this->getServer()->shutdown();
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
}
