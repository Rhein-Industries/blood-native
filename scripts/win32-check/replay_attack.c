/* What a core with a fault, a hasty user or a broken file could do to the host: changes that are cut
 * short or make no sense, a tree that changes while the mouse, the keyboard and a screen reader are
 * at it, senseless numbers, and thousands of updates, after which nothing may be left. */
#include "replay.h"
#include <imm.h>
#include <psapi.h>

uint32_t rounds = 60;
static uint32_t first; /* the round that the attack starts with */

/* ---- chance, the same every time ---- */

static uint64_t dice = 1;
static void seed(uint32_t n) { dice = (n + 1) * 0x9e3779b97f4a7c15ull; }
static uint32_t any_number(void) {
    dice ^= dice << 13;
    dice ^= dice >> 7;
    dice ^= dice << 17;
    return (uint32_t)(dice >> 32);
}
static uint32_t roll(uint32_t n) { return any_number() % n; }
static BOOL one_in(uint32_t n) { return roll(n) == 0; }

static BOOL quick; /* leaves out what takes long to draw */

/* Mostly sizes that occur, now and then ones that do not. */
static double number(void) {
    static const float odd[] = {0, -1, 0.5f, 1e6f, -1e6f, 1e-30f, 1e30f, -1e30f, NAN, INFINITY, -INFINITY};
    return !quick && one_in(20) ? odd[roll(ARRAYSIZE(odd))] : roll(30000) / 100.0;
}
static const char *words(void) {
    static const char *const all[] = {"", "x", "Hello", "several words that need more than one line", "Gr\xc3\xbc\xc3\x9f\x65", "\xd7\xa9\xd7\x9c\xd7\x95\xd7\x9d", "a\nb\nc",
        "\xf0\x9f\x98\x80", "broken \xff\xc3 bytes", "&Amp && ampersand", "\xd8\xa7\xd9\x84\xd8\xb9 abc \xd7\xa9", "\xf0\x9f\x91\xa8\xe2\x80\x8d\xf0\x9f\x91\xa9", "\t\r\n\x01"};
    return all[roll(ARRAYSIZE(all))];
}

/* ---- changes at random ---- */

static void any_style(void) {
    static const char *const families[] = {"", "Times New Roman", "monospace, \"No Such Font\"", "a name that is far longer than any name of a font may be on Windows, which is 32 letters"};
    put32(roll(2) ? any_number() : 0); putf(one_in(2) ? 0 : number()); put16(roll(3) * 400); put8(roll(2));
    putf(one_in(2) ? 0 : number()); putf(one_in(3) ? number() : 0); put8(roll(5)); put8(roll(6)); put32(one_in(4) ? any_number() : 0);
    puts_(families[roll(4)]);
}
static void stops(void) {
    uint32_t n = roll(5);
    put16(n);
    for (uint32_t i = 0; i < n; i++) { put32(any_number()); putf(one_in(8) ? number() : i / 4.0); }
}
static void look(void) {
    uint32_t f = any_number() & 0x3fff;
    if (!one_in(6)) f &= ~2048u; /* mostly to be seen */
    if (quick || !one_in(8)) f &= ~512u;
    put32(f);
    if (f & 1) put32(any_number());
    if (f & 2) { uint32_t n = roll(3); put16(n); while (n--) { put8(roll(4)); putf(number()); putf(0.5); putf(number()); put8(roll(2)); stops(); } }
    if (f & 4) for (int i = 0; i < 4; i++) putf(number());
    if (f & 8) { put8(roll(5)); for (int i = 0; i < 4; i++) putf(roll(9)); for (int i = 0; i < 4; i++) put32(any_number()); }
    if (f & 16) { uint32_t n = roll(4); put16(n); while (n--) { for (int i = 0; i < 4; i++) putf(!quick && one_in(50) ? number() : roll(12)); put32(any_number()); put8(roll(2)); } }
    if (f & 32) { put8(roll(4)); putf(roll(4)); putf(roll(4)); put32(any_number()); }
    if (f & 64) putf(one_in(9) ? number() : 0.5);
    if (f & 256) for (int i = 0; i < 9; i++) putf(i == 2 || i == 3 ? roll(3) : number());
    if (f & 512) putf(one_in(9) ? number() : 2);
    if (f & 1024) put8(roll(30));
    if (f & 8192) { putf(one_in(5) ? number() : 30); putf(roll(20)); put32(any_number() & 31); putf(0.4); putf(0); putf(0.2); putf(1); }
}

/* A red point as a picture inside its address. */
#define DOT "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR42mP8z8DwHwAFBQIAX8jx0gAAAABJRU5ErkJggg=="

