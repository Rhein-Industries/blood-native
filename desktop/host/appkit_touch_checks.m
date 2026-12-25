/* Checks of the AppKit host: the buttons of the mouse, who hears of the pointer, what can be pointed at, and
 * scrolling, pinching and zooming with made-up numbers, as only a trackpad makes such events. */
#import "appkit_checks.h"
#include <math.h>
#include <stdio.h>

static void touch(uint64_t id, double slop, int for_good, int finds) { order(BN_OP_TOUCH); u64(id); for (int i = 0; i < 4; i++) f32(slop); u8(0); u8(for_good); f32(0); u8(finds); }
static uint32_t phase_of(const Seen *s) { return s->code & 0xff; }
static uint32_t button_in(const Seen *s) { return s->code >> 8 & 0xff; }
static uint32_t held_in(const Seen *s) { return s->code >> 24; }

/* The nth event of a kind, from 0. */
static const Seen *nth(int kind, int n) {
    static const Seen none = {.kind = -1, .a = NAN};
    for (int i = 0; i < count; i++) if (seen[i].kind == kind && n-- == 0) return &seen[i];
    return &none;
}

static NSEvent *other(NSEventType t, double x, double y, int button) {
    NSEvent *e = mouse_event(t, x, y, 1);
#ifdef GNUSTEP
    /* It has no way to say which one. */
    (void)button;
    return e;
#else
    CGEventRef c = CGEventCreateCopy(e.CGEvent);
    CGEventSetIntegerValueField(c, kCGMouseEventButtonNumber, button);
    e = [NSEvent eventWithCGEvent:c];
    CFRelease(c);
    return e;
#endif
}

static void buttons(void) {
    make(2, 1, 0, 0, 10, 10, 100, 50); wants(2, BN_WANTS_POINTER); touch(2, 0, 0, 0);
    make(3, 2, 0, 0, 0, 0, 50, 50); wants(3, BN_WANTS_PRESS | BN_WANTS_ACTIVE);
    make(4, 1, 2, 0, 200, 10, 50, 50); wants(4, BN_WANTS_CONTEXT);
    apply(); run(10);
    /* The middle one presses nothing. */
    [NSApp sendEvent:other(NSEventTypeOtherMouseDown, 20, 20, 2)]; [NSApp sendEvent:other(NSEventTypeOtherMouseDragged, 25, 20, 2)]; [NSApp sendEvent:other(NSEventTypeOtherMouseUp, 25, 20, 2)]; run(1);
    CHECK(count == 3); CHECK(nth(BN_EV_POINTER, 0)->id == 2); CHECK(phase_of(nth(BN_EV_POINTER, 0)) == BN_POINTER_DOWN); CHECK(phase_of(nth(BN_EV_POINTER, 1)) == BN_POINTER_MOVE); CHECK(phase_of(nth(BN_EV_POINTER, 2)) == BN_POINTER_UP);
    CHECK(button_in(nth(BN_EV_POINTER, 0)) == 1); CHECK(held_in(nth(BN_EV_POINTER, 0)) == 2); CHECK(held_in(nth(BN_EV_POINTER, 2)) == 0);
    /* The place in the node and in the window. */
    CHECK(nth(BN_EV_POINTER, 0)->a == 10); CHECK(!strcmp(nth(BN_EV_POINTER, 0)->text, "20\x1f" "20"));
    /* The right one asks for a menu as well. */
    mouse(NSEventTypeRightMouseDown, 220, 20, 1); mouse(NSEventTypeRightMouseUp, 220, 20, 1); run(1);
    CHECK(got(BN_EV_CONTEXT, 4)); CHECK(number_of(BN_EV_POINTER) == 0);
    begin(); wants(4, BN_WANTS_CONTEXT | BN_WANTS_POINTER); apply();
    mouse(NSEventTypeRightMouseDown, 220, 20, 1); mouse(NSEventTypeRightMouseUp, 220, 20, 1); run(1);
    CHECK(got(BN_EV_CONTEXT, 4)); CHECK(number_of(BN_EV_POINTER) == 2); CHECK(button_in(nth(BN_EV_POINTER, 0)) == 2); CHECK(held_in(nth(BN_EV_POINTER, 0)) == 4);
    /* A second button while the first is down goes to the same view, wherever it is. */
    mouse(NSEventTypeLeftMouseDown, 20, 20, 1); mouse(NSEventTypeRightMouseDown, 220, 20, 1); mouse(NSEventTypeRightMouseUp, 220, 20, 1); mouse(NSEventTypeLeftMouseUp, 20, 20, 1); run(1);
    CHECK(number_of(BN_EV_POINTER) == 4); for (int i = 0; i < 4; i++) CHECK(nth(BN_EV_POINTER, i)->id == 2);
    CHECK(held_in(nth(BN_EV_POINTER, 1)) == 5); CHECK(held_in(nth(BN_EV_POINTER, 2)) == 1);
    /* One whose release went elsewhere is taken back. */
    mouse(NSEventTypeRightMouseDown, 20, 20, 1); mouse(NSEventTypeRightMouseDown, 20, 20, 1); mouse(NSEventTypeRightMouseUp, 20, 20, 1); run(1);
    CHECK(number_of(BN_EV_POINTER) == 4); CHECK(phase_of(nth(BN_EV_POINTER, 1)) == BN_POINTER_CANCEL); CHECK(button_in(nth(BN_EV_POINTER, 1)) == 2);
    /* Who only follows the second button hears nothing of the first. */
    begin(); make(5, 1, 4, 0, 300, 10, 50, 50); wants(5, BN_WANTS_PRESS); apply(); run(1);
    mouse(NSEventTypeLeftMouseDown, 310, 20, 1); mouse(NSEventTypeRightMouseDown, 220, 20, 1); mouse(NSEventTypeLeftMouseDragged, 225, 20, 1); mouse(NSEventTypeLeftMouseUp, 225, 20, 1); mouse(NSEventTypeRightMouseUp, 225, 20, 1); run(1);
    CHECK(number_of(BN_EV_POINTER) == 2); for (int i = 0; i < 2; i++) CHECK(button_in(nth(BN_EV_POINTER, i)) == 2);
#ifndef GNUSTEP
    [NSApp sendEvent:other(NSEventTypeOtherMouseDown, 300, 250, 3)]; [NSApp sendEvent:other(NSEventTypeOtherMouseUp, 300, 250, 3)]; run(1);
    CHECK(number_of(BN_EV_POINTER) == 2); CHECK(nth(BN_EV_POINTER, 0)->id == 1); CHECK(button_in(nth(BN_EV_POINTER, 0)) == 3);
#endif
}

