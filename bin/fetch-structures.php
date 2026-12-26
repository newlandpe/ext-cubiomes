#!/usr/bin/env php
<?php
/**
 * Extracts the vanilla structure templates from a Bedrock Dedicated Server into
 * a local folder. The files are Mojang's property: they are never part of this
 * repository or of the plugin, and every server owner fetches their own copy.
 *
 * See usage() below.
 */
declare(strict_types=1);

const LINKS_API = "https://net-secondary.web.minecraft-services.net/api/v1.0/download/links";
const VERSION_URL = "https://www.minecraft.net/bedrockdedicatedserver/bin-linux/bedrock-server-%s.zip";
const USER_AGENT = "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 Chrome/131.0 Safari/537.36";
const MAX_TEMPLATE_BYTES = 32 * 1024 * 1024;

function usage() : void{
	fwrite(STDERR, <<<TEXT
	Usage: php bin/fetch-structures.php [options]

	  --source=PATH      use a local BDS archive (.zip) or an unpacked BDS folder
	  --version=X.Y.Z.W  download this Linux server version instead of the latest
	  --accept-eula      required to download: you agree to the Minecraft EULA
	                     (https://www.minecraft.net/eula) and Privacy Policy
	  --out=DIR          folder which gets structures/, loot_tables/ and features/
	                     (default: <repository>). For a server use
	                     <data>/plugin_data/CubiomesGenerator
	  --force            replace previously fetched structures/, loot_tables/ and features/

	TEXT);
}

function fail(string $message) : never{
	fwrite(STDERR, "error: $message\n");
	exit(1);
}

/** Only HTTPS to Mojang's own hosts, redirects included. */
function assertOfficialUrl(string $url) : void{
	$parts = parse_url($url);
	$host = strtolower($parts["host"] ?? "");
	if(($parts["scheme"] ?? "") !== "https" || preg_match('/(^|\.)(minecraft\.net|minecraft-services\.net)$/', $host) !== 1){
		fail("refusing to download from a non-official address: $url");
	}
}

/**
 * @param resource $sink
 */
function httpGet(string $url, $sink) : void{
	if(!extension_loaded("curl")){
		fail("ext-curl is required for downloading; use --source=PATH instead");
	}
	for($redirects = 0; $redirects < 5; ++$redirects){
		assertOfficialUrl($url);
		ftruncate($sink, 0);
		rewind($sink);
		$curl = curl_init($url);
		curl_setopt_array($curl, [
			CURLOPT_FILE => $sink,
			CURLOPT_USERAGENT => USER_AGENT,
			CURLOPT_REFERER => "https://www.minecraft.net/en-us/download/server/bedrock",
			CURLOPT_HTTPHEADER => ["Accept: */*", "Accept-Language: en-US,en;q=0.9"],
			CURLOPT_HTTP_VERSION => CURL_HTTP_VERSION_1_1,
			CURLOPT_FOLLOWLOCATION => false,
			CURLOPT_CONNECTTIMEOUT => 20,
			CURLOPT_LOW_SPEED_LIMIT => 1024,
			CURLOPT_LOW_SPEED_TIME => 60,
		]);
		$ok = curl_exec($curl);
		$status = curl_getinfo($curl, CURLINFO_RESPONSE_CODE);
		$next = curl_getinfo($curl, CURLINFO_REDIRECT_URL);
		$error = curl_error($curl);
		curl_close($curl);
		if($ok === false){
			fail("download failed: $error. Download the server manually and pass --source=PATH");
		}
		if($status >= 300 && $status < 400 && is_string($next) && $next !== ""){
			$url = $next;
			continue;
		}
		if($status !== 200){
			fail("HTTP $status for $url. Download the server manually and pass --source=PATH");
		}
		return;
	}
	fail("too many redirects");
}

function latestServerUrl() : string{
	$buffer = fopen("php://temp", "w+b");
	httpGet(LINKS_API, $buffer);
	rewind($buffer);
	$json = json_decode((string) stream_get_contents($buffer), true);
	fclose($buffer);
	foreach($json["result"]["links"] ?? [] as $link){
		if(($link["downloadType"] ?? null) === "serverBedrockLinux" && is_string($link["downloadUrl"] ?? null)){
			return $link["downloadUrl"];
		}
	}
	fail("the download list has no Linux server; pass --version=X.Y.Z.W or --source=PATH");
}

/**
 * Unpacks a Bedrock .brarchive container (16-byte header + 256-byte entries).
 *
 * @return array<string, string> filename => raw bytes
 */
function unpackBrarchive(string $data) : array{
	$len = strlen($data);
	if($len < 16 || substr($data, 0, 8) !== "\x7d\x27\x25\xb1\xa0\x52\x70\x26"){
		fail("invalid .brarchive header");
	}
	/** @var array{count: int, ver: int} $header */
	$header = unpack("Vcount/Vver", $data, 8);
	if($header["ver"] !== 1){
		fail("unsupported .brarchive version {$header["ver"]}");
	}
	$count = $header["count"];
	$base = 16 + $count * 256;
	if($count < 0 || $base > $len){
		fail("truncated .brarchive entry table");
	}
	$out = [];
	for($i = 0; $i < $count; ++$i){
		$off = 16 + $i * 256;
		$nameLen = ord($data[$off]);
		if($nameLen < 1 || $nameLen > 247){
			fail("invalid .brarchive filename length at entry $i");
		}
		$name = substr($data, $off + 1, $nameLen);
		if(str_contains($name, "/") || str_contains($name, "\\") || str_contains($name, "\0") || str_contains($name, ":") || $name === "." || $name === ".."){
			fail("unsafe .brarchive filename: $name");
		}
		/** @var array{rel: int, size: int} $meta */
		$meta = unpack("Vrel/Vsize", $data, $off + 248);
		$start = $base + $meta["rel"];
		if($start < $base || $meta["size"] < 0 || $start + $meta["size"] > $len){
			fail("truncated .brarchive entry payload: $name");
		}
		$out[$name] = substr($data, $start, $meta["size"]);
	}
	return $out;
}

/**
 * Where a file inside a BDS tree belongs.
 *
 * @return array{string, string}|null [behaviour pack, path below the destination]
 */
function classify(string $path) : ?array{
	$path = str_replace("\\", "/", $path);
	$pack = '(?:^|/)behavior_packs/(vanilla(?:_[0-9][0-9.]*)?)/';
	if(preg_match("~{$pack}structures/(.+\\.(?:nbt|mcstructure))$~D", $path, $m) !== 1
		//village chest loot, which cubiomes does not have
		&& preg_match("~{$pack}(loot_tables/chests/village/.+\\.json)$~D", $path, $m) !== 1){
		return null;
	}
	//the entry name comes from the archive: it must not leave the destination
	foreach(explode("/", $m[2]) as $segment){
		if($segment === ".." || $segment === "." || $segment === "" || str_contains($segment, "\0") || str_contains($segment, ":")){
			return null;
		}
	}
	return [$m[1], $m[2]];
}

/**
 * Classifies BDS feature files (plain definitions/features/*.json or packed
 * behavior_packs/vanilla* /__brarchive/features.brarchive).
 *
 * @return array{string, string}|null [pack name ("" for definitions/), "plain"|"brarchive"]
 */
function classifyFeature(string $path) : ?array{
	$path = str_replace("\\", "/", $path);
	if(preg_match('~(?:^|/)definitions/features/([a-zA-Z0-9_.-]+\.json)$~D', $path, $m) === 1){
		return ["", $m[1]];
	}
	if(preg_match('~(?:^|/)behavior_packs/(vanilla(?:_[0-9][0-9.]*)?)/__brarchive/features\.brarchive$~D', $path, $m) === 1){
		return [$m[1], "__brarchive"];
	}
	return null;
}

/** Newer packs override files of older ones; "vanilla" is the base. */
function comparePacks(string $a, string $b) : int{
	if($a === "" || $b === ""){
		return $a === $b ? 0 : ($a === "" ? -1 : 1);
	}
	return version_compare(substr($a, 8) ?: "0", substr($b, 8) ?: "0");
}

/** @return array<string, Closure() : string> relative path => reader */
function collectFromZip(ZipArchive $zip) : array{
	$packs = [];
	$featurePacks = [];
	for($i = 0; $i < $zip->numFiles; ++$i){
		$stat = $zip->statIndex($i);
		if($stat === false){
			continue;
		}
		if(($match = classify($stat["name"])) !== null){
			if($stat["size"] > MAX_TEMPLATE_BYTES){
				fail("{$stat["name"]} is implausibly large");
			}
			$packs[$match[0]][$match[1]] = static function() use ($zip, $i) : string{
				$data = $zip->getFromIndex($i);
				return $data !== false ? $data : fail("cannot read entry $i of the archive");
			};
			continue;
		}
		if(($fmatch = classifyFeature($stat["name"])) !== null){
			if($stat["size"] > MAX_TEMPLATE_BYTES){
				fail("{$stat["name"]} is implausibly large");
			}
			if($fmatch[1] === "__brarchive"){
				$data = $zip->getFromIndex($i);
				if($data === false){
					fail("cannot read entry $i of the archive");
				}
				foreach(unpackBrarchive($data) as $fname => $payload){
					if(str_ends_with($fname, ".json")){
						$featurePacks[$fmatch[0]]["features/$fname"] = static fn() : string => $payload;
					}
				}
			}else{
				$featurePacks[$fmatch[0]]["features/{$fmatch[1]}"] = static function() use ($zip, $i) : string{
					$data = $zip->getFromIndex($i);
					return $data !== false ? $data : fail("cannot read entry $i of the archive");
				};
			}
		}
	}
	uksort($packs, comparePacks(...));
	uksort($featurePacks, comparePacks(...));
	return array_merge(
		...array_values($packs ?: [[]]),
		...array_values($featurePacks ?: [[]])
	);
}

/** @return array<string, Closure() : string> */
function collectFromDirectory(string $root) : array{
	$packs = [];
	$featurePacks = [];
	$files = new RecursiveIteratorIterator(new RecursiveDirectoryIterator($root, FilesystemIterator::SKIP_DOTS));
	/** @var SplFileInfo $file */
	foreach($files as $file){
		//the folder may be the server root, behavior_packs/ or a single pack
		$full = str_replace("\\", "/", (string) $file->getRealPath());
		if($file->isLink() || !$file->isFile()){
			continue;
		}
		if(($match = classify($full)) !== null){
			$packs[$match[0]][$match[1]] = static fn() : string => (string) file_get_contents($full);
			continue;
		}
		if(($fmatch = classifyFeature($full)) !== null){
			if($fmatch[1] === "__brarchive"){
				foreach(unpackBrarchive((string) file_get_contents($full)) as $fname => $payload){
					if(str_ends_with($fname, ".json")){
						$featurePacks[$fmatch[0]]["features/$fname"] = static fn() : string => $payload;
					}
				}
			}else{
				$featurePacks[$fmatch[0]]["features/{$fmatch[1]}"] = static fn() : string => (string) file_get_contents($full);
			}
		}
	}
	uksort($packs, comparePacks(...));
	uksort($featurePacks, comparePacks(...));
	return array_merge(
		...array_values($packs ?: [[]]),
		...array_values($featurePacks ?: [[]])
	);
}

function removeTree(string $dir) : void{
	if(!is_dir($dir)){
		return;
	}
	$files = new RecursiveIteratorIterator(
		new RecursiveDirectoryIterator($dir, FilesystemIterator::SKIP_DOTS),
		RecursiveIteratorIterator::CHILD_FIRST
	);
	foreach($files as $file){
		$file->isDir() && !$file->isLink() ? rmdir($file->getPathname()) : unlink($file->getPathname());
	}
	rmdir($dir);
}

$options = getopt("", ["source:", "version:", "out:", "force", "accept-eula", "help"], $rest);
if($rest < $argc || isset($options["help"])){
	usage();
	exit(isset($options["help"]) ? 0 : 2);
}
foreach(["source", "version", "out"] as $name){
	if(isset($options[$name]) && !is_string($options[$name])){
		fail("--$name given more than once");
	}
}
$out = rtrim($options["out"] ?? dirname(__DIR__), "/");
if(basename($out) === "structures"){
	fail("--out is now the folder which contains structures/, use --out=" . dirname($out));
}
//only folders this script created may be replaced
foreach(["structures", "loot_tables", "features"] as $name){
	$dir = "$out/$name";
	if(file_exists($dir) && !(is_dir($dir) && count(scandir($dir)) === 2)){
		if(!isset($options["force"])){
			fail("$dir is not empty; pass --force to replace fetched files");
		}
		if(!is_file("$dir/.fetched-structures")){
			fail("$dir was not created by this script, refusing to replace it");
		}
	}
}

$temporary = null;
$staging = "$out/.partial-" . getmypid();
register_shutdown_function(static function() use (&$temporary, $staging) : void{
	if($temporary !== null && is_file($temporary)){
		unlink($temporary);
	}
	removeTree($staging);
});

$source = $options["source"] ?? null;
if($source === null){
	if(!isset($options["accept-eula"])){
		usage();
		fail("downloading needs --accept-eula");
	}
	$version = $options["version"] ?? null;
	if($version !== null && preg_match('/^\d+(\.\d+){3}$/D', $version) !== 1){
		fail("--version must look like 1.21.0.1");
	}
	$url = $version !== null ? sprintf(VERSION_URL, $version) : latestServerUrl();
	$temporary = tempnam(sys_get_temp_dir(), "bds-") ?: fail("cannot create a temporary file");
	echo "downloading $url\n";
	$sink = fopen($temporary, "w+b");
	httpGet($url, $sink);
	fclose($sink);
	$source = $temporary;
}

if(is_dir($source)){
	$templates = collectFromDirectory((string) realpath($source));
}else{
	if(!extension_loaded("zip")){
		fail("ext-zip is required to read archives; unpack it and pass the folder");
	}
	$zip = new ZipArchive();
	if(!is_file($source) || $zip->open($source, ZipArchive::RDONLY) !== true){
		fail("$source is not a folder or a readable zip archive");
	}
	$templates = collectFromZip($zip);
}
if($templates === []){
	fail("no behavior_packs/vanilla* templates or loot tables found in the source");
}

foreach($templates as $relative => $read){
	//loot_tables/ and features/ already carry their prefix; everything else is a structure
	$target = (str_starts_with($relative, "loot_tables/") || str_starts_with($relative, "features/"))
		? "$staging/$relative"
		: "$staging/structures/$relative";
	if(!is_dir(dirname($target)) && !mkdir(dirname($target), 0777, true)){
		fail("cannot create " . dirname($target));
	}
	if(file_put_contents($target, $read()) === false){
		fail("cannot write $target");
	}
}
foreach(["structures", "loot_tables", "features"] as $name){
	if(!is_dir("$staging/$name")){
		continue;
	}
	touch("$staging/$name/.fetched-structures");
	removeTree("$out/$name");
	if(!rename("$staging/$name", "$out/$name")){
		fail("cannot move the files to $out/$name");
	}
}
echo count($templates) . " files (structure templates, village loot and features) extracted to $out\n";
