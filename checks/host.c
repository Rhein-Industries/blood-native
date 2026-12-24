/* Drives the GTK host without the core: buffers that are cut short or make no sense, views that go
 * away while something happens to them, what a real mouse and keyboard bring about, what is on the
 * screen, calls after the end, and memory over many updates.
 * checks/host.sh builds this with the sanitizers and runs it. */
#include "../desktop/host/gtk_host.h"
#include <dlfcn.h>
#include <gdk/x11/gdkx.h>
#include <malloc.h>
#include <math.h>
#include <stdio.h>

static int failed, passed;

static void check(gboolean ok, const char *name) {
    if (ok) passed++; else failed++;
    fprintf(stderr, "%s  %s (%.0f ms)\n", ok ? "ok  " : "FAIL", name, bn_now());
}

/* Complaints of GTK count as failures. GSK complains about views that are too large to draw, which
 * the numbers here ask for. */
static int complaints;

static GLogWriterOutput on_log(GLogLevelFlags level, const GLogField *fields, gsize n, gpointer data) {
    (void)data;
    const char *domain = NULL, *text = "";
    for (gsize i = 0; i < n; i++) {
        if (strcmp(fields[i].key, "GLIB_DOMAIN") == 0) domain = fields[i].value;
        if (strcmp(fields[i].key, "MESSAGE") == 0) text = fields[i].value;
    }
    if (!(level & (G_LOG_LEVEL_WARNING | G_LOG_LEVEL_CRITICAL | G_LOG_LEVEL_ERROR)) || !domain || strcmp(domain, "Gsk") == 0) return G_LOG_WRITER_HANDLED;
    /* Lines far lower than their letters, which GTK mentions and then shows as asked. */
    if (strstr(text, "reported baselines")) return G_LOG_WRITER_HANDLED;
    if (complaints++ < 10) fprintf(stderr, "      %s: %s\n", domain, text);
    if (g_getenv("BN_TRAP")) G_BREAKPOINT();
    return G_LOG_WRITER_HANDLED;
}

/* ---- buffers ---- */

static GByteArray *out;
static GRand *dice;

static void raw(const void *p, guint n) { g_byte_array_append(out, p, n); }
static void u8(uint8_t x) { raw(&x, 1); }
static void u16(uint16_t x) { raw(&x, 2); }
static void u32(uint32_t x) { raw(&x, 4); }
static void u64(uint64_t x) { raw(&x, 8); }
static void f32(float x) { raw(&x, 4); }
static void f64(double x) { raw(&x, 8); }
static void str(const char *s) { u32((uint32_t)strlen(s)); raw(s, (guint)strlen(s)); }

static void begin(void) { g_byte_array_set_size(out, 0); u32(BN_WIRE_VERSION); }
/* Applies a copy of exactly `len` bytes, so that the sanitizer sees any read past them. */
static uint32_t send(guint len) {
    uint8_t *p = malloc(len ? len : 1);
    if (len) memcpy(p, out->data, len);
    uint32_t r = bn_apply(p, len);
    free(p);
    return r;
}
static uint32_t end(void) { u8(BN_OP_END); return send(out->len); }

static uint32_t roll(uint32_t n) { return (uint32_t)g_rand_int_range(dice, 0, (gint32)n); }
static gboolean one_in(uint32_t n) { return roll(n) == 0; }

static gboolean quick; /* leaves out what takes long to draw */

/* Mostly sizes that occur, now and then ones that do not. */
static float number(void) {
    static const float odd[] = {0, -1, 0.5f, 1e6f, -1e6f, 1e30f, -1e30f, 1e-30f, NAN, INFINITY, -INFINITY};
    return !quick && one_in(20) ? odd[roll(G_N_ELEMENTS(odd))] : (float)g_rand_double_range(dice, 0, 300);
}
static const char *words(void) {
    static const char *const all[] = {"", "x", "Hello", "several words that need more than one line", "Gr\xc3\xbc\xc3\x9f\x65", "\xd7\xa9\xd7\x9c\xd7\x95\xd7\x9d", "a\nb\nc", "\xf0\x9f\x98\x80", "broken \xff\xc3 bytes", "<b>&amp;</b>", "\"; } * { color: red"};
    return all[roll(G_N_ELEMENTS(all))];
}

static void style(void) {
    u32(roll(2) ? g_rand_int(dice) : 0); f32(one_in(2) ? 0 : number()); u16((uint16_t)(roll(3) * 400)); u8((uint8_t)roll(2));
    f32(one_in(2) ? 0 : number()); f32(one_in(3) ? number() : 0); u8((uint8_t)roll(5)); u8((uint8_t)roll(6)); u32(one_in(4) ? g_rand_int(dice) : 0);
    static const char *const families[] = {"", "Serif", "monospace, \"No Such Font\"", "a;b{c}\\"};
    str(families[roll(4)]);
}

static void stops(void) {
    uint32_t n = roll(5);
    u16((uint16_t)n);
    for (uint32_t i = 0; i < n; i++) { u32(g_rand_int(dice)); f32(one_in(8) ? number() : (float)i / 4); }
}

static void look(void) {
    uint32_t f = g_rand_int(dice) & 0x3fff;
    if (!one_in(6)) f &= ~2048u; /* mostly to be seen */
    if (quick || !one_in(8)) f &= ~512u; /* a blur takes long to draw */
    u32(f);
    if (f & 1) u32(g_rand_int(dice));
    if (f & 2) { uint32_t n = roll(3); u16((uint16_t)n); while (n--) { u8((uint8_t)roll(4)); f32(number()); f32(0.5f); f32(number()); u8((uint8_t)roll(2)); stops(); } }
    if (f & 4) for (int i = 0; i < 4; i++) f32(number());
    if (f & 8) { u8((uint8_t)roll(5)); for (int i = 0; i < 4; i++) f32((float)roll(9)); for (int i = 0; i < 4; i++) u32(g_rand_int(dice)); }
    if (f & 16) { uint32_t n = roll(4); u16((uint16_t)n); while (n--) { for (int i = 0; i < 4; i++) f32(!quick && one_in(50) ? number() : (float)roll(12)); u32(g_rand_int(dice)); u8((uint8_t)roll(2)); } }
    if (f & 32) { u8((uint8_t)roll(4)); f32((float)roll(4)); f32((float)roll(4)); u32(g_rand_int(dice)); }
    if (f & 64) f32(one_in(9) ? number() : 0.5f);
    if (f & 256) { for (int i = 0; i < 9; i++) f32(i == 2 || i == 3 ? (float)roll(3) : number()); }
    if (f & 512) f32(one_in(9) ? number() : 2);
    if (f & 1024) u8((uint8_t)roll(30));
    if (f & 8192) { f32(one_in(5) ? number() : 30); f32((float)roll(20)); u32(g_rand_int(dice) & 31); f32(0.4f); f32(0); f32(0.2f); f32(1); }
}

static void drawing(void) {
    uint32_t n = roll(40);
    u32(n);
    while (n--) {
        static const uint8_t numbers[] = {[3] = 2, [4] = 2, [5] = 1, [6] = 6, [11] = 4, [12] = 4, [13] = 4, [16] = 1, [19] = 1, [21] = 1, [40] = 2, [41] = 2, [42] = 4, [43] = 6, [45] = 5, [47] = 4, [48] = 8};
        static const uint8_t ops[] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 40, 41, 42, 43, 44, 45, 46, 47, 48, 49};
        uint8_t op = ops[roll(G_N_ELEMENTS(ops))];
        u8(op);
        if (op == 8 || op == 10 || op == 17 || op == 18 || op == 22) { u8((uint8_t)roll(30)); continue; }
        if (op == 14 || op == 15) {
            uint8_t kind = (uint8_t)roll(4);
            u8(kind);
            if (!kind) { u32(g_rand_int(dice)); continue; }
            for (int i = 0; i < (kind == 1 ? 4 : kind == 2 ? 6 : 3); i++) f32(number());
            stops();
            continue;
        }
        if (op == 20) { f32(number()); uint32_t k = roll(4); u16((uint16_t)k); while (k--) f32(number()); continue; }
        if (op == 23) { f32(2); f32(2); f32((float)roll(12)); u32(g_rand_int(dice)); continue; }
        if (op == 24) { style(); continue; }
        if (op == 25) { u8((uint8_t)roll(4)); u8((uint8_t)roll(5)); continue; }
        if (op == 26) { f32(number()); f32(number()); f32(one_in(2) ? number() : 0); u8((uint8_t)roll(2)); str(words()); continue; }
        if (op == 27) { for (int i = 0; i < 8; i++) f32(number()); str("/nowhere.png"); continue; }
        if (op == 44) { for (int i = 0; i < 5; i++) f32(number()); u8((uint8_t)roll(2)); continue; }
        if (op == 46) { for (int i = 0; i < 7; i++) f32(number()); u8((uint8_t)roll(2)); continue; }
        if (op < G_N_ELEMENTS(numbers)) for (int i = 0; i < numbers[op]; i++) f32(number());
    }
}

/* A red point as a picture inside its address. */
#define DOT "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR42mP8z8DwHwAFBQIAX8jx0gAAAABJRU5ErkJggg=="

static void content(uint32_t kind) {
    GByteArray *whole = out;
    out = g_byte_array_new();
    switch (kind) {
    case BN_KIND_TEXT: {
        uint32_t n = roll(4);
        u8((uint8_t)roll(5)); u32(roll(4)); u8(one_in(4)); u8((uint8_t)roll(2)); u32(n);
        while (n--) { str(words()); str(one_in(4) ? "https://example.org/" : ""); style(); }
        break;
    }
    case BN_KIND_IMAGE: u8((uint8_t)roll(6)); u32(one_in(3) ? g_rand_int(dice) : 0); f32((float)roll(3)); str(one_in(2) ? DOT : one_in(2) ? "data:broken" : "/nowhere.png"); break;
    case BN_KIND_SCROLL: u8((uint8_t)roll(2)); u8((uint8_t)roll(2)); u8((uint8_t)roll(2)); break;
    case BN_KIND_INPUT: u8((uint8_t)roll(9)); u8((uint8_t)roll(5)); u8((uint8_t)roll(2)); u8(one_in(5)); u32(one_in(3) ? roll(9) : 0); u32(g_rand_int(dice)); style(); str(words()); str(words()); break;
    case BN_KIND_CANVAS: drawing(); break;
    case BN_KIND_CONTROL: {
        double v = one_in(9) ? (double)number() : g_rand_double(dice);
        u8((uint8_t)roll(7)); f64(v); f64(one_in(9) ? (double)number() : 0); f64(one_in(9) ? (double)number() : 1); str(words());
        break;
    }
    default: break;
    }
    GByteArray *part = out;
    out = whole;
    u32(part->len);
    raw(part->data, part->len);
    g_byte_array_unref(part);
}

