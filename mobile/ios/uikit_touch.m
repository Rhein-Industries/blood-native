// Ported from nsh crates/nsh-platform-ios/src/{touch,press,interaction,file_drop,text_selection}.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
/* Fingers, pointers, overlays and drops. UIKit looks for views inside of their parents only, so the
 * stage finds the node under a finger itself. One gesture recognizer watches all fingers without ever
 * standing in the way of UIKit's own, and gives up what a finger does once a scroll view takes it. */
#import "uikit_host.h"
#import <UIKit/UIGestureRecognizerSubclass.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#include <math.h>

/* In seconds and points. */
static const double PRESS_DELAY = 0.13; /* until a press inside something that scrolls shows */
static const double LONG_PRESS = 0.5;
enum { SLIP = 20 };     /* how far off a pressed node a finger may slip */
enum { STEADY = 10 };   /* how far a finger that rests may move */

/* ---- what is where ---- */

static BOOL contains(BNView *v, CGPoint local, double more) {
    CGSize s = v.bounds.size;
    return local.x >= -more && local.y >= -more && local.x < s.width + more && local.y < s.height + more;
}

/* The node at `p`, a point on the stage. Children may reach out of `v` unless it clips them. A
 * disabled node is there as well: what is behind it is not meant. */
static BNView *hit_in(BNView *v, CGPoint p) {
    if (v.isHidden || v->look.inert || v->wants & BN_NO_POINTER) return nil;
    BOOL inside = contains(v, [v convertPoint:p fromView:bn_stage], 0);
    if (!inside && v->wrap) return nil;
    for (BNView *c in bn_children(v).reverseObjectEnumerator) {
        BNView *found = hit_in(c, p);
        if (found) return found;
    }
    return inside ? v : nil;
}

static BOOL is_modal(BNView *v) { return v->layer_no > 0 && v->wants & BN_MODAL; }

BNView *bn_hit(CGPoint p) {
    for (BNView *c in bn_children(bn_stage).reverseObjectEnumerator) {
        BNView *found = hit_in(c, p);
        if (found || is_modal(c)) return found;
    }
    return nil;
}

/* The nearest view outwards that is not disabled. */
static BNView *usable(BNView *v) {
    BNView *found = v;
    for (; v; v = bn_parent(v)) if (v->wants & BN_DISABLED) found = bn_parent(v);
    return found;
}

static BOOL is_inside(BNView *v, BNView *of) {
    while (v && v != of) v = bn_parent(v);
    return v != nil;
}

/* ---- overlays ---- */

BNView *bn_overlay_of(BNView *v) {
    while (v && v->parent_id) v = bn_parent(v);
    return v && v->layer_no > 0 ? v : nil;
}

BNView *bn_top_overlay(void) {
    for (BNView *v in bn_children(bn_stage).reverseObjectEnumerator) {
        if (v->layer_no == 0) return nil;
        if (!(v->wants & BN_PASSIVE)) return v;
    }
    return nil;
}

BOOL bn_reached(BNView *v) {
    BNView *in = v;
    while (in && in->parent_id) in = bn_parent(in);
    for (BNView *o in bn_children(bn_stage).reverseObjectEnumerator) {
        if (o == in) return YES;
        if (is_modal(o)) return NO;
    }
    return NO;
}

/* A touch beside the open overlays closes those above what was touched, and does nothing else unless
 * all of them let it through. Without `tell` this only says whether it does nothing else. */
static BOOL outside(BNView *hit, BOOL tell) {
    BNView *in = bn_overlay_of(hit);
    /* A touch on a notice is not one beside what is open. */
    if (in && in->wants & BN_PASSIVE) return NO;
    NSString *on = [NSString stringWithFormat:@"%llu", (unsigned long long)(hit ? hit->nid : 0)];
    BOOL any = NO;
    for (BNView *v in bn_children(bn_stage).reverseObjectEnumerator) {
        if (v == in || v->layer_no == 0) break;
        if (v->wants & BN_PASSIVE) continue;
        if (tell) bn_say(v, (BnEvent){.kind = BN_EV_DISMISS, .a = 1, .text = on.UTF8String});
        if (!(v->wants & BN_PRESS_THROUGH)) any = YES;
    }
    return any;
}

/* ---- telling the app ---- */

static uint32_t mods_of(UIKeyModifierFlags f) {
    return (f & UIKeyModifierShift ? BN_SHIFT : 0) | (f & UIKeyModifierControl ? BN_CTRL : 0) | (f & UIKeyModifierAlternate ? BN_ALT : 0) | (f & UIKeyModifierCommand ? BN_SUPER : 0);
}

