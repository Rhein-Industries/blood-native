// Drives a host of the network by its C interface alone, against the servers of server.py. The same steps
// run on Linux and, under Wine, on Windows:
//
//     drive FOLDER        FOLDER is where server.py wrote its ports
//     drive FOLDER MS     only ends after so many milliseconds, while calls are under way
#include "../host/net_host.h"

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
static void doze(int ms) { Sleep((DWORD)ms); }
static double now(void) { return (double)GetTickCount64(); }
// Wine does not unpack, and does not take back a wait for an answer that was given up.
static bool on_wine(void) { return GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "wine_get_version") != NULL; }
#else
#include <poll.h>
#include <time.h>
static bool on_wine(void) { return false; }
static void doze(int ms) { poll(NULL, 0, ms); }
static double now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec * 1e3 + (double)t.tv_nsec / 1e6;
}
#endif

static int passed, failed;
#define CHECK(what) ((what) ? (void)passed++ : (void)(failed++, printf("FAILED line %d: %s\n", __LINE__, #what), fflush(stdout)))

static uint8_t spec[4 << 20];
static size_t size;

static void put(char what, const void *bytes, size_t n) {
    spec[size++] = (uint8_t)what;
    for (int i = 0; i < 4; i++) spec[size++] = (uint8_t)(n >> (8 * i));
    memcpy(spec + size, bytes, n);
    size += n;
}
static void text(char what, const char *s) { put(what, s, strlen(s)); }

static char ports[12][32];
static int port_count;
static const char *port(const char *name) {
    for (int i = 0; i < port_count; i++) if (!strncmp(ports[i], name, strlen(name)) && ports[i][strlen(name)] == '=') return ports[i] + strlen(name) + 1;
    return NULL;
}

static char address[200];
static const char *at(const char *scheme, const char *host, const char *name, const char *path) {
    snprintf(address, sizeof address, "%s://%s:%s%s", scheme, host, port(name), path);
    return address;
}

static void begin(const char *method, const char *url) {
    size = 0;
    text(BN_NET_METHOD, method);
    text(BN_NET_URL, url);
    text(BN_NET_PROXY, "");
}
static uint64_t go(void) { return bn_net_begin(spec, size); }

static uint8_t event[9 << 20];
static size_t event_size;
// The next event, 0 after `ms` milliseconds.
static int next(uint64_t id, double ms) {
    double until = now() + ms;
    while (!(event_size = bn_net_next(id))) {
        if (now() >= until) return 0;
#ifndef _WIN32
        struct pollfd p = {.fd = bn_net_signal(id), .events = POLLIN};
        int left = (int)(until - now()) + 1;
        if (p.fd >= 0) poll(&p, 1, left);
        else
#endif
        doze(1);
    }
    bn_net_read(id, event, event_size);
    event[event_size] = 0;
    return event[0];
}

static struct { int status, why, pieces; size_t size; uint64_t sent; bool reached, end; char head[70000], *body, words[600]; } got;

// Takes a whole answer.
static void take(uint64_t id) {
    static char body[9 << 20];
    memset(&got, 0, sizeof got);
    got.body = body;
    got.why = -1;
    body[0] = 0;
    for (int e; (e = next(id, 20000));) {
        const char *rest = (const char *)event + 1;
        if (e == BN_NET_REACHED) got.reached = true;
        if (e == BN_NET_SENT) memcpy(&got.sent, rest, 8);
        if (e == BN_NET_HEAD) {
            snprintf(got.head, sizeof got.head, "%s", rest);
            got.status = atoi(strchr(rest, ' ') + 1);
        }
        if (e == BN_NET_DATA && got.size + event_size < sizeof body) {
            memcpy(body + got.size, rest, event_size - 1);
            got.size += event_size - 1;
            body[got.size] = 0;
            got.pieces++;
        }
        if (e == BN_NET_FAILED) {
            got.why = event[1];
            snprintf(got.words, sizeof got.words, "%s", rest + 1);
        }
        if (e == BN_NET_END) got.end = true;
        if (e == BN_NET_END || e == BN_NET_FAILED) break;
    }
    bn_net_end(id);
}

static void get(const char *url) { begin("GET", url); take(go()); }
static const char *wants(const char *url) { get(url); return got.end ? got.body : got.words; }

