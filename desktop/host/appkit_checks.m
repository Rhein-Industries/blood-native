/* Checks of the AppKit host that need no app: what the user does comes in as AppKit's own events,
 * and what the host makes of it is read through native_host.h and from the views. It goes beyond
 * `checks`: order and focus, transforms, transitions, VoiceOver, keys, selection, drops, overlays.
 * appkit_app_checks.m has what is about the app as a whole, appkit_input_checks.m more of what the user
 * does, appkit_look_checks.m looks at pictures, appkit_canvas_checks.m looks at drawings, and
 * appkit_rough_checks.m is less kind to the host.
 *
 * scripts/check-gnustep.sh runs them on Linux. On a Mac, in desktop/host:
 *   clang -fobjc-arc -framework AppKit -framework QuartzCore -framework CoreImage -framework CoreText \
 *       -framework CoreGraphics -framework Network $(ls appkit*.m | grep -v gnustep) -x c post.c -o /tmp/appkit-checks && /tmp/appkit-checks */
#import "appkit_checks.h"
#include <math.h>
#include <stdio.h>

/* ---- a wire to write on ---- */

uint8_t wire[4 << 20];
size_t used;

void put(const void *p, size_t n) { memcpy(wire + used, p, n); used += n; }
void u8(int v) { uint8_t x = (uint8_t)v; put(&x, 1); }
void u16(int v) { uint16_t x = (uint16_t)v; put(&x, 2); }
void u32(uint32_t v) { put(&v, 4); }
void u64(uint64_t v) { put(&v, 8); }
void f32(double v) { float x = (float)v; put(&x, 4); }
void f64(double v) { put(&v, 8); }
void str(const char *s) { u32((uint32_t)strlen(s)); put(s, strlen(s)); }

/* Every operation says how long it is, which is known once the next one begins. */
static size_t order_at;
static void end_order(void) {
    if (!order_at) return;
    uint32_t n = (uint32_t)(used - order_at - 4);
    memcpy(wire + order_at, &n, 4);
    order_at = 0;
}
void order(int op) { end_order(); u8(op); order_at = used; u32(0); }
void close_order(void) { end_order(); u8(BN_OP_END); }
void begin(void) { order_at = 0; used = 0; u32(BN_WIRE_VERSION); }

void frame(uint64_t id, double x, double y, double w, double h) {
    order(BN_OP_FRAME); u64(id); f32(x); f32(y); f32(w); f32(h);
    for (int i = 0; i < 4; i++) f32(0);
}
void make(uint64_t id, uint64_t parent, uint64_t after, int kind, float x, float y, float w, float h) {
    order(BN_OP_CREATE); u64(id); u64(parent); u64(after); u8(kind); u32(0); u8(0);
    frame(id, x, y, w, h);
}
void make_overlay(uint64_t id, uint64_t after, int layer, float x, float y, float w, float h) {
    order(BN_OP_CREATE); u64(id); u64(0); u64(after); u8(0); u32((uint32_t)layer); u8(0);
    frame(id, x, y, w, h);
}
void move(uint64_t id, uint64_t after) { order(BN_OP_MOVE); u64(id); u64(after); }
void take_away(uint64_t id) { order(BN_OP_REMOVE); u64(id); }
void wants(uint64_t id, uint32_t w) { order(BN_OP_WANTS); u64(id); u32(w); }
void focus_on(uint64_t id) { order(BN_OP_FOCUS); u64(id); }

void look(uint64_t id, uint32_t flags) { order(BN_OP_LOOK); u64(id); u32(flags); }
void transform(double x, double y, double sx, double sy, double turn, double origin) {
    f32(x); f32(y); f32(sx); f32(sy); f32(turn); f32(0); f32(0); f32(origin); f32(origin);
}

void style(void) { u32(0); f32(14); u16(400); u8(0); f32(0); f32(0); u8(0); u8(0); u32(0); str(""); }
static size_t open_at;
void content(uint64_t id) { order(BN_OP_CONTENT); u64(id); open_at = used; u32(0); }
void close_content(void) { uint32_t n = (uint32_t)(used - open_at - 4); memcpy(wire + open_at, &n, 4); }
void text(uint64_t id, const char *s, BOOL selectable) {
    content(id);
    u8(0); u32(0); u8(selectable); u8(1); u32(1); str(s); str(""); style();
    close_content();
}
void field(uint64_t id, const char *s, int how, uint32_t most) {
    content(id);
    u8(how & SECRET ? 1 : 0); u8(0); u8(how & LINES ? 1 : 0); u8(how & READ_ONLY ? 1 : 0); u32(most); u32(0); style(); str("hint"); str(s);
    close_content();
}
void control(uint64_t id, int kind, double value, const char *label) {
    content(id);
    u8(kind); f64(value); f64(0); f64(10); str(label);
    close_content();
}

/* ---- checking ---- */

static int passed, failed;
void check(BOOL ok, const char *what, const char *file, int line) {
    if (ok) { passed++; return; }
    failed++;
    printf("FAIL %s, line %d: %s\n", file, line, what);
}

void apply(void) { close_order(); CHECK(bn_apply(wire, used)); }

Seen seen[512];
int count;

void run(double ms) {
    double stop = bn_now() + ms;
    count = 0;
    /* On a slow machine the time is over before the last event is read. */
    for (;;) {
        static uint8_t bytes[1 << 16];
        double left = MAX(stop - bn_now(), 0);
        size_t n = bn_next(left);
        if (!n && !left) break;
        if (!n || n > sizeof bytes) continue;
        bn_read(bytes, sizeof bytes);
        BnIn in = {bytes, bytes + n, 0};
        Seen *s = &seen[count < 511 ? count++ : 511];
        s->kind = bn_u8(&in); s->id = bn_u64(&in); bn_f64(&in);
        s->a = bn_f64(&in); s->b = bn_f64(&in); bn_f64(&in); bn_f64(&in);
        s->mods = bn_u32(&in); s->code = bn_u32(&in);
        BnStr t = bn_str(&in);
        snprintf(s->text, sizeof s->text, "%.*s", (int)t.len, t.p);
    }
}
const Seen *event(int kind, uint64_t id) {
    static const Seen none = {.kind = -1, .a = NAN};
    for (int i = 0; i < count; i++) if (seen[i].kind == kind && seen[i].id == id) return &seen[i];
    return &none;
}
BOOL got(int kind, uint64_t id) { return event(kind, id)->kind == kind; }
BOOL said(int kind, uint64_t id, const char *text) { return got(kind, id) && !strcmp(event(kind, id)->text, text); }
int number_of(int kind) {
    int n = 0;
    for (int i = 0; i < count; i++) n += seen[i].kind == kind;
    return n;
}

