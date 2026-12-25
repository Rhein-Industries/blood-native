/* Checks of the AppKit host that are less kind to it: views that go away while something happens to
 * them, answers that come late, buffers that are cut short or make no sense, very many views and
 * very many updates. */
#import "appkit_checks.h"
#include <math.h>
#include <stdio.h>
#ifdef __linux__
#include <malloc.h>
#else
#include <malloc/malloc.h>
#endif

static int drain(double ms) {
    int n = 0;
    while (bn_next(n ? 0 : ms)) n++;
    return n;
}

/* ---- chance ---- */

static uint32_t dice = 1;
static void seed(uint32_t s) { dice = s * 2654435761u | 1; }
static uint32_t any(void) {
    dice ^= dice << 13;
    dice ^= dice >> 17;
    dice ^= dice << 5;
    return dice;
}
static uint32_t roll(uint32_t n) { return (uint32_t)((uint64_t)any() * n >> 32); }
static BOOL one_in(uint32_t n) { return roll(n) == 0; }
#define COUNT(a) (sizeof(a) / sizeof *(a))

static BOOL calm; /* only sizes that occur, and no texts of many lines: GNUstep never frees their views */

static float number(void) {
    static const float odd[] = {0, -1, 0.5f, 1e6f, -1e6f, 1e30f, -1e30f, 1e-30f,
#ifdef BN_MOST /* where the wire keeps these from the host */
        NAN, INFINITY, -INFINITY,
#endif
    };
    return !calm && one_in(20) ? odd[roll(COUNT(odd))] : (float)roll(30000) / 100;
}
static const char *words(void) {
    static const char *const all[] = {"", "x", "Hello", "several words that need more than one line", "Gr\u00fc\u00dfe", "\u05e9\u05dc\u05d5\u05dd", "\u0645\u0631\u062d\u0628\u0627 abc", "a\nb\nc", "\U0001f600", "e\u0301\u200d\U0001f468\u200d\U0001f469", "broken \xff\xc3 bytes", "tab\tand\r\nmore", "\x01\x02\x1f"};
    return all[roll(COUNT(all))];
}

static void some_style(void) {
    static const char *const families[] = {"", "Serif", "monospace, \"No Such Font\"", "a;b{c}\\"};
    u32(roll(2) ? any() : 0); f32(one_in(2) ? 0 : number()); u16((int)roll(3) * 400); u8((int)roll(2));
    f32(one_in(2) ? 0 : number()); f32(one_in(3) ? number() : 0); u8((int)roll(5)); u8((int)roll(6)); u32(one_in(4) ? any() : 0);
    str(families[roll(4)]);
}

static void some_stops(void) {
    uint32_t n = roll(5);
    u16((int)n);
    for (uint32_t i = 0; i < n; i++) { u32(any()); f32(one_in(8) ? number() : (float)i / 4); }
}

static void some_look(void) {
    uint32_t f = any() & 0x3fff;
    if (!one_in(6)) f &= ~2048u; /* mostly to be seen */
    if (calm || !one_in(8)) f &= ~512u;
    u32(f);
    if (f & 1) u32(any());
    if (f & 2) for (uint32_t n = roll(3), k = (u16((int)n), 0); k < n; k++) { u8((int)roll(4)); f32(number()); f32(0.5); f32(number()); u8((int)roll(2)); some_stops(); }
    if (f & 4) for (int i = 0; i < 4; i++) f32(number());
    if (f & 8) { u8((int)roll(5)); for (int i = 0; i < 4; i++) f32(roll(9)); for (int i = 0; i < 4; i++) u32(any()); }
    if (f & 16) for (uint32_t n = roll(4), k = (u16((int)n), 0); k < n; k++) { for (int i = 0; i < 4; i++) f32(!calm && one_in(50) ? number() : (float)roll(12)); u32(any()); u8((int)roll(2)); }
    if (f & 32) { u8((int)roll(4)); f32(roll(4)); f32(roll(4)); u32(any()); }
    if (f & 64) f32(one_in(9) ? number() : 0.5f);
    if (f & 256) for (int i = 0; i < 9; i++) f32(i == 2 || i == 3 ? (float)roll(3) : number());
    if (f & 512) f32(one_in(9) ? number() : 2);
    if (f & 1024) u8((int)roll(30));
    if (f & 8192) { f32(one_in(5) ? number() : 30); f32(roll(20)); u32(any() & 31); f32(0.4); f32(0); f32(0.2); f32(1); }
}

static void some_drawing(void) {
    uint32_t n = roll(40);
    u32(n);
    while (n--) {
        static const uint8_t numbers[] = {[3] = 2, [4] = 2, [5] = 1, [6] = 6, [11] = 4, [12] = 4, [13] = 4, [16] = 1, [19] = 1, [21] = 1, [40] = 2, [41] = 2, [42] = 4, [43] = 6, [44] = 5, [45] = 5, [46] = 7, [47] = 4, [48] = 8, [49] = 0};
        static const uint8_t ops[] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 40, 41, 42, 43, 44, 45, 46, 47, 48, 49};
        uint8_t op = ops[roll(COUNT(ops))];
        u8(op);
        if (op == 14 || op == 15) {
            uint8_t kind = (uint8_t)roll(4);
            u8(kind);
            if (!kind) { u32(any()); continue; }
            for (int i = 0; i < (kind == 1 ? 4 : kind == 2 ? 6 : 3); i++) f32(number());
            some_stops();
        }
        else if (op == 20) { f32(number()); uint32_t k = roll(4); u16((int)k); while (k--) f32(number()); }
        else if (op == 23) { f32(2); f32(2); f32(roll(12)); u32(any()); }
        else if (op == 24) some_style();
        else if (op == 25) { u8((int)roll(4)); u8((int)roll(5)); }
        else if (op == 26) { f32(number()); f32(number()); f32(one_in(2) ? number() : 0); u8((int)roll(2)); str(words()); }
        else if (op == 27) { for (int i = 0; i < 8; i++) f32(number()); str(one_in(2) ? RED_DOT : "/nowhere.png"); }
        else for (int i = 0; i < numbers[op]; i++) f32(number());
        if (op == 8 || op == 10 || op == 17 || op == 18 || op == 22 || op == 44 || op == 46) u8((int)roll(op < 40 ? 30 : 2));
    }
}