static void access_of(void) {
    uint32_t f = one_in(3) ? g_rand_int(dice) & 0xfff : 0;
    u8((uint8_t)roll(52)); u32(f);
    for (int i = 0; i < 4; i++) u8((uint8_t)roll(4));
    str(words()); str(words()); str(words());
    if (f & 256) u32(roll(7));
    if (f & 512) { u32(roll(20)); u32(roll(20)); }
    if (f & 1024) for (int i = 0; i < 3; i++) f64(number());
    if (f & 2048) for (int i = 0; i < 3; i++) u64(roll(60));
}

enum { NODES = 60 };
static uint32_t kinds[NODES]; /* what the last buffer said a node is */

static void change(void) {
    uint64_t id = roll(NODES);
    switch (roll(20)) {
    case 0: case 1: case 2: case 3: {
        uint32_t kind = one_in(2) ? BN_KIND_VIEW : roll(one_in(20) ? 9 : 7);
        kinds[id] = kind;
        u8(BN_OP_CREATE); u64(id); u64(one_in(3) ? 0 : roll(NODES)); u64(one_in(2) ? 0 : roll(NODES)); u8((uint8_t)kind); u32(one_in(6) ? roll(3) : 0); u8((uint8_t)roll(50));
        break;
    }
    case 4: u8(BN_OP_REMOVE); u64(id); break;
    case 5: u8(BN_OP_MOVE); u64(id); u64(roll(NODES)); break;
    case 6: case 7: case 8: u8(BN_OP_FRAME); u64(id); for (int i = 0; i < 4; i++) f32(number()); for (int i = 0; i < 4; i++) f32((float)roll(9)); break;
    case 9: case 10: u8(BN_OP_LOOK); u64(id); look(); break;
    case 11: case 12: case 13: u8(BN_OP_CONTENT); u64(id); content(one_in(30) ? roll(8) : kinds[id]); break;
    case 14: case 15: u8(BN_OP_WANTS); u64(id); u32(g_rand_int(dice) & (one_in(5) ? 0x7fffff : 0xfff)); break;
    case 16: u8(BN_OP_ACCESS); u64(id); access_of(); break;
    case 17: u8(BN_OP_EXTENT); u64(id); f32(number() * 5); f32(number() * 5); break;
    case 18:
        switch (roll(7)) {
        case 0: u8(BN_OP_FOCUS); u64(id); break;
        case 1: u8(BN_OP_BLUR); break;
        case 2: u8(BN_OP_REVEAL); u64(id); break;
        case 3: u8(BN_OP_SCROLL_TO); u64(id); f32(number()); f32(number()); u8((uint8_t)roll(2)); break;
        case 4: u8(BN_OP_SELECT); u64(id); u64(roll(9)); u64(one_in(4) ? G_MAXUINT64 : roll(9)); break;
        case 5: u8(BN_OP_PASTE); u64(id); break;
        case 6: u8(BN_OP_TYPE_AT); u64(id); for (int i = 0; i < 4; i++) f32(number()); break;
        }
        break;
    default:
        if (one_in(4)) { u8(BN_OP_TITLE); str(words()); }
        else if (one_in(20)) { u8(BN_OP_RESIZE); f32(100 + (float)roll(400)); f32(100 + (float)roll(400)); }
        else if (one_in(10)) { u8(BN_OP_COPY); str(words()); }
    }
}

/* ---- what the host does with them ---- */

static int drain(double ms) {
    int n = 0;
    uint8_t head[BN_EVENT_HEAD];
    while (bn_next(n ? 0 : ms)) { bn_read(head, sizeof head); n++; }
    return n;
}

static void poke(void) {
    static const uint32_t what[] = {BN_EV_PRESS, BN_EV_TEXT, BN_EV_NUMBER, BN_EV_FOCUS, BN_EV_SCROLL, BN_EV_HOVER, BN_EV_LINK, BN_PROBE_COMPOSE};
    static const char *const keys[] = {"Tab", "Enter", " ", "Escape", "a", "ArrowDown", "ContextMenu"};
    if (one_in(3)) { const char *k = keys[roll(G_N_ELEMENTS(keys))]; bn_probe(BN_EV_KEY, 0, one_in(3), 0, (const uint8_t *)k, strlen(k)); return; }
    const char *t = one_in(2) ? "" : words();
    bn_probe(what[roll(G_N_ELEMENTS(what))], roll(NODES), one_in(2), (double)roll(200), (const uint8_t *)t, strlen(t));
}

static void random_updates(uint32_t seeds, uint32_t updates) {
    int unread = 0;
    for (uint32_t s = 0; s < seeds; s++) {
        g_rand_set_seed(dice, s);
        for (uint32_t i = 0; i < updates; i++) {
            begin();
            for (uint32_t n = roll(30); n; n--) change();
            if (!end()) unread++;
            for (uint32_t n = roll(4); n; n--) poke();
            if (one_in(30)) drain(one_in(4) ? 15 : 0);
        }
        begin();
        for (uint64_t id = 0; id < NODES; id++) { u8(BN_OP_REMOVE); u64(id); }
        end();
        drain(0);
    }
    check(unread == 0, "random changes are read to their end");
    check(bn_probe_dump(NULL, 0) == 0, "and nothing is left when all is removed");
}

static void cut_short(void) {
    int wrong = 0, cuts = 0;
    for (uint32_t s = 0; s < 6; s++) {
        g_rand_set_seed(dice, 1000 + s);
        begin();
        for (int n = 0; n < 40; n++) change();
        u8(BN_OP_END);
        guint len = out->len;
        /* A shorter one may only pass if it happens to end with an operation that is the end. */
        for (guint k = 0; k < len; k += 1 + roll(3)) { if (send(k)) wrong++; cuts++; }
        if (!send(len)) wrong++;
        drain(0);
    }
    check(cuts > 1000 && wrong == 0, "a buffer that is cut short is refused");
}

static void broken_bytes(uint32_t buffers) {
    for (uint32_t i = 0; i < buffers; i++) {
        g_rand_set_seed(dice, 5000 + i);
        begin();
        if (one_in(4)) {
            for (uint32_t n = roll(400); n; n--) u8((uint8_t)roll(one_in(2) ? 256 : 32));
        } else {
            for (int n = 0; n < 12; n++) change();
            for (uint32_t n = 1 + roll(6); n; n--) out->data[4 + roll(out->len - 4)] = (uint8_t)roll(256);
        }
        end();
        if (one_in(40)) drain(5);
    }
    /* Views with numbers that nobody knows are left now. */
    bn_close();
    check(bn_open((const uint8_t *)"Host", 4, 500, 400), "broken bytes do no harm");
    g_byte_array_set_size(out, 0);
    u32(BN_WIRE_VERSION + 1);
    check(!end(), "another version is refused");
    uint8_t few[3] = {1, 2, 3};
    double got[3];
    for (uint32_t k = 0; k < 9; k++) for (guint n = 0; n < 4; n++) bn_measure(k, few, n, NAN, -1, INFINITY, got, 3);
    g_rand_set_seed(dice, 9);
    for (uint32_t i = 0; i < 2000; i++) {
        uint32_t kind = roll(8);
        g_byte_array_set_size(out, 0);
        content(kind);
        guint len = one_in(2) ? out->len - 4 : roll(out->len - 3);
        uint8_t *p = g_memdup2(out->data + 4, MAX(len, 1));
        bn_measure(kind, p, len, number(), -1, number(), got, 3);
        if (!(got[0] == got[0] && got[1] == got[1])) check(FALSE, "a size is a number");
        g_free(p);
    }
    check(TRUE, "sizes of broken contents are numbers");
}

/* ---- one view at a time ---- */

static void create(uint64_t id, uint64_t parent, uint64_t after, uint32_t kind, uint32_t layer) {
    u8(BN_OP_CREATE); u64(id); u64(parent); u64(after); u8((uint8_t)kind); u32(layer); u8(0);
    u8(BN_OP_FRAME); u64(id); f32(10); f32(10); f32(200); f32(120); f32(0); f32(0); f32(0); f32(0);
}
static void wants(uint64_t id, uint32_t w) { u8(BN_OP_WANTS); u64(id); u32(w); }
static void remove_it(uint64_t id) { u8(BN_OP_REMOVE); u64(id); }
static void field(uint64_t id, gboolean many, const char *text) {
    u8(BN_OP_CONTENT); u64(id);
    GByteArray *whole = out;
    out = g_byte_array_new();
    u8(0); u8(0); u8((uint8_t)many); u8(0); u32(0); u32(0x888888ff);
    u32(0); f32(0); u16(0); u8(0); f32(0); f32(0); u8(0); u8(0); u32(0); str("");
    str("hint"); str(text);
    GByteArray *part = out;
    out = whole;
    u32(part->len);
    raw(part->data, part->len);
    g_byte_array_unref(part);
}

typedef struct { uint8_t kind; uint64_t id; double a, b, c; uint32_t mods, code; char text[64]; } Got;
/* The next event, or one of kind 0. */
static Got next(double ms) {
    Got g = {0};
    size_t n = bn_next(ms);
    if (!n) return g;
    uint8_t *p = malloc(n);
    bn_read(p, n);
    memcpy(&g.kind, p, 1);
    memcpy(&g.id, p + 1, 8);
    memcpy(&g.a, p + 17, 8);
    memcpy(&g.b, p + 25, 8);
    memcpy(&g.c, p + 33, 8);
    memcpy(&g.mods, p + 49, 4);
    memcpy(&g.code, p + 53, 4);
    memcpy(g.text, p + BN_EVENT_HEAD, MIN(n - BN_EVENT_HEAD, sizeof g.text - 1));
    free(p);
    return g;
}
/* The next event of a view. */
static Got next_of(uint64_t id) {
    Got g;
    while ((g = next(0)).kind) if (g.id == id) return g;
    return g;
}
static uint32_t probe(uint32_t what, uint64_t id, double a, const char *t) { return bn_probe(what, id, a, 0, (const uint8_t *)t, strlen(t)); }
static char *views(void) {
    static char text[4096];
    size_t n = bn_probe_dump((uint8_t *)text, sizeof text - 1);
    text[MIN(n, sizeof text - 1)] = 0;
    return text;
}

