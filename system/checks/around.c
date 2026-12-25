/* A program around the app that is not written in Blood: it answers every request for a color with green, tells
 * the app of a text that was shared to it, and opens every link by itself. */
#include "../host/system_host.h"
#include <stdlib.h>
#include <string.h>

static uint32_t take(const uint8_t *ask, size_t len, void *shade) {
    uint32_t tag, color = *(const uint32_t *)shade;
    if (len < 5) return 0;
    if (ask[0] == BN_ASK_OPEN_URL) {
        memcpy(&tag, ask + 1, 4);
        uint8_t *done = malloc(5 + tag);
        memcpy(done, ask, 5 + tag);
        done[0] = BN_TELL_DONE;
        bn_post((const uint8_t *)"system", 6, done, 5 + tag);
        free(done);
        return 1;
    }
    if (ask[0] != BN_ASK_COLOR) return 0;
    memcpy(&tag, ask + 1, 4);
    /* The tag of the answer is the one of the request, so its bytes stay as they are. */
    uint8_t *out = malloc(len + 5);
    memcpy(out, ask, len);
    out[0] = BN_TELL_COLOR;
    out[5 + tag] = 1;
    memcpy(out + 6 + tag, &color, 4);
    bn_post((const uint8_t *)"system", 6, out, len + 5);
    free(out);
    static const uint8_t shared[] = {BN_TELL_SHARED, 0, 0, 0, 0, 4, 0, 0, 0, 'L', 'o', 'o', 'k', 2, 0, 0, 0, 'A', 't'};
    bn_post((const uint8_t *)"system", 6, shared, sizeof shared);
    return 1;
}

void around_begin(void) {
    static uint32_t green = 0x00ff00ff;
    bn_sys_provide(take, &green);
}
