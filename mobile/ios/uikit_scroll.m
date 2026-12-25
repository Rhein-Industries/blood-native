// Ported from nsh crates/nsh-platform-ios/src/{scroll_watch,scroll_handoff,scroll_edge,mount,target,zoom}.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
/* Scrolling views. UIKit's scroll view brings the momentum, the bounce, the bars and zooming; the core says
 * how large the content is. */
#import "uikit_host.h"
#include <math.h>
#import <objc/message.h>

static BNScroll *area_of(BNView *v) { return (BNScroll *)v->inner; }
static NSHashTable<BNView *> *areas; /* all that scroll */

/* How far it can go; more than the content where the keyboard covers its end. */
static CGPoint farthest(BNView *v) {
    BNScroll *s = area_of(v);
    CGSize all = v->holder.bounds.size, page = s.bounds.size;
    double zoom = bn_zoomed(v);
    return CGPointMake(MAX(all.width * zoom - page.width, 0), MAX(all.height * zoom + s.contentInset.bottom - page.height, 0));
}

/* One that the user cannot scroll is still zoomed by the app. */
static BOOL zooms(BNView *v) { const BnScroll *s = &v->scroll; return s->zoom_max > 0 && s->zoom_max >= s->zoom_min && (s->zoom_min != 1 || s->zoom_max != 1); }

double bn_zoomed(BNView *v) {
    double z = v->holder ? area_of(v).zoomScale : 1;
    return isfinite(z) && z > 0 ? z : 1;
}

/* ---- what moves it, as far as the app wants to know ---- */

static void say_scrolling(BNView *v) {
    if (!(v->wants & BN_WANTS_SCROLL_STATE)) return;
    bn_say(v, (BnEvent){.kind = BN_EV_SCROLLING, .a = v->past.x, .b = v->past.y, .c = v->speed.x, .d = v->speed.y, .code = v->moved_by});
}

static void moved_by(BNView *v, uint8_t what) {
    if (v->moved_by == what) return;
    v->moved_by = what;
    if (what == BN_SCROLL_REST) v->past = v->speed = CGPointZero;
    say_scrolling(v);
}

/* How far it is pulled past an edge, below 0 past the left and the top. */
static CGPoint pulled(CGPoint p, CGPoint end) { return CGPointMake(p.x < 0 ? p.x : MAX(p.x - end.x, 0), p.y < 0 ? p.y : MAX(p.y - end.y, 0)); }

/* While a finger takes the keyboard along nobody but its own guide says where it is. */
static void follow_keyboard(void) {
    if (bn_keyboard() <= 0) return;
    UIView *all = bn_stage.superview;
    CGRect at = all.keyboardLayoutGuide.layoutFrame;
    double height = MAX(0, MIN(CGRectGetMaxY(all.bounds) - CGRectGetMinY(at), all.bounds.size.height));
    /* It never comes farther up this way. Once it is gone the guide stands at the edge that the page keeps clear of. */
    if (height >= bn_keyboard() || at.size.height <= 0) return;
    if (height <= bn_safe_area().bottom + 0.5) height = 0;
    bn_set_keyboard(height, 0, 0);
    bn_keyboard_dragged(height);
}

/* Where a finger that let go at `at`, `fast` points a millisecond, leaves a view that would glide to `goal`: at the nearest place if
 * it is slow, at the next one if not. Pages go one at a time from where they are. packages/scrolling/behavior.blood has the
 * same. */