NSString *dump(void) {
    static uint8_t bytes[1 << 16];
    size_t n = bn_probe_dump(bytes, sizeof bytes);
    return [[NSString alloc] initWithBytes:bytes length:MIN(n, sizeof bytes) encoding:NSUTF8StringEncoding];
}
BOOL shows(NSString *line) { return [dump() containsString:line]; }
NSString *order_in(uint64_t id) {
    NSMutableArray *ids = [NSMutableArray array];
    for (BNView *v in bn_children(bn_find(id))) [ids addObject:@(v->nid).stringValue];
    return [ids componentsJoinedByString:@" "];
}

/* ---- the user ---- */

NSPoint spot(double x, double y) { return [bn_stage convertPoint:NSMakePoint(x, y) toView:nil]; }
uint64_t under(double x, double y) { BNView *v = bn_hit(spot(x, y)); return v ? v->nid : 0; }
NSEventModifierFlags held_down;
NSEvent *mouse_event(NSEventType t, double x, double y, int clicks) {
    return [NSEvent mouseEventWithType:t location:spot(x, y) modifierFlags:held_down timestamp:0 windowNumber:bn_window.windowNumber context:nil eventNumber:0 clickCount:clicks pressure:1];
}
void mouse(NSEventType t, double x, double y, int clicks) { [NSApp sendEvent:mouse_event(t, x, y, clicks)]; }
void click(double x, double y, int clicks) {
    mouse(NSEventTypeLeftMouseDown, x, y, clicks);
    mouse(NSEventTypeLeftMouseUp, x, y, clicks);
}
/* Where a key is on an American keyboard: a Mac's input methods go by that. */
static unsigned short code_of(unichar c) {
    static const struct { unichar c; unsigned short code; } keys[] = {
        {'a', 0}, {'A', 0}, {'x', 7}, {'c', 8}, {'b', 11}, {'/', 0x2c}, {13, 0x24}, {'\t', 0x30}, {NSBackTabCharacter, 0x30}, {' ', 0x31}, {0x7f, 0x33}, {0x1b, 0x35}, {3, 0x4c},
        {NSHomeFunctionKey, 0x73}, {NSPageUpFunctionKey, 0x74}, {NSDeleteFunctionKey, 0x75}, {NSEndFunctionKey, 0x77}, {NSPageDownFunctionKey, 0x79}, {NSF1FunctionKey, 0x7a},
        {NSLeftArrowFunctionKey, 0x7b}, {NSRightArrowFunctionKey, 0x7c}, {NSDownArrowFunctionKey, 0x7d}, {NSUpArrowFunctionKey, 0x7e}};
    for (size_t i = 0; i < sizeof keys / sizeof *keys; i++) if (keys[i].c == c) return keys[i].code;
    return 0x7f; /* no key at all */
}

void half_key(unichar c, NSEventModifierFlags mods, BOOL down) {
    NSString *s = [NSString stringWithCharacters:&c length:1];
    NSEvent *e = [NSEvent keyEventWithType:down ? NSEventTypeKeyDown : NSEventTypeKeyUp location:NSMakePoint(0, 0) modifierFlags:mods timestamp:0 windowNumber:bn_window.windowNumber context:nil characters:s charactersIgnoringModifiers:s isARepeat:NO keyCode:code_of(c)];
    /* Through the queue, so that it is the current event. */
    [NSApp postEvent:e atStart:YES];
    e = [NSApp nextEventMatchingMask:NSEventMaskFromType(NSEventTypeKeyDown) | NSEventMaskFromType(NSEventTypeKeyUp) untilDate:NSDate.distantPast inMode:NSDefaultRunLoopMode dequeue:YES];
    if (e) [NSApp sendEvent:e];
}
void key(unichar c, NSEventModifierFlags mods) {
    half_key(c, mods, YES);
    half_key(c, mods, NO);
}
BOOL probe(uint32_t what, uint64_t id, double a, const char *s) { return bn_probe(what, id, a, 0, (const uint8_t *)s, strlen(s)) != 0; }
BOOL enter(uint64_t id, const char *s) { return probe(BN_EV_TEXT, id, 0, s); }
BOOL press_key(const char *name, uint32_t mods) { return probe(BN_EV_KEY, 0, mods, name); }

/* Something dragged in from another app. */
@interface Dragged : NSObject {
@public
    NSPasteboard *board;
    NSPoint at;
}
@end
@implementation Dragged
- (NSPasteboard *)draggingPasteboard { return board; }
- (NSPoint)draggingLocation { return at; }
@end

/* ---- the checks; each starts with an empty page, which is view 1 ---- */

static void moves_keep_the_focus(void) {
    for (uint64_t i = 10; i < 14; i++) make(i, 1, i == 10 ? 0 : i - 1, i == 11 ? BN_KIND_INPUT : 0, 0, (float)(i - 10) * 30, 100, 24);
    wants(11, BN_WANTS_FOCUS | BN_FOCUSABLE | BN_TAB_STOP);
    field(11, "abc", PLAIN, 0);
    apply(); run(20);
    CHECK(bn_probe(BN_EV_FOCUS, 11, 0, 0, NULL, 0));
    run(20);
    CHECK(event(BN_EV_FOCUS, 11)->a == 1);
    CHECK(shows(@"abc|3 [focus]")); /* one goes on typing at the end */
    begin(); order(BN_OP_SELECT); u64(11); u64(1); u64(1); apply();
    id editor = bn_window.firstResponder;

    begin(); move(11, 13); apply(); run(20);
    CHECK([order_in(1) isEqual:@"10 12 13 11"]);
    CHECK(bn_window.firstResponder == editor);
    CHECK(number_of(BN_EV_FOCUS) == 0);
    CHECK(shows(@"abc|1 [focus]"));
    begin(); move(11, 0); move(10, 13); apply(); run(20);
    CHECK([order_in(1) isEqual:@"11 12 13 10"]);
    CHECK(bn_window.firstResponder == editor);

    begin(); take_away(11); apply(); run(20);
    CHECK(!got(BN_EV_FOCUS, 11));
    CHECK(!bn_find(11));
}