static void events_of_the_gone(void) {
    begin(); create(1, 0, 0, BN_KIND_VIEW, 0); wants(1, BN_WANTS_PRESS | BN_WANTS_FOCUS | BN_FOCUSABLE | BN_WANTS_HOVER | BN_WANTS_ACTIVE); end();
    drain(30);
    check(probe(BN_EV_PRESS, 1, 0, "") && next_of(1).kind == BN_EV_PRESS, "a press arrives");
    probe(BN_EV_PRESS, 1, 0, "");
    probe(BN_EV_FOCUS, 1, 0, "");
    begin(); remove_it(1); end();
    check(next_of(1).kind == 0, "an event of a view that is gone does not arrive");
    begin(); create(1, 0, 0, BN_KIND_VIEW, 0); wants(1, BN_WANTS_PRESS | BN_FOCUSABLE | BN_WANTS_FOCUS); end();
    probe(BN_EV_PRESS, 1, 0, "");
    begin(); remove_it(1); create(1, 0, 0, BN_KIND_VIEW, 0); wants(1, BN_WANTS_PRESS); end();
    check(next_of(1).kind == 0, "nor does it for a new view with its number");
    begin(); wants(1, BN_WANTS_PRESS | BN_DISABLED); end();
    check(!probe(BN_EV_PRESS, 1, 0, "") && next_of(1).kind == 0, "a disabled view cannot be pressed");
    begin(); remove_it(1); end();
}

static void focus_on_the_way_out(void) {
    begin();
    create(1, 0, 0, BN_KIND_VIEW, 0);
    create(2, 1, 0, BN_KIND_INPUT, 0); field(2, FALSE, "first"); wants(2, BN_WANTS_FOCUS | BN_FOCUSABLE);
    create(3, 1, 2, BN_KIND_INPUT, 0); field(3, TRUE, "second"); wants(3, BN_WANTS_FOCUS | BN_FOCUSABLE);
    u8(BN_OP_FOCUS); u64(2);
    end();
    Got g = next_of(2);
    check(g.kind == BN_EV_FOCUS && g.a == 1, "a field that is given the focus says so");
    probe(BN_EV_TEXT, 2, 0, "!");
    begin(); remove_it(2); end();
    check(next_of(2).kind == 0 && next_of(3).kind == 0, "a field that goes away with the focus says nothing and passes it to nobody");
    check(!strstr(views(), "[focus]"), "so that nothing has the focus");
    begin(); u8(BN_OP_FOCUS); u64(3); end();
    check(next_of(3).kind == BN_EV_FOCUS, "the text area takes it");
    begin(); wants(3, BN_WANTS_FOCUS | BN_DISABLED); end();
    check(!strstr(views(), "[focus]"), "a disabled field does not keep it");
    begin(); remove_it(1); end();
    drain(0);
}

static void composing(gboolean many) {
    begin(); create(1, 0, 0, BN_KIND_INPUT, 0); field(1, many, "ni"); wants(1, BN_WANTS_FOCUS | BN_FOCUSABLE); u8(BN_OP_FOCUS); u64(1); end();
    drain(20);
    probe(BN_PROBE_COMPOSE, 1, 0, "hao");
    begin(); field(1, many, "other"); end();
    drain(20);
    check(strstr(views(), " ni|") != NULL, "while an input method is at work the text stays");
    probe(BN_PROBE_COMPOSE, 1, 0, "");
    drain(20);
    check(strstr(views(), " other|") != NULL, "and takes what the app wants once that is over");
    probe(BN_PROBE_COMPOSE, 1, 0, "x");
    begin(); field(1, many, "stale"); end();
    probe(BN_PROBE_COMPOSE, 1, 0, "");
    probe(BN_EV_TEXT, 1, 0, "Y");
    char *now = g_strdup(views());
    drain(20);
    check(strstr(now, "Y") && !strstr(views(), "stale"), "unless the user has typed more by then");
    g_free(now);
    probe(BN_PROBE_COMPOSE, 1, 0, "x");
    begin(); field(1, many, "late"); end();
    probe(BN_PROBE_COMPOSE, 1, 0, "");
    begin(); remove_it(1); end();
    drain(20);
    check(*views() == 0, "a field may go away in between");
}

/* The user is a letter ahead of the app. */
static void typing_ahead(gboolean many) {
    begin(); create(1, 0, 0, BN_KIND_INPUT, 0); field(1, many, ""); end();
    drain(0);
    probe(BN_EV_TEXT, 1, 0, "a");
    Got g = next_of(1);
    probe(BN_EV_TEXT, 1, 0, "b");
    begin(); field(1, many, g.text); end();
    check(strcmp(g.text, "a") == 0 && strstr(views(), " ab|"), "an answer to an older text does not take away a newer letter");
    g = next_of(1);
    begin(); field(1, many, "AB"); end();
    check(strcmp(g.text, "ab") == 0 && strstr(views(), " AB|") && next_of(1).kind == 0, "the app's own change is no event");
    begin(); remove_it(1); end();
    drain(0);
}

static void modal(void) {
    begin();
    create(1, 0, 0, BN_KIND_VIEW, 0); wants(1, BN_WANTS_PRESS | BN_FOCUSABLE);
    create(2, 0, 1, BN_KIND_VIEW, 1); wants(2, BN_MODAL);
    create(3, 2, 0, BN_KIND_VIEW, 0); wants(3, BN_WANTS_PRESS);
    end();
    drain(0);
    check(!probe(BN_EV_PRESS, 1, 0, "") && probe(BN_EV_PRESS, 3, 0, ""), "nothing below a modal overlay can be pressed");
    drain(0);
    probe(BN_EV_KEY, 0, 0, "Escape");
    check(next(0).kind == BN_EV_DISMISS, "Escape asks to close it");
    begin(); wants(2, 0); end();
    check(probe(BN_EV_PRESS, 1, 0, ""), "once it is not modal the page can be pressed again");
    begin(); remove_it(1); remove_it(2); end();
    drain(0);
}

static void ends(void) {
    for (int i = 0; i < 5; i++) {
        begin();
        create(1, 0, 0, BN_KIND_SCROLL, 0);
        create(2, 1, 0, BN_KIND_INPUT, 0); field(2, i % 2, "text"); wants(2, BN_WANTS_FOCUS | BN_FOCUSABLE | BN_WANTS_SELECT);
        create(3, 1, 2, BN_KIND_VIEW, 0); wants(3, 0xfff);
        u8(BN_OP_EXTENT); u64(1); f32(100); f32(5000);
        u8(BN_OP_SCROLL_TO); u64(1); f32(0); f32(900); u8(1);
        u8(BN_OP_FOCUS); u64(2);
        end();
        bn_want_frame();
        drain(i * 4);
        probe(BN_PROBE_COMPOSE, 2, 0, "x");
        begin(); field(2, i % 2, "held"); end();
        probe(BN_PROBE_COMPOSE, 2, 0, "");
        bn_close();
        /* None of these has anything to act on now. */
        begin(); create(1, 0, 0, BN_KIND_VIEW, 0);
        if (end() || bn_next(0) || bn_probe(BN_EV_KEY, 0, 0, 0, (const uint8_t *)"a", 1) || bn_probe_dump(NULL, 0)) check(FALSE, "calls after the end do nothing");
        bn_want_frame();
        bn_close();
        double got[3];
        g_byte_array_set_size(out, 0);
        content(BN_KIND_TEXT);
        bn_measure(BN_KIND_TEXT, out->data + 4, out->len - 4, -1, -1, 100, got, 3);
        if (!bn_open((const uint8_t *)"Again", 5, 300, 200)) check(FALSE, "a window opens again");
        drain(5);
    }
    begin(); create(1, 0, 0, BN_KIND_VIEW, 0); end();
    check(strncmp(views(), "0 1 ", 4) == 0, "a window can be closed and opened again");
    begin(); remove_it(1); end();
}

/* ---- a real mouse and keyboard ---- */

/* The X server makes these up, so GTK takes them for real. The library has no header here. */
static int (*x_move)(Display *, int, int, int, unsigned long);
static int (*x_button)(Display *, unsigned, int, unsigned long);
static int (*x_key)(Display *, unsigned, int, unsigned long);
static Display *screen;
static Window x_window;

static gboolean has_input(void) {
    void *lib = dlopen("libXtst.so.6", RTLD_NOW);
    if (!lib || !GDK_IS_X11_DISPLAY(gdk_display_get_default())) return FALSE;
G_GNUC_BEGIN_IGNORE_DEPRECATIONS
    screen = gdk_x11_display_get_xdisplay(gdk_display_get_default());
    x_window = gdk_x11_surface_get_xid(gtk_native_get_surface(GTK_NATIVE(bn_window)));
G_GNUC_END_IGNORE_DEPRECATIONS
    *(void **)&x_move = dlsym(lib, "XTestFakeMotionEvent");
    *(void **)&x_button = dlsym(lib, "XTestFakeButtonEvent");
    *(void **)&x_key = dlsym(lib, "XTestFakeKeyEvent");
    /* There may be no window manager to do it. */
    XSetInputFocus(screen, x_window, RevertToPointerRoot, CurrentTime);
    drain(100);
    return x_move && x_button && x_key;
}

/* ---- a desktop that is dark or light ---- */

static guint32 scheme;
#define PORTAL "org.freedesktop.portal.Settings"
#define PORTAL_AT "/org/freedesktop/portal/desktop"

static void on_scheme_read(GDBusConnection *c, const char *from, const char *path, const char *iface, const char *method, GVariant *args, GDBusMethodInvocation *call, gpointer data) {
    (void)c, (void)from, (void)path, (void)iface, (void)method, (void)args, (void)data;
    g_dbus_method_invocation_return_value(call, g_variant_new("(v)", g_variant_new_variant(g_variant_new_uint32(scheme))));
}
/* What the app was told last, or -1 if nothing. */
static int told_dark(void) {
    int dark = -1;
    for (Got g = next(1000); g.kind; g = next(200)) if (g.kind == BN_EV_ENV) dark = (g.mods & BN_ENV_DARK) != 0;
    return dark;
}
static int turned(GDBusConnection *c, guint32 to) {
    g_dbus_connection_emit_signal(c, NULL, PORTAL_AT, PORTAL, "SettingChanged", g_variant_new("(ssv)", "org.freedesktop.appearance", "color-scheme", g_variant_new_uint32(to)), NULL);
    return told_dark();
}

