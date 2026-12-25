// The network of Windows, through WinHTTP: its TLS, its certificates, its proxy settings, IPv6 and
// HTTP/2, and its WebSockets. TCP goes through Winsock. See net_host.h.
//
// WinHTTP works beside the caller and says on threads of its own when a step is done. It may also do so
// at once, on the thread that asked for the step. So the lock is never held while WinHTTP is called, and
// what a step leads to waits in `todo` until the thread that is at work with the call comes to it.
#define WIN32_LEAN_AND_MEAN
#define _WIN32_WINNT 0x0603
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <winhttp.h>

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <sys/stat.h>

static SRWLOCK lock = SRWLOCK_INIT;
#define LOCK() AcquireSRWLockExclusive(&lock)
#define UNLOCK() ReleaseSRWLockExclusive(&lock)

static wchar_t *wide(const char *s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
    wchar_t *w = calloc((size_t)(n > 0 ? n : 1), sizeof *w);
    if (!w) abort();
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, s, -1, w, n);
    return w;
}

static FILE *open_file(const char *path) {
    wchar_t *w = wide(path);
    FILE *f = _wfopen(w, L"rb");
    free(w);
    return f;
}
static int seek_file(FILE *f, int64_t to, int from) { return _fseeki64(f, to, from); }
static int64_t tell_file(FILE *f) { return _ftelli64(f); }

#include "calls.h"

// Names that headers before Windows 10 do not have.
#ifndef WINHTTP_OPTION_DECOMPRESSION
#define WINHTTP_OPTION_DECOMPRESSION 118
#endif
#ifndef WINHTTP_OPTION_ENABLE_HTTP_PROTOCOL
#define WINHTTP_OPTION_ENABLE_HTTP_PROTOCOL 133
#endif
#ifndef WINHTTP_OPTION_IPV6_FAST_FALLBACK
#define WINHTTP_OPTION_IPV6_FAST_FALLBACK 140
#endif
#ifndef WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY
#define WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY 4
#endif
#define TLS_1_2 0x00000800
#define TLS_1_3 0x00002000

// The app asks now and then instead: a pipe of Windows cannot be waited for together with other things.
static void signal_on(struct call *c) { (void)c; }
static void signal_off(struct call *c) { (void)c; }

// ---- the steps ----

enum {
    TO_SEND = 1,       // more of the body, or the next message
    TO_RECEIVE = 2,    // the head of the answer
    TO_HEAD = 4,       // the head is there
    TO_ASK = 8,        // ask how much of the answer is there
    TO_READ = 16,      // so much is there
    TO_CLOSE = 32,     // answer the close of the server
};

struct host_part {
    HINTERNET connection, request, socket;
    int handles;            // how many of these WinHTTP has not let go yet
    unsigned todo;
    bool running;           // a thread is at work with `todo`
    bool closing;           // the handles are being closed
    bool sending;           // a step that sends is under way
    bool reading;
    bool started;           // the request went out, so the body may follow
    bool headed;            // the head of the answer is there
    bool body_done;
    bool shut;              // our close frame went out
    bool upgrade;           // the protocol of the WebSocket is spoken from here on
    const char *unsafe;     // what is wrong with the certificate
    // How much the answer should have, if it says, and how much came.
    int64_t wanted;
    uint64_t came;
    DWORD available;
    uint8_t out[PIECE + 32];
    uint8_t in[PIECE];
    // A message of a WebSocket so far.
    uint8_t *message;
    size_t message_size;
    // A TCP connection.
    HANDLE thread, kick;
};

static HINTERNET session;

static void CALLBACK on_step(HINTERNET handle, DWORD_PTR of, DWORD what, void *info, DWORD size);

static HINTERNET open_session(void) {
    HINTERNET s = WinHttpOpen(L"blood-native", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, NULL, NULL, WINHTTP_FLAG_ASYNC);
    if (!s) s = WinHttpOpen(L"blood-native", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, NULL, NULL, WINHTTP_FLAG_ASYNC);
    if (!s) return NULL;
    DWORD tls = TLS_1_2 | TLS_1_3;
    if (!WinHttpSetOption(s, WINHTTP_OPTION_SECURE_PROTOCOLS, &tls, sizeof tls)) {
        tls = TLS_1_2;
        WinHttpSetOption(s, WINHTTP_OPTION_SECURE_PROTOCOLS, &tls, sizeof tls);
    }
    // Older systems do not know these and go on without.
    DWORD on = 1;
    WinHttpSetOption(s, WINHTTP_OPTION_ENABLE_HTTP_PROTOCOL, &on, sizeof on);
    WinHttpSetOption(s, WINHTTP_OPTION_IPV6_FAST_FALLBACK, &on, sizeof on);
    WinHttpSetStatusCallback(s, on_step, WINHTTP_CALLBACK_FLAG_ALL_NOTIFICATIONS, 0);
    return s;
}

