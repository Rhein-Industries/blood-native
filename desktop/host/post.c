/* Posts: words for the app from code outside the window, see native/post.blood. Every platform uses
 * this file; it needs only bn_wake from the window's host. */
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
