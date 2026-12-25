// What both hosts keep of a call: what it is to do, what goes out, and the events that wait. The host
// that includes this defines LOCK() and UNLOCK() around one lock for all calls, which every function
// here expects to be held, unless it says otherwise.
#ifndef BN_NET_CALLS_H
#define BN_NET_CALLS_H

#include "net_host.h"

#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// How much of an answer waits at most, before the host stops reading from the network. A piece may
// go over it.
#define MOST_WAITING ((size_t)1 << 20)
// How large a piece is at most.
#define PIECE ((size_t)64 << 10)

enum { A_REQUEST = 0, A_CONNECTION = 1, A_WEBSOCKET = 2 };

struct event { struct event *next; size_t size; uint8_t bytes[]; };

// A part of a body. It is in memory, or in a file.
struct part { struct part *next; bool is_file; uint64_t size; FILE *file; uint8_t bytes[]; };

// What was written and did not go out yet.
struct piece { struct piece *next; size_t size, sent; uint32_t kind; uint8_t bytes[]; };

struct line { struct line *next; char text[]; };

struct call {
    struct call *next;
    uint64_t id;
    int kind;
    char *method, *url, *proxy;
    struct line *headers, **headers_end;
    long connect_ms;
    uint64_t most;           // how large a message may be, 0: any
    bool open_ended, no_cookies, no_unpack;

    struct part *parts, **parts_end;
    uint64_t body_size;
    // Where the reading of the body is.
    struct part *part;
    uint64_t part_at, sent;

    struct piece *out, **out_end;
    size_t out_waiting;
    bool finished;           // nothing more is written
    uint32_t finish_code;
    char *finish_reason;
    size_t finish_size;

    struct event *first, *last;
    size_t waiting;          // bytes of the answer among the events
    bool over;               // it said its last event
    bool ended;              // nobody asks for it any more
    bool kicked;             // something changed that its thread has to look at
    int signal[2];
    struct host_part *host;  // what else the host needs
};

static struct call *calls;
static uint64_t numbers;

static void signal_on(struct call *c);
static void signal_off(struct call *c);

static void *need(void *p) {
    if (!p) abort();
    return p;
}

static char *text_of(const uint8_t *bytes, size_t size) {
    char *s = need(malloc(size + 1));
    memcpy(s, bytes, size);
    s[size] = 0;
    return s;
}

static struct call *call_of(uint64_t id) {
    for (struct call *c = calls; c; c = c->next) if (c->id == id && !c->ended) return c;
    return NULL;
}

static bool is_data(uint8_t kind) { return kind == BN_NET_DATA || kind == BN_NET_TEXT || kind == BN_NET_BINARY; }

// Adds an event made of its kind, `a` and `b`. After the last one nothing is added.
static void say2(struct call *c, uint8_t kind, const void *a, size_t a_size, const void *b, size_t b_size) {
    if (c->over || c->ended) return;
    struct event *e = need(malloc(sizeof *e + 1 + a_size + b_size));
    e->next = NULL;
    e->size = 1 + a_size + b_size;
    e->bytes[0] = kind;
    if (a_size) memcpy(e->bytes + 1, a, a_size);
    if (b_size) memcpy(e->bytes + 1 + a_size, b, b_size);
    if (is_data(kind)) c->waiting += e->size;
    if (c->last) c->last->next = e; else c->first = e;
    c->last = e;
    if (kind == BN_NET_END || kind == BN_NET_FAILED || kind == BN_NET_CLOSED) c->over = true;
    if (c->first == e) signal_on(c);
}

static void say(struct call *c, uint8_t kind, const void *bytes, size_t size) { say2(c, kind, bytes, size, NULL, 0); }

static void fail(struct call *c, uint8_t why, const char *words) { say2(c, BN_NET_FAILED, &why, 1, words, strlen(words)); }

// Tells how much of the body went out. If the last event says so as well, it is brought up to date.
static void say_sent(struct call *c) {
    uint8_t n[16];
    uint64_t of = c->open_ended || c->kind != A_REQUEST ? UINT64_MAX : c->body_size;
    for (int i = 0; i < 8; i++) n[i] = (uint8_t)(c->sent >> (8 * i)), n[8 + i] = (uint8_t)(of >> (8 * i));
    if (c->last && c->last->bytes[0] == BN_NET_SENT && !c->over) memcpy(c->last->bytes + 1, n, 16);
    else say(c, BN_NET_SENT, n, 16);
}

