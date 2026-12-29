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

## API

```php
new Cubiomes\WorldGenerator(
    int $seed,
    array $blockStateMap,
    int $mcVersion = Cubiomes\MC_1_21,
    int $dimension = Cubiomes\DIM_OVERWORLD,
    int $flags = 0
)
generateChunk(int $chunkX, int $chunkZ): array
    // [blocks, biomes]; subY keys -4..19 (Overworld >=1.18), 0..15 (Overworld <1.18), 0..7 (Nether/End)
getStructuresForChunk(int $chunkX, int $chunkZ): array
    // list<array{type: string, x: int, z: int}> for the generator's dimension
getFossilsForChunk(int $chunkX, int $chunkZ): array
    // coal_fossil and diamond_fossil positions, rotations, sizes and ore counts
getStructureVariant(string $type, int $x, int $z): ?array
    // includes terrain-validated nether_fossil + hasGhast flag
getStructurePieces(string $type, int $x, int $z, int $maxPieces = 256): array
getStrongholds(int $limit = 128): array
isViableEndCityTerrain(int $x, int $z): bool
getFixedEndGateways(): array                     // 20 inner End gateways
getLinkedEndGateway(int $srcX, int $srcZ): array // ['chunkX', 'chunkZ', 'x', 'z'] (DIM_END)
getVillageHouseList(int $chunkX, int $chunkZ): array // pre-1.14 village house counts
getSpawn(): array                                // ['x' => int, 'y' => int, 'z' => int]
isSlimeChunk(int $chunkX, int $chunkZ): bool
getJavaBiomeAt(int $x, int $y, int $z): int      // 1:1 with 3D Voronoi zoom
getSurfaceHeight(int $x, int $z): int
checkForBiomes(int $x, int $z, int $w, int $h, array $required, array $excluded = [], array $matchAny = [], int $scale = 4, int $y = 0): bool
getBiomeCenters(int $x, int $z, int $w, int $h, int $biomeId, int $minSize = 1, int $tolerance = 1, int $limit = 64): array
monteCarloBiomes(int $x, int $z, int $w, int $h, array $targetBiomes, float $coverage, float $confidence = 0.95, int $scale = 4, int $y = 0): bool
static isQuadBase(string $type, int $seed, int $mcVersion = Cubiomes\MC_1_21, int $radius = 128): float
static getQuadHutConstellation(int $seed): int
static scanForQuads(string $type, int $seed, int $regX, int $regZ, int $regW, int $regH, int $mcVersion = Cubiomes\MC_1_21, int $radius = 128, int $limit = 64): array
static getOptimalAfk(array $positions, int $ax, int $ay, int $az): array
static javaToBedrockBiome(int $id): int          // unknown IDs -> plains
```

Version constants: `Cubiomes\MC_1_13` through `Cubiomes\MC_1_21_11` (aliased as `Cubiomes\MC_1_21`, default) and `Cubiomes\MC_26_1`..`Cubiomes\MC_26_4` (`Cubiomes\MC_NEWEST`). Dimension constants: `Cubiomes\DIM_NETHER`, `Cubiomes\DIM_OVERWORLD`, `Cubiomes\DIM_END`. Generator flags: `Cubiomes\LARGE_BIOMES`, `Cubiomes\FORCE_OCEAN_VARIANTS`. Quad constellation constants: `Cubiomes\CST_NONE`, `Cubiomes\CST_IDEAL`, `Cubiomes\CST_CLASSIC`, `Cubiomes\CST_NORMAL`, `Cubiomes\CST_BARELY`. All constants are also exposed on `Cubiomes\WorldGenerator`.

Required block map keys: `air stone deepslate bedrock water grass dirt sand gravel snow`
(`snow` is the snow layer). Optional keys (fallbacks are used if absent): `snow_block ice packed_ice lava
sandstone red_sand terracotta orange_terracotta mycelium podzol mud calcite granite diorite andesite tuff clay infested_stone`.
Nether/End optional keys: `netherrack soul_sand soul_soil basalt blackstone crimson_nylium warped_nylium magma
nether_quartz_ore nether_gold_ore ancient_debris end_stone`.
Unknown keys raise `ValueError`.

Ores: `{coal,iron,gold,diamond,redstone,lapis,copper,emerald}_ore` and `deepslate_*_ore` (without them,
stone or deepslate is left in place). Trees: `{oak,birch,spruce,jungle,acacia,dark_oak,cherry,mangrove}_log`
and `_leaves`. Plants: `short_grass fern poppy dandelion sugar_cane cactus dead_bush`.
Missing tree or plant keys disable the corresponding feature.

## Tests

```bash
php -n -d extension=chunkutils2 -d extension=./modules/cubiomes.so tests/test_gen.php       # PM_SRC=... checks BiomeIds
php -n -d extension=chunkutils2 -d extension=./modules/cubiomes.so tests/test_threads.php   # requires pmmpthread
php -n -d extension=chunkutils2 -d extension=./modules/cubiomes.so tests/test_features.php  # ores, trees, plants
php -n -d extension=chunkutils2 -d extension=./modules/cubiomes.so tests/test_structures.php
php -n -d extension=chunkutils2 -d extension=./modules/cubiomes.so tests/test_seed_finder.php
```

PocketMine plugin tests and the real-server harness live in [CubiomesGenerator](https://github.com/newlandpe/CubiomesGenerator).

## Exact and approximate behavior

* Climate noise, 3D biomes with 1:1 Voronoi zoom (`voronoiAccess3D`), 3D terrain density (`terrainnoise`), cave/canyon carvers (`carver`), ores and underground rock blobs (`ore`), Overworld fossils (`overworld_fossil`), spawn (`getSpawn`), slime chunks (`isSlimeChunk`), structure positions/variants/pieces, and strongholds come from `xpple/cubiomes`.
* Overworld (1.13+), Nether, and End are supported.
* Aquifers (simplified to sea-level water and lava below Y = -55 in 1.18+ Overworld, Y = 10 in pre-1.18 Overworld, Y = 31 in Nether), surface painting, trees, and plants remain custom approximations, so final blocks **do not** match a Java world 1:1.
* Trees do not grow near villages, outposts, igloos, shipwrecks, or portals, **even when templates are not installed**.
* Water and lava are static. Carvers avoid exposing water directly above or horizontally adjacent to prevent floating water without adding hard shoreline walls.

## Contributing

Contributions are welcome and appreciated! Here's how you can contribute:

1. Fork the project
2. Create your feature branch (`git checkout -b feature/AmazingFeature`)
3. Commit your changes (`git commit -m 'Add some AmazingFeature'`)
4. Push to the branch (`git push origin feature/AmazingFeature`)
5. Open a Pull Request

Please make sure to update tests as appropriate and adhere to the existing coding style.

## License

This project is licensed under the CSSM Unlimited License v2.0 (CSSM-ULv2). Please note that this is a custom license. See the [LICENSE](LICENSE) file for details.