void bn_set_pressed(BNView *v, BOOL on) {
    if (!v || v->active == on) return;
    v->active = on;
    if (v->wants & BN_WANTS_ACTIVE) bn_say(v, (BnEvent){.kind = BN_EV_ACTIVE, .a = on});
}

static void set_hovered(BNView *v, BOOL on) {
    if (v->hovered == on || !(v->wants & BN_WANTS_HOVER)) return;
    v->hovered = on;
    bn_say(v, (BnEvent){.kind = BN_EV_HOVER, .a = on});
}

/* code: the phase in the low byte (0 down, 1 move, 2 up, 3 cancel, 4 hover), then the button. */
static void push_pointer(BNView *v, uint32_t phase, CGPoint p, uint32_t mods, NSInteger clicks) {
    CGPoint at = [v convertPoint:p fromView:bn_stage];
    bn_say(v, (BnEvent){.kind = BN_EV_POINTER, .a = at.x, .b = at.y, .c = (double)MAX(clicks, 1), .mods = mods, .code = phase});
}

static CGPoint in_text(BNView *v, CGPoint p) {
    CGPoint at = [v convertPoint:p fromView:bn_stage];
    CGRect in = bn_inside(v);
    return CGPointMake(at.x - in.origin.x, at.y - in.origin.y);
}

/* A text with links is not pressed itself: its links are. */
static BOOL pressable(BNView *v) { return v->wants & BN_WANTS_PRESS && !(v->text && v->text->has_links); }
static BOOL selectable(BNView *v) { return v->text && v->text->head.selectable; }

BOOL bn_press(BNView *v) {
    if (!pressable(v) || !bn_enabled(v) || !bn_reached(v)) return NO;
    bn_say(v, (BnEvent){.kind = BN_EV_PRESS, .a = 1});
    return YES;
}

BOOL bn_press_link(BNView *v, NSString *link) {
    __block BOOL done = NO;
    [v->text eachLink:^(NSString *l, NSString *words) { (void)words; if ([l isEqual:link]) done = YES; }];
    if (done) bn_say(v, (BnEvent){.kind = BN_EV_LINK, .text = link.UTF8String});
    return done;
}

BOOL bn_open_context(BNView *v) {
    while (v && !(v->wants & BN_WANTS_CONTEXT)) v = bn_parent(v);
    if (!v) return NO;
    bn_say(v, (BnEvent){.kind = BN_EV_CONTEXT, .a = bn_is_rtl() ? v.bounds.size.width : 0, .b = v.bounds.size.height});
    return YES;
}

/* ---- choosing words ---- */

static __weak BNView *picked; /* the text in which words are selected */

static void select_in(BNView *v, NSRange r) {
    BNView *was = picked;
    if (was && was != v) { was->selected = NSMakeRange(0, 0); bn_view_change(was, YES); }
    picked = r.length ? v : nil;
    if (!v || NSEqualRanges(v->selected, r)) return;
    v->selected = r;
    bn_view_change(v, YES);
}

NSString *bn_word(NSString *s) { return [[NSBundle bundleForClass:[UIView class]] localizedStringForKey:s value:s table:nil]; }

/* ---- fingers ---- */

/* What one finger does from its way down to its way up. */
@interface BNFinger : NSObject {
@public
    __weak BNView *hit, *press, *drag, *context, *words, *linked, *focus, *widget;
    NSString *link;
    CGPoint start, at;
    BOOL waits;    /* the press is not shown yet, as this may become a scroll */
    BOOL moved, picks, mouse;
    BOOL spent;    /* it only closed an overlay, or stopped what was rolling */
    NSUInteger anchor;
    NSInteger clicks;
    uint32_t mods;
    NSTimer *late, *menu;
}
@end
@implementation BNFinger
@end

static NSMapTable<UITouch *, BNFinger *> *fingers;

static NSTimer *after(double seconds, void (^act)(void)) {
    NSTimer *t = [NSTimer timerWithTimeInterval:seconds repeats:NO block:^(NSTimer *own) { (void)own; act(); }];
    [NSRunLoop.mainRunLoop addTimer:t forMode:NSRunLoopCommonModes];
    return t;
}

/* Ends whatever the finger did without doing it. */
static void give_up(BNFinger *f) {
    [f->late invalidate];
    [f->menu invalidate];
    BNView *d = f->drag, *p = f->press;
    f->press = f->drag = f->context = f->words = f->linked = f->focus = nil;
    if (d) push_pointer(d, 3, f->at, f->mods, 1);
    if (p) bn_set_pressed(p, NO);
}