static double rest_at(const BnScroll *how, double at, double goal, double fast, double page, double most) {
    const double SLOW = 0.3, SLACK = 0.5;
    double every = how->snap == 1 ? page : how->snap == 2 ? how->snap_by : 0, from = how->snap == 2 ? how->snap_from : 0;
    if (every < 1) return goal;
    double k = ((how->snap == 1 ? at : goal) - from) / every, off = SLACK / every;
    if (how->snap == 1) k = fast > SLOW ? floor(k + off) + 1 : fast < -SLOW ? ceil(k - off) - 1 : round(k);
    else k = fast > SLOW ? ceil(k - off) : fast < -SLOW ? floor(k + off) : round(k);
    return MAX(0, MIN(from + k * every, most));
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
            if (o->holder && o->by_user && (across ? o->scroll_x && farthest(o).x > 0 : o->scroll_y && farthest(o).y > 0)) return NO;
        }
    }
    return [super gestureRecognizerShouldBegin:g];
}
/* A finger that rested on a button before it moved scrolls all the same; a slider keeps it. */
- (BOOL)touchesShouldCancelInContentView:(UIView *)view { return ![view isKindOfClass:[UISlider class]]; }

- (void)scrollViewDidScroll:(UIScrollView *)s {
    BNView *v = owner;
    if (!v) return;
    if (stopped) { if (!CGPointEqualToPoint(s.contentOffset, stop_at)) s.contentOffset = stop_at; return; }
    CGPoint p = s.contentOffset, end = farthest(v), over = pulled(p, end);
    double now = bn_now(), ago = now - heard;
    if (ago > 0) {
        /* The first step after a pause says nothing about how fast it goes. */
        if (ago < 100) v->speed = CGPointMake((p.x - was.x) * 1000 / ago, (p.y - was.y) * 1000 / ago);
        heard = now;
        was = p;
    }
    BOOL news = v->moved_by != BN_SCROLL_REST && !CGPointEqualToPoint(over, v->past);
    v->past = v->moved_by != BN_SCROLL_REST ? over : CGPointZero;
    if (s.keyboardDismissMode == UIScrollViewKeyboardDismissModeInteractive && s.isDragging) follow_keyboard();
    /* The bounce past the ends is only for the eye. */
    p.x = MAX(0, MIN(p.x, end.x));
    p.y = MAX(0, MIN(p.y, end.y));
    bn_hover_again();
    bn_look_again(v);
    bn_hold_in_sight(v);
    /* Outside of an update nobody else draws what comes near. */
    if (!bn_applying) bn_view_flush();
    if (news) say_scrolling(v);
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
    if (stopped) return;
    /* One that is caught while it glides rests for a moment. */
    moved_by(v, BN_SCROLL_REST);
    moved_by(v, BN_SCROLL_DRAG);
}
- (void)scrollViewWillEndDragging:(UIScrollView *)s withVelocity:(CGPoint)fast targetContentOffset:(inout CGPoint *)to {
    (void)s;
    BNView *v = owner;
    if (stopped) { *to = stop_at; return; }
    if (!v) return;
    /* UIKit counts in points a millisecond here. */
    v->speed = CGPointMake(fast.x * 1000, fast.y * 1000);
    CGPoint p = s.contentOffset, end = farthest(v);
    /* What is pulled past an edge goes back there. */
    if (v->scroll_y) { if (p.y >= 0 && p.y <= end.y) to->y = rest_at(&v->scroll, p.y, to->y, fast.y, s.bounds.size.height, end.y); }
    else if (p.x >= 0 && p.x <= end.x) to->x = rest_at(&v->scroll, p.x, to->x, fast.x, s.bounds.size.width, end.x);
}
- (void)scrollViewDidEndDragging:(UIScrollView *)s willDecelerate:(BOOL)goes_on {
    (void)s;
    BNView *v = owner;
    if (v && !stopped) moved_by(v, goes_on ? BN_SCROLL_GLIDE : BN_SCROLL_REST);
}
- (void)scrollViewDidEndDecelerating:(UIScrollView *)s { (void)s; BNView *v = owner; if (v && !s.isDragging) moved_by(v, BN_SCROLL_REST); }

/* ---- zooming ---- */

