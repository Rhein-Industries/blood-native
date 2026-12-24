/* What the two sides of the bridge say to each other: each call is a Call, `len` bytes that belong to
 * it, and then an answer of a uint32_t length with that many bytes. A CALL_WAKE has no answer. */
#ifndef WIN32_CHECK_LINK_H
#define WIN32_CHECK_LINK_H

#include <stdint.h>

enum { CALL_OPEN = 1, CALL_CLOSE, CALL_APPLY, CALL_MEASURE, CALL_NEXT, CALL_FRAME, CALL_NOW, CALL_WAKE, CALL_PROBE, CALL_DUMP };

typedef struct {
    uint32_t what, len, kind, reserved;
    uint64_t id;
    double a, b, c;
} Call;

#endif
