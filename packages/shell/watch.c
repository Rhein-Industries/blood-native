/* Tells the app's main loop that a program wrote something or ended, so that the loop never waits for
 * a program and never asks one that has nothing to say.
 *
 * One thread waits for all descriptors at once. A descriptor is told once and then left alone until
 * bn_watch names it again, after the app read what was there: a program that writes without end cannot
 * wake a busy app over and over. Another small thread waits for the end of each program, because its
 * terminal can stay open longer than it: a job that it left in the background holds it, too. */
#ifdef _WIN32
#include <errno.h>
#include <stdint.h>

/* Not for Windows yet: its pipes to a program are nothing that a thread can wait for like this. */
int32_t bn_watch(int32_t fd, uint32_t writes) { (void)fd, (void)writes; return ENOSYS; }
void bn_watch_forget(int32_t fd) { (void)fd; }
int32_t bn_watch_end(int32_t pid) { (void)pid; return ENOSYS; }
uint32_t bn_watch_wait(double ms) { (void)ms; return 0; }

#else
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#if defined(__APPLE__) && !defined(_DARWIN_C_SOURCE)
#define _DARWIN_C_SOURCE
#endif
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

/* Leaves the app word that something happened, which wakes its loop. The platform host has its own, see
 * desktop/host/native_host.h, and that one is linked in place of this. An app without a host waits with
 * bn_watch_wait. */
void bn_post(const uint8_t *of, size_t of_len, const uint8_t *bytes, size_t len) __attribute__((weak));
void bn_post(const uint8_t *of, size_t of_len, const uint8_t *bytes, size_t len) { (void)of, (void)of_len, (void)bytes, (void)len; }

typedef struct { int fd; short events; /* 0 while it is left alone */ } Watched;

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t told = PTHREAD_COND_INITIALIZER;
static Watched *all;
static size_t count, room;
static int bell[2] = {-1, -1}; /* a byte in it makes the thread look at `all` again */
static int running, news;

static void tell(void) {
    pthread_mutex_lock(&lock);
    news = 1;
    pthread_cond_broadcast(&told);
    pthread_mutex_unlock(&lock);
    bn_post((const uint8_t *)"shell", 5, NULL, 0); /* `POST` in shell.blood */
}

static void ring(void) {
    ssize_t n;
    do n = write(bell[1], "", 1); while (n < 0 && errno == EINTR);
    /* A full pipe rings as well. */
}

static void *wait_for_output(void *unused) {
    (void)unused;
    struct pollfd *set = NULL;
    size_t had = 0;
    for (;;) {
        pthread_mutex_lock(&lock);
        if (had < count + 1) {
            struct pollfd *more = realloc(set, (count + 16) * sizeof *set);
            if (more) { set = more; had = count + 16; }
        }
        size_t n = 0;
        if (had) set[n++] = (struct pollfd){bell[0], POLLIN, 0};
        for (size_t i = 0; i < count && n < had; i++) if (all[i].events) set[n++] = (struct pollfd){all[i].fd, all[i].events, 0};
        pthread_mutex_unlock(&lock);
        /* Without memory for the set, try again in a while. */
        if (poll(set, (nfds_t)n, n ? -1 : 100) <= 0) continue;
        if (set[0].revents) { char some[64]; while (read(bell[0], some, sizeof some) > 0) {} }
        int any = 0;
        pthread_mutex_lock(&lock);
        for (size_t k = 1; k < n; k++) {
            if (!set[k].revents) continue;
            for (size_t i = 0; i < count; i++) if (all[i].fd == set[k].fd && all[i].events) { all[i].events = 0; any = 1; }
        }
        pthread_mutex_unlock(&lock);
        if (any) tell();
    }
    return NULL;
}

static void *wait_for_end(void *pid) {
    siginfo_t info;
    int r;
    /* It stays a zombie, for the app to ask how it ended. */
    do r = waitid(P_PID, (id_t)(intptr_t)pid, &info, WEXITED | WNOWAIT); while (r < 0 && errno == EINTR);
    tell();
    return NULL;
}

/* Starts a thread that signals to the app do not reach. Returns 0 or an errno. */
static int start(void *(*body)(void *), void *with) {
    pthread_attr_t how;
    pthread_t thread;
    sigset_t every, before;
    int err = pthread_attr_init(&how);
    if (err) return err;
    pthread_attr_setdetachstate(&how, PTHREAD_CREATE_DETACHED);
    pthread_attr_setstacksize(&how, PTHREAD_STACK_MIN > 65536 ? (size_t)PTHREAD_STACK_MIN : 65536);
    sigfillset(&every);
    pthread_sigmask(SIG_SETMASK, &every, &before);
    err = pthread_create(&thread, &how, body, with);
    pthread_sigmask(SIG_SETMASK, &before, NULL);
    pthread_attr_destroy(&how);
    return err;
}

static int open_bell(void) {
    if (bell[0] < 0 && pipe(bell) < 0) { int err = errno; bell[0] = bell[1] = -1; return err; }
    for (int i = 0; i < 2; i++) {
        fcntl(bell[i], F_SETFD, FD_CLOEXEC);
        fcntl(bell[i], F_SETFL, O_NONBLOCK);
    }
    return 0;
}

/* Tells once when `fd` has something to read, or with `writes` also when it takes something to write.
 * Returns 0 or an errno. */
int32_t bn_watch(int32_t fd, uint32_t writes) {
    int err = 0;
    pthread_mutex_lock(&lock);
    if (!running) {
        err = open_bell();
        if (!err) err = start(wait_for_output, NULL);
        running = !err;
    }
    size_t i = 0;
    while (i < count && all[i].fd != fd) i++;
    if (!err && i == count) {
        if (count == room) {
            Watched *more = realloc(all, (room + 8) * sizeof *all);
            if (more) { all = more; room += 8; } else err = ENOMEM;
        }
        if (!err) all[count++] = (Watched){fd, 0};
    }
    short events = (short)(POLLIN | (writes ? POLLOUT : 0));
    int changes = !err && all[i].events != events;
    if (changes) all[i].events = events;
    pthread_mutex_unlock(&lock);
    if (changes) ring();
    return err;
}

/* Forgets `fd`. Call it before closing it. */
void bn_watch_forget(int32_t fd) {
    pthread_mutex_lock(&lock);
    for (size_t i = 0; i < count; i++) if (all[i].fd == fd) { all[i] = all[--count]; break; }
    pthread_mutex_unlock(&lock);
}

/* Tells once when the child `pid` has ended. Returns 0 or an errno. */
int32_t bn_watch_end(int32_t pid) { return start(wait_for_end, (void *)(intptr_t)pid); }

/* For an app without a window: waits up to `ms` milliseconds until something was told since the last
 * call, and returns whether it was. */
uint32_t bn_watch_wait(double ms) {
    struct timespec until;
    clock_gettime(CLOCK_REALTIME, &until);
    if (ms > 0) {
        long long ns = until.tv_nsec + (long long)((ms < 1e9 ? ms : 1e9) * 1e6);
        until.tv_sec += (time_t)(ns / 1000000000);
        until.tv_nsec = (long)(ns % 1000000000);
    }
    pthread_mutex_lock(&lock);
    while (!news && ms > 0) if (pthread_cond_timedwait(&told, &lock, &until) != 0) break;
    uint32_t was = (uint32_t)news;
    news = 0;
    pthread_mutex_unlock(&lock);
    return was;
}
#endif