/* Whether the app draws the text that is typed into the node. */
static BOOL types(BNView *v) { return v && v->wants & BN_WANTS_TEXT && !v->edit; }

static void long_pressed(BNFinger *f) {
    BNView *v = f->context, *w = f->words, *to = f->focus;
    CGPoint p = f->at;
    /* Whichever is nearer to what was touched. */
    if (v && (!w || !is_inside(v, w))) w = w && is_inside(w, v) && w != v ? w : nil;
    if (!v && !w && !types(to)) return;
    give_up(f);
    f->spent = YES;
    bn_haptic(BN_TAP_MEDIUM);
    if (w) {
        f->words = w;
        f->picks = YES;
        f->anchor = [w->text indexAt:in_text(w, p)];
        select_in(w, [w->text wordAt:f->anchor clicks:2]);
        bn_view_flush();
        return;
    }
    if (!v) { if (bn_focus(to)) bn_show_menu(p); return; }
    CGPoint at = [v convertPoint:p fromView:bn_stage];
    bn_say(v, (BnEvent){.kind = BN_EV_CONTEXT, .a = at.x, .b = at.y});
}

static void read_mods(BNFinger *f, UIEvent *e) { f->mods = mods_of(e.modifierFlags); }

static void finger_down(BNFinger *f, UITouch *t, UIEvent *e) {
    CGPoint p = [t locationInView:bn_stage];
    f->start = f->at = p;
    f->clicks = (NSInteger)t.tapCount;
    f->mouse = t.type == UITouchTypeIndirectPointer;
    read_mods(f, e);
    bn_by_keys = NO;
    bn_choice_ends();
    bn_haptics_ready();
    BNView *hit = bn_hit(p);
    f->hit = hit;
    if (picked && hit != picked) select_in(nil, NSMakeRange(0, 0));
    if (outside(hit, YES)) { f->spent = YES; return; }
    if (!hit) return;
    BOOL scrolls = NO;
    for (BNView *s = hit; s; s = bn_parent(s)) {
        if (!s->holder) continue;
        BNScroll *a = (BNScroll *)s->inner;
        if (fabs(a->caught - t.timestamp) < 0.05) { f->spent = YES; return; }
        if (s->holder.bounds.size.height > a.bounds.size.height || s->holder.bounds.size.width > a.bounds.size.width) scrolls = YES;
    }
    BOOL off = NO, taken = NO;
    for (BNView *v = hit; v; v = bn_parent(v)) {
        if (v->wants & BN_DISABLED) {
            /* What is disabled keeps the touch from what is around it. */
            off = YES;
            f->press = f->drag = f->context = f->words = f->linked = f->focus = f->widget = nil;
        }
        if (off) continue;
        if (!f->context && v->wants & BN_WANTS_CONTEXT && !v->edit) f->context = v;
        if (!f->focus && v->wants & BN_FOCUSABLE && !v->inner) f->focus = v;
        if (taken) continue;
        if (v->inner && !v->holder) { f->widget = v; taken = YES; continue; }
        f->link = v->text ? [v->text linkAt:in_text(v, p)] : nil;
        if (f->link) f->linked = v;
        else {
            if (pressable(v)) f->press = v;
            if (v->wants & BN_WANTS_POINTER) f->drag = v;
            if (selectable(v) && !f->press && !f->drag) f->words = v;
        }
        taken = f->linked || f->press || f->drag || f->words;
    }
    if (off) { f->spent = YES; return; }
    if (e.buttonMask & UIEventButtonMaskSecondary) {
        BNView *v = f->context;
        give_up(f);
        f->spent = YES;
        CGPoint at = [v convertPoint:p fromView:bn_stage];
        if (v) bn_say(v, (BnEvent){.kind = BN_EV_CONTEXT, .a = at.x, .b = at.y});
        return;
    }
    /* A finger that presses a button leaves the focus, and with it the keyboard, where it is. One in a
     * text wants to type. */
    BNView *to = f->focus, *in = f->press;
    if (in && !f->mouse && !(types(to) && (in == to || !is_inside(in, to)))) f->focus = nil;
    if (f->drag) push_pointer(f->drag, 0, p, f->mods, f->clicks);
    __weak BNFinger *me = f;
    if (f->press) {
        f->waits = scrolls && !f->mouse && !f->drag;
        if (!f->waits) bn_set_pressed(f->press, YES);
        else f->late = after(PRESS_DELAY, ^{
            BNFinger *f = me;
            if (!f) return;
            f->waits = NO;
            if (f->press) bn_set_pressed(f->press, YES);
        });
    }
    if ((f->context || f->words || types(f->focus)) && !f->widget) f->menu = after(LONG_PRESS, ^{ BNFinger *f = me; if (f) long_pressed(f); });
}