/* What a node of this kind shows, without its length. */
static void some_content(uint32_t kind) {
    switch (kind) {
    case BN_KIND_TEXT: {
        uint32_t n = roll(4);
        u8((int)roll(5)); u32(roll(4)); u8(one_in(4)); u8((int)roll(2)); u32(n);
        while (n--) { str(words()); str(one_in(4) ? "https://example.org/" : ""); some_style(); }
        break;
    }
    case BN_KIND_IMAGE: u8((int)roll(6)); u32(one_in(3) ? any() : 0); f32(roll(3)); str(one_in(2) ? RED_DOT : one_in(2) ? "data:broken" : "/nowhere.png"); break;
    case BN_KIND_SCROLL:
        u8((int)roll(2)); u8((int)roll(2)); u8((int)roll(2)); u8(!one_in(5)); u8((int)roll(4)); u8((int)roll(2)); f32(one_in(3) ? number() : 0); f32(one_in(3) ? 0.99 : one_in(5) ? number() : 0);
        for (int i = 0; i < 4; i++) f32(one_in(9) ? number() : 0);
        f32(one_in(3) ? 0.5 : one_in(9) ? number() : 1); f32(one_in(3) ? 3 : one_in(9) ? number() : 1); u8((int)roll(4)); u8((int)roll(5));
        break;
    case BN_KIND_INPUT: u8((int)roll(9)); u8((int)roll(5)); u8(calm ? 0 : (int)roll(2)); u8(one_in(5)); u32(one_in(3) ? roll(9) : 0); u32(any()); some_style(); str(words()); str(words()); break;
    case BN_KIND_CANVAS: some_drawing(); break;
    case BN_KIND_CONTROL: u8((int)roll(7)); f64(one_in(9) ? (double)number() : roll(100) / 100.0); f64(one_in(9) ? (double)number() : 0); f64(one_in(9) ? (double)number() : 1); str(words()); break;
    default: break;
    }
}

enum { NODES = 60 };

static void some_access(void) {
    uint32_t f = any() & 0xfffff;
    u8((int)roll(60)); u32(f);
    for (int i = 0; i < 4; i++) u8((int)roll(4));
    for (int i = 0; i < 3; i++) str(words());
    if (f & 256) u32(roll(9));
    if (f & 512) { u32(roll(9)); u32(roll(9)); }
    if (f & 1024) for (int i = 0; i < 3; i++) f64((double)number());
    if (f & 2048) for (int i = 0; i < 3; i++) u64(roll(NODES));
    for (uint32_t k = 0x4000; k < 0x20000; k <<= 1) if (f & k) u8((int)roll(9));
    if (f & 0x20000) str(words());
    if (f & 0x40000) { uint32_t n = roll(3); u16((int)n); while (n--) { str("open"); str(words()); } }
    if (f & 0x80000) str(words());
}

static uint32_t kinds[NODES]; /* what the last buffer said a node is */

/* What came with fingers, fields and drops. */
static void change_touch(uint64_t id) {
    static const char *const keys[] = {"*", "a", "Tab", "Enter", "c", "ArrowDown", ""};
    switch (roll(13)) {
    case 0: case 1: order(BN_OP_TOUCH); u64(id); for (int i = 0; i < 4; i++) f32(one_in(3) ? number() : 0); u8((int)roll(256)); u8((int)roll(2)); f32(500); u8((int)roll(5)); break;
    case 2: case 3: order(BN_OP_TYPING); u64(id); for (int i = 0; i < 8; i++) u8((int)roll(i == 6 ? 26 : 4)); u32(one_in(3) ? any() : 0); u32(one_in(3) ? any() : 0); u8((int)roll(8)); u32(roll(32)); f64(one_in(3) ? 4 : 0); break;
    case 4: order(BN_OP_MENU); u64(id); for (uint32_t n = roll(3), k = (u16((int)n), 0); k < n; k++) { str("own"); str(words()); } break;
    case 5: order(BN_OP_CARRY); u64(id); for (uint32_t n = roll(3), k = (u16((int)n), 0); k < n; k++) str("/nowhere"); str(words()); break;
    case 6: order(BN_OP_FINGER); u32(roll(2)); u64(one_in(3) ? 0 : id); break;
    case 7: order(BN_OP_TAKE_DROP); u8((int)roll(2)); break;
    case 8: order(BN_OP_INSERT); u64(id); str(words()); break;
    case 9: order(BN_OP_END_COMPOSING); u64(id); break;
    case 10: order(BN_OP_TAKE_KEYS); for (uint32_t n = roll(3), k = (u16((int)n), 0); k < n; k++) { u32(roll(16)); str(keys[roll(COUNT(keys))]); } order(BN_OP_TYPE_INTO); u64(one_in(2) ? 0 : id); break;
    case 11: order(BN_OP_PASS_KEY); u8((int)roll(2)); break;
    case 12: order(BN_OP_ZOOM_TO); u64(id); f32(one_in(4) ? number() : 2); f32(number()); f32(number()); u8((int)roll(2)); break;
    }
}