static void drawing(void) {
    static const uint8_t numbers[] = {[3] = 2, [4] = 2, [5] = 1, [6] = 6, [11] = 4, [12] = 4, [13] = 4, [16] = 1, [19] = 1, [21] = 1, [40] = 2, [41] = 2, [42] = 4, [43] = 6, [45] = 5, [47] = 4, [48] = 8};
    static const uint8_t ops[] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 40, 41, 42, 43, 44, 45, 46, 47, 48, 49};
    uint32_t n = roll(40);
    put32(n);
    while (n--) {
        uint8_t code = ops[roll(ARRAYSIZE(ops))];
        put8(code);
        if (code == 8 || code == 10 || code == 17 || code == 18 || code == 22) { put8(roll(30)); continue; }
        if (code == 14 || code == 15) {
            uint32_t kind = roll(4);
            put8(kind);
            if (!kind) { put32(any_number()); continue; }
            for (int i = 0; i < (kind == 1 ? 4 : kind == 2 ? 6 : 3); i++) putf(number());
            stops();
            continue;
        }
        if (code == 20) { putf(number()); uint32_t k = roll(4); put16(k); while (k--) putf(number()); continue; }
        if (code == 23) { putf(2); putf(2); putf(roll(12)); put32(any_number()); continue; }
        if (code == 24) { any_style(); continue; }
        if (code == 25) { put8(roll(4)); put8(roll(5)); continue; }
        if (code == 26) { putf(number()); putf(number()); putf(one_in(2) ? number() : 0); put8(roll(2)); puts_(words()); continue; }
        if (code == 27) { for (int i = 0; i < 8; i++) putf(number()); puts_(one_in(2) ? DOT : "C:\\nowhere.png"); continue; }
        if (code == 44) { for (int i = 0; i < 5; i++) putf(number()); put8(roll(2)); continue; }
        if (code == 46) { for (int i = 0; i < 7; i++) putf(number()); put8(roll(2)); continue; }
        if (code < ARRAYSIZE(numbers)) for (int i = 0; i < numbers[code]; i++) putf(number());
    }
}

static void content(uint32_t kind) {
    size_t at = open_part();
    switch (kind) {
    case BN_KIND_TEXT: {
        uint32_t n = roll(4);
        put8(roll(5)); put32(roll(4)); put8(one_in(4)); put8(roll(2)); put32(n);
        while (n--) { puts_(words()); puts_(one_in(4) ? "https://example.org/" : ""); any_style(); }
        break;
    }
    case BN_KIND_IMAGE: put8(roll(6)); put32(one_in(3) ? any_number() : 0); putf(roll(3)); puts_(one_in(2) ? DOT : one_in(2) ? "data:broken" : "C:\\nowhere.png"); break;
    case BN_KIND_SCROLL:
        put8(roll(2)); put8(roll(2)); put8(roll(2));
        if (one_in(3)) break;
        put8(!one_in(5)); put8(roll(4)); put8(roll(2)); putf(one_in(4) ? number() : 0); putf(one_in(4) ? number() : 0);
        for (int i = 0; i < 4; i++) putf(one_in(5) ? number() : 0);
        putf(one_in(4) ? number() : 1); putf(one_in(2) ? number() : 1); put8(roll(3)); put8(roll(4));
        break;
    case BN_KIND_INPUT: put8(roll(9)); put8(roll(5)); put8(roll(2)); put8(one_in(5)); put32(one_in(3) ? roll(9) : 0); put32(any_number()); any_style(); puts_(words()); puts_(words()); break;
    case BN_KIND_CANVAS: drawing(); break;
    case BN_KIND_CONTROL: put8(roll(7)); putd(one_in(9) ? number() : roll(100) / 100.0); putd(one_in(9) ? number() : 0); putd(one_in(9) ? number() : 1); puts_(words()); break;
    default: break;
    }
    close_part(at);
}
static void random_access(void) {
    uint32_t told = any_number() & (one_in(3) ? 0x100fff : 0xfff);
    put8(roll(52)); put32(told);
    for (int i = 0; i < 4; i++) put8(roll(5));
    puts_(words()); puts_(words()); puts_(words());
    if (told & 256) put32(roll(7));
    if (told & 512) { put32(roll(9)); put32(roll(9)); }
    if (told & 1024) for (int i = 0; i < 3; i++) putd(number());
    if (told & 2048) for (int i = 0; i < 3; i++) put64(roll(80));
    if (told & 0x100000) {
        uint32_t n = roll(4);
        puts_(words()); put64(0); put64(roll(20)); put64(roll(20));
        for (int i = 0; i < 4; i++) putf(number());
        put32(n);
        while (n--) { put64(roll(20)); put64(roll(20)); for (int i = 0; i < 4; i++) putf(number()); }
    }
}

enum { NODES = 60 };
static uint32_t kinds[NODES]; /* what the last buffer said a node is */