/* A node that shares the pointer hears of it beside what is pressed, until the core gives it away. */
static void shared_pointer(void) {
    make(2, 1, 0, 0, 0, 0, 200, 100); wants(2, BN_WANTS_POINTER); touch(2, 0, 0, 0);
    make(3, 2, 0, 0, 10, 10, 50, 30); wants(3, BN_WANTS_PRESS | BN_WANTS_ACTIVE);
    make(4, 2, 3, BN_KIND_TEXT, 10, 50, 150, 20); text(4, "to select", YES);
    make(5, 1, 2, 0, 0, 150, 200, 100); wants(5, BN_WANTS_POINTER); touch(5, 0, 1, 0);
    make(6, 5, 0, 0, 10, 10, 50, 30); wants(6, BN_WANTS_PRESS);
    apply(); run(10);
    click(20, 20, 1); run(1);
    CHECK(got(BN_EV_PRESS, 3)); CHECK(number_of(BN_EV_POINTER) == 2); CHECK(number_of(BN_EV_ACTIVE) == 2);
    const Seen *p = event(BN_EV_PRESS, 3);
    CHECK(p->b == 10); CHECK(p->c == 10); CHECK(p->d == 1); CHECK(!strcmp(p->text, "20\x1f" "20"));
    /* It turned out to be a drag: no press comes of it, and the pointer is followed on. */
    mouse(NSEventTypeLeftMouseDown, 20, 20, 1); mouse(NSEventTypeLeftMouseDragged, 40, 20, 1); run(1);
    begin(); order(BN_OP_FINGER); u32(0); u64(2); apply(); run(1);
    CHECK(event(BN_EV_ACTIVE, 3)->a == 0); CHECK(count == 1);
    mouse(NSEventTypeLeftMouseDragged, 45, 20, 1); mouse(NSEventTypeLeftMouseUp, 45, 20, 1); run(1);
    CHECK(number_of(BN_EV_POINTER) == 2); CHECK(number_of(BN_EV_PRESS) == 0);
    /* Nor is anything selected with it. */
    mouse(NSEventTypeLeftMouseDown, 15, 60, 1); mouse(NSEventTypeLeftMouseDragged, 100, 60, 1);
    CHECK(bn_find(4)->selected.length > 0);
    begin(); order(BN_OP_FINGER); u32(0); u64(2); apply();
    CHECK(bn_find(4)->selected.length == 0);
    mouse(NSEventTypeLeftMouseDragged, 150, 60, 1); mouse(NSEventTypeLeftMouseUp, 150, 60, 1); run(1);
    CHECK(bn_find(4)->selected.length == 0);
    /* One that has it for itself leaves a button in it alone. */
    click(20, 170, 1); run(1);
    CHECK(got(BN_EV_PRESS, 6)); CHECK(number_of(BN_EV_POINTER) == 0);
    click(150, 170, 1); run(1);
    CHECK(number_of(BN_EV_POINTER) == 2);
    /* Of the pointer that only goes by the innermost hears. */
    [bn_stage mouseMoved:mouse_event(NSEventTypeMouseMoved, 20, 20, 0)]; run(1);
    CHECK(number_of(BN_EV_POINTER) == 1); CHECK(phase_of(nth(BN_EV_POINTER, 0)) == BN_POINTER_HOVER);
}