static BOOL over(BNFinger *f, BNView *v) { return contains(v, [v convertPoint:f->at fromView:bn_stage], f->mouse ? 0 : SLIP); }

static void finger_moved(BNFinger *f, UITouch *t, UIEvent *e) {
    f->at = [t locationInView:bn_stage];
    read_mods(f, e);
    if (!f->moved && hypot(f->at.x - f->start.x, f->at.y - f->start.y) > STEADY) {
        f->moved = YES;
        [f->menu invalidate];
    }
    BNView *w = f->words;
    if (f->picks && w) {
        NSUInteger to = [w->text indexAt:in_text(w, f->at)];
        select_in(w, NSUnionRange([w->text wordAt:f->anchor clicks:2], [w->text wordAt:to clicks:2]));
        bn_view_flush();
        return;
    }
    if (f->drag) push_pointer(f->drag, 1, f->at, f->mods, 1);
    if (f->press && !f->waits) bn_set_pressed(f->press, over(f, f->press));
}

static void finger_up(BNFinger *f, UITouch *t, UIEvent *e) {
    f->at = [t locationInView:bn_stage];
    read_mods(f, e);
    [f->late invalidate];
    [f->menu invalidate];
    if (f->picks) {
        BNView *w = f->words;
        if (w && w->selected.length) bn_show_menu(f->at);
        return;
    }
    if (f->spent) return;
    BNView *d = f->drag, *p = f->press, *l = f->linked;
    if (d) push_pointer(d, 2, f->at, f->mods, 1);
    if (p) {
        BOOL done = over(f, p);
        /* A quick tap is over before it was shown. */
        if (done) bn_set_pressed(p, YES);
        bn_set_pressed(p, NO);
        if (done && pressable(p) && bn_enabled(p)) bn_say(p, (BnEvent){.kind = BN_EV_PRESS, .a = (double)MAX(f->clicks, 1), .mods = f->mods});
    }
    /* A link opens where the finger is let go, if that is still on it. */
    if (l && bn_enabled(l) && [f->link isEqual:[l->text linkAt:in_text(l, f->at)]]) bn_press_link(l, f->link);
    if (f->moved && !d) return;
    BNView *hit = f->hit, *widget = f->widget, *typing = bn_focused();
    if (f->focus) bn_focus(f->focus);
    /* Between a field and its border. */
    else if (widget && widget->edit) bn_focus(widget);
    /* A tap on nothing puts the keyboard away. */
    else if (hit && !p && !d && !l && !widget && typing && (typing->edit || typing->typer)) bn_blur();
}

/* ---- the recognizer that watches ---- */

@interface BNTouches : UIGestureRecognizer
@end
@implementation BNTouches
- (BOOL)canPreventGestureRecognizer:(UIGestureRecognizer *)g { (void)g; return NO; }
- (BOOL)canBePreventedByGestureRecognizer:(UIGestureRecognizer *)g { (void)g; return NO; }
- (void)touchesBegan:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)e {
    for (UITouch *t in touches) {
        BNFinger *f = [BNFinger new];
        [fingers setObject:f forKey:t];
        finger_down(f, t, e);
    }
}
- (void)touchesMoved:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)e {
    for (UITouch *t in touches) {
        BNFinger *f = [fingers objectForKey:t];
        if (f && (!f->spent || f->picks)) finger_moved(f, t, e);
    }
}
- (void)done:(NSSet<UITouch *> *)touches {
    for (UITouch *t in touches) [fingers removeObjectForKey:t];
    /* It never takes a touch for itself: it starts anew. */
    if (!fingers.count) self.state = UIGestureRecognizerStateFailed;
    bn_hover_again();
}
- (void)touchesEnded:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)e {
    for (UITouch *t in touches) {
        BNFinger *f = [fingers objectForKey:t];
        if (f) finger_up(f, t, e);
    }
    [self done:touches];
}
- (void)touchesCancelled:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)e {
    (void)e;
    for (UITouch *t in touches) {
        BNFinger *f = [fingers objectForKey:t];
        if (f) give_up(f);
    }
    [self done:touches];
}
@end

void bn_let_go(void) {
    for (BNFinger *f in fingers.objectEnumerator.allObjects) { give_up(f); f->spent = YES; }
    bn_let_keys_go();
}

void bn_scroll_takes(BNView *scroll) {
    for (BNFinger *f in fingers.objectEnumerator.allObjects) {
        if (!is_inside(f->hit, scroll)) continue;
        give_up(f);
        f->spent = YES;
    }
}