/* Stands in for the desktop's settings portal, on a bus of its own. */
static int dark_and_light(void) {
    static const GDBusInterfaceVTable calls = {.method_call = on_scheme_read};
    GTestDBus *own = g_test_dbus_new(G_TEST_DBUS_NONE);
    char *x11 = g_strdup(g_getenv("DISPLAY"));
    g_test_dbus_up(own); /* which takes the display away */
    if (x11) g_setenv("DISPLAY", x11, TRUE);
    g_free(x11);
    GDBusConnection *c = g_bus_get_sync(G_BUS_TYPE_SESSION, NULL, NULL);
    GDBusNodeInfo *what = g_dbus_node_info_new_for_xml("<node><interface name='" PORTAL "'><method name='Read'><arg type='s' direction='in'/><arg type='s' direction='in'/>"
        "<arg type='v' direction='out'/></method><signal name='SettingChanged'><arg type='s'/><arg type='s'/><arg type='v'/></signal></interface></node>", NULL);
    if (!c || !what) { fprintf(stderr, "no bus\n"); return 2; }
    g_dbus_connection_set_exit_on_close(c, FALSE);
    g_dbus_connection_register_object(c, PORTAL_AT, what->interfaces[0], &calls, NULL, NULL, NULL);
    g_bus_own_name_on_connection(c, "org.freedesktop.portal.Desktop", G_BUS_NAME_OWNER_FLAGS_NONE, NULL, NULL, NULL, NULL);
    scheme = 1;
    if (!bn_open((const uint8_t *)"Host", 4, 500, 400)) { fprintf(stderr, "no display\n"); return 2; }
    check(told_dark() == 1, "a window on a dark desktop is told so");
    check(turned(c, 0) == 0, "and when that has no preference any more");
    check(turned(c, 1) == 1 && turned(c, 2) == 0, "and of each change");
    check(turned(c, 0) == -1, "but only if it is one");
    bn_close();
    g_object_set(gtk_settings_get_default(), "gtk-application-prefer-dark-theme", TRUE, NULL);
    scheme = 2;
    bn_open((const uint8_t *)"Host", 4, 500, 400);
    check(told_dark() == 0 && turned(c, 0) == 1, "without a preference GTK's own settings count");
    bn_close();
    g_dbus_node_info_unref(what);
    g_test_dbus_stop(own);
    return -1;
}

/* What the views heard since, in words. Waits for `last` or, without one, until all is quiet. The
 * pointer passing over views and the scrolling itself are left out unless `last` names them. */
static const char *heard(const char *last) {
    static GString *all;
    if (!all) all = g_string_new(NULL);
    g_string_truncate(all, 0);
    double from = bn_now();
    char *before = NULL;
    gboolean seen = FALSE;
    while (bn_now() - from < (last ? 5000 : 10000)) {
        Got g = next(seen || !last ? 120 : 200);
        if (!g.kind) { if (seen || !last) break; continue; }
        char *w = NULL, *cut = strchr(g.text, 0x1f);
        uint32_t phase = g.code & 0xff;
        if (cut) *cut = 0;
        if (g.kind == BN_EV_PRESS) w = g_strdup_printf("press %g", g.a);
        else if (g.kind == BN_EV_POINTER && phase == 0) w = g_strdup_printf("down %u %g", g.code >> 8, g.c);
        else if (g.kind == BN_EV_POINTER && phase < 4) w = g_strdup(phase == 1 ? "move" : phase == 2 ? "up" : "cancel");
        else if (g.kind == BN_EV_ACTIVE) w = g_strdup(g.a ? "active" : "idle");
        else if (g.kind == BN_EV_FOCUS) w = g_strdup(!g.a ? "blur" : g.b ? "ring" : "focus");
        else if (g.kind == BN_EV_KEY && g.a) w = g_strdup_printf("key %s%s", g.mods & BN_CTRL ? "ctrl-" : g.mods & BN_SHIFT ? "shift-" : "", g.text);
        else if (g.kind == BN_EV_TEXT) w = g_strdup_printf("text %s", g.text);
        else if (g.kind == BN_EV_KEY_TEXT) w = g_strdup_printf("typed %s", g.text);
        else if (g.kind == BN_EV_WHEEL) w = g_strdup_printf("wheel %g", g.b);
        else if (g.kind == BN_EV_CONTEXT) w = g_strdup_printf("context %g %g", g.a, g.b);
        else if (g.kind == BN_EV_SCROLL && last && strstr(last, "scroll")) w = g_strdup("scroll");
        if (!w) continue;
        char *one = g_strdup_printf("%" G_GUINT64_FORMAT " %s", g.id, w);
        if (g_strcmp0(one, before) != 0) g_string_append_printf(all, "%s%s", all->len ? ", " : "", one);
        if (last && !strcmp(one, last)) seen = TRUE;
        g_free(before);
        g_free(w);
        before = one;
    }
    g_free(before);
    return all->str;
}

static void expect(const char *what, const char *name) {
    const char *last = strrchr(what, ',');
    const char *got = heard(*what ? last ? last + 2 : what : NULL);
    if (strcmp(got, what) != 0) fprintf(stderr, "      heard \"%s\"\n      not   \"%s\"\n", got, what);
    check(strcmp(got, what) == 0, name);
}

/* Moves the pointer to a point of a view. */
static void point_at(uint64_t id, float x, float y) {
    BnView *v = bn_find(id);
    graphene_point_t p;
    double left, top;
    int wx, wy;
    Window child;
    if (!v || !gtk_widget_compute_point(GTK_WIDGET(v), bn_window, &GRAPHENE_POINT_INIT(x, y), &p)) return;
    gtk_native_get_surface_transform(GTK_NATIVE(bn_window), &left, &top);
    XTranslateCoordinates(screen, x_window, DefaultRootWindow(screen), 0, 0, &wx, &wy, &child);
    x_move(screen, -1, wx + (int)lround(left + (double)p.x), wy + (int)lround(top + (double)p.y), 0);
    XSync(screen, False);
}
static void button(unsigned n, gboolean on) { x_button(screen, n, on, 0); XSync(screen, False); }
static void click(unsigned n) { button(n, TRUE); button(n, FALSE); }
static void turn(int by) { for (int i = 0; i < abs(by); i++) click(by > 0 ? 5 : 4); }
static void type(guint key, guint with) {
    unsigned code = XKeysymToKeycode(screen, key), held = with ? XKeysymToKeycode(screen, with) : 0;
    if (held) x_key(screen, held, 1, 0);
    x_key(screen, code, 1, 0);
    x_key(screen, code, 0, 0);
    if (held) x_key(screen, held, 0, 0);
    XSync(screen, False);
}
static void place(uint64_t id, float x, float y, float w, float h) {
    u8(BN_OP_FRAME); u64(id); f32(x); f32(y); f32(w); f32(h); for (int i = 0; i < 4; i++) f32(0);
}
static void scroller(uint64_t id, uint8_t x, uint8_t y, uint8_t bars, float w, float h) {
    u8(BN_OP_CONTENT); u64(id); u32(3); u8(x); u8(y); u8(bars);
    u8(BN_OP_EXTENT); u64(id); f32(w); f32(h);
}
static double scrolled(uint64_t id, gboolean down) {
    GtkScrolledWindow *s = GTK_SCROLLED_WINDOW(bn_find(id)->inner);
    return gtk_adjustment_get_value(down ? gtk_scrolled_window_get_vadjustment(s) : gtk_scrolled_window_get_hadjustment(s));
}
/* Two double clicks in a row must not be taken for four. */
static void rest(void) { drain(0); double from = bn_now(); while (bn_now() - from < 450) drain(50); }

static void pointer(void) {
    begin();
    create(1, 0, 0, BN_KIND_VIEW, 0); wants(1, BN_WANTS_POINTER | BN_WANTS_PRESS | BN_WANTS_ACTIVE | BN_WANTS_CONTEXT);
    create(2, 0, 1, BN_KIND_VIEW, 0); place(2, 10, 150, 200, 120); wants(2, BN_WANTS_POINTER);
    create(3, 1, 0, BN_KIND_VIEW, 0); place(3, 100, 0, 100, 60); wants(3, BN_DISABLED);
    end();
    drain(100);
    point_at(1, 20, 20); button(1, TRUE); point_at(1, 60, 60); point_at(1, 70, 70); button(1, FALSE);
    expect("1 down 0 1, 1 active, 1 move, 1 up, 1 idle, 1 press 1", "a view that wants the pointer and presses hears of both, a drag in it included");
    rest();
    point_at(1, 20, 20); button(1, TRUE); point_at(1, 60, 300); button(1, FALSE);
    expect("1 down 0 1, 1 active, 1 move, 1 up, 1 idle", "let go elsewhere it is not pressed");
    rest();
    point_at(1, 20, 20); click(1); click(1); point_at(2, 20, 20); click(1);
    expect("1 down 0 1, 1 active, 1 up, 1 idle, 1 press 1, 1 down 0 2, 1 active, 1 up, 1 idle, 1 press 2, 2 down 0 1, 2 up", "a second click counts only where the first was");
    rest();
    point_at(1, 20, 20); click(2);
    expect("1 down 1 1, 1 up", "the middle button is a button of the pointer");
    click(3);
    expect("1 context 20 20", "the secondary button asks for the menu and does nothing else");
    point_at(1, 150, 20); click(1);
    expect("", "a press on something disabled is not meant for what is around it");
    point_at(1, 20, 20); button(1, TRUE);
    expect("1 down 0 1, 1 active", "a press begins");
    begin(); wants(1, BN_WANTS_POINTER); end();
    point_at(1, 40, 40); button(1, FALSE);
    expect("1 move, 1 up", "a view that wants no presses any more still ends the drag");
    begin(); wants(1, BN_WANTS_POINTER | BN_WANTS_PRESS); end();
    rest();
    point_at(1, 20, 20); click(1);
    expect("1 down 0 1, 1 up, 1 press 1", "and hears presses once it wants them again");
    point_at(1, 20, 20); button(1, TRUE);
    begin(); remove_it(1); end();
    button(1, FALSE);
    expect("", "one that goes away while it is held says nothing more");
    begin(); remove_it(2); end();
}

/* The press of a finger cannot be made up, but its gesture can. */
static void finger(void) {
    begin();
    create(1, 0, 0, BN_KIND_VIEW, 0); wants(1, BN_WANTS_CONTEXT);
    create(2, 1, 0, BN_KIND_VIEW, 0); place(2, 30, 40, 50, 50);
    create(3, 1, 2, BN_KIND_INPUT, 0); place(3, 100, 40, 50, 50); field(3, FALSE, "text");
    end();
    drain(50);
    GListModel *all = gtk_widget_observe_controllers(GTK_WIDGET(bn_stage));
    for (guint i = 0; i < g_list_model_get_n_items(all); i++) {
        GObject *c = g_list_model_get_item(all, i);
        if (GTK_IS_GESTURE_LONG_PRESS(c)) { g_signal_emit_by_name(c, "pressed", 45.0, 55.0); g_signal_emit_by_name(c, "pressed", 115.0, 55.0); }
        g_object_unref(c);
    }
    g_object_unref(all);
    expect("1 context 35 45", "a finger held on a view asks for the menu of the one around it, but not on a field");
    begin(); remove_it(1); end();
}