// Reads what a call is to do. Files are opened here, so that one that is missing says so at once.
static struct call *new_call(const uint8_t *spec, size_t size) {
    struct call *c = need(calloc(1, sizeof *c));
    c->id = ++numbers;
    c->headers_end = &c->headers;
    c->parts_end = &c->parts;
    c->out_end = &c->out;
    c->connect_ms = 30000;
    c->signal[0] = c->signal[1] = -1;
    char words[512] = "";
    for (size_t at = 0; at + 5 <= size;) {
        uint8_t what = spec[at];
        size_t n = spec[at + 1] | (size_t)spec[at + 2] << 8 | (size_t)spec[at + 3] << 16 | (size_t)spec[at + 4] << 24;
        const uint8_t *v = spec + at + 5;
        if (n > size - at - 5) break;
        at += 5 + n;
        if (what == BN_NET_KIND && n) c->kind = v[0];
        if (what == BN_NET_METHOD) { free(c->method); c->method = text_of(v, n); }
        if (what == BN_NET_URL) { free(c->url); c->url = text_of(v, n); }
        if (what == BN_NET_PROXY) { free(c->proxy); c->proxy = text_of(v, n); }
        if (what == BN_NET_OPEN) c->open_ended = true;
        if (what == BN_NET_COOKIES && n) c->no_cookies = !v[0];
        if (what == BN_NET_UNPACK && n) c->no_unpack = !v[0];
        if (what == BN_NET_CONNECT) { char *t = text_of(v, n); c->connect_ms = strtol(t, NULL, 10); free(t); }
        if (what == BN_NET_MOST) { char *t = text_of(v, n); c->most = strtoull(t, NULL, 10); free(t); }
        if (what == BN_NET_HEADER) {
            struct line *l = need(malloc(sizeof *l + n + 1));
            l->next = NULL;
            memcpy(l->text, v, n);
            l->text[n] = 0;
            *c->headers_end = l;
            c->headers_end = &l->next;
        }
        if ((what == BN_NET_BYTES && n) || what == BN_NET_FILE) {
            struct part *p = need(calloc(1, sizeof *p + n + 1));
            memcpy(p->bytes, v, n);
            p->size = n;
            if (what == BN_NET_FILE) {
                p->is_file = true;
                p->size = 0;
                int64_t end = -1;
                p->file = open_file((const char *)p->bytes);
                if (p->file && !seek_file(p->file, 0, SEEK_END)) end = tell_file(p->file);
                // The length has to be known before, and a folder or a pipe has none.
                if (p->file && (end < 0 || end == INT64_MAX || seek_file(p->file, 0, SEEK_SET))) {
                    snprintf(words, sizeof words, "%.400s: Not a file", (const char *)p->bytes);
                    fclose(p->file);
                    p->file = NULL;
                } else if (!p->file) {
                    snprintf(words, sizeof words, "%.400s: %s", (const char *)p->bytes, strerror(errno));
                } else {
                    p->size = (uint64_t)end;
                }
            }
            c->body_size += p->size;
            *c->parts_end = p;
            c->parts_end = &p->next;
        }
    }
    c->part = c->parts;
    if (!c->method) c->method = text_of((const uint8_t *)"GET", 3);
    if (!c->url) c->url = text_of((const uint8_t *)"", 0);
    if (words[0]) c->finish_reason = text_of((const uint8_t *)words, strlen(words));
    return c;
}

// Puts the call among the others. If one of its files could not be opened, it says so and is over.
static void add_call(struct call *c) {
    c->next = calls;
    calls = c;
    if (c->finish_reason) {
        fail(c, BN_NET_WHY_ASKED, c->finish_reason);
        free(c->finish_reason);
        c->finish_reason = NULL;
    }
}

// Goes to byte `to` of a body whose parts are all there.
static bool seek_body(struct call *c, uint64_t to) {
    c->sent = to;
    for (c->part = c->parts; c->part && to >= c->part->size; c->part = c->part->next) to -= c->part->size;
    c->part_at = to;
    // Of a file that comes later, `read_body` begins at the start.
    if (c->part && c->part->file) return !seek_file(c->part->file, (int64_t)to, SEEK_SET);
    return true;
}

