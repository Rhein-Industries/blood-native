// Ported from nsh crates/nsh-platform-macos/src/scroll.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
/* Scrolling views. AppKit's scroll view brings the momentum, the bounce and the bars; the core says
 * how large the content is. */
#import "appkit_host.h"
#include <math.h>

@interface BNScrollView : NSScrollView {
@public
    __weak BNView *owner;
}
@end

/* AppKit follows the knob in a loop of its own, in which the app could draw no new rows. This one
 * follows it with the events as they come. */
@interface BNScroller : NSScroller {
    double _grab;
    BOOL _held;
}
@end

@implementation BNScroller
#ifndef GNUSTEP
+ (BOOL)isCompatibleWithOverlayScrollers { return self == [BNScroller class]; }
#endif
- (BNScrollView *)area { return [self.superview isKindOfClass:[BNScrollView class]] ? (BNScrollView *)self.superview : nil; }
/* AppKit does not see transforms. */
- (NSPoint)place:(NSEvent *)e of:(BNView *)v { return v ? [self convertPoint:bn_local(v, e.locationInWindow) fromView:v] : [self convertPoint:e.locationInWindow fromView:nil]; }
- (void)mouseDown:(NSEvent *)e {
    BNScrollView *s = self.area;
    BNView *v = s ? s->owner : nil;
    if (!v || !v->scroll.by_user) return;
    BOOL up = self.bounds.size.height >= self.bounds.size.width;
    NSPoint at = [self place:e of:v];
    NSRect knob = [self rectForPart:NSScrollerKnob];
    double p = up ? at.y : at.x, from = up ? NSMinY(knob) : NSMinX(knob), to = up ? NSMaxY(knob) : NSMaxX(knob);
    _held = p >= from && p <= to;
    _grab = p - from;
    if (_held) { bn_stand_still(v); bn_moved_by(v, BN_SCROLL_DRAG); return; }
    /* Beside the knob: one page on or back. */
    NSPoint now = bn_scrolled(v);
    NSSize page = s.contentView.bounds.size;
    double step = p < from ? -0.9 : 0.9;
    bn_scroll_to(v, now.x + (up ? 0 : step * page.width), now.y + (up ? step * page.height : 0), YES);
}
- (void)mouseDragged:(NSEvent *)e {
    BNScrollView *s = self.area;
    BNView *v = s ? s->owner : nil;
    if (!_held || !v) return;
    BOOL up = self.bounds.size.height >= self.bounds.size.width;
    NSPoint at = [self place:e of:v], now = bn_scrolled(v);
    NSRect slot = [self rectForPart:NSScrollerKnobSlot], knob = [self rectForPart:NSScrollerKnob];
    double room = up ? slot.size.height - knob.size.height : slot.size.width - knob.size.width;
    double part = room > 0 ? ((up ? at.y - NSMinY(slot) : at.x - NSMinX(slot)) - _grab) / room : 0;
    NSSize all = v->holder.frame.size, page = s.contentView.bounds.size;
    if (up) now.y = part * (all.height - page.height); else now.x = part * (all.width - page.width);
    bn_scroll_to(v, now.x, now.y, NO);
}
- (void)mouseUp:(NSEvent *)e {
    (void)e;
    BNScrollView *s = self.area;
    if (_held && s) bn_moved_by(s->owner, BN_SCROLL_REST);
    _held = NO;
}
@end

NSPoint bn_scrolled(BNView *v) { return v->holder ? ((NSScrollView *)v->inner).contentView.bounds.origin : NSMakePoint(0, 0); }

/* How far it can go. */
static NSPoint farthest(BNView *v) {
    NSSize all = v->holder.frame.size, page = ((NSScrollView *)v->inner).contentView.bounds.size;
    return NSMakePoint(MAX(all.width - page.width, 0), MAX(all.height - page.height, 0));
}

static NSPoint within(NSPoint p, NSPoint end) { return NSMakePoint(MAX(0, MIN(p.x, end.x)), MAX(0, MIN(p.y, end.y))); }

/* ---- what the app hears of the way it moves ---- */

enum { STALE = 100 }; /* ms after which a speed says nothing any more */

static void note_speed(BNView *v, NSPoint p) {
    double now = bn_now(), ms = now - v->went_at;
    if (ms > 0) {
        NSPoint step = NSMakePoint((p.x - v->went_from.x) * 1000 / ms, (p.y - v->went_from.y) * 1000 / ms);
        /* Events do not come evenly. After a rest there is nothing to go by yet. */
        v->went = ms > STALE ? NSMakePoint(0, 0) : NSMakePoint((v->went.x + 2 * step.x) / 3, (v->went.y + 2 * step.y) / 3);
        v->went_at = now;
        v->went_from = p;
    }
}