static void press_areas(void) {
    make(2, 1, 0, 0, 100, 100, 20, 20); wants(2, BN_WANTS_PRESS); touch(2, 15, 1, 0);
    make(3, 1, 2, 0, 130, 100, 20, 20); wants(3, BN_WANTS_PRESS);
    make(4, 1, 3, 0, 0, 0, 80, 80); wants(4, BN_WANTS_PRESS); touch(4, 0, 0, BN_FINDS_INSIDE);
    make(5, 4, 0, 0, 10, 10, 20, 20);
    make(6, 1, 4, 0, 200, 0, 80, 80); touch(6, 0, 0, BN_FINDS_ITSELF);
    make(7, 6, 0, 0, 10, 10, 20, 20);
    make(8, 1, 6, 0, 300, 0, 80, 80); look(8, INERT);
    make(9, 8, 0, 0, 10, 10, 20, 20); touch(9, 0, 0, BN_FINDS_ALL);
    make(10, 1, 8, 0, 200, 200, 50, 50); look(10, CLIP);
    make(11, 10, 0, 0, 30, 30, 10, 10); touch(11, 30, 0, 0);
    apply(); run(10);
    /* Beyond its edge, unless something in front is there. */
    CHECK(under(90, 110) == 2); CHECK(under(84, 110) == 1); CHECK(under(125, 110) == 2); CHECK(under(132, 110) == 3); CHECK(under(110, 130) == 2);
    click(90, 90, 1); run(1);
    CHECK(got(BN_EV_PRESS, 2)); CHECK(event(BN_EV_PRESS, 2)->b == -10);
    CHECK(under(15, 15) == 5); CHECK(under(50, 50) == 1);
    CHECK(under(215, 15) == 6); CHECK(under(270, 70) == 6);
    CHECK(under(315, 15) == 9); CHECK(under(350, 50) == 1);
    /* What clips it clips that. */
    CHECK(under(205, 205) == 11); CHECK(under(255, 235) == 1);
    begin(); touch(2, 0, 0, 0); apply();
    CHECK(under(90, 110) == 1);
}

/* A press on nothing ends the editing of a field, and one on a button does not. */
static void leaving_a_field(void) {
    make(2, 1, 0, BN_KIND_INPUT, 0, 0, 100, 24); field(2, "abc", PLAIN, 0); wants(2, BN_WANTS_FOCUS);
    make(3, 1, 2, 0, 0, 50, 50, 20); wants(3, BN_WANTS_PRESS);
    focus_on(2); apply(); run(10);
    click(10, 60, 1); run(1);
    CHECK(shows(@"[focus]"));
    click(200, 200, 1); run(1);
    CHECK(!shows(@"[focus]")); CHECK(event(BN_EV_FOCUS, 2)->a == 0);
    /* Beside an overlay the field on the page stays as it is. */
    begin(); focus_on(2); make_overlay(4, 1, 1, 200, 200, 50, 50); wants(4, BN_PASSIVE); apply(); run(1);
    click(210, 210, 1); run(1);
    CHECK(shows(@"[focus]"));
    begin(); take_away(4); apply();
}

/* ---- scrolling ---- */

static void roll_by(double dy, NSEventPhase phase, NSEventPhase momentum) { bn_wheel((BnTurn){.at = spot(50, 50), .dy = dy, .precise = YES, .phase = phase, .momentum = momentum}); }
static void notch(double dy) { bn_wheel((BnTurn){.at = spot(50, 50), .dy = dy}); }