- (UIView *)viewForZoomingInScrollView:(UIScrollView *)s { (void)s; BNView *v = owner; return v && zooms(v) ? v->holder : nil; }
- (void)scrollViewWillBeginZooming:(UIScrollView *)s withView:(UIView *)view { (void)s, (void)view; BNView *v = owner; if (v) { v->glide_since = 0; bn_scroll_takes(v); } }
- (void)scrollViewDidZoom:(UIScrollView *)s {
    (void)s;
    BNView *v = owner;
    if (!v) return;
    bn_look_again(nil);
    bn_say(v, (BnEvent){.kind = BN_EV_ZOOMED, .a = bn_zoomed(v)});
    /* Its offset counts in points as they are shown, so it is another one even where it stands still. */
    v->reported = CGPointMake(-1, -1);
    [self scrollViewDidScroll:self];
}
- (void)scrollViewDidEndZooming:(UIScrollView *)s withView:(UIView *)view atScale:(CGFloat)scale { (void)s, (void)view, (void)scale; BNView *v = owner; if (v) bn_sharpen(v); }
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
    v->holder = [[BNHolder alloc] initWithFrame:CGRectZero];
    /* The scroll view clips, and what stands out of the content belongs to it. */
    v->holder.clipsToBounds = NO;
    [s addSubview:v->holder];
    v->wrap = [[BNHolder alloc] initWithFrame:v.bounds];
    [v addSubview:v->wrap];
    [v->wrap addSubview:s];
    v->inner = s;
    v->reported = CGPointMake(0, 0);
    if (!areas) areas = [NSHashTable weakObjectsHashTable];
    [areas addObject:v];
}

/* The bars keep clear of the keyboard as well as of what the app has in their way. */
static void place_bars(BNView *v) {
    BNScroll *s = area_of(v);
    UIEdgeInsets clear = v->bar_inset;
    clear.bottom += s.contentInset.bottom;
    if (!UIEdgeInsetsEqualToEdgeInsets(clear, s.verticalScrollIndicatorInsets)) s.verticalScrollIndicatorInsets = clear;
    if (!UIEdgeInsetsEqualToEdgeInsets(clear, s.horizontalScrollIndicatorInsets)) s.horizontalScrollIndicatorInsets = clear;
}

void bn_set_scroll(BNView *v, BnIn *in) {
    static const UIScrollViewKeyboardDismissMode drags[] = {UIScrollViewKeyboardDismissModeNone, UIScrollViewKeyboardDismissModeOnDrag, UIScrollViewKeyboardDismissModeInteractive};
    BnScroll c = bn_scroll(in);
    if (in->bad) return;
    BNScroll *s = area_of(v);
    v->scroll_x = c.x != 0;
    v->scroll_y = c.y != 0;
    v->bars = c.bars != 0;
    v->by_user = c.by_user != 0;
    v->bar_inset = UIEdgeInsetsMake(c.bar_inset.top, c.bar_inset.left, c.bar_inset.bottom, c.bar_inset.right);
    v->scroll = c;
    double least = zooms(v) ? MAX(c.zoom_min, 0.01) : 1, most = zooms(v) ? MAX(c.zoom_max, least) : 1;
    if (s.minimumZoomScale != least) s.minimumZoomScale = least;
    if (s.maximumZoomScale != most) s.maximumZoomScale = most;
    s.pinchGestureRecognizer.enabled = v->by_user;
    if (bn_zoomed(v) < least || bn_zoomed(v) > most) { s.zoomScale = MAX(least, MIN(bn_zoomed(v), most)); bn_sharpen(v); }
    s.bounces = c.bounce != 2;
    /* What scrolls downwards alone can be pulled even if all of it fits, as everywhere on iOS. */
    s.alwaysBounceVertical = v->scroll_y && (c.bounce == 1 || (c.bounce == 0 && !v->scroll_x));
    s.alwaysBounceHorizontal = v->scroll_x && c.bounce == 1;
    /* What goes to a place of its own is there soon. */
    s.decelerationRate = c.fling > 0 ? MIN(c.fling, 0.9999) : c.snap ? UIScrollViewDecelerationRateFast : UIScrollViewDecelerationRateNormal;
    s.keyboardDismissMode = drags[c.drag_keyboard <= 2 ? c.drag_keyboard : 0];
    place_bars(v);
}