static void transforms_and_clips(void) {
    make(2, 1, 0, 0, 100, 100, 100, 20); look(2, TRANSFORM); transform(0, 0, 1, 1, 90, 0.5);
    make(3, 2, 0, 0, 0, 0, 10, 20);
    make(4, 1, 2, 0, 250, 100, 40, 40); look(4, TRANSFORM); transform(10, 0, 2, 0.5, 0, 0);
    make(5, 1, 4, 0, 10, 10, 40, 40); look(5, CLIP);
    make(6, 5, 0, 0, 30, 30, 40, 40);
    make(7, 1, 5, 0, 60, 10, 20, 20);
    make(8, 7, 0, 0, 25, 0, 20, 20);
    apply(); run(20);
    /* A bar that is turned stands on end. */
    CHECK(under(150, 110) == 2); CHECK(under(150, 155) == 2); CHECK(under(105, 110) == 1);
    CHECK(under(150, 65) == 3);
    CHECK(shows(@"3 0 140 60 20 10\n"));
    NSPoint p = bn_local(bn_find(3), spot(150, 65));
    CHECK(fabs(p.x - 5) < 0.01); CHECK(fabs(p.y - 10) < 0.01);
    CHECK(under(255, 110) == 1); CHECK(under(265, 110) == 4); CHECK(under(335, 115) == 4); CHECK(under(335, 125) == 1);
    CHECK(shows(@"4 0 260 100 80 20\n"));
    /* What reaches out of a view can be pressed, unless that clips it. */
    CHECK(under(45, 45) == 6); CHECK(under(55, 55) == 1);
    CHECK(under(90, 15) == 8); CHECK(under(82, 15) == 1);

    begin(); look(2, TRANSFORM); transform(7, 3, 1, 1, 0, 0.5); apply(); run(10);
    CHECK(shows(@"2 0 107 103 100 20\n"));
    CHECK(under(110, 105) == 3);
    /* What is disabled is still in the way: a press on it presses nothing. */
    begin(); wants(2, BN_DISABLED); wants(1, BN_WANTS_PRESS); apply();
    CHECK(under(110, 105) == 3);
    click(110, 105, 1); run(1);
    CHECK(number_of(BN_EV_PRESS) == 0);
    begin(); wants(2, 0); apply();
    click(110, 105, 1); run(1);
    CHECK(said(BN_EV_PRESS, 1, ""));
    begin(); look(2, INERT); apply();
    CHECK(under(110, 105) == 1);
}

static void transitions(void) {
    make(2, 1, 0, 0, 0, 0, 50, 50); look(2, COLOR); u32(0xff0000ff);
    apply(); run(60);
    begin();
    look(2, COLOR | OPACITY | ANIMATED); u32(0x0000ffff); f32(0.5);
    f32(2000); f32(0); u32(0xffffffff); f32(0); f32(0); f32(1); f32(1);
    frame(2, 100, 0, 50, 50);
    apply(); run(600);
    BNView *v = bn_find(2);
    double x = v.frame.origin.x, gone = (1 - v.alphaValue) / 0.5, part = (bn_now() - v->since) / 2000;
    CHECK(v->easing);
    CHECK(x > 5); CHECK(x < 95);
    CHECK(fabs(gone - x / 100) < 0.05); CHECK(fabs(part - x / 100) < 0.2);
    /* Turns around where it is. */
    begin(); frame(2, 0, 0, 50, 50); apply(); run(1);
    CHECK(fabs(v.frame.origin.x - x) < 25);
    for (double stop = bn_now() + 8000; v->easing && bn_now() < stop;) run(50);
    CHECK(!v->easing); CHECK(v.frame.origin.x == 0); CHECK(fabs(v.alphaValue - 0.5) < 0.01);
}

/* `flags` are those of bn_access; what they promise has to follow. */
void said_of(uint64_t id, int role, uint32_t flags, int checked, int selected, int pressed, const char *label, const char *hint, const char *value) {
    order(BN_OP_ACCESS); u64(id);
    u8(role); u32(flags); u8(checked); u8(selected); u8(0); u8(pressed); str(label); str(hint); str(value);
}
static void named(uint64_t id, int role, int checked, int selected, int level, const char *label) {
    said_of(id, role, level ? 256 : 0, checked, selected, 0, label, "a hint", "");
    if (level) u32((uint32_t)level);
}

static void assistive_tools(void) {
    make(2, 1, 0, 0, 10, 10, 100, 30); named(2, BN_ROLE_BUTTON, 0, 0, 0, ""); wants(2, BN_WANTS_PRESS | BN_FOCUSABLE | BN_TAB_STOP);
    make(3, 2, 0, BN_KIND_TEXT, 5, 5, 50, 20); text(3, "Save", NO);
    make(4, 2, 3, BN_KIND_TEXT, 55, 5, 40, 20); text(4, "all", NO);
    make(5, 1, 2, BN_KIND_TEXT, 10, 50, 100, 20); text(5, "Plain", NO);
    make(6, 1, 5, 0, 10, 80, 100, 20);
    make(7, 1, 6, 0, 10, 110, 100, 20); named(7, BN_ROLE_CHECKBOX, 2, 0, 0, "Agree"); wants(7, BN_WANTS_PRESS);
    apply(); run(20);
    BNView *button = bn_find(2), *words = bn_find(5), *group = bn_find(6), *box = bn_find(7);
    /* A button is one thing, named by what is written on it. */
    CHECK(button.isAccessibilityElement); CHECK([button.accessibilityRole isEqual:NSAccessibilityButtonRole]);
    CHECK([button.accessibilityLabel isEqual:@"Save all"]); CHECK(button.accessibilityChildren.count == 0);
    CHECK(words.isAccessibilityElement); CHECK([words.accessibilityRole isEqual:NSAccessibilityStaticTextRole]);
    CHECK([words.accessibilityValue isEqual:@"Plain"]);
    CHECK(!group.isAccessibilityElement);
    CHECK([box.accessibilityRole isEqual:NSAccessibilityCheckBoxRole]); CHECK([box.accessibilityLabel isEqual:@"Agree"]);
    CHECK([box.accessibilityHelp isEqual:@"a hint"]); CHECK([box.accessibilityValue isEqual:@1]);
    CHECK(![box isAccessibilitySelectorAllowed:@selector(isAccessibilityExpanded)]);
    begin(); named(7, BN_ROLE_TAB, 0, 2, 0, "First"); apply();
    CHECK([box.accessibilitySubrole isEqual:NSAccessibilityTabButtonSubrole]); CHECK([box.accessibilityValue isEqual:@1]);
    begin(); named(7, BN_ROLE_HEADING, 0, 0, 2, "Top"); apply();
    CHECK([box.accessibilityValue isEqual:@2]);

    CHECK([button accessibilityPerformPress]); run(10);
    CHECK(number_of(BN_EV_PRESS) == 1); CHECK(got(BN_EV_PRESS, 2));
    CHECK(![words accessibilityPerformPress]); CHECK(![button accessibilityPerformShowMenu]);
    button.accessibilityFocused = YES;
    CHECK(button.isAccessibilityFocused);
    begin(); wants(2, BN_WANTS_PRESS | BN_DISABLED); apply();
    CHECK(![button accessibilityPerformPress]); CHECK(!button.isAccessibilityEnabled);
}

/* Of a key's text the name and what it types, before its place and what it types without modifiers. */
static BOOL is_key(const Seen *s, const char *text) { size_t n = strlen(text); return !strncmp(s->text, text, n) && s->text[n] == 0x1f; }