static void keyboard(void) {
    begin();
    create(1, 0, 0, BN_KIND_VIEW, 0); wants(1, BN_WANTS_FOCUS | BN_FOCUSABLE);
    create(2, 0, 1, BN_KIND_SCROLL, 0); place(2, 10, 150, 200, 120); scroller(2, 0, 1, 1, 200, 900);
    create(3, 2, 0, BN_KIND_INPUT, 0); place(3, 0, 0, 200, 30); field(3, FALSE, "ab");
    create(4, 2, 3, BN_KIND_CONTROL, 0); place(4, 0, 40, 200, 40);
    u8(BN_OP_CONTENT); u64(4); u32(1 + 24 + 4 + 2); u8(BN_BUTTON); f64(0); f64(0); f64(1); str("ok");
    end();
    drain(100);
    point_at(1, 20, 20); click(1);
    expect("1 focus", "a click gives the focus without a ring");
    type(GDK_KEY_c, GDK_KEY_Control_L);
    expect("1 key ctrl-Control, 1 key ctrl-c", "a shortcut does not bring the ring");
    type(GDK_KEY_Down, 0);
    expect("1 ring, 1 key ArrowDown", "a key does, before it is heard");
    click(1);
    expect("1 focus", "and the next click takes it away");
    type(GDK_KEY_Tab, 0);
    expect("1 key Tab, 1 ring", "Tab brings it where it has nowhere to go");
    begin(); u8(BN_OP_FOCUS); u64(3); end();
    drain(20);
    type(GDK_KEY_Page_Down, 0); type(GDK_KEY_Down, 0);
    expect("3 key PageDown, 3 key ArrowDown", "keys that a field in a scrolling view has no use for reach the app");
    type(GDK_KEY_End, 0); type(GDK_KEY_BackSpace, 0);
    expect("3 text a", "Backspace takes away what is there");
    type(GDK_KEY_BackSpace, 0);
    expect("3 text ", "to the last letter");
    type(GDK_KEY_BackSpace, 0);
    expect("3 key Backspace", "after which it reaches the app as well");
    begin(); u8(BN_OP_FOCUS); u64(4); end();
    drain(20);
    type(GDK_KEY_End, 0); type(GDK_KEY_Page_Down, 0); type(GDK_KEY_Home, 0);
    expect("4 key End, 4 key PageDown, 4 key Home", "so do those that a button has no use for");
    check(scrolled(2, TRUE) == 0, "and GTK does not scroll by itself");
    begin(); wants(1, BN_WANTS_FOCUS | BN_FOCUSABLE | BN_WANTS_TEXT); u8(BN_OP_FOCUS); u64(1); end();
    drain(20);
    type(GDK_KEY_h, 0); type(GDK_KEY_Left, 0); type(GDK_KEY_H, GDK_KEY_Shift_L);
    expect("1 typed h, 1 key ArrowLeft, 1 key shift-Shift, 1 typed H", "a view that text is typed into gets text, and as keys only what is none");
    begin(); wants(1, BN_WANTS_FOCUS | BN_FOCUSABLE); end();
    drain(20);
    type(GDK_KEY_h, 0);
    expect("1 key h", "until it wants none any more");
    begin(); remove_it(1); remove_it(2); end();
}

static void wheel(void) {
    begin();
    create(1, 0, 0, BN_KIND_SCROLL, 0); place(1, 10, 10, 300, 300); scroller(1, 0, 1, 1, 300, 2000);
    create(2, 1, 0, BN_KIND_SCROLL, 0); place(2, 0, 0, 200, 80); scroller(2, 1, 0, 1, 900, 80);
    create(3, 1, 2, BN_KIND_SCROLL, 0); place(3, 0, 100, 200, 90); scroller(3, 0, 1, 1, 200, 120);
    create(4, 1, 3, BN_KIND_INPUT, 0); place(4, 0, 200, 200, 40); field(4, TRUE, "short");
    end();
    drain(100);
    point_at(2, 50, 40); turn(1);
    heard(NULL);
    double at = scrolled(1, TRUE);
    check(at > 0 && scrolled(2, FALSE) == 0, "over a row that goes sideways the wheel scrolls the page");
    rest();
    begin(); u8(BN_OP_SCROLL_TO); u64(1); f32(0); f32(0); u8(0); end();
    x_key(screen, XKeysymToKeycode(screen, GDK_KEY_Shift_L), 1, 0); turn(1); x_key(screen, XKeysymToKeycode(screen, GDK_KEY_Shift_L), 0, 0); XSync(screen, False);
    heard(NULL);
    check(scrolled(1, TRUE) == 0 && scrolled(2, FALSE) > 0, "and with Shift the row");
    rest();
    point_at(3, 50, 40); turn(8);
    heard(NULL);
    check(scrolled(1, TRUE) == 0 && fabs(scrolled(3, TRUE) - 30) < 1, "a turn that began in a view ends in it");
    rest();
    turn(1);
    heard(NULL);
    check(scrolled(1, TRUE) > 0 && fabs(scrolled(3, TRUE) - 30) < 1, "the next one goes on with the page");
    rest();
    begin(); u8(BN_OP_SCROLL_TO); u64(1); f32(0); f32(0); u8(0); end();
    drain(50);
    point_at(4, 50, 20); turn(1);
    heard(NULL);
    check(scrolled(1, TRUE) > 0, "a small text area does not hold it up");
    rest();
    begin(); u8(BN_OP_SCROLL_TO); u64(1); f32(0); f32(0); u8(0); wants(2, BN_WANTS_WHEEL); wants(3, BN_WANTS_WHEEL); end();
    drain(50);
    point_at(2, 50, 40); turn(1);
    expect("2 wheel 1", "a view that scrolls and wants the wheel gets it");
    point_at(3, 50, 40); turn(-1);
    expect("3 wheel -1", "whichever way it turns");
    check(scrolled(1, TRUE) == 0, "and nothing scrolls then");
    begin(); remove_it(1); end();
    drain(0);
}

/* A user who presses, turns and types while the views under the pointer come and go. */
static void rough_hands(uint32_t seeds) {
    static const guint keys[] = {GDK_KEY_Tab, GDK_KEY_Return, GDK_KEY_space, GDK_KEY_a, GDK_KEY_Escape, GDK_KEY_Down, GDK_KEY_End, GDK_KEY_Page_Up, GDK_KEY_BackSpace, GDK_KEY_F10, GDK_KEY_Menu, GDK_KEY_v};
    static const guint with[] = {0, 0, 0, GDK_KEY_Shift_L, GDK_KEY_Control_L};
    static struct { guint64 born; gboolean down; } hands[NODES];
    int stray = 0, events = 0, drags = 0;
    for (uint32_t s = 0; s < seeds; s++) {
        g_rand_set_seed(dice, 20000 + s);
        begin(); u8(BN_OP_RESIZE); f32(500); f32(400); end();
        for (int i = 0; i < 40; i++) {
            begin();
            for (uint32_t n = roll(i ? 12 : 60); n; n--) change();
            end();
            for (uint32_t n = roll(5); n; n--) {
                uint32_t what = roll(10);
                if (what < 4) { x_move(screen, -1, (int)roll(500), (int)roll(400), 0); XSync(screen, False); }
                else if (what < 8) button(1 + roll(what < 6 ? 1 : 7), what % 2 == 0);
                else type(keys[roll(G_N_ELEMENTS(keys))], with[roll(G_N_ELEMENTS(with))]);
            }
            for (Got g = next(one_in(3) ? 10 : 0); g.kind; g = next(0)) {
                events++;
                BnView *v = g.kind == BN_EV_POINTER && g.id < NODES ? bn_find(g.id) : NULL;
                if (!v) continue;
                uint32_t phase = g.code & 0xff;
                if (hands[g.id].born != v->born) hands[g.id].down = FALSE;
                hands[g.id].born = v->born;
                if (phase > 0 && phase < 4 && !hands[g.id].down) stray++;
                hands[g.id].down = phase < 2;
                drags += phase == 0;
            }
        }
        for (unsigned n = 1; n < 8; n++) button(n, FALSE);
        begin(); for (uint64_t id = 0; id < NODES; id++) { u8(BN_OP_REMOVE); u64(id); } end();
        drain(5);
    }
    if (stray || drags < (int)seeds) fprintf(stderr, "      %d events, %d drags, %d without a start\n", events, drags, stray);
    check(!stray && drags >= (int)seeds && bn_probe_dump(NULL, 0) == 0, "a user at work while views come and go hears of no drag without its start");
}

static void input(void) {
    if (!has_input()) { check(FALSE, "libXtst.so.6 and an X server are needed for a real mouse and keyboard"); return; }
    pointer();
    finger();
    keyboard();
    wheel();
    rough_hands(30);
}

/* ---- what is on the screen ---- */

static uint32_t *shot; /* 0xffRRGGBB, line by line */
static int shot_w, shot_h;

static void shoot(void) {
    drain(120);
    shot_w = gtk_widget_get_width(GTK_WIDGET(bn_stage));
    shot_h = gtk_widget_get_height(GTK_WIDGET(bn_stage));
    GdkPaintable *all = gtk_widget_paintable_new(GTK_WIDGET(bn_stage));
    GtkSnapshot *snap = gtk_snapshot_new();
    gdk_paintable_snapshot(all, snap, shot_w, shot_h);
    GskRenderNode *node = gtk_snapshot_free_to_node(snap);
    GdkTexture *t = gsk_renderer_render_texture(gtk_native_get_renderer(GTK_NATIVE(bn_window)), node, &GRAPHENE_RECT_INIT(0, 0, (float)shot_w, (float)shot_h));
    shot = g_renew(uint32_t, shot, (gsize)shot_w * (gsize)shot_h);
    gdk_texture_download(t, (guchar *)shot, (gsize)shot_w * 4);
    g_object_unref(t);
    gsk_render_node_unref(node);
    g_object_unref(all);
}
static uint32_t dot_at(int x, int y) { return x < shot_w && y < shot_h ? shot[y * shot_w + x] & 0xffffff : 0; }
/* The columns between `from` and `to` that hold anything but white, in the lines `y` to `y + h`. */
static void ink(int from, int to, int y, int h, int *left, int *right) {
    *left = to; *right = from;
    for (int x = from; x < to; x++) for (int k = y; k < y + h; k++) if (dot_at(x, k) != 0xffffff) { *left = MIN(*left, x); *right = MAX(*right, x + 1); }
}
static void box(uint64_t id, uint32_t color, float radius, float border, gboolean clip) {
    u8(BN_OP_LOOK); u64(id);
    u32(1u | 4u | 8u | (clip ? 128u : 0u));
    u32(color);
    for (int i = 0; i < 4; i++) f32(radius);
    u8(0); for (int i = 0; i < 4; i++) f32(border); for (int i = 0; i < 4; i++) u32(0xff0000ff);
}
static void letters(uint64_t id, uint8_t align, gboolean selectable, const char *t) {
    u8(BN_OP_CONTENT); u64(id);
    u32(11 + 8 + (uint32_t)strlen(t) + 29);
    u8(align); u32(0); u8((uint8_t)selectable); u8(0); u32(1);
    str(t); str(""); u32(0xff); f32(14); u16(0); u8(0); f32(0); f32(0); u8(0); u8(0); u32(0); str("");
}

/* A text is measured, then drawn in a box of that size, by Pango or by GTK's label if it can be
 * selected. Both have to break it into as many lines as were measured. */