static void change(void) {
    uint64_t id = roll(NODES);
    if (one_in(6)) { change_touch(id); return; }
    switch (roll(20)) {
    case 0: case 1: case 2: case 3:
        kinds[id] = one_in(2) ? BN_KIND_VIEW : roll(one_in(20) ? 9 : 7);
        order(BN_OP_CREATE); u64(id); u64(one_in(3) ? 0 : roll(NODES)); u64(one_in(2) ? 0 : roll(NODES)); u8((int)kinds[id]); u32(one_in(6) ? roll(3) : 0); u8((int)roll(50));
        break;
    case 4: take_away(id); break;
    case 5: move(id, roll(NODES)); break;
    case 6: case 7: case 8: order(BN_OP_FRAME); u64(id); for (int i = 0; i < 4; i++) f32(number()); for (int i = 0; i < 4; i++) f32(roll(9)); if (one_in(3)) { u8((int)roll(16)); for (int i = 0; i < 4; i++) f32(one_in(5) ? number() : roll(20)); } break;
    case 9: case 10: order(BN_OP_LOOK); u64(id); some_look(); break;
    case 11: case 12: case 13: content(id); some_content(one_in(30) ? roll(8) : kinds[id]); close_content(); break;
    case 14: case 15: wants(id, any() & (one_in(5) ? 0x67fffff : 0x6300fff)); break;
    case 16: order(BN_OP_ACCESS); u64(id); some_access(); break;
    case 17: order(BN_OP_EXTENT); u64(id); f32(number() * 5); f32(number() * 5); break;
    case 18:
        switch (roll(7)) {
        case 0: focus_on(id); break;
        case 1: order(BN_OP_BLUR); break;
        case 2: order(BN_OP_REVEAL); u64(id); break;
        case 3: order(BN_OP_SCROLL_TO); u64(id); f32(number()); f32(number()); u8((int)roll(2)); break;
        case 4: order(BN_OP_SELECT); u64(id); u64(roll(9)); u64(one_in(4) ? UINT64_MAX : roll(9)); break;
        case 5: order(BN_OP_PASTE); u64(id); break;
        case 6: order(BN_OP_TYPE_AT); u64(id); for (int i = 0; i < 4; i++) f32(number()); break;
        }
        break;
    default:
        if (one_in(4)) { order(BN_OP_TITLE); str(words()); }
        else if (one_in(20)) { order(BN_OP_RESIZE); f32(100 + roll(400)); f32(100 + roll(400)); }
        else if (one_in(10)) { order(BN_OP_COPY); str(words()); if (one_in(2)) str(words()); }
    }
}

/* Asks for all that an assistive tool can see from here on, and keeps some of it for later. */
static NSMutableArray *kept_elements;
static void hear_all(id e, int depth) {
    if (depth > 40) return;
    /* GNUstep's own views say nothing. */
    if (![e respondsToSelector:@selector(accessibilityRole)]) {
        if ([e isKindOfClass:[NSView class]]) for (id c in [(NSView *)e subviews]) hear_all(c, depth + 1);
        return;
    }
    [e accessibilityRole]; [e accessibilityLabel]; [e accessibilityValue];
    NSRect r = [e accessibilityFrame];
    if (![e isKindOfClass:[BNView class]]) {
        [e accessibilityURL]; [e accessibilityParent];
        if (one_in(9)) [e accessibilityPerformPress];
        if (one_in(9)) [kept_elements addObject:e];
        return;
    }
    BNView *v = e;
    [v accessibilityHelp]; [v accessibilityLinkedUIElements]; [v accessibilitySelectedChildren]; [v accessibilityAttributeNames];
    [bn_stage accessibilityHitTest:NSMakePoint(NSMidX(r), NSMidY(r))];
    if (one_in(20)) { [v accessibilityPerformIncrement]; [v accessibilityPerformShowMenu]; }
    if (one_in(20)) [v accessibilityPerformPress];
    for (id c in [v accessibilityChildren]) hear_all(c, depth + 1);
}

/* What an input method does with a node that takes text, in any order. */
static void compose_any(BNView *v) {
    if (!v || !(v->wants & BN_WANTS_TEXT) || v->edit) return;
    NSView<NSTextInputClient> *t = (id)v;
    NSString *s = @(words()) ?: @"\U0001f600";
    switch (roll(6)) {
    case 0: [t insertText:s replacementRange:NSMakeRange(NSNotFound, 0)]; break;
    case 1: [t unmarkText]; break;
    case 2: [t firstRectForCharacterRange:NSMakeRange(roll(9), roll(9)) actualRange:NULL]; [t selectedRange]; [t markedRange]; break;
    default: [t setMarkedText:s selectedRange:NSMakeRange(roll(9), roll(9)) replacementRange:NSMakeRange(NSNotFound, 0)];
    }
    CHECK(!v->marked || NSMaxRange(v->marked_part) <= v->marked.length);
}

