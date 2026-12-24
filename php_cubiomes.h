#ifndef PHP_CUBIOMES_H
#define PHP_CUBIOMES_H

#include "php.h"

#define PHP_CUBIOMES_VERSION "1.0.0"

extern zend_module_entry cubiomes_module_entry;
#define phpext_cubiomes_ptr &cubiomes_module_entry

/*
 * ZEND_ENABLE_STATIC_TSRMLS_CACHE is intentionally not used: EG() resolves the
 * calling thread's context every time, so there is no per-thread cache to
 * initialise in each AsyncWorker.
 */

#endif /* PHP_CUBIOMES_H */