static void key_names(void) {
    static const struct { unichar c; const char *text; } all[] = {
        {13, "Enter\x1f"}, {3, "Enter\x1f"}, {0x1b, "Escape\x1f"}, {0x7f, "Backspace\x1f"}, {NSDeleteFunctionKey, "Delete\x1f"},
        {NSUpArrowFunctionKey, "ArrowUp\x1f"}, {NSDownArrowFunctionKey, "ArrowDown\x1f"}, {NSLeftArrowFunctionKey, "ArrowLeft\x1f"},
        {NSRightArrowFunctionKey, "ArrowRight\x1f"}, {NSHomeFunctionKey, "Home\x1f"}, {NSEndFunctionKey, "End\x1f"},
        {NSPageUpFunctionKey, "PageUp\x1f"}, {NSPageDownFunctionKey, "PageDown\x1f"}, {NSInsertFunctionKey, "Insert\x1f"},
        {NSF1FunctionKey, "F1\x1f"}, {NSF1FunctionKey + 11, "F12\x1f"}, {'a', "a\x1f" "a"}, {'A', "A\x1f" "A"}, {' ', " \x1f "},
        {0xe9, "\u00e9\x1f\u00e9"}, {'/', "/\x1f/"}};
    make(2, 1, 0, 0, 0, 0, 100, 30); wants(2, BN_WANTS_KEYS | BN_FOCUSABLE | BN_TAB_STOP);
    focus_on(2);
    apply(); run(20);
    for (size_t i = 0; i < sizeof all / sizeof *all; i++) {
        key(all[i].c, 0); run(1);
        BOOL right = count == 2 && seen[0].kind == BN_EV_KEY && seen[0].id == 2 && seen[0].a == 1 && is_key(&seen[0], all[i].text) && seen[1].a == 0;
        if (!right) printf("     key %x gave %d events, the first is \"%s\"\n", all[i].c, count, seen[0].text);
        CHECK(right);
    }
    key('c', NSEventModifierFlagControl); run(1);
    CHECK(is_key(event(BN_EV_KEY, 2), "c\x1f")); CHECK(event(BN_EV_KEY, 2)->mods == BN_CTRL);
    /* The focus shows when it moves because of a key. */
    begin(); make(3, 1, 2, 0, 0, 40, 100, 30); wants(3, BN_WANTS_FOCUS | BN_WANTS_KEYS | BN_FOCUSABLE); apply();
    key(NSDownArrowFunctionKey, 0);
    begin(); focus_on(3); apply(); run(1);
    CHECK(event(BN_EV_FOCUS, 3)->a == 1); CHECK(event(BN_EV_FOCUS, 3)->b == 1);
    click(300, 200, 1);
    begin(); focus_on(2); apply(); run(1);
    begin(); focus_on(3); apply(); run(1);
    CHECK(event(BN_EV_FOCUS, 3)->a == 1); CHECK(event(BN_EV_FOCUS, 3)->b == 0);
    begin(); focus_on(2); apply(); run(1);
    /* These two press what can be pressed. */
    begin(); wants(2, BN_WANTS_PRESS | BN_FOCUSABLE | BN_TAB_STOP); apply();
    key(' ', 0); run(1);
    CHECK(number_of(BN_EV_PRESS) == 1); CHECK(number_of(BN_EV_KEY) == 0);
    key(13, 0); run(1);
    CHECK(number_of(BN_EV_PRESS) == 1);
}

static double height_of(const char *s, double width) {
    double out[3] = {0};
    used = 0;
    u8(0); u32(0); u8(0); u8(1); u32(1); str(s); str(""); style();
    bn_measure(BN_KIND_TEXT, wire, used, width, -1, -1, out, 3);
    return out[1];
}

static void measuring(void) {
    apply();
    /* Heights are whole points, so that two lines may be a point lower than twice one line. */
    double one = height_of("some words", -1), two = height_of("some words", 50);
    CHECK(one > 10); CHECK(one < 30);
    CHECK(height_of("some words", 1000) == one);
    CHECK(two > 2 * one - 2); CHECK(two <= 2 * one);
    CHECK(height_of("some\nwords", -1) == two);
    CHECK(fabs(height_of("some\n", -1) - two) <= 1);
    CHECK(fabs(height_of("", -1) - one) <= 1); CHECK(height_of("", 0) == height_of("", -1));
    /* Even the narrowest box is a limit. */
    CHECK(height_of("some words", 0) > 8 * (one - 1));
}

static void selection(void) {
    make(2, 1, 0, BN_KIND_TEXT, 10, 10, 300, 20); text(2, "some words here", YES);
    apply(); run(20);
    BNView *v = bn_find(2);
    click(12, 18, 1);
    CHECK(v->selected.length == 0);
    click(12, 18, 2);
    CHECK(NSEqualRanges(v->selected, NSMakeRange(0, 4)));
    click(12, 18, 3);
    CHECK(NSEqualRanges(v->selected, NSMakeRange(0, 15)));
    mouse(NSEventTypeLeftMouseDown, 10.5, 18, 1);
    CHECK(v->selected.length == 0);
    mouse(NSEventTypeLeftMouseDragged, 300, 18, 1);
    mouse(NSEventTypeLeftMouseUp, 300, 18, 1);
    CHECK(NSEqualRanges(v->selected, NSMakeRange(0, 15)));
    [NSApp sendAction:@selector(copy:) to:nil from:nil];
    CHECK([[NSPasteboard.generalPasteboard stringForType:NSPasteboardTypeString] isEqual:@"some words here"]);
}

static void presses(void) {
    make(2, 1, 0, 0, 10, 10, 100, 30); wants(2, BN_WANTS_PRESS | BN_WANTS_ACTIVE | BN_WANTS_POINTER);
    apply(); run(20);
    click(20, 20, 1); run(1);
    CHECK(number_of(BN_EV_ACTIVE) == 2); CHECK(event(BN_EV_ACTIVE, 2)->a == 1); CHECK(event(BN_EV_PRESS, 2)->a == 1);
    CHECK(event(BN_EV_POINTER, 2)->a == 10); CHECK(event(BN_EV_POINTER, 2)->b == 10); CHECK(event(BN_EV_POINTER, 2)->code == 0);
    /* Let go of beside the button. */
    mouse(NSEventTypeLeftMouseDown, 20, 20, 1); mouse(NSEventTypeLeftMouseDragged, 200, 200, 1); mouse(NSEventTypeLeftMouseUp, 200, 200, 1); run(1);
    CHECK(number_of(BN_EV_ACTIVE) == 2); CHECK(number_of(BN_EV_PRESS) == 0);
    /* The release went to a menu or to another app: the next movement ends the press. */
    mouse(NSEventTypeLeftMouseDown, 20, 20, 1); run(1);
    CHECK(event(BN_EV_ACTIVE, 2)->a == 1);
    [bn_stage mouseMoved:mouse_event(NSEventTypeMouseMoved, 25, 20, 0)]; run(1);
    CHECK(event(BN_EV_ACTIVE, 2)->a == 0); CHECK(number_of(BN_EV_PRESS) == 0); CHECK(event(BN_EV_POINTER, 2)->code == 3);
}

