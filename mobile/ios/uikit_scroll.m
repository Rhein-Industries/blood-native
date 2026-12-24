// Ported from nsh crates/nsh-platform-ios/src/{scroll_watch,scroll_handoff,mount}.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
/* Scrolling views. UIKit's scroll view brings the momentum, the bounce and the bars; the core says
 * how large the content is. */
#import "uikit_host.h"
#include <math.h>

static BNScroll *area_of(BNView *v) { return (BNScroll *)v->inner; }

/* How far it can go; more than the content where the keyboard covers its end. */
static CGPoint farthest(BNView *v) {
    BNScroll *s = area_of(v);
    CGSize all = v->holder.bounds.size, page = s.bounds.size;
    return CGPointMake(MAX(all.width - page.width, 0), MAX(all.height + s.contentInset.bottom - page.height, 0));
}

@implementation BNScroll
/* A finger is left to a scroll view around this one where this one has nothing to scroll along its
 * way, or stands at that end already in a row of pages; and to a node that follows it itself. */
- (BOOL)gestureRecognizerShouldBegin:(UIGestureRecognizer *)g {
    BNView *v = owner;
    if (g == self.panGestureRecognizer && v) {
        if (bn_drags(v)) return NO;
        CGPoint go = [self.panGestureRecognizer velocityInView:self], end = farthest(v), at = self.contentOffset;
        if (go.x == 0 && go.y == 0) go = [self.panGestureRecognizer translationInView:self];
        BOOL across = fabs(go.x) > fabs(go.y), still = go.x == 0 && go.y == 0;
        if (!still && (across ? !v->scroll_x : !v->scroll_y)) return NO;
        BOOL ends = across ? end.x <= 0 || (go.x < 0 ? at.x >= end.x - 0.5 : at.x <= 0.5) : end.y <= 0;
        for (BNView *o = ends && !still ? bn_parent(v) : nil; o; o = bn_parent(o)) {
            if (o->holder && (across ? o->scroll_x && farthest(o).x > 0 : o->scroll_y && farthest(o).y > 0)) return NO;
        }
    }
    return [super gestureRecognizerShouldBegin:g];
}
/* A finger that rested on a button before it moved scrolls all the same; a slider keeps it. */
- (BOOL)touchesShouldCancelInContentView:(UIView *)view { return ![view isKindOfClass:[UISlider class]]; }

- (void)scrollViewDidScroll:(UIScrollView *)s {
    BNView *v = owner;
    if (!v) return;
    CGPoint p = s.contentOffset, end = farthest(v);
    /* The bounce past the ends is only for the eye. */
    p.x = MAX(0, MIN(p.x, end.x));
    p.y = MAX(0, MIN(p.y, end.y));
    bn_hover_again();
    bn_look_again(v);
    /* Outside of an update nobody else draws what comes near. */
    if (!bn_applying) bn_view_flush();
    if (CGPointEqualToPoint(p, v->reported)) return;
    v->reported = p;
    if (v->wants & BN_WANTS_SCROLL) bn_say(v, (BnEvent){.kind = BN_EV_SCROLL, .a = p.x, .b = p.y});
}
- (void)scrollViewWillBeginDragging:(UIScrollView *)s {
    (void)s;
    BNView *v = owner;
    if (!v) return;
    v->glide_since = 0;
    bn_scroll_takes(v);
}
/* A tap on the clock scrolls the one that fills the screen. */
- (BOOL)scrollViewShouldScrollToTop:(UIScrollView *)s { (void)s; BNView *v = owner; return v && bn_reached(v); }
@end

void bn_make_scroll(BNView *v) {
    BNScroll *s = [[BNScroll alloc] initWithFrame:CGRectZero];
    s->owner = v;
    s.delegate = s;
    /* The app keeps clear of the notch by itself, where it wants to. */
    s.contentInsetAdjustmentBehavior = UIScrollViewContentInsetAdjustmentNever;
    s.automaticallyAdjustsScrollIndicatorInsets = NO;
    s.keyboardDismissMode = UIScrollViewKeyboardDismissModeInteractive;
    v->holder = [[BNHolder alloc] initWithFrame:CGRectZero];
    /* The scroll view clips, and what stands out of the content belongs to it. */
    v->holder.clipsToBounds = NO;
    [s addSubview:v->holder];
    v->wrap = [[BNHolder alloc] initWithFrame:v.bounds];
    [v addSubview:v->wrap];
    [v->wrap addSubview:s];
    v->inner = s;
    v->reported = CGPointMake(0, 0);
}

void bn_set_scroll(BNView *v, BnIn *in) {
    v->scroll_x = bn_u8(in) != 0;
    v->scroll_y = bn_u8(in) != 0;
    v->bars = bn_u8(in) != 0;
}

CGPoint bn_scrolled(BNView *v) { return v->holder ? area_of(v).contentOffset : CGPointZero; }

static void move_to(BNView *v, double x, double y) {
    CGPoint end = farthest(v), p = CGPointMake(isfinite(x) ? MAX(0, MIN(x, end.x)) : 0, isfinite(y) ? MAX(0, MIN(y, end.y)) : 0);
    if (!CGPointEqualToPoint(p, bn_scrolled(v))) area_of(v).contentOffset = p;
}

