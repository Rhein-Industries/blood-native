/* Change buffers that the test program makes itself. */
#include "replay.h"

static struct { uint8_t *p; size_t len, cap; } out;

static void put(const void *from, size_t n) {
    if (out.len + n > out.cap) {
        out.cap = 2 * (out.len + n) + 256;
        out.p = realloc(out.p, out.cap);
        if (!out.p) exit(2);
    }
    if (n) memcpy(out.p + out.len, from, n);
    out.len += n;
}
void put8(uint32_t x) { uint8_t b = (uint8_t)x; put(&b, 1); }
void put16(uint32_t x) { uint16_t b = (uint16_t)x; put(&b, 2); }
void put32(uint32_t x) { put(&x, 4); }
void put64(uint64_t x) { put(&x, 8); }
void putf(double x) { float f = (float)x; put(&f, 4); }
void putd(double x) { put(&x, 8); }
void puts_(const char *s) { put32((uint32_t)strlen(s)); put(s, strlen(s)); }
size_t made(void) { return out.len; }
uint8_t *made_bytes(void) { return out.p; }

static size_t op_at; /* where the last operation says how long it is, or 0 */

void restart_at(size_t len) { out.len = len; op_at = 0; }
static void close_op(void) { if (op_at) close_part(op_at); op_at = 0; }

void begin(void) { out.len = 0; op_at = 0; put32(BN_WIRE_VERSION); }

/* A read past the end hits memory that cannot be read, and the program ends. */
uint32_t apply_part(size_t len) {
    static uint8_t *room;
    static size_t size;
    if (len > size) {
        if (room) VirtualFree(room, 0, MEM_RELEASE);
        size = (len + 0x100000) & ~(size_t)0xffff;
        room = VirtualAlloc(NULL, size + 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        DWORD was;
        if (!room || !VirtualProtect(room + size, 0x1000, PAGE_NOACCESS, &was)) exit(2);
    }
    if (len) memcpy(room + size - len, out.p, len);
    return bn_apply(room ? room + size - len : out.p, len);
}
uint32_t end(void) { close_op(); put8(BN_OP_END); return apply_part(out.len); }

size_t open_part(void) { put32(0); return out.len; }
void close_part(size_t at) {
    uint32_t n = (uint32_t)(out.len - at);
    memcpy(out.p + at - 4, &n, 4);
}

void command(uint32_t code) { close_op(); put8(code); op_at = open_part(); }
void op(uint32_t code, uint64_t id) { command(code); put64(id); }
void frame(uint64_t id, double x, double y, double w, double h) {
    op(BN_OP_FRAME, id);
    putf(x); putf(y); putf(w); putf(h);
    for (int i = 0; i < 4; i++) putf(0);
}
void create(uint64_t id, uint64_t parent, uint64_t after, uint32_t kind, uint32_t layer) {
    op(BN_OP_CREATE, id);
    put64(parent); put64(after); put8(kind); put32(layer); put8(0);
    frame(id, 10, 10, 200, 120);
}
void ground(uint64_t id, uint32_t color) { op(BN_OP_LOOK, id); put32(1); put32(color); }
void wants(uint64_t id, uint32_t w) { op(BN_OP_WANTS, id); put32(w); }
void style(uint32_t color, double size) {
    put32(color); putf(size); put16(0); put8(0); putf(0); putf(0); put8(0); put8(0); put32(0); puts_("");
}
void label(uint64_t id, const char *text, const char *link) {
    op(BN_OP_CONTENT, id);
    size_t at = open_part();
    put8(0); put32(0); put8(0); put8(1); put32(link ? 2 : 1);
    if (link) { puts_("Read "); puts_(""); style(0x202020ff, 14); }
    puts_(text); puts_(link ? link : ""); style(0x202020ff, 14);
    close_part(at);
}
void field(uint64_t id, BOOL many, const char *text) {
    op(BN_OP_CONTENT, id);
    size_t at = open_part();
    put8(0); put8(0); put8(many ? 1 : 0); put8(0); put32(0); put32(0x888888ff);
    style(0, 0);
    puts_("hint"); puts_(text);
    close_part(at);
}
void control(uint64_t id, uint32_t kind, double value, const char *text) {
    op(BN_OP_CONTENT, id);
    size_t at = open_part();
    put8(kind); putd(value); putd(0); putd(1); puts_(text);
    close_part(at);
}
static void put_str(BnStr s) { put32(s.len); for (uint32_t i = 0; i < s.len; i++) put8((uint8_t)s.p[i]); }
void access_of(uint64_t id, const BnAccess *a) {
    op(BN_OP_ACCESS, id);
    put8(a->role);
    put32((a->disabled ? 1u : 0u) | (a->hidden ? 2u : 0u) | (a->read_only ? 4u : 0u) | (a->required ? 8u : 0u) | (a->invalid ? 16u : 0u) | (a->busy ? 32u : 0u)
        | (a->orientation == 1 ? 64u : a->orientation == 2 ? 128u : 0u) | 0x300u | (a->ranged ? 1024u : 0u) | 2048u
        | (a->skipped ? 0x1000u : 0u) | (a->one ? 0x2000u : 0u) | (a->live ? 0x4000u : 0u) | (a->current ? 0x8000u : 0u) | (a->popup ? 0x10000u : 0u)
        | (a->description.len ? 0x20000u : 0u) | (a->n_actions ? 0x40000u : 0u) | (a->test_id.len ? 0x80000u : 0u));
    put8(a->checked); put8(a->selected); put8(a->expanded); put8(a->pressed);
    put_str(a->label); put_str(a->hint); put_str(a->value);
    put32(a->level); put32(a->position); put32(a->count);
    if (a->ranged) { putd(a->now); putd(a->min); putd(a->max); }
    put64(a->described_by); put64(a->controls); put64(a->active);
    if (a->live) put8(a->live);
    if (a->current) put8(a->current);
    if (a->popup) put8(a->popup);
    if (a->description.len) put_str(a->description);
    if (a->n_actions) { put16(a->n_actions); for (const uint8_t *p = a->actions.p; p < a->actions.end; p++) put8(*p); }
    if (a->test_id.len) put_str(a->test_id);
}
void name(uint64_t id, const char *text) {
    BnAccess a;
    memset(&a, 0, sizeof a);
    a.label.p = text;
    a.label.len = (uint32_t)strlen(text);
    access_of(id, &a);
}
void remove_all(void) {
    begin();
    for (BnView *v = bn_host.stage->first; v; v = v->next) op(BN_OP_REMOVE, v->id);
    end();
    said(0);
}
