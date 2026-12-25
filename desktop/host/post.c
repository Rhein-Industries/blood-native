/* Posts: words for the app from code outside the window, see native/post.blood. And turns of the app
 * inside the loops of the system. Every platform uses this file; it needs only bn_wake and bn_next from
 * the window's host. */
#include "native_host.h"
#include <stdatomic.h>
#include <stdlib.h>

typedef struct Post {
    struct Post *next;
    size_t len;
    uint8_t bytes[];
} Post;

static _Atomic(Post *) fresh; /* the newest first, from any thread */
static Post *waiting;         /* the oldest first, for the main thread */

void bn_post(const uint8_t *of, size_t of_len, const uint8_t *bytes, size_t len) {
    uint32_t n = (uint32_t)of_len;
    Post *p = malloc(sizeof(Post) + sizeof n + of_len + len);
    if (!p) return;
    p->len = sizeof n + of_len + len;
    memcpy(p->bytes, &n, sizeof n);
    if (of_len) memcpy(p->bytes + sizeof n, of, of_len);
    if (len) memcpy(p->bytes + sizeof n + of_len, bytes, len);
    p->next = atomic_load(&fresh);
    while (!atomic_compare_exchange_weak(&fresh, &p->next, p)) {}
    bn_wake();
}

size_t bn_posted(void) {
    if (!waiting) {
        Post *p = atomic_exchange(&fresh, NULL);
        while (p) {
            Post *next = p->next;
            p->next = waiting;
            waiting = p;
            p = next;
        }
    }
    return waiting ? waiting->len : 0;
}

void bn_read_post(uint8_t *out, size_t cap) {
    Post *p = waiting;
    if (!p) return;
    waiting = p->next;
    memcpy(out, p->bytes, cap < p->len ? cap : p->len);
    free(p);
}

static uint32_t hidden;

void bn_start_hidden(void) { hidden = 1; }
uint32_t bn_starts_hidden(void) { return hidden; }

static char *app_id;

void bn_name_app(const uint8_t *id, size_t len) {
    char *next = malloc(len + 1);
    if (!next) return;
    if (len) memcpy(next, id, len);
    next[len] = 0;
    free(app_id);
    app_id = next;
}
const char *bn_app_id(void) { return app_id && *app_id ? app_id : NULL; }

/* ---- turns ---- */

static uint32_t (*turn_of_app)(void *); /* set while bn_wait waits */
static void *turned_app;
static uint32_t turning, ending;

size_t bn_wait(double ms, uint32_t (*turn)(void *app), void *app) {
    turn_of_app = turn;
    turned_app = app;
    ending = 0;
    size_t n = bn_next(ms);
    turn_of_app = NULL;
    return n;
}

void bn_turn(void) {
    if (!turn_of_app || turning) return;
    turning = 1;
    /* An app that wants to end needs bn_wait to return. */
    if (turn_of_app(turned_app)) {
        turn_of_app = NULL;
        ending = 1;
        bn_wake();
    }
    turning = 0;
}

uint32_t bn_turning(void) { return turning; }
uint32_t bn_ending(void) { return ending; }