static void change_one(void) {
    uint64_t id = roll(NODES);
    switch (roll(24)) {
    case 20:
        op(BN_OP_TOUCH, id);
        for (int i = 0; i < 4; i++) putf(one_in(4) ? number() : roll(20));
        put8(roll(one_in(2) ? 256 : 16)); put8(one_in(3)); putf(one_in(3) ? 300 : 0); put8(roll(5));
        break;
    case 21:
        if (one_in(2)) {
            op(BN_OP_TYPING, id);
            for (int i = 0; i < 7; i++) put8(roll(4));
            put8(roll(5)); put32(one_in(2) ? any_number() : 0); put32(one_in(2) ? any_number() : 0); put8(roll(8)); put32(roll(32)); putd(one_in(3) ? number() : 0);
        } else if (one_in(2)) {
            uint32_t n = roll(4);
            op(BN_OP_MENU, id); put16(n);
            while (n--) { puts_(words()); puts_(words()); }
        } else {
            uint32_t n = roll(3);
            op(BN_OP_CARRY, id); put16(n);
            while (n--) puts_("C:\\nowhere.txt");
            puts_(words());
        }
        break;
    case 22: case 23:
        switch (roll(11)) {
        case 0: command(BN_OP_FINGER); put32(roll(5)); put64(one_in(2) ? 0 : id); break;
        case 1: command(BN_OP_TAKE_DROP); put8(roll(2)); break;
        case 2: op(BN_OP_INSERT, id); puts_(words()); break;
        case 3: op(BN_OP_END_COMPOSING, id); break;
        case 4: command(BN_OP_EDIT); put8(roll(8)); put64(one_in(3) ? 0 : id); break;
        case 5: { uint32_t n = roll(4); command(BN_OP_TAKE_KEYS); put16(n); while (n--) { put32(roll(3)); puts_(one_in(3) ? "*" : one_in(2) ? "a" : "Enter"); } break; }
        case 6: command(BN_OP_TYPE_INTO); put64(one_in(2) ? 0 : id); break;
        case 7: op(BN_OP_ZOOM_TO, id); putf(number()); putf(number()); putf(number()); put8(roll(2)); break;
        default: command(BN_OP_PASS_KEY); put8(roll(2));
        }
        break;
    case 0: case 1: case 2: case 3: {
        uint32_t kind = one_in(2) ? BN_KIND_VIEW : roll(one_in(20) ? 9 : 7);
        kinds[id] = kind;
        op(BN_OP_CREATE, id); put64(one_in(3) ? 0 : roll(NODES)); put64(one_in(2) ? 0 : roll(NODES)); put8(kind); put32(one_in(6) ? roll(3) : 0); put8(roll(50));
        break;
    }
    case 4: op(BN_OP_REMOVE, id); break;
    case 5: op(BN_OP_MOVE, id); put64(roll(NODES)); break;
    case 6: case 7: case 8: op(BN_OP_FRAME, id); for (int i = 0; i < 4; i++) putf(number()); for (int i = 0; i < 4; i++) putf(roll(9)); if (one_in(3)) { put8(roll(16)); for (int i = 0; i < 4; i++) putf(one_in(3) ? number() : roll(20)); } break;
    case 9: case 10: op(BN_OP_LOOK, id); look(); break;
    case 11: case 12: case 13: op(BN_OP_CONTENT, id); content(one_in(30) ? roll(8) : kinds[id]); break;
    case 14: case 15: op(BN_OP_WANTS, id); put32(any_number() & (one_in(4) ? 0x7ffffff : 0xfff) & ~(uint32_t)BN_WINDOW_DRAG); break;
    case 16: op(BN_OP_ACCESS, id); random_access(); break;
    case 17: op(BN_OP_EXTENT, id); putf(number() * 5); putf(number() * 5); break;
    case 18:
        switch (roll(7)) {
        case 5: op(BN_OP_PASTE, id); break;
        case 6: op(BN_OP_TYPE_AT, id); for (int i = 0; i < 4; i++) putf(number()); break;
        case 0: op(BN_OP_FOCUS, id); break;
        case 1: command(BN_OP_BLUR); break;
        case 2: op(BN_OP_REVEAL, id); break;
        case 3: op(BN_OP_SCROLL_TO, id); putf(number()); putf(number()); put8(roll(2)); break;
        case 4: op(BN_OP_SELECT, id); put64(roll(9)); put64(one_in(4) ? UINT64_MAX : roll(9)); break;
        }
        break;
    default:
        if (one_in(4)) { command(BN_OP_TITLE); puts_(words()); }
        else if (one_in(20)) { command(BN_OP_RESIZE); putf(100 + roll(400)); putf(100 + roll(400)); }
        else if (one_in(10)) { command(BN_OP_COPY); puts_(words()); }
    }
}

/* ---- what goes on meanwhile ---- */

static int drain(double ms) {
    static Event e;
    int n = 0;
    while (take_event(n ? 0 : ms, &e)) n++;
    return n;
}

