<?php
/**
 * ZTS stress test: several pmmpthread threads generate concurrently and must
 * produce exactly what a single thread produces. Needs ext-pmmpthread (bundled
 * with the PocketMine-MP PHP binaries).
 *
 *   php -d extension=./modules/cubiomes.so tests/test_threads.php
 */
declare(strict_types=1);

use pmmp\thread\Thread;
use pmmp\thread\ThreadSafeArray;

if(!extension_loaded("pmmpthread") || !extension_loaded("cubiomes")){
	fwrite(STDERR, "pmmpthread and cubiomes are required\n");
	exit(2);
}

function generate(int $seed, int $chunk) : string{
	static $keys = ["air", "stone", "deepslate", "bedrock", "water", "grass", "dirt", "sand", "gravel", "snow"];
	$generator = new \Cubiomes\WorldGenerator($seed, array_combine($keys, range(0, 9)));
	$data = "";
	for($i = 0; $i < 5; ++$i){
		foreach($generator->generateChunk($chunk + $i, -$chunk) as $set){
			foreach($set as $array){
				$data .= implode(",", $array->getPalette()) . ":" . $array->getWordArray() . ";";
			}
		}
	}
	return hash("sha256", $data);
}

class Worker extends Thread{
	public function __construct(private int $id, private ThreadSafeArray $results){}

	public function run() : void{
		for($round = 0; $round < 10; ++$round){
			$key = ($this->id + $round) % 6;
			$this->results["{$this->id}-$round"] = "$key:" . generate(1000 + $key, $key * 11);
		}
	}
}

$expected = [];
for($key = 0; $key < 6; ++$key){
	$expected[$key] = generate(1000 + $key, $key * 11);
}

$results = new ThreadSafeArray();
$threads = [];
for($i = 0; $i < 8; ++$i){
	$threads[] = $t = new Worker($i, $results);
	$t->start(Thread::INHERIT_ALL);
}
foreach($threads as $t){
	$t->join();
}

$bad = 0;
foreach($results as $value){
	[$key, $hash] = explode(":", (string) $value);
	$bad += $expected[(int) $key] === $hash ? 0 : 1;
}
$total = count($results);
echo "$total threaded results, $bad mismatches\n";
if($total !== 80 || $bad !== 0){
	echo "FAILED\n";
	exit(1);
}
echo "ALL TESTS PASSED\n";
