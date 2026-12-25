// The network of Linux and macOS, through the system's libcurl: its TLS, its certificates, proxies,
// IPv6 and HTTP/2. See net_host.h.
#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "curl_api.h"

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
#define LOCK() pthread_mutex_lock(&lock)
#define UNLOCK() pthread_mutex_unlock(&lock)

// Without waiting for a pipe that nobody writes to, and never a folder.
static FILE *open_file(const char *path) {
    int fd = open(path, O_RDONLY | O_CLOEXEC | O_NONBLOCK);
    struct stat st;
    if (fd < 0) return NULL;
    if (fstat(fd, &st) || S_ISDIR(st.st_mode)) {
        close(fd);
        errno = EISDIR;
        return NULL;
    }
    return fdopen(fd, "rb");
}
static int seek_file(FILE *f, int64_t to, int from) { return fseeko(f, (off_t)to, from); }
static int64_t tell_file(FILE *f) { return ftello(f); }

#include "calls.h"

// ---- the library ----

static struct {
    int (*global_init)(long);
    CURL *(*easy_init)(void);
    void (*easy_cleanup)(CURL *);
    int (*easy_setopt)(CURL *, int, ...);
    int (*easy_getinfo)(CURL *, int, ...);
    int (*easy_pause)(CURL *, int);
    int (*easy_recv)(CURL *, void *, size_t, size_t *);
    int (*easy_send)(CURL *, const void *, size_t, size_t *);
    const char *(*easy_strerror)(int);
    CURLM *(*multi_init)(void);
    int (*multi_add_handle)(CURLM *, CURL *);
    int (*multi_remove_handle)(CURLM *, CURL *);
    int (*multi_perform)(CURLM *, int *);
    int (*multi_poll)(CURLM *, struct curl_waitfd *, unsigned, int, int *);
    int (*multi_wakeup)(CURLM *);
    CURLMsg *(*multi_info_read)(CURLM *, int *);
    CURLSH *(*share_init)(void);
    int (*share_setopt)(CURLSH *, int, ...);
    struct curl_slist *(*slist_append)(struct curl_slist *, const char *);
    void (*slist_free_all)(struct curl_slist *);
} curl;

static CURLM *multi;
static CURLSH *kept;         // cookies and TLS sessions
static CURL *cookie_hand;    // reaches the cookies outside of any call
static bool forget_cookies;
static const char *missing;  // why there is no library
static bool leaving;         // the program ends
static bool left;            // the thread is done
static pthread_t thread;
static pthread_cond_t gone_quiet = PTHREAD_COND_INITIALIZER;

