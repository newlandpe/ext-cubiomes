# ext-cubiomes

Нативний генератор світів Minecraft 1.18+ (Y = -64..319) для PocketMine-MP 5.x / Axolotl-PM.
PHP 8.3–8.5 ZTS, потрібен `ext-chunkutils2`.

## Збірка

    phpize
    ./configure --enable-cubiomes --with-php-config=/шлях/до/php-config
    make -j"$(nproc)"

`php-config` і заголовки мають відповідати PHP вашого сервера (та сама версія API, ZTS).
Релізні архіви `pmmp/PHP-Binaries` (збірка php-build-524) не містять `include/`: заголовки треба
брати з `php-src` тієї ж версії (`./configure --enable-zts && make install-build install-headers install-programs`).

**Увага:** `phpize --clean` видаляє теку `tests/`. Для очищення користуйтеся `make clean`.

У `php.ini` сервера: `extension=cubiomes`.

## Плагін

    php -d phar.readonly=0 tools/build_phar.php plugin CubiomesGenerator.phar

`server.properties`: `level-type=cubiomes`. Опція генератора: порожньо, `1.18`, `1.19`, `1.20` або `1.21`.

## API

    new Cubiomes\WorldGenerator(int $seed, array $blockStateMap, int $mcVersion = Cubiomes\MC_1_21)
    generateChunk(int $chunkX, int $chunkZ): array   // [blocks, biomes], ключі subY -4..19
    getJavaBiomeAt(int $x, int $y, int $z): int      // напряму з cubiomes
    getSurfaceHeight(int $x, int $z): int            // до вирізання печер
    static javaToBedrockBiome(int $id): int          // невідомі -> plains

Обов'язкові ключі мапи: `air stone deepslate bedrock water grass dirt sand gravel snow`
(`snow` — шар снігу). Необов'язкові (із заміною, якщо відсутні): `snow_block ice packed_ice lava
sandstone red_sand terracotta orange_terracotta mycelium podzol mud calcite`.
Невідомий ключ — `ValueError`.

## Тести

    php -d extension=./modules/cubiomes.so tests/test_gen.php       # PM_SRC=... перевіряє BiomeIds
    php -d extension=./modules/cubiomes.so tests/test_threads.php   # потрібен pmmpthread
    tests/server/run.sh <php> <PocketMine-MP.phar>                  # реальний сервер

## Що точне, а що наближене

* Кліматичні шуми та біоми — з cubiomes (4×4×4, як у Java).
* Загальна висота — з offset-сплайна cubiomes (`surfaceY = 128 * depth(y=0)`).
* Деталізація рельєфу, річки, печери, правила поверхні — власна апроксимація. Блоки **не**
  збігаються з Java-світом того ж сіда.
* `populateChunk` порожній: немає дерев, рослинності, руд, структур. Nether та End не підтримуються.
* Вода і лава статичні. Біля річок печера може зрідка відкритися збоку у воду.