BOOL bn_drags(BNView *scroll) {
    for (BNFinger *f in fingers.objectEnumerator) if ((f->drag && is_inside(f->drag, scroll)) || f->picks) return YES;
    return NO;
}

/* ---- a pointer that rests over something ---- */

static NSArray<BNView *> *under; /* from the page to the node under the pointer */
static BOOL pointer_in, stale;
static CGPoint pointer_at;

static void hover_at(CGPoint p, BOOL in) {
    NSMutableArray<BNView *> *now = [NSMutableArray array];
    for (BNView *v = in ? usable(bn_hit(p)) : nil; v; v = bn_parent(v)) [now insertObject:v atIndex:0];
    for (BNView *v in under.reverseObjectEnumerator) if (![now containsObject:v]) set_hovered(v, NO);
    for (BNView *v in now) set_hovered(v, YES);
    under = now;
}

void bn_hover_again(void) { stale = YES; }

void bn_settle(void) {
    if (!stale) return;
    stale = NO;
    if (pointer_in) hover_at(pointer_at, YES);
}

/* ---- drops ---- */

static __weak BNView *drop_on;

static void drag_over(BNView *v) {
    BNView *was = drop_on;
    if (was == v) return;
    if (was) bn_say(was, (BnEvent){.kind = BN_EV_DRAG_OVER});
    if (v) bn_say(v, (BnEvent){.kind = BN_EV_DRAG_OVER, .a = 1});
    drop_on = v;
}

static BNView *drop_target(CGPoint p) {
    BNView *v = usable(bn_hit(p));
    while (v && !(v->wants & BN_WANTS_DROP)) v = bn_parent(v);
    return v;
}

/* A file that is dropped is there only until the call returns, so the app gets one of its own. */
static NSURL *keep_file(NSURL *from) {
    NSURL *dir = [[NSURL fileURLWithPath:NSTemporaryDirectory()] URLByAppendingPathComponent:NSUUID.UUID.UUIDString];
    NSURL *to = [dir URLByAppendingPathComponent:from.lastPathComponent];
    NSFileManager *files = NSFileManager.defaultManager;
    if (![files createDirectoryAtURL:dir withIntermediateDirectories:YES attributes:nil error:NULL]) return nil;
    return [files copyItemAtURL:from toURL:to error:NULL] ? to : nil;
}

static BOOL has_name(id<UIDropSession> s) {
    for (UIDragItem *i in s.items) if (i.itemProvider.suggestedName.length) return YES;
    return NO;
}
static BOOL is_text(id<UIDropSession> s) { return !has_name(s) && [s canLoadObjectsOfClass:[NSString class]]; }

static void drop(BNView *v, id<UIDropSession> s) {
    CGPoint p = [v convertPoint:[s locationInView:bn_stage] fromView:bn_stage];
    __weak BNView *to = v;
    if (is_text(s)) {
        [s loadObjectsOfClass:[NSString class] completion:^(NSArray *all) {
            if (all.count) bn_say(to, (BnEvent){.kind = BN_EV_DROP_TEXT, .a = p.x, .b = p.y, .text = [all componentsJoinedByString:@"\n"].UTF8String});
        }];
        return;
    }
    /* A link: files have a name. */
    if (!has_name(s) && [s canLoadObjectsOfClass:[NSURL class]]) {
        [s loadObjectsOfClass:[NSURL class] completion:^(NSArray *all) {
            NSMutableArray<NSString *> *links = [NSMutableArray array];
            for (NSURL *u in all) if (u.absoluteString.length) [links addObject:u.absoluteString];
            if (links.count) bn_say(to, (BnEvent){.kind = BN_EV_DROP_TEXT, .a = p.x, .b = p.y, .text = [links componentsJoinedByString:@"\n"].UTF8String});
        }];
        return;
    }
    dispatch_group_t group = dispatch_group_create();
    NSMutableDictionary<NSNumber *, NSString *> *paths = [NSMutableDictionary dictionary];
    NSUInteger n = s.items.count;
    for (NSUInteger i = 0; i < n; i++) {
        dispatch_group_enter(group);
        [s.items[i].itemProvider loadFileRepresentationForTypeIdentifier:UTTypeData.identifier completionHandler:^(NSURL *url, NSError *error) {
            (void)error;
            NSString *path = url ? keep_file(url).path : nil;
            dispatch_async(dispatch_get_main_queue(), ^{
                if (path) paths[@(i)] = path;
                dispatch_group_leave(group);
            });
        }];
    }
    dispatch_group_notify(group, dispatch_get_main_queue(), ^{
        NSMutableArray<NSString *> *all = [NSMutableArray array];
        for (NSUInteger i = 0; i < n; i++) if (paths[@(i)]) [all addObject:paths[@(i)]];
        /* A name may hold a line break but never this. */
        if (all.count) bn_say(to, (BnEvent){.kind = BN_EV_DROP_FILES, .a = p.x, .b = p.y, .text = [all componentsJoinedByString:@"\x1f"].UTF8String});
    });
}