static void words_of(DWORD error, char *out, size_t room) {
    wchar_t w[400] = L"";
    DWORD n = FormatMessageW(FORMAT_MESSAGE_FROM_HMODULE | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
        GetModuleHandleW(L"winhttp.dll"), error, 0, w, 399, NULL);
    while (n && (w[n - 1] <= L' ' || w[n - 1] == L'.')) w[--n] = 0;
    int size = n ? WideCharToMultiByte(CP_UTF8, 0, w, -1, out, (int)room - 20, NULL, NULL) : 0;
    if (size <= 1) snprintf(out, room, "error %lu", (unsigned long)error);
}

// Why it did not work. The lock is held.
static void fail_with(struct call *c, DWORD error) {
    char words[600];
    words_of(error, words, sizeof words);
    uint8_t why = BN_NET_WHY_OTHER;
    switch (error) {
    case ERROR_WINHTTP_NAME_NOT_RESOLVED: case WSAHOST_NOT_FOUND: case WSANO_DATA: why = BN_NET_WHY_NAME; break;
    case ERROR_WINHTTP_CANNOT_CONNECT: case WSAENETUNREACH: case WSAEHOSTUNREACH: why = BN_NET_WHY_CONNECT; break;
    case WSAECONNREFUSED: why = BN_NET_WHY_REFUSED; break;
    case ERROR_WINHTTP_TIMEOUT: case WSAETIMEDOUT: why = BN_NET_WHY_TIME; break;
    case ERROR_WINHTTP_SECURE_FAILURE: case ERROR_WINHTTP_SECURE_CHANNEL_ERROR: case ERROR_WINHTTP_CLIENT_AUTH_CERT_NEEDED:
        why = BN_NET_WHY_TLS;
        if (c->host->unsafe) snprintf(words, sizeof words, "%s", c->host->unsafe);
        break;
    case ERROR_WINHTTP_INVALID_SERVER_RESPONSE: why = BN_NET_WHY_PROTOCOL; break;
    case ERROR_WINHTTP_CONNECTION_ERROR: case WSAECONNRESET: case WSAECONNABORTED:
        why = BN_NET_WHY_DROPPED; break;
    case ERROR_WINHTTP_INVALID_URL: case ERROR_WINHTTP_UNRECOGNIZED_SCHEME: why = BN_NET_WHY_ASKED; break;
    default: break;
    }
    fail(c, why, words);
}

static void clear(struct call *c) {
    free(c->host->message);
    free(c->host);
    free_call(c);
}

// Takes leave of a call that has ended, once nobody is at work with it: closes its handles, and clears it
// away when WinHTTP has let go of them. The lock is held, but not while the handles are closed. `c` may be
// gone after this.
static void settle(struct call *c) {
    struct host_part *h = c->host;
    if (h->running || h->thread) return;
    if (!h->handles) {
        clear(c);
        return;
    }
    if (h->closing) return;
    h->closing = true;
    HINTERNET a = h->socket, b = h->request, d = h->connection;
    UNLOCK();
    if (a) WinHttpCloseHandle(a);
    if (b) WinHttpCloseHandle(b);
    if (d) WinHttpCloseHandle(d);
    LOCK();
}

