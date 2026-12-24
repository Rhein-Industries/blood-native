/* What the operating system does for a program that lets tools in: a folder nobody else can look into,
 * and a copy of what the program writes to its output and error streams. */
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* The file stops growing here. The streams themselves go on. */
#define LOG_LIMIT (16u << 20)

/* Makes the folder `path` unless it is there. Returns whether it is a folder of this user, not a link,
 * that nobody else can enter. */
uint32_t bn_private_folder(const uint8_t *path, size_t len) {
    char name[4096];
    struct stat is;
    if (len == 0 || len >= sizeof name) return 0;
    memcpy(name, path, len);
    name[len] = 0;
    if (mkdir(name, 0700) != 0 && errno != EEXIST) return 0;
    return lstat(name, &is) == 0 && S_ISDIR(is.st_mode) && is.st_uid == geteuid() && (is.st_mode & 077) == 0;
}

/* Lets nobody but its owner read or write the file `path`. */
void bn_owner_only(const uint8_t *path, size_t len) {
    char name[4096];
    if (len == 0 || len >= sizeof name) return;
    memcpy(name, path, len);
    name[len] = 0;
    (void)!chmod(name, 0600);
}

static void write_all(int fd, const char *bytes, size_t len) {
    while (len > 0) {
        ssize_t n = write(fd, bytes, len);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return;
        bytes += n;
        len -= (size_t)n;
    }
}

/* Runs in a process of its own until the program and all it started have closed both streams. Only
 * calls what is allowed after fork() in a program with threads. */
static void copy(const int in[2], const int out[2], int file) {
    signal(SIGINT, SIG_IGN); /* Ctrl+C reaches both processes, and the program may still have a word to say */
    signal(SIGHUP, SIG_IGN);
    signal(SIGPIPE, SIG_IGN);
    for (int fd = 0; fd < 1024; fd++) {
        if (fd != in[0] && fd != in[1] && fd != out[0] && fd != out[1] && fd != file) close(fd);
    }
    struct pollfd from[2] = {{.fd = in[0], .events = POLLIN}, {.fd = in[1], .events = POLLIN}};
    static char bytes[16384];
    size_t room = LOG_LIMIT;
    while (from[0].fd >= 0 || from[1].fd >= 0) {
        if (poll(from, 2, -1) < 0) {
            if (errno == EINTR) continue;
            break;
        }
        for (int i = 0; i < 2; i++) {
            if (from[i].fd < 0 || !from[i].revents) continue;
            ssize_t n = read(from[i].fd, bytes, sizeof bytes);
            if (n < 0 && errno == EINTR) continue;
            if (n <= 0) { from[i].fd = -1; continue; }
            write_all(out[i], bytes, (size_t)n);
            size_t kept = (size_t)n < room ? (size_t)n : room;
            write_all(file, bytes, kept);
            room -= kept;
        }
    }
    _exit(0);
}

/* From now on what the program writes to its two streams goes into the new file `path` as well, which
 * only this user can read. A second process copies, so that the last words before a crash are not
 * lost. Returns 0 if that cannot be, and then nothing has changed. */
uint32_t bn_copy_output(const uint8_t *path, size_t len) {
    char name[4096];
    if (len >= sizeof name) return 0;
    memcpy(name, path, len);
    name[len] = 0;
    int file = open(name, O_WRONLY | O_CREAT | O_EXCL | O_APPEND | O_CLOEXEC, 0600);
    if (file < 0) return 0;
    int pipes[2][2] = {{-1, -1}, {-1, -1}}, was[2] = {-1, -1};
    int ok = pipe(pipes[0]) == 0 && pipe(pipes[1]) == 0 && (was[0] = dup(1)) >= 0 && (was[1] = dup(2)) >= 0;
    if (ok) {
        fflush(stdout);
        pid_t child = fork();
        if (child == 0) copy((int[]){pipes[0][0], pipes[1][0]}, was, file);
        ok = child > 0 && dup2(pipes[0][1], 1) >= 0 && dup2(pipes[1][1], 2) >= 0;
        if (ok) setvbuf(stdout, NULL, _IOLBF, 0);
    }
    for (int i = 0; i < 2; i++) {
        if (pipes[i][0] >= 0) close(pipes[i][0]);
        if (pipes[i][1] >= 0) close(pipes[i][1]);
        if (was[i] >= 0) close(was[i]);
    }
    close(file);
    if (!ok) unlink(name);
    return (uint32_t)ok;
}
