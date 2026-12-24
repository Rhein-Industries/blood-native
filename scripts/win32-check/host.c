/* The other end of bridge.c: the real host for Windows, driven through standard input and output. */
#include <stdlib.h>
#include <windows.h>
#include "link.h"
#include "native_host.h"

typedef struct Job { struct Job *next; Call call; uint8_t bytes[]; } Job;

static HANDLE in, out, some;
static CRITICAL_SECTION lock;
static Job *first, **last = &first;

static BOOL get(void *p, DWORD n) {
    for (char *c = p; n;) {
        DWORD k = 0;
        if (!ReadFile(in, c, n, &k, NULL) || !k) return FALSE;
        c += k;
        n -= k;
    }
    return TRUE;
}
static void put(const void *p, DWORD n) {
    for (const char *c = p; n;) {
        DWORD k = 0;
        if (!WriteFile(out, c, n, &k, NULL) || !k) ExitProcess(4);
        c += k;
        n -= k;
    }
}
static void answer(const void *p, uint32_t n) {
    put(&n, sizeof n);
    if (n) put(p, n);
}

/* Reads calls on a thread of its own, because a wake comes while the main thread waits. */
static DWORD WINAPI reader(void *arg) {
    Call c;
    (void)arg;
    while (get(&c, sizeof c)) {
        if (c.what == CALL_WAKE) { bn_wake(); continue; }
        Job *j = malloc(sizeof *j + c.len + 1);
        if (!j) ExitProcess(4);
        j->next = NULL;
        j->call = c;
        if (!get(j->bytes, c.len)) break;
        EnterCriticalSection(&lock);
        *last = j;
        last = &j->next;
        LeaveCriticalSection(&lock);
        SetEvent(some);
    }
    /* The other side has ended, whatever the main thread is doing. */
    ExitProcess(0);
}

static Job *next(void) {
    for (;;) {
        EnterCriticalSection(&lock);
        Job *j = first;
        if (j && !(first = j->next)) last = &first;
        LeaveCriticalSection(&lock);
        if (j) return j;
        WaitForSingleObject(some, INFINITE);
    }
}

int main(void) {
    in = GetStdHandle(STD_INPUT_HANDLE);
    out = GetStdHandle(STD_OUTPUT_HANDLE);
    some = CreateEventW(NULL, FALSE, FALSE, NULL);
    InitializeCriticalSection(&lock);
    CloseHandle(CreateThread(NULL, 0, reader, NULL, 0, NULL));
    for (;;) {
        Job *j = next();
        Call c = j->call;
        uint32_t n = 0;
        uint8_t none[1];
        switch (c.what) {
        case CALL_OPEN: n = bn_open(j->bytes, c.len, c.a, c.b); answer(&n, sizeof n); break;
        case CALL_CLOSE: bn_close(); answer(NULL, 0); break;
        case CALL_APPLY: n = bn_apply(j->bytes, c.len); answer(&n, sizeof n); break;
        case CALL_MEASURE: {
            double size[3] = {0, 0, 0};
            bn_measure(c.kind, j->bytes, c.len, c.a, c.b, c.c, size, 3);
            answer(size, sizeof size);
            break;
        }
        case CALL_NEXT: {
            size_t len = bn_next(c.a);
            uint8_t *e = malloc(len + 1);
            if (!e) return 4;
            if (len) bn_read(e, len);
            answer(e, (uint32_t)len);
            free(e);
            break;
        }
        case CALL_FRAME: bn_want_frame(); answer(NULL, 0); break;
        case CALL_NOW: { double t = bn_now(); answer(&t, sizeof t); break; }
        case CALL_PROBE: n = bn_probe(c.kind, c.id, c.a, c.b, j->bytes, c.len); answer(&n, sizeof n); break;
        case CALL_DUMP: {
            size_t len = bn_probe_dump(none, 0);
            uint8_t *s = malloc(len + 1);
            if (!s) return 4;
            bn_probe_dump(s, len);
            answer(s, (uint32_t)len);
            free(s);
            break;
        }
        default: return 5;
        }
        free(j);
    }
}