static void do_send(struct call *c) {
    struct host_part *h = c->host;
    if (h->sending || c->over) return;
    if (h->upgrade) {
        struct piece *o = c->out;
        DWORD error = 0;
        if (o) {
            WINHTTP_WEB_SOCKET_BUFFER_TYPE kind = o->kind == BN_NET_TEXT ? WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE : WINHTTP_WEB_SOCKET_BINARY_MESSAGE_BUFFER_TYPE;
            h->sending = true;
            UNLOCK();
            error = WinHttpWebSocketSend(h->socket, kind, o->size ? o->bytes : NULL, (DWORD)o->size);
            LOCK();
        } else if (c->finished && !h->shut) {
            h->shut = h->sending = true;
            UNLOCK();
            error = WinHttpWebSocketShutdown(h->socket, (USHORT)c->finish_code, c->finish_size ? c->finish_reason : NULL, (DWORD)c->finish_size);
            LOCK();
        }
        if (error && error != ERROR_IO_PENDING) fail_with(c, error);
        return;
    }
    if (!h->started || h->body_done) return;
    bool later;
    uint8_t *at = h->out + (c->open_ended ? 16 : 0);
    int64_t n = read_body(c, at, PIECE, &later);
    if (n < 0) {
        fail(c, BN_NET_WHY_ASKED, "A file of the body became shorter while it was sent");
        return;
    }
    if (later) return;
    if (!n) h->body_done = true;
    size_t size = (size_t)n;
    if (c->open_ended) {
        // WinHTTP leaves it to the program to write the pieces in the form of `chunked`.
        char front[20];
        int m = snprintf(front, sizeof front, "%zx\r\n", size);
        at -= m;
        memcpy(at, front, (size_t)m);
        memcpy(at + m + size, "\r\n", 2);
        size += (size_t)m + 2;
    } else if (!n) {
        h->todo |= TO_RECEIVE;
        return;
    }
    h->sending = true;
    UNLOCK();
    BOOL ok = WinHttpWriteData(h->request, at, (DWORD)size, NULL);
    DWORD error = ok ? 0 : GetLastError();
    LOCK();
    if (error && error != ERROR_IO_PENDING) fail_with(c, error);
}

static void do_head(struct call *c) {
    struct host_part *h = c->host;
    UNLOCK();
    DWORD status = 0, size = sizeof status;
    WinHttpQueryHeaders(h->request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, NULL, &status, &size, NULL);
    size = 0;
    WinHttpQueryHeaders(h->request, WINHTTP_QUERY_RAW_HEADERS_CRLF, NULL, NULL, &size, NULL);
    wchar_t *w = need(calloc(1, size + 2)), length[32] = L"", packed[32];
    DWORD length_size = sizeof length, packed_size = sizeof packed;
    // Of a packed answer the length says nothing about what comes, and one to HEAD has only the length.
    if (strcmp(c->method, "HEAD") && WinHttpQueryHeaders(h->request, WINHTTP_QUERY_CONTENT_LENGTH, NULL, length, &length_size, NULL)
        && !WinHttpQueryHeaders(h->request, WINHTTP_QUERY_CONTENT_ENCODING, NULL, packed, &packed_size, NULL)
        && GetLastError() == ERROR_WINHTTP_HEADER_NOT_FOUND) h->wanted = _wtoi64(length);
    WinHttpQueryHeaders(h->request, WINHTTP_QUERY_RAW_HEADERS_CRLF, NULL, w, &size, NULL);
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, NULL, 0, NULL, NULL);
    char *head = need(calloc(1, (size_t)n + 1));
    WideCharToMultiByte(CP_UTF8, 0, w, -1, head, n, NULL, NULL);
    free(w);
    HINTERNET socket = NULL;
    DWORD error = 0;
    if (c->kind == A_WEBSOCKET && status == 101) {
        socket = WinHttpWebSocketCompleteUpgrade(h->request, (DWORD_PTR)c);
        if (!socket) error = GetLastError();
    }
    LOCK();
    if (socket) {
        h->socket = socket;
        h->handles++;
        h->upgrade = true;
        h->todo |= TO_SEND;
    }
    if (error) fail_with(c, error);
    say(c, BN_NET_HEAD, head, strlen(head));
    free(head);
    h->headed = true;
    h->todo |= TO_ASK;
}

static void do_ask(struct call *c) {
    struct host_part *h = c->host;
    if (h->reading || !h->headed || c->over || c->waiting >= MOST_WAITING) return;
    if (c->kind == A_WEBSOCKET && !h->upgrade) {
        // It answered as to a request. The status says all.
        say(c, BN_NET_END, NULL, 0);
        return;
    }
    h->reading = true;
    DWORD error;
    UNLOCK();
    if (h->upgrade) {
        DWORD n;
        WINHTTP_WEB_SOCKET_BUFFER_TYPE kind;
        error = WinHttpWebSocketReceive(h->socket, h->in, sizeof h->in, &n, &kind);
    } else {
        error = WinHttpQueryDataAvailable(h->request, NULL) ? 0 : GetLastError();
    }
    LOCK();
    if (error && error != ERROR_IO_PENDING) fail_with(c, error);
}