static void drops(void) {
    make(2, 1, 0, 0, 10, 10, 100, 100); wants(2, BN_WANTS_DROP);
    make(3, 2, 0, 0, 0, 0, 50, 50);
    apply(); run(20);
    Dragged *d = [Dragged new];
    id info = d;
    d->board = [NSPasteboard pasteboardWithName:@"bn-checks"];
    [d->board declareTypes:@[NSPasteboardTypeString] owner:nil];
    [d->board setString:@"dropped" forType:NSPasteboardTypeString];
    d->at = spot(20, 20);
    CHECK([bn_stage draggingEntered:info] == NSDragOperationCopy); run(1);
    CHECK(event(BN_EV_DRAG_OVER, 2)->a == 1);
    CHECK([bn_stage draggingUpdated:info] == NSDragOperationCopy); run(1);
    CHECK(count == 0);
    d->at = spot(300, 200);
    CHECK([bn_stage draggingUpdated:info] == NSDragOperationNone); run(1);
    CHECK(event(BN_EV_DRAG_OVER, 2)->a == 0);
    CHECK(![bn_stage performDragOperation:info]);
    d->at = spot(20, 20);
    CHECK([bn_stage performDragOperation:info]); run(1);
    CHECK(said(BN_EV_DROP_TEXT, 2, "dropped"));
    CHECK(event(BN_EV_DROP_TEXT, 2)->a == 10); CHECK(event(BN_EV_DROP_TEXT, 2)->b == 10);
#ifdef GNUSTEP
    [d->board declareTypes:@[NSFilenamesPboardType] owner:nil];
    [d->board setPropertyList:@[@"/tmp/a b", @"/tmp/c"] forType:NSFilenamesPboardType];
#else
    [d->board clearContents];
    [d->board writeObjects:@[[NSURL fileURLWithPath:@"/tmp/a b"], [NSURL fileURLWithPath:@"/tmp/c"]]];
#endif
    CHECK([bn_stage performDragOperation:info]); run(1);
    CHECK(said(BN_EV_DROP_FILES, 2, "/tmp/a b\x1f/tmp/c"));
    CHECK(event(BN_EV_DROP_FILES, 2)->a == 10); CHECK(event(BN_EV_DROP_FILES, 2)->b == 10);
}

static void fields(void) {
    make(2, 1, 0, BN_KIND_INPUT, 0, 0, 100, 24); field(2, "", SECRET, 0);
    make(3, 1, 2, BN_KIND_INPUT, 0, 30, 100, 24); field(3, "ro", READ_ONLY, 0);
    make(4, 1, 3, BN_KIND_INPUT, 0, 60, 100, 24); field(4, "", PLAIN, 3);
    make(5, 1, 4, BN_KIND_INPUT, 0, 90, 100, 60); field(5, "", LINES, 0);
    apply(); run(20);
    CHECK([bn_find(2)->edit isKindOfClass:[NSSecureTextField class]]);
    CHECK(enter(2, "pw")); run(1);
    CHECK(said(BN_EV_TEXT, 2, "pw"));
    CHECK(!enter(3, "x")); run(1);
    CHECK(!got(BN_EV_TEXT, 3)); CHECK([bn_field_text(bn_find(3)) isEqual:@"ro"]);
    enter(4, "abcdef"); run(1);
    CHECK([bn_field_text(bn_find(4)) isEqual:@"abc"]);
    /* Enter starts a line in one field and sends the other. */
    CHECK(bn_focus(bn_find(5)));
    key('a', 0); key(13, 0); key('b', 0); run(1);
    CHECK([bn_field_text(bn_find(5)) isEqual:@"a\nb"]); CHECK(number_of(BN_EV_SUBMIT) == 0);
    /* With Control it is the app's. */
    [NSApp postEvent:[NSEvent keyEventWithType:NSEventTypeKeyDown location:NSMakePoint(0, 0) modifierFlags:NSEventModifierFlagControl timestamp:0 windowNumber:bn_window.windowNumber context:nil characters:@"\r" charactersIgnoringModifiers:@"\r" isARepeat:NO keyCode:0x24] atStart:YES];
    [NSApp nextEventMatchingMask:NSEventMaskFromType(NSEventTypeKeyDown) untilDate:NSDate.distantPast inMode:NSDefaultRunLoopMode dequeue:YES];
    [(id<NSTextViewDelegate>)bn_find(5) textView:(NSTextView *)bn_find(5)->edit doCommandBySelector:@selector(insertLineBreak:)]; run(1);
    CHECK([bn_field_text(bn_find(5)) isEqual:@"a\nb"]); CHECK(number_of(BN_EV_KEY) == 1); CHECK(event(BN_EV_KEY, 5)->mods == BN_CTRL);
    CHECK(bn_focus(bn_find(4)));
    key(13, 0); run(1);
    CHECK(number_of(BN_EV_SUBMIT) == 1);
    /* The app may set another text under the user's hands. */
    begin(); order(BN_OP_SELECT); u64(4); u64(1); u64(1); apply();
    begin(); field(4, "ABC", PLAIN, 3); apply(); run(1);
    CHECK(shows(@"ABC|1 [focus]")); CHECK(number_of(BN_EV_TEXT) == 0);
}

static void controls(void) {
    make(2, 1, 0, BN_KIND_CONTROL, 10, 10, 100, 30); control(2, BN_BUTTON, 0, "OK");
    make(3, 1, 2, BN_KIND_CONTROL, 10, 50, 100, 20); control(3, BN_CHECKBOX, 0, "Yes");
    make(4, 1, 3, BN_KIND_CONTROL, 10, 80, 100, 20); control(4, BN_SWITCH, 1, "");
    make(5, 1, 4, BN_KIND_CONTROL, 10, 110, 100, 20); control(5, BN_SLIDER, 4, "");
    apply(); run(20);
    CHECK(count == 0);
    CHECK(bn_probe(BN_EV_PRESS, 2, 0, 0, NULL, 0)); run(1);
    CHECK(number_of(BN_EV_PRESS) == 1);
    CHECK(bn_probe(BN_EV_PRESS, 3, 0, 0, NULL, 0)); run(1);
    CHECK(number_of(BN_EV_TOGGLE) == 1); CHECK(event(BN_EV_TOGGLE, 3)->a == 1);
    /* What the app does not take on goes back. */
    begin(); control(3, BN_CHECKBOX, 0, "Yes"); apply(); run(1);
    CHECK(shows(@"Yes|0")); CHECK(count == 0);
    CHECK(bn_probe(BN_EV_PRESS, 4, 0, 0, NULL, 0)); run(1);
    CHECK(number_of(BN_EV_TOGGLE) == 1); CHECK(event(BN_EV_TOGGLE, 4)->a == 0);
    CHECK(bn_probe(BN_EV_NUMBER, 5, 7, 0, NULL, 0)); run(1);
    CHECK(event(BN_EV_NUMBER, 5)->a == 7);
    begin(); wants(2, BN_DISABLED); apply();
    CHECK(!bn_probe(BN_EV_PRESS, 2, 0, 0, NULL, 0)); CHECK(!((NSControl *)bn_find(2)->inner).isEnabled);
    begin(); wants(2, 0); apply();
    CHECK(((NSControl *)bn_find(2)->inner).isEnabled);
}