/* ---- the stage ---- */

static BOOL backs; /* the app has something to go back to; it says so once, whatever stage there is */

@interface BNStage () <UIGestureRecognizerDelegate, UIDropInteractionDelegate, UIEditMenuInteractionDelegate>
@end

@implementation BNStage {
    CGSize _size;
@public
    UIEditMenuInteraction *_menus;
    UIPanGestureRecognizer *_wheel;
    UIScreenEdgePanGestureRecognizer *_back[2]; /* from the left and from the right */
    CGPoint _turned;
    __weak BNView *_wheel_on;
}

/* ---- its size ---- */

- (void)layoutSubviews {
    [super layoutSubviews];
    CGSize s = self.bounds.size;
    if (CGSizeEqualToSize(s, _size)) return;
    _size = s;
    bn_look_again(nil);
    bn_push_env();
    /* Now, so that nothing of the old size is seen, and what moves goes along with a rotation. */
    BOOL was = bn_following;
    bn_following = was || UIView.inheritedAnimationDuration > 0;
    bn_run();
    bn_following = was;
}
- (void)safeAreaInsetsDidChange { [super safeAreaInsetsDidChange]; bn_push_env(); }
- (void)didMoveToWindow { [super didMoveToWindow]; bn_push_env(); }

/* ---- what is touched ---- */

- (UIView *)hitTest:(CGPoint)p withEvent:(UIEvent *)e {
    if (self.isHidden || !self.userInteractionEnabled || ![self pointInside:p withEvent:e]) return nil;
    BNView *v = bn_hit(p);
    /* Before UIKit stops what is rolling. */
    if (e.type == UIEventTypeTouches) {
        for (BNView *s = v; s; s = bn_parent(s)) {
            BNScroll *a = s->holder ? (BNScroll *)s->inner : nil;
            if (a.isDecelerating) a->caught = e.timestamp;
        }
    }
    if (!v || outside(v, NO)) return self;
    /* The gestures of a scroll view hear of what is inside it. */
    if (v->holder) return v->holder;
    if (v->inner && bn_enabled(v)) return [v->inner hitTest:[v->inner convertPoint:p fromView:self] withEvent:e] ?: v;
    return v;
}

- (void)hover:(UIHoverGestureRecognizer *)g {
    pointer_at = [g locationInView:self];
    pointer_in = g.state == UIGestureRecognizerStateBegan || g.state == UIGestureRecognizerStateChanged;
    hover_at(pointer_at, pointer_in);
    if (!pointer_in) return;
    for (BNView *v in under.reverseObjectEnumerator) if (v->wants & BN_WANTS_POINTER) push_pointer(v, 4, pointer_at, mods_of(g.modifierFlags), 1);
}

/* ---- the wheel, for nodes that turn it into something else than scrolling ---- */

- (BNView *)wheelAt:(CGPoint)p {
    BNView *v = usable(bn_hit(p));
    while (v && !(v->wants & BN_WANTS_WHEEL)) {
        if (v->holder) return nil; /* this one is nearer */
        v = bn_parent(v);
    }
    return v;
}
- (void)turned:(UIPanGestureRecognizer *)g {
    if (g.state == UIGestureRecognizerStateBegan) { _wheel_on = [self wheelAt:[g locationInView:self]]; _turned = CGPointZero; }
    CGPoint now = [g translationInView:self];
    double dx = _turned.x - now.x, dy = _turned.y - now.y;
    _turned = now;
    BNView *v = _wheel_on;
    if (v && (dx != 0 || dy != 0)) bn_say(v, (BnEvent){.kind = BN_EV_WHEEL, .a = dx, .b = dy, .c = 1, .mods = mods_of(g.modifierFlags)});
}
- (BOOL)gestureRecognizerShouldBegin:(UIGestureRecognizer *)g {
    if (g == _back[0] || g == _back[1]) return backs && g == _back[bn_is_rtl()];
    return g != _wheel || [self wheelAt:[g locationInView:self]] != nil;
}
/* A view that scrolls waits until it is clear that nobody else takes the wheel, or goes back. */
- (BOOL)gestureRecognizer:(UIGestureRecognizer *)g shouldBeRequiredToFailByGestureRecognizer:(UIGestureRecognizer *)other {
    return (g == _wheel || (backs && g == _back[bn_is_rtl()])) && [other.view isKindOfClass:[BNScroll class]];
}