// Takes the next bytes of the body. 0: there is no more, or not yet (then `*later` is set). -1: a file
// is shorter than it was.
static int64_t read_body(struct call *c, uint8_t *out, size_t room, bool *later) {
    *later = false;
    while (c->part) {
        struct part *p = c->part;
        uint64_t left = p->size - c->part_at;
        if (!left) {
            c->part = p->next;
            c->part_at = 0;
            if (c->part && c->part->file && seek_file(c->part->file, 0, SEEK_SET)) return -1;
            continue;
        }
        size_t n = left < room ? (size_t)left : room;
        if (p->file) {
            n = fread(out, 1, n, p->file);
            if (!n) return -1;
        } else {
            memcpy(out, p->bytes + c->part_at, n);
        }
        c->part_at += n;
        c->sent += n;
        return (int64_t)n;
    }
    if (!c->open_ended) return 0;
    struct piece *o = c->out;
    if (!o) {
        *later = !c->finished;
        return 0;
    }
    size_t n = o->size - o->sent < room ? o->size - o->sent : room;
    memcpy(out, o->bytes + o->sent, n);
    o->sent += n;
    c->sent += n;
    c->out_waiting -= n;
    if (o->sent == o->size) {
        if (!(c->out = o->next)) c->out_end = &c->out;
        free(o);
    }
    return (int64_t)n;
}

static void drop_piece(struct call *c) {
    struct piece *o = c->out;
    if (!(c->out = o->next)) c->out_end = &c->out;
    free(o);
}

// The call is not in the list any more.
static void free_call(struct call *c) {
    for (struct event *e = c->first, *n; e; e = n) { n = e->next; free(e); }
    for (struct part *p = c->parts, *n; p; p = n) { n = p->next; if (p->file) fclose(p->file); free(p); }
    for (struct piece *o = c->out, *n; o; o = n) { n = o->next; free(o); }
    for (struct line *l = c->headers, *n; l; l = n) { n = l->next; free(l); }
    free(c->method);
    free(c->url);
    free(c->proxy);
    free(c->finish_reason);
    free(c);
}

// ---- what is the same for the app's side; these take the lock ----

static void wake_host(void);

size_t bn_net_next(uint64_t id) {
    LOCK();
    struct call *c = call_of(id);
    size_t size = c && c->first ? c->first->size : 0;
    UNLOCK();
    return size;
}

void bn_net_read(uint64_t id, uint8_t *out, size_t size) {
    bool wake = false;
    LOCK();
    struct call *c = call_of(id);
    struct event *e = c ? c->first : NULL;
    if (e && size >= e->size) {
        memcpy(out, e->bytes, e->size);
        if (is_data(e->bytes[0])) {
            bool was_full = c->waiting >= MOST_WAITING;
            c->waiting -= e->size;
            if (was_full && c->waiting < MOST_WAITING) wake = c->kicked = true;
        }
        if (!(c->first = e->next)) {
            c->last = NULL;
            signal_off(c);
        }
    } else {
        e = NULL;
    }
    UNLOCK();
    free(e);
    if (wake) wake_host();
}

uint64_t bn_net_write(uint64_t id, const uint8_t *bytes, size_t size, uint32_t kind) {
    uint64_t waiting = UINT64_MAX;
    LOCK();
    struct call *c = call_of(id);
    bool wake = false;
    if (c && !c->finished && !c->over && (size || kind != BN_NET_DATA)) {
        struct piece *o = need(malloc(sizeof *o + size));
        o->next = NULL;
        o->size = size;
        o->sent = 0;
        o->kind = kind;
        if (size) memcpy(o->bytes, bytes, size);
        *c->out_end = o;
        c->out_end = &o->next;
        c->out_waiting += size;
        wake = c->kicked = true;
    }
    if (c && !c->over) waiting = c->out_waiting;
    UNLOCK();
    if (wake) wake_host();
    return waiting;
}

void bn_net_finish(uint64_t id, uint32_t code, const uint8_t *reason, size_t size) {
    LOCK();
    struct call *c = call_of(id);
    if (c && !c->finished) {
        c->finished = true;
        c->finish_code = code;
        c->finish_reason = text_of(reason, size);
        c->finish_size = size;
        c->kicked = true;
    }
    UNLOCK();
    if (c) wake_host();
}

#endif
