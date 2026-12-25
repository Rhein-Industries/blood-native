// Ported from nsh crates/nsh-platform-apple/src/unified_log.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
/* Where the lines of the app's log go besides its file, and the way of standard error into that file. Every
 * platform but the web uses this file, see app/log.blood.
 *
 * A line goes to the unified log of Apple's systems, to a debugger on Windows (OutputDebugString), and to standard
 * error if anybody can see that. On Android standard output and standard error go to logcat, see
 * mobile/android/host/log.c.
 *
 * Whatever else prints on standard error, the reason of a trap for one, shall be in the file too, as an app that was
 * started from a desktop shows it to nobody. If nobody sees standard error it just becomes the file. If somebody
 * does, a small process of its own takes it, passes it on and adds it to the file: it outlives a program that stops
 * in the middle, whose last words matter most. */
#if !defined(__wasm__)
#define _GNU_SOURCE
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* As std.log.Level.severity has them. */
enum { DEBUG_LINE = 5, INFO_LINE = 9, WARN_LINE = 13, ERROR_LINE = 17 };

static const char *level_name(uint32_t level) {
    return level >= ERROR_LINE ? "ERROR" : level >= WARN_LINE ? "WARN" : level >= INFO_LINE ? "INFO" : level >= DEBUG_LINE ? "DEBUG" : "TRACE";
}

/* "WARN net: text" with a line break and a zero at its end, and its length without the zero. */
static char *composed(uint32_t level, const uint8_t *target, size_t target_len, const uint8_t *text, size_t len, size_t *out_len) {
    const char *name = level_name(level);
    char *out = malloc(strlen(name) + target_len + len + 5);
    if (!out) return NULL;
    size_t n = (size_t)sprintf(out, "%s ", name);
    memcpy(out + n, target, target_len);
    n += target_len;
    memcpy(out + n, ": ", 2);
    n += 2;
    if (len) memcpy(out + n, text, len);
    n += len;
    out[n++] = '\n';
    out[n] = 0;
    *out_len = n;
    return out;
}

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <fcntl.h>
#include <io.h>

static HANDLE led; /* standard error, once it goes to the file */

static BOOL shows(HANDLE h) { return h && h != INVALID_HANDLE_VALUE && GetFileType(h) != FILE_TYPE_UNKNOWN; }

static WCHAR *wide(const char *text, size_t len) {
    int n = MultiByteToWideChar(CP_UTF8, 0, text, (int)len, NULL, 0);
    WCHAR *out = calloc((size_t)n + 1, sizeof *out);
    if (out && n) MultiByteToWideChar(CP_UTF8, 0, text, (int)len, out, n);
    return out;
}

void bn_log_write(uint32_t level, const uint8_t *target, size_t target_len, const uint8_t *text, size_t len) {
    size_t n;
    char *line = composed(level, target, target_len, text, len, &n);
    if (!line) return;
    WCHAR *w = wide(line, n);
    if (w) OutputDebugStringW(w);
    free(w);
    HANDLE h = GetStdHandle(STD_ERROR_HANDLE);
    DWORD done;
    if (!led && shows(h)) WriteFile(h, line, (DWORD)n, &done, NULL);
    free(line);
}