static NSPoint speed_of(BNView *v) { return bn_now() - v->went_at > STALE ? NSMakePoint(0, 0) : v->went; }

void bn_say_scrolling(BNView *v) {
    if (!v->holder) return;
    NSPoint p = bn_scrolled(v), in = within(p, farthest(v)), past = NSMakePoint(p.x - in.x, p.y - in.y);
    /* AppKit rests on whole pixels, which may be a little past the end. */
    if (fabs(past.x) < 0.6) past.x = 0;
    if (fabs(past.y) < 0.6) past.y = 0;
    /* AppKit brings back by itself what was pulled past its edge. */
    uint8_t how = v->moved_by == BN_SCROLL_REST && (v->glide.kind || past.x != 0 || past.y != 0) ? BN_SCROLL_GLIDE : v->moved_by;
    if (!(v->wants & BN_WANTS_SCROLL_STATE)) { v->told_by = BN_SCROLL_REST; v->told_past = NSMakePoint(0, 0); return; }
    if (how == v->told_by && NSEqualPoints(past, v->told_past)) return;
    v->told_by = how;
    v->told_past = past;
    NSPoint speed = how == BN_SCROLL_REST ? NSMakePoint(0, 0) : speed_of(v);
    bn_say(v, (BnEvent){.kind = BN_EV_SCROLLING, .code = how, .a = past.x, .b = past.y, .c = speed.x, .d = speed.y});
}

void bn_moved_by(BNView *v, uint8_t what) {
    if (!v || !v->holder) return;
    v->moved_by = what;
    bn_say_scrolling(v);
}

@implementation BNScrollView
/* The app is told of every step, on the main thread. */
+ (BOOL)isCompatibleWithResponsiveScrolling { return NO; }
- (void)moved:(NSNotification *)note {
    (void)note;
    BNView *v = owner;
    if (!v) return;
    NSPoint now = bn_scrolled(v), p = within(now, farthest(v)); /* the bounce past the ends is only for the eye */
    note_speed(v, now);
    bn_hover_again();
    bn_look_again(v);
    /* What sticks moves in the same frame. */
    if (bn_hold_in_sight(v) && !bn_applying) bn_view_flush();
    if (!NSEqualPoints(p, v->reported)) {
        v->reported = p;
        if (v->wants & BN_WANTS_SCROLL) bn_say(v, (BnEvent){.kind = BN_EV_SCROLL, .a = p.x, .b = p.y});
    }
    bn_say_scrolling(v);
}
- (void)dealloc { [[NSNotificationCenter defaultCenter] removeObserver:self]; }
@end

void bn_make_scroll(BNView *v) {
    BNScrollView *s = [[BNScrollView alloc] initWithFrame:NSZeroRect];
    s->owner = v;
    s.drawsBackground = NO;
    s.borderType = NSNoBorder;
#ifdef GNUSTEP
    s.contentView.copiesOnScroll = NO;
#else
    s.automaticallyAdjustsContentInsets = NO;
    s.scrollerStyle = NSScrollerStyleOverlay;
    s.verticalScroller = [BNScroller new];
    s.horizontalScroller = [BNScroller new];
    s.autohidesScrollers = YES;
#endif
    s.contentView.drawsBackground = NO;
    v->holder = [[BNHolder alloc] initWithFrame:NSZeroRect];
    s.documentView = v->holder;
    s.contentView.postsBoundsChangedNotifications = YES;
    [[NSNotificationCenter defaultCenter] addObserver:s selector:@selector(moved:) name:NSViewBoundsDidChangeNotification object:s.contentView];
    v->wrap = [[BNHolder alloc] initWithFrame:v.bounds];
    [v addSubview:v->wrap];
    [v->wrap addSubview:s];
    v->inner = s;
    v->reported = NSMakePoint(0, 0);
    v->scroll.by_user = 1;
    v->scroll.zoom_min = v->scroll.zoom_max = 1;
}

static double allowed_zoom(BNView *v, double zoom) { return zoom > 0 ? MAX(v->scroll.zoom_min, MIN(zoom, v->scroll.zoom_max)) : 1; }

