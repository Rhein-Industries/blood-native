/* A host that shows nothing and measures everything as empty, for tests without a phone. A real host,
 * or a test that wants to see what the app asks for, defines the same functions and wins. */
#include "mobile_host.h"

#define OTHERWISE __attribute__((weak))

/* Posts work here as they do on a phone. */
#pragma weak bn_post
#pragma weak bn_posted
#pragma weak bn_read_post
#pragma weak bn_wait
#pragma weak bn_turn
#pragma weak bn_turning
#pragma weak bn_ending
#pragma weak bn_start_hidden
#pragma weak bn_starts_hidden
#pragma weak bn_name_app
#pragma weak bn_app_id
#include "../../desktop/host/post.c"

OTHERWISE uint32_t bn_apply(const uint8_t *bytes, size_t len) { (void)bytes, (void)len; return 1; }
OTHERWISE void bn_measure(uint32_t kind, const uint8_t *bytes, size_t len, double w, double h, double room_w, double *out, size_t cap) {
    (void)kind, (void)bytes, (void)len, (void)w, (void)h, (void)room_w;
    for (size_t i = 0; i < cap; i++) out[i] = 0;
}
OTHERWISE void bn_want_frame(void) {}
OTHERWISE void bn_quit(void) {}
OTHERWISE void bn_keep(const uint8_t *state, size_t len) { (void)state, (void)len; }
OTHERWISE void bn_wake(void) {}
/* On a phone the loop is the system's: nobody waits for an event here. */
OTHERWISE size_t bn_next(double ms) { (void)ms; return 0; }