static void area(uint64_t id, BnScroll how, uint32_t w) {
    make(id, 1, 0, BN_KIND_SCROLL, 0, 0, 200, 100); wants(id, w); scrolls(id, 0, 1, how);
    order(BN_OP_EXTENT); u64(id); f32(200); f32(2000);
}

static void scroll_states(void) {
    area(2, (BnScroll){0}, BN_WANTS_SCROLL | BN_WANTS_SCROLL_STATE);
    apply(); run(10);
    BNView *v = bn_find(2);
    roll_by(0, NSEventPhaseMayBegin, 0); run(1);
    CHECK(count == 0);
    roll_by(-10, NSEventPhaseBegan, 0); run(1);
    CHECK(event(BN_EV_SCROLLING, 2)->code == BN_SCROLL_DRAG); CHECK(event(BN_EV_SCROLL, 2)->b == 10);
    for (int i = 0; i < 4; i++) { roll_by(-10, NSEventPhaseChanged, 0); run(8); }
    CHECK(number_of(BN_EV_SCROLLING) == 0); CHECK(bn_scrolled(v).y == 50);
    /* The fingers are up, and the momentum follows after a moment. */
    roll_by(0, NSEventPhaseEnded, 0); run(1);
    CHECK(count == 0);
    roll_by(-20, 0, NSEventPhaseBegan); run(1);
    CHECK(event(BN_EV_SCROLLING, 2)->code == BN_SCROLL_GLIDE); CHECK(event(BN_EV_SCROLLING, 2)->d > 0);
    roll_by(-5, 0, NSEventPhaseChanged); run(100);
    CHECK(number_of(BN_EV_SCROLLING) == 0);
    roll_by(0, 0, NSEventPhaseEnded); run(1);
    CHECK(number_of(BN_EV_SCROLLING) == 1); CHECK(event(BN_EV_SCROLLING, 2)->code == BN_SCROLL_REST); CHECK(event(BN_EV_SCROLLING, 2)->d == 0);
    /* Without any it is at rest soon. */
    roll_by(-10, NSEventPhaseBegan, 0); roll_by(0, NSEventPhaseEnded, 0); run(150);
    CHECK(number_of(BN_EV_SCROLLING) == 2); CHECK(nth(BN_EV_SCROLLING, 1)->code == BN_SCROLL_REST);
    /* Where the app wants it, it glides to. */
    begin(); order(BN_OP_SCROLL_TO); u64(2); f32(0); f32(500); u8(1); apply(); run(600);
    CHECK(nth(BN_EV_SCROLLING, 0)->code == BN_SCROLL_GLIDE); CHECK(nth(BN_EV_SCROLLING, number_of(BN_EV_SCROLLING) - 1)->code == BN_SCROLL_REST); CHECK(bn_scrolled(v).y == 500);
    begin(); order(BN_OP_SCROLL_TO); u64(2); f32(0); f32(0); u8(0); apply(); run(1);
    CHECK(number_of(BN_EV_SCROLLING) == 0);
#ifdef GNUSTEP
    /* Pulled past its top, as AppKit's own scroll view does it. */
    roll_by(5, NSEventPhaseBegan, 0); run(1);
    NSClipView *clip = ((NSScrollView *)v->inner).contentView;
    method_setImplementation(class_getInstanceMethod([NSClipView class], @selector(constrainScrollPoint:)), imp_implementationWithBlock(^NSPoint(id me, NSPoint p) { (void)me; return p; }));
    [clip setBoundsOrigin:NSMakePoint(0, -30)]; run(1);
    CHECK(event(BN_EV_SCROLLING, 2)->code == BN_SCROLL_DRAG); CHECK(event(BN_EV_SCROLLING, 2)->b == -30); CHECK(!got(BN_EV_SCROLL, 2));
    roll_by(0, NSEventPhaseEnded, 0);
    [clip setBoundsOrigin:NSMakePoint(0, 0)]; run(100);
    CHECK(number_of(BN_EV_SCROLLING) >= 1); CHECK(nth(BN_EV_SCROLLING, number_of(BN_EV_SCROLLING) - 1)->code == BN_SCROLL_REST); CHECK(nth(BN_EV_SCROLLING, number_of(BN_EV_SCROLLING) - 1)->b == 0);
    /* Less than a pixel is nothing. */
    [clip setBoundsOrigin:NSMakePoint(0, -0.3)]; run(1);
    CHECK(number_of(BN_EV_SCROLLING) == 0);
    [clip setBoundsOrigin:NSMakePoint(0, 0)];
#endif
}