void bn_set_scroll(BNView *v, BnIn *in) {
    BnScroll c = bn_scroll(in);
    /* The core and this file say the same of a node that does not zoom. */
    if (in->bad) return;
    if (c.zoom_min <= 0 || c.zoom_max < c.zoom_min) c.zoom_min = c.zoom_max = 1;
    v->scroll = c;
    v->scroll_x = c.x != 0;
    v->scroll_y = c.y != 0;
    if (!c.by_user && v->moved_by != BN_SCROLL_REST) bn_moved_by(v, BN_SCROLL_REST);
    if (allowed_zoom(v, v->zoom) != v->zoom) bn_zoom_by(v, 1, NSMakePoint(v.bounds.size.width / 2, v.bounds.size.height / 2));
}

static void move_to(BNView *v, double x, double y) {
    NSScrollView *s = (NSScrollView *)v->inner;
    NSPoint p = within(NSMakePoint(x, y), farthest(v));
    if (NSEqualPoints(p, bn_scrolled(v))) return;
    [s.contentView scrollToPoint:p];
    [s reflectScrolledClipView:s.contentView];
}

void bn_place_scroll(BNView *v) {
    NSScrollView *s = (NSScrollView *)v->inner;
    const BnSides *b = &v->look.border;
    NSSize all = v.bounds.size, page = NSMakeSize(MAX(all.width - b->left - b->right, 0), MAX(all.height - b->top - b->bottom, 0));
    NSRect f = NSMakeRect(b->left, b->top, page.width, page.height);
    if (!NSEqualRects(f, s.frame)) s.frame = f;
#ifndef GNUSTEP
    /* A bar needs some room to be of any use. */
    BOOL fits = v->scroll.bars && all.width >= 60 && all.height >= 60;
    if (s.hasVerticalScroller != (fits && v->scroll_y)) s.hasVerticalScroller = fits && v->scroll_y;
    if (s.hasHorizontalScroller != (fits && v->scroll_x)) s.hasHorizontalScroller = fits && v->scroll_x;
    const BnSides *i = &v->scroll.bar_inset;
    NSEdgeInsets clear = NSEdgeInsetsMake(i->top, i->left, i->bottom, i->right);
    if (!NSEdgeInsetsEqual(clear, s.scrollerInsets)) s.scrollerInsets = clear;
    NSScrollElasticity pull = v->scroll.bounce == 1 ? NSScrollElasticityAllowed : v->scroll.bounce == 2 ? NSScrollElasticityNone : NSScrollElasticityAutomatic;
    s.verticalScrollElasticity = v->scroll_y ? pull : NSScrollElasticityNone;
    s.horizontalScrollElasticity = v->scroll_x ? pull : NSScrollElasticityNone;
#endif
    NSRect held = NSMakeRect(0, 0, v->scroll_x ? MAX((v->extent_w - b->left) * v->zoom, page.width) : page.width, v->scroll_y ? MAX((v->extent_h - b->top) * v->zoom, page.height) : page.height);
    v->holder->zoom = v->zoom;
#ifndef GNUSTEP
    /* Its size counts what shows, and what is in it is larger than that if it is shown smaller. AppKit's own view
     * around it clips. */
    if (v->holder.clipsToBounds != (v->zoom >= 1)) v->holder.clipsToBounds = v->zoom >= 1;
#endif
    if (NSEqualRects(held, v->holder.frame)) return;
    v->holder.frame = held;
    NSPoint p = bn_scrolled(v);
    /* While the user holds it past an end it comes back by itself. */
    if (v->moved_by != BN_SCROLL_DRAG && (p.x > MAX(held.size.width - page.width, 0) || p.y > MAX(held.size.height - page.height, 0))) move_to(v, p.x, p.y);
}

/* ---- going on by itself ---- */

BOOL bn_glides(BNView *v) { return v->glide.kind != BN_GLIDE_NONE; }

void bn_stand_still(BNView *v) { v->glide.kind = BN_GLIDE_NONE; }

static void begin_glide(BNView *v, uint8_t kind, NSPoint to) {
    v->glide = (BnGlide){.kind = kind, .since = bn_now(), .from = bn_scrolled(v), .to = to, .zoom_from = v->zoom, .zoom_to = v->zoom};
    bn_move(v);
}

/* Shows the content `zoom` times its size, with its offset at `x` and `y` then. */
static void show_zoomed(BNView *v, double zoom, double x, double y) {
    if (zoom != v->zoom) {
        v->zoom = zoom;
        bn_place_scroll(v);
        [v->holder enlarge];
        bn_say(v, (BnEvent){.kind = BN_EV_ZOOMED, .a = zoom});
        bn_hover_again();
        bn_look_again(nil);
        bn_hold_in_sight(v);
    }
    move_to(v, x, y);
}

