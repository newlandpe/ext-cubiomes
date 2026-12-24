<?php

declare(strict_types=1);

namespace CubiomesGen;

use pocketmine\math\Vector3;
use pocketmine\plugin\PluginBase;
use pocketmine\world\generator\GeneratorManager;
use pocketmine\world\generator\InvalidGeneratorOptionsException;

final class Main extends PluginBase{

	protected function onLoad() : void{
		GeneratorManager::getInstance()->addGenerator(
			CubiomesWorldGenerator::class,
			"cubiomes",
			static function(string $preset) : ?InvalidGeneratorOptionsException{
				try{
					CubiomesWorldGenerator::parseVersion($preset);
					return null;
				}catch(InvalidGeneratorOptionsException $e){
					return $e;
				}
			},
			spawnPositionProvider: static fn(int $seed) : Vector3 => CubiomesWorldGenerator::findSpawn($seed)
		);
	}
}
