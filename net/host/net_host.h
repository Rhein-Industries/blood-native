// The network behind the package `net`: what curl.c (Linux, macOS) and winhttp.c (Windows) implement.
//
// One thread of its own does all calls. Any thread may use these functions; for one call, one thread
// at a time takes its events. Nothing here waits for the network.
#ifndef BN_NET_HOST_H
#define BN_NET_HOST_H

#include <stddef.h>
#include <stdint.h>

// ---- what a call is to do ----
// `spec` holds fields, each a letter, its length as 4 bytes (little-endian) and its bytes.
enum {
    BN_NET_KIND = 'K',     // one byte: 0 a request, 1 a connection for bytes, 2 a WebSocket
    BN_NET_METHOD = 'M',
    BN_NET_URL = 'U',      // http or https, without user and fragment
    BN_NET_HEADER = 'H',   // Name: value
    BN_NET_BYTES = 'B',    // the next part of the body
    BN_NET_FILE = 'F',     // the same, from a file: its path
    BN_NET_OPEN = 'O',     // more of the body follows with bn_net_write, until bn_net_finish
    BN_NET_CONNECT = 'T',  // how long connecting may take, in milliseconds, as text
    BN_NET_PROXY = 'P',    // the address of a proxy, or empty for none; without it, that of the system
    BN_NET_COOKIES = 'C',  // one byte: 0 neither sends nor keeps cookies
    BN_NET_MOST = 'L',     // how large a message of a WebSocket may be, in bytes, as text
    BN_NET_UNPACK = 'Z',   // one byte: 0 leaves a compressed answer as it is
};

// ---- events ----
// Each is one of these bytes and what follows it.
enum {
    BN_NET_REACHED = 1,  // connected
    BN_NET_SENT = 2,     // 8 bytes: how much of the body went out so far, 8 bytes: of how much, or all bits
    BN_NET_HEAD = 3,     // the status line and the headers, lines that end with \r\n
    BN_NET_DATA = 4,
    BN_NET_END = 5,      // the last event, unless there was BN_NET_FAILED
    BN_NET_FAILED = 6,   // a BN_NET_WHY_* and words, the last event
    BN_NET_TEXT = 7,     // a message of a WebSocket; only a host that speaks its protocol sends these
    BN_NET_BINARY = 8,
    BN_NET_CLOSED = 9,   // 2 bytes: the code of the close frame, and its reason
};

enum {
    BN_NET_WHY_OTHER = 0,
    BN_NET_WHY_NAME = 1,     // no such host
    BN_NET_WHY_CONNECT = 2,
    BN_NET_WHY_REFUSED = 3,
    BN_NET_WHY_TLS = 4,
    BN_NET_WHY_TIME = 5,
    BN_NET_WHY_DROPPED = 6,
    BN_NET_WHY_ASKED = 7,    // the call itself is not possible: an address, a file
    BN_NET_WHY_MISSING = 8,  // this system has no network library
    BN_NET_WHY_PROXY = 9,
    BN_NET_WHY_LARGE = 10,   // a message over BN_NET_MOST. The words are that number
    BN_NET_WHY_PROTOCOL = 11, // what the server says is no HTTP
};

// Begins a call and returns its number, never 0. What fails comes as an event.
uint64_t bn_net_begin(const uint8_t *spec, size_t size);
// Can be read while an event waits. -1 if this host has no such thing: then ask now and then.
int32_t bn_net_signal(uint64_t call);
// The size of the next event, 0 if none waits.
size_t bn_net_next(uint64_t call);
// Takes the next event. `size` is what bn_net_next returned.
void bn_net_read(uint64_t call, uint8_t *out, size_t size);
// Hands over more of the body, or bytes for a connection. `kind`: BN_NET_DATA, or for a WebSocket whose
// protocol the host speaks BN_NET_TEXT or BN_NET_BINARY. Returns how many bytes wait to go out,
// or all bits once the call is over: then nothing goes out any more.
uint64_t bn_net_write(uint64_t call, const uint8_t *bytes, size_t size, uint32_t kind);
// Nothing more is written. For a WebSocket as above, `code` and the reason go into its close frame.
void bn_net_finish(uint64_t call, uint32_t code, const uint8_t *reason, size_t size);
// Forgets a call. If it still runs, its connection closes. Once for each call.
void bn_net_end(uint64_t call);
// Forgets all cookies.
void bn_net_forget(void);

#endif
