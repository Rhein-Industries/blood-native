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
    BOOL up = self.bounds.size.height >= self.bounds.size.width;
    NSPoint at = [self place:e of:v];
    NSRect knob = [self rectForPart:NSScrollerKnob];
    double p = up ? at.y : at.x, from = up ? NSMinY(knob) : NSMinX(knob), to = up ? NSMaxY(knob) : NSMaxX(knob);
    _held = p >= from && p <= to;
    _grab = p - from;
    if (_held || !v) return;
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
    v->glide_since = 0;
    NSRect slot = [self rectForPart:NSScrollerKnobSlot], knob = [self rectForPart:NSScrollerKnob];
    double room = up ? slot.size.height - knob.size.height : slot.size.width - knob.size.width;
    double part = room > 0 ? ((up ? at.y - NSMinY(slot) : at.x - NSMinX(slot)) - _grab) / room : 0;
    NSSize all = v->holder.frame.size, page = s.contentView.bounds.size;
    if (up) now.y = part * (all.height - page.height); else now.x = part * (all.width - page.width);
    bn_scroll_to(v, now.x, now.y, NO);
}
- (void)mouseUp:(NSEvent *)e { (void)e; _held = NO; }
@end

@implementation BNScrollView
/* The app is told of every step, on the main thread. */
+ (BOOL)isCompatibleWithResponsiveScrolling { return NO; }
- (void)moved:(NSNotification *)note {
    (void)note;
    BNView *v = owner;
    if (!v) return;
    NSPoint p = bn_scrolled(v);
    NSSize all = v->holder.frame.size, page = self.contentView.bounds.size;
    /* The bounce past the ends is only for the eye. */
    p.x = MAX(0, MIN(p.x, all.width - page.width));
    p.y = MAX(0, MIN(p.y, all.height - page.height));
    bn_hover_again();
    bn_look_again(v);
    if (NSEqualPoints(p, v->reported)) return;
    v->reported = p;
    if (v->wants & BN_WANTS_SCROLL) bn_say(v, (BnEvent){.kind = BN_EV_SCROLL, .a = p.x, .b = p.y});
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
}

void bn_set_scroll(BNView *v, BnIn *in) {
    v->scroll_x = bn_u8(in) != 0;
    v->scroll_y = bn_u8(in) != 0;
    v->bars = bn_u8(in) != 0;
}

NSPoint bn_scrolled(BNView *v) { return v->holder ? ((NSScrollView *)v->inner).contentView.bounds.origin : NSMakePoint(0, 0); }

static void move_to(BNView *v, double x, double y) {
    NSScrollView *s = (NSScrollView *)v->inner;
    NSSize all = v->holder.frame.size, page = s.contentView.bounds.size;
    NSPoint p = NSMakePoint(MAX(0, MIN(x, all.width - page.width)), MAX(0, MIN(y, all.height - page.height)));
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
    BOOL fits = v->bars && all.width >= 60 && all.height >= 60;
    if (s.hasVerticalScroller != (fits && v->scroll_y)) s.hasVerticalScroller = fits && v->scroll_y;
    if (s.hasHorizontalScroller != (fits && v->scroll_x)) s.hasHorizontalScroller = fits && v->scroll_x;
    s.verticalScrollElasticity = v->scroll_y ? NSScrollElasticityAutomatic : NSScrollElasticityNone;
    s.horizontalScrollElasticity = v->scroll_x ? NSScrollElasticityAutomatic : NSScrollElasticityNone;
#endif
    NSRect held = NSMakeRect(0, 0, v->scroll_x ? MAX(v->extent_w - b->left, page.width) : page.width, v->scroll_y ? MAX(v->extent_h - b->top, page.height) : page.height);
    if (NSEqualRects(held, v->holder.frame)) return;
    v->holder.frame = held;
    NSPoint p = bn_scrolled(v);
    if (p.x > MAX(held.size.width - page.width, 0) || p.y > MAX(held.size.height - page.height, 0)) move_to(v, p.x, p.y);
}

void bn_scroll_to(BNView *v, double x, double y, BOOL smooth) {
    if (!v || !v->holder) return;
    v->glide_since = 0;
    if (!smooth || !bn_may_move() || !v.window) {
        move_to(v, x, y);
        return;
    }
    v->glide_from = bn_scrolled(v);
    v->glide_to = NSMakePoint(x, y);
    v->glide_since = MAX(bn_now(), 0.001);
    bn_move(v);
}

BOOL bn_glide_step(BNView *v, double now) {
    if (v->glide_since == 0) return NO;
    double t = MAX(0, MIN((now - v->glide_since) / 250, 1)), e = 1 - pow(1 - t, 3);
    move_to(v, v->glide_from.x + (v->glide_to.x - v->glide_from.x) * e, v->glide_from.y + (v->glide_to.y - v->glide_from.y) * e);
    if (t >= 1) v->glide_since = 0;
    return t < 1;
}

/* Whether a turn of the wheel moves this view, rather than one around it. */
BOOL bn_scrolls(BNView *v, NSEvent *e) {
    if (!v->holder) return NO;
    NSPoint p = bn_scrolled(v);
    NSSize all = v->holder.frame.size, page = ((NSScrollView *)v->inner).contentView.bounds.size;
    double dx = -e.scrollingDeltaX, dy = -e.scrollingDeltaY;
    if (fabs(dx) > fabs(dy)) return dx > 0 ? p.x < all.width - page.width - 0.5 : p.x > 0.5;
    if (dy == 0) return all.width > page.width || all.height > page.height;
    return dy > 0 ? p.y < all.height - page.height - 0.5 : p.y > 0.5;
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
            bn_scroll_to(at, shown_at(x - b->left, w, s.x, page.width), shown_at(y - b->top, h, s.y, page.height), NO);
            s = bn_scrolled(at);
            x -= s.x;
            y -= s.y;
        }
        x += at->box.x;
        y += at->box.y;
    }
}