/* A step of a user, or a word from Windows, at any moment. */
static void poke(void) {
    static const uint32_t what[] = {BN_EV_PRESS, BN_EV_TEXT, BN_EV_NUMBER, BN_EV_FOCUS, BN_EV_SCROLL, BN_EV_HOVER, BN_EV_LINK, BN_PROBE_COMPOSE, BN_EV_KEY_TEXT, BN_EV_DROP_TEXT};
    static const char *const names[] = {"Tab", "Enter", " ", "Escape", "a", "ArrowDown", "ContextMenu"};
    static const WORD keys[] = {VK_TAB, VK_RETURN, VK_SPACE, VK_ESCAPE, 'A', VK_DOWN, VK_LEFT, VK_HOME, VK_BACK, VK_DELETE, VK_NEXT, VK_END, 0xff, 'Z', VK_F1};
    HWND w = bn_host.window;
    double x = roll(300), y = roll(300);
    LPARAM at = MAKELPARAM((int)(x * bn_host.scale), (int)(y * bn_host.scale));
    switch (roll(18)) {
    case 15: {
        static const struct { UINT msg; WPARAM w; } all[] = {{WM_MBUTTONDOWN, 0}, {WM_MBUTTONUP, 0}, {WM_XBUTTONDOWN, MAKEWPARAM(0, XBUTTON1)}, {WM_XBUTTONUP, MAKEWPARAM(0, XBUTTON1)}, {WM_XBUTTONDOWN, MAKEWPARAM(0, XBUTTON2)}, {WM_XBUTTONUP, MAKEWPARAM(0, XBUTTON2)}};
        uint32_t i = roll(ARRAYSIZE(all));
        SendMessageW(w, all[i].msg, all[i].w, at);
        break;
    }
    case 16: bn_wheel((float)x, (float)y, 0, one_in(2) ? 1 : -0.3, one_in(2), TRUE); break;
    case 0: case 1: case 2: { const char *t = one_in(2) ? "" : words(); bn_probe(what[roll(ARRAYSIZE(what))], roll(NODES), one_in(2), roll(200), (const uint8_t *)t, strlen(t)); break; }
    case 3: { const char *k = names[roll(ARRAYSIZE(names))]; bn_probe(BN_EV_KEY, 0, one_in(3), 0, (const uint8_t *)k, strlen(k)); break; }
    case 4: SendMessageW(w, WM_MOUSEMOVE, 0, at); break;
    case 5: SendMessageW(w, one_in(3) ? WM_LBUTTONDBLCLK : WM_LBUTTONDOWN, MK_LBUTTON, at); break;
    case 6: SendMessageW(w, WM_LBUTTONUP, 0, at); break;
    case 7: {
        POINT p = on_screen(x, y);
        SendMessageW(w, one_in(3) ? WM_MOUSEHWHEEL : WM_MOUSEWHEEL, MAKEWPARAM(0, (WORD)(roll(5) * 60 - 120)), MAKELPARAM(p.x, p.y));
        break;
    }
    case 8: SendMessageW(w, one_in(3) ? WM_KEYUP : WM_KEYDOWN, keys[roll(ARRAYSIZE(keys))], one_in(4) ? 0x40000001 : 1); break;
    case 9: SendMessageW(w, WM_CHAR, one_in(4) ? roll(0x10000) : 'a' + roll(26), 1); break;
    case 10:
        for (uint32_t n = one_in(2) ? roll(4) : 0; n; n--) {
            static const UINT msgs[] = {WM_POINTERDOWN, WM_POINTERUPDATE, WM_POINTERUP, WM_POINTERCAPTURECHANGED};
            const BnContact c = {.id = roll(4), .msg = msgs[roll(4)], .flags = one_in(8) ? POINTER_FLAG_CANCELED : one_in(2) ? POINTER_FLAG_INCONTACT : 0, .change = one_in(2) ? (int)roll(6) : 0,
                .pen = one_in(3), .barrel = one_in(4), .x = (float)roll(300), .y = (float)roll(300), .how = {BN_POINTS_PEN, 0.5f, 0, 0}};
            bn_contact(&c);
        }
        for (uint32_t n = 1 + roll(4); n; n--) bn_finger(roll(3), (int)roll(4), (float)roll(300), (float)roll(300), NULL);
        break;
    case 11: if (one_in(6)) SendMessageW(w, WM_CAPTURECHANGED, 0, 0); else SendMessageW(w, one_in(2) ? WM_KILLFOCUS : WM_SETFOCUS, 0, 0); break;
    case 12:
        if (one_in(8)) SendMessageW(w, WM_SETTINGCHANGE, 0, 0);
        else if (one_in(8)) SendMessageW(w, WM_FONTCHANGE, 0, 0);
        else if (one_in(20)) bn_gfx_lost();
        else SendMessageW(w, WM_MOUSELEAVE, 0, 0);
        break;
    case 13: {
        HIMC ime = ImmGetContext(w);
        if (!ime) break;
        if (one_in(2)) ImmSetCompositionStringW(ime, SCS_SETSTR, L"\x306b\x307b\xd83d\xde00", 2 * (DWORD)roll(5), NULL, 0);
        else ImmNotifyIME(ime, NI_COMPOSITIONSTR, one_in(2) ? CPS_COMPLETE : CPS_CANCEL, 0);
        ImmReleaseContext(w, ime);
        break;
    }
    default: if (one_in(8)) read_names(); break;
    }
}

/* A menu that opens on the way holds everything up until somebody closes it. */
static void CALLBACK close_menus(HWND w, UINT msg, UINT_PTR id, DWORD now) { (void)w; (void)msg; (void)id; (void)now; EndMenu(); }

/* With SHOW set it says what it is at, as the last word of a program that hangs or falls over. */
static void at_work(const char *what, unsigned n) {
    if (!getenv("SHOW")) return;
    printf("      %s %u, after %.0f ms\n", what, n, bn_now());
    fflush(stdout);
}

static size_t most_memory(void) {
    PROCESS_MEMORY_COUNTERS m;
    memset(&m, 0, sizeof m);
    return GetProcessMemoryInfo(GetCurrentProcess(), &m, sizeof m) ? m.PeakPagefileUsage : 0;
}
static BOOL is_empty(void) { return bn_probe_dump(NULL, 0) == 0; }

static void random_updates(void) {
    enum { UPDATES = 60 };
    int unread = 0;
    BOOL left = FALSE;
    lost_elements = 0;
    for (uint32_t s = first; s < rounds; s++) {
        seed(s);
        at_work("seed", s);
        for (uint32_t i = 0; i < UPDATES; i++) {
            begin();
            for (uint32_t n = roll(30); n; n--) change_one();
            unread += !end();
            for (uint32_t n = roll(6); n; n--) poke();
            if (one_in(20)) drain(one_in(4) ? 15 : 0);
        }
        SendMessageW(bn_host.window, WM_LBUTTONUP, 0, 0);
        read_names();
        begin();
        for (uint64_t id = 0; id < NODES; id++) op(BN_OP_REMOVE, id);
        end();
        left |= !is_empty();
        drain(0);
    }
    check("random changes are read to their end", !unread, "%d are not", unread);
    check("and nothing is left when all is removed", !left, "something is");
    check("a screen reader finds every element where its neighbors are", !lost_elements, "%d it does not", lost_elements);
    size_t most = most_memory();
    check("nor does it ever take gigabytes", most >> 30 < 2, "%u MiB", (unsigned)(most >> 20));
    printf("      %u MiB at most\n", (unsigned)(most >> 20));
}

