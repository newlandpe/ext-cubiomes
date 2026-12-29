dnl config.m4 for ext/cubiomes

PHP_ARG_ENABLE([cubiomes],
  [whether to enable the cubiomes world generator],
  [AS_HELP_STRING([--enable-cubiomes], [Enable cubiomes world generator support])],
  [no])

if test "$PHP_CUBIOMES" != "no"; then
  PHP_ADD_LIBRARY(m, 1, CUBIOMES_SHARED_LIBADD)
  PHP_SUBST(CUBIOMES_SHARED_LIBADD)

  dnl -fwrapv is mandatory: cubiomes relies on wrapping signed overflow.
  dnl -fvisibility=hidden keeps cubiomes symbols from clashing with other modules.
  CUBIOMES_CFLAGS="-std=gnu11 -O3 -fwrapv -fvisibility=hidden"

  PHP_NEW_EXTENSION(cubiomes,
    php_cubiomes.c chunk_packer.c terrain_gen.c aquifer.c features.c structures.c seed_finder.c \
    cubiomes/noise.c cubiomes/biomes.c cubiomes/layers.c \
    cubiomes/biomenoise.c cubiomes/generator.c cubiomes/finders.c cubiomes/quadbase.c \
    cubiomes/terrainnoise.c cubiomes/carver.c cubiomes/sin.c \
    cubiomes/xrms.c cubiomes/util.c \
    cubiomes/features/abandoned_camp.c cubiomes/features/end_city.c \
    cubiomes/features/fortress.c cubiomes/features/mineshaft.c \
    cubiomes/features/ocean_ruin.c cubiomes/features/ore.c \
    cubiomes/features/overworld_fossil.c cubiomes/features/stronghold.c,
    $ext_shared,, $CUBIOMES_CFLAGS)

  PHP_ADD_BUILD_DIR($ext_builddir/cubiomes)
  PHP_ADD_BUILD_DIR($ext_builddir/cubiomes/features)
  PHP_ADD_EXTENSION_DEP(cubiomes, chunkutils2)
fi
