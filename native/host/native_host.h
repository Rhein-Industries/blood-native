/* The interface between `native` and a platform host. `native/host.blood` declares the same
 * functions. A host creates and updates the platform's own widgets and queues what the user does;
 * it holds no app state. Every call happens on the main thread.
 *
 * `id` is never 0. An id the host does not know is ignored. Text is UTF-8 and not NUL-terminated.
 * Changes made through these functions must not come back as events. */
#ifndef BLOOD_NATIVE_HOST_H
#define BLOOD_NATIVE_HOST_H

#include <stddef.h>
#include <stdint.h>

enum { BN_COLUMN, BN_ROW, BN_LABEL, BN_BUTTON, BN_CHECKBOX, BN_FIELD, BN_SLIDER };
enum { BN_EV_NONE, BN_EV_PRESS, BN_EV_TOGGLE, BN_EV_TEXT, BN_EV_NUMBER, BN_EV_CLOSE };

/* Opens the window. Returns 0 if there is no display. */
uint32_t bn_open(const uint8_t *title, size_t title_len, uint32_t width, uint32_t height);
void bn_close(void);

/* `after` is the sibling to follow, or 0 to come first. `parent` 0 is the window itself. */
void bn_create(uint64_t id, uint32_t kind, uint64_t parent, uint64_t after);
void bn_remove(uint64_t id);
void bn_move(uint64_t id, uint64_t after);

void bn_set_text(uint64_t id, const uint8_t *text, size_t len);
void bn_set_hint(uint64_t id, const uint8_t *text, size_t len);
void bn_set_range(uint64_t id, double lo, double hi);
void bn_set_value(uint64_t id, double value);
void bn_set_enabled(uint64_t id, uint32_t on);
void bn_set_box(uint64_t id, uint32_t gap, uint32_t pad, uint32_t grow);

/* Takes the next event and returns its BN_EV_* kind. With `block`, sleeps until there is one;
 * otherwise handles what is pending and returns BN_EV_NONE if nothing came of it. The other
 * functions describe the event last taken. */
uint32_t bn_next(uint32_t block);
uint64_t bn_event_id(void);
double bn_event_number(void);
size_t bn_event_text_len(void);
void bn_event_text(uint8_t *out, size_t cap);

/* For tests: acts on a widget the way the user would, and describes the widgets that exist.
 * bn_probe_dump returns the length of the description, whatever `cap` is. */
void bn_probe_press(uint64_t id);
void bn_probe_type(uint64_t id, const uint8_t *text, size_t len);
void bn_probe_slide(uint64_t id, double value);
size_t bn_probe_dump(uint8_t *out, size_t cap);

#endif