void bn_scroll_to(BNView *v, double x, double y, BOOL smooth) {
    if (!v || !v->holder) return;
    bn_stand_still(v);
    if (!smooth || !bn_may_move() || !v.window) {
        move_to(v, x, y);
        bn_say_scrolling(v);
        return;
    }
    NSPoint to = within(NSMakePoint(x, y), farthest(v));
    if (NSEqualPoints(to, bn_scrolled(v))) { bn_say_scrolling(v); return; }
    begin_glide(v, BN_GLIDE_TO, to);
    bn_say_scrolling(v);
}

void bn_zoom_to(BNView *v, double zoom, double x, double y, BOOL smooth) {
    if (!v || !v->holder) return;
    bn_stand_still(v);
    zoom = allowed_zoom(v, zoom);
    if (!smooth || !bn_may_move() || !v.window) {
        show_zoomed(v, zoom, x, y);
        bn_zoomed(v);
        bn_say_scrolling(v);
        return;
    }
    begin_glide(v, BN_GLIDE_TO, NSMakePoint(x, y));
    v->glide.zoom_to = zoom;
    bn_say_scrolling(v);
}

void bn_zoom_by(BNView *v, double factor, NSPoint at) {
    if (!v->holder) return;
    bn_stand_still(v);
    double zoom = allowed_zoom(v, v->zoom * factor), grows = zoom / v->zoom;
    NSPoint now = bn_scrolled(v);
    at.x -= v->look.border.left;
    at.y -= v->look.border.top;
    show_zoomed(v, zoom, (now.x + at.x) * grows - at.x, (now.y + at.y) * grows - at.y);
}

/* The wheel of a mouse glides on the curve that Chromium has: each step eases in and out to where it leads, sooner the
 * farther that is. A step during a glide moves the end on and keeps the speed that there is, so that several are one
 * motion. packages/scrolling/wheel_glide.blood has the same with its sources. */

static const double A_FRAME = 1000.0 / 60;

static double longer(double x, double y) { return fabs(x) > fabs(y) ? x : y; }

static double wheel_time(double way, double late) { return MAX(MAX(6, MIN(12 - (fabs(way) - 120) / 60, 12)) * A_FRAME - late, 0); }

static float wheel_curve(const BnGlide *g, double t) {
    double whole = g->ends - g->began;
    const float curve[4] = {0.42f, (float)g->lift, 0.58f, 1};
    return whole > 0 ? bn_ease(curve, (float)((t - g->began) / whole)) : 1;
}

static NSPoint wheel_at(const BnGlide *g, double t) {
    double e = t >= g->ends ? 1 : (double)wheel_curve(g, t);
    return NSMakePoint(g->from.x + (g->to.x - g->from.x) * e, g->from.y + (g->to.y - g->from.y) * e);
}

static void wheel_to(BNView *v, NSPoint to) {
    BnGlide *g = &v->glide;
    if (g->kind != BN_GLIDE_WHEEL) {
        begin_glide(v, BN_GLIDE_WHEEL, to);
        /* The first frame has moved already. */
        g->since -= A_FRAME;
        g->ends = wheel_time(longer(to.x - g->from.x, to.y - g->from.y), 0);
        return;
    }
    if (fabs(to.x - g->to.x) < 0.01 && fabs(to.y - g->to.y) < 0.01) return;
    double t = MAX(bn_now() - g->since, g->began);
    NSPoint here = wheel_at(g, t);
    double way = longer(to.x - here.x, to.y - here.y);
    if (fabs(way) < 0.01) { bn_stand_still(v); return; }
    /* Points a millisecond. */
    double speed = longer(g->to.x - g->from.x, g->to.y - g->from.y) * (double)(wheel_curve(g, t + 0.5) - wheel_curve(g, t - 0.5));
    double whole = wheel_time(way, 0);
    /* A fast one that gets a short step would have to turn back unless it takes less time. */
    if (speed != 0 && way / speed > 0) whole = MIN(whole, way / speed * 2.5);
    whole = MAX(whole, 10);
    g->from = here;
    g->to = to;
    g->began = t;
    g->ends = t + whole;
    g->lift = 0.42 * MAX(-1000, MIN(speed * whole / way, 1000));
}

void bn_wheel_by(BNView *v, double dx, double dy) {
    /* AppKit goes ten points for a line, unless it is told something else. */
    double step = v->scroll.wheel > 0 ? (double)v->scroll.wheel : ((NSScrollView *)v->inner).verticalLineScroll;
    NSPoint from = v->glide.kind == BN_GLIDE_WHEEL ? v->glide.to : bn_scrolled(v);
    NSPoint to = within(NSMakePoint(from.x + (v->scroll_x ? dx * step : 0), from.y + (v->scroll_y ? dy * step : 0)), farthest(v));
    if (!v->scroll.smooth_wheel || !bn_may_move()) { bn_scroll_to(v, to.x, to.y, NO); return; }
    if (v->glide.kind != BN_GLIDE_WHEEL && NSEqualPoints(to, from)) return;
    wheel_to(v, to);
    bn_say_scrolling(v);
}