/* ---- going back ---- */

- (void)goesBack:(UIScreenEdgePanGestureRecognizer *)g {
    BOOL right = g == _back[1];
    double wide = MAX(self.bounds.size.width, 1), way = [g translationInView:self].x * (right ? -1 : 1), fast = [g velocityInView:self].x * (right ? -1 : 1);
    uint32_t phase;
    switch (g.state) {
    case UIGestureRecognizerStateBegan:
        /* What else the finger was about to do ends here. */
        bn_let_go();
        phase = BN_BACK_START;
        break;
    case UIGestureRecognizerStateChanged: phase = BN_BACK_MOVE; break;
    /* Past the middle, or thrown there; a finger that goes the other way at the end has changed its mind. */
    case UIGestureRecognizerStateEnded: phase = fast > 300 || (way > wide / 2 && fast > -300) ? BN_BACK_COMMIT : BN_BACK_CANCEL; break;
    case UIGestureRecognizerStateCancelled: phase = BN_BACK_CANCEL; break;
    default: return;
    }
    bn_push((BnEvent){.kind = BN_EV_BACK, .a = MAX(0, MIN(way / wide, 1)), .b = right ? 2 : 1, .code = phase});
}

/* ---- drops ---- */

- (BOOL)dropInteraction:(UIDropInteraction *)i canHandleSession:(id<UIDropSession>)s {
    (void)i;
    return [s hasItemsConformingToTypeIdentifiers:@[UTTypeData.identifier]] || [s canLoadObjectsOfClass:[NSString class]] || [s canLoadObjectsOfClass:[NSURL class]];
}
- (UIDropProposal *)dropInteraction:(UIDropInteraction *)i sessionDidUpdate:(id<UIDropSession>)s {
    (void)i;
    BNView *v = drop_target([s locationInView:self]);
    drag_over(v);
    return [[UIDropProposal alloc] initWithDropOperation:v ? UIDropOperationCopy : UIDropOperationCancel];
}
- (void)dropInteraction:(UIDropInteraction *)i sessionDidExit:(id<UIDropSession>)s { (void)i, (void)s; drag_over(nil); }
- (void)dropInteraction:(UIDropInteraction *)i sessionDidEnd:(id<UIDropSession>)s { (void)i, (void)s; drag_over(nil); }
- (void)dropInteraction:(UIDropInteraction *)i performDrop:(id<UIDropSession>)s {
    (void)i;
    BNView *v = drop_target([s locationInView:self]);
    drag_over(nil);
    if (v) drop(v, s);
}

/* ---- the edit menu ---- */

- (UIMenu *)editMenuInteraction:(UIEditMenuInteraction *)i menuForConfiguration:(UIEditMenuConfiguration *)c suggestedActions:(NSArray<UIMenuElement *> *)s {
    (void)i, (void)c;
    /* UIKit asks the one that hears the keys what it can do. */
    if (!picked) return [UIMenu menuWithChildren:s];
    UIAction *copy = [UIAction actionWithTitle:bn_word(@"Copy") image:nil identifier:nil handler:^(UIAction *a) { [bn_stage copy:a]; }];
    UIAction *all = [UIAction actionWithTitle:bn_word(@"Select All") image:nil identifier:nil handler:^(UIAction *a) { [bn_stage selectAll:a]; }];
    return [UIMenu menuWithChildren:@[copy, all]];
}
- (BOOL)canPerformAction:(SEL)a withSender:(id)sender {
    if (a == @selector(copy:)) return picked != nil;
    if (a == @selector(selectAll:)) return picked != nil;
    return [super canPerformAction:a withSender:sender];
}
- (void)copy:(id)sender {
    (void)sender;
    BNView *v = picked;
    if (v && v->selected.length) bn_copy([v->text.shown substringWithRange:v->selected]);
}
- (void)selectAll:(id)sender {
    (void)sender;
    BNView *v = picked;
    if (!v) return;
    select_in(v, NSMakeRange(0, v->text.shown.length));
    bn_view_flush();
    CGRect r = bn_on_stage(v);
    bn_show_menu(CGPointMake(CGRectGetMidX(r), CGRectGetMinY(r)));
}

/* ---- keys: see uikit_keys.m ---- */

