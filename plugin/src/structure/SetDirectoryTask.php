<?php

declare(strict_types=1);

namespace CubiomesGen\structure;

use pocketmine\scheduler\AsyncTask;

/** Tells a worker thread where the templates are. */
final class SetDirectoryTask extends AsyncTask{

	public function __construct(private readonly string $directory){}

	public function onRun() : void{
		StructureLibrary::setDirectory($this->directory);
	}
}