uint32_t bn_log_lead_errors(const uint8_t *path, size_t len) {
    /* Somebody sees it, and there is no process here that could stay behind and copy it. */
    if (!led && shows(GetStdHandle(STD_ERROR_HANDLE))) return 0;
    WCHAR *name = wide((const char *)path, len);
    if (!name) return 0;
    /* Others may still rename and read the file. */
    HANDLE h = CreateFileW(name, FILE_APPEND_DATA | SYNCHRONIZE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    free(name);
    if (h == INVALID_HANDLE_VALUE) return led != NULL;
    HANDLE old = led;
    SetStdHandle(STD_ERROR_HANDLE, h);
    led = h;
    /* The C library has a number of its own for it, which other libraries print to. */
    HANDLE twin;
    if (DuplicateHandle(GetCurrentProcess(), h, GetCurrentProcess(), &twin, 0, FALSE, DUPLICATE_SAME_ACCESS)) {
        /* A program without a console has no such file at all before. */
        if (_fileno(stderr) < 0 && freopen("NUL", "w", stderr)) setvbuf(stderr, NULL, _IONBF, 0);
        int fd = _open_osfhandle((intptr_t)twin, _O_APPEND | _O_BINARY), its = _fileno(stderr);
        if (fd < 0) CloseHandle(twin);
        else if (its >= 0 && fd != its) { _dup2(fd, its); _close(fd); }
        /* _dup2 sets the standard handle to its own copy, which is as good but closes with it. */
        SetStdHandle(STD_ERROR_HANDLE, h);
    }
    if (old) CloseHandle(old);
    return 1;
}

void bn_log_leave_errors(void) {
    if (!led) return;
    SetStdHandle(STD_ERROR_HANDLE, NULL);
    CloseHandle(led);
    led = NULL;
}

#else /* POSIX */
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

/* What became of standard error. A phone keeps the log itself, and a program there cannot start another. */
static enum { AS_IT_WAS, INTO_FILE, COPIED } way;
static int seen = STDERR_FILENO; /* the one that somebody sees */

static void put_all(int fd, const char *bytes, size_t n) {
    while (n) {
        ssize_t done = write(fd, bytes, n);
        if (done < 0 && errno == EINTR) continue;
        if (done <= 0) return;
        bytes += done;
        n -= (size_t)done;
    }
}

/* Whether `fd` is open and not the device that throws everything away, as it is for an app that was opened in the
 * Finder. */
static int goes_somewhere(int fd) {
    struct stat a, null;
    if (fstat(fd, &a)) return 0;
    if (stat("/dev/null", &null)) return 1;
    return !(S_ISCHR(a.st_mode) && S_ISCHR(null.st_mode) && a.st_rdev == null.st_rdev);
}

#if defined(__APPLE__)
#include <CoreFoundation/CoreFoundation.h>
#include <TargetConditionals.h>
#include <os/log.h>

/* The log keeps about 1 KB of an entry with what it notes besides, and cuts the rest. */
#define ENTRY_BYTES 960

/* The app's id, as its bundle has it, or the name of the program. */
static const char *subsystem(void) {
    static char id[256];
    if (id[0]) return id;
    char found[256] = "";
    CFBundleRef bundle = CFBundleGetMainBundle();
    CFStringRef name = bundle ? CFBundleGetIdentifier(bundle) : NULL;
    if (!name || !CFStringGetCString(name, found, sizeof found, kCFStringEncodingUTF8) || !found[0]) {
        const char *program = getprogname();
        snprintf(found, sizeof found, "%s", program && *program ? program : "app");
    }
    /* Two threads that come here at once write the same. */
    memcpy(id, found, sizeof id);
    return id;
}

/* Xcode shows the log in its console, unless its scheme turns that off, and then a line on standard error as well
 * would be there twice. */
static int debugger_shows_log(void) {
    const char *mode = getenv("OS_ACTIVITY_MODE");
    if (mode && !strcmp(mode, "disable")) return 0;
    return getenv("IDE_DISABLED_OS_ACTIVITY_DT_MODE") || getenv("OS_ACTIVITY_DT_MODE");
}

static void write_system(uint32_t level, const uint8_t *target, size_t target_len, const uint8_t *text, size_t len) {
    char category[256];
    snprintf(category, sizeof category, "%.*s", (int)(target_len < 255 ? target_len : 255), (const char *)target);
    /* The same object for the same names each time, which the system never lets go. */
    os_log_t log = os_log_create(subsystem(), category);
    os_log_type_t type = level >= ERROR_LINE ? OS_LOG_TYPE_ERROR : level >= INFO_LINE ? OS_LOG_TYPE_DEFAULT : OS_LOG_TYPE_DEBUG;
    /* Its type does not tell a warning from other lines. */
    const char *mark = level >= WARN_LINE && level < ERROR_LINE ? "WARN " : "";
    do {
        size_t n = len;
        size_t skip = 0;
        if (n > ENTRY_BYTES) {
            n = ENTRY_BYTES;
            while (n > 1 && (text[n] & 0xc0) == 0x80) n--; /* not inside of a letter */
            size_t line = n;
            while (line > 1 && text[line - 1] != '\n') line--;
            if (line > 1) { n = line - 1; skip = 1; }
        }
        os_log_with_type(log, type, "%{public}s%{public}.*s", mark, (int)n, (const char *)text);
        text += n + skip;
        len -= n + skip;
    } while (len);
}
#endif

void bn_log_write(uint32_t level, const uint8_t *target, size_t target_len, const uint8_t *text, size_t len) {
#if defined(__APPLE__)
    write_system(level, target, target_len, text, len);
    if (debugger_shows_log()) return;
#endif
    /* The file has the line already. */
    if (way == INTO_FILE || !goes_somewhere(seen)) return;
    size_t n;
    char *line = composed(level, target, target_len, text, len, &n);
    if (!line) return;
#if defined(__ANDROID__)
    /* The two come into the log of the device as different levels. */
    put_all(level >= WARN_LINE ? STDERR_FILENO : STDOUT_FILENO, line, n);
#else
    put_all(seen, line, n);
#endif
    free(line);
}

#if defined(__ANDROID__) || (defined(__APPLE__) && TARGET_OS_IPHONE)
uint32_t bn_log_lead_errors(const uint8_t *path, size_t len) {
    (void)path, (void)len;
    return 0;
}
#else
static int open_log(const char *path) { return open(path, O_WRONLY | O_APPEND | O_CREAT | O_CLOEXEC, 0600); }

/* The process that stays behind: passes on what comes from `from`, and adds it to the file, whatever that is just
 * now. It uses nothing but calls of the system, as the program may have had threads. */
static void copy_errors(int from, int to, const char *path) {
    char part[4096];
    for (;;) {
        ssize_t n = read(from, part, sizeof part);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return;
        put_all(to, part, (size_t)n);
        int file = open_log(path);
        if (file >= 0) { put_all(file, part, (size_t)n); close(file); }
    }
}

uint32_t bn_log_lead_errors(const uint8_t *path, size_t len) {
    /* The process that copies finds the new file by itself. */
    if (way == COPIED) return 1;
    char *name = malloc(len + 1);
    if (!name) return 0;
    memcpy(name, path, len);
    name[len] = 0;
    /* Asked first: if it is closed, the file gets its number. */
    int visible = way == AS_IT_WAS && goes_somewhere(STDERR_FILENO);
    int file = open_log(name);
    if (file < 0) { free(name); return way == INTO_FILE; }
    if (!visible) {
        if (file != STDERR_FILENO) { dup2(file, STDERR_FILENO); close(file); }
        else fcntl(file, F_SETFD, 0);
        way = INTO_FILE;
        free(name);
        return 1;
    }
    close(file);
    int ends[2], kept = fcntl(STDERR_FILENO, F_DUPFD_CLOEXEC, 3);
    if (kept < 0) { free(name); return 0; }
    if (pipe(ends)) { close(kept); free(name); return 0; }
    fcntl(ends[0], F_SETFD, FD_CLOEXEC);
    fcntl(ends[1], F_SETFD, FD_CLOEXEC);
    pid_t child = fork();
    if (child == 0) {
        /* Once more, so that it is no child of the program, which may wait for its children. */
        if (fork()) _exit(0);
        /* Ctrl+C is for the program, and what that says then is still to be written. */
        setsid();
        signal(SIGINT, SIG_IGN);
        signal(SIGTERM, SIG_IGN);
        signal(SIGHUP, SIG_IGN);
        signal(SIGPIPE, SIG_IGN);
        close(ends[1]);
        /* Whoever waits for the end of the program's output does not wait for this. */
        close(STDIN_FILENO);
        close(STDOUT_FILENO);
        close(STDERR_FILENO);
        copy_errors(ends[0], kept, name);
        _exit(0);
    }
    free(name);
    close(ends[0]);
    if (child < 0) { close(ends[1]); close(kept); return 0; }
    while (waitpid(child, NULL, 0) < 0 && errno == EINTR) {}
    dup2(ends[1], STDERR_FILENO);
    close(ends[1]);
    seen = kept;
    way = COPIED;
    return 1;
}
#endif

void bn_log_leave_errors(void) {
    if (way != COPIED) return;
    dup2(seen, STDERR_FILENO);
    close(seen);
    seen = STDERR_FILENO;
    way = AS_IT_WAS;
}
#endif
#endif