static void load(void) {
    static const char *names[] = {"libcurl.so.4", "libcurl-gnutls.so.4", "libcurl.4.dylib", "/usr/lib/libcurl.4.dylib"};
    void *lib = NULL;
    for (size_t i = 0; i < sizeof names / sizeof *names && !lib; i++) lib = dlopen(names[i], RTLD_NOW | RTLD_LOCAL);
    if (!lib) {
        missing = "libcurl is not installed";
        return;
    }
#define TAKE(name) \
    if (!(*(void **)&curl.name = dlsym(lib, "curl_" #name))) missing = "libcurl is too old: 7.68 or newer is needed"
    TAKE(global_init); TAKE(easy_init); TAKE(easy_cleanup); TAKE(easy_setopt); TAKE(easy_getinfo); TAKE(easy_pause);
    TAKE(easy_recv); TAKE(easy_send); TAKE(easy_strerror); TAKE(multi_init); TAKE(multi_add_handle);
    TAKE(multi_remove_handle); TAKE(multi_perform); TAKE(multi_poll); TAKE(multi_wakeup); TAKE(multi_info_read);
    TAKE(share_init); TAKE(share_setopt); TAKE(slist_append); TAKE(slist_free_all);
#undef TAKE
    if (missing) return;
    if (curl.global_init(CURL_GLOBAL_DEFAULT) || !(multi = curl.multi_init()) || !(kept = curl.share_init())) {
        missing = "libcurl does not start";
        return;
    }
    // Only the one thread uses these, so they need no locks.
    curl.share_setopt(kept, CURLSHOPT_SHARE, CURL_LOCK_DATA_COOKIE);
    curl.share_setopt(kept, CURLSHOPT_SHARE, CURL_LOCK_DATA_SSL_SESSION);
}

// ---- signals ----
// A pipe holds one byte while an event waits.

static void signal_on(struct call *c) { if (c->signal[1] >= 0) while (write(c->signal[1], "", 1) < 0 && errno == EINTR) {} }

static void signal_off(struct call *c) {
    char b[8];
    if (c->signal[0] >= 0) while (read(c->signal[0], b, sizeof b) < 0 && errno == EINTR) {}
}

static void open_signal(struct call *c) {
    if (pipe(c->signal)) {
        c->signal[0] = c->signal[1] = -1;
        return;
    }
    for (int i = 0; i < 2; i++) {
        fcntl(c->signal[i], F_SETFD, FD_CLOEXEC);
        fcntl(c->signal[i], F_SETFL, O_NONBLOCK);
    }
}

// ---- the calls, on their thread ----

struct host_part {
    CURL *easy;
    struct curl_slist *headers;
    char words[CURL_ERROR_SIZE];
    // The head of the answer, as it comes.
    char *head;
    size_t head_size;
    bool head_said;
    bool in_paused, out_paused;
    // A connection for bytes that is open, and whether it can take none just now.
    bool open, blocked, closed_in, closed_out;
    bool in_multi;
};

static size_t on_head(char *bytes, size_t one, size_t n, void *of) {
    struct call *c = of;
    struct host_part *h = c->host;
    n *= one;
    bool status = n > 5 && !memcmp(bytes, "HTTP/", 5);
    // What comes after the body, with no status line before it, is of no use to the app.
    if (h->head_said && !status) return n;
    if (status) h->head_size = 0;
    if (h->head_size + n > MOST_WAITING) return 0;
    h->head = need(realloc(h->head, h->head_size + n));
    memcpy(h->head + h->head_size, bytes, n);
    h->head_size += n;
    if (n > 2 || (n == 2 && bytes[0] != '\r') || (n == 1 && bytes[0] != '\n')) return n;
    char *blank = memchr(h->head, ' ', h->head_size);
    // `100 Continue` and its like only announce the answer.
    if (blank && blank + 1 < h->head + h->head_size && blank[1] == '1' && strncmp(blank + 1, "101", 3)) {
        h->head_size = 0;
        return n;
    }
    h->head_said = true;
    LOCK();
    say(c, BN_NET_HEAD, h->head, h->head_size);
    UNLOCK();
    return n;
}

static size_t on_data(char *bytes, size_t one, size_t n, void *of) {
    struct call *c = of;
    n *= one;
    LOCK();
    bool full = c->waiting >= MOST_WAITING;
    if (full) c->host->in_paused = true;
    else if (n) say(c, BN_NET_DATA, bytes, n);
    UNLOCK();
    return full ? CURL_WRITEFUNC_PAUSE : n;
}

static size_t on_body(char *out, size_t one, size_t n, void *of) {
    struct call *c = of;
    bool later;
    LOCK();
    int64_t got = read_body(c, (uint8_t *)out, one * n, &later);
    if (got > 0) say_sent(c);
    if (later) c->host->out_paused = true;
    if (got < 0) fail(c, BN_NET_WHY_ASKED, "A file of the body became shorter while it was sent");
    UNLOCK();
    return got < 0 ? CURL_READFUNC_ABORT : later ? CURL_READFUNC_PAUSE : (size_t)got;
}

// A connection that was kept can turn out to be closed. Then the body goes out once more.
static int on_seek(void *of, curl_off_t to, int from) {
    struct call *c = of;
    if (from != SEEK_SET || c->open_ended) return 1;
    LOCK();
    bool ok = seek_body(c, (uint64_t)to);
    UNLOCK();
    return ok ? 0 : 1;
}

static int on_reached(void *of, char *a, char *b, int c, int d) {
    (void)a, (void)b, (void)c, (void)d;
    LOCK();
    say(of, BN_NET_REACHED, NULL, 0);
    UNLOCK();
    return 0;
}

// Programs that the app starts must not keep a connection open that it has closed.
static int on_socket(void *none, int fd, int what) {
    (void)none, (void)what;
    fcntl(fd, F_SETFD, FD_CLOEXEC);
    return 0;
}

static bool names_header(struct call *c, const char *name) {
    for (struct line *l = c->headers; l; l = l->next) if (!strncasecmp(l->text, name, strlen(name)) && l->text[strlen(name)] == ':') return true;
    return false;
}

static void start(struct call *c) {
    // For a WebSocket this makes the connection, and the app speaks the protocol over it.
    if (!strncmp(c->url, "ws", 2)) {
        char *url = need(malloc(strlen(c->url) + 3));
        strcpy(url, "http");
        strcat(url, c->url + 2);
        free(c->url);
        c->url = url;
    }
    struct host_part *h = c->host = need(calloc(1, sizeof *h));
    CURL *e = h->easy = need(curl.easy_init());
#define SET curl.easy_setopt
    SET(e, CURLOPT_PRIVATE, c);
    SET(e, CURLOPT_URL, c->url);
    SET(e, CURLOPT_PROTOCOLS, (long)CURLPROTO_HTTP_HTTPS);
    SET(e, CURLOPT_ERRORBUFFER, h->words);
    SET(e, CURLOPT_NOSIGNAL, 1L);
    // To end a call that still looks for its host without waiting for the answer.
    SET(e, CURLOPT_QUICK_EXIT, 1L);
    SET(e, CURLOPT_TCP_KEEPALIVE, 1L);
    SET(e, CURLOPT_SOCKOPTFUNCTION, on_socket);
    SET(e, CURLOPT_SSLVERSION, (long)CURL_SSLVERSION_TLSv1_2);
    SET(e, CURLOPT_CONNECTTIMEOUT_MS, c->connect_ms);
    SET(e, CURLOPT_SHARE, c->no_cookies ? NULL : kept);
    // As OpenSSL and most other programs do. Otherwise it is where the system keeps them.
    const char *certificates = getenv("SSL_CERT_FILE");
    if (certificates && *certificates) SET(e, CURLOPT_CAINFO, certificates);
    if (c->proxy) {
        SET(e, CURLOPT_PROXY, c->proxy);
        // One that the app names counts for every host, whatever the system says.
        SET(e, CURLOPT_NOPROXY, "");
    }
    if (c->kind != A_REQUEST) {
        SET(e, CURLOPT_CONNECT_ONLY, 1L);
        SET(e, CURLOPT_HTTPPROXYTUNNEL, 1L);
        // Within TLS a server is offered HTTP/2, and most take it. A WebSocket begins with HTTP/1.1, and
        // what a bare connection carries is no HTTP at all.
        if (c->kind == A_WEBSOCKET) SET(e, CURLOPT_HTTP_VERSION, (long)CURL_HTTP_VERSION_1_1);
        else SET(e, CURLOPT_SSL_ENABLE_ALPN, 0L);
    } else {
        SET(e, CURLOPT_WRITEFUNCTION, on_data);
        SET(e, CURLOPT_WRITEDATA, c);
        SET(e, CURLOPT_HEADERFUNCTION, on_head);
        SET(e, CURLOPT_HEADERDATA, c);
        SET(e, CURLOPT_PREREQFUNCTION, on_reached);
        SET(e, CURLOPT_PREREQDATA, c);
        SET(e, CURLOPT_SUPPRESS_CONNECT_HEADERS, 1L);
        SET(e, CURLOPT_BUFFERSIZE, (long)PIECE);
        if (!c->no_cookies) SET(e, CURLOPT_COOKIEFILE, "");
        if (!c->no_unpack && !names_header(c, "Accept-Encoding")) SET(e, CURLOPT_ACCEPT_ENCODING, "");
        bool body = c->parts || c->open_ended;
        if (body || !strcmp(c->method, "POST") || !strcmp(c->method, "PUT") || !strcmp(c->method, "PATCH")) {
            SET(e, CURLOPT_POST, 1L);
            SET(e, CURLOPT_POSTFIELDSIZE_LARGE, c->open_ended ? (curl_off_t)-1 : (curl_off_t)c->body_size);
            SET(e, CURLOPT_READFUNCTION, on_body);
            SET(e, CURLOPT_READDATA, c);
            SET(e, CURLOPT_SEEKFUNCTION, on_seek);
            SET(e, CURLOPT_SEEKDATA, c);
            if (!names_header(c, "Content-Type")) h->headers = curl.slist_append(h->headers, "Content-Type:");
            if (!names_header(c, "Expect")) h->headers = curl.slist_append(h->headers, "Expect:");
            if (c->open_ended) h->headers = curl.slist_append(h->headers, "Transfer-Encoding: chunked");
        } else if (!strcmp(c->method, "HEAD")) {
            SET(e, CURLOPT_NOBODY, 1L);
        }
        SET(e, CURLOPT_CUSTOMREQUEST, c->method);
        char *own = NULL;
        for (struct line *l = c->headers; l; l = l->next) {
            // Those of the app and those that were kept have to stand in one header.
            if (!strncasecmp(l->text, "Cookie:", 7)) {
                const char *value = l->text + 7 + strspn(l->text + 7, " ");
                size_t had = own ? strlen(own) : 0;
                own = need(realloc(own, had + strlen(value) + 3));
                snprintf(own + had, strlen(value) + 3, "%s%s", had ? "; " : "", value);
                continue;
            }
            // An empty value has to be written with a semicolon, or it would take the header away.
            size_t n = strlen(l->text);
            const char *colon = strchr(l->text, ':');
            if (colon && !colon[1 + strspn(colon + 1, " ")]) {
                char *t = text_of((const uint8_t *)l->text, n);
                t[colon - l->text] = ';';
                t[colon - l->text + 1] = 0;
                h->headers = curl.slist_append(h->headers, t);
                free(t);
            } else {
                h->headers = curl.slist_append(h->headers, l->text);
            }
        }
        if (own && *own) SET(e, CURLOPT_COOKIE, own);
        free(own);
        SET(e, CURLOPT_HTTPHEADER, h->headers);
    }
#undef SET
    curl.multi_add_handle(multi, e);
    h->in_multi = true;
}

static uint8_t why_of(int code, long os) {
    switch (code) {
    case CURLE_COULDNT_RESOLVE_HOST: return BN_NET_WHY_NAME;
    case CURLE_COULDNT_RESOLVE_PROXY: case CURLE_PROXY: return BN_NET_WHY_PROXY;
    case CURLE_COULDNT_CONNECT: return os == ECONNREFUSED ? BN_NET_WHY_REFUSED : BN_NET_WHY_CONNECT;
    case CURLE_SSL_CONNECT_ERROR: case CURLE_SSL_CERTPROBLEM: case CURLE_SSL_CIPHER: case CURLE_PEER_FAILED_VERIFICATION:
    case CURLE_SSL_CACERT_BADFILE: case CURLE_SSL_ISSUER_ERROR: return BN_NET_WHY_TLS;
    case CURLE_OPERATION_TIMEDOUT: return BN_NET_WHY_TIME;
    case CURLE_PARTIAL_FILE: case CURLE_GOT_NOTHING: case CURLE_SEND_ERROR: case CURLE_RECV_ERROR:
    case CURLE_HTTP2: case CURLE_HTTP2_STREAM: return BN_NET_WHY_DROPPED;
    // The scheme of every address is known, so this one is about the answer.
    case CURLE_UNSUPPORTED_PROTOCOL: case CURLE_WEIRD_SERVER_REPLY: case CURLE_BAD_CONTENT_ENCODING: return BN_NET_WHY_PROTOCOL;
    case CURLE_URL_MALFORMAT: case CURLE_READ_ERROR: return BN_NET_WHY_ASKED;
    default: return BN_NET_WHY_OTHER;
    }
}

static void say_failure(struct call *c, int code) {
    struct host_part *h = c->host;
    long os = 0;
    curl.easy_getinfo(h->easy, CURLINFO_OS_ERRNO, &os);
    uint8_t why = why_of(code, os);
    // The answer of a proxy to CONNECT.
    if (strstr(h->words, "CONNECT")) why = why == BN_NET_WHY_TIME ? why : BN_NET_WHY_PROXY;
    // This is what libcurl says of more than 1 MiB before the body, or of a header beyond its limit. From 8.6
    // on it is 100, CURLE_TOO_LARGE. Memory that really is missing ends the program elsewhere.
    if (code == CURLE_OUT_OF_MEMORY || code == 100) return fail(c, BN_NET_WHY_ASKED, "The address or a header is too long");
    fail(c, why, h->words[0] ? h->words : curl.easy_strerror(code));
}

// Whether a connection opened, which may have something to do at once.
static bool take_done(void) {
    int left;
    bool opened = false;
    for (CURLMsg *m; (m = curl.multi_info_read(multi, &left));) {
        if (m->msg != CURLMSG_DONE) continue;
        struct call *c = NULL;
        int code = m->data.result;
        curl.easy_getinfo(m->easy_handle, CURLINFO_PRIVATE, &c);
        LOCK();
        if (code) say_failure(c, code);
        else if (c->kind == A_REQUEST) say(c, BN_NET_END, NULL, 0);
        else {
            say(c, BN_NET_REACHED, NULL, 0);
            c->host->open = opened = true;
        }
        UNLOCK();
        // One that is open stays, or its connection would close.
        if (!c->host->open) {
            curl.multi_remove_handle(multi, c->host->easy);
            c->host->in_multi = false;
        }
    }
    return opened;
}

// Moves bytes of an open connection both ways as far as it goes. The lock is held.
static void pump(struct call *c) {
    struct host_part *h = c->host;
    static uint8_t buffer[PIECE];
    int code = 0;
    while (!h->closed_in && !c->over && !c->ended && c->waiting < MOST_WAITING) {
        size_t n = 0;
        code = curl.easy_recv(h->easy, buffer, sizeof buffer, &n);
        if (code) break;
        if (n) say(c, BN_NET_DATA, buffer, n);
        else {
            h->closed_in = true;
            say(c, BN_NET_END, NULL, 0);
        }
    }
    if (code && code != CURLE_AGAIN) {
        say_failure(c, code);
        return;
    }
    h->blocked = false;
    bool moved = false;
    while (c->out && !c->over) {
        size_t n = 0;
        code = curl.easy_send(h->easy, c->out->bytes + c->out->sent, c->out->size - c->out->sent, &n);
        if (code == CURLE_AGAIN) {
            h->blocked = true;
            break;
        }
        if (code) {
            say_failure(c, code);
            return;
        }
        c->out->sent += n;
        c->out_waiting -= n;
        c->sent += n;
        moved = moved || n;
        if (c->out->sent == c->out->size) drop_piece(c);
    }
    if (moved) say_sent(c);
    if (c->finished && !c->out && !h->closed_out) {
        h->closed_out = true;
        int fd = -1;
        // Within TLS there is no half of a connection to close.
        if (!strncmp(c->url, "http:", 5) && !curl.easy_getinfo(h->easy, CURLINFO_ACTIVESOCKET, &fd) && fd >= 0) shutdown(fd, SHUT_WR);
    }
}

static void stop(struct call *c) {
    struct host_part *h = c->host;
    if (!h) return;
    if (h->in_multi) curl.multi_remove_handle(multi, h->easy);
    curl.easy_cleanup(h->easy);
    curl.slist_free_all(h->headers);
    free(h->head);
    free(h);
}

static void *work(void *none) {
    (void)none;
    struct curl_waitfd *fds = NULL;
    size_t room = 0;
    for (;;) {
        // Only this thread takes calls out of the list, and new ones come in front.
        struct call *gone = NULL;
        LOCK();
        if (leaving) {
            left = true;
            pthread_cond_signal(&gone_quiet);
            UNLOCK();
            free(fds);
            return NULL;
        }
        bool forget = forget_cookies;
        forget_cookies = false;
        for (struct call **at = &calls; *at;) {
            struct call *c = *at;
            if (!c->ended) {
                at = &c->next;
                continue;
            }
            *at = c->next;
            c->next = gone;
            gone = c;
        }
        struct call *all = calls;
        UNLOCK();
        while (gone) {
            struct call *c = gone;
            gone = c->next;
            stop(c);
            free_call(c);
        }
        if (forget) {
            if (!cookie_hand && (cookie_hand = curl.easy_init())) curl.easy_setopt(cookie_hand, CURLOPT_SHARE, kept);
            if (cookie_hand) curl.easy_setopt(cookie_hand, CURLOPT_COOKIELIST, "ALL");
        }
        size_t n = 0;
        for (struct call *c = all; c; c = c->next) {
            LOCK();
            bool kicked = c->kicked, over = c->over, open = c->host && c->host->open;
            c->kicked = false;
            bool go_on = kicked && !over && c->host && !open;
            if (go_on && c->waiting < MOST_WAITING) c->host->in_paused = false;
            if (go_on && (c->out || c->finished)) c->host->out_paused = false;
            if (open && !over) pump(c);
            if (open && !c->over) {
                if (n == room) fds = need(realloc(fds, (room = room * 2 + 8) * sizeof *fds));
                int fd = -1;
                curl.easy_getinfo(c->host->easy, CURLINFO_ACTIVESOCKET, &fd);
                short want = (short)((c->waiting < MOST_WAITING ? CURL_WAIT_POLLIN : 0) | (c->host->blocked ? CURL_WAIT_POLLOUT : 0));
                if (fd >= 0 && want) fds[n++] = (struct curl_waitfd){.fd = fd, .events = want};
            }
            UNLOCK();
            if (!c->host && !over) start(c);
            else if (go_on) curl.easy_pause(c->host->easy, (c->host->in_paused ? CURLPAUSE_RECV : 0) | (c->host->out_paused ? CURLPAUSE_SEND : 0));
        }
        int running;
        curl.multi_perform(multi, &running);
        bool soon = take_done();
        curl.multi_poll(multi, fds, (unsigned)n, soon ? 0 : 60000, NULL);
    }
    return NULL;
}

// The TLS library takes itself apart when the program ends, and the thread would fall into it. This is
// said to the system after the library has said its own, so it comes before that.
static void leave(void) {
    struct timespec until;
    clock_gettime(CLOCK_REALTIME, &until);
    until.tv_sec += 2;
    LOCK();
    leaving = true;
    curl.multi_wakeup(multi);
    while (!left && !pthread_cond_timedwait(&gone_quiet, &lock, &until)) {}
    bool done = left;
    UNLOCK();
    // The TLS library clears up behind a thread while that ends, so this has to be over as well.
    if (done) pthread_join(thread, NULL);
}

// Starts the thread at the first call. It stays until the program ends. The lock is held.
static void start_thread(void) {
    static bool started;
    if (started) return;
    started = true;
    load();
    if (missing) return;
    // Signals are for the threads of the app.
    sigset_t all, before;
    sigfillset(&all);
    pthread_sigmask(SIG_SETMASK, &all, &before);
    if (pthread_create(&thread, NULL, work, NULL)) missing = "The system has no thread left";
    else atexit(leave);
    pthread_sigmask(SIG_SETMASK, &before, NULL);
}

static void wake_host(void) { if (multi) curl.multi_wakeup(multi); }

uint64_t bn_net_begin(const uint8_t *spec, size_t size) {
    LOCK();
    start_thread();
    struct call *c = new_call(spec, size);
    uint64_t id = c->id;
    open_signal(c);
    add_call(c);
    if (missing) fail(c, BN_NET_WHY_MISSING, missing);
    UNLOCK();
    wake_host();
    return id;
}

int32_t bn_net_signal(uint64_t id) {
    LOCK();
    struct call *c = call_of(id);
    int fd = c ? c->signal[0] : -1;
    UNLOCK();
    return fd;
}

void bn_net_end(uint64_t id) {
    LOCK();
    struct call *c = call_of(id);
    if (c) {
        // Without the library there is no thread to clear it away.
        if (missing) for (struct call **at = &calls; *at; at = &(*at)->next) if (*at == c) { *at = c->next; break; }
        c->ended = true;
        for (int i = 0; i < 2; i++) if (c->signal[i] >= 0) close(c->signal[i]);
        c->signal[0] = c->signal[1] = -1;
        if (missing) free_call(c);
    }
    UNLOCK();
    if (c) wake_host();
}

void bn_net_forget(void) {
    LOCK();
    forget_cookies = true;
    UNLOCK();
    wake_host();
}