static void wheels(void) {
    area(2, (BnScroll){.wheel = 40}, BN_WANTS_SCROLL);
    apply(); run(10);
    BNView *v = bn_find(2);
    notch(-1); run(1);
    CHECK(event(BN_EV_SCROLL, 2)->b == 40);
    notch(-2);
    CHECK(bn_scrolled(v).y == 120);
    /* It glides there, and further notches take it on as one motion. */
    begin(); scrolls(2, 0, 1, (BnScroll){.wheel = 50, .smooth_wheel = 1}); apply(); run(1);
    notch(-1); run(60);
    double y = bn_scrolled(v).y;
    CHECK(y > 120); CHECK(y < 170);
    notch(-1); notch(-1); run(30);
    CHECK(bn_scrolled(v).y >= y); CHECK(bn_glides(v));
    run(500);
    CHECK(fabs(bn_scrolled(v).y - 270) < 0.01); CHECK(!bn_glides(v));
    notch(3); run(30); notch(-1); run(500); /* and back */
    CHECK(fabs(bn_scrolled(v).y - 170) < 0.01);
    /* One that only the app scrolls leaves the wheel to what is around it. */
    begin(); make(3, 2, 0, BN_KIND_SCROLL, 0, 0, 200, 1000); scrolls(3, 0, 1, (BnScroll){.by_user = 9}); order(BN_OP_EXTENT); u64(3); f32(200); f32(3000);
    scrolls(2, 0, 1, (BnScroll){.wheel = 50}); apply();
    notch(-1);
    CHECK(bn_scrolled(bn_find(3)).y == 0); CHECK(fabs(bn_scrolled(v).y - 220) < 0.01);
    begin(); order(BN_OP_SCROLL_TO); u64(3); f32(0); f32(70); u8(0); apply();
    CHECK(bn_scrolled(bn_find(3)).y == 70);
    /* What wants the wheel itself. */
    begin(); wants(3, BN_WANTS_WHEEL); apply(); run(220);
    bn_wheel((BnTurn){.at = spot(50, 50), .dx = 2, .dy = -3, .mods = NSEventModifierFlagShift}); run(1);
    CHECK(event(BN_EV_WHEEL, 3)->a == -2); CHECK(event(BN_EV_WHEEL, 3)->b == 3); CHECK(event(BN_EV_WHEEL, 3)->c == 0); CHECK(event(BN_EV_WHEEL, 3)->mods == BN_SHIFT);
    CHECK(strstr(event(BN_EV_WHEEL, 3)->text, "\x1f" "50\x1f" "50") != NULL);
}

/* Steps that follow each other are one movement, wherever the pointer is by then. */
static void one_movement(void) {
    area(2, (BnScroll){.wheel = 40}, 0);
    make(3, 2, 0, BN_KIND_SCROLL, 0, 0, 200, 80); scrolls(3, 0, 1, (BnScroll){.wheel = 40}); order(BN_OP_EXTENT); u64(3); f32(200); f32(150);
    apply(); run(10);
    BNView *out = bn_find(2), *in = bn_find(3);
    for (int i = 0; i < 4; i++) notch(-1);
    CHECK(bn_scrolled(in).y == 70); CHECK(bn_scrolled(out).y == 0); /* its end holds the rest back */
    run(230); notch(-1); run(1);
    CHECK(bn_scrolled(out).y == 40);
    /* The inner one is under the pointer again and has a way to go, but this goes on. */
    begin(); order(BN_OP_SCROLL_TO); u64(3); f32(0); f32(0); u8(0); apply();
    notch(-1);
    CHECK(bn_scrolled(out).y == 80); CHECK(bn_scrolled(in).y == 0);
    begin(); take_away(3); apply(); run(230);
    /* It goes in the middle of one. */
    begin(); make(4, 2, 0, BN_KIND_SCROLL, 0, 0, 200, 300); scrolls(4, 0, 1, (BnScroll){.wheel = 40}); order(BN_OP_EXTENT); u64(4); f32(200); f32(900); apply();
    notch(-1);
    CHECK(bn_scrolled(bn_find(4)).y == 40);
    begin(); take_away(4); apply();
    notch(-1);
    CHECK(bn_scrolled(out).y == 120);
    /* What only goes sideways goes with the wheel, too, where nothing around it goes up and down. */
    begin(); take_away(2); make(5, 1, 0, BN_KIND_SCROLL, 0, 0, 200, 100); scrolls(5, 1, 0, (BnScroll){.wheel = 40}); order(BN_OP_EXTENT); u64(5); f32(900); f32(100); apply(); run(1);
    notch(-1); notch(-1);
    CHECK(bn_scrolled(bn_find(5)).x == 80);
    bn_wheel((BnTurn){.at = spot(50, 50), .dx = -1}); run(1);
    CHECK(bn_scrolled(bn_find(5)).x == 120);
    begin(); take_away(5); area(6, (BnScroll){.wheel = 40}, 0);
    make(7, 6, 0, BN_KIND_SCROLL, 0, 0, 200, 80); scrolls(7, 1, 0, (BnScroll){.wheel = 40}); order(BN_OP_EXTENT); u64(7); f32(900); f32(80); apply(); run(230);
    notch(-1);
    CHECK(bn_scrolled(bn_find(6)).y == 40); CHECK(bn_scrolled(bn_find(7)).x == 0);
}