static void overlays(void) {
    make(2, 1, 0, 0, 0, 0, 50, 50); wants(2, BN_WANTS_PRESS);
    make_overlay(3, 1, 1, 100, 100, 50, 50);
    make_overlay(4, 3, 2, 200, 100, 50, 50);
    apply(); run(20);
    /* A press on the page closes both and does nothing else. */
    click(10, 10, 1); run(1);
    CHECK(number_of(BN_EV_DISMISS) == 2); CHECK(seen[0].id == 4); CHECK(said(BN_EV_DISMISS, 3, "2"));
    CHECK(number_of(BN_EV_PRESS) == 0);
    click(110, 110, 1); run(1);
    CHECK(number_of(BN_EV_DISMISS) == 1); CHECK(got(BN_EV_DISMISS, 4));
    key(0x1b, 0); run(1);
    CHECK(number_of(BN_EV_DISMISS) == 1); CHECK(event(BN_EV_DISMISS, 4)->a == 0);
    begin(); wants(4, BN_PASSIVE); wants(3, BN_PRESS_THROUGH); apply();
    click(10, 10, 1); run(1);
    CHECK(number_of(BN_EV_DISMISS) == 1); CHECK(got(BN_EV_DISMISS, 3)); CHECK(number_of(BN_EV_PRESS) == 1);
    begin(); wants(4, BN_PASSIVE | BN_NO_POINTER); frame(4, 0, 0, 400, 300); apply();
    CHECK(under(10, 10) == 2);
    begin(); take_away(4); take_away(3); apply();
}

/* The space bar holds a button down as the pointer does, Enter presses it at once. */
static void keys_that_press(void) {
    make(2, 1, 0, 0, 10, 10, 100, 30); wants(2, BN_WANTS_PRESS | BN_WANTS_ACTIVE | BN_WANTS_CONTEXT | BN_FOCUSABLE | BN_TAB_STOP);
    make(3, 1, 2, 0, 10, 50, 100, 30); wants(3, BN_WANTS_PRESS | BN_WANTS_KEYS | BN_FOCUSABLE | BN_TAB_STOP);
    make(4, 1, 3, BN_KIND_CONTROL, 10, 90, 100, 24); control(4, BN_CHECKBOX, 0, "Box");
    focus_on(2); apply(); run(20);
    half_key(' ', 0, YES); run(1);
    CHECK(event(BN_EV_ACTIVE, 2)->a == 1); CHECK(number_of(BN_EV_PRESS) == 0);
    half_key(' ', 0, NO); run(1);
    CHECK(event(BN_EV_ACTIVE, 2)->a == 0); CHECK(number_of(BN_EV_PRESS) == 1);
    /* The focus leaves while the bar is down: nothing is pressed. */
    half_key(' ', 0, YES);
    begin(); focus_on(3); apply();
    half_key(' ', 0, NO); run(1);
    CHECK(number_of(BN_EV_PRESS) == 0); CHECK(number_of(BN_EV_ACTIVE) == 2);
    begin(); focus_on(2); apply(); run(1);
    half_key(13, 0, YES); run(1);
    CHECK(number_of(BN_EV_PRESS) == 1);
    half_key(13, 0, NO); run(1);
    CHECK(count == 0);
    /* What wants keys gets these two as keys. */
    begin(); focus_on(3); apply(); run(1);
    key(' ', 0); key(13, 0); run(1);
    CHECK(number_of(BN_EV_KEY) == 4); CHECK(number_of(BN_EV_PRESS) == 0);
    /* AppKit's own box is switched with either. */
    begin(); focus_on(4); apply(); run(1);
    key(13, 0); run(1);
    CHECK(event(BN_EV_TOGGLE, 4)->a == 1);
    /* The menu opens below what has the focus. */
    begin(); focus_on(2); apply(); run(1);
    CHECK(press_key("ContextMenu", 0)); run(1);
    CHECK(event(BN_EV_CONTEXT, 2)->a == 0); CHECK(event(BN_EV_CONTEXT, 2)->b == 30);
    press_key("F10", BN_SHIFT); run(1);
    CHECK(got(BN_EV_CONTEXT, 2));
    /* Nothing of this in what is disabled, which cannot keep the focus either. */
    begin(); wants(2, BN_WANTS_PRESS | BN_FOCUSABLE | BN_DISABLED); apply(); run(1);
    CHECK(!shows(@"[focus]"));
    key(13, 0); run(1);
    CHECK(number_of(BN_EV_PRESS) == 0);
}

static NSURL *opened;

static void open_it(const char *s) { opened = nil; begin(); order(BN_OP_OPEN_URL); str(s); apply(); }

void link_part(const char *s, const char *to) { str(s); str(to); style(); }

static void links(void) {
    make(2, 1, 0, BN_KIND_TEXT, 10, 10, 300, 40);
    content(2); u8(0); u32(0); u8(0); u8(1); u32(3); link_part("see ", ""); link_part("the manual", "app:manual"); link_part(" first", ""); close_content();
    wants(1, BN_WANTS_PRESS);
    apply(); run(20);
    click(14, 18, 1); run(1);
    CHECK(number_of(BN_EV_LINK) == 0); CHECK(got(BN_EV_PRESS, 1));
    click(60, 18, 1); run(1);
    CHECK(said(BN_EV_LINK, 2, "app:manual")); CHECK(number_of(BN_EV_PRESS) == 0);
    CHECK(probe(BN_EV_LINK, 2, 0, "app:manual")); run(1);
    CHECK(said(BN_EV_LINK, 2, "app:manual"));
    CHECK(!probe(BN_EV_LINK, 2, 0, "app:other"));
    /* A screen reader presses the only one there is. */
    CHECK([bn_find(2) accessibilityPerformPress]); run(1);
    CHECK(said(BN_EV_LINK, 2, "app:manual"));
    /* Pressed there and let go of elsewhere. */
    mouse(NSEventTypeLeftMouseDown, 60, 18, 1); mouse(NSEventTypeLeftMouseUp, 200, 200, 1); run(1);
    CHECK(number_of(BN_EV_LINK) == 0);
    /* An address is opened as it is, a path as the file there, and nothing else. */
    open_it("https://example.org/a?b=c");
    CHECK([opened.absoluteString isEqual:@"https://example.org/a?b=c"]);
    open_it("/tmp/a b");
    CHECK(opened.isFileURL); CHECK([opened.path isEqual:@"/tmp/a b"]);
    open_it("no address"); CHECK(!opened);
    open_it(""); CHECK(!opened);
}

