#!/usr/bin/env bash
# End-to-end test on a real PocketMine-MP server.
# Usage: tests/server/run.sh <php-binary> <PocketMine-MP.phar> [work-dir]
set -euo pipefail
PHP=$(realpath "$1"); PM=$(realpath "$2"); WORK=${3:-$(mktemp -d)}
ROOT=$(realpath "$(dirname "$0")/../..")
# the official PocketMine binaries have every required extension built in; set
# CB_PHP_ARGS="" to use your php.ini (needed when extensions are shared objects)
read -r -a PHP_ARGS <<< "${CB_PHP_ARGS--n}"

mkdir -p "$WORK/plugins"
"$PHP" -n -d phar.readonly=0 "$ROOT/tools/build_phar.php" "$ROOT/plugin" "$WORK/plugins/CubiomesGenerator.phar"
"$PHP" -n -d phar.readonly=0 "$ROOT/tools/build_phar.php" "$ROOT/tests/server/probe" "$WORK/plugins/CubiomesProbe.phar"
# structures are exercised only if the templates have been fetched
STRUCTURES=${CB_STRUCTURES:-$ROOT/structures}
if [ -d "$STRUCTURES/village" ]; then
	mkdir -p "$WORK/plugin_data/CubiomesGenerator"
	cp -r "$STRUCTURES" "$WORK/plugin_data/CubiomesGenerator/structures"
fi
cat > "$WORK/server.properties" <<PROPS
level-name=world
level-type=cubiomes
level-seed=12345
server-port=29132
server-portv6=29133
xbox-auth=off
enable-ipv6=off
PROPS

cd "$WORK"
timeout 480 "$PHP" "${PHP_ARGS[@]}" -d extension="$ROOT/modules/cubiomes.so" -d phar.require_hash=1 -d memory_limit=1G \
	"$PM" --no-wizard --disable-ansi --data="$WORK" --plugins="$WORK/plugins" < /dev/null | tee console.log
if [ -d "$STRUCTURES/village" ]; then
	grep -qE 'PROBE STRUCTURES .* paths=[1-9][0-9]* tileBlocks=[1-9][0-9]* missingTiles=0 ' console.log
fi
grep -q 'PROBE RESULT populated=300 bad=0 ' console.log && echo "SERVER TEST PASSED ($WORK)"
! grep -qE '\[(Server thread|.*)/(CRITICAL|EMERGENCY)\]' console.log