CGPoint bn_scrolled(BNView *v) { return v->holder ? area_of(v).contentOffset : CGPointZero; }

BOOL bn_scrolls(BNView *v, uint8_t way) {
    if (!v->holder || !v->by_user) return NO;
    BNScroll *s = area_of(v);
    CGPoint p = s.contentOffset, end = farthest(v);
    switch (way) {
    /* The content goes along with the finger. */
    case BN_WAY_LEFT: return v->scroll_x && (p.x < end.x - 0.5 || s.alwaysBounceHorizontal);
    case BN_WAY_RIGHT: return v->scroll_x && (p.x > 0.5 || s.alwaysBounceHorizontal);
    case BN_WAY_UP: return v->scroll_y && (p.y < end.y - 0.5 || s.alwaysBounceVertical);
    default: return v->scroll_y && (p.y > 0.5 || s.alwaysBounceVertical);
    }
}

/* ---- fingers that belong to somebody else ---- */

/* UIKit cannot give a finger to a scroll view that has let go of it. */
static void let_go_of(UIScrollView *s) {
    if (!s.isDragging) return;
    s.panGestureRecognizer.enabled = NO;
    s.panGestureRecognizer.enabled = YES;
}

BOOL bn_stop_scrolls(BNView *from, BNView *by, BOOL across) {
    BOOL held = NO, inside = by != nil;
    for (BNView *v = from; v; v = bn_parent(v)) {
        if ([v->edit isKindOfClass:[UIScrollView class]]) let_go_of((UIScrollView *)v->edit);
        if (v->holder) {
            BNScroll *s = area_of(v);
            s.pinchGestureRecognizer.enabled = NO;
            s.pinchGestureRecognizer.enabled = v->by_user;
            /* One that the finger would not move either has nothing to do with it. */
            BOOL could = v->by_user && (across ? v->scroll_x : v->scroll_y);
            if (inside && (s.isDragging || could)) {
                CGPoint p = s.contentOffset, end = farthest(v);
                s->stop_at = CGPointMake(MAX(0, MIN(p.x, end.x)), MAX(0, MIN(p.y, end.y)));
                moved_by(v, BN_SCROLL_REST);
                s->stopped = YES;
                if (!CGPointEqualToPoint(p, s->stop_at)) s.contentOffset = s->stop_at;
                held = YES;
            } else {
                let_go_of(s);
                moved_by(v, BN_SCROLL_REST);
            }
        }
        if (v == by) inside = NO;
    }
    return held;
}

void bn_free_scrolls(BNView *from) {
    for (BNView *v = from; v; v = bn_parent(v)) {
        if (!v->holder || !area_of(v)->stopped) continue;
        area_of(v)->stopped = NO;
        if (area_of(v).isDragging) moved_by(v, BN_SCROLL_DRAG);
    }
}