- (BOOL)canBecomeFirstResponder { return YES; }
- (void)pressesBegan:(NSSet<UIPress *> *)presses withEvent:(UIPressesEvent *)e { if (!bn_presses(presses, YES, nil)) [super pressesBegan:presses withEvent:e]; }
- (void)pressesEnded:(NSSet<UIPress *> *)presses withEvent:(UIPressesEvent *)e { if (!bn_presses(presses, NO, nil)) [super pressesEnded:presses withEvent:e]; }
- (void)pressesCancelled:(NSSet<UIPress *> *)presses withEvent:(UIPressesEvent *)e { bn_let_keys_go(); [super pressesCancelled:presses withEvent:e]; }
- (NSArray<UIKeyCommand *> *)keyCommands { return bn_tab_commands(); }
- (void)tab:(UIKeyCommand *)k { bn_tab(k); }
@end

void bn_show_menu(CGPoint p) {
    [((BNStage *)bn_stage)->_menus presentEditMenuWithConfiguration:[UIEditMenuConfiguration configurationWithIdentifier:nil sourcePoint:p]];
}

void bn_want_back(BOOL on) {
    backs = on;
    for (int i = 0; i < 2 && bn_stage; i++) ((BNStage *)bn_stage)->_back[i].enabled = on;
}

BOOL bn_wants_back(void) { return backs; }

BOOL bn_go_back(void) {
    if (!bn_stage || !backs) return NO;
    bn_push((BnEvent){.kind = BN_EV_BACK, .a = 1, .code = BN_BACK_COMMIT});
    return YES;
}

void bn_attach_touch(BNStage *stage) {
    fingers = [NSMapTable strongToStrongObjectsMapTable];
    under = nil;
    pointer_in = NO;
    BNTouches *watch = [BNTouches new];
    watch.cancelsTouchesInView = NO;
    watch.delaysTouchesEnded = NO;
    [stage addGestureRecognizer:watch];
    [stage addGestureRecognizer:[[UIHoverGestureRecognizer alloc] initWithTarget:stage action:@selector(hover:)]];
    UIPanGestureRecognizer *wheel = [[UIPanGestureRecognizer alloc] initWithTarget:stage action:@selector(turned:)];
    wheel.allowedScrollTypesMask = UIScrollTypeMaskAll;
    wheel.allowedTouchTypes = @[]; /* no fingers */
    wheel.delegate = stage;
    stage->_wheel = wheel;
    [stage addGestureRecognizer:wheel];
    for (int i = 0; i < 2; i++) {
        UIScreenEdgePanGestureRecognizer *edge = [[UIScreenEdgePanGestureRecognizer alloc] initWithTarget:stage action:@selector(goesBack:)];
        edge.edges = i ? UIRectEdgeRight : UIRectEdgeLeft;
        edge.delegate = stage;
        edge.enabled = backs;
        stage->_back[i] = edge;
        [stage addGestureRecognizer:edge];
    }
    [stage addInteraction:[[UIDropInteraction alloc] initWithDelegate:stage]];
    stage->_menus = [[UIEditMenuInteraction alloc] initWithDelegate:stage];
    [stage addInteraction:stage->_menus];
}

/* ---- views that go ---- */

void bn_forget(BNView *v) {
    for (BNFinger *f in fingers.objectEnumerator) {
        if (f->press == v) { [f->late invalidate]; f->press = nil; }
        if (f->drag == v) f->drag = nil;
        if (f->context == v) f->context = nil;
        if (f->words == v) f->words = nil;
        if (f->linked == v) f->linked = nil;
        if (f->focus == v) f->focus = nil;
        if (f->widget == v) f->widget = nil;
    }
    if (picked == v) picked = nil;
    if (drop_on == v) drop_on = nil;
    if ([under containsObject:v]) {
        NSMutableArray *rest = [under mutableCopy];
        [rest removeObject:v];
        under = rest;
    }
    stale = YES;
}

/* The core forgets what a view no longer wants to hear of, so nobody waits for its end. */
void bn_unwanted(BNView *v) {
    BOOL on = bn_enabled(v);
    uint32_t told = on ? v->wants : 0;
    if (!(told & BN_WANTS_HOVER)) v->hovered = NO;
    if (!(told & BN_WANTS_ACTIVE)) v->active = NO;
    for (BNFinger *f in fingers.objectEnumerator) {
        if (f->press == v && !(told & BN_WANTS_PRESS)) f->press = nil;
        if (f->drag == v && !(told & BN_WANTS_POINTER)) f->drag = nil;
        if (f->context == v && !(told & BN_WANTS_CONTEXT)) f->context = nil;
    }
    if (!on) bn_drop_focus(v);
    else if (bn_focused() == v && !v->edit && !(v->wants & BN_FOCUSABLE)) bn_blur();
}