/* Where the caret is, in bytes, for an app that asked for it, and always after the text. */
static void carets(void) {
    make(2, 1, 0, BN_KIND_INPUT, 0, 0, 200, 24); field(2, "", PLAIN, 0); wants(2, BN_WANTS_SELECT | BN_WANTS_FOCUS);
    make(3, 1, 2, BN_KIND_INPUT, 0, 30, 200, 60); field(3, "", LINES, 0); wants(3, BN_WANTS_SELECT);
    focus_on(2); apply(); run(20);
    for (uint64_t id = 2; id < 4; id++) {
        begin(); focus_on(id); apply(); run(5);
        CHECK(enter(id, "\u00e9\U0001f600x")); run(5);
        CHECK(said(BN_EV_TEXT, id, "\u00e9\U0001f600x"));
        CHECK(event(BN_EV_SELECT, id)->a == 7); CHECK(event(BN_EV_SELECT, id)->b == 7);
        CHECK(event(BN_EV_SELECT, id) > event(BN_EV_TEXT, id));
        key(NSLeftArrowFunctionKey, 0); run(5);
        CHECK(event(BN_EV_SELECT, id)->a == 6);
        key(NSLeftArrowFunctionKey, 0); run(5);
        CHECK(event(BN_EV_SELECT, id)->a == 2); CHECK(number_of(BN_EV_TEXT) == 0);
        /* The app's own choice is no event, and never cuts a letter in two. */
        begin(); order(BN_OP_SELECT); u64(id); u64(3); u64(6); apply(); run(5);
        CHECK(number_of(BN_EV_SELECT) == 0);
        CHECK(NSEqualRanges(bn_field_caret(bn_find(id)), NSMakeRange(1, 2)));
    }
}

/* Tab belongs to the app, in a text of many lines, too; and a disabled field cannot be typed in. */
static void tabs(void) {
    make(2, 1, 0, BN_KIND_INPUT, 0, 0, 200, 60); field(2, "abc", LINES, 0);
    make(3, 1, 2, 0, 0, 70, 100, 30); wants(3, BN_FOCUSABLE | BN_TAB_STOP);
    make(4, 1, 3, BN_KIND_INPUT, 0, 110, 200, 24); field(4, "def", PLAIN, 0);
    focus_on(2); apply(); run(20);
    key('\t', 0); run(5);
    CHECK([bn_field_text(bn_find(2)) isEqual:@"abc"]);
    CHECK(is_key(event(BN_EV_KEY, 2), "Tab\x1f"));
    for (uint64_t id = 2; id < 5; id += 2) {
        begin(); focus_on(id); wants(id, BN_DISABLED); apply(); run(5);
        CHECK(!shows(@"[focus]")); CHECK(!enter(id, "x"));
        begin(); wants(id, 0); apply(); run(5);
        CHECK(enter(id, "x"));
    }
}

static void modal(void) {
    make(2, 1, 0, 0, 0, 0, 50, 50); wants(2, BN_WANTS_PRESS | BN_FOCUSABLE);
    make_overlay(3, 1, 1, 100, 100, 200, 100); wants(3, BN_MODAL);
    make(4, 3, 0, 0, 0, 0, 50, 50); wants(4, BN_WANTS_PRESS | BN_FOCUSABLE | BN_TAB_STOP);
    make_overlay(5, 3, 2, 0, 200, 50, 50); wants(5, BN_PASSIVE);
    apply(); run(20);
    CHECK(!probe(BN_EV_PRESS, 2, 0, "")); CHECK(probe(BN_EV_PRESS, 4, 0, "")); run(1);
    click(10, 10, 1); run(1);
    CHECK(number_of(BN_EV_PRESS) == 0); CHECK(said(BN_EV_DISMISS, 3, "0"));
    /* What only tells something is not in the way of anything and is not asked to go. */
    click(10, 210, 1); run(1);
    CHECK(!got(BN_EV_DISMISS, 5));
    press_key("Escape", 0); run(1);
    CHECK(number_of(BN_EV_DISMISS) == 1); CHECK(got(BN_EV_DISMISS, 3)); CHECK(event(BN_EV_DISMISS, 3)->a == 0);
    /* A screen reader hears of nothing behind it. */
    NSArray *open = bn_stage.accessibilityChildren;
    CHECK(![open containsObject:bn_find(1)]); CHECK([open containsObject:bn_find(3)]);
    begin(); take_away(5); take_away(3); apply();
    CHECK([bn_stage.accessibilityChildren containsObject:bn_find(1)]);
    CHECK(probe(BN_EV_PRESS, 2, 0, "")); run(1);
}

static void scrolling(void) {
    make(2, 1, 0, BN_KIND_SCROLL, 0, 0, 200, 100); wants(2, BN_WANTS_SCROLL);
    content(2); u8(0); u8(1); u8(1); close_content();
    order(BN_OP_EXTENT); u64(2); f32(200); f32(2000);
    make(3, 2, 0, 0, 0, 500, 100, 30);
    make(4, 2, 3, 0, 0, 800, 100, 300);
    apply(); run(20);
    BNView *v = bn_find(2);
    /* As little as is needed. */
    begin(); order(BN_OP_REVEAL); u64(3); apply();
    CHECK(bn_scrolled(v).y == 430);
    begin(); order(BN_OP_REVEAL); u64(3); apply();
    CHECK(bn_scrolled(v).y == 430);
    /* What is larger than the page shows its nearer end, and stays when it covers the page. */
    begin(); order(BN_OP_REVEAL); u64(4); apply();
    CHECK(bn_scrolled(v).y == 800);
    begin(); order(BN_OP_SCROLL_TO); u64(2); f32(0); f32(900); u8(0); order(BN_OP_REVEAL); u64(4); apply();
    CHECK(bn_scrolled(v).y == 900);
    /* Never past the ends. */
    begin(); order(BN_OP_SCROLL_TO); u64(2); f32(50); f32(1e9); u8(0); apply();
    CHECK(bn_scrolled(v).y == 1900); CHECK(bn_scrolled(v).x == 0);
    begin(); order(BN_OP_EXTENT); u64(2); f32(200); f32(50); apply(); run(5);
    CHECK(bn_scrolled(v).y == 0);
}