/* ---- where it is ---- */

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
    /* Made larger or smaller, the room around the content would not be right. */
    if (zooms(v)) held = CGSizeMake(MAX(v->extent_w - b->left, 1), MAX(v->extent_h - b->top, 1));
    if (!isfinite(held.width) || !isfinite(held.height)) held = page;
    /* A bar needs some room to be of any use. */
    BOOL fits = v->bars && all.width >= 60 && all.height >= 60;
    s.showsVerticalScrollIndicator = fits && v->scroll_y;
    s.showsHorizontalScrollIndicator = fits && v->scroll_x;
    s.scrollEnabled = v->by_user && (v->scroll_x || v->scroll_y);
    s.scrollsToTop = v->by_user && v->scroll_y;
    /* UIKit moves the content by itself when it no longer fills the view, which scrollViewDidScroll
     * tells the app of like any other movement. */
    if (!CGRectEqualToRect(f, s.frame)) s.frame = f;
    /* Not the frame, which says nothing about a view that is made larger. */
    double zoom = bn_zoomed(v);
    CGSize all_shown = CGSizeMake(held.width * zoom, held.height * zoom);
    if (!CGSizeEqualToSize(held, v->holder.bounds.size)) {
        v->holder.bounds = CGRectMake(0, 0, held.width, held.height);
        v->holder.center = CGPointMake(all_shown.width / 2, all_shown.height / 2);
    }
    if (!CGSizeEqualToSize(all_shown, s.contentSize)) s.contentSize = all_shown;
    CGPoint p = s.contentOffset, end = farthest(v);
    /* While a finger holds it past an end it comes back by itself. */
    if (!s.isDragging && !s.isDecelerating && (p.x > end.x || p.y > end.y)) move_to(v, p.x, p.y);
}

static void glide(BNView *v, double x, double y) {
    v->glide_from = bn_scrolled(v);
    v->glide_to = CGPointMake(x, y);
    v->glide_since = MAX(bn_now(), 0.001);
    moved_by(v, BN_SCROLL_GLIDE);
    bn_move(v);
}

static void show_zoomed(BNView *v, double zoom, double x, double y) {
    area_of(v).zoomScale = zoom;
    move_to(v, x, y);
}

void bn_zoom_to(BNView *v, double zoom, double x, double y, BOOL smooth) {
    if (!v || !v->holder || !zooms(v)) return;
    BNScroll *s = area_of(v);
    v->glide_since = 0;
    if (s.isDecelerating) [s setContentOffset:s.contentOffset animated:NO];
    zoom = MAX(s.minimumZoomScale, MIN(zoom, s.maximumZoomScale));
    if (!smooth || !bn_may_move() || !v.window) {
        show_zoomed(v, zoom, x, y);
        bn_sharpen(v);
        moved_by(v, BN_SCROLL_REST);
        return;
    }
    v->zoom_from = bn_zoomed(v);
    v->zoom_to = zoom;
    glide(v, x, y);
}

void bn_scroll_to(BNView *v, double x, double y, BOOL smooth) {
    if (!v || !v->holder) return;
    v->glide_since = 0;
    BNScroll *s = area_of(v);
    /* What still rolls would go on from the new place. */
    if (s.isDecelerating) [s setContentOffset:s.contentOffset animated:NO];
    v->zoom_from = v->zoom_to = 0;
    if (!smooth || !bn_may_move() || !v.window) {
        move_to(v, x, y);
        if (!s.isDragging) moved_by(v, BN_SCROLL_REST);
        return;
    }
    glide(v, x, y);
}

BOOL bn_glide_step(BNView *v, double now) {
    if (v->glide_since == 0) return NO;
    double t = MAX(0, MIN((now - v->glide_since) / (v->zoom_to > 0 ? 300 : 250), 1)), e = 1 - pow(1 - t, 3);
    CGPoint a = v->glide_from, b = v->glide_to;
    if (v->zoom_to > 0) {
        /* Its middle goes from one point of the content to the other. */
        CGSize page = area_of(v).bounds.size;
        double za = v->zoom_from, zb = v->zoom_to, z = za * pow(zb / za, e), w = page.width / 2, h = page.height / 2;
        double x = (a.x + w) / za, y = (a.y + h) / za;
        x += ((b.x + w) / zb - x) * e;
        y += ((b.y + h) / zb - y) * e;
        if (t >= 1) show_zoomed(v, zb, b.x, b.y); else show_zoomed(v, z, x * z - w, y * z - h);
    } else {
        move_to(v, a.x + (b.x - a.x) * e, a.y + (b.y - a.y) * e);
    }
    if (t < 1) return YES;
    v->glide_since = 0;
    if (v->zoom_to > 0) bn_sharpen(v);
    v->zoom_from = v->zoom_to = 0;
    moved_by(v, BN_SCROLL_REST);
    return NO;
}