// Does what there is to do, one after the other. The lock is held.
static void go_on(struct call *c, unsigned what) {
    struct host_part *h = c->host;
    h->todo |= what;
    if (h->running) return;
    h->running = true;
    while (h->todo && !c->ended) {
        unsigned now = h->todo & (0u - h->todo);
        h->todo &= ~now;
        DWORD error = 0;
        if (c->over) continue;
        if (now == TO_SEND) do_send(c);
        if (now == TO_HEAD) do_head(c);
        if (now == TO_ASK) do_ask(c);
        if (now == TO_RECEIVE) {
            UNLOCK();
            if (!WinHttpReceiveResponse(h->request, NULL)) error = GetLastError();
            LOCK();
        }
        if (now == TO_READ) {
            DWORD n = h->available < sizeof h->in ? h->available : (DWORD)sizeof h->in;
            UNLOCK();
            if (!WinHttpReadData(h->request, h->in, n, NULL)) error = GetLastError();
            LOCK();
        }
        if (now == TO_CLOSE) {
            UNLOCK();
            error = WinHttpWebSocketClose(h->socket, WINHTTP_WEB_SOCKET_SUCCESS_CLOSE_STATUS, NULL, 0);
            LOCK();
        }
        if (error && error != ERROR_IO_PENDING) fail_with(c, error);
    }
    h->running = false;
    if (c->ended) settle(c);
}

static void say_closed(struct call *c) {
    struct host_part *h = c->host;
    USHORT code = 1005;
    uint8_t reason[124];
    DWORD size = 0;
    WinHttpWebSocketQueryCloseStatus(h->socket, &code, reason, 123, &size);
    if (!code) code = 1005;
    uint8_t two[2] = {(uint8_t)code, (uint8_t)(code >> 8)};
    say2(c, BN_NET_CLOSED, two, 2, reason, size > 123 ? 0 : size);
}

// Part of a message came, or the close of the server. The lock is held.
static unsigned take_frame(struct call *c, WINHTTP_WEB_SOCKET_STATUS *s) {
    struct host_part *h = c->host;
    if (s->eBufferType == WINHTTP_WEB_SOCKET_CLOSE_BUFFER_TYPE) {
        if (h->shut) {
            say_closed(c);
            return 0;
        }
        h->shut = true;
        return TO_CLOSE;
    }
    size_t n = s->dwBytesTransferred;
    if (c->most && h->message_size + n > c->most) {
        char words[32];
        snprintf(words, sizeof words, "%llu", (unsigned long long)c->most);
        fail(c, BN_NET_WHY_LARGE, words);
        return 0;
    }
    h->message = need(realloc(h->message, h->message_size + n + 1));
    memcpy(h->message + h->message_size, h->in, n);
    h->message_size += n;
    bool text = s->eBufferType == WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE;
    if (text || s->eBufferType == WINHTTP_WEB_SOCKET_BINARY_MESSAGE_BUFFER_TYPE) {
        say(c, text ? BN_NET_TEXT : BN_NET_BINARY, h->message, h->message_size);
        h->message_size = 0;
    }
    return TO_ASK;
}

// All of the answer is there, unless the server left before.
static void say_end(struct call *c) {
    struct host_part *h = c->host;
    if (h->wanted >= 0 && h->came < (uint64_t)h->wanted) fail(c, BN_NET_WHY_DROPPED, "The answer broke off");
    else say(c, BN_NET_END, NULL, 0);
}

