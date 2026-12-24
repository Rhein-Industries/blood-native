/* For platforms that system_host.h has no implementation for yet: apps start and run, and every
 * request is answered with a failure. */
#include "system_host.h"
#include <stdlib.h>
#include <string.h>

uint32_t bn_sys_start(const uint8_t *id, size_t id_len, const uint8_t *name, size_t name_len, uint32_t single,
                      const uint8_t *args, size_t args_len) {
    (void)id, (void)id_len, (void)name, (void)name_len, (void)single, (void)args, (void)args_len;
    return 1;
}
static void clear(double *out, size_t len) {
    for (size_t i = 0; i < len; i++) out[i] = 0;
}
size_t bn_sys_displays(uint8_t *out, size_t cap) {
    if (cap >= 4) memset(out, 0, 4);
    return 4;
}
void bn_sys_opened(const double *place, size_t len) { (void)place, (void)len; }
void bn_sys_window(double *place, size_t len) { clear(place, len); }
void bn_sys_settled(uint32_t waiting) { (void)waiting; }
void bn_sys_stop(void) {}
uint32_t bn_sys_opens(const uint8_t *kind, size_t len) { return (void)kind, (void)len, 0; }
void bn_sys_refresh(const uint8_t *folder, size_t len) { (void)folder, (void)len; }

void bn_sys_ask(const uint8_t *bytes, size_t len) {
    static const char why[] = "the package `system` cannot do this on this system yet";
    uint32_t tag_len, why_len = sizeof why - 1;
    if (len < 5) return;
    memcpy(&tag_len, bytes + 1, 4);
    if (tag_len > len - 5) return;
    uint8_t *out = malloc(10 + (size_t)tag_len + why_len);
    if (!out) return;
    out[0] = BN_TELL_FAILED;
    memcpy(out + 1, bytes + 1, 4 + (size_t)tag_len);
    out[5 + tag_len] = BN_NO_UNAVAILABLE;
    memcpy(out + 6 + tag_len, &why_len, 4);
    memcpy(out + 10 + tag_len, why, why_len);
    bn_post((const uint8_t *)"system", 6, out, 10 + (size_t)tag_len + why_len);
    free(out);
}
