/* The interface between `native` and a platform host. `native/host.blood` declares the same
 * functions. A host creates and updates the platform's own views and queues what the user does; it
 * holds no app state. Every call happens on the main thread, except bn_wake and bn_post.
 *
 * Changes made through bn_apply must not come back as events, and neither must an event come from a
 * view that is gone, even if another has its number by now. A node the host does not know is
 * ignored. A field that the user changed again since the last event keeps what is in it, and so
 * does one in which an input method is at work: the app answers the newer text next. */
#ifndef BLOOD_NATIVE_HOST_H
#define BLOOD_NATIVE_HOST_H

#include "bn_wire.h"

/* Opens the window. Returns 0 if there is no display. */
uint32_t bn_open(const uint8_t *title, size_t title_len, double width, double height);
void bn_close(void);

/* Carries out one change buffer (see bn_wire.h). Returns 0 if it could not be read to its end; what
 * came before the part that makes no sense has been carried out then. */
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

/* The rest is in post.c, the same for every platform. */

/* The window that bn_open just made shall not show with its first content, but with BN_OP_SHOW or when the user
 * starts the app again. For a host: bn_starts_hidden says whether that is so. */
void bn_start_hidden(void);
uint32_t bn_starts_hidden(void);

/* The id of the app, such as `com.acme.orders`, before bn_open. A desktop may find the app's name and icon by it: on
 * Linux the window belongs to the desktop entry with this name. For a host: bn_app_id is NULL without one. */
void bn_name_app(const uint8_t *id, size_t len);
const char *bn_app_id(void);

/* bn_next for the loop of an app. While it waits, the host may give the app a turn with bn_turn, which
 * calls `turn` with `app`. That returns whether the app wants to end. */
size_t bn_wait(double ms, uint32_t (*turn)(void *app), void *app);

/* For a host, not for the app. Some systems keep bn_next for long: a loop of their own runs as long as
 * the user sizes the window or has a menu open. From inside such a loop the host calls bn_turn when a
 * frame is due, when something was queued and after bn_wake; the app then takes what is queued and
 * draws. Outside of bn_wait, and from inside itself, it does nothing.
 *
 * While bn_turning, bn_next is called with 0 and must take only what is in the host's queue. The
 * events of the system belong to the loop that runs. */
void bn_turn(void);
uint32_t bn_turning(void);
/* Whether the app said in such a turn that it wants to end. The host then leaves the loop. */
uint32_t bn_ending(void);

/* Leaves `len` bytes for the app from the code named `of`, from any thread. The app hears of them in
 * the order they came, once it has drawn for the first time. */
void bn_post(const uint8_t *of, size_t of_len, const uint8_t *bytes, size_t len);
/* The size of the next post, or 0 if there is none: the length of `of` as u32, `of`, the bytes. */
size_t bn_posted(void);
/* Copies that post and forgets it. */
void bn_read_post(uint8_t *out, size_t cap);

/* For tests: acts on a node the way the user would and returns whether that was possible. `what` is
 * a BN_EV_* or a BN_PROBE_*. A key goes to whatever has the focus: `a` holds the modifiers and
 * `text` its name. bn_probe_dump describes the views that exist, a line for each: its depth, id and
 * kind, its place in the window, and what is in it. It returns the length of the description,
 * whatever `cap` is. */
uint32_t bn_probe(uint32_t what, uint64_t id, double a, double b, const uint8_t *text, size_t len);
size_t bn_probe_dump(uint8_t *out, size_t cap);

#endif