static void cut_short(void) {
    int wrong = 0, cuts = 0;
    for (uint32_t s = 0; s < 6; s++) {
        seed(1000 + s);
        begin();
        for (int n = 0; n < 40; n++) change_one();
        size_t len = (end(), made());
        for (size_t k = 0; k < len; k += 1 + roll(3)) { wrong += apply_part(k) != 0; cuts++; }
        wrong += !apply_part(len);
        drain(0);
    }
    check("a buffer that is cut short is refused", cuts > 1000 && !wrong, "%d of %d are not", wrong, cuts);
    remove_all();
}

static void broken_bytes(void) {
    for (uint32_t i = first; i < 40 * rounds; i++) {
        seed(5000 + i);
        at_work("buffer", i);
        begin();
        if (one_in(4)) {
            for (uint32_t n = roll(400); n; n--) put8(roll(one_in(2) ? 256 : 20));
        } else {
            for (int n = 0; n < 12; n++) change_one();
            for (uint32_t n = 1 + roll(6); n; n--) made_bytes()[4 + roll((uint32_t)made() - 4)] = (uint8_t)roll(256);
        }
        end();
        if (one_in(40)) drain(5);
        if (one_in(10)) poke();
    }
    /* Views with numbers that nobody knows are left now. */
    drop_element();
    bn_close();
    BOOL opens = bn_open((const uint8_t *)"Replay", 6, 540, 640) != 0;
    check("broken bytes do no harm", opens && is_empty(), "they do");

    double got[3];
    BOOL sizes = TRUE;
    seed(9);
    for (uint32_t i = 0; i < 2000; i++) {
        uint32_t kind = roll(8);
        restart_at(0);
        content(kind);
        size_t len = made() - 4;
        if (one_in(2)) len = roll((uint32_t)len + 1);
        got[0] = got[1] = got[2] = 0;
        double w = number(), room = number();
        /* The layout only asks with numbers. */
        if (!(fabs(w) < 1e7)) w = -1;
        if (!(fabs(room) < 1e7)) room = 1e6;
        bn_measure(kind, made_bytes() + 4, len, w, -1, room, got, 3);
        if (!(got[0] >= 0 && got[1] >= 0 && got[2] == got[2] && got[0] < 1e30 && got[1] < 1e30)) {
            if (sizes) printf("      content %u of kind %u is %g x %g, baseline %g\n", i, kind, got[0], got[1], got[2]);
            sizes = FALSE;
        }
    }
    check("sizes of broken contents are numbers", sizes, "they are not");
}

/* ---- a tree that is out of the ordinary ---- */

static double shown_after(void) {
    Event e;
    double from = bn_now();
    end();
    /* The second one comes only when the first is drawn. */
    for (int i = 0; i < 2; i++) {
        bn_want_frame();
        while (take_event(10000, &e) && e.kind != BN_EV_FRAME) {}
    }
    return bn_now() - from;
}

static void deep(void) {
    begin();
    for (uint64_t i = 1; i <= 3000; i++) {
        create(i, i - 1, 0, i % 7 == 0 ? BN_KIND_SCROLL : BN_KIND_VIEW, 0);
        frame(i, 0.1, 0.1, 500, 600);
        wants(i, BN_WANTS_HOVER);
        /* A group in a group, as deep as they go. */
        if (i % 3 == 0) { op(BN_OP_LOOK, i); put32(1 | 64); put32(0x10203040); putf(0.9); }
    }
    double took = shown_after();
    hand_to(300, 300);
    int over = 0;
    Event e;
    while (take_event(200, &e)) over += e.kind == BN_EV_HOVER && e.a == 1;
    read_names();
    click_at(300, 300);
    SendMessageW(bn_host.window, WM_MOUSEWHEEL, MAKEWPARAM(0, (WORD)-120), 0);
    drain(20);
    char *text = malloc(1 << 20);
    size_t len = text ? bn_probe_dump((uint8_t *)text, 1 << 20) : 0;
    free(text);
    check("3000 views in each other are too deep, but no harm", took < 8000 && over > 100 && len > 1000, "%.0f ms, %d hovered, %u bytes", took, over, (unsigned)len);
    begin(); op(BN_OP_REMOVE, 1); end();
    drain(20);
    check("and they go away together", is_empty(), "some are left");
}

/* `n` times the same text. */
static char *repeated(const char *t, size_t n) {
    size_t len = strlen(t);
    char *out = malloc(len * n + 1);
    if (!out) exit(2);
    for (size_t i = 0; i < n; i++) memcpy(out + i * len, t, len);
    out[len * n] = 0;
    return out;
}

