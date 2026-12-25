// Ported from nsh crates/nsh-platform-macos/src/{input,scroll}.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
/* The wheel and what two fingers do on a trackpad: scrolling with its momentum, pinching and turning, and what a pen
 * says besides its place. The functions take numbers and not AppKit's events, which nothing but a trackpad makes. */
#import "appkit_host.h"
#include <math.h>

/* ---- the wheel, and two fingers that scroll ---- */

/* One movement of the fingers belongs to the view that it began on, to the last turn of its momentum. */
static __weak BNView *wheeled;
static BOOL slides; /* its momentum was taken over by the view itself */

/* Between the fingers and the momentum there is a moment in which nobody knows whether there will be any. */
@interface BNRest : NSObject
@end
@implementation BNRest
+ (void)now:(BNView *)v { if (v->moved_by == BN_SCROLL_DRAG) bn_moved_by(v, BN_SCROLL_REST); }
+ (void)soon:(BNView *)v { [self performSelector:@selector(now:) withObject:v afterDelay:0.1 inModes:@[NSRunLoopCommonModes]]; }
+ (void)never:(BNView *)v { [NSObject cancelPreviousPerformRequestsWithTarget:self selector:@selector(now:) object:v]; }
@end

static BOOL begins(NSEventPhase p) { return (p & (NSEventPhaseBegan | NSEventPhaseMayBegin)) != 0; }
static BOOL is_over(NSEventPhase p) { return (p & (NSEventPhaseEnded | NSEventPhaseCancelled)) != 0; }

static BOOL zooms(BNView *v) { return v->holder && v->scroll.by_user && v->scroll.zoom_max > v->scroll.zoom_min; }

/* Steps of a wheel that come so soon after each other, in ms, are one movement: a view that slides under the pointer does not
 * take it over, and one that has come to its end does not hand the rest on. */
enum { ONE_MOVEMENT = 200 };
static __weak BNView *stepped;
static BOOL stepped_across;
static double stepped_at;

/* Whether it can be pulled in the way of a movement although nothing has a way to go. */
static BOOL bounces(BNView *v, double dx, double dy) {
    if (!v->holder || !v->scroll.by_user || v->scroll.bounce == 2 || !(fabs(dx) > fabs(dy) ? v->scroll_x : v->scroll_y)) return NO;
    NSSize all = v->holder.frame.size, page = ((NSScrollView *)v->inner).contentView.bounds.size;
    return v->scroll.bounce == 1 || (fabs(dx) > fabs(dy) ? all.width > page.width : all.height > page.height);
}

/* What the wheel turns: what wants it, or the nearest that can scroll so far, or bounce. */
static BNView *turned(BNView *from, double dx, double dy) {
    BNView *near = nil, *any = nil;
    for (BNView *v = from; v; v = bn_parent(v)) {
        if (v->wants & BN_WANTS_WHEEL || bn_scrolls(v, dx, dy)) return v;
        if (!near && bounces(v, dx, dy)) near = v;
        if (!any && v->holder && v->scroll.by_user) any = v;
    }
    return near ?: any;
}

static void say_wheel(BNView *v, BnTurn t) {
    if (t.dx == 0 && t.dy == 0) return;
    NSPoint p = bn_local(v, t.at);
    NSString *text = [NSString stringWithFormat:@"%.10g\x1f%.10g\x1f%@", p.x, p.y, bn_place(t.at)];
    bn_say(v, (BnEvent){.kind = BN_EV_WHEEL, .a = 0 - t.dx, .b = 0 - t.dy, .c = t.precise, .mods = bn_mods(t.mods), .text = text});
}

/* One step of a wheel makes a tenth more or less of it, and so many points on a trackpad are a step. */
static const double A_STEP = 1.1, STEP_POINTS = 48;

/* Turning while Control is held. NO if nothing there zooms. */
static BOOL turn_zooms(BNView *from, BnTurn t) {
    if (!(t.mods & NSEventModifierFlagControl)) return NO;
    for (BNView *v = from; v; v = bn_parent(v)) {
        if (v->wants & BN_WANTS_PINCH) { say_wheel(v, t); return YES; }
        if (!zooms(v)) continue;
        double by = fabs(t.dx) > fabs(t.dy) ? t.dx : t.dy;
        if (by != 0) { bn_zoom_by(v, pow(A_STEP, t.precise ? by / STEP_POINTS : by), bn_local(v, t.at)); bn_zoomed(v); }
        return YES;
    }
    return NO;
}