void bn_fling(BNView *v) {
    NSPoint speed = speed_of(v);
    if (!bn_may_move() || hypot(speed.x, speed.y) < 20) return;
    begin_glide(v, BN_GLIDE_FLING, NSMakePoint(speed.x / 1000, speed.y / 1000));
}

BOOL bn_glide_step(BNView *v, double now) {
    BnGlide *g = &v->glide;
    double t = MAX(0, now - g->since);
    BOOL over = YES;
    if (g->kind == BN_GLIDE_NONE) return NO;
    if (g->kind == BN_GLIDE_TO) {
        double part = MIN(t / 250, 1), e = 1 - pow(1 - part, 3);
        over = part >= 1;
        show_zoomed(v, g->zoom_from + (g->zoom_to - g->zoom_from) * e, g->from.x + (g->to.x - g->from.x) * e, g->from.y + (g->to.y - g->from.y) * e);
    } else if (g->kind == BN_GLIDE_WHEEL) {
        NSPoint p = wheel_at(g, t);
        over = t >= g->ends;
        move_to(v, p.x, p.y);
    } else {
        /* It keeps this part of its speed in each millisecond, until it hardly moves or is at the end. */
        double keeps = MIN((double)v->scroll.fling, 0.9999), rate = log(keeps), gone = (pow(keeps, t) - 1) / rate;
        NSPoint to = NSMakePoint(g->from.x + g->to.x * gone, g->from.y + g->to.y * gone), in = within(to, farthest(v));
        BOOL x_ends = g->to.x == 0 || !v->scroll_x || in.x != to.x, y_ends = g->to.y == 0 || !v->scroll_y || in.y != to.y;
        over = (x_ends && y_ends) || hypot(g->to.x, g->to.y) * pow(keeps, t) < 0.02;
        move_to(v, to.x, to.y);
    }
    if (!over) return YES;
    if (g->kind == BN_GLIDE_TO && g->zoom_to != g->zoom_from) bn_zoomed(v);
    bn_stand_still(v);
    bn_say_scrolling(v);
    return NO;
}

BOOL bn_scrolls(BNView *v, double dx, double dy) {
    if (!v->holder || !v->scroll.by_user) return NO;
    NSPoint p = v->glide.kind == BN_GLIDE_WHEEL ? v->glide.to : bn_scrolled(v), end = farthest(v);
    if (fabs(dx) > fabs(dy)) return v->scroll_x && (dx > 0 ? p.x < end.x - 0.5 : p.x > 0.5);
    if (dy == 0) return (v->scroll_x && end.x > 0) || (v->scroll_y && end.y > 0);
    return v->scroll_y && (dy > 0 ? p.y < end.y - 0.5 : p.y > 0.5);
}

void bn_scroll_by(BNView *v, double dx, double dy) {
    NSPoint p = bn_scrolled(v);
    move_to(v, p.x + (v->scroll_x ? dx : 0), p.y + (v->scroll_y ? dy : 0));
}

/* Where to scroll so that what lies at `at` can be seen, with as little movement as possible. */
static double shown_at(double at, double size, double scroll, double page) {
    if ((at >= scroll && at + size <= scroll + page) || (at <= scroll && at + size >= scroll + page)) return scroll;
    /* What is larger than the page is shown from the end that is nearer. */
    return (at < scroll) == (size <= page) ? at : at + size - page;
}

void bn_reveal(BNView *v) {
    if (!v) return;
    double x = 0, y = 0, w = v->box.w, h = v->box.h;
    for (BNView *at = v; at; at = bn_parent(at)) {
        if (at->holder && at != v) {
            const BnSides *b = &at->look.border;
            NSPoint s = bn_scrolled(at);
            NSSize page = ((NSScrollView *)at->inner).contentView.bounds.size;
            x = (x - b->left) * at->zoom;
            y = (y - b->top) * at->zoom;
            w *= at->zoom;
            h *= at->zoom;
            bn_scroll_to(at, shown_at(x, w, s.x, page.width), shown_at(y, h, s.y, page.height), NO);
            s = bn_scrolled(at);
            x += b->left - s.x;
            y += b->top - s.y;
        }
        x += at->box.x;
        y += at->box.y;
    }
}