static void requests(void) {
    get(at("http", "127.0.0.1", "HTTP", "/hello"));
    CHECK(got.end && got.status == 200 && !strcmp(got.body, "hello") && got.reached);
    CHECK(strstr(got.head, "X-Two: a\r\n") && strstr(got.head, "X-Two: b\r\n"));
    if (port("HTTP6")) CHECK(!strcmp(wants(at("http", "[::1]", "HTTP6", "/hello")), "hello"));
    get(at("http", "127.0.0.1", "HTTP", "/gone"));
    CHECK(got.end && got.status == 404 && !strcmp(got.body, "not here"));
    // A redirect is left to the app.
    get(at("http", "127.0.0.1", "HTTP", "/to"));
    CHECK(got.end && got.status == 302 && strstr(got.head, "Location: /hello"));
    CHECK(!strcmp(wants(at("http", "127.0.0.1", "HTTP", "/cookie")), "a=1"));
    begin("GET", at("http", "127.0.0.1", "HTTP", "/cookie"));
    put(BN_NET_COOKIES, "", 1);
    take(go());
    CHECK(!strcmp(got.body, "none"));
    bn_net_forget();
    CHECK(!strcmp(wants(at("http", "127.0.0.1", "HTTP", "/cookie")), "none"));
    if (!on_wine()) CHECK(!strcmp(wants(at("http", "127.0.0.1", "HTTP", "/packed")), "hello"));
    get(at("http", "127.0.0.1", "HTTP", "/drip"));
    CHECK(!strcmp(got.body, "0,1,2,3,4,") && got.pieces > 1);
    get(at("http", "127.0.0.1", "HTTP", "/big?5000000"));
    CHECK(got.end && got.size == 5000000);
    begin("HEAD", at("http", "127.0.0.1", "HTTP", "/hello"));
    take(go());
    CHECK(got.end && got.status == 200 && !got.size && strstr(got.head, "Content-Length: 5"));
}

static void bodies(const char *folder) {
    static char large[1 << 20];
    begin("POST", at("http", "127.0.0.1", "HTTP", "/echo"));
    text(BN_NET_HEADER, "X-Own: 1");
    text(BN_NET_HEADER, "Content-Type: text/csv");
    text(BN_NET_BYTES, "a,b");
    take(go());
    CHECK(got.end && strstr(got.body, "POST /echo\n") && strstr(got.body, "X-Own: 1\n") && strstr(got.body, "Content-Type: text/csv\n"));
    CHECK(strstr(got.body, "Content-Length: 3\n") && !strcmp(got.body + got.size - 3, "a,b") && got.sent == 3);
    begin("POST", at("http", "127.0.0.1", "HTTP", "/echo"));
    take(go());
    CHECK(got.end && strstr(got.body, "Content-Length: 0\n"));
    begin("DELETE", at("http", "127.0.0.1", "HTTP", "/echo"));
    take(go());
    CHECK(got.end && strstr(got.body, "DELETE /echo\n"));
    // Memory, a file, memory.
    char path[300];
    snprintf(path, sizeof path, "%s/ports", folder);
    begin("PUT", at("http", "127.0.0.1", "HTTP", "/echo"));
    text(BN_NET_BYTES, "<<");
    text(BN_NET_FILE, path);
    text(BN_NET_BYTES, ">>");
    take(go());
    CHECK(got.end && strstr(got.body, "<<HTTP=") && !strcmp(got.body + got.size - 2, ">>"));
    begin("PUT", at("http", "127.0.0.1", "HTTP", "/size"));
    put(BN_NET_BYTES, large, sizeof large);
    put(BN_NET_BYTES, large, sizeof large);
    take(go());
    CHECK(!strcmp(got.body, "2097152") && got.sent == 2097152);
    begin("PUT", at("http", "127.0.0.1", "HTTP", "/size"));
    text(BN_NET_FILE, "/no/such/file");
    take(go());
    CHECK(got.why == BN_NET_WHY_ASKED && strstr(got.words, "No such file"));
    // Piece by piece.
    begin("POST", at("http", "127.0.0.1", "HTTP", "/size"));
    text(BN_NET_OPEN, "");
    uint64_t id = go();
    for (int i = 0; i < 40; i++) {
        bn_net_write(id, (uint8_t *)large, 50000, BN_NET_DATA);
        if (i % 10 == 0) doze(20);
    }
    bn_net_finish(id, 0, (const uint8_t *)"", 0);
    take(id);
    CHECK(!strcmp(got.body, "2000000") && got.sent == 2000000);
}