static void CALLBACK on_step(HINTERNET handle, DWORD_PTR of, DWORD what, void *info, DWORD size) {
    struct call *c = (struct call *)of;
    if (!c) return;
    LOCK();
    struct host_part *h = c->host;
    unsigned next = 0;
    switch (what) {
    case WINHTTP_CALLBACK_STATUS_HANDLE_CLOSING:
        h->handles--;
        if (c->ended && !h->handles) settle(c);
        UNLOCK();
        return;
    case WINHTTP_CALLBACK_STATUS_SECURE_FAILURE: {
        DWORD wrong = info ? *(DWORD *)info : 0;
        h->unsafe = wrong & WINHTTP_CALLBACK_STATUS_FLAG_CERT_CN_INVALID ? "The certificate is for another host"
            : wrong & WINHTTP_CALLBACK_STATUS_FLAG_CERT_DATE_INVALID ? "The certificate is not valid at this time"
            : wrong & WINHTTP_CALLBACK_STATUS_FLAG_INVALID_CA ? "The certificate comes from someone this system does not trust"
            : wrong & WINHTTP_CALLBACK_STATUS_FLAG_CERT_REVOKED ? "The certificate was taken back"
            : wrong & WINHTTP_CALLBACK_STATUS_FLAG_INVALID_CERT ? "The certificate is not valid" : NULL;
        break;
    }
    case WINHTTP_CALLBACK_STATUS_CONNECTED_TO_SERVER:
        if (c->kind == A_REQUEST) say(c, BN_NET_REACHED, NULL, 0);
        break;
    case WINHTTP_CALLBACK_STATUS_SENDREQUEST_COMPLETE:
        h->started = true;
        next = TO_SEND;
        break;
    case WINHTTP_CALLBACK_STATUS_WRITE_COMPLETE:
        h->sending = false;
        if (h->upgrade) {
            if (c->out) {
                c->out_waiting -= c->out->size;
                c->sent += c->out->size;
                drop_piece(c);
            }
        } else if (h->body_done) {
            next = TO_RECEIVE;
        }
        say_sent(c);
        next |= next ? 0 : TO_SEND;
        break;
    case WINHTTP_CALLBACK_STATUS_HEADERS_AVAILABLE: next = TO_HEAD; break;
    case WINHTTP_CALLBACK_STATUS_DATA_AVAILABLE:
        h->reading = false;
        h->available = info && size >= sizeof(DWORD) ? *(DWORD *)info : 0;
        if (h->available) {
            h->reading = true;
            next = TO_READ;
        } else {
            say_end(c);
        }
        break;
    case WINHTTP_CALLBACK_STATUS_READ_COMPLETE:
        h->reading = false;
        if (h->upgrade) {
            if (info && size >= sizeof(WINHTTP_WEB_SOCKET_STATUS)) next = take_frame(c, info);
        } else {
            h->came += size;
            if (size) say(c, BN_NET_DATA, h->in, size);
            else say_end(c);
            next = TO_ASK;
        }
        break;
    case WINHTTP_CALLBACK_STATUS_SHUTDOWN_COMPLETE:
        h->sending = false;
        break;
    case WINHTTP_CALLBACK_STATUS_CLOSE_COMPLETE:
        say_closed(c);
        break;
    case WINHTTP_CALLBACK_STATUS_REQUEST_ERROR: {
        WINHTTP_ASYNC_RESULT *r = info;
        if (!r || r->dwError == ERROR_WINHTTP_OPERATION_CANCELLED) break;
        if (r->dwError == ERROR_WINHTTP_RESEND_REQUEST) {
            // A connection that was kept turned out to be closed, or a proxy wanted to know who asks.
            if (c->open_ended || !seek_body(c, 0)) fail_with(c, ERROR_WINHTTP_CONNECTION_ERROR);
            else {
                h->started = h->body_done = h->sending = false;
                UNLOCK();
                BOOL ok = WinHttpSendRequest(h->request, NULL, 0, NULL, 0, (DWORD)c->body_size, (DWORD_PTR)c);
                DWORD error = ok ? 0 : GetLastError();
                LOCK();
                if (error && error != ERROR_IO_PENDING) fail_with(c, error);
            }
        } else if (h->shut) {
            // It went away after the close.
            uint8_t two[2] = {1006 & 255, 1006 >> 8};
            say(c, BN_NET_CLOSED, two, 2);
        } else {
            fail_with(c, r->dwError);
        }
        break;
    }
    default: break;
    }
    (void)handle;
    if (next) go_on(c, next);
    UNLOCK();
}

static bool names_header(struct call *c, const char *name) {
    for (struct line *l = c->headers; l; l = l->next) if (!_strnicmp(l->text, name, strlen(name)) && l->text[strlen(name)] == ':') return true;
    return false;
}

static void add_header(HINTERNET request, const char *text) {
    wchar_t *w = wide(text);
    WinHttpAddRequestHeaders(request, w, (DWORD)-1, WINHTTP_ADDREQ_FLAG_ADD);
    free(w);
}