static void texts(void) {
    static const struct { const char *name, *part; size_t n; double most; } all[] = {
        {"100,000 words", "word ", 100000, 8000}, {"one word of 200,000 letters", "w", 200000, 8000}, {"20,000 lines", "line\n", 20000, 8000},
        {"50,000 words from right to left", "\xd7\xa9\xd7\x9c\xd7\x95\xd7\x9d ", 50000, 8000}, {"20,000 emoji", "\xf0\x9f\x98\x80", 20000, 8000}, {"10,000 marks on one letter", "\xcc\x81", 10000, 8000}};
    for (size_t i = 0; i < ARRAYSIZE(all); i++) {
        char *t = repeated(all[i].part, all[i].n), line[120];
        double size[3], from = bn_now();
        restart_at(0);
        label(1, t, NULL);
        bn_measure(BN_KIND_TEXT, made_bytes() + 17, made() - 17, -1, -1, 300, size, 3);
        double measured = bn_now() - from;
        at_work("measured", (unsigned)i);
        begin();
        create(1, 0, 0, BN_KIND_TEXT, 0); label(1, t, NULL); frame(1, 0, 0, 300, 400);
        double shown = shown_after();
        at_work("shown", (unsigned)i);
        /* Less for a field: Wine takes four times as long for a line that is twice as long. */
        size_t some = strlen(all[i].part) * (all[i].n / 50);
        t[some] = 0;
        begin();
        create(2, 0, 0, BN_KIND_INPUT, 0); field(2, TRUE, t); frame(2, 300, 0, 200, 400); op(BN_OP_FOCUS, 2);
        double typed = shown_after();
        at_work("written", (unsigned)i);
        from = bn_now();
        for (int k = 0; k < 5; k++) type('A');
        drain(300);
        double keys = bn_now() - from - 300;
        remove_all();
        snprintf(line, sizeof line, "%s are measured and shown, some of it in a field", all[i].name);
        check(line, size[0] >= 0 && size[1] > 10 && measured < all[i].most && shown < all[i].most && typed < all[i].most && keys < all[i].most, "%g x %g, %.0f ms, %.0f ms, %.0f ms, %.0f ms", size[0], size[1], measured, shown, typed, keys);
        printf("      measured in %.0f ms, shown in %.0f ms, in a field in %.0f ms, five keys in %.0f ms\n", measured, shown, typed, keys);
        free(t);
    }
}

/* What the program has worked for, in milliseconds: the time for others on a busy computer does not count. */
static double worked(void) {
    FILETIME a, b, kernel, own;
    GetProcessTimes(GetCurrentProcess(), &a, &b, &kernel, &own);
    return ((double)kernel.dwLowDateTime + own.dwLowDateTime + 4294967296.0 * ((double)kernel.dwHighDateTime + own.dwHighDateTime)) / 10000;
}

/* Each part of a look with numbers that an app gets wrong, such as after a division by nothing:
 * drawing has to end, and soon. */
static void extremes(void) {
    static const float sizes[] = {0, 0.001f, 100, 5e4f, 1e7f}, numbers[] = {1e-6f, 40, 5e4f, 1e7f};
    static const char *const parts[] = {"nothing", "gradients", "radius", "border", "shadow", "outline", "blur", "transform", "drawing"};
    char worst_name[80] = "";
    double worst = 0;
    int slow = 0;
    for (uint32_t part = 1; part < ARRAYSIZE(parts); part++) for (uint32_t i = 0; i < 5; i++) for (uint32_t k = 0; k < 4; k++) for (uint32_t kind = 0; kind < 6; kind++) {
        double w = sizes[i], x = numbers[k];
        if (part != 1 && part != 3 && part != 8 && kind > 1) continue;
        begin();
        create(1, 0, 0, part == 8 ? BN_KIND_CANVAS : BN_KIND_VIEW, 0);
        frame(1, 5, 5, w, i % 2 ? w : 100);
        op(BN_OP_LOOK, 1);
        put32(1u | (part == 1 ? 2u : part == 2 ? 4u : part == 3 ? 12u : part == 4 ? 20u : part == 5 ? 36u : part == 6 ? 512u : part == 7 ? 256u : 0u));
        put32(0x3060c0ff);
        if (part == 1) { put16(1); put8(kind % 3); putf(x); putf(0.5); putf(x); put8(kind > 2); put16(3); put32(0xff0000ff); putf(0); put32(0xff00ff); putf(k == 0 ? x : 0.5); put32(0xffff); putf(1); }
        if (part >= 2 && part <= 5) for (int n = 0; n < 4; n++) putf(part == 2 || kind > 2 ? x : 8);
        if (part == 3) { put8(kind % 3); for (int n = 0; n < 4; n++) putf(kind > 2 ? 4 : x); for (uint32_t n = 0; n < 4; n++) put32(0x102030ff + n * 0x20000000); }
        if (part == 4) { put16(1); putf(2); putf(2); putf(kind ? x : 4); putf(kind ? 2 : x); put32(0x80); put8(kind); }
        if (part == 5) { put8(0); putf(kind ? x : 2); putf(kind ? 2 : x); put32(0xff); }
        if (part == 7) { putf(kind ? x : 0); putf(0); putf(kind ? 1 : x); putf(1); putf(kind ? x : 0); putf(0); putf(0); putf(0.5); putf(0.5); }
        if (part == 6) putf(x);
        if (part == 8) {
            op(BN_OP_CONTENT, 1);
            size_t at = open_part();
            put32(9);
            /* Dashes, and then something that has to be mixed pixel by pixel. */
            put8(20); putf(0); put16(2); putf(kind > 2 ? x : 2); putf(kind > 2 ? x : 2);
            put8(16); putf(kind == 1 ? x : 2);
            put8(44); putf(kind == 2 ? x : 20); putf(20); putf(kind == 0 ? x : 9); putf(0); putf(kind == 4 ? x : 6.3); put8(0);
            put8(41); putf(-x); putf(x);
            put8(9); put8(8); put8(0); put8(13); for (int n = 0; n < 4; n++) putf(x);
            put8(22); put8(11);
            put8(9);
            close_part(at);
        }
        double before = worked(), took = shown_after();
        took = min(took, worked() - before);
        if (took > worst) { worst = took; snprintf(worst_name, sizeof worst_name, "%s (%u) of %g on %g points", parts[part], kind, x, w); }
        if (took > 20000 && slow++ < 20) printf("      %s (%u) of %g on %g points took %.0f ms\n", parts[part], kind, x, w, took);
        begin(); op(BN_OP_REMOVE, 1); end();
        drain(0);
    }
    printf("      the slowest, %s, took %.0f ms\n", worst_name, worst);
    check("views with senseless numbers are drawn in time", !slow, "%d are not", slow);
}