void bn_place_scroll(BNView *v) {
    BNScroll *s = area_of(v);
    const BnSides *b = &v->look.border;
    CGSize all = v.bounds.size, page = CGSizeMake(MAX(all.width - b->left - b->right, 0), MAX(all.height - b->top - b->bottom, 0));
    CGRect f = CGRectMake(b->left, b->top, page.width, page.height);
    CGSize held = CGSizeMake(v->scroll_x ? MAX(v->extent_w - b->left, page.width) : page.width, v->scroll_y ? MAX(v->extent_h - b->top, page.height) : page.height);
    if (!isfinite(held.width) || !isfinite(held.height)) held = page;
    /* A bar needs some room to be of any use. */
    BOOL fits = v->bars && all.width >= 60 && all.height >= 60;
    s.showsVerticalScrollIndicator = fits && v->scroll_y;
    s.showsHorizontalScrollIndicator = fits && v->scroll_x;
    s.alwaysBounceVertical = v->scroll_y && !v->scroll_x;
    s.scrollEnabled = v->scroll_x || v->scroll_y;
    s.scrollsToTop = v->scroll_y;
    /* UIKit moves the content by itself when it no longer fills the view, which scrollViewDidScroll
     * tells the app of like any other movement. */
    if (!CGRectEqualToRect(f, s.frame)) s.frame = f;
    if (!CGSizeEqualToSize(held, v->holder.bounds.size)) v->holder.frame = CGRectMake(0, 0, held.width, held.height);
    if (!CGSizeEqualToSize(held, s.contentSize)) s.contentSize = held;
    CGPoint p = s.contentOffset, end = farthest(v);
    /* While a finger holds it past an end it comes back by itself. */
    if (!s.isDragging && !s.isDecelerating && (p.x > end.x || p.y > end.y)) move_to(v, p.x, p.y);
}

void bn_scroll_to(BNView *v, double x, double y, BOOL smooth) {
    if (!v || !v->holder) return;
    v->glide_since = 0;
    BNScroll *s = area_of(v);
    /* What still rolls would go on from the new place. */
    if (s.isDecelerating) [s setContentOffset:s.contentOffset animated:NO];
    if (!smooth || !bn_may_move() || !v.window) {
        move_to(v, x, y);
        return;
    }
    v->glide_from = bn_scrolled(v);
    v->glide_to = CGPointMake(x, y);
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

/* Where to scroll so that what lies at `at` can be seen, with as little movement as possible. */
static double shown_at(double at, double size, double scroll, double page) {
    if ((at >= scroll && at + size <= scroll + page) || (at <= scroll && at + size >= scroll + page)) return scroll;
    /* What is larger than the page is shown from the end that is nearer. */
    return (at < scroll) == (size <= page) ? at : at + size - page;
}

/* Scrolls everything around `v` until `r`, in its space, shows. */
static void show(BNView *v, CGRect r) {
    for (BNView *at = bn_parent(v), *in = v; at; in = at, at = bn_parent(at)) {
        r = [at convertRect:r fromView:in];
        if (!at->holder) continue;
        BNScroll *s = area_of(at);
        CGRect inside = [at convertRect:r toView:at->holder];
        CGPoint now = bn_scrolled(at);
        CGSize page = CGSizeMake(s.bounds.size.width, s.bounds.size.height - s.contentInset.bottom);
        bn_scroll_to(at, shown_at(CGRectGetMinX(inside), inside.size.width, now.x, page.width), shown_at(CGRectGetMinY(inside), inside.size.height, now.y, page.height), NO);
        r = [at convertRect:inside fromView:at->holder];
    }
}

void bn_reveal(BNView *v) { if (v) show(v, v.bounds); }

/* ---- the keyboard ---- */

/* The room between the caret and the keyboard. */
enum { ABOVE = 12 };

static void cover(BNView *v, double height) {
    for (BNView *c in bn_children(v)) cover(c, height);
    if (!v->holder) return;
    BNScroll *s = area_of(v);
    CGRect f = [bn_stage convertRect:s.bounds fromView:s];
    double under = height > 0 && !v.isHidden ? MAX(0, MIN(CGRectGetMaxY(f) - (CGRectGetMaxY(bn_stage.bounds) - height), f.size.height)) : 0;
    UIEdgeInsets now = s.contentInset;
    if (now.bottom == under) return;
    now.bottom = under;
    s.contentInset = now;
    s.verticalScrollIndicatorInsets = now;
}

void bn_keyboard_covers(double height) {
    if (!bn_stage) return;
    /* What was moved up before starts anew. */
    CGRect all = bn_stage.bounds;
    all.origin = CGPointZero;
    if (!CGPointEqualToPoint(bn_stage.bounds.origin, CGPointZero)) bn_stage.bounds = all;
    cover(bn_stage, height);
    BNView *v = bn_focused();
    if (height <= 0 || !v || !(v->edit || v->wants & BN_WANTS_TEXT)) return;
    CGRect caret = bn_caret_on_stage(v);
    show(v, [v convertRect:CGRectInset(caret, 0, -ABOVE) fromView:bn_stage]);
    /* A field that nothing scrolls, in a page that does not make room for the keyboard: the whole
     * page goes up. */
    caret = bn_caret_on_stage(v);
    double hidden = CGRectGetMaxY(caret) + ABOVE - (all.size.height - height);
    if (hidden <= 0) return;
    all.origin.y = MIN(hidden, height);
    bn_stage.bounds = all;
}