// Takes `scheme://host:port/path` apart. The caller has made sure that it is one.
static bool split_url(const char *url, bool *secure, char *host, size_t room, INTERNET_PORT *port, const char **path) {
    *secure = !strncmp(url, "https:", 6) || !strncmp(url, "wss:", 4);
    const char *at = strstr(url, "://");
    if (!at) return false;
    at += 3;
    size_t n = strcspn(at, "/?#");
    *path = at + n;
    if (!n || n >= room) return false;
    memcpy(host, at, n);
    host[n] = 0;
    *port = *secure ? 443 : 80;
    char *colon = strrchr(host, ':');
    if (colon && !strchr(colon, ']')) {
        *port = (INTERNET_PORT)atoi(colon + 1);
        *colon = 0;
    }
    return true;
}

static bool set_proxy(struct call *c, HINTERNET request) {
    if (!c->proxy) return true;
    WINHTTP_PROXY_INFO p = {WINHTTP_ACCESS_TYPE_NO_PROXY, NULL, NULL};
    const char *at = c->proxy;
    if (*at) {
        const char *after = strstr(at, "://");
        if (after && strncmp(at, "http://", 7)) return false;
        p.dwAccessType = WINHTTP_ACCESS_TYPE_NAMED_PROXY;
        p.lpszProxy = wide(after ? after + 3 : at);
        size_t n = wcslen(p.lpszProxy);
        if (n && p.lpszProxy[n - 1] == L'/') p.lpszProxy[n - 1] = 0;
    }
    BOOL ok = WinHttpSetOption(request, WINHTTP_OPTION_PROXY, &p, sizeof p);
    free(p.lpszProxy);
    return ok;
}

// Sends a request. The lock is held.
static void start(struct call *c) {
    struct host_part *h = c->host;
    h->wanted = -1;
    // Until this is through, what WinHTTP says is only written down.
    h->running = true;
    if (!session) session = open_session();
    HINTERNET s = session;
    UNLOCK();
    char host[300];
    INTERNET_PORT port;
    const char *path;
    bool secure;
    DWORD error = 0;
    const char *words = NULL;
    HINTERNET connection = NULL, request = NULL;
    if (!s) error = GetLastError();
    else if (!split_url(c->url, &secure, host, sizeof host, &port, &path)) error = ERROR_WINHTTP_INVALID_URL;
    else {
        wchar_t *w = wide(host);
        connection = WinHttpConnect(s, w, port, 0);
        free(w);
        if (connection) {
            wchar_t *method = wide(c->method), *target = wide(path);
            request = WinHttpOpenRequest(connection, method, target, NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                (secure ? WINHTTP_FLAG_SECURE : 0) | WINHTTP_FLAG_ESCAPE_DISABLE | WINHTTP_FLAG_ESCAPE_DISABLE_QUERY);
            free(method);
            free(target);
        }
        if (!request) error = GetLastError();
    }
    if (request) {
        DWORD_PTR context = (DWORD_PTR)c;
        WinHttpSetOption(request, WINHTTP_OPTION_CONTEXT_VALUE, &context, sizeof context);
        LOCK();
        h->handles = 1;
        h->request = request;
        h->connection = connection;
        UNLOCK();
        // The app looks after the time once it is connected.
        WinHttpSetTimeouts(request, (int)c->connect_ms, (int)c->connect_ms, 0, 0);
        DWORD never = 0xffffffff;
        WinHttpSetOption(request, WINHTTP_OPTION_RECEIVE_RESPONSE_TIMEOUT, &never, sizeof never);
        DWORD off = WINHTTP_DISABLE_REDIRECTS | (c->no_cookies ? WINHTTP_DISABLE_COOKIES : 0);
        WinHttpSetOption(request, WINHTTP_OPTION_DISABLE_FEATURE, &off, sizeof off);
        DWORD unpack = 3;
        if (c->kind == A_REQUEST && !c->no_unpack && !names_header(c, "Accept-Encoding"))
            WinHttpSetOption(request, WINHTTP_OPTION_DECOMPRESSION, &unpack, sizeof unpack);
        if (!set_proxy(c, request)) words = "Windows cannot use this kind of proxy";
        // It begins with HTTP/1.1.
        DWORD old = 0;
        if (c->kind == A_WEBSOCKET) WinHttpSetOption(request, WINHTTP_OPTION_ENABLE_HTTP_PROTOCOL, &old, sizeof old);
        if (c->kind == A_WEBSOCKET && !WinHttpSetOption(request, WINHTTP_OPTION_UPGRADE_TO_WEB_SOCKET, NULL, 0)) error = GetLastError();
        if (!names_header(c, "Accept")) add_header(request, "Accept: */*");
        for (struct line *l = c->headers; l; l = l->next) add_header(request, l->text);
        bool large = c->body_size >= 0xffffffffu;
        if (c->open_ended) add_header(request, "Transfer-Encoding: chunked");
        else if (large) {
            char length[64];
            snprintf(length, sizeof length, "Content-Length: %llu", (unsigned long long)c->body_size);
            add_header(request, length);
        }
        DWORD total = c->open_ended || large ? WINHTTP_IGNORE_REQUEST_TOTAL_LENGTH : (DWORD)c->body_size;
        if (!error && !words && !WinHttpSendRequest(request, NULL, 0, NULL, 0, total, context)) error = GetLastError();
    } else if (connection) {
        WinHttpCloseHandle(connection);
    }
    LOCK();
    if (words) fail(c, BN_NET_WHY_MISSING, words);
    else if (error && error != ERROR_IO_PENDING) fail_with(c, error);
    h->running = false;
    go_on(c, 0);
}

