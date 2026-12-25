<?php

declare(strict_types=1);

namespace CubiomesGen\structure;

use function array_values;
use function dirname;
use function is_dir;
use function is_file;
use function preg_match;
use function scandir;
use function str_replace;

/**
 * The templates fetched by bin/fetch-structures.php, parsed once per thread.
 */
final class StructureLibrary{

	private static ?string $directory = null;
	private static ?self $instance = null;

	/** @var array<string, StructureTemplate|false> */
	private array $templates = [];
	/** @var array<string, list<string>> */
	private array $pools = [];

	public function __construct(private readonly string $root){}

	/** Set once per thread; statics are thread-local under ZTS. */
	public static function setDirectory(string $directory) : void{
		if($directory !== self::$directory){
			self::$directory = $directory;
			self::$instance = null;
		}
	}

	public static function get() : ?self{
		if(self::$instance === null && self::$directory !== null && is_dir(self::$directory)){
			self::$instance = new self(self::$directory);
		}
		return self::$instance;
	}

	/** @param string $name path below the root without extension */
	public function template(string $name) : ?StructureTemplate{
		if(!isset($this->templates[$name])){
			$this->templates[$name] = false;
			foreach([".mcstructure", ".nbt"] as $extension){
				$path = "$this->root/$name$extension";
				if(is_file($path)){
					try{
						$this->templates[$name] = TemplateLoader::load($path);
					}catch(TemplateException $e){
						\GlobalLogger::get()->warning("[CubiomesGenerator] " . $e->getMessage());
					}
					break;
				}
			}
		}
		return $this->templates[$name] ?: null;
	}

	/**
	 * Templates of a jigsaw pool. The server keeps the pool definitions in its
	 * binary, but pool names follow the folder layout. Pools without their own
	 * folder (e.g. "village/plains/decor") use the parent folder, and the
	 * jigsaw names then select the right pieces.
	 *
	 * @return list<string> template names, sorted
	 */
	public function pool(string $pool) : array{
		$pool = str_replace("minecraft:", "", $pool);
		if(isset($this->pools[$pool])){
			return $this->pools[$pool];
		}
		//the name comes from a data file: never leave the root
		if(preg_match('~^[a-z0-9_]+(/[a-z0-9_]+)*$~D', $pool) !== 1){
			return $this->pools[$pool] = [];
		}
		$directory = is_dir("$this->root/$pool") ? $pool : dirname($pool);
		$names = [];
		if($directory !== "." && is_dir("$this->root/$directory")){
			foreach(scandir("$this->root/$directory") ?: [] as $file){
				if(preg_match('/^(.+)\.(?:nbt|mcstructure)$/D', $file, $m) === 1){
					$names[$m[1]] = "$directory/$m[1]";
				}
			}
		}
		return $this->pools[$pool] = array_values($names);
	}
}