/* ---- what lies over an edge ---- */

/* From iOS 26 on what scrolls under a bar fades out around it. An app that keeps the scroll bars clear of something at the top or the
 * bottom has said that something floats there, so UIKit is told of it. All of this is asked for by name, so that the host builds
 * with older SDKs. */
@interface BNEdge : NSObject {
@public
    __weak BNView *scroll, *over;
    UIRectEdge edge;
    id<UIInteraction> told;
}
@end
@implementation BNEdge
@end
static NSMutableArray<BNEdge *> *edges;

/* The outermost view that lies over the scroll view at `p` and not around it. */
static BNView *floating_at(BNView *scroll, CGPoint p) {
    BNView *found = nil;
    for (BNView *v = bn_hit(p); v; v = bn_parent(v)) {
        for (BNView *s = scroll; s; s = bn_parent(s)) if (s == v) return found;
        found = v;
    }
    return found;
}

static BNView *floats_over(BNView *v, UIRectEdge edge) {
    double far = edge == UIRectEdgeTop ? v->bar_inset.top : v->bar_inset.bottom;
    if (far <= 0 || bn_hidden(v) || !v.window) return nil;
    CGRect r = bn_on_stage(v);
    return floating_at(v, CGPointMake(CGRectGetMidX(r), edge == UIRectEdgeTop ? CGRectGetMinY(r) + far / 2 : CGRectGetMaxY(r) - far / 2));
}

static void soften(BNView *v, UIRectEdge edge, BOOL soft) {
    Class styles = NSClassFromString(@"UIScrollEdgeEffectStyle");
    SEL effect = NSSelectorFromString(edge == UIRectEdgeTop ? @"topEdgeEffect" : @"bottomEdgeEffect"), kind = NSSelectorFromString(soft ? @"softStyle" : @"automaticStyle");
    if (![v->inner respondsToSelector:effect] || ![styles respondsToSelector:kind]) return;
    id e = ((id(*)(id, SEL))(void *)objc_msgSend)(v->inner, effect);
    [e setValue:((id(*)(id, SEL))(void *)objc_msgSend)(styles, kind) forKey:@"style"];
}

void bn_soften_edges(void) {
    static Class containers;
    static BOOL looked;
    if (!looked) { looked = YES; containers = NSClassFromString(@"UIScrollEdgeElementContainerInteraction"); }
    if (!containers) return;
    static const UIRectEdge both[] = {UIRectEdgeTop, UIRectEdgeBottom};
    for (NSUInteger i = edges.count; i-- > 0;) {
        BNEdge *e = edges[i];
        BNView *v = e->scroll, *over = e->over;
        if (v && over && bn_find(v->nid) == v && floats_over(v, e->edge) == over) continue;
        [over removeInteraction:e->told];
        if (v) soften(v, e->edge, NO);
        [edges removeObjectAtIndex:i];
    }
    for (BNView *v in areas.allObjects) {
        for (int i = 0; i < 2 && bn_find(v->nid) == v; i++) {
            BOOL known = NO;
            for (BNEdge *e in edges) known = known || (e->scroll == v && e->edge == both[i]);
            BNView *over = known ? nil : floats_over(v, both[i]);
            if (!over) continue;
            BNEdge *e = [BNEdge new];
            e->scroll = v;
            e->over = over;
            e->edge = both[i];
            e->told = [containers new];
            [(NSObject *)e->told setValue:v->inner forKey:@"scrollView"];
            [(NSObject *)e->told setValue:@(both[i]) forKey:@"edge"];
            [over addInteraction:e->told];
            soften(v, both[i], YES);
            if (!edges) edges = [NSMutableArray array];
            [edges addObject:e];
        }
    }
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
        /* In points as they are shown. */
        CGRect inside = [at convertRect:r toView:at->holder];
        double zoom = bn_zoomed(at);
        inside = CGRectMake(inside.origin.x * zoom, inside.origin.y * zoom, inside.size.width * zoom, inside.size.height * zoom);
        CGPoint now = bn_scrolled(at);
        CGSize page = CGSizeMake(s.bounds.size.width, s.bounds.size.height - s.contentInset.bottom);
        bn_scroll_to(at, shown_at(CGRectGetMinX(inside), inside.size.width, now.x, page.width), shown_at(CGRectGetMinY(inside), inside.size.height, now.y, page.height), NO);
        r = [at convertRect:inside fromView:s];
    }
}