// ---- TCP ----

static SOCKET connect_to(struct call *c, const char *host, INTERNET_PORT port, DWORD *error) {
    struct addrinfo hints = {.ai_family = AF_UNSPEC, .ai_socktype = SOCK_STREAM}, *all = NULL;
    char name[300], number[8];
    snprintf(name, sizeof name, "%s", host[0] == '[' ? host + 1 : host);
    if (host[0] == '[') name[strcspn(name, "]")] = 0;
    snprintf(number, sizeof number, "%u", port);
    *error = (DWORD)getaddrinfo(name, number, &hints, &all);
    ULONGLONG until = GetTickCount64() + (ULONGLONG)c->connect_ms;
    SOCKET s = INVALID_SOCKET;
    for (struct addrinfo *a = all; a && s == INVALID_SOCKET && !c->ended; a = a->ai_next) {
        s = socket(a->ai_family, a->ai_socktype, a->ai_protocol);
        if (s == INVALID_SOCKET) { *error = (DWORD)WSAGetLastError(); continue; }
        u_long on = 1;
        ioctlsocket(s, FIONBIO, &on);
        int bad = connect(s, a->ai_addr, (int)a->ai_addrlen) ? WSAGetLastError() : 0;
        while (bad == WSAEWOULDBLOCK) {
            fd_set out, broken;
            FD_ZERO(&out);
            FD_ZERO(&broken);
            FD_SET(s, &out);
            FD_SET(s, &broken);
            struct timeval slice = {0, 50000};
            int n = select(0, NULL, &out, &broken, &slice);
            if (c->ended) bad = WSAECONNABORTED;
            else if (n > 0) {
                int size = sizeof bad;
                bad = 0;
                getsockopt(s, SOL_SOCKET, SO_ERROR, (char *)&bad, &size);
                if (!bad && FD_ISSET(s, &broken)) bad = WSAECONNREFUSED;
            } else if (GetTickCount64() >= until) bad = WSAETIMEDOUT;
        }
        *error = (DWORD)bad;
        if (bad) {
            closesocket(s);
            s = INVALID_SOCKET;
        }
        if (bad == WSAETIMEDOUT && GetTickCount64() >= until) break;
    }
    if (all) freeaddrinfo(all);
    return s;
}