/* A list of 10,000 rows with a text in each. */
static void long_list(void) {
    enum { ROWS = 10000 };
    begin();
    create(1, 0, 0, BN_KIND_SCROLL, 0);
    frame(1, 0, 0, 220, 600);
    op(BN_OP_CONTENT, 1); put32(3); put8(0); put8(1); put8(1);
    op(BN_OP_EXTENT, 1); putf(200); putf(ROWS * 20);
    for (uint32_t i = 0; i < ROWS; i++) {
        uint64_t row = 10 + i * 2;
        char t[32];
        create(row, 1, i ? row - 2 : 0, BN_KIND_VIEW, 0);
        frame(row, 0, i * 20.0, 200, 20);
        create(row + 1, row, 0, BN_KIND_TEXT, 0);
        frame(row + 1, 4, 0, 190, 20);
        snprintf(t, sizeof t, "Row %u", i);
        label(row + 1, t, NULL);
    }
    double first = shown_after(), changing = 0, scrolling = 0;
    for (int i = 0; i < 20; i++) {
        begin(); label(11, i % 2 ? "Changed" : "Again", NULL); changing += shown_after() / 20;
        begin(); op(BN_OP_SCROLL_TO, 1); putf(0); putf((i + 1) * 37); put8(0); scrolling += shown_after() / 20;
    }
    double from = bn_now();
    begin(); op(BN_OP_REMOVE, 1); end();
    double removing = bn_now() - from;
    printf("      20,001 views: first shown after %.0f ms, a change %.1f ms, a step of scrolling %.1f ms, each with two pictures; all removed in %.0f ms\n", first, changing, scrolling, removing);
    check("a long list comes and goes", is_empty() && first < 20000 && changing < 1000 && scrolling < 1000, "not in time");
}

/* Without a graphics card, or when it goes away for a moment. */
static void lost_pictures(void) {
    begin(); create(1, 0, 0, BN_KIND_VIEW, 0); ground(1, 0xff0000ff); end();
    said(0);
    BOOL ok = TRUE;
    for (int i = 0; i < 20; i++) {
        bn_gfx_lost();
        BnPixmap p = shot(20, 20, 4, 4);
        ok &= p.bits && (p.bits[0] & 0xffffff) == 0xff0000;
        free(p.bits);
    }
    check("a device that is lost is made again", ok, "the picture is wrong");
    remove_all();
}

void page_attack(void) {
    said(ANY);
    static const struct { const char *name; void (*run)(void); } parts[] = {{"lost", lost_pictures}, {"deep", deep}, {"list", long_list}, {"texts", texts}, {"cut", cut_short},
        {"broken", broken_bytes}, {"random", random_updates}, {"extremes", extremes}};
    SetTimer(NULL, 0, 100, close_menus);
    const char *only = getenv("ONLY"), *from = getenv("FIRST"); /* one of them, and the round it starts with */
    if (from) first = (uint32_t)atoi(from);
    for (size_t i = 0; i < ARRAYSIZE(parts); i++) if (!only || strcmp(only, parts[i].name) == 0) parts[i].run();
}

/* ---- leaks ---- */

typedef struct { SIZE_T heap, own, private_bytes; DWORD gdi, user, handles; } Use;

/* Wine's Direct2D 9 keeps some memory of every path that it closes and of every figure that it draws,
 * though both are let go: a loop of nothing but its own calls grows as well. What is drawn can
 * therefore only be held to the host's own allocations there, which are in a heap of their own. */
static BOOL on_wine(void) { return GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "wine_get_version") != NULL; }

/* What is allocated in all heaps, without the gaps that they keep. */
static Use in_use(void) {
    Use u;
    HANDLE heaps[64], me = GetCurrentProcess(), own = (HANDLE)_get_heap_handle();
    memset(&u, 0, sizeof u);
    DWORD n = GetProcessHeaps(ARRAYSIZE(heaps), heaps);
    for (DWORD i = 0; i < min(n, ARRAYSIZE(heaps)); i++) {
        PROCESS_HEAP_ENTRY e;
        memset(&e, 0, sizeof e);
        HeapLock(heaps[i]);
        while (HeapWalk(heaps[i], &e)) if (e.wFlags & PROCESS_HEAP_ENTRY_BUSY) {
            u.heap += e.cbData;
            if (heaps[i] == own) u.own += e.cbData;
        }
        HeapUnlock(heaps[i]);
    }
    PROCESS_MEMORY_COUNTERS m;
    memset(&m, 0, sizeof m);
    if (GetProcessMemoryInfo(me, &m, sizeof m)) u.private_bytes = m.PagefileUsage;
    u.gdi = GetGuiResources(me, GR_GDIOBJECTS);
    u.user = GetGuiResources(me, GR_USEROBJECTS);
    GetProcessHandleCount(me, &u.handles);
    return u;
}