void bn_reveal(BNView *v) { if (v) show(v, v.bounds); }

/* ---- the keyboard ---- */

/* The room between the caret and the keyboard. */
enum { ABOVE = 12 };

static double covered;            /* the height of the keyboard that the page has had time to make room for */
static __weak BNView *typed_in;   /* where the caret was when it was last brought into view, and its place there */
static CGRect caret_was;

/* Where the keyboard begins in the space of a stage that is not moved up. */
static double keyboard_top(void) { return bn_stage.bounds.size.height - covered; }

static void cover(BNView *v) {
    BNScroll *s = area_of(v);
    CGRect f = [bn_stage convertRect:s.bounds fromView:s];
    double under = covered > 0 && !v.isHidden ? MAX(0, MIN(CGRectGetMaxY(f) - keyboard_top(), f.size.height)) : 0;
    UIEdgeInsets now = s.contentInset;
    if (fabs(now.bottom - under) < 0.01) return;
    now.bottom = under;
    s.contentInset = now;
    place_bars(v);
}

static void cover_all(void) { for (BNView *v in areas.allObjects) if (bn_find(v->nid) == v) cover(v); }

/* A field that nothing scrolls, in a page that does not make room for the keyboard: the whole page goes up. */
static void move_up(BNView *v) {
    double hidden = v ? CGRectGetMaxY(bn_caret_on_stage(v)) + ABOVE - keyboard_top() : 0;
    CGRect all = bn_stage.bounds;
    all.origin.y = covered > 0 ? MAX(0, MIN(hidden, covered)) : 0;
    if (fabs(all.origin.y - bn_stage.bounds.origin.y) > 0.01) bn_stage.bounds = all;
}

/* Where text is being typed, or nil. */
static BNView *typing(void) {
    BNView *v = bn_focused();
    return v && (v->edit || v->wants & BN_WANTS_TEXT) ? v : nil;
}

static BOOL is_scrolled(BNView *v) {
    while ((v = bn_parent(v))) if (v->holder) return YES;
    return NO;
}

void bn_keyboard_covers(double height) {
    if (!bn_stage) return;
    covered = height;
    typed_in = nil;
    cover_all();
    if (height > 0 && typing()) bn_keyboard_follows(); else move_up(nil);
}

/* What it covered shows again. Nothing goes back into view by itself while the user scrolls. */
void bn_keyboard_dragged(double height) {
    covered = height;
    cover_all();
    CGRect all = bn_stage.bounds;
    if (all.origin.y <= height) return;
    all.origin.y = height;
    bn_stage.bounds = all;
}

/* What the user scrolls away while the keyboard is up stays away until they type or go to another field. */
void bn_keyboard_follows(void) {
    if (covered <= 0 || !bn_stage) return;
    cover_all();
    BNView *v = typing();
    /* Without a focus the page stays where it is, and comes down with the keyboard. */
    if (!v) { typed_in = nil; return; }
    CGRect caret = bn_caret_on_stage(v), own = [v convertRect:caret fromView:bn_stage];
    if (typed_in != v || !CGRectEqualToRect(own, caret_was)) {
        typed_in = v;
        caret_was = own;
        show(v, CGRectInset(own, 0, -ABOVE));
        move_up(v);
    } else if (!is_scrolled(v)) {
        move_up(v);
    }
}