static void poke(void) {
    static const uint32_t what[] = {BN_EV_PRESS, BN_EV_TEXT, BN_EV_NUMBER, BN_EV_FOCUS, BN_EV_SCROLL, BN_EV_HOVER, BN_EV_LINK, BN_PROBE_COMPOSE, BN_EV_KEY_TEXT, BN_EV_COMPOSE, BN_EV_PASTE, BN_EV_DROP_TEXT};
    static const char *const keys[] = {"Tab", "Enter", " ", "Escape", "a", "ArrowDown", "ContextMenu"};
    static const unichar real[] = {'\t', 13, ' ', 0x1b, 'x', 0x7f, NSDownArrowFunctionKey, NSHomeFunctionKey, 0x4e2d};
    static const unichar arrows[] = {NSLeftArrowFunctionKey, NSRightArrowFunctionKey, NSUpArrowFunctionKey, NSDownArrowFunctionKey, NSHomeFunctionKey, NSEndFunctionKey, 0x1b};
    static const NSEventModifierFlags with[] = {0, NSEventModifierFlagOption, NSEventModifierFlagCommand, NSEventModifierFlagControl};
    double x = roll(420) - 10.0, y = roll(320) - 10.0;
    switch (roll(12)) {
    case 10: {
        static const NSEventPhase phases[] = {NSEventPhaseNone, NSEventPhaseBegan, NSEventPhaseChanged, NSEventPhaseChanged, NSEventPhaseEnded, NSEventPhaseCancelled};
        bn_wheel((BnTurn){.at = spot(x, y), .dx = roll(40) - 20.0, .dy = roll(40) - 20.0, .precise = one_in(2), .phase = phases[roll(6)], .momentum = one_in(3) ? phases[roll(6)] : 0, .mods = one_in(4) ? NSEventModifierFlagControl : 0});
        if (one_in(3)) bn_pinch(spot(x, y), roll(20) / 10.0 - 0.9, roll(90) - 45.0, phases[roll(6)], one_in(2));
        if (one_in(9)) bn_smart_zoom(spot(x, y));
        break;
    }
    case 11: {
        static const NSEventType types[] = {NSEventTypeOtherMouseDown, NSEventTypeOtherMouseUp, NSEventTypeRightMouseUp, NSEventTypeOtherMouseDragged};
        mouse(types[roll(4)], x, y, 1);
        break;
    }
    case 6: for (uint32_t n = roll(6); n; n--) half_key(arrows[roll(COUNT(arrows))], with[roll(4)] | NSEventModifierFlagShift, YES); break;
    case 7: compose_any(bn_find(roll(NODES))); break;
    case 8:
        if (!kept_elements) kept_elements = [NSMutableArray array];
        for (id e in kept_elements.copy) hear_all(e, 0); /* their text may have changed, or be gone */
        if (kept_elements.count > 20) [kept_elements removeAllObjects];
        hear_all(bn_stage, 0);
        break;
    case 9: { /* a text with many letters is pressed, so that the keys have something to do */
        BNView *v = bn_find(roll(NODES));
        if (v && v->text && v->text->head.selectable) { NSPoint p = NSMakePoint(NSMidX(bn_on_stage(v)), NSMidY(bn_on_stage(v))); held_down = one_in(3) ? NSEventModifierFlagShift : 0; click(p.x, p.y, 1 + (int)roll(3)); held_down = 0; }
        break;
    }
    case 0: press_key(keys[roll(COUNT(keys))], one_in(3)); break;
    case 1: key(real[roll(COUNT(real))], one_in(4) ? NSEventModifierFlagShift : one_in(8) ? NSEventModifierFlagCommand : 0); break;
    case 2:
        /* A text area waits in a loop of its own until the button is up. */
        if (one_in(2)) { [NSApp postEvent:mouse_event(NSEventTypeLeftMouseUp, x + 5, y, 1) atStart:NO]; mouse(NSEventTypeLeftMouseDown, x, y, 1); }
        else mouse(NSEventTypeLeftMouseUp, x, y, 1);
        break;
    case 3: mouse(one_in(2) ? NSEventTypeMouseMoved : NSEventTypeLeftMouseDragged, x, y, 1); break;
    default: {
        const char *t = one_in(2) ? "" : words();
        bn_probe(what[roll(COUNT(what))], roll(NODES), one_in(2), roll(200), (const uint8_t *)t, strlen(t));
    }
    }
}

static void take_all(void) {
    begin();
    for (uint64_t id = 0; id < NODES; id++) take_away(id);
    apply();
    drain(0);
    CHECK(dump().length == 0);
    begin(); make(1, 0, 0, 0, 0, 0, 400, 300); apply(); /* the page is expected back */
}

/* ---- late and too late ---- */

static void events_of_the_gone(void) {
    make(2, 1, 0, 0, 0, 0, 50, 50); wants(2, BN_WANTS_PRESS | BN_WANTS_FOCUS | BN_FOCUSABLE | BN_WANTS_HOVER | BN_WANTS_ACTIVE);
    apply(); run(20);
    probe(BN_EV_PRESS, 2, 0, "");
    probe(BN_EV_FOCUS, 2, 0, "");
    begin(); take_away(2); apply(); run(1);
    CHECK(count == 0);
    /* Not for a new view with its number, either. */
    begin(); make(2, 1, 0, 0, 0, 0, 50, 50); wants(2, BN_WANTS_PRESS | BN_WANTS_ACTIVE); apply();
    probe(BN_EV_PRESS, 2, 0, "");
    begin(); take_away(2); make(2, 1, 0, 0, 0, 0, 50, 50); wants(2, BN_WANTS_PRESS | BN_WANTS_ACTIVE); apply(); run(1);
    CHECK(!got(BN_EV_PRESS, 2));
    /* A view that goes while the pointer or a key holds it down. */
    mouse(NSEventTypeLeftMouseDown, 10, 10, 1); run(1);
    begin(); take_away(2); make(2, 1, 0, 0, 0, 0, 50, 50); wants(2, BN_WANTS_PRESS | BN_WANTS_ACTIVE | BN_FOCUSABLE); apply();
    mouse(NSEventTypeLeftMouseUp, 10, 10, 1); run(1);
    CHECK(number_of(BN_EV_PRESS) == 0);
    begin(); focus_on(2); apply(); run(1);
    half_key(' ', 0, YES);
    begin(); take_away(2); make(2, 1, 0, 0, 0, 0, 50, 50); wants(2, BN_WANTS_PRESS); apply();
    half_key(' ', 0, NO); run(1);
    CHECK(number_of(BN_EV_PRESS) == 0);
}