void bn_wheel(BnTurn t) {
    static BOOL busy;
    if (busy) return; /* a scrolling view hands back what it cannot use */
    BOOL gesture = t.phase != NSEventPhaseNone || t.momentum != NSEventPhaseNone, fresh = begins(t.phase) || !gesture;
    BOOL across = fabs(t.dx) > fabs(t.dy);
    BNView *to = fresh ? nil : wheeled;
    if (gesture) stepped = nil;
    else if (t.dx == 0 && t.dy == 0) return;
    else if (!(t.mods & NSEventModifierFlagControl) && across == stepped_across && bn_now() - stepped_at < ONE_MOVEMENT) to = stepped;
    if (to && !bn_enabled(to)) to = nil;
    if (!to && (fresh || t.phase != NSEventPhaseNone)) {
        BNView *from = bn_usable(bn_hit(t.at));
        if (turn_zooms(from, t)) return;
        to = turned(from, 0 - t.dx, 0 - t.dy);
        stepped = !gesture && to && (to->wants & BN_WANTS_WHEEL || bn_scrolls(to, 0 - t.dx, 0 - t.dy)) ? to : nil;
        slides = NO;
        if (to != wheeled && wheeled) bn_moved_by(wheeled, BN_SCROLL_REST);
    }
    wheeled = gesture ? to : nil;
    if (stepped) { stepped_across = across; stepped_at = bn_now(); }
    if (!to) return;
    if (to->wants & BN_WANTS_WHEEL) { say_wheel(to, t); return; }
    /* What only goes sideways goes with a wheel that has one way to turn, if nothing around it goes up and down. */
    if (!gesture && !across && t.dx == 0 && to->scroll_x && !to->scroll_y) {
        if (t.precise) bn_scroll_by(to, 0 - t.dy, 0); else bn_wheel_by(to, 0 - t.dy, 0);
        return;
    }
    if (!gesture && !t.precise && (to->scroll.smooth_wheel || to->scroll.wheel > 0 || !t.event)) { bn_wheel_by(to, 0 - t.dx, 0 - t.dy); return; }
    if (t.momentum != NSEventPhaseNone && to->scroll.fling > 0) {
        /* The system would slow it down in its own way. */
        if (!slides) { slides = YES; [BNRest never:to]; bn_fling(to); bn_moved_by(to, BN_SCROLL_REST); }
        return;
    }
    if (slides && begins(t.phase)) slides = NO;
    bn_stand_still(to);
    if (begins(t.phase)) { [BNRest never:to]; if (t.phase & NSEventPhaseBegan) bn_moved_by(to, BN_SCROLL_DRAG); }
    else if (t.phase & NSEventPhaseChanged && to->moved_by == BN_SCROLL_REST) bn_moved_by(to, BN_SCROLL_DRAG);
    if (t.momentum & (NSEventPhaseBegan | NSEventPhaseChanged)) { [BNRest never:to]; if (to->moved_by != BN_SCROLL_GLIDE) bn_moved_by(to, BN_SCROLL_GLIDE); }
    if (t.event) {
        busy = YES;
        [to->inner scrollWheel:t.event];
        busy = NO;
    } else {
        bn_scroll_by(to, 0 - t.dx, 0 - t.dy);
    }
    if (is_over(t.phase)) {
        /* What is past its edge comes back now, whatever else follows. */
        NSPoint p = bn_scrolled(to), end = NSMakePoint(to->holder.frame.size.width - ((NSScrollView *)to->inner).contentView.bounds.size.width, to->holder.frame.size.height - ((NSScrollView *)to->inner).contentView.bounds.size.height);
        if (p.x < 0 || p.y < 0 || p.x > MAX(end.x, 0) || p.y > MAX(end.y, 0)) bn_moved_by(to, BN_SCROLL_REST); else [BNRest soon:to];
    }
    if (is_over(t.momentum)) bn_moved_by(to, BN_SCROLL_REST);
}

/* ---- pinching and turning ---- */

/* Both may go on at once, each with a beginning and an end of its own. */
static struct {
    __weak BNView *on;
    BOOL grows, turns;
    double scale, angle;
} pinch;