static void troubles(void) {
    get(at("http", "127.0.0.1", "HTTP", "/cut"));
    CHECK(got.why == BN_NET_WHY_DROPPED);
    get("http://127.0.0.1:1/");
    CHECK(got.why == BN_NET_WHY_REFUSED || got.why == BN_NET_WHY_CONNECT);
    get("http://nowhere.invalid/");
    CHECK(got.why == BN_NET_WHY_NAME);
    // A call that is ended closes its connection, whether it waits or is flooded.
    int before = atoi(wants(at("http", "127.0.0.1", "HTTP", "/count")));
    begin("GET", at("http", "127.0.0.1", "HTTP", "/silent"));
    uint64_t a = go();
    begin("GET", at("http", "127.0.0.1", "HTTP", "/endless"));
    uint64_t b = go();
    doze(300);
    // Nobody took anything of the flood, so it had to stop at a bound. It goes on as soon as this takes
    // some, so a little more than the bound may come.
    size_t held = 0;
    while (next(b, 0) && held < (16u << 20)) held += event_size;
    CHECK(held > 100000 && held < (16u << 20));
    int e = 0;
    for (int i = 0; i < 100 && e != BN_NET_DATA; i++) e = next(b, 100);
    CHECK(e == BN_NET_DATA);
    bn_net_end(a);
    bn_net_end(b);
    int after = 0;
    for (int i = 0; i < 100 && after < before + 2 - on_wine(); i++) doze(20), after = atoi(wants(at("http", "127.0.0.1", "HTTP", "/count")));
    CHECK(after == before + 2 - on_wine());
    // Many that end at once.
    for (int i = 0; i < 100; i++) {
        begin("GET", at("http", "127.0.0.1", "HTTP", i % 3 ? "/big?200000" : "/silent"));
        a = go();
        if (i % 2) next(a, i % 7);
        bn_net_end(a);
    }
    CHECK(!strcmp(wants(at("http", "127.0.0.1", "HTTP", "/hello")), "hello"));
}

static void tls(bool trusted) {
    if (!trusted) {
        get(at("https", "localhost", "TLS", "/tls"));
        CHECK(got.why == BN_NET_WHY_TLS);
        return;
    }
    CHECK(!strcmp(wants(at("https", "localhost", "TLS", "/tls")), "TLSv1.3"));
    CHECK(!strcmp(wants(at("https", "localhost", "TLS12", "/tls")), "TLSv1.2"));
    get(at("https", "localhost", "WRONG", "/tls"));
    CHECK(got.why == BN_NET_WHY_TLS && got.words[0]);
}

static void proxy(bool trusted) {
    char way[60], through[80];
    snprintf(way, sizeof way, "http://127.0.0.1:%s", port("PROXY"));
    size = 0;
    text(BN_NET_URL, at("http", "127.0.0.1", "HTTP", "/hello"));
    text(BN_NET_PROXY, way);
    take(go());
    CHECK(got.end && !strcmp(got.body, "hello"));
    snprintf(through, sizeof through, "127.0.0.1:%s", port("HTTP"));
    CHECK(strstr(wants(at("http", "127.0.0.1", "HTTP", "/proxied")), through));
    if (trusted) {
        size = 0;
        text(BN_NET_URL, at("https", "localhost", "TLS", "/tls"));
        text(BN_NET_PROXY, way);
        take(go());
        CHECK(got.end && !strcmp(got.body, "TLSv1.3"));
        snprintf(through, sizeof through, "localhost:%s", port("TLS"));
        CHECK(strstr(wants(at("http", "127.0.0.1", "HTTP", "/proxied")), through));
        size = 0;
        text(BN_NET_URL, "https://no.invalid/");
        text(BN_NET_PROXY, way);
        take(go());
        CHECK(got.why == BN_NET_WHY_PROXY);
    }
}

static void lines(void) {
    begin("GET", at("http", "127.0.0.1", "LINES", "/"));
    put(BN_NET_KIND, "\1", 1);
    uint64_t id = go();
    CHECK(next(id, 5000) == BN_NET_REACHED);
    bn_net_write(id, (const uint8_t *)"one\n", 4, BN_NET_DATA);
    char all[100] = "";
    int e;
    bool done = false;
    while ((e = next(id, 3000)) && e != BN_NET_END) {
        if (e == BN_NET_DATA) strcat(all, (char *)event + 1);
        if (!strcmp(all, "one\n") && !done) done = true, bn_net_finish(id, 0, (const uint8_t *)"", 0);
    }
    CHECK(e == BN_NET_END && !strcmp(all, "one\nbye"));
    bn_net_end(id);
    begin("GET", "http://127.0.0.1:1/");
    put(BN_NET_KIND, "\1", 1);
    take(go());
    CHECK(got.why == BN_NET_WHY_REFUSED);
}

#ifndef _WIN32
#include <fcntl.h>
#include <sys/socket.h>
// Whether a program that is started now would get one of the connections.
static bool connections_leak(void) {
    for (int fd = 3; fd < 512; fd++) {
        struct sockaddr_storage a;
        socklen_t n = sizeof a;
        if (!getpeername(fd, (struct sockaddr *)&a, &n) && a.ss_family != AF_UNIX && !(fcntl(fd, F_GETFD) & FD_CLOEXEC)) return true;
    }
    return false;
}
#endif