static void focus_on_the_way_out(void) {
    make(2, 1, 0, BN_KIND_INPUT, 0, 0, 100, 24); field(2, "first", PLAIN, 0); wants(2, BN_WANTS_FOCUS);
    make(3, 1, 2, BN_KIND_INPUT, 0, 30, 100, 24); field(3, "second", LINES, 0); wants(3, BN_WANTS_FOCUS);
    focus_on(2); apply(); run(1);
    CHECK(event(BN_EV_FOCUS, 2)->a == 1);
    enter(2, "!");
    begin(); take_away(2); apply(); run(1);
    CHECK(count == 0); CHECK(!shows(@"[focus]"));
    begin(); focus_on(3); apply(); run(1);
    CHECK(event(BN_EV_FOCUS, 3)->a == 1);
    begin(); wants(3, BN_WANTS_FOCUS | BN_DISABLED); apply();
    CHECK(!shows(@"[focus]"));
}

/* The user is a letter ahead of the app. */
static void typing_ahead(void) {
    for (int how = PLAIN; how <= LINES; how += LINES) {
        begin(); if (how == PLAIN) make(1, 0, 0, 0, 0, 0, 400, 300);
        make(2, 1, 0, BN_KIND_INPUT, 0, 0, 100, 40); field(2, "", how, 0); apply(); run(1);
        enter(2, "a"); run(1);
        CHECK(said(BN_EV_TEXT, 2, "a"));
        enter(2, "b");
        begin(); field(2, "a", how, 0); apply();
        CHECK(shows(@" ab|")); run(1);
        CHECK(said(BN_EV_TEXT, 2, "ab"));
        begin(); field(2, "AB", how, 0); apply(); run(1);
        CHECK(shows(@" AB|")); CHECK(count == 0);
        begin(); take_away(2); apply();
    }
    begin();
}

static void composing(void) {
    for (int how = PLAIN; how <= LINES; how += LINES) {
        begin(); if (how == PLAIN) make(1, 0, 0, 0, 0, 0, 400, 300);
        make(2, 1, 0, BN_KIND_INPUT, 0, 0, 100, 40); field(2, "ni", how, 0); focus_on(2); apply(); run(1);
        probe(BN_PROBE_COMPOSE, 2, 0, "hao");
        begin(); field(2, "other", how, 0); apply(); run(5);
        CHECK(shows(@" ni|"));
        probe(BN_PROBE_COMPOSE, 2, 0, ""); run(5);
        CHECK(shows(@" other|"));
        /* The user has typed more by then. */
        probe(BN_PROBE_COMPOSE, 2, 0, "x");
        begin(); field(2, "stale", how, 0); apply();
        probe(BN_PROBE_COMPOSE, 2, 0, "");
        enter(2, "Y"); run(5);
        CHECK(shows(@"Y")); CHECK(!shows(@"stale"));
        probe(BN_PROBE_COMPOSE, 2, 0, "x");
        begin(); field(2, "late", how, 0); apply();
        probe(BN_PROBE_COMPOSE, 2, 0, "");
        begin(); take_away(2); apply(); run(5);
    }
    begin();
}

/* ---- loops of the system ---- */

static int turns, frames_inside, presses_inside, posts_inside;
static BOOL looping, enough;

static uint32_t take_turn(void *app) {
    (void)app;
    static uint8_t bytes[1 << 16];
    if (looping) turns++;
    for (size_t n; (n = bn_next(0)) != 0;) {
        bn_read(bytes, sizeof bytes);
        if (looping && bytes[0] == BN_EV_FRAME) frames_inside++;
        if (looping && bytes[0] == BN_EV_PRESS) presses_inside++;
    }
    for (size_t n; (n = bn_posted()) != 0;) { bn_read_post(bytes, sizeof bytes); posts_inside += looping; }
    if (looping && frames_inside < 3) bn_want_frame();
    return enough;
}

/* As AppKit does while a menu is open. */
@interface BNLoop : NSObject
@end
@implementation BNLoop
+ (void)run {
    looping = YES;
    probe(BN_EV_PRESS, 2, 0, "");
    bn_want_frame();
    bn_post((const uint8_t *)"clock", 5, (const uint8_t *)"ten", 3);
    NSDate *end = [NSDate dateWithTimeIntervalSinceNow:0.3];
    while (end.timeIntervalSinceNow > 0) [NSApp nextEventMatchingMask:0 untilDate:end inMode:NSEventTrackingRunLoopMode dequeue:YES];
    looping = NO;
}
@end