static void flings(void) {
    area(2, (BnScroll){.fling = 0.99f}, BN_WANTS_SCROLL_STATE);
    apply(); run(10);
    BNView *v = bn_find(2);
    roll_by(-10, NSEventPhaseBegan, 0);
    for (int i = 0; i < 6; i++) { run(8); roll_by(-10, NSEventPhaseChanged, 0); }
    roll_by(0, NSEventPhaseEnded, 0);
    double from = bn_scrolled(v).y;
    CHECK(from == 70);
    roll_by(-500, 0, NSEventPhaseBegan); roll_by(-500, 0, NSEventPhaseChanged);
    CHECK(bn_scrolled(v).y == from); /* the system's own momentum does not count */
    run(1500);
    double gone = bn_scrolled(v).y - from;
    CHECK(gone > 20); CHECK(gone < 400); CHECK(!bn_glides(v));
    CHECK(nth(BN_EV_SCROLLING, number_of(BN_EV_SCROLLING) - 1)->code == BN_SCROLL_REST);
    /* Fingers that come down stop it. */
    roll_by(0, 0, NSEventPhaseEnded);
    roll_by(-10, NSEventPhaseBegan, 0); for (int i = 0; i < 6; i++) { run(8); roll_by(-10, NSEventPhaseChanged, 0); }
    roll_by(0, NSEventPhaseEnded, 0); roll_by(-9, 0, NSEventPhaseBegan); run(30);
    CHECK(bn_glides(v));
    roll_by(0, NSEventPhaseBegan, 0);
    CHECK(!bn_glides(v));
    roll_by(0, NSEventPhaseEnded, 0); run(100);
}

static double top_of(uint64_t id) { return bn_on_stage(bn_find(id)).origin.y; }

static void sticky_frame(uint64_t id, double y, double h, int sides, double top, double bottom) {
    order(BN_OP_FRAME); u64(id); f32(0); f32(y); f32(200); f32(h); for (int i = 0; i < 4; i++) f32(0);
    u8(sides); f32(top); f32(0); f32(bottom); f32(0);
}

/* Headers of two sections, each held until its section is over. */
static void sticking(void) {
    area(2, (BnScroll){0}, 0);
    make(3, 2, 0, 0, 0, 0, 200, 300); make(4, 2, 3, 0, 0, 300, 200, 700);
    make(5, 3, 0, 0, 0, 0, 200, 30); sticky_frame(5, 0, 30, 1, 0, 0);
    make(6, 4, 0, 0, 0, 0, 200, 30); sticky_frame(6, 0, 30, 1, 5, 0);
    make(7, 2, 4, 0, 0, 0, 200, 20); sticky_frame(7, 1500, 20, 4, 0, 10);
    apply(); run(10);
    CHECK(top_of(5) == 0); CHECK(top_of(6) == 300); CHECK(top_of(7) == 70);
#define TO(y) begin(); order(BN_OP_SCROLL_TO); u64(2); f32(0); f32(y); u8(0); apply()
    TO(100);
    CHECK(top_of(5) == 0); CHECK(top_of(6) == 200); CHECK(under(50, 10) == 5);
    TO(290);
    CHECK(top_of(5) == -20); CHECK(top_of(6) == 10);
    TO(400);
    CHECK(top_of(5) == -130); CHECK(top_of(6) == 5); CHECK(top_of(7) == 70);
    TO(1450);
    CHECK(top_of(7) == 50);
    /* With the fingers, in the same step. */
    TO(100);
    roll_by(-20, NSEventPhaseBegan, 0);
    CHECK(top_of(5) == 0);
    roll_by(0, NSEventPhaseEnded, 0);
    begin(); frame(5, 0, 0, 200, 30); apply();
    CHECK(top_of(5) == -120);
}

