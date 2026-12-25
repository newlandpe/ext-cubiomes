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

## Ванільні структури

Шаблони належать Mojang, тому їх немає ні в репозиторії, ні в `.phar`: кожен власник сервера
завантажує їх сам.

    php bin/fetch-structures.php --accept-eula --out=<data>/plugin_data/CubiomesGenerator/structures
    php bin/fetch-structures.php --source=/шлях/до/bedrock-server.zip --out=...

`--accept-eula` означає згоду з Minecraft EULA. `--version=X.Y.Z.W` бере конкретну версію сервера,
`--force` замінює раніше розпаковані файли. Без `--out` файли лягають у `./structures`
(є в `.gitignore`). Після цього перезапустіть сервер. Без шаблонів плагін працює без структур.

У BDS наземні структури лежать у форматі **Java** `.nbt`, у `.mcstructure` там лише кілька мобів.
Парсер читає обидва формати (`.mcstructure` версій 1 і 2).

| Структура | Як розміщується |
|---|---|
| село | jigsaw-збірка, вулиці повторюють рельєф, будинки з фундаментом; над водою настил |
| аванпост | вежа і до трьох прибудов |
| стародавнє місто, руїни стежки | jigsaw-збірка під землею |
| іглу | з шансом 50 % підвал |
| корабель, океанські руїни, зруйнований портал | один шаблон |
| маєток | кімнати з BDS за ванільними правилами планування (сам план є лише в коді гри, тут він відтворений) |
| скам’янілості (пустеля, болото) | кістки з BDS; руди (вугілля, глибше алмази) додає плагін |
| коралові рифи (теплий океан) | форма з BDS; колір, рослини й морські огірки випадкові |
| пустельна піраміда, храм у джунглях, хатина відьми, монумент | **не будуються**: шаблонів у BDS немає |

Обмеження: скрині порожні (без loot-таблиць), мешканці й моби не з'являються, «процесори»
(мох, тріщини, зомбі-села) не застосовуються, waterlogging ігнорується, непідтримувані PocketMine
блоки (поршні, sculk-сенсори тощо) пропускаються. Скам’янілості й рифи не мають позицій у cubiomes: кожен чанк кидає жереб від сіда, тому їхні
місця не збігаються з Java. Маєток стоїть там, де й у Java-світі того ж сіда (якщо рельєф тут не нижчий за y=60), але
розташування кімнат інше. Мобів із нього немає. Списків і ваг jigsaw-пулів у BDS немає, тому
пули виводяться з тек і вибір рівноймовірний: села схожі на ванільні, але не збігаються з ними.

Блоки з даними (скрині, ліжка, горщики) отримують tile на головному потоці після генерації чанка.
Перше планування великої структури там займає близько 60–100 мс (разово на структуру).

## API

    new Cubiomes\WorldGenerator(int $seed, array $blockStateMap, int $mcVersion = Cubiomes\MC_1_21)
    generateChunk(int $chunkX, int $chunkZ): array   // [blocks, biomes], ключі subY -4..19
    getStructuresForChunk(int $chunkX, int $chunkZ): array
        // list<array{type: string, x: int, z: int}>: структури, чиї блоки можуть дістати до чанка;
        // x, z - блокові координати стартового чанка
    getJavaBiomeAt(int $x, int $y, int $z): int      // напряму з cubiomes
    getSurfaceHeight(int $x, int $z): int            // до вирізання печер
    static javaToBedrockBiome(int $id): int          // невідомі -> plains

Обов'язкові ключі мапи: `air stone deepslate bedrock water grass dirt sand gravel snow`
(`snow` — шар снігу). Необов'язкові (із заміною, якщо відсутні): `snow_block ice packed_ice lava
sandstone red_sand terracotta orange_terracotta mycelium podzol mud calcite`.
Невідомий ключ — `ValueError`.

Руди: `{coal,iron,gold,diamond,redstone,lapis,copper,emerald}_ore` та `deepslate_*_ore` (без них
лишається камінь чи діпслейт). Дерева: `{oak,birch,spruce,jungle,acacia,dark_oak,cherry,mangrove}_log`
і `_leaves`. Рослини: `short_grass fern poppy dandelion sugar_cane cactus dead_bush`.
Відсутні ключі дерев і рослин вимикають відповідний елемент.

## Тести

    php -d extension=./modules/cubiomes.so tests/test_gen.php       # PM_SRC=... перевіряє BiomeIds
    php -d extension=./modules/cubiomes.so tests/test_threads.php   # потрібен pmmpthread
    php -d extension=./modules/cubiomes.so tests/test_features.php  # руди, дерева, рослини
    php -d extension=./modules/cubiomes.so tests/test_structures.php
    PM_SRC=... php -d extension=./modules/cubiomes.so tests/test_plugin.php   # парсер і розміщення
    tests/server/run.sh <php> <PocketMine-MP.phar>                  # реальний сервер

## Що точне, а що наближене

* Кліматичні шуми та біоми — з cubiomes (4×4×4, як у Java).
* Загальна висота — з offset-сплайна cubiomes (`surfaceY = 128 * depth(y=0)`).
* Деталізація рельєфу, річки, печери, правила поверхні — власна апроксимація. Блоки **не**
  збігаються з Java-світом того ж сіда.
* Руди — за висотною таблицею 1.18+ (без відсіву жил, відкритих у повітря, тому алмазів дещо більше,
  ніж у ванілі). Дерева й рослини — спрощені форми; великих дубів, бамбука, ліан і лоз немає.
* Дерева не ростуть поблизу сіл, аванпостів, іглу, кораблів і порталів, **навіть якщо шаблони не
  встановлені**.
* Nether та End не підтримуються.
* Вода і лава статичні. Біля річок печера може зрідка відкритися збоку у воду.
