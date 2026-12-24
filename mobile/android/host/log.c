// Ported from nsh crates/nsh-platform-android/src/logger.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
// Android throws away what a program prints. Here it goes into the log of the device instead, under
// the tag "blood": the standard output as information, the standard error, where Blood also says why
// it stopped, as a warning.
#define _GNU_SOURCE
#include "log.h"
#if !defined(_WIN32)
#include <errno.h>
#include <poll.h>
#include <string.h>
#include <unistd.h>

#define TAG "blood"

static void put(BnLines *l, size_t n, BnLogWrite write) {
    char kept = l->line[n];
    l->line[n] = 0;
    if (n) write(l->priority, TAG, l->line);
    l->line[n] = kept;
}

void bn_log_add(BnLines *l, const char *bytes, size_t n, BnLogWrite write) {
    if (!n) {
        put(l, l->used, write);
        l->used = 0;
    }
    for (size_t i = 0; i < n; i++) {
        if (bytes[i] == '\n') {
            size_t end = l->used && l->line[l->used - 1] == '\r' ? l->used - 1 : l->used;
            put(l, end, write);
            l->used = 0;
            continue;
        }
        // A zero would end the line for the log.
        l->line[l->used++] = bytes[i] ? bytes[i] : ' ';
        if (l->used < sizeof l->line - 1) continue;
        size_t cut = l->used;
        // Not inside of a letter: those go on with bytes that start with 10.
        while (cut > l->used - 4 && (l->line[cut - 1] & 0xc0) == 0x80) cut--;
        if (cut > 1 && (l->line[cut - 1] & 0x80)) cut--;
        put(l, cut, write);
        memmove(l->line, l->line + cut, l->used - cut);
        l->used -= cut;
    }
}

void bn_log_pump(int out, int err, BnLogWrite write) {
    static BnLines lines[2];
    lines[0] = (BnLines){.priority = BN_LOG_INFO};
    lines[1] = (BnLines){.priority = BN_LOG_WARN};
    struct pollfd from[2] = {{.fd = out, .events = POLLIN}, {.fd = err, .events = POLLIN}};
    while (from[0].fd >= 0 || from[1].fd >= 0) {
        if (poll(from, 2, -1) < 0 && errno != EINTR) break;
        for (int i = 0; i < 2; i++) {
            if (from[i].fd < 0 || !from[i].revents) continue;
            char part[1024];
            ssize_t n = read(from[i].fd, part, sizeof part);
            if (n < 0 && (errno == EINTR || errno == EAGAIN)) continue;
            bn_log_add(&lines[i], part, n > 0 ? (size_t)n : 0, write);
            // poll passes over what is negative.
            if (n <= 0) from[i].fd = -1;
        }
    }
}

#if defined(__ANDROID__)
#include <dlfcn.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>

static int (*device_log)(int, const char *, const char *);
static int ends[2];

static void write_device(int priority, const char *tag, const char *line) { device_log(priority, tag, line); }

static void *run(void *data) {
    (void)data;
    pthread_setname_np(pthread_self(), "blood log");
    bn_log_pump(ends[0], ends[1], write_device);
    return NULL;
}

void bn_log_open(void) {
    static int open;
    // Every app has it loaded. Asking for it here spares each app a line about it in its package.
    void *lib = open ? NULL : dlopen("liblog.so", RTLD_NOW);
    if (!lib) return;
    device_log = (int (*)(int, const char *, const char *))dlsym(lib, "__android_log_write");
    int out[2], err[2];
    if (!device_log || pipe2(out, O_CLOEXEC)) return;
    if (pipe2(err, O_CLOEXEC)) { close(out[0]); close(out[1]); return; }
    ends[0] = out[0];
    ends[1] = err[0];
    pthread_t thread;
    pthread_attr_t alone;
    pthread_attr_init(&alone);
    pthread_attr_setdetachstate(&alone, PTHREAD_CREATE_DETACHED);
    int bad = pthread_create(&thread, &alone, run, NULL);
    pthread_attr_destroy(&alone);
    // Only once somebody reads, as a pipe that is full would hold up whoever prints.
    if (!bad) {
        dup2(out[1], STDOUT_FILENO);
        dup2(err[1], STDERR_FILENO);
        setvbuf(stdout, NULL, _IOLBF, 0);
        open = 1;
    }
    close(out[1]);
    close(err[1]);
    if (bad) { close(out[0]); close(err[0]); }
}
#else
void bn_log_open(void) {}
#endif

#else
void bn_log_open(void) {}
#endif