// What is written to a call that is over does not pile up, and says so.
static void ended(void) {
    begin("GET", at("http", "127.0.0.1", "HTTP", "/cut"));
    put(BN_NET_KIND, "\1", 1);
    uint64_t id = go();
    CHECK(next(id, 5000) == BN_NET_REACHED);
#ifndef _WIN32
    CHECK(!connections_leak());
#endif
    CHECK(bn_net_write(id, (const uint8_t *)"GET /cut HTTP/1.0\r\n\r\n", 21, BN_NET_DATA) == 21);
    int e;
    while ((e = next(id, 5000)) == BN_NET_SENT || e == BN_NET_DATA) {}
    CHECK(e == BN_NET_END || e == BN_NET_FAILED);
    CHECK(bn_net_write(id, (const uint8_t *)"x", 1, BN_NET_DATA) == UINT64_MAX && bn_net_write(id, NULL, 0, BN_NET_DATA) == UINT64_MAX);
    bn_net_end(id);
}

#ifdef _WIN32
// Only here does the host speak the protocol itself.
static int skip_sent(uint64_t id) {
    int e;
    while ((e = next(id, 5000)) == BN_NET_SENT || e == BN_NET_REACHED) {}
    return e;
}

static void sockets(void) {
    static uint8_t large[100000];
    begin("GET", at("ws", "127.0.0.1", "HTTP", "/ws"));
    put(BN_NET_KIND, "\2", 1);
    text(BN_NET_HEADER, "Sec-WebSocket-Protocol: v1, v2");
    uint64_t id = go();
    CHECK(skip_sent(id) == BN_NET_HEAD && strstr((char *)event + 1, " 101 ") && strstr((char *)event + 1, "Sec-WebSocket-Protocol: v1"));
    bn_net_write(id, (const uint8_t *)"hi", 2, BN_NET_TEXT);
    bn_net_write(id, (const uint8_t *)"\0\xff", 2, BN_NET_BINARY);
    bn_net_write(id, large, sizeof large, BN_NET_BINARY);
    CHECK(skip_sent(id) == BN_NET_TEXT && !strcmp((char *)event + 1, "hi"));
    CHECK(skip_sent(id) == BN_NET_BINARY && event_size == 3 && event[2] == 255);
    CHECK(skip_sent(id) == BN_NET_BINARY && !strcmp((char *)event + 1, "100000"));
    bn_net_finish(id, 3001, (const uint8_t *)"done", 4);
    CHECK(skip_sent(id) == BN_NET_CLOSED && event[1] + event[2] * 256 == 3001 && !strcmp((char *)event + 3, "done"));
    bn_net_end(id);
    begin("GET", at("ws", "127.0.0.1", "HTTP", "/ws"));
    put(BN_NET_KIND, "\2", 1);
    id = go();
    CHECK(skip_sent(id) == BN_NET_HEAD);
    bn_net_write(id, (const uint8_t *)"close", 5, BN_NET_TEXT);
    CHECK(skip_sent(id) == BN_NET_CLOSED && event[1] + event[2] * 256 == 4001 && !strcmp((char *)event + 3, "bye"));
    bn_net_end(id);
    begin("GET", at("ws", "127.0.0.1", "HTTP", "/hello"));
    put(BN_NET_KIND, "\2", 1);
    id = go();
    CHECK(skip_sent(id) == BN_NET_HEAD && strstr((char *)event + 1, " 200 "));
    bn_net_end(id);
}
#endif

int main(int n, char **args) {
    char path[300];
    if (n < 2) return 2;
    snprintf(path, sizeof path, "%s/ports", args[1]);
    FILE *f = fopen(path, "r");
    if (!f) return 2;
    while (port_count < 12 && fgets(ports[port_count], 32, f)) ports[port_count][strcspn(ports[port_count], "\r\n")] = 0, port_count++;
    fclose(f);
    // The certificate of the server counts only where `SSL_CERT_FILE` can say so.
#ifdef _WIN32
    bool trusted = false;
#else
    bool trusted = getenv("SSL_CERT_FILE") != NULL;
#endif
    if (n > 2) {
        for (int i = 0; i < 3; i++) begin("GET", at("https", "localhost", "TLS", "/big?3000000")), go();
        doze(atoi(args[2]));
        return 0;
    }
#define RUN(what) (printf("%s\n", #what), fflush(stdout), what)
    RUN(requests());
    RUN(bodies(args[1]));
    RUN(troubles());
    RUN(tls(trusted));
    RUN(proxy(trusted));
    RUN(lines());
    RUN(ended());
#ifdef _WIN32
    RUN(sockets());
#endif
    printf("%d checks passed, %d failed\n", passed, failed);
    return failed ? 1 : 0;
}
