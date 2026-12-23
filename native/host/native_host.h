/* The interface between `native` and a platform host. `native/host.blood` declares the same
 * functions. A host creates and updates the platform's own views and queues what the user does; it
 * holds no app state. Every call happens on the main thread, except bn_wake.
 *
 * Changes made through bn_apply must not come back as events. A node the host does not know is
 * ignored. */
#ifndef BLOOD_NATIVE_HOST_H
#define BLOOD_NATIVE_HOST_H

#include "bn_wire.h"

/* Opens the window. Returns 0 if there is no display. */
uint32_t bn_open(const uint8_t *title, size_t title_len, double width, double height);
void bn_close(void);

/* Carries out one change buffer (see bn_wire.h). Returns 0 if it could not be read to its end. */
uint32_t bn_apply(const uint8_t *bytes, size_t len);

/* Sizes the content of a node of kind `kind`. A width or height below 0 is not known yet. Writes
 * width, height and the distance from the top to the first baseline. */
void bn_measure(uint32_t kind, const uint8_t *bytes, size_t len, double w, double h, double room_w, double *out, size_t cap);

/* Waits up to `ms` milliseconds for an event, without end if `ms` is below 0, and returns its size
 * in bytes, or 0 if there was none. bn_read copies the event last returned. */
size_t bn_next(double ms);
void bn_read(uint8_t *out, size_t cap);

/* Asks for one BN_EV_FRAME when the next frame is due. */
void bn_want_frame(void);
/* Milliseconds since the host started. */
double bn_now(void);
/* Makes bn_next return, from any thread. */
void bn_wake(void);

/* For tests: acts on a node the way the user would (`what` is a BN_EV_*), and describes the views
 * that exist. bn_probe_dump returns the length of the description, whatever `cap` is. */
uint32_t bn_probe(uint32_t what, uint64_t id, double a, double b, const uint8_t *text, size_t len);
size_t bn_probe_dump(uint8_t *out, size_t cap);

#endif