static void breaks_alike(void) {
    static const char *const some[] = {"a", "word", "considerable", "AVAWA", "if,", "Gr\xc3\xbc\xc3\x9f\x65", "\xd7\xa9\xd7\x9c\xd7\x95\xd7\x9d", "\xe6\xbc\xa2\xe5\xad\x97\xe4\xbb\xae\xe5\x90\x8d", "\xf0\x9f\x98\x80", "1.0", "iiii"};
    int wrong = 0, lines = 0;
    for (int round = 0; round < 40; round++) {
        begin();
        double high[5];
        for (uint64_t i = 0; i < 5; i++) {
            GString *t = g_string_new(NULL);
            for (uint32_t n = 1 + roll(24); n; n--) g_string_append_printf(t, "%s%s", t->len ? " " : "", some[roll(G_N_ELEMENTS(some))]);
            double own[3];
            float size = 9 + (float)roll(120) / 10;
            for (uint8_t k = 0; k < 2; k++) {
                uint64_t id = 1 + i * 2 + k;
                create(id, 0, id - 1, BN_KIND_TEXT, 0);
                u8(BN_OP_CONTENT); u64(id); u32(11 + 8 + (uint32_t)t->len + 29);
                guint at = out->len;
                u8(0); u32(0); u8(k); u8(1); u32(1); str(t->str); str(""); u32(0xff); f32(size); u16(0); u8(0); f32(0); f32(0); u8(0); u8(0); u32(0); str("");
                if (!k) bn_measure(BN_KIND_TEXT, out->data + at, out->len - at, -1, -1, 40 + roll(300), own, 3);
                place(id, 0, (float)i * 20, (float)ceil(own[0]), (float)ceil(own[1]));
            }
            high[i] = own[1];
            g_string_free(t, TRUE);
        }
        end();
        drain(30);
        for (uint64_t i = 0; i < 5; i++) {
            GtkLabel *l = GTK_LABEL(bn_find(2 + i * 2)->inner);
            PangoLayout *ours = bn_find(1 + i * 2)->layout, *theirs = gtk_label_get_layout(l);
            pango_layout_set_width(ours, bn_units((double)bn_find(1 + i * 2)->frame.w + BN_HAIR));
            int n = pango_layout_get_line_count(ours), m = pango_layout_get_line_count(theirs), h;
            pango_layout_get_size(ours, NULL, &h);
            lines += n;
            if (n != m || abs(h - bn_units(high[i])) > PANGO_SCALE) { if (wrong++ < 5) fprintf(stderr, "      %d and %d lines, %g high, measured %g: %s\n", n, m, (double)h / PANGO_SCALE, high[i], pango_layout_get_text(ours)); }
        }
        begin(); for (uint64_t id = 1; id <= 10; id++) remove_it(id); end();
    }
    check(wrong == 0 && lines > 400, "200 texts break as they were measured, also those that can be selected");
}

static void pictures(void) {
    breaks_alike();
    begin();
    create(1, 0, 0, BN_KIND_VIEW, 0); place(1, 0, 0, 400, 400); box(1, 0xffffffff, 0, 0, FALSE);
    create(2, 1, 0, BN_KIND_VIEW, 0); place(2, 0, 0, 100, 100); box(2, 0xffffffff, 30, 10, TRUE);
    create(3, 2, 0, BN_KIND_VIEW, 0); place(3, 0, 0, 100, 100); box(3, 0x0000ffff, 0, 0, FALSE);
    create(4, 1, 2, BN_KIND_SCROLL, 0); place(4, 110, 0, 100, 100); box(4, 0xffffffff, 0, 10, FALSE); scroller(4, 0, 1, 0, 100, 400);
    create(5, 4, 0, BN_KIND_VIEW, 0); place(5, 0, 0, 100, 400); box(5, 0x0000ffff, 0, 0, FALSE);
    create(6, 1, 4, BN_KIND_IMAGE, 0); place(6, 220, 0, 100, 100); box(6, 0xffffffff, 50, 0, FALSE);
    u8(BN_OP_CONTENT); u64(6); u32(1 + 4 + 4 + 4 + (uint32_t)strlen(DOT)); u8(BN_FIT_FILL); u32(0); f32(1); str(DOT);
    for (uint8_t i = 0; i < 6; i++) { create(10 + i, 1, i ? 9 + i : 6, BN_KIND_TEXT, 0); place(10 + i, i < 3 ? 0 : 200, 110 + (float)(i % 3) * 30, 200, 20); letters(10 + i, i % 3, i > 2, "Hello"); }
    create(20, 1, 15, BN_KIND_INPUT, 0); place(20, 0, 220, 200, 30); field(20, FALSE, "Hello");
    create(21, 1, 20, BN_KIND_INPUT, 0); place(21, 200, 220, 200, 30); field(21, TRUE, "Hello");
    end();
    shoot();
    check(dot_at(5, 50) == 0xff0000 && dot_at(50, 5) == 0xff0000 && dot_at(50, 50) == 0x0000ff, "what is cut off is cut off inside the border");
    check(dot_at(14, 14) == 0xff0000 && dot_at(18, 18) == 0x0000ff, "along its inner corner, too");
    check(dot_at(115, 50) == 0xff0000 && dot_at(160, 5) == 0xff0000 && dot_at(160, 95) == 0xff0000 && dot_at(160, 50) == 0x0000ff, "and so is what scrolls");
    check(dot_at(223, 3) == 0xffffff && dot_at(316, 96) == 0xffffff && dot_at(270, 50) == 0xff0000, "a picture has the corners of its box");
    for (int k = 0; k < 2; k++) {
        int l[3], r[3];
        for (int i = 0; i < 3; i++) ink(k * 200, k * 200 + 200, 110 + i * 30, 20, &l[i], &r[i]);
        gboolean ok = l[0] < k * 200 + 4 && abs(l[1] + r[1] - (k * 400 + 200)) < 4 && r[2] > k * 200 + 196 && r[0] - l[0] > 15;
        if (!ok) fprintf(stderr, "      ink %d-%d %d-%d %d-%d\n", l[0], r[0], l[1], r[1], l[2], r[2]);
        check(ok, k ? "and so does one that can be selected" : "a text of one line stands at the start, in the middle or at the end of a wider box");
    }
    for (uint64_t id = 20; id < 22; id++) {
        int before = 0, after = 0, x = id == 20 ? 0 : 200;
        for (int i = x; i < x + 40; i++) for (int k = 220; k < 250; k++) before += dot_at(i, k) == 0xffffff;
        begin(); u8(BN_OP_FOCUS); u64(id); u8(BN_OP_SELECT); u64(id); u64(0); u64(5); end();
        shoot();
        for (int i = x; i < x + 40; i++) for (int k = 220; k < 250; k++) after += dot_at(i, k) == 0xffffff;
        check(before - after > 200, id == 20 ? "what is selected in a field is seen" : "and in a text area");
    }
    begin(); remove_it(1); end();
    drain(0);
}

/* Each part of a look with numbers that an app gets wrong, such as after a division by nothing:
 * drawing has to end, and soon. */
static void extremes(void) {
    static const float sizes[] = {0, 0.001f, 100, 5e4f, 1e7f}, numbers[] = {1e-6f, 40, 5e4f, 1e7f};
    static const char *const parts[] = {"nothing", "gradients", "radius", "border", "shadow", "outline", "blur", "transform", "drawing"};
    double worst = 0;
    int slow = 0;
    for (uint32_t part = 1; part < G_N_ELEMENTS(parts); part++) for (uint32_t i = 0; i < 5; i++) for (uint32_t k = 0; k < 4; k++) for (uint8_t kind = 0; kind < 6; kind++) {
        float w = sizes[i], x = numbers[k];
        if (part != 1 && part != 3 && part != 8 && kind > 1) continue;
        begin();
        create(1, 0, 0, part == 8 ? BN_KIND_CANVAS : BN_KIND_VIEW, 0);
        u8(BN_OP_FRAME); u64(1); f32(5); f32(5); f32(w); f32(i % 2 ? w : 100); for (int n = 0; n < 4; n++) f32(0);
        u8(BN_OP_LOOK); u64(1);
        u32(1u | (part == 1 ? 2u : part == 2 ? 4u : part == 3 ? 12u : part == 4 ? 20u : part == 5 ? 36u : part == 6 ? 512u : part == 7 ? 256u : 0u));
        u32(0x3060c0ff);
        if (part == 1) { u16(1); u8(kind % 3); f32(x); f32(0.5f); f32(x); u8(kind > 2); u16(3); u32(0xff0000ff); f32(0); u32(0xff00ff); f32(k == 0 ? x : 0.5f); u32(0xffff); f32(1); }
        if (part >= 2 && part <= 5) for (int n = 0; n < 4; n++) f32(part == 2 || kind > 2 ? x : 8);
        if (part == 3) { u8(kind % 3); for (int n = 0; n < 4; n++) f32(kind > 2 ? 4 : x); for (int n = 0; n < 4; n++) u32(0x102030ff + (uint32_t)n * 0x20000000); }
        if (part == 4) { u16(1); f32(2); f32(2); f32(kind ? x : 4); f32(kind ? 2 : x); u32(0x80); u8(kind); }
        if (part == 5) { u8(0); f32(kind ? x : 2); f32(kind ? 2 : x); u32(0xff); }
        if (part == 7) { f32(kind ? x : 0); f32(0); f32(kind ? 1 : x); f32(1); f32(kind ? x : 0); f32(0); f32(0); f32(0.5f); f32(0.5f); }
        if (part == 6) f32(x);
        if (part == 8) {
            u8(BN_OP_CONTENT); u64(1);
            guint at = out->len;
            u32(0);
            u32(6); u8(20); f32(0); u16(2); f32(kind > 2 ? x : 2); f32(kind > 2 ? x : 2); u8(16); f32(kind == 1 ? x : 2);
            u8(44); f32(kind == 2 ? x : 20); f32(20); f32(kind == 0 ? x : 9); f32(0); f32(kind == 4 ? x : 6.3f); u8(0);
            u8(9); u8(8); u8(0); u8(13); for (int n = 0; n < 4; n++) f32(x);
            uint32_t len = out->len - at - 4;
            memcpy(out->data + at, &len, 4);
        }
        end();
        if (g_getenv("BN_SHOW")) fprintf(stderr, "      %s (%u) of %g on %g points\n", parts[part], kind, (double)x, (double)w);
        double from = bn_now();
        bn_want_frame();
        while (next(8000).kind != BN_EV_FRAME && bn_now() - from < 8000) {}
        drain(0);
        double took = bn_now() - from;
        worst = MAX(worst, took);
        if (took > 5000 && slow++ < 20) fprintf(stderr, "      %s (%u) of %g on %g points took %.0f ms\n", parts[part], kind, (double)x, (double)w, took);
        begin(); remove_it(1); end();
    }
    fprintf(stderr, "      the slowest took %.0f ms\n", worst);
    check(!slow, "views with senseless numbers are drawn in time");
}