/* Only what can be seen of something huge is drawn. */
static void huge_texts(void) {
    enum { MANY = 5000 };
    char *s = malloc(MANY * 6 + 1);
    for (int i = 0; i < MANY; i++) snprintf(s + i * 6, 7, "%05d\n", i);
    make(2, 1, 0, BN_KIND_SCROLL, 0, 0, 200, 100);
    content(2); u8(0); u8(1); u8(1); close_content();
    make(3, 2, 0, BN_KIND_TEXT, 0, 0, 200, 100);
    text(3, s, NO);
    free(s);
    apply();
    BNView *v = bn_find(3);
    double h = v->text->h;
    CHECK(h > MANY * 10);
    begin(); frame(3, 0, 0, 200, h); order(BN_OP_EXTENT); u64(2); f32(200); f32(h); apply(); run(20);
    CHECK(v->partly); CHECK(v->ink.frame.size.height < 6000); CHECK(NSMinY(v->ink.frame) <= 0);
    double places[] = {h / 2, h / 2 + 30, h - 100, 0};
    for (int i = 0; i < 4; i++) {
        begin(); order(BN_OP_SCROLL_TO); u64(2); f32(0); f32(places[i]); u8(0); apply(); run(20);
        CHECK(NSMinY(v->ink.frame) <= places[i]); CHECK(NSMaxY(v->ink.frame) >= places[i] + 100);
        CHECK(v->ink.frame.size.height < 6000);
    }
}

/* The color in the window, 0xrrggbb. */
uint32_t pixel(double x, double y) {
#ifdef GNUSTEP
    [bn_stage lockFocus];
    NSBitmapImageRep *r = [[NSBitmapImageRep alloc] initWithFocusedViewRect:NSMakeRect(floor(x), floor(y), 1, 1)];
    [bn_stage unlockFocus];
    NSColor *c = [r colorAtX:0 y:0];
#else
    /* AppKit draws the layers once more, without what only the window server does, as blurring. */
    NSRect part = NSMakeRect(floor(x), floor(y), 1, 1);
    NSBitmapImageRep *r = [bn_stage bitmapImageRepForCachingDisplayInRect:part];
    [bn_stage cacheDisplayInRect:part toBitmapImageRep:r];
    NSColor *c = [r colorAtX:r.pixelsWide / 2 y:r.pixelsHigh / 2];
#endif
    c = [c colorUsingColorSpace:NSColorSpace.sRGBColorSpace];
    return (uint32_t)lround(c.redComponent * 255) << 16 | (uint32_t)lround(c.greenComponent * 255) << 8 | (uint32_t)lround(c.blueComponent * 255);
}

BOOL near(uint32_t a, uint32_t b, int most) {
    for (int s = 0; s < 24; s += 8) if (abs((int)(a >> s & 0xff) - (int)(b >> s & 0xff)) > most) return NO;
    return YES;
}

static void pictures(void) {
    make(2, 1, 0, 0, 10, 10, 50, 50); look(2, COLOR); u32(0xff0000ff);
    make(3, 1, 2, 0, 70, 10, 50, 50); look(3, COLOR | OPACITY); u32(0x000000ff); f32(0.4);
    make(4, 1, 3, 0, 130, 10, 50, 50); look(4, COLOR | CLIP); u32(0xddddddff);
    make(5, 4, 0, 0, 25, 25, 50, 50); look(5, COLOR); u32(0x00ff00ff);
    make(6, 1, 4, BN_KIND_CANVAS, 10, 70, 100, 50); look(6, COLOR); u32(0xeeeeeeff);
    content(6);
    u32(11);
    u8(14); u8(0); u32(0x0000ffff);             /* fill with blue */
    u8(11); f32(0); f32(0); f32(20); f32(20);   /* a rectangle */
    u8(1);                                      /* save */
    u8(21); f32(0.5);                           /* half of the opacity */
    u8(11); f32(30); f32(0); f32(20); f32(20);
    u8(20); f32(0); u16(2); f32(4); f32(4);     /* dashes, which leave gaps */
    u8(16); f32(10);
    u8(12); f32(60); f32(5); f32(30); f32(0);   /* the outline of a flat rectangle: a line there and back */
    u8(2);                                      /* restore */
    u8(13); f32(5); f32(5); f32(5); f32(5);     /* clear */
    u8(11); f32(80); f32(30); f32(20); f32(20);
    close_content();
    apply(); run(100);
    CHECK(pixel(200, 200) == 0xffffff);
    CHECK(pixel(30, 30) == 0xff0000);
    CHECK(pixel(90, 30) == 0x999999);
    CHECK(pixel(140, 20) == 0xdddddd); CHECK(pixel(170, 50) == 0x00ff00); CHECK(pixel(190, 50) == 0xffffff);
    CHECK(pixel(11, 71) == 0x0000ff);
    CHECK(pixel(50, 80) == 0x7777f7 || pixel(50, 80) == 0x7676f6 || pixel(50, 80) == 0x7777f6);
    CHECK(pixel(17, 77) == 0xeeeeee);           /* through the hole */
    CHECK(pixel(100, 110) == 0x0000ff);         /* what comes last was read right */
}

static const Check own_checks[] = {
    {"moves keep the focus", moves_keep_the_focus}, {"transforms and clips", transforms_and_clips}, {"transitions", transitions},
    {"assistive tools", assistive_tools}, {"key names", key_names}, {"measuring", measuring}, {"selection", selection}, {"presses", presses}, {"drops", drops},
    {"fields", fields}, {"controls", controls}, {"overlays", overlays}, {"keys that press", keys_that_press}, {"links", links}, {"carets", carets},
    {"tabs", tabs}, {"modal overlays", modal}, {"scrolling", scrolling}, {"huge texts", huge_texts},
    {"pictures", pictures},
    {NULL, NULL}};

static void run_checks(const Check *all, const char *only) {
    for (; all->name; all++) {
        if (only && strcmp(only, all->name) != 0) continue;
        @autoreleasepool {
            int before = failed;
            double from = bn_now();
            begin(); make(1, 0, 0, 0, 0, 0, 400, 300); look(1, COLOR); u32(0xffffffff);
            all->run();
            begin(); take_away(1); apply(); run(1);
            CHECK(dump().length == 0);
            printf("%s %s (%.0f ms)\n", failed == before ? "ok   " : "FAIL ", all->name, bn_now() - from);
            fflush(stdout);
        }
    }
}

/* With the name of a check, only that one. */
int main(int argc, char **argv) {
    const char *only = argc > 1 ? argv[1] : NULL;
    /* What the app wants to have opened is only noted here. */
    method_setImplementation(class_getInstanceMethod([NSWorkspace class], @selector(openURL:)), imp_implementationWithBlock(^BOOL(id me, NSURL *u) { (void)me; opened = u; return YES; }));
    if (!bn_open((const uint8_t *)"Checks", 6, 400, 300)) { printf("no screen\n"); return 1; }
    run(300);
    const Seen *env = event(BN_EV_ENV, 0);
    CHECK(env->a == 400); CHECK(env->b == 300);
    run_checks(own_checks, only);
    run_checks(app_checks, only);
    run_checks(input_checks, only);
    run_checks(look_checks, only);
    run_checks(canvas_checks, only);
    run_checks(rough_checks, only);
    bn_close();
    printf("%d checks, %d failed\n", passed + failed, failed);
    return failed != 0;
}