/* ---- two fingers ---- */

static void pinching(void) {
    make(2, 1, 0, 0, 10, 10, 200, 100); wants(2, BN_WANTS_PINCH);
    make(3, 2, 0, 0, 0, 0, 50, 50);
    apply(); run(10);
    NSPoint at = spot(30, 40);
    bn_pinch(at, 0, 0, NSEventPhaseBegan, NO); run(1);
    CHECK(count == 1); CHECK(event(BN_EV_PINCH, 2)->code == BN_PINCH_START); CHECK(event(BN_EV_PINCH, 2)->a == 1); CHECK(event(BN_EV_PINCH, 2)->c == 20); CHECK(event(BN_EV_PINCH, 2)->d == 30); CHECK(!strcmp(event(BN_EV_PINCH, 2)->text, "30\x1f" "40"));
    bn_pinch(at, 0.5, 0, NSEventPhaseChanged, NO); run(1);
    CHECK(event(BN_EV_PINCH, 2)->code == BN_PINCH_MOVE); CHECK(event(BN_EV_PINCH, 2)->a == 1.5);
    /* Turning begins while that goes on, and is part of it. */
    bn_pinch(at, 0, 0, NSEventPhaseBegan, YES); bn_pinch(at, 0, 30, NSEventPhaseChanged, YES); bn_pinch(at, -0.5, 0, NSEventPhaseChanged, NO); run(1);
    CHECK(count == 2); CHECK(nth(BN_EV_PINCH, 0)->b == 30); CHECK(nth(BN_EV_PINCH, 1)->a == 0.75); CHECK(nth(BN_EV_PINCH, 1)->b == 30);
    bn_pinch(at, 0, 0, NSEventPhaseEnded, NO); run(1);
    CHECK(count == 0);
    bn_pinch(at, 0, 0, NSEventPhaseEnded, YES); run(1);
    CHECK(count == 1); CHECK(event(BN_EV_PINCH, 2)->code == BN_PINCH_END); CHECK(event(BN_EV_PINCH, 2)->a == 0.75);
    bn_pinch(at, 0, 0, NSEventPhaseBegan, NO); bn_pinch(at, 0, 0, NSEventPhaseCancelled, NO); run(1);
    CHECK(count == 2); CHECK(nth(BN_EV_PINCH, 1)->code == BN_PINCH_CANCEL);
    /* The wheel with Control is for it, too, and elsewhere nobody hears of any of this. */
    bn_wheel((BnTurn){.at = at, .dy = 1, .mods = NSEventModifierFlagControl}); run(1);
    CHECK(event(BN_EV_WHEEL, 2)->b == -1); CHECK(event(BN_EV_WHEEL, 2)->mods == BN_CTRL);
    bn_pinch(spot(300, 200), 0.2, 0, NSEventPhaseBegan, NO); bn_pinch(spot(300, 200), 0, 0, NSEventPhaseEnded, NO); run(1);
    CHECK(count == 0);
    /* It goes while it is pinched. */
    bn_pinch(at, 0, 0, NSEventPhaseBegan, NO);
    begin(); take_away(2); apply();
    bn_pinch(at, 0.5, 0, NSEventPhaseChanged, NO); bn_pinch(at, 0, 0, NSEventPhaseEnded, NO); run(1);
    CHECK(count == 0);
}

