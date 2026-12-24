/* The place where a program around the app puts its own way to answer requests. */
#include "system_host.h"

static uint32_t (*provider)(const uint8_t *ask, size_t len, void *data);
static void *provided;

void bn_sys_provide(uint32_t (*take)(const uint8_t *ask, size_t len, void *data), void *data) {
    provider = take;
    provided = data;
}

uint32_t bn_sys_offer(const uint8_t *ask, size_t len) { return provider ? provider(ask, len, provided) : 0; }
