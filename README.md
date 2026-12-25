# ext-cubiomes

[![Build and Release](https://github.com/newlandpe/ext-cubiomes/actions/workflows/release.yml/badge.svg)](https://github.com/newlandpe/ext-cubiomes/actions/workflows/release.yml)

A native Minecraft 1.18+ world generator (Y = -64..319) for PocketMine-MP 5.x / Axolotl-PM.
Requires PHP 8.3–8.5 ZTS and `ext-chunkutils2`.

## Build

```bash
phpize
./configure --enable-cubiomes --with-php-config=/path/to/php-config
make -j"$(nproc)"
```

`php-config` and the headers must match the PHP version used by your server (same API version and ZTS build).
Release archives of `pmmp/PHP-Binaries` (php-build-524) do not include `include/`; get the headers from
`php-src` of the same version (`./configure --enable-zts && make install-build install-headers install-programs`).

**Warning:** `phpize --clean` deletes the `tests/` directory. Use `make clean` to clean the build instead.

In the server's `php.ini`: `extension=cubiomes`.

## PocketMine-MP plugin

Plugin source and integration tests are maintained in [CubiomesGenerator](https://github.com/newlandpe/CubiomesGenerator).
In `server.properties`, set `level-type=cubiomes`. Generator options: empty, `1.18`, `1.19`, `1.20`, or `1.21`.

## Vanilla structures

The templates belong to Mojang, so they are not included in the repository or `.phar`. Each server owner must download them.

```bash
php bin/fetch-structures.php --accept-eula --out=<data>/plugin_data/CubiomesGenerator/structures
php bin/fetch-structures.php --source=/path/to/bedrock-server.zip --out=...
```

`--accept-eula` means you agree to the Minecraft EULA. `--version=X.Y.Z.W` selects a specific server version;
`--force` replaces previously extracted files. Without `--out`, files are written to `./structures` (listed in `.gitignore`). Restart the server afterward. The plugin works without structures if no templates are installed.

In BDS, overworld structures are stored as Java-format `.nbt`; `.mcstructure` contains only a few mobs.
The parser reads both formats (`.mcstructure` versions 1 and 2).

| Structure | Placement |
|---|---|
| Village | Jigsaw assembly; streets follow the terrain, houses have foundations, and raised walkways cross water |
| Pillager outpost | Tower and up to three attachments |
| Ancient city, trail ruins | Underground jigsaw assembly |
| Igloo | Basement with a 50% chance |
| Shipwreck, ocean ruins, ruined portal | Single template |
| Woodland mansion | BDS rooms placed with vanilla layout rules (the layout exists only in the game code and is reproduced here) |
| Fossils (desert, swamp) | BDS bones; the plugin adds ores (coal, and diamonds deeper down) |
| Coral reefs (warm ocean) | BDS shape; color, plants, and sea pickles are randomized |
| Desert pyramid, jungle temple, witch hut, monument | **Not generated:** BDS has no templates for them |

> [!NOTE]
> Structure generation is partial: chests have no loot, villagers and mobs do not spawn, and structure processors for moss, cracks, and zombie villages are not applied. Waterlogging is ignored, and the translator skips block states the target PocketMine API does not provide.
>
> Fossil and coral reef locations are chosen from the world seed because Cubiomes does not provide their placement positions; they therefore differ from Java. Mansions use Java's locations for the same seed when terrain is at least Y=60, but their room layouts differ. BDS does not provide jigsaw pool lists or weights, so village pools are inferred from directories and pieces are chosen equally. Villages look vanilla but do not match Java exactly.

Blocks with block entities (chests, beds, pots) receive their block entities on the main thread after chunk generation. The first planning pass for a large structure takes about 60–100 ms (once per structure).

## API

```php
new Cubiomes\WorldGenerator(int $seed, array $blockStateMap, int $mcVersion = Cubiomes\MC_1_21)
generateChunk(int $chunkX, int $chunkZ): array   // [blocks, biomes], subY keys -4..19
getStructuresForChunk(int $chunkX, int $chunkZ): array
    // list<array{type: string, x: int, z: int}>: structures whose blocks may reach this chunk;
    // x, z are block coordinates of the starting chunk
getJavaBiomeAt(int $x, int $y, int $z): int      // directly from cubiomes
getSurfaceHeight(int $x, int $z): int            // before caves are carved
static javaToBedrockBiome(int $id): int          // unknown IDs -> plains
```

Version constants: `Cubiomes\MC_1_18` through `Cubiomes\MC_1_21_11` (aliased as `Cubiomes\MC_1_21`, default) and `Cubiomes\MC_26_1`..`Cubiomes\MC_26_4` (`Cubiomes\MC_NEWEST`). They are also exposed on `Cubiomes\WorldGenerator`.

Required block map keys: `air stone deepslate bedrock water grass dirt sand gravel snow`
(`snow` is the snow layer). Optional keys (fallbacks are used if absent): `snow_block ice packed_ice lava
sandstone red_sand terracotta orange_terracotta mycelium podzol mud calcite`.
Unknown keys raise `ValueError`.

Ores: `{coal,iron,gold,diamond,redstone,lapis,copper,emerald}_ore` and `deepslate_*_ore` (without them,
stone or deepslate is left in place). Trees: `{oak,birch,spruce,jungle,acacia,dark_oak,cherry,mangrove}_log`
and `_leaves`. Plants: `short_grass fern poppy dandelion sugar_cane cactus dead_bush`.
Missing tree or plant keys disable the corresponding feature.

## Tests

```bash
php -d extension=./modules/cubiomes.so tests/test_gen.php                   # PM_SRC=... checks BiomeIds
php -d extension=./modules/cubiomes.so tests/test_threads.php               # requires pmmpthread
php -d extension=./modules/cubiomes.so tests/test_features.php              # ores, trees, plants
php -d extension=./modules/cubiomes.so tests/test_structures.php
```

PocketMine plugin tests and the real-server harness live in [CubiomesGenerator](https://github.com/newlandpe/CubiomesGenerator).

## Exact and approximate behavior

* Climate noise and biomes come from `xpple/cubiomes` (4×4×4, as in Java).
* 3D terrain shape (including overhangs, mountains, rivers, and noise caves — cheese, spaghetti 2D/3D, noodle, pillars, and entrances) and cave/canyon carvers come from `xpple/cubiomes` (`terrainnoise` and `carver`), matching Java 1.18+ density.
* Aquifers (simplified to sea-level water and lava below Y = -55), surface painting, ores, trees, and plants remain custom approximations, so final blocks **do not** match a Java world 1:1.
* Ores follow the 1.18+ height distribution (veins exposed to air are not filtered, so there are somewhat more diamonds than in vanilla). Tree and plant shapes are simplified; large oaks, bamboo, vines, and hanging vines are not generated.
* Trees do not grow near villages, outposts, igloos, shipwrecks, or portals, **even when templates are not installed**.
* The Nether and End are not supported.
* Water and lava are static. A solid lid is preserved under oceans and rivers so carvers do not open straight into surface water.