static void say_pinch(BNView *v, uint32_t phase, NSPoint at) {
    NSPoint p = bn_local(v, at);
    bn_say(v, (BnEvent){.kind = BN_EV_PINCH, .code = phase, .a = pinch.scale, .b = pinch.angle, .c = p.x, .d = p.y, .text = bn_place(at)});
}

void bn_pinch(NSPoint at, double grows, double turns, NSEventPhase phase, BOOL turning) {
    BOOL *mine = turning ? &pinch.turns : &pinch.grows;
    BNView *v = pinch.on;
    if (!v) pinch.grows = pinch.turns = NO;
    if (begins(phase) || (!v && phase & NSEventPhaseChanged)) {
        if (!v) for (BNView *o = bn_usable(bn_hit(at)); o && !v; o = bn_parent(o)) if (o->wants & BN_WANTS_PINCH || (!turning && zooms(o))) v = o;
        if (!v) return;
        BOOL first = !pinch.grows && !pinch.turns;
        *mine = YES;
        pinch.on = v;
        if (first) {
            pinch.scale = 1;
            pinch.angle = 0;
            bn_stand_still(v);
            if (v->wants & BN_WANTS_PINCH) say_pinch(v, BN_PINCH_START, at);
        }
    }
    if (!v || !*mine) return;
    /* A step says by how much it is larger than before. */
    double by = MAX(1 + grows, 0.01);
    if (grows != 0 || turns != 0) {
        pinch.scale = MAX(1e-6, MIN(pinch.scale * by, 1e6));
        pinch.angle += turns;
        if (v->wants & BN_WANTS_PINCH) say_pinch(v, BN_PINCH_MOVE, at); else if (grows != 0) bn_zoom_by(v, by, bn_local(v, at));
    }
    if (!is_over(phase)) return;
    *mine = NO;
    if (pinch.grows || pinch.turns) return;
    pinch.on = nil;
    if (v->wants & BN_WANTS_PINCH) say_pinch(v, phase & NSEventPhaseCancelled ? BN_PINCH_CANCEL : BN_PINCH_END, at); else bn_zoomed(v);
}

/* Two taps with two fingers: larger, or back to its own size. */
void bn_smart_zoom(NSPoint at) {
    for (BNView *v = bn_usable(bn_hit(at)); v; v = bn_parent(v)) {
        if (!zooms(v)) continue;
        double own = MAX(v->scroll.zoom_min, MIN(1, v->scroll.zoom_max)), to = v->zoom > own * 1.01 ? own : MIN(own * 2, v->scroll.zoom_max), by = to / v->zoom;
        NSPoint now = bn_scrolled(v), p = bn_local(v, at);
        p.x -= v->look.border.left;
        p.y -= v->look.border.top;
        bn_zoom_to(v, to, (now.x + p.x) * by - p.x, (now.y + p.y) * by - p.y, YES);
        return;
    }
}

void bn_gesture_forget(BNView *v) {
    if (wheeled == v) wheeled = nil;
    if (stepped == v) stepped = nil;
    if (pinch.on == v) pinch.on = nil;
    if (v->holder) [BNRest never:v];
}

/* ---- pens ---- */

BnPen bn_pen(NSEvent *e) {
    static BOOL erases;
    static BnPen last = {BN_POINTS_MOUSE, 0.5, 0, 0};
    BnPen p = {BN_POINTS_MOUSE, 0.5, 0, 0};
    /* Taken away without an event of its own: from what was there last. */
    if (!e) { p = last; p.pressure = 0; return p; }
    if (e.type == NSEventTypeScrollWheel) return p;
    BOOL near = e.type == NSEventTypeTabletProximity, draws = e.type == NSEventTypeTabletPoint;
    if (!near && !draws) {
        /* A mouse's own events carry a pen's, too. */
        short more = e.subtype;
        near = more == NSEventSubtypeTabletProximity;
        draws = more == NSEventSubtypeTabletPoint;
    }
    /* Which end of the pen it is only this one tells. */
    if (near) erases = e.isEnteringProximity && e.pointingDeviceType == NSPointingDeviceTypeEraser;
    if (!draws) { if (!near) last = p; return p; }
    NSPoint leans = e.tilt;
    p.what = erases ? BN_POINTS_ERASER : BN_POINTS_PEN;
    p.pressure = MAX(0, MIN((double)e.pressure, 1));
    /* From -1 to 1, upwards on the tablet being below 0. */
    p.tilt_x = leans.x * 90;
    p.tilt_y = leans.y * 90;
    last = p;
    return p;
}