static void turns_of_the_app(void) {
    make(2, 1, 0, 0, 0, 0, 50, 50); wants(2, BN_WANTS_PRESS); apply(); run(10);
    turns = frames_inside = presses_inside = posts_inside = 0;
    [BNLoop performSelector:@selector(run) withObject:nil afterDelay:0];
    CHECK(bn_wait(400, take_turn, NULL) == 0);
    CHECK(turns >= 3); CHECK(presses_inside == 1); CHECK(frames_inside >= 3); CHECK(posts_inside == 1);
    run(10);
    /* One that wants to end is let go as soon as that loop is over. */
    enough = YES;
    [BNLoop performSelector:@selector(run) withObject:nil afterDelay:0];
    double from = bn_now();
    bn_wait(5000, take_turn, NULL); /* perhaps with an event that came later */
    CHECK(bn_now() - from < 2000);
    enough = NO;
    run(20);
}

/* ---- the end ---- */

static void ends(void) {
    begin();
    for (int i = 0; i < 6; i++) {
        begin(); make(1, 0, 0, BN_KIND_SCROLL, 0, 0, 200, 100);
        make(2, 1, 0, BN_KIND_INPUT, 0, 0, 100, 24); field(2, "text", i % 2 ? LINES : PLAIN, 0); wants(2, BN_WANTS_FOCUS | BN_WANTS_SELECT);
        make(3, 1, 2, 0, 0, 30, 100, 30); wants(3, 0xfff);
        order(BN_OP_EXTENT); u64(1); f32(100); f32(5000);
        order(BN_OP_SCROLL_TO); u64(1); f32(0); f32(900); u8(1);
        focus_on(2); apply();
        bn_want_frame();
        drain(i * 4);
        probe(BN_PROBE_COMPOSE, 2, 0, "x");
        begin(); field(2, "held", i % 2 ? LINES : PLAIN, 0); apply();
        probe(BN_PROBE_COMPOSE, 2, 0, "");
        mouse(NSEventTypeLeftMouseDown, 10, 40, 1);
        bn_close();
        /* None of these has anything to act on now. */
        begin(); make(1, 0, 0, 0, 0, 0, 10, 10); close_order();
        CHECK(!bn_apply(wire, used)); CHECK(!bn_next(0)); CHECK(!press_key("a", 0)); CHECK(!probe(BN_EV_PRESS, 1, 0, "")); CHECK(dump().length == 0);
        bn_want_frame();
        bn_close();
        used = 0; some_content(BN_KIND_TEXT);
        double size[3];
        bn_measure(BN_KIND_TEXT, wire, used, -1, -1, 100, size, 3);
        CHECK(bn_open((const uint8_t *)"Again", 5, 400, 300));
        run(5);
        CHECK(got(BN_EV_ENV, 0)); CHECK(seen[0].kind == BN_EV_LOCALE);
    }
    begin(); make(1, 0, 0, 0, 0, 0, 400, 300);
    apply(); run(50);
    CHECK(shows(@"0 1 0 0 0 400 300\n"));
    begin();
}

/* ---- bytes ---- */

static void cut_short(void) {
    int wrong = 0, cuts = 0;
    apply();
    for (uint32_t s = 0; s < 6; s++) {
        seed(1000 + s);
        begin();
        for (int n = 0; n < 40; n++) change();
        close_order();
        size_t len = used;
        for (size_t k = 0; k < len; k += 1 + roll(3)) { if (bn_apply(wire, k)) wrong++; cuts++; }
        if (!bn_apply(wire, len)) wrong++;
        drain(0);
    }
    CHECK(cuts > 1000); CHECK(wrong == 0);
    take_all(); begin();
}

static void broken_bytes(void) {
    apply();
    for (uint32_t i = 0; i < 4000; i++) {
        @autoreleasepool {
            seed(5000 + i);
            begin();
            if (one_in(4)) {
                for (uint32_t n = roll(400); n; n--) u8((int)roll(one_in(2) ? 256 : 32));
            } else {
                for (int n = 0; n < 12; n++) change();
                for (uint32_t n = 1 + roll(6); n && used > 5; n--) wire[4 + roll((uint32_t)used - 4)] = (uint8_t)roll(256);
            }
            close_order();
            bn_apply(wire, used);
            if (one_in(40)) drain(5);
        }
    }
    /* Views with numbers that nobody knows are left now. */
    bn_close();
    CHECK(bn_open((const uint8_t *)"Checks", 6, 400, 300));
    used = 0; u32(BN_WIRE_VERSION + 1); close_order();
    CHECK(!bn_apply(wire, used)); CHECK(!bn_apply(wire, 3)); CHECK(!bn_apply(wire, 0));
    seed(9);
    int none = 0;
    for (uint32_t i = 0; i < 3000; i++) {
        @autoreleasepool {
            uint32_t kind = roll(9);
            double got[3] = {0, 0, 0};
            used = 0;
            some_content(kind);
            size_t len = one_in(2) ? used : roll((uint32_t)used + 1);
            uint8_t *p = malloc(len ? len : 1); /* so that a read past the end is noticed */
            memcpy(p, wire, len);
            bn_measure(kind, p, len, number(), -1, number(), got, 3);
            if (!(got[0] == got[0] && got[1] == got[1])) none++;
            free(p);
        }
    }
    CHECK(none == 0);
    begin(); make(1, 0, 0, 0, 0, 0, 400, 300);
}

static void random_updates(void) {
    int unread = 0;
    apply();
    for (uint32_t s = 0; s < 40; s++) {
        seed(s);
        for (uint32_t i = 0; i < 60; i++) {
            @autoreleasepool {
                begin();
                for (uint32_t n = roll(30); n; n--) change();
                close_order();
                if (!bn_apply(wire, used)) unread++;
                for (uint32_t n = roll(4); n; n--) poke();
                if (one_in(30)) drain(one_in(4) ? 15 : 0);
            }
        }
        begin(); order(BN_OP_RESIZE); f32(400); f32(300); apply();
        take_all();
    }
    CHECK(unread == 0);
    begin();
}