/* Nothing may have been added from `a` to `b`. */
static void same_use(const char *what, const Use *a, const Use *b, BOOL drawn) {
    BOOL whole = !drawn || !on_wine();
    char line[160];
    snprintf(line, sizeof line, "%s", what);
    check(line, b->own < a->own + 65536 && (!whole || b->heap < a->heap + a->heap / 50 + 32768) && b->gdi <= a->gdi + 2 && b->user <= a->user + 2 && b->handles <= a->handles + 4,
        "%d KiB, %d KiB of them our own, %d GDI and %d USER objects and %d handles more", (int)(b->heap / 1024) - (int)(a->heap / 1024), (int)(b->own / 1024) - (int)(a->own / 1024), (int)(b->gdi - a->gdi), (int)(b->user - a->user), (int)(b->handles - a->handles));
    if (!whole) printf("skip  the memory of the system meanwhile: %d KiB more, Wine's Direct2D leaks by itself\n", (int)(b->heap / 1024) - (int)(a->heap / 1024));
}

/* The same updates again and again, so that whatever is kept for later is there after the first of
 * them; then nothing may be added. */
static void many_updates(uint32_t updates, BOOL drawn, BOOL read) {
    Use use[5];
    char line[160];
    size_t before = in_use().heap;
    uint32_t greedy = 0;
    quick = TRUE;
    for (uint32_t i = 0; i < updates; i++) {
        seed(i % 200);
        if (i < 200) at_work("tree", i);
        begin();
        for (uint64_t id = 1; id < 25; id++) {
            uint32_t kind = roll(7);
            create(id, id > 4 && one_in(3) ? 1 : 0, 0, id == 1 ? BN_KIND_VIEW : kind, 0);
            op(BN_OP_LOOK, id); look();
            op(BN_OP_CONTENT, id); content(id == 1 ? BN_KIND_VIEW : kind);
            wants(id, any_number() & 0xfff);
            op(BN_OP_ACCESS, id); random_access();
        }
        op(BN_OP_FOCUS, 1 + roll(24));
        end();
        if (drawn) drain(i % 10 ? 0 : 15);
        if (read && i % 10 == 0) read_names();
        begin();
        for (uint64_t id = 1; id < 25; id++) op(BN_OP_REMOVE, id);
        end();
        drain(0);
        if (i < 200) {
            /* Every tree once: none of them may take so much that the rest of the system feels it. */
            size_t now = in_use().heap;
            if (now > before + ((size_t)256 << 20)) { printf("      tree %u alone leaves %u MiB\n", i, (unsigned)((now - before) >> 20)); greedy++; }
            before = now;
        }
        if (i % (updates / 5) != updates / 5 - 1) continue;
        uint32_t fifth = i / (updates / 5);
        use[fifth] = in_use();
        printf("      %u updates: %u KiB in use, %u of them our own, of %u, %u GDI and %u USER objects, %u handles\n", i + 1, (unsigned)(use[fifth].heap / 1024), (unsigned)(use[fifth].own / 1024), (unsigned)(use[fifth].private_bytes / 1024), (unsigned)use[fifth].gdi, (unsigned)use[fifth].user, (unsigned)use[fifth].handles);
        fflush(stdout);
    }
    quick = FALSE;
    check("none of them takes hundreds of megabytes", !greedy, "%u do", greedy);
    snprintf(line, sizeof line, "views that come and go%s leave nothing behind", read ? ", are drawn and read out" : drawn ? " and are drawn" : "");
    same_use(line, &use[1], &use[4], drawn);
}

/* One tree that stays, with contents that change all the time. */
static void many_changes(uint32_t updates) {
    Use a, b;
    memset(&a, 0, sizeof a);
    begin();
    for (uint32_t kind = 0; kind < 7; kind++) { create(kind + 1, 0, 0, kind, 0); frame(kind + 1, 10, 10 + kind * 80, 200, 70); }
    end();
    quick = TRUE;
    for (uint32_t i = 0; i < updates; i++) {
        seed(i % 100);
        begin();
        for (uint32_t kind = 0; kind < 7; kind++) {
            op(BN_OP_CONTENT, kind + 1); content(kind);
            op(BN_OP_LOOK, kind + 1); look();
        }
        end();
        drain(i % 10 ? 0 : 10);
        if (i == updates / 3) a = in_use();
    }
    quick = FALSE;
    b = in_use();
    same_use("contents that change all the time leave nothing behind", &a, &b, TRUE);
    remove_all();
}

/* The window itself. */
static void many_windows(uint32_t times) {
    Use a, b;
    memset(&a, 0, sizeof a);
    drop_element();
    for (uint32_t i = 0; i < times; i++) {
        begin();
        create(1, 0, 0, BN_KIND_INPUT, 0); field(1, i % 2, "text"); op(BN_OP_FOCUS, 1);
        create(2, 0, 1, BN_KIND_CONTROL, 0); control(2, BN_CHECKBOX, 1, "Tick"); ground(2, 0xff0000ff);
        end();
        drain(5);
        bn_close();
        bn_open((const uint8_t *)"Again", 5, 540, 640);
        if (i == times / 3) a = in_use();
    }
    b = in_use();
    check("nor do windows", b.heap < a.heap + a.heap / 20 + 65536 && b.gdi <= a.gdi + 4 && b.user <= a.user + 4, "%u KiB, %u GDI and %u USER objects and %u handles more", (unsigned)((b.heap - a.heap) / 1024), (unsigned)(b.gdi - a.gdi), (unsigned)(b.user - a.user), (unsigned)(b.handles - a.handles));
    printf("      %u handles more after %u windows\n", (unsigned)(b.handles - a.handles), (unsigned)(times - times / 3));
}

void page_leaks(void) {
    said(ANY);
    uint32_t n = max(rounds * 50, 1000);
    many_updates(n, FALSE, FALSE);
    many_updates(n, TRUE, FALSE);
    many_updates(n, TRUE, TRUE);
    many_changes(n);
    many_windows(max(rounds / 2, 12));
}