static void zooming(void) {
    make(2, 1, 0, BN_KIND_SCROLL, 0, 0, 200, 100); wants(2, BN_WANTS_SCROLL); scrolls(2, 1, 1, (BnScroll){.zoom_min = 0.5f, .zoom_max = 4});
    order(BN_OP_EXTENT); u64(2); f32(200); f32(200);
    make(3, 2, 0, 0, 50, 40, 20, 20); wants(3, BN_WANTS_PRESS); look(3, COLOR); u32(0xff0000ff);
    make(4, 2, 3, BN_KIND_TEXT, 100, 40, 80, 20); text(4, "word", NO);
    make(5, 2, 4, BN_KIND_INPUT, 100, 70, 80, 20); field(5, "in it", PLAIN, 0);
    apply(); run(30);
    BNView *v = bn_find(2);
    CHECK(pixel(60, 50) == 0xff0000);
    /* What is between the fingers stays there. */
    bn_pinch(spot(60, 50), 0, 0, NSEventPhaseBegan, NO); bn_pinch(spot(60, 50), 1, 0, NSEventPhaseChanged, NO); run(1);
    CHECK(event(BN_EV_ZOOMED, 2)->a == 2); CHECK(event(BN_EV_SCROLL, 2)->a == 60); CHECK(event(BN_EV_SCROLL, 2)->b == 50); CHECK(event(BN_EV_ZOOMED, 2) < event(BN_EV_SCROLL, 2));
    bn_pinch(spot(60, 50), 0, 0, NSEventPhaseEnded, NO); run(30);
    NSRect r = bn_on_stage(bn_find(3));
    CHECK(NSEqualRects(r, NSMakeRect(40, 30, 40, 40))); CHECK(under(45, 35) == 3); CHECK(under(85, 35) == 2);
    CHECK(pixel(42, 32) == 0xff0000); CHECK(pixel(78, 68) == 0xff0000); CHECK(pixel(84, 50) == 0xffffff);
    CHECK(fabs(bn_find(4)->ink.contentsScale - 2 * bn_scale()) < 0.01);
    click(75, 65, 1); run(1);
    CHECK(got(BN_EV_PRESS, 3)); CHECK(event(BN_EV_PRESS, 3)->b == 17.5);
    /* Its end is as far away as it shows. */
    begin(); order(BN_OP_SCROLL_TO); u64(2); f32(1e6); f32(1e6); u8(0); apply();
    CHECK(bn_scrolled(v).x == 200); CHECK(bn_scrolled(v).y == 300);
    begin(); order(BN_OP_REVEAL); u64(3); apply();
    CHECK(bn_scrolled(v).x == 100); CHECK(bn_scrolled(v).y == 80);
    /* A field in it hears the mouse where it shows. */
    begin(); order(BN_OP_REVEAL); u64(5); apply();
    r = bn_on_stage(bn_find(5));
    click(NSMinX(r) + 4, NSMidY(r), 1);
    CHECK(shows(@"in it|0 [focus]"));
    [bn_window makeFirstResponder:nil];
    /* The app and the wheel with Control do the same, between what is allowed. */
    begin(); order(BN_OP_ZOOM_TO); u64(2); f32(9); f32(0); f32(10); u8(0); apply(); run(1);
    CHECK(event(BN_EV_ZOOMED, 2)->a == 4); CHECK(bn_scrolled(v).y == 10);
    begin(); order(BN_OP_ZOOM_TO); u64(2); f32(1); f32(0); f32(0); u8(1); apply(); run(600);
    CHECK(v->zoom == 1); CHECK(NSEqualPoints(bn_scrolled(v), NSMakePoint(0, 0))); CHECK(NSEqualRects(bn_on_stage(bn_find(3)), NSMakeRect(50, 40, 20, 20)));
    bn_wheel((BnTurn){.at = spot(10, 10), .dy = 1, .mods = NSEventModifierFlagControl}); run(1);
    CHECK(fabs(event(BN_EV_ZOOMED, 2)->a - 1.1) < 1e-9);
    bn_wheel((BnTurn){.at = spot(10, 10), .dy = -480, .precise = YES, .mods = NSEventModifierFlagControl}); run(30);
    CHECK(v->zoom == 0.5); CHECK(NSEqualRects(bn_on_stage(bn_find(3)), NSMakeRect(25, 20, 10, 10))); CHECK(pixel(30, 25) == 0xff0000); CHECK(pixel(37, 25) == 0xffffff);
    bn_smart_zoom(spot(30, 25)); run(600);
    CHECK(v->zoom == 2);
    bn_smart_zoom(spot(30, 25)); run(600);
    CHECK(v->zoom == 1);
    /* No zoom any more. */
    begin(); order(BN_OP_ZOOM_TO); u64(2); f32(3); f32(0); f32(0); u8(0); scrolls(2, 1, 1, (BnScroll){0}); apply();
    CHECK(v->zoom == 1);
}

const Check touch_checks[] = {
    {"buttons", buttons}, {"shared pointer", shared_pointer}, {"press areas", press_areas}, {"leaving a field", leaving_a_field},
    {"scroll states", scroll_states}, {"wheels", wheels}, {"one movement", one_movement}, {"flings", flings}, {"sticking", sticking}, {"pinching", pinching}, {"zooming", zooming},
    {NULL, NULL}};