/* ---- memory ---- */

static long resident(void) {
    long pages = 0, all;
    FILE *f = fopen("/proc/self/statm", "r");
    if (!f || fscanf(f, "%ld %ld", &all, &pages) != 2) pages = 0;
    if (f) fclose(f);
    return pages * 4; /* KiB */
}

/* What is allocated, without the gaps that the allocator keeps. */
static long in_use(void) {
    struct mallinfo2 m = mallinfo2();
    return (long)((m.uordblks + m.hblkhd) / 1024);
}

/* Without drawing, what is in use has to stay the same to the end. Drawing fills the caches of Cairo
 * and Pango for a long time, so there only the size of the process is looked at. */
static void many_updates(uint32_t updates, gboolean drawn) {
    long at[5], used[5];
    quick = TRUE;
    for (uint32_t i = 0; i < updates; i++) {
        g_rand_set_seed(dice, i % 200);
        begin();
        for (uint64_t id = 1; id < 25; id++) {
            uint32_t kind = roll(7);
            create(id, id > 4 && one_in(3) ? 1 : 0, 0, id == 1 ? BN_KIND_VIEW : kind, 0);
            u8(BN_OP_LOOK); u64(id); look();
            u8(BN_OP_CONTENT); u64(id); content(id == 1 ? BN_KIND_VIEW : kind);
            wants(id, g_rand_int(dice) & 0xfff);
            u8(BN_OP_ACCESS); u64(id); access_of();
        }
        u8(BN_OP_FOCUS); u64(1 + roll(24));
        end();
        poke();
        if (drawn) drain(i % 10 ? 0 : 15);
        begin();
        for (uint64_t id = 1; id < 25; id++) remove_it(id);
        end();
        drain(0);
        if (i % (updates / 5) == updates / 5 - 1) {
            uint32_t fifth = i / (updates / 5);
            at[fifth] = resident();
            used[fifth] = in_use();
            fprintf(stderr, "      %u updates: %ld KiB resident, %ld KiB in use (%.0f ms)\n", i + 1, at[fifth], used[fifth], bn_now());
        }
    }
    if (drawn) check(at[4] - at[1] < at[1] / 20, "memory levels off while the views are drawn");
    else check(used[4] - used[1] < used[1] / 200, "views that come and go leave nothing behind");
}

/* ---- drawings ---- */

enum { SIDE = 40 };
static cairo_surface_t *paper;
static uint32_t steps;

static void op(uint8_t code) { u8(code); steps++; }
static void begin_drawing(void) { g_byte_array_set_size(out, 0); steps = 0; u32(0); }

/* Paints what `out` holds on new paper. The bytes have to be read to their end, not less nor more. */
static gboolean painted(void) {
    if (paper) cairo_surface_destroy(paper);
    paper = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, SIDE, SIDE);
    cairo_t *cr = cairo_create(paper);
    BnIn in = {out->data, out->data + out->len, 0};
    bn_canvas_paint(cr, &in, bn_pango(), (GdkRGBA){0, 0, 0, 1});
    gboolean fine = !in.bad && in.p == in.end && cairo_status(cr) == CAIRO_STATUS_SUCCESS;
    if (!fine) fprintf(stderr, "      bad %d, %td bytes left, %s\n", in.bad, in.end - in.p, cairo_status_to_string(cairo_status(cr)));
    cairo_destroy(cr);
    cairo_surface_flush(paper);
    return fine;
}

static gboolean draw_it(void) { memcpy(out->data, &steps, 4); return painted(); }

/* Red, green, blue and alpha, as the wire has them. The colors are already dimmed by the alpha. */
static uint32_t at(int x, int y) {
    uint32_t c;
    memcpy(&c, cairo_image_surface_get_data(paper) + y * cairo_image_surface_get_stride(paper) + x * 4, 4);
    return c << 8 | c >> 24;
}

static gboolean about(uint32_t c, uint32_t want) {
    for (int i = 0; i < 32; i += 8) if (abs((int)(c >> i & 255) - (int)(want >> i & 255)) > 2) return FALSE;
    return TRUE;
}

static void points(uint8_t code, int n, const float *x) { op(code); for (int i = 0; i < n; i++) f32(x[i]); }
#define P(code, ...) points(code, sizeof((float[]){__VA_ARGS__}) / 4, (float[]){__VA_ARGS__})
static void fill_with(uint32_t c) { op(14); u8(0); u32(c); }
static void stroke_with(uint32_t c, float width) { op(15); u8(0); u32(c); P(16, width); }
static void fill(uint8_t rule) { op(8); u8(rule); }

static const uint32_t RED = 0xff0000ff, BLUE = 0x0000ffff;

static void lines(void) {
    begin_drawing();
    stroke_with(RED, 4);
    op(7); P(40, 8, 20); P(41, 32, 20); op(9);
    check(draw_it() && at(20, 19) == RED && at(20, 23) == 0 && at(6, 20) == 0, "a line has its color, width and ends");
    begin_drawing();
    stroke_with(RED, 6);
    op(17); u8(1); op(18); u8(1);
    op(7); P(40, 8, 20); P(41, 32, 20); op(9);
    check(draw_it() && at(6, 20) == RED && at(3, 20) == 0, "round ends");
    begin_drawing();
    stroke_with(RED, 4);
    op(20); f32(0); u16(2); f32(8); f32(6);
    op(7); P(40, 4, 20); P(41, 36, 20); op(9);
    check(draw_it() && at(8, 20) == RED && at(15, 20) == 0 && at(22, 20) == RED && at(29, 20) == 0, "dashes");
}

static void fills(void) {
    begin_drawing();
    P(21, 0.5f); fill_with(RED); P(11, 5, 5, 20, 20);
    P(21, 1); fill_with(BLUE); P(11, 28, 28, 8, 8);
    check(draw_it() && about(at(10, 10), 0x80000080) && at(30, 30) == BLUE && at(26, 26) == 0, "a faint area, and none after it");
    begin_drawing();
    fill_with(RED); P(11, 0, 0, 40, 40);
    op(22); u8(6); P(21, 0.5f); P(11, 0, 0, 20, 40);
    check(draw_it() && about(at(10, 10), 0x80000080) && at(30, 10) == RED, "a faint eraser takes away half");
    begin_drawing();
    fill_with(RED); P(11, 0, 0, 40, 40); P(13, 10, 10, 10, 10);
    check(draw_it() && at(15, 15) == 0 && at(5, 5) == RED, "clearing");
    for (uint8_t rule = 0; rule < 2; rule++) {
        begin_drawing();
        fill_with(RED);
        op(7); P(47, 5, 5, 30, 30); P(47, 15, 15, 10, 10); fill(rule);
        check(draw_it() && at(8, 8) == RED && at(20, 20) == (rule ? 0 : RED), rule ? "an area with a hole" : "an area in an area");
    }
    begin_drawing();
    op(14); u8(1); f32(0); f32(0); f32(40); f32(0); u16(2); u32(RED); f32(0); u32(BLUE); f32(1);
    P(11, 0, 0, 40, 40);
    check(draw_it() && at(1, 20) >> 24 > 230 && (at(38, 20) >> 8 & 255) > 230 && about(at(19, 20), 0x82007dff), "from one color to the other");
    begin_drawing();
    op(14); u8(3); f32(0); f32(0.5f); f32(0.5f); u16(2); u32(RED); f32(0); u32(BLUE); f32(1);
    P(4, 40, 40); P(11, 0, 0, 1, 1);
    check(draw_it() && at(38, 22) >> 24 > 245 && about(at(19, 1), 0x4000bfff) && (at(38, 18) >> 8 & 255) > 240, "from one color to the other around a point");
    begin_drawing();
    op(23); f32(10); f32(10); f32(0); u32(0x00000080);
    fill_with(RED); P(11, 5, 5, 15, 15);
    check(draw_it() && at(10, 10) == RED && about(at(25, 25), 0x80) && at(35, 35) == 0, "a shadow");
}

static void shapes(void) {
    begin_drawing();
    fill_with(RED);
    op(7); P(44, 20, 20, 15, 0, 20); u8(0); fill(0);
    check(draw_it() && at(20, 20) == RED && at(20, 6) == RED && at(8, 8) == 0, "more than a turn is a circle");
    begin_drawing();
    fill_with(RED);
    op(7); P(44, 20, 20, 15, 0, (float)G_PI); u8(1); fill(0);
    check(draw_it() && at(20, 10) == RED && at(20, 30) == 0, "half a circle, against the clock");
    begin_drawing();
    fill_with(RED);
    op(7); P(46, 20, 20, 18, 6, (float)G_PI / 2, 0, 7); u8(0); fill(0);
    check(draw_it() && at(20, 5) == RED && at(5, 20) == 0, "a turned ellipse");
    begin_drawing();
    fill_with(RED);
    op(7); P(48, 0, 0, 40, 40, 20, 0, 0, 0); fill(0);
    check(draw_it() && at(2, 2) == 0 && at(37, 2) == RED && at(37, 37) == RED, "one round corner");
    begin_drawing();
    stroke_with(RED, 4);
    op(7); P(40, 0, 4); P(45, 36, 4, 36, 40, 20); P(41, 36, 40); op(9);
    check(draw_it() && at(8, 4) == RED && at(30, 10) == RED && at(36, 4) == 0 && at(36, 34) == RED, "a line around a corner");
    begin_drawing();
    stroke_with(RED, 3);
    op(7); P(40, 2, 2); P(42, 38, 2, 38, 38); op(9);
    op(7); P(40, 2, 38); P(43, 2, 38, 2, 38, 18, 22); op(49); op(9);
    check(draw_it() && at(29, 11) == RED && at(20, 20) == 0 && at(10, 30) == RED, "curves");
}

static void states(void) {
    begin_drawing();
    fill_with(RED);
    op(1); fill_with(BLUE); P(3, 20, 0); P(4, 2, 2); P(11, 0, 0, 5, 5); op(2);
    P(11, 0, 30, 5, 5);
    check(draw_it() && at(29, 9) == BLUE && at(31, 9) == 0 && at(2, 32) == RED && at(2, 2) == 0, "what was saved comes back");
    begin_drawing();
    fill_with(RED);
    P(6, 0, 1, -1, 0, 40, 0); P(11, 0, 0, 10, 20);
    check(draw_it() && at(30, 5) == RED && at(5, 5) == 0 && at(30, 15) == 0, "a matrix");
    begin_drawing();
    fill_with(RED);
    op(1); op(7); P(47, 0, 0, 20, 40); op(10); u8(0); P(11, 0, 0, 40, 20); op(2);
    P(11, 30, 30, 5, 5);
    check(draw_it() && at(10, 10) == RED && at(30, 10) == 0 && at(32, 32) == RED, "a clip ends with what was saved");
    /* What draws at once leaves the path that is being made alone. */
    begin_drawing();
    fill_with(RED);
    op(7); P(47, 0, 0, 10, 10);
    P(11, 30, 0, 5, 5);
    P(27, 0, 0, 1, 1, 15, 15, 10, 10); str(DOT);
    op(26); f32(0); f32(30); f32(0); u8(0); str("i");
    fill_with(BLUE); fill(0);
    check(draw_it() && at(5, 5) == BLUE && at(32, 2) == RED && at(20, 20) != 0 && at(20, 20) != BLUE && at(12, 12) == 0, "a picture in the middle of a path");
}