static DWORD WINAPI carry(void *of) {
    struct call *c = of;
    struct host_part *h = c->host;
    char host[300];
    INTERNET_PORT port;
    const char *path;
    bool secure;
    DWORD error = 0;
    SOCKET s = INVALID_SOCKET;
    if (split_url(c->url, &secure, host, sizeof host, &port, &path)) s = connect_to(c, host, port, &error);
    WSAEVENT happened = WSACreateEvent();
    LOCK();
    if (s == INVALID_SOCKET) fail_with(c, error ? error : WSAHOST_NOT_FOUND);
    else {
        WSAEventSelect(s, happened, FD_READ | FD_WRITE | FD_CLOSE);
        say(c, BN_NET_REACHED, NULL, 0);
    }
    bool shut = false;
    while (!c->ended && !c->over) {
        // Whatever moves it, both ways are tried until they block.
        while (c->waiting < MOST_WAITING && !c->over) {
            int n = recv(s, (char *)h->in, sizeof h->in, 0);
            if (n > 0) say(c, BN_NET_DATA, h->in, (size_t)n);
            else if (!n) say(c, BN_NET_END, NULL, 0);
            else if (WSAGetLastError() == WSAEWOULDBLOCK) break;
            else fail_with(c, (DWORD)WSAGetLastError());
        }
        bool moved = false;
        while (c->out && !c->over) {
            struct piece *o = c->out;
            size_t left = o->size - o->sent;
            int n = send(s, (const char *)o->bytes + o->sent, left > 1 << 20 ? 1 << 20 : (int)left, 0);
            if (n < 0) {
                if (WSAGetLastError() != WSAEWOULDBLOCK) fail_with(c, (DWORD)WSAGetLastError());
                break;
            }
            o->sent += (size_t)n;
            c->sent += (size_t)n;
            c->out_waiting -= (size_t)n;
            moved = true;
            if (o->sent == o->size) drop_piece(c);
        }
        if (moved) say_sent(c);
        if (c->finished && !c->out && !shut) {
            shut = true;
            shutdown(s, SD_SEND);
        }
        if (c->ended || c->over) break;
        UNLOCK();
        HANDLE both[2] = {h->kick, happened};
        WaitForMultipleObjects(2, both, FALSE, INFINITE);
        WSANETWORKEVENTS seen;
        WSAEnumNetworkEvents(s, happened, &seen);
        LOCK();
    }
    while (!c->ended) {
        UNLOCK();
        WaitForSingleObject(h->kick, INFINITE);
        LOCK();
    }
    UNLOCK();
    WSACloseEvent(happened);
    if (s != INVALID_SOCKET) closesocket(s);
    CloseHandle(h->kick);
    CloseHandle(h->thread);
    clear(c);
    return 0;
}

// ---- the app's side ----

uint64_t bn_net_begin(const uint8_t *spec, size_t size) {
    LOCK();
    struct call *c = new_call(spec, size);
    uint64_t id = c->id;
    struct host_part *h = c->host = need(calloc(1, sizeof *h));
    add_call(c);
    if (c->kind == A_CONNECTION && !c->over) {
        WSADATA data;
        static bool ready;
        if (!ready) ready = !WSAStartup(MAKEWORD(2, 2), &data);
        if (!strncmp(c->url, "https:", 6)) fail(c, BN_NET_WHY_MISSING, "A bare connection within TLS is not possible on Windows");
        else if (c->proxy && *c->proxy) fail(c, BN_NET_WHY_MISSING, "A bare connection through a proxy is not possible on Windows");
        else {
            h->kick = CreateEventW(NULL, FALSE, FALSE, NULL);
            // It waits for the lock, so `thread` is set before it needs it.
            h->thread = CreateThread(NULL, 0, carry, c, 0, NULL);
            if (!h->thread) fail(c, BN_NET_WHY_MISSING, "The system has no thread left");
        }
    } else if (!c->over) {
        start(c);
    }
    UNLOCK();
    return id;
}

int32_t bn_net_signal(uint64_t id) {
    (void)id;
    return -1;
}

// Something changed for some of the calls: room for more of an answer, or more to send.
static void wake_host(void) {
    LOCK();
    struct call *c = calls;
    while (c) {
        if (!c->kicked) {
            c = c->next;
            continue;
        }
        c->kicked = false;
        if (c->host->thread) SetEvent(c->host->kick);
        else go_on(c, TO_SEND | TO_ASK);
        // `go_on` lets go of the lock now and then, so the list may be another one.
        c = calls;
    }
    UNLOCK();
}

void bn_net_end(uint64_t id) {
    LOCK();
    struct call *c = call_of(id);
    if (c) {
        for (struct call **at = &calls; *at; at = &(*at)->next) if (*at == c) { *at = c->next; break; }
        c->ended = true;
        if (c->host->thread) SetEvent(c->host->kick);
        settle(c);
    }
    UNLOCK();
}

void bn_net_forget(void) {
    // The cookies are those of the session. What still runs keeps the old one.
    LOCK();
    HINTERNET old = session;
    session = NULL;
    UNLOCK();
    if (old) WinHttpCloseHandle(old);
}
