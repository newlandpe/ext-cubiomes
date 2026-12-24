<?php
/** Usage: php -d phar.readonly=0 tools/build_phar.php <source-dir> <output.phar> */
declare(strict_types=1);

if($argc !== 3){
	fwrite(STDERR, "usage: php -d phar.readonly=0 {$argv[0]} <source-dir> <output.phar>\n");
	exit(2);
}
[, $source, $output] = $argv;
@unlink($output);
$phar = new Phar($output);
$phar->buildFromDirectory($source);
$phar->setStub("<?php __HALT_COMPILER();");
echo "built $output (" . count($phar) . " files)\n";