static void writing(void) {
    int left = 0, right = 0;
    begin_drawing();
    op(24); u32(RED); f32(14); u16(700); u8(0); f32(0); f32(0); u8(0); u8(0); u32(0); str("");
    fill_with(RED);
    op(25); u8(2); u8(1);
    op(26); f32(20); f32(5); f32(0); u8(0); str("mm");
    gboolean fine = draw_it();
    for (int y = 0; y < SIDE; y++) for (int x = 0; x < SIDE; x++) if (at(x, y) & 255) { if (x < 20) left++; else right++; }
    check(fine && left > 30 && right < 5, "a text ends where it should");
}

static void drawings(uint32_t random) {
    lines();
    fills();
    shapes();
    states();
    writing();
    int misread = 0;
    for (uint32_t i = 0; i < random; i++) {
        g_rand_set_seed(dice, i);
        g_byte_array_set_size(out, 0);
        drawing();
        double from = bn_now();
        gboolean fine = painted();
        if (!fine) misread++;
        if (fine && bn_now() - from < 1000) continue;
        fprintf(stderr, "      drawing %u took %.0f ms\n", i, bn_now() - from);
        if (!g_getenv("BN_KEEP")) continue;
        char *path = g_strdup_printf("%s/drawing-%u", g_getenv("BN_KEEP"), i);
        g_file_set_contents(path, (const char *)out->data, out->len, NULL);
        g_free(path);
    }
    check(misread == 0, "random drawings are read to their end");
    cairo_surface_destroy(paper);
    paper = NULL;
}

/* ---- speed ---- */

static void label(uint64_t id, const char *text) {
    u8(BN_OP_CONTENT); u64(id);
    u32(1 + 4 + 1 + 1 + 4 + 4 + (uint32_t)strlen(text) + 4 + 4 + 4 + 2 + 1 + 4 + 4 + 1 + 1 + 4 + 4);
    u8(0); u32(0); u8(0); u8(1); u32(1); str(text); str("");
    u32(0x202020ff); f32(14); u16(400); u8(0); f32(0); f32(0); u8(0); u8(0); u32(0); str("");
}

/* Where in a box 300 points wide a text begins, seen from the left, and where it ends. */
static void reach_of(const char *text, uint8_t align, int *from, int *to) {
    begin();
    label(1, text);
    guint at = 4 + 1 + 8 + 4; /* the version, the operation, the view and the length */
    out->data[at] = align;
    BnIn in = {out->data + at, out->data + out->len, 0};
    PangoLayout *l = bn_text_layout(bn_pango(), &in, NULL, 300, NULL);
    PangoRectangle r;
    pango_layout_get_pixel_extents(l, NULL, &r);
    *from = r.x;
    *to = r.x + r.width;
    g_object_unref(l);
}

/* Texts begin at the side where the window's language does, whatever they are written in. */
static void sides(void) {
    static const char *const texts[] = {"Open the file", "\u05e4\u05ea\u05d7 \u05e7\u05d5\u05d1\u05e5", "123"};
    GtkTextDirection usual = gtk_widget_get_default_direction();
    for (int rtl = 0; rtl < 2; rtl++) {
        gtk_widget_set_default_direction(rtl ? GTK_TEXT_DIR_RTL : GTK_TEXT_DIR_LTR);
        bn_pango_reset();
        gboolean fine = TRUE;
        for (guint i = 0; i < G_N_ELEMENTS(texts); i++) {
            int from, to;
            reach_of(texts[i], BN_ALIGN_START, &from, &to);
            fine = fine && (rtl ? to >= 299 && from > 150 : from == 0 && to < 150);
            reach_of(texts[i], BN_ALIGN_END, &from, &to);
            fine = fine && (rtl ? from == 0 && to < 150 : to >= 299 && from > 150);
        }
        check(fine, rtl ? "texts begin at the right in a window that is read from there" : "texts begin at the left");
    }
    gtk_widget_set_default_direction(usual);
    bn_pango_reset();
}

/* Applies the buffer, waits for the frame, and returns how long both took. */
static double shown_after(void) {
    double from = bn_now();
    end();
    bn_want_frame();
    while (next(5000).kind != BN_EV_FRAME) {}
    /* A second one comes only when the first is drawn. */
    bn_want_frame();
    while (next(5000).kind != BN_EV_FRAME) {}
    return bn_now() - from;
}

/* A list of 10,000 rows with a text in each. */
static void speed(void) {
    enum { ROWS = 10000 };
    begin();
    create(1, 0, 0, BN_KIND_SCROLL, 0);
    u8(BN_OP_CONTENT); u64(1); u32(3); u8(0); u8(1); u8(1);
    u8(BN_OP_EXTENT); u64(1); f32(200); f32(ROWS * 20);
    for (uint32_t i = 0; i < ROWS; i++) {
        uint64_t row = 10 + i * 2;
        create(row, 1, i ? row - 2 : 0, BN_KIND_VIEW, 0);
        create(row + 1, row, 0, BN_KIND_TEXT, 0);
        u8(BN_OP_FRAME); u64(row); f32(0); f32((float)i * 20); f32(200); f32(20); for (int n = 0; n < 4; n++) f32(0);
        u8(BN_OP_FRAME); u64(row + 1); f32(4); f32(0); f32(190); f32(20); for (int n = 0; n < 4; n++) f32(0);
        char t[32];
        g_snprintf(t, sizeof t, "Row %u", i);
        label(row + 1, t);
    }
    fprintf(stderr, "      20001 views: first frame %.1f ms\n", shown_after());
    double change = 0, scroll = 0;
    for (uint32_t i = 0; i < 20; i++) {
        begin(); label(11, i % 2 ? "Changed" : "Again"); change += shown_after() / 20;
        begin(); u8(BN_OP_SCROLL_TO); u64(1); f32(0); f32((float)(i + 1) * 37); u8(0); scroll += shown_after() / 20;
    }
    fprintf(stderr, "      a change %.1f ms, a step of scrolling %.1f ms, each with two frames\n", change, scroll);
    double from = bn_now();
    begin(); remove_it(1); end();
    fprintf(stderr, "      removing all %.1f ms\n", bn_now() - from);
    check(*views() == 0, "a long list comes and goes");
}

static void frame(uint64_t id, float x, float y, float w, float h) { u8(BN_OP_FRAME); u64(id); f32(x); f32(y); f32(w); f32(h); for (int n = 0; n < 4; n++) f32(0); }

/* The color the window shows there, near its corner. */
static uint32_t seen(int x, int y) {
    GdkPaintable *window = gtk_widget_paintable_new(GTK_WIDGET(bn_stage));
    GtkSnapshot *snap = gtk_snapshot_new();
    gdk_paintable_snapshot(window, snap, 500, 400);
    GskRenderNode *node = gtk_snapshot_free_to_node(snap);
    paper = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, SIDE, SIDE);
    cairo_t *cr = cairo_create(paper);
    if (node) { gsk_render_node_draw(node, cr); gsk_render_node_unref(node); }
    cairo_destroy(cr);
    cairo_surface_flush(paper);
    uint32_t c = at(x, y);
    cairo_surface_destroy(paper);
    paper = NULL;
    g_object_unref(window);
    return c;
}

/* What was below the edge of a list shows as soon as the list gets taller. */
static void more_room(void) {
    begin();
    create(1, 0, 0, BN_KIND_SCROLL, 0);
    u8(BN_OP_CONTENT); u64(1); u32(3); u8(0); u8(1); u8(1);
    u8(BN_OP_EXTENT); u64(1); f32(60); f32(400);
    frame(1, 0, 0, 60, 15);
    for (uint64_t row = 2; row < 22; row++) {
        create(row, 1, row > 2 ? row - 1 : 0, BN_KIND_VIEW, 0);
        frame(row, 0, (float)(row - 2) * 20, 60, 20);
        u8(BN_OP_LOOK); u64(row); u32(1); u32(BLUE);
    }
    shown_after();
    gboolean before = about(seen(10, 10), BLUE) && !about(seen(10, 30), BLUE);
    begin(); frame(1, 0, 0, 60, 40); shown_after();
    check(before && about(seen(10, 30), BLUE), "a taller list shows more rows at once");
    begin(); remove_it(1); end();
}

int main(int argc, char **argv) {
    const char *mode = argc > 1 ? argv[1] : "all";
    uint32_t seeds = argc > 2 ? (uint32_t)atoi(argv[2]) : 60;
    out = g_byte_array_new();
    dice = g_rand_new_with_seed(1);
    g_log_set_writer_func(on_log, NULL, NULL);
    if (!strcmp(mode, "desktop")) {
        int r = dark_and_light();
        if (r >= 0) return r;
        fprintf(stderr, "%d passed, %d failed\n", passed, failed);
        return failed ? 1 : 0;
    }
    if (!bn_open((const uint8_t *)"Host", 4, 500, 400)) { fprintf(stderr, "no display\n"); return 2; }
    begin();
    end();
    drain(50);
    if (!strcmp(mode, "all")) {
        events_of_the_gone();
        focus_on_the_way_out();
        composing(FALSE);
        composing(TRUE);
        typing_ahead(FALSE);
        typing_ahead(TRUE);
        modal();
        input();
        pictures();
        ends();
        drawings(50 * seeds);
        sides();
        more_room();
        extremes();
        cut_short();
        broken_bytes(100 * seeds);
        random_updates(seeds, 60);
    } else if (!strcmp(mode, "input")) {
        input();
    } else if (!strcmp(mode, "pictures")) {
        pictures();
    } else if (!strcmp(mode, "drawings")) {
        drawings(50 * seeds);
    } else if (!strcmp(mode, "sides")) {
        sides();
    } else if (!strcmp(mode, "room")) {
        more_room();
    } else if (!strcmp(mode, "speed")) {
        speed();
    } else if (!strcmp(mode, "extremes")) {
        extremes();
    } else if (!strcmp(mode, "broken")) {
        broken_bytes(100 * seeds);
    } else {
        uint32_t updates = argc > 2 ? (uint32_t)atoi(argv[2]) : 10000;
        many_updates(updates, FALSE);
        many_updates(updates / 2, TRUE);
    }
    bn_close();
    check(complaints == 0, "GTK had nothing to complain about");
    fprintf(stderr, "%d passed, %d failed\n", passed, failed);
    return failed ? 1 : 0;
}
