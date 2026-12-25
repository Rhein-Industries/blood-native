// Ported from nsh crates/nsh-platform-ios/src/{touch,press,interaction,target,text_selection}.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
/* Fingers, pointers and overlays. UIKit looks for views inside of their parents only, so the
 * stage finds the node under a finger itself. One gesture recognizer watches all fingers without ever
 * standing in the way of UIKit's own, and gives up what a finger does once a scroll view takes it. The core makes
 * drags and pinches of what it is told, so a second one holds scroll views back until it has said whose a finger is. */
#import "uikit_host.h"
#import <UIKit/UIGestureRecognizerSubclass.h>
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

/* `contains` for a view that takes presses beyond its edges. */
static BOOL reaches(BNView *v, CGPoint local, double more) {
    const BnSides *s = &v->touch.slop;
    CGSize z = v.bounds.size;
    return local.x >= -s->left - more && local.y >= -s->top - more && local.x < z.width + s->right + more && local.y < z.height + s->bottom + more;
}

/* The node at `p`, a point on the stage. Children may reach out of `v` unless it clips them. A
 * disabled node is there as well: what is behind it is not meant. `open` says whether what is around it lets it be
 * pointed at, which one with BN_FINDS_ALL does not mind. */
static BNView *hit_in(BNView *v, CGPoint p, BOOL open) {
    if (v.isHidden) return nil;
    open = v->touch.finds == BN_FINDS_ALL || (open && !v->look.inert && !(v->wants & BN_NO_POINTER));
    CGPoint local = [v convertPoint:p fromView:bn_stage];
    if (!v->wrap || contains(v, local, 0)) {
        for (BNView *c in bn_children(v).reverseObjectEnumerator) {
            BNView *found = hit_in(c, p, open && v->touch.finds != BN_FINDS_ITSELF);
            if (found) return found;
        }
    }
    return open && v->touch.finds != BN_FINDS_INSIDE && reaches(v, local, 0) ? v : nil;
}

static BOOL is_modal(BNView *v) { return v->layer_no > 0 && v->wants & BN_MODAL; }

BNView *bn_hit(CGPoint p) {
    for (BNView *c in bn_children(bn_stage).reverseObjectEnumerator) {
        BNView *found = hit_in(c, p, YES);
        if (found || is_modal(c)) return found;
    }
    return nil;
}

