/* Stands in for the host on Linux: passes every call on to host.exe, which runs under Wine, so that a
 * program built with Blood here uses the real host for Windows. BN_HOST_EXE is the command that
 * starts it. With BN_RECORD set, every change also goes into that file, for replay.c. */
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "link.h"
#include "native_host.h"

static int to = -1, from = -1;
static FILE *record;
static uint8_t *event;
static size_t event_len;

static void fail(const char *what) {
    perror(what);
    exit(3);
}
static void put(const void *p, size_t n) {
    for (const char *c = p; n;) {
        ssize_t k = write(to, c, n);
        if (k <= 0) fail("host.exe has gone");
        c += k;
        n -= (size_t)k;
    }
}
static void get(void *p, size_t n) {
    for (char *c = p; n;) {
        ssize_t k = read(from, c, n);
        if (k <= 0) fail("host.exe has gone");
        c += k;
        n -= (size_t)k;
    }
}

static void start(void) {
    int out[2], in[2];
    const char *command = getenv("BN_HOST_EXE");
    if (to >= 0) return;
    if (!command) { fprintf(stderr, "BN_HOST_EXE is not set\n"); exit(3); }
    if (pipe(out) || pipe(in)) fail("pipe");
    pid_t child = fork();
    if (child < 0) fail("fork");
    if (!child) {
        dup2(out[0], 0);
        dup2(in[1], 1);
        for (int i = 0; i < 2; i++) { close(out[i]); close(in[i]); }
        execl("/bin/sh", "sh", "-c", command, (char *)NULL);
        _exit(127);
    }
    close(out[0]);
    close(in[1]);
    to = out[1];
    from = in[0];
    signal(SIGPIPE, SIG_IGN);
    const char *path = getenv("BN_RECORD");
    if (path) record = fopen(path, "wb");
}

/* One write for the call and its bytes: a wake may come from another thread at any time. */
static uint32_t ask(Call c, const void *bytes) {
    uint32_t len;
    start();
    char *all = malloc(sizeof c + c.len);
    if (!all) fail("malloc");
    memcpy(all, &c, sizeof c);
    if (c.len) memcpy(all + sizeof c, bytes, c.len);
    put(all, sizeof c + c.len);
    free(all);
    get(&len, sizeof len);
    return len;
}
static uint32_t number(void) { uint32_t n; get(&n, sizeof n); return n; }

uint32_t bn_open(const uint8_t *title, size_t len, double width, double height) {
    Call c = {.what = CALL_OPEN, .len = (uint32_t)len, .a = width, .b = height};
    ask(c, title);
    return number();
}
void bn_close(void) { Call c = {.what = CALL_CLOSE}; ask(c, NULL); }

uint32_t bn_apply(const uint8_t *bytes, size_t len) {
    Call c = {.what = CALL_APPLY, .len = (uint32_t)len};
    if (record) {
        uint32_t n = (uint32_t)len;
        fwrite(&n, sizeof n, 1, record);
        fwrite(bytes, 1, len, record);
        fflush(record);
    }
    ask(c, bytes);
    return number();
}

void bn_measure(uint32_t kind, const uint8_t *bytes, size_t len, double w, double h, double room_w, double *out, size_t cap) {
    Call c = {.what = CALL_MEASURE, .len = (uint32_t)len, .kind = kind, .a = w, .b = h, .c = room_w};
    double got[3];
    ask(c, bytes);
    get(got, sizeof got);
    memcpy(out, got, (cap < 3 ? cap : 3) * sizeof *out);
}

size_t bn_next(double ms) {
    Call c = {.what = CALL_NEXT, .a = ms};
    event_len = ask(c, NULL);
    event = realloc(event, event_len + 1);
    get(event, event_len);
    return event_len;
}
void bn_read(uint8_t *out, size_t cap) { memcpy(out, event, cap < event_len ? cap : event_len); }

void bn_want_frame(void) { Call c = {.what = CALL_FRAME}; ask(c, NULL); }
double bn_now(void) { Call c = {.what = CALL_NOW}; double t; ask(c, NULL); get(&t, sizeof t); return t; }
void bn_wake(void) { Call c = {.what = CALL_WAKE}; if (to >= 0) put(&c, sizeof c); }

uint32_t bn_probe(uint32_t what, uint64_t id, double a, double b, const uint8_t *text, size_t len) {
    Call c = {.what = CALL_PROBE, .len = (uint32_t)len, .kind = what, .id = id, .a = a, .b = b};
    ask(c, text);
    return number();
}
size_t bn_probe_dump(uint8_t *out, size_t cap) {
    Call c = {.what = CALL_DUMP};
    uint32_t len = ask(c, NULL);
    uint8_t *all = malloc((size_t)len + 1);
    if (!all) fail("malloc");
    get(all, len);
    memcpy(out, all, cap < len ? cap : len);
    free(all);
    return len;
}