/* The room for the letters stays that of the area, however often it changes. */
static void area_widths(void) {
    make(2, 1, 0, BN_KIND_INPUT, 0, 0, 200, 60); field(2, "words", LINES, 0); apply();
    NSTextView *t = (NSTextView *)bn_find(2)->edit;
    seed(7);
    for (int i = 0; i < 300; i++) {
        double w = i % 50 == 49 ? 0 : 40 + roll(20000) / 97.0;
        begin(); frame(2, 0, 0, w, 60); apply();
        CHECK(fabs(t.textContainer.size.width - w) < 0.01);
    }
    begin();
}

static void senseless_fonts(void) {
    static const float sizes[] = {1e-30f, 0.001f, 9999, 1e6f, 1e30f, INFINITY, -5, NAN};
    for (size_t i = 0; i < COUNT(sizes); i++) {
        begin();
        for (int kind = BN_KIND_TEXT; kind <= BN_KIND_INPUT; kind += BN_KIND_INPUT - BN_KIND_TEXT) {
            uint64_t id = 2 + (uint64_t)(kind == BN_KIND_INPUT);
            make(id, 1, 0, kind, 0, 0, 300, 100);
            content(id);
            if (kind == BN_KIND_TEXT) { u8(0); u32(0); u8(0); u8(0); u32(1); str("Text"); str(""); } else { u8(0); u8(0); u8(i % 2); u8(0); u32(0); u32(0); }
            u32(0xff000000); f32(sizes[i]); u16(400); u8(0); f32(0); f32(0); u8(0); u8(0); u32(0); str("");
            if (kind == BN_KIND_INPUT) { str(""); str("Text"); }
            close_content();
        }
        focus_on(3);
        apply(); drain(20);
        double w, h;
        NSFont *f = bn_font((BnTextStyle){.size = sizes[i]});
        CHECK(f != nil); CHECK(f.pointSize > 0 && f.pointSize <= 10000);
        w = bn_line_height(f); h = w;
        CHECK(isfinite(h) && w > 0);
        begin(); take_away(2); take_away(3); apply();
    }
    begin();
}

/* AppKit throws when the process with the clipboard does not answer, and in a view of its own. */
static void what_appkit_throws(void) {
    Method m = class_getInstanceMethod([NSPasteboard class], @selector(setString:forType:));
    IMP was = method_setImplementation(m, imp_implementationWithBlock(^BOOL(id me, NSString *s, NSString *type) {
        (void)me; (void)s; (void)type;
        [NSException raise:NSPasteboardCommunicationException format:@"for a check"];
        return NO;
    }));
    make(2, 1, 0, BN_KIND_TEXT, 0, 0, 100, 20); text(2, "words", YES);
    order(BN_OP_COPY); str("copied");
    make(3, 1, 2, 0, 0, 30, 100, 20); apply(); run(5);
    CHECK(bn_find(3) != nil);
    BNView *v = bn_find(2);
    [v selectAll:nil];
    CHECK([NSApp sendAction:@selector(copy:) to:v from:nil]);
    method_setImplementation(m, was);
    m = class_getInstanceMethod([BNWindow class], @selector(sendEvent:));
    was = method_setImplementation(m, imp_implementationWithBlock(^(id me, NSEvent *e) { (void)me; (void)e; [NSException raise:NSGenericException format:@"for a check"]; }));
    [NSApp postEvent:mouse_event(NSEventTypeLeftMouseDown, 10, 10, 1) atStart:NO];
    run(5);
    method_setImplementation(m, was);
    begin(); wants(3, BN_WANTS_PRESS); apply();
    click(10, 40, 1); run(1);
    CHECK(got(BN_EV_PRESS, 3));
    begin();
}

/* ---- many ---- */

static void deep_trees(void) {
    enum { DEEP = 900 };
    for (uint64_t i = 2; i < DEEP; i++) make(i, i - 1, 0, i % 7 ? BN_KIND_VIEW : BN_KIND_SCROLL, 0, 0, 100, 100);
    wants(DEEP - 1, BN_WANTS_PRESS | BN_FOCUSABLE | BN_TAB_STOP);
    apply(); run(20);
    CHECK(bn_find(DEEP - 1) != nil); CHECK(under(50, 50) == DEEP - 1);
    click(50, 50, 1); run(1);
    CHECK(got(BN_EV_PRESS, DEEP - 1));
    /* One that is too deep to draw ends somewhere, but does no harm. */
    begin(); for (uint64_t i = DEEP; i < 5000; i++) make(i, i - 1, 0, 0, 0, 0, 100, 100); apply(); run(20);
    CHECK(bn_find(DEEP) != nil); CHECK(bn_find(4999) == nil);
    begin();
}