BNView *bn_usable(BNView *v) {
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

uint32_t bn_mods(UIKeyModifierFlags f) {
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

NSString *bn_place(CGPoint p) { return [NSString stringWithFormat:@"%.10g\x1f%.10g", p.x, p.y]; }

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

BNView *bn_picked(void) { return picked; }

NSString *bn_word(NSString *s) { return [[NSBundle bundleForClass:[UIView class]] localizedStringForKey:s value:s table:nil]; }

/* ---- fingers ---- */

/* What one finger does from its way down to its way up, or the pointer while a button is down. */
@interface BNFinger : NSObject {
@public
    __weak BNView *hit, *press, *context, *words, *linked, *focus, *widget;
    __weak BNView *hears;  /* is told of each step ... */
    __weak BNView *alone;  /* ... and has the finger for good, if it is this one */
    __weak BNView *owner;  /* the app has given it to this one */
    BOOL told;     /* the app knows that it is down */
    BOOL asks;     /* the app has yet to say whether anything may scroll with it */
    BOOL taken;    /* it belongs to one node, and no scroll view has to do with it */
    uint32_t number, button, held;
    uint8_t points; /* BN_POINTS_* */
    double pressure;
    CGPoint leans;
    NSString *link;
    CGPoint start, at;
    BOOL waits;    /* the press is not shown yet, as this may become a scroll */
    BOOL moved, picks, mouse;
    BOOL spent;    /* it only closed an overlay, stopped what was rolling, or went to somebody else */
    BOOL quiet;    /* holding it opens no menu, as the app does something else then */
    BOOL dismisses; /* a tap puts the keyboard away and does nothing else */
    BOOL stays;    /* a tap leaves the keyboard on the screen */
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

/* Tells of a finger. One whose node is gone is told of to the whole page: the core knows whose it was. */
static void say_finger(BNFinger *f, uint32_t phase, BOOL apart) {
    if (!f->told && phase != BN_POINTER_DOWN) return;
    BNView *v = f->hears;
    CGPoint at = v ? [v convertPoint:f->at fromView:bn_stage] : f->at;
    NSString *text = [NSString stringWithFormat:@"%@\x1f%.6g\x1f%.6g\x1f%.6g", bn_place(f->at), f->pressure, f->leans.x, f->leans.y];
    BnEvent e = {.kind = BN_EV_POINTER, .id = 1, .a = at.x, .b = at.y, .c = (double)(phase == BN_POINTER_DOWN ? MAX(f->clicks, 1) : 1), .d = f->number, .mods = f->mods,
        .code = phase | f->button << 8 | (uint32_t)f->points << 16 | (f->held & 0xff) << 24, .text = text.UTF8String, .apart = apart};
    if (v) bn_say(v, e); else bn_push(e);
    f->told = phase == BN_POINTER_DOWN || phase == BN_POINTER_MOVE;
}

/* Ends what the finger was about to do without doing it, but for what the app makes of its steps. */
static void drop_rest(BNFinger *f) {
    [f->late invalidate];
    [f->menu invalidate];
    BNView *p = f->press;
    f->press = f->context = f->words = f->linked = f->focus = nil;
    f->dismisses = NO;
    if (p) bn_set_pressed(p, NO);
}

/* Ends all of it. */
static void give_up(BNFinger *f) {
    drop_rest(f);
    say_finger(f, BN_POINTER_CANCEL, NO);
    f->hears = f->alone = nil;
    f->asks = NO;
}

/* Whether the app draws the text that is typed into the node. */
static BOOL types(BNView *v) { return v && v->wants & BN_WANTS_TEXT && !v->edit; }

static void long_pressed(BNFinger *f) {
    BNView *v = f->quiet ? nil : f->context, *w = f->words, *to = f->focus;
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

/* How far a pencil leans to the right and towards the user, in degrees, by how high its end is over the glass and where it
 * points to. */
static CGPoint leaning(double altitude, double azimuth) {
    double t = tan(altitude);
    return isfinite(t) && t > 0 ? CGPointMake(atan(cos(azimuth) / t) * 180 / M_PI, atan(sin(azimuth) / t) * 180 / M_PI) : CGPointZero;
}

static void read_place(BNFinger *f, UITouch *t) {
    f->at = [t locationInView:bn_stage];
    /* Hardly any screen feels how hard it is pressed. */
    f->pressure = t.maximumPossibleForce > 0 ? MAX(0, MIN(t.force / t.maximumPossibleForce, 1)) : 0.5;
    if (f->points == BN_POINTS_PEN) f->leans = leaning(t.altitudeAngle, [t azimuthAngleInView:bn_stage]);
}

static void read_mods(BNFinger *f, UIEvent *e) { f->mods = bn_mods(e.modifierFlags); }

/* UIKit counts the main button, the secondary one, and then the others. */
static uint32_t button_in(UIEventButtonMask m) {
    for (uint32_t i = 0; i < 8; i++) if ((uint32_t)m >> i & 1) return i == 1 ? 2 : i == 2 ? 1 : i;
    return 0;
}
static uint32_t buttons_in(UIEventButtonMask m) { uint32_t b = (uint32_t)m; return (b & ~6u) | (b & 2) << 1 | (b & 4) >> 1; }

/* Whether scroll views have to wait for what the app says of a finger that goes down on `v`. */
static BOOL is_asked_about(BNView *v) {
    for (; v; v = bn_parent(v)) {
        if (!(v->wants & BN_WANTS_POINTER)) continue;
        if (!v->shares || v->touch.ways) return YES;
    }
    return NO;
}

/* Whether somebody types with the keyboard on the screen, and a finger on `hit` is neither for that text nor for another one. */
static BOOL is_beside_text(BNView *hit) {
    BNView *v = bn_keyboard() > 0 ? bn_focused() : nil;
    if (!v || !(v->edit || v->typer)) return NO;
    for (BNView *at = hit; at; at = bn_parent(at)) if (at->edit || at->typer) return NO;
    return YES;
}

/* What the scroll view around `v` says of a tap while the keyboard is on the screen. */
static uint8_t tap_rule(BNView *v) {
    for (; v; v = bn_parent(v)) if (v->holder && v->scroll.tap_keyboard) return v->scroll.tap_keyboard;
    return 0;
}
enum { TAP_HIDES = 1, TAP_STAYS = 3 };

static void finger_down(BNFinger *f, UITouch *t, UIEvent *e) {
    static uint32_t count;
    f->mouse = t.type == UITouchTypeIndirectPointer;
    f->points = f->mouse ? BN_POINTS_MOUSE : t.type == UITouchTypePencil ? BN_POINTS_PEN : BN_POINTS_TOUCH;
    f->number = f->mouse ? 0 : ++count ?: ++count;
    f->button = f->mouse ? button_in(e.buttonMask) : 0;
    f->held = f->mouse ? buttons_in(e.buttonMask) : 1;
    read_place(f, t);
    CGPoint p = f->start = f->at;
    f->clicks = (NSInteger)t.tapCount;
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
        if (a.contentSize.height > a.bounds.size.height || a.contentSize.width > a.bounds.size.width) scrolls = YES;
    }
    BOOL off = NO, taken = NO, holds = NO;
    for (BNView *v = hit; v; v = bn_parent(v)) {
        if (v->wants & BN_DISABLED) {
            /* What is disabled keeps the touch from what is around it. */
            off = YES;
            f->press = f->hears = f->alone = f->context = f->words = f->linked = f->focus = f->widget = nil;
        }
        if (off) continue;
        /* Holding a finger down means something of the app's there. */
        if (v->touch.long_ms > 0) { holds = YES; f->words = nil; }
        if (!f->context && v->wants & BN_WANTS_CONTEXT && !v->edit) { f->context = v; f->quiet = holds; }
        if (!f->focus && v->wants & BN_FOCUSABLE && !v->inner) f->focus = v;
        if (v->wants & BN_WANTS_POINTER) {
            if (!f->hears) f->hears = v;
            /* A control or a field in it has its own way with the finger. */
            if (!v->shares && !f->widget && !f->alone) f->alone = v;
        }
        if (taken) continue;
        if (v->inner && !v->holder) { f->widget = v; taken = YES; continue; }
        f->link = v->text ? [v->text linkAt:in_text(v, p)] : nil;
        if (f->link) f->linked = v;
        else {
            if (pressable(v)) f->press = v;
            if (selectable(v) && !holds && !f->press && !f->alone) f->words = v;
        }
        taken = f->linked || f->press || f->alone || f->words;
    }
    if (off) { f->spent = YES; return; }
    /* A slider follows the finger wherever it goes. */
    if (f->widget && f->widget->control == BN_SLIDER && f->widget->kind == BN_KIND_CONTROL) f->hears = f->alone = nil;
    f->asks = f->hears && !f->mouse && is_asked_about(f->hears);
    if (f->button) {
        /* The others press nothing. Those at the side are for the whole page if nobody there wants them. */
        BNView *v = f->context;
        drop_rest(f);
        f->spent = YES;
        f->asks = NO;
        if (f->hears || f->button >= 3) say_finger(f, BN_POINTER_DOWN, NO);
        CGPoint at = [v convertPoint:p fromView:bn_stage];
        if (v && f->button == 2) bn_say(v, (BnEvent){.kind = BN_EV_CONTEXT, .a = at.x, .b = at.y});
        return;
    }
    uint8_t rule = is_beside_text(hit) ? tap_rule(hit) : 0;
    f->stays = rule == TAP_STAYS;
    if (rule == TAP_HIDES) {
        f->dismisses = YES;
        f->press = f->linked = f->focus = f->widget = nil;
    }
    /* A finger that presses a button leaves the focus, and with it the keyboard, where it is. One in a
     * text wants to type. */
    BNView *to = f->focus, *in = f->press;
    if (in && !f->mouse && !(types(to) && (in == to || !is_inside(in, to)))) f->focus = nil;
    if (f->hears) say_finger(f, BN_POINTER_DOWN, NO);
    __weak BNFinger *me = f;
    if (f->press) {
        f->waits = scrolls && !f->mouse && !f->alone;
        if (!f->waits) bn_set_pressed(f->press, YES);
        else f->late = after(PRESS_DELAY, ^{
            BNFinger *f = me;
            if (!f) return;
            f->waits = NO;
            if (f->press) bn_set_pressed(f->press, YES);
        });
    }
    if (((f->context && !f->quiet) || f->words || types(f->focus)) && !f->widget) f->menu = after(LONG_PRESS, ^{ BNFinger *f = me; if (f) long_pressed(f); });
}

static BOOL over(BNFinger *f, BNView *v) { return reaches(v, [v convertPoint:f->at fromView:bn_stage], f->mouse ? 0 : SLIP); }

static uint8_t way_of(BNFinger *f) {
    double dx = f->at.x - f->start.x, dy = f->at.y - f->start.y;
    return fabs(dx) > fabs(dy) ? (dx < 0 ? BN_WAY_LEFT : BN_WAY_RIGHT) : dy < 0 ? BN_WAY_UP : BN_WAY_DOWN;
}

/* Whether something between the finger and the node that has it for good scrolls with it: that is nearer. */
static BOOL scrolls_inside(BNFinger *f) {
    uint8_t way = way_of(f);
    for (BNView *s = f->hit; s && s != f->alone; s = bn_parent(s)) if (bn_scrolls(s, way)) return YES;
    return NO;
}

/* Whether a finger that belongs to one node goes a way that the node leaves to what scrolls around it. */
static BOOL leaves(BNFinger *f) {
    BNView *v = f->alone;
    uint8_t way = way_of(f);
    if (!v || f->mouse || !(v->touch.leaves & way)) return NO;
    for (BNView *s = bn_parent(v); s; s = bn_parent(s)) if (bn_scrolls(s, way)) return YES;
    return NO;
}

/* Tells of all the places a pencil was at since the last time, for what is drawn with it. */
static void say_moved(BNFinger *f, UITouch *t, UIEvent *e) {
    if (f->points != BN_POINTS_PEN || !f->alone) { say_finger(f, BN_POINTER_MOVE, NO); return; }
    NSArray<UITouch *> *all = [e coalescedTouchesForTouch:t];
    for (NSUInteger i = 0; i + 1 < all.count; i++) { read_place(f, all[i]); say_finger(f, BN_POINTER_MOVE, YES); }
    read_place(f, t);
    say_finger(f, BN_POINTER_MOVE, YES);
}

static void finger_moved(BNFinger *f, UITouch *t, UIEvent *e) {
    read_place(f, t);
    read_mods(f, e);
    if (f->mouse) f->held = buttons_in(e.buttonMask);
    if (!f->moved && hypot(f->at.x - f->start.x, f->at.y - f->start.y) > STEADY) {
        f->moved = YES;
        [f->menu invalidate];
        if (leaves(f)) {
            say_finger(f, BN_POINTER_CANCEL, NO);
            f->hears = f->alone = nil;
            f->asks = NO;
        } else if (f->alone && !f->mouse) {
            f->taken = !scrolls_inside(f);
            f->asks = NO;
        }
    }
    say_moved(f, t, e);
    if (f->spent && !f->picks) return;
    BNView *w = f->words;
    if (f->picks && w) {
        NSUInteger to = [w->text indexAt:in_text(w, f->at)];
        select_in(w, NSUnionRange([w->text wordAt:f->anchor clicks:2], [w->text wordAt:to clicks:2]));
        bn_view_flush();
        return;
    }
    if (f->press && !f->waits) bn_set_pressed(f->press, over(f, f->press));
}

static void finger_up(BNFinger *f, UITouch *t, UIEvent *e) {
    read_place(f, t);
    read_mods(f, e);
    [f->late invalidate];
    [f->menu invalidate];
    if (f->mouse) f->held = 0; else f->held = 1;
    if (f->dismisses && !f->moved && !f->spent) {
        say_finger(f, BN_POINTER_CANCEL, NO);
        bn_blur();
        return;
    }
    BNView *d = f->alone, *p = f->press, *l = f->linked;
    say_finger(f, BN_POINTER_UP, NO);
    if (f->picks) {
        BNView *w = f->words;
        if (w && w->selected.length) bn_show_menu(f->at);
        return;
    }
    if (f->spent) return;
    if (p) {
        BOOL done = over(f, p);
        /* A quick tap is over before it was shown. */
        if (done) bn_set_pressed(p, YES);
        bn_set_pressed(p, NO);
        CGPoint at = [p convertPoint:f->at fromView:bn_stage];
        if (done && pressable(p) && bn_enabled(p)) bn_say(p, (BnEvent){.kind = BN_EV_PRESS, .a = (double)MAX(f->clicks, 1), .b = at.x, .c = at.y, .d = f->number + 1.0, .mods = f->mods, .text = bn_place(f->at).UTF8String});
    }
    /* A link opens where the finger is let go, if that is still on it. */
    if (l && bn_enabled(l) && [f->link isEqual:[l->text linkAt:in_text(l, f->at)]]) bn_press_link(l, f->link);
    if (f->moved && !d) return;
    BNView *hit = f->hit, *widget = f->widget, *typing = bn_focused();
    if (f->focus) bn_focus(f->focus);
    /* Between a field and its border. */
    else if (widget && widget->edit) bn_focus(widget);
    /* A tap on nothing puts the keyboard away. */
    else if (hit && !p && !d && !l && !widget && !f->stays && typing && (typing->edit || typing->typer)) bn_blur();
}

/* ---- the recognizer that watches ---- */

@interface BNTouches : UIGestureRecognizer
@end

/* ---- the one that holds scroll views back ---- */

/* The pans of all scroll views wait for this one to fail, which it does as soon as the app leaves every finger to them.
 * Once a finger belongs to a node it is recognized: then they fail, and so does what UIKit's controls do. */
@interface BNGate : UIGestureRecognizer {
@public
    BOOL sees; /* it was told of the touches at work */
}
@end

static __weak BNGate *gate;
static BOOL by_fingers; /* and not by a wheel or a touchpad, which have no touches: then nothing waits for it */

static void look_at_gate(BOOL moved) {
    BNGate *g = gate;
    if (!g || !g->sees || !fingers.count) return;
    BOOL asks = NO, taken = NO;
    for (BNFinger *f in fingers.objectEnumerator) { asks = asks || f->asks; taken = taken || f->taken; }
    if (g.state == UIGestureRecognizerStatePossible) {
        if (taken) g.state = UIGestureRecognizerStateBegan;
        else if (!asks) g.state = UIGestureRecognizerStateFailed;
    } else if (moved && (g.state == UIGestureRecognizerStateBegan || g.state == UIGestureRecognizerStateChanged)) {
        g.state = UIGestureRecognizerStateChanged;
    }
}

@implementation BNGate
- (void)touchesBegan:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)e { (void)touches, (void)e; sees = YES; look_at_gate(NO); }
- (void)touchesMoved:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)e { (void)touches, (void)e; look_at_gate(YES); }
- (void)over:(UIEvent *)e as:(UIGestureRecognizerState)state {
    for (UITouch *t in [e touchesForGestureRecognizer:self]) if (t.phase != UITouchPhaseEnded && t.phase != UITouchPhaseCancelled) return;
    BOOL began = self.state == UIGestureRecognizerStateBegan || self.state == UIGestureRecognizerStateChanged;
    if (began) self.state = state; else if (self.state == UIGestureRecognizerStatePossible) self.state = UIGestureRecognizerStateFailed;
}
- (void)touchesEnded:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)e { (void)touches; [self over:e as:UIGestureRecognizerStateEnded]; }
- (void)touchesCancelled:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)e { (void)touches; [self over:e as:UIGestureRecognizerStateCancelled]; }
- (void)reset { [super reset]; sees = NO; }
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
    look_at_gate(NO);
}
- (void)touchesMoved:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)e {
    BOOL asks = NO;
    for (UITouch *t in touches) {
        BNFinger *f = [fingers objectForKey:t];
        if (f) finger_moved(f, t, e);
        asks = asks || (f && f->asks);
    }
    /* The app answers before a scroll view could go off with the finger. */
    if (asks) bn_run();
    look_at_gate(YES);
}
- (void)done:(NSSet<UITouch *> *)touches {
    for (UITouch *t in touches) {
        BNFinger *f = [fingers objectForKey:t];
        if (!f) continue; /* it went down on a stage that is gone */
        BNView *hit = f->hit;
        /* The scroll view hears of the end after this, and must not go off with it. */
        if (f->owner && hit) dispatch_async(dispatch_get_main_queue(), ^{ bn_free_scrolls(hit); });
        [fingers removeObjectForKey:t];
    }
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

/* ---- whose a finger is ---- */

void bn_finger_to(uint32_t number, uint64_t node) {
    BNFinger *f = nil;
    for (BNFinger *one in fingers.objectEnumerator) if (one->number == number) f = one;
    if (!f) return;
    BNView *v = node ? bn_find(node) : nil, *hit = f->hit;
    /* The page itself has no view. */
    if (node > 1 && !v) return;
    if (!node) {
        /* One that is a node's alone is that until it has moved. */
        if (!f->alone) f->asks = NO;
        /* The app may give it back after it had it. */
        if (f->owner) bn_free_scrolls(hit);
        f->owner = nil;
        if (!f->alone) f->taken = NO;
        return;
    }
    drop_rest(f);
    f->asks = NO;
    f->spent = YES;
    f->owner = v;
    if (!f->mouse) f->taken = !bn_stop_scrolls(hit, v, fabs(f->at.x - f->start.x) > fabs(f->at.y - f->start.y));
}

void bn_let_go(void) {
    for (BNFinger *f in fingers.objectEnumerator.allObjects) { give_up(f); f->spent = YES; }
    bn_let_keys_go();
}

/* The app goes on to hear of a finger that it shares: a drag of its own may begin once the scroll view is at its end. */
void bn_scroll_takes(BNView *scroll) {
    for (BNFinger *f in fingers.objectEnumerator.allObjects) {
        if (!is_inside(f->hit, scroll)) continue;
        if (f->hears && !f->alone) drop_rest(f); else give_up(f);
        f->spent = YES;
    }
}

BOOL bn_drags(BNView *scroll) {
    for (BNFinger *f in fingers.objectEnumerator) {
        BNView *v = f->alone ?: f->owner;
        if ((v && is_inside(v, scroll)) || f->picks) return YES;
    }
    return NO;
}

/* ---- a pointer that rests over something ---- */

static NSArray<BNView *> *under; /* from the page to the node under the pointer */
static BOOL pointer_in, stale;
static CGPoint pointer_at;

static void hover_at(CGPoint p, BOOL in) {
    NSMutableArray<BNView *> *now = [NSMutableArray array];
    for (BNView *v = in ? bn_usable(bn_hit(p)) : nil; v; v = bn_parent(v)) [now insertObject:v atIndex:0];
    for (BNView *v in under.reverseObjectEnumerator) if (![now containsObject:v]) set_hovered(v, NO);
    for (BNView *v in now) set_hovered(v, YES);
    under = now;
}

void bn_hover_again(void) { stale = YES; }

void bn_settle(void) {
    if (gate) look_at_gate(NO);
    if (!stale) return;
    stale = NO;
    if (pointer_in) hover_at(pointer_at, YES);
}

/* ---- the stage ---- */

static BOOL backs; /* the app has something to go back to; it says so once, whatever stage there is */

@interface BNStage () <UIGestureRecognizerDelegate, UIEditMenuInteractionDelegate>
@end

@implementation BNStage {
    CGSize _size;
@public
    UIEditMenuInteraction *_menus;
    UIPanGestureRecognizer *_wheel;
    UIPinchGestureRecognizer *_pinch;  /* of a touchpad, as the next one */
    UIRotationGestureRecognizer *_twist;
    UIScreenEdgePanGestureRecognizer *_back[2]; /* from the left and from the right */
    CGPoint _turned;
    __weak BNView *_wheel_on, *_pinch_on;
    BOOL _grows, _twists;              /* which of the two is on its way */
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
    by_fingers = e.type == UIEventTypeTouches;
    /* Before UIKit stops what is rolling. */
    if (by_fingers) {
        for (BNView *s = v; s; s = bn_parent(s)) {
            BNScroll *a = s->holder ? (BNScroll *)s->inner : nil;
            if (a.isDecelerating) a->caught = e.timestamp;
        }
    }
    if (!v || outside(v, NO)) return self;
    /* A tap that only puts the keyboard away is none on a button, while a drag still scrolls. */
    if (by_fingers && !v->holder && is_beside_text(v) && tap_rule(v) == TAP_HIDES) while (v && !v->holder) v = bn_parent(v);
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
    /* A pencil hovers, too, and is so far from the glass. */
    BOOL pen = g.zOffset > 0;
    CGPoint leans = pen ? leaning(g.altitudeAngle, [g azimuthAngleInView:self]) : CGPointZero;
    for (BNView *v in under.reverseObjectEnumerator) {
        if (!(v->wants & BN_WANTS_POINTER)) continue;
        CGPoint at = [v convertPoint:pointer_at fromView:self];
        NSString *place = [NSString stringWithFormat:@"%@\x1f" "0\x1f%.6g\x1f%.6g", bn_place(pointer_at), leans.x, leans.y];
        bn_say(v, (BnEvent){.kind = BN_EV_POINTER, .a = at.x, .b = at.y, .c = 1, .mods = bn_mods(g.modifierFlags), .code = BN_POINTER_HOVER | (uint32_t)(pen ? BN_POINTS_PEN : BN_POINTS_MOUSE) << 16, .text = place.UTF8String});
        return;
    }
}

/* ---- the wheel, for nodes that turn it into something else than scrolling ---- */

- (BNView *)wheelAt:(UIPanGestureRecognizer *)g {
    /* With Control held it makes something larger. */
    uint32_t wanted = BN_WANTS_WHEEL | (g.modifierFlags & UIKeyModifierControl ? BN_WANTS_PINCH : 0);
    BNView *v = bn_usable(bn_hit([g locationInView:self]));
    while (v && !(v->wants & wanted)) {
        if (v->holder) return nil; /* this one is nearer */
        v = bn_parent(v);
    }
    return v;
}
- (void)turned:(UIPanGestureRecognizer *)g {
    if (g.state == UIGestureRecognizerStateBegan) { _wheel_on = [self wheelAt:g]; _turned = CGPointZero; }
    CGPoint now = [g translationInView:self];
    double dx = _turned.x - now.x, dy = _turned.y - now.y;
    _turned = now;
    BNView *v = _wheel_on;
    if (!v || (dx == 0 && dy == 0)) return;
    CGPoint p = [g locationInView:self];
    NSString *places = [NSString stringWithFormat:@"%@\x1f%@", bn_place([v convertPoint:p fromView:self]), bn_place(p)];
    bn_say(v, (BnEvent){.kind = BN_EV_WHEEL, .a = dx, .b = dy, .c = 1, .mods = bn_mods(g.modifierFlags), .text = places.UTF8String});
}

/* ---- two fingers on a touchpad: those on the screen are told of one by one ---- */

- (BNView *)pinchAt:(CGPoint)p {
    for (BNView *v = bn_usable(bn_hit(p)); v; v = bn_parent(v)) {
        if (v->wants & BN_WANTS_PINCH) return v;
        if (v->holder && v->scroll.zoom_max > v->scroll.zoom_min) return nil;
    }
    return nil;
}
/* Both may be on their way at once, and are one gesture then. */
- (void)pinched:(UIGestureRecognizer *)g {
    BOOL *mine = g == _twist ? &_twists : &_grows, was = _grows || _twists;
    BOOL over = g.state == UIGestureRecognizerStateEnded || g.state == UIGestureRecognizerStateCancelled;
    if (g.state == UIGestureRecognizerStateBegan) { if (!was) _pinch_on = [self pinchAt:[g locationInView:self]]; *mine = YES; }
    if (!*mine) return;
    CGPoint p = [g locationInView:self];
    BNView *v = _pinch_on;
    CGPoint at = [v convertPoint:p fromView:self];
    BnEvent e = {.kind = BN_EV_PINCH, .a = _grows ? _pinch.scale : 1, .b = _twists ? _twist.rotation * 180 / M_PI : 0, .c = at.x, .d = at.y};
    if (over) *mine = NO;
    if (over && (_grows || _twists)) return;
    e.code = over ? (g.state == UIGestureRecognizerStateEnded ? BN_PINCH_END : BN_PINCH_CANCEL) : was ? BN_PINCH_MOVE : BN_PINCH_START;
    e.text = bn_place(p).UTF8String;
    if (v) bn_say(v, e);
}
- (BOOL)gestureRecognizer:(UIGestureRecognizer *)g shouldRecognizeSimultaneouslyWithGestureRecognizer:(UIGestureRecognizer *)other {
    return (g == _pinch && other == _twist) || (g == _twist && other == _pinch);
}
- (BOOL)gestureRecognizerShouldBegin:(UIGestureRecognizer *)g {
    if (g == _back[0] || g == _back[1]) return backs && g == _back[bn_is_rtl()];
    if (g == _pinch || g == _twist) return [self pinchAt:[g locationInView:self]] != nil;
    return g != _wheel || [self wheelAt:_wheel] != nil;
}
/* A view that scrolls waits until it is clear that nobody else takes the finger or the wheel, or goes back. Texts of
 * several lines are such views as well. */
- (BOOL)gestureRecognizer:(UIGestureRecognizer *)g shouldBeRequiredToFailByGestureRecognizer:(UIGestureRecognizer *)other {
    if (![other.view isKindOfClass:[UIScrollView class]]) return NO;
    if (g == gate) return by_fingers && other == ((UIScrollView *)other.view).panGestureRecognizer;
    if (g == _pinch) return !by_fingers && [other.view isKindOfClass:[BNScroll class]] && other == ((UIScrollView *)other.view).pinchGestureRecognizer;
    return (g == _wheel || (backs && g == _back[bn_is_rtl()])) && [other.view isKindOfClass:[BNScroll class]];
}

/* The way back from the edge of the screen goes before what the app drags there. */
- (BOOL)gestureRecognizer:(UIGestureRecognizer *)g shouldRequireFailureOfGestureRecognizer:(UIGestureRecognizer *)other {
    return g == gate && backs && other == _back[bn_is_rtl()];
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

/* ---- the edit menu ---- */

- (UIMenu *)editMenuInteraction:(UIEditMenuInteraction *)i menuForConfiguration:(UIEditMenuConfiguration *)c suggestedActions:(NSArray<UIMenuElement *> *)s {
    (void)i, (void)c;
    BNView *v = picked;
    /* UIKit asks the one that hears the keys what it can do. What is selected in an editor of its own the app knows. */
    if (!v) return bn_focused() ? bn_menu_with_own(bn_focused(), s, @"") : [UIMenu menuWithChildren:s];
    UIAction *copy = [UIAction actionWithTitle:bn_word(@"Copy") image:nil identifier:nil handler:^(UIAction *a) { [bn_stage copy:a]; }];
    UIAction *all = [UIAction actionWithTitle:bn_word(@"Select All") image:nil identifier:nil handler:^(UIAction *a) { [bn_stage selectAll:a]; }];
    return bn_menu_with_own(v, @[copy, all], [v->text.shown substringWithRange:v->selected]);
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
    BNGate *holds = [BNGate new];
    holds.delaysTouchesEnded = NO;
    holds.delegate = stage;
    gate = holds;
    [stage addGestureRecognizer:holds];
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
    stage->_pinch = [[UIPinchGestureRecognizer alloc] initWithTarget:stage action:@selector(pinched:)];
    stage->_twist = [[UIRotationGestureRecognizer alloc] initWithTarget:stage action:@selector(pinched:)];
    for (UIGestureRecognizer *g in @[stage->_pinch, stage->_twist]) {
        g.allowedTouchTypes = @[];
        g.delegate = stage;
        [stage addGestureRecognizer:g];
    }
    [stage addInteraction:[[UIDropInteraction alloc] initWithDelegate:stage]];
    UIDragInteraction *out = [[UIDragInteraction alloc] initWithDelegate:stage];
    out.enabled = YES; /* also on a phone */
    [stage addInteraction:out];
    stage->_menus = [[UIEditMenuInteraction alloc] initWithDelegate:stage];
    [stage addInteraction:stage->_menus];
}

/* ---- views that go ---- */

/* Whoever is around `v` and wants fingers hears of those on it from now on, or the page. */
static void pass_on(BNFinger *f, BNView *v) {
    if (f->alone == v) { f->alone = nil; f->asks = NO; }
    if (f->hears != v) return;
    BNView *next = bn_parent(v);
    while (next && !(next->wants & BN_WANTS_POINTER)) next = bn_parent(next);
    f->hears = next;
}

void bn_forget(BNView *v) {
    for (BNFinger *f in fingers.objectEnumerator) {
        if (f->press == v) { [f->late invalidate]; f->press = nil; }
        pass_on(f, v);
        if (f->owner == v) { bn_free_scrolls(f->hit); f->owner = nil; }
        if (f->context == v) f->context = nil;
        if (f->words == v) f->words = nil;
        if (f->linked == v) f->linked = nil;
        if (f->focus == v) f->focus = nil;
        if (f->widget == v) f->widget = nil;
    }
    if (picked == v) picked = nil;
    bn_goods_forget(v);
    if ([under containsObject:v]) {
        NSMutableArray *rest = [under mutableCopy];
        [rest removeObject:v];
        under = rest;
    }
    stale = YES;
}

void bn_set_touch(BNView *v, BnTouch touch) {
    v->touch = touch;
    v->shares = !touch.for_good;
}

/* The core forgets what a view no longer wants to hear of, so nobody waits for its end. */
void bn_unwanted(BNView *v) {
    BOOL on = bn_enabled(v);
    uint32_t told = on ? v->wants : 0;
    if (!(told & BN_WANTS_HOVER)) v->hovered = NO;
    if (!(told & BN_WANTS_ACTIVE)) v->active = NO;
    for (BNFinger *f in fingers.objectEnumerator) {
        if (f->press == v && !(told & BN_WANTS_PRESS)) f->press = nil;
        if (!(told & BN_WANTS_POINTER)) pass_on(f, v);
        if (f->context == v && !(told & BN_WANTS_CONTEXT)) f->context = nil;
    }
    if (!(told & BN_WANTS_DROP)) bn_goods_forget(v);
    if (!on) bn_drop_focus(v);
    else if (bn_focused() == v && !v->edit && !(v->wants & BN_FOCUSABLE)) bn_blur();
}