/* A list of 10,000 rows with a text in each. */
static void long_lists(void) {
    enum { ROWS = 10000 };
    make(2, 1, 0, BN_KIND_SCROLL, 0, 0, 200, 300);
    scrolls(2, 0, 1, (BnScroll){0});
    order(BN_OP_EXTENT); u64(2); f32(200); f32(ROWS * 20.0);
    for (uint32_t i = 0; i < ROWS; i++) {
        uint64_t row = 10 + i * 2;
        char t[32];
        snprintf(t, sizeof t, "Row %u", i);
        make(row, 2, i ? row - 2 : 0, BN_KIND_VIEW, 0, (float)i * 20, 200, 20);
        make(row + 1, row, 0, BN_KIND_TEXT, 4, 0, 190, 20); text(row + 1, t, NO);
    }
    double from = bn_now();
    apply();
    double made = bn_now() - from, steps = 0, changes = 0, shown = 0;
    run(1);
    for (int i = 0; i < 20; i++) {
        from = bn_now();
        begin(); order(BN_OP_SCROLL_TO); u64(2); f32(0); f32((i + 1) * 37); u8(0); apply();
        steps += (bn_now() - from) / 20;
        run(0);
        from = bn_now();
        begin(); text(11, i % 2 ? "Changed" : "Again", NO); apply();
        changes += (bn_now() - from) / 20;
        from = bn_now();
        run(0);
        shown += (bn_now() - from) / 20;
    }
    CHECK(under(10, 10) == 10 + 37 * 2 + 1);
    from = bn_now();
    begin(); take_away(2); apply();
    printf("      20,001 views: made in %.0f ms, scrolled in %.1f ms, changed in %.1f ms, drawn in %.1f ms, gone in %.0f ms\n", made, steps, changes, shown, bn_now() - from);
    CHECK(made < 20000);
    begin();
}

/* Nothing keeps a view that was taken away, or what belongs to it. */
static void gone_for_good(void) {
    apply();
    static const uint8_t controls[] = {BN_CHECKBOX, BN_SLIDER, BN_PROGRESS, BN_SPINNER};
    for (int kind = 0; kind < BN_KIND_CONTROL + (int)COUNT(controls); kind++) {
        __weak BNView *view;
        __weak id words, inner;
        @autoreleasepool {
            begin(); make(2, 1, 0, MIN(kind, BN_KIND_CONTROL), 10, 10, 100, 40);
            make(3, kind ? 1 : 2, 0, BN_KIND_INPUT, 10, 60, 100, 40); field(3, "words", LINES, 0);
            wants(2, 0xfff);
            if (kind == BN_KIND_TEXT) text(2, "words", YES);
            if (kind == BN_KIND_INPUT) field(2, "words", PLAIN, 0);
            if (kind >= BN_KIND_CONTROL) control(2, controls[kind - BN_KIND_CONTROL], kind % 2 ? 1 : -1, "words");
            focus_on(kind % 2 ? 3 : 2); apply();
            view = bn_find(2);
            inner = bn_find(2)->inner;
            words = ((NSTextView *)bn_find(3)->edit).textStorage;
            CHECK(view != nil); CHECK(words != nil);
            enter(3, "more");
            click(20, 20, 1);
            [NSApp sendEvent:mouse_event(NSEventTypeMouseMoved, 30, 30, 0)];
            run(5);
            begin(); take_away(2); take_away(3); apply();
        }
        /* What turns a spinner lets go of it at its next step. */
        for (int i = 0; i < 100 && (view || words || inner); i++) @autoreleasepool { run(10); }
        CHECK(view == nil); CHECK(words == nil); CHECK(inner == nil);
    }
    begin();
}

/* What is allocated, in KiB. */
static long in_use(void) {
#ifdef __linux__
    struct mallinfo2 m = mallinfo2();
    return (long)((m.uordblks + m.hblkhd) / 1024);
#else
    malloc_statistics_t s;
    malloc_zone_statistics(NULL, &s);
    return (long)(s.size_in_use / 1024);
#endif
}

static void many_updates(void) {
    enum { UPDATES = 2000 };
    long after[5];
    apply();
    calm = YES;
    for (uint32_t i = 0; i < UPDATES; i++) {
        @autoreleasepool {
            seed(i % 200);
            begin();
            for (uint64_t id = 2; id < 26; id++) {
                uint32_t kind = roll(7);
                make(id, id > 5 && one_in(3) ? 2 : 1, 0, id == 2 ? BN_KIND_VIEW : (int)kind, 10, 10, 200, 120);
                order(BN_OP_LOOK); u64(id); some_look();
                content(id); some_content(id == 2 ? BN_KIND_VIEW : kind); close_content();
                wants(id, any() & 0xfff);
                order(BN_OP_ACCESS); u64(id); some_access();
            }
            focus_on(2 + roll(24));
            apply();
            poke();
            /* Drawing takes far longer than the rest, so not every update waits for it. */
            if (i % 50 == 0) drain(15);
            begin();
            for (uint64_t id = 2; id < 26; id++) take_away(id);
            apply();
            if (i % 10 == 0) drain(0);
        }
        if (i % (UPDATES / 5) == UPDATES / 5 - 1) after[i / (UPDATES / 5)] = in_use();
    }
    calm = NO;
    printf("      in use after each fifth of %d updates: %ld %ld %ld %ld %ld KiB\n", UPDATES, after[0], after[1], after[2], after[3], after[4]);
    CHECK(after[4] - after[1] <= after[1] / 20); /* a sanitizer keeps no count */
    begin();
}

const Check rough_checks[] = {
    {"events of the gone", events_of_the_gone}, {"focus on the way out", focus_on_the_way_out}, {"typing ahead", typing_ahead}, {"composing", composing}, {"turns of the app", turns_of_the_app},
    {"closing and opening", ends}, {"buffers cut short", cut_short}, {"broken bytes", broken_bytes}, {"random updates", random_updates}, {"widths of an area", area_widths}, {"senseless fonts", senseless_fonts}, {"what AppKit throws", what_appkit_throws},
    {"deep trees", deep_trees}, {"long lists", long_lists}, {"gone for good", gone_for_good}, {"many updates", many_updates}, {NULL, NULL}};
