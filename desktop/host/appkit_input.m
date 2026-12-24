// Ported from nsh crates/nsh-platform-macos/src/{input,keyboard,window,popup,file_drop,cursor,text_input}.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
/* Pointer, keys, focus, overlays and drops. AppKit finds views by their frames and knows neither
 * transforms nor what a node lets through, so the stage takes every event of its nodes, finds the
 * node itself and goes up from it. AppKit's own controls get theirs directly. */
#import "appkit_host.h"
#include <math.h>

/* Bits of `wants` on overlays that later versions of bn_wire.h name; the core sets none before. */
enum { MODAL = 0x4000, PASSIVE = 0x10000, PRESS_THROUGH = 0x20000, NO_POINTER = 0x40000 };

/* ---- what is where ---- */

BNView *bn_owner(NSResponder *r) {
    /* A field is edited in a text view that the window lends to it. */
    if ([r isKindOfClass:[NSText class]] && [(NSText *)r isFieldEditor]) r = (NSResponder *)[(NSText *)r delegate];
    if (![r isKindOfClass:[NSView class]]) return nil;
    for (NSView *v = (NSView *)r; v; v = v.superview) if ([v isKindOfClass:[BNView class]]) return v == bn_stage ? nil : (BNView *)v;
    return nil;
}

static CGAffineTransform to_stage(BNView *v) {
    CGAffineTransform m = CGAffineTransformIdentity;
    for (; v && v != bn_stage; v = bn_parent(v)) m = CGAffineTransformConcat(m, bn_to_parent(v));
    return m;
}

static NSPoint on_stage(NSPoint in_window) { return [bn_stage convertPoint:in_window fromView:nil]; }

NSPoint bn_local(BNView *v, NSPoint in_window) { return CGPointApplyAffineTransform(on_stage(in_window), CGAffineTransformInvert(to_stage(v))); }

NSRect bn_on_stage(BNView *v) { return CGRectApplyAffineTransform(v.bounds, to_stage(v)); }

static BOOL contains(BNView *v, NSPoint local) { return local.x >= 0 && local.y >= 0 && local.x < v.bounds.size.width && local.y < v.bounds.size.height; }

/* The node at `p`, a point in the space of the parent of `v`. Children may reach out of `v`
 * unless it clips them. */
static BNView *hit_in(BNView *v, NSPoint p) {
    if (v.isHidden || v->look.inert || v->wants & (BN_DISABLED | NO_POINTER)) return nil;
    p = CGPointApplyAffineTransform(p, CGAffineTransformInvert(bn_to_parent(v)));
    BOOL inside = contains(v, p);
    if (!inside && v->wrap) return nil;
    for (BNView *c in bn_children(v).reverseObjectEnumerator) {
        BNView *found = hit_in(c, p);
        if (found) return found;
    }
    return inside ? v : nil;
}

BNView *bn_hit(NSPoint in_window) {
    NSPoint p = on_stage(in_window);
    for (BNView *c in bn_children(bn_stage).reverseObjectEnumerator) {
        BNView *found = hit_in(c, p);
        if (found) return found;
    }
    return nil;
}

/* The view that AppKit sends the event to. */
static NSView *view_at(NSPoint in_window) {
    BNView *v = bn_hit(in_window);
    /* The bars of a scrolling view lie over what it holds. */
    for (BNView *s = v; s; s = bn_parent(s)) {
        if (!s->holder) continue;
        NSScrollView *area = (NSScrollView *)s->inner;
        NSView *h = [area hitTest:[area.superview convertPoint:in_window fromView:nil]];
        if ([h isKindOfClass:[NSScroller class]] && h.superview == area) return h;
    }
    if (v && v->inner && !v->holder) {
        NSView *h = [v->inner hitTest:[v convertPoint:in_window fromView:nil]];
        if (h) return h;
    }
    return v ?: bn_stage;
}

static uint32_t mods_of(NSEventModifierFlags f) {
    return (f & NSEventModifierFlagShift ? BN_SHIFT : 0) | (f & NSEventModifierFlagControl ? BN_CTRL : 0) | (f & NSEventModifierFlagOption ? BN_ALT : 0) | (f & NSEventModifierFlagCommand ? BN_SUPER : 0);
}

/* ---- focus ---- */

static BOOL by_keys; /* whether the user is at the keyboard, so that the focus should show */
static __weak BNView *last;

void bn_focus_changed(void) {
    BNView *was = last, *now = bn_window.isKeyWindow ? bn_owner(bn_window.firstResponder) : nil;
    if (was && was->silent) return;
    if (now == was && (!now || now->focused)) return;
    last = now;
    if (was && was != now && was->focused) {
        was->focused = NO;
        if (was->wants & BN_WANTS_FOCUS) bn_push((BnEvent){.kind = BN_EV_FOCUS, .id = was->nid, .a = 0, .b = by_keys});
        if (was->text && was->selected.length) { was->selected = NSMakeRange(0, 0); bn_view_change(was, YES); }
    }
    if (now && !now->focused) {
        now->focused = YES;
        if (now->wants & BN_WANTS_FOCUS) bn_push((BnEvent){.kind = BN_EV_FOCUS, .id = now->nid, .a = 1, .b = by_keys});
    }
}

/* A node takes the focus only when it is given to it: AppKit offers it on every click. */
static __weak BNView *invited;

static BOOL takes_focus(BNView *v) { return v->edit || v->kind == BN_KIND_CONTROL || v->wants & BN_FOCUSABLE; }

static BOOL give_focus(BNView *v, BOOL tabbed) {
    if (!v || !takes_focus(v) || !bn_enabled(v) || v.isHiddenOrHasHiddenAncestor) return NO;
    if (bn_owner(bn_window.firstResponder) == v) return YES;
    invited = v;
    BOOL done = [bn_window makeFirstResponder:v->edit ?: v->inner ?: v];
    invited = nil;
    if (done && v->edit) bn_edit_begins(v, tabbed);
    return done;
}

BOOL bn_focus(BNView *v) { return give_focus(v, NO); }

static BNView *overlay_of(BNView *v) {
    while (v && v->parent_id) v = bn_parent(v);
    return v && v->layer_no > 0 ? v : nil;
}

BNView *bn_top_overlay(void) {
    for (BNView *v in bn_children(bn_stage).reverseObjectEnumerator) {
        if (v->layer_no == 0) return nil;
        if (!(v->wants & PASSIVE)) return v;
    }
    return nil;
}

/* Whether the page is out of reach. Then the app moves the focus on Tab. */
static BOOL modal_open(void) {
    for (BNView *v in bn_children(bn_stage)) if (v->layer_no > 0 && v->wants & MODAL) return YES;
    return NO;
}

static void collect_stops(BNView *v, NSMutableArray *out) {
    if (v.isHidden || v->wants & BN_DISABLED) return;
    BOOL stop = v->edit ? YES : v->kind == BN_KIND_CONTROL ? v->inner.canBecomeKeyView : v->wants & BN_FOCUSABLE && v->wants & BN_TAB_STOP;
    if (stop) [out addObject:v];
    for (BNView *c in bn_children(v)) collect_stops(c, out);
}

/* The next stop in the order of the tree, starting again at its end. An open overlay keeps the
 * focus inside. */
BOOL bn_move_focus(BOOL back) {
    BNView *at = bn_owner(bn_window.firstResponder), *over = overlay_of(at);
    NSMutableArray<BNView *> *stops = [NSMutableArray array];
    if (over) collect_stops(over, stops); else for (BNView *v in bn_children(bn_stage)) collect_stops(v, stops);
    by_keys = YES;
    /* A node that took the focus without being a stop has its place in the order, too. */
    NSMutableArray *order = [NSMutableArray array];
    if (at && ![stops containsObject:at]) {
        NSMutableArray *all = [NSMutableArray array];
        for (BNView *s in stops) if (s.superview) [all addObject:s];
        NSUInteger i = 0;
        while (i < all.count && [at compareInTree:all[i]] == NSOrderedDescending) i++;
        [all insertObject:at atIndex:i];
        [order setArray:all];
    } else {
        [order setArray:stops];
    }
    NSUInteger n = order.count, i = at ? [order indexOfObject:at] : NSNotFound;
    for (NSUInteger k = 1; k <= n; k++) {
        NSUInteger j = i == NSNotFound ? (back ? n - k : k - 1) : (back ? i + n - k % n : i + k) % n;
        if (order[j] == at) continue;
        if (give_focus(order[j], YES)) {
            bn_reveal(order[j]);
            return YES;
        }
    }
    return NO;
}

/* ---- keys ---- */

/* The name of a key as on the web, or nil if it has none. */
static NSString *key_name(NSEvent *e) {
    NSString *plain = e.charactersIgnoringModifiers, *typed = e.characters;
    unichar c = plain.length ? [plain characterAtIndex:0] : 0;
    switch (c) {
    case 0: return nil;
    case NSEnterCharacter: case NSCarriageReturnCharacter: case NSNewlineCharacter: return @"Enter";
    case NSTabCharacter: case NSBackTabCharacter: return @"Tab";
    case 0x1b: return @"Escape";
    case NSDeleteCharacter: case NSBackspaceCharacter: return @"Backspace";
    case NSDeleteFunctionKey: return @"Delete";
    case NSUpArrowFunctionKey: return @"ArrowUp";
    case NSDownArrowFunctionKey: return @"ArrowDown";
    case NSLeftArrowFunctionKey: return @"ArrowLeft";
    case NSRightArrowFunctionKey: return @"ArrowRight";
    case NSHomeFunctionKey: return @"Home";
    case NSEndFunctionKey: return @"End";
    case NSPageUpFunctionKey: return @"PageUp";
    case NSPageDownFunctionKey: return @"PageDown";
    case NSInsertFunctionKey: case NSHelpFunctionKey: return @"Insert"; /* the same key on a Mac's keyboard */
    case NSMenuFunctionKey: return @"ContextMenu";
    case NSPrintScreenFunctionKey: return @"PrintScreen";
    case NSPauseFunctionKey: return @"Pause";
    default: break;
    }
    if (c >= NSF1FunctionKey && c <= NSF1FunctionKey + 23) return [NSString stringWithFormat:@"F%d", c - NSF1FunctionKey + 1];
    /* With Command or Control the characters are not what the key says. */
    BOOL shortcut = (e.modifierFlags & (NSEventModifierFlagCommand | NSEventModifierFlagControl)) != 0;
    NSString *s = !shortcut && typed.length ? typed : plain;
    c = [s characterAtIndex:0];
    return c < 0x20 || (c >= 0x7f && c < 0xa0) || (c >= 0xf700 && c <= 0xf8ff) ? nil : s;
}

static void push_key(BNView *v, NSString *name, NSString *typed, uint32_t mods, BOOL down, BOOL repeat) {
    NSString *text = [NSString stringWithFormat:@"%@\x1f%@", name, typed ?: @""];
    bn_push((BnEvent){.kind = BN_EV_KEY, .id = v ? v->nid : 1, .a = down, .b = repeat, .mods = mods, .text = text.UTF8String});
}

/* Returns whether the key did something here instead of going to the app. Keys go to the focused
 * node, or to the page when nothing has the focus. */
static BOOL send_key(NSString *name, NSString *typed, uint32_t mods, BOOL down, BOOL repeat) {
    BNView *v = bn_owner(bn_window.firstResponder);
    if (down && !mods && [name isEqual:@"Escape"] && bn_top_overlay()) {
        bn_push((BnEvent){.kind = BN_EV_DISMISS, .id = bn_top_overlay()->nid});
        return YES;
    }
    if (v && !v->edit && v->wants & BN_WANTS_PRESS && !(v->wants & (BN_DISABLED | BN_WANTS_KEYS)) && !mods && ([name isEqual:@"Enter"] || [name isEqual:@" "])) {
        if (down && !repeat) bn_push((BnEvent){.kind = BN_EV_PRESS, .id = v->nid, .a = 1});
        return YES;
    }
    if (down && v && v->wants & BN_WANTS_CONTEXT && ([name isEqual:@"ContextMenu"] || ([name isEqual:@"F10"] && mods == BN_SHIFT))) {
        bn_push((BnEvent){.kind = BN_EV_CONTEXT, .id = v->nid, .a = v.bounds.size.width / 2, .b = v.bounds.size.height / 2});
        return YES;
    }
    push_key(v, name, typed, mods, down, repeat);
    return NO;
}

BOOL bn_send_key(NSString *name, uint32_t mods, BOOL down, BOOL repeat) {
    BOOL types = !(mods & ~(uint32_t)BN_SHIFT) && name.length && [name rangeOfComposedCharacterSequenceAtIndex:0].length == name.length;
    return send_key(name, types ? name : @"", mods, down, repeat);
}

/* A modifier comes with the flags as they are after it; the app gets those before. */
static void modifier_key(NSEvent *e) {
    static NSEventModifierFlags held;
    static const struct { NSEventModifierFlags flag; __unsafe_unretained NSString *name; } keys[] = {
        {NSEventModifierFlagShift, @"Shift"}, {NSEventModifierFlagControl, @"Control"}, {NSEventModifierFlagOption, @"Alt"}, {NSEventModifierFlagCommand, @"Meta"}, {NSEventModifierFlagCapsLock, @"CapsLock"}};
    NSEventModifierFlags now = e.modifierFlags;
    for (size_t i = 0; i < sizeof keys / sizeof *keys; i++) {
        BOOL down = (now & keys[i].flag) != 0;
        if (down == ((held & keys[i].flag) != 0)) continue;
        send_key(keys[i].name, @"", mods_of(down ? now & ~keys[i].flag : now | keys[i].flag), down, NO);
    }
    held = now;
}

static void key_down(NSEvent *e, NSString *typed) {
    NSString *name = key_name(e);
    uint32_t mods = mods_of(e.modifierFlags);
    if (!name) return;
    if (!typed && !(mods & (BN_CTRL | BN_SUPER)) && [name rangeOfComposedCharacterSequenceAtIndex:0].length == name.length) typed = name;
    if (send_key(name, typed, mods, YES, e.isARepeat)) return;
    if ([name isEqual:@"Tab"] && !(mods & ~(uint32_t)BN_SHIFT) && !modal_open()) bn_move_focus((mods & BN_SHIFT) != 0);
}

void bn_key(NSEvent *e) {
    if (e.type == NSEventTypeFlagsChanged) modifier_key(e);
    else if (e.type == NSEventTypeKeyDown) key_down(e, nil);
    else if (e.type == NSEventTypeKeyUp) {
        NSString *name = key_name(e);
        uint32_t mods = mods_of(e.modifierFlags);
        BOOL types = !(mods & (BN_CTRL | BN_SUPER)) && name && [name rangeOfComposedCharacterSequenceAtIndex:0].length == name.length;
        if (name) send_key(name, types ? name : @"", mods, NO, NO);
    }
}

BOOL bn_command_key(void) {
    NSEvent *e = NSApp.currentEvent;
    if (e.type == NSEventTypeKeyDown) key_down(e, nil);
    return YES;
}

/* ---- typing into a node ---- */

/* A node that wants keys and is no field may still be an editor that the app draws. Dead keys and
 * input methods then have to be asked what a key types. */
#ifndef GNUSTEP
static NSString *composed; /* what the key being handled has typed */

@interface BNView (Typing) <NSTextInputClient>
@end
@implementation BNView (Typing)
- (NSTextInputContext *)inputContext { return [self types] ? [super inputContext] : nil; }
- (BOOL)types { return !edit && wants & BN_WANTS_KEYS && wants & BN_FOCUSABLE; }
- (void)insertText:(id)s replacementRange:(NSRange)r {
    (void)r;
    NSString *t = [s isKindOfClass:[NSAttributedString class]] ? [s string] : s;
    marked = nil;
    composed = composed ? [composed stringByAppendingString:t] : t;
}
- (void)doCommandBySelector:(SEL)s { (void)s; }
- (void)setMarkedText:(id)s selectedRange:(NSRange)a replacementRange:(NSRange)r {
    (void)a, (void)r;
    NSString *t = [s isKindOfClass:[NSAttributedString class]] ? [s string] : s;
    marked = t.length ? t : nil;
}
- (void)unmarkText { marked = nil; }
- (NSRange)selectedRange { return NSMakeRange(NSNotFound, 0); }
- (NSRange)markedRange { return marked ? NSMakeRange(0, marked.length) : NSMakeRange(NSNotFound, 0); }
- (BOOL)hasMarkedText { return marked != nil; }
- (NSAttributedString *)attributedSubstringForProposedRange:(NSRange)r actualRange:(NSRangePointer)a { (void)r, (void)a; return nil; }
- (NSArray<NSAttributedStringKey> *)validAttributesForMarkedText { return @[]; }
- (NSRect)firstRectForCharacterRange:(NSRange)r actualRange:(NSRangePointer)a {
    (void)r, (void)a;
    /* The app does not say where its caret is: the choices open below the node. */
    return [self.window convertRectToScreen:[bn_stage convertRect:bn_on_stage(self) toView:nil]];
}
- (NSUInteger)characterIndexForPoint:(NSPoint)p { (void)p; return NSNotFound; }
@end

static void type_key(BNView *v, NSEvent *e) {
    NSEventModifierFlags f = e.modifierFlags;
    if (![v types] || f & (NSEventModifierFlagCommand | NSEventModifierFlagControl)) { bn_key(e); return; }
    BOOL was = v->marked != nil;
    composed = nil;
    BOOL took = [v.inputContext handleEvent:e];
    NSString *t = composed;
    composed = nil;
    if (t && (was || [t rangeOfComposedCharacterSequenceAtIndex:0].length != t.length || ![t isEqual:e.characters])) {
        /* What an input method ends with may be more than a key. */
        send_key(t, t, mods_of(f), YES, e.isARepeat);
    } else if (!took || (!was && !v->marked)) {
        key_down(e, t);
    }
}
#else
static void type_key(BNView *v, NSEvent *e) { (void)v; bn_key(e); }
#endif

/* ---- pointer ---- */

static struct {
    __weak BNView *drags, *presses, *selects;
    __weak BNView *wheel; /* takes the rest of a gesture on the trackpad */
    NSUInteger anchor;
    NSInteger clicks;
    BOOL held;
} pointer;

static BOOL swallow; /* this press only closed an overlay */
static BOOL pointer_in, stale;
static NSArray<BNView *> *hovered; /* from the page to the node under the pointer */

static void set_active(BNView *v, BOOL on) {
    if (v->active == on) return;
    v->active = on;
    if (v->wants & BN_WANTS_ACTIVE) bn_push((BnEvent){.kind = BN_EV_ACTIVE, .id = v->nid, .a = on});
}

void bn_set_hovered(BNView *v, BOOL on) {
    if (v->hovered == on) return;
    v->hovered = on;
    if (v->wants & BN_WANTS_HOVER) bn_push((BnEvent){.kind = BN_EV_HOVER, .id = v->nid, .a = on});
}

/* code: the phase in the low byte (0 down, 1 move, 2 up, 3 cancel, 4 hover), then the button. */
static void push_pointer(BNView *v, uint32_t phase, NSEvent *e, NSInteger clicks) {
    NSPoint p = bn_local(v, e.locationInWindow);
    bn_push((BnEvent){.kind = BN_EV_POINTER, .id = v->nid, .a = p.x, .b = p.y, .c = (double)clicks, .mods = mods_of(e.modifierFlags), .code = phase});
}

static void hover_at(NSPoint in_window, BOOL in) {
    NSMutableArray<BNView *> *now = [NSMutableArray array];
    for (BNView *v = in ? bn_hit(in_window) : nil; v; v = bn_parent(v)) [now insertObject:v atIndex:0];
    /* While a button is down only what was pressed, and what holds it, can be under the pointer. */
    if (pointer.held) {
        NSMutableSet *ours = [NSMutableSet set];
        for (BNView *v = pointer.presses ?: pointer.drags; v; v = bn_parent(v)) [ours addObject:v];
        for (NSUInteger i = now.count; i-- > 0;) if (![ours containsObject:now[i]] && ![hovered containsObject:now[i]]) [now removeObjectAtIndex:i];
    }
    for (BNView *v in hovered.reverseObjectEnumerator) if (![now containsObject:v]) bn_set_hovered(v, NO);
    for (BNView *v in now) bn_set_hovered(v, YES);
    hovered = now;
}

void bn_hover_again(void) { stale = YES; }

void bn_settle(void) {
    if (!stale || !bn_window) return;
    stale = NO;
    if (!pointer_in) return;
    NSPoint p = bn_window.mouseLocationOutsideOfEventStream;
    hover_at(p, YES);
    bn_show_cursor();
}

void bn_forget(BNView *v) {
    if (last == v) last = nil;
    if (pointer.drags == v) pointer.drags = nil;
    if (pointer.presses == v) pointer.presses = nil;
    if (pointer.selects == v) pointer.selects = nil;
    if (pointer.wheel == v) pointer.wheel = nil;
    if ([hovered containsObject:v]) {
        NSMutableArray *rest = [hovered mutableCopy];
        [rest removeObject:v];
        hovered = rest;
    }
    stale = YES;
}

/* A press beside the open overlays closes those above what was pressed and does nothing else. */
static BOOL press_outside(NSEvent *e) {
    if (!NSPointInRect(on_stage(e.locationInWindow), bn_stage.bounds)) return NO;
    BNView *hit = bn_hit(e.locationInWindow), *in = overlay_of(hit);
    uint32_t layer = in ? in->layer_no : 0;
    NSString *on = [NSString stringWithFormat:@"%llu", (unsigned long long)(hit ? hit->nid : 0)];
    BOOL any = NO;
    for (BNView *v in bn_children(bn_stage).reverseObjectEnumerator) {
        if (v == in || v->layer_no <= layer || v->wants & PASSIVE) continue;
        bn_push((BnEvent){.kind = BN_EV_DISMISS, .id = v->nid, .a = 1, .text = on.UTF8String});
        if (!(v->wants & PRESS_THROUGH)) any = YES;
    }
    return any;
}

static BOOL selectable(BNView *v) { return v->text && v->text->head.selectable; }

static void select_to(BNView *v, NSEvent *e) {
    NSRect in = bn_inside(v);
    NSPoint p = bn_local(v, e.locationInWindow);
    NSUInteger at = [v->text indexAt:NSMakePoint(p.x - in.origin.x, p.y - in.origin.y)];
    NSRange a = [v->text wordAt:pointer.anchor clicks:pointer.clicks], b = [v->text wordAt:at clicks:pointer.clicks];
    NSRange r = NSUnionRange(a, b);
    if (NSEqualRanges(r, v->selected)) return;
    v->selected = r;
    bn_view_change(v, YES);
}

static void open_text_menu(BNView *v, NSEvent *e) {
    NSMenu *m = [NSMenu new];
    [m addItemWithTitle:@"Copy" action:@selector(copy:) keyEquivalent:@""];
    [m addItemWithTitle:@"Select All" action:@selector(selectAll:) keyEquivalent:@""];
    for (NSMenuItem *i in m.itemArray) i.target = v;
    [NSMenu popUpContextMenu:m withEvent:e forView:v];
}

static BOOL context(NSEvent *e) {
    BNView *hit = bn_hit(e.locationInWindow);
    for (BNView *v = hit; v; v = bn_parent(v)) {
        if (selectable(v)) { open_text_menu(v, e); return YES; }
        if (!(v->wants & BN_WANTS_CONTEXT)) continue;
        NSPoint p = bn_local(v, e.locationInWindow);
        bn_push((BnEvent){.kind = BN_EV_CONTEXT, .id = v->nid, .a = p.x, .b = p.y});
        return YES;
    }
    return NO;
}

/* What a double click on a title bar does is the user's choice. */
static void drag_window(NSEvent *e) {
#ifndef GNUSTEP
    if (e.clickCount == 2) {
        NSString *what = [[NSUserDefaults standardUserDefaults] stringForKey:@"AppleActionOnDoubleClick"];
        if ([what isEqual:@"Minimize"]) [bn_window performMiniaturize:nil];
        else if (![what isEqual:@"None"]) [bn_window performZoom:nil];
        return;
    }
    [bn_window performWindowDragWithEvent:e];
#else
    (void)e;
#endif
}

/* The release can go elsewhere, as when a menu opens or another app comes to the front. */
static void let_go(NSEvent *e) {
    if (pointer.drags) push_pointer(pointer.drags, 3, e, 1);
    if (pointer.presses) set_active(pointer.presses, NO);
    pointer.drags = pointer.presses = pointer.selects = nil;
    pointer.held = NO;
}

static void mouse_down(NSEvent *e) {
    let_go(e);
    if (e.modifierFlags & NSEventModifierFlagControl && context(e)) return;
    BNView *claims = nil, *focus = nil;
    pointer.held = YES;
    for (BNView *v = bn_hit(e.locationInWindow); v && !claims; v = bn_parent(v)) {
        if (!focus && takes_focus(v) && !v->edit && v->kind != BN_KIND_CONTROL) focus = v;
        if (selectable(v) || v->wants & (BN_WANTS_PRESS | BN_WANTS_POINTER | BN_WINDOW_DRAG)) claims = v;
    }
    by_keys = NO;
    if (claims && !selectable(claims) && claims->wants & BN_WINDOW_DRAG && !(claims->wants & BN_WANTS_PRESS)) {
        drag_window(e);
        return;
    }
    if (claims && claims->wants & BN_WANTS_POINTER) {
        pointer.drags = claims;
        push_pointer(claims, 0, e, e.clickCount);
    }
    if (focus) bn_focus(focus);
    if (claims && claims->wants & BN_WANTS_PRESS) {
        pointer.presses = claims;
        set_active(claims, YES);
    } else if (claims && selectable(claims)) {
        NSRect in = bn_inside(claims);
        NSPoint p = bn_local(claims, e.locationInWindow);
        NSUInteger at = [claims->text indexAt:NSMakePoint(p.x - in.origin.x, p.y - in.origin.y)];
        BOOL more = e.modifierFlags & NSEventModifierFlagShift && claims->selected.length;
        pointer.selects = claims;
        pointer.clicks = e.clickCount;
        pointer.anchor = !more ? at : at < claims->selected.location ? NSMaxRange(claims->selected) : claims->selected.location;
        invited = claims;
        [bn_window makeFirstResponder:claims];
        invited = nil;
        select_to(claims, e);
        bn_view_change(claims, YES);
    }
}

static void mouse_dragged(NSEvent *e) {
    BNView *d = pointer.drags, *s = pointer.selects;
    if (d) push_pointer(d, 1, e, 1);
    if (s) { [s autoscroll:e]; select_to(s, e); }
    hover_at(e.locationInWindow, NSPointInRect(on_stage(e.locationInWindow), bn_stage.bounds));
}

static void mouse_up(NSEvent *e) {
    BNView *d = pointer.drags, *p = pointer.presses;
    pointer.drags = pointer.presses = pointer.selects = nil;
    pointer.held = NO;
    if (d) push_pointer(d, 2, e, 1);
    if (p && p->active) {
        set_active(p, NO);
        if (contains(p, bn_local(p, e.locationInWindow)) && bn_enabled(p)) bn_push((BnEvent){.kind = BN_EV_PRESS, .id = p->nid, .a = (double)MAX(e.clickCount, 1), .mods = mods_of(e.modifierFlags)});
    }
    stale = YES;
}

static void mouse_moved(NSEvent *e) {
    if (pointer.held && e.type == NSEventTypeMouseMoved) let_go(e);
    pointer_in = NSPointInRect(on_stage(e.locationInWindow), bn_stage.bounds);
    hover_at(e.locationInWindow, pointer_in);
    if (!pointer_in) return;
    for (BNView *v = hovered.lastObject; v; v = bn_parent(v)) if (v->wants & BN_WANTS_POINTER) push_pointer(v, 4, e, 1);
    bn_show_cursor();
}

/* One movement of the fingers belongs to the view it began on, to its last turn. */
static void wheel(NSEvent *e) {
    static BOOL busy;
    if (busy) return; /* a scrolling view hands back what it cannot use */
    BNView *to = nil;
    BOOL gesture = e.phase != NSEventPhaseNone || e.momentumPhase != NSEventPhaseNone;
    BOOL begins = e.phase & (NSEventPhaseBegan | NSEventPhaseMayBegin) || !gesture;
    if (!begins) to = pointer.wheel;
    if (!to && (begins || e.phase != NSEventPhaseNone)) {
        BNView *first = nil;
        for (BNView *v = bn_hit(e.locationInWindow); v && !to; v = bn_parent(v)) {
            if (v->wants & BN_WANTS_WHEEL || bn_scrolls(v, e)) to = v;
            if (!first && v->holder) first = v;
        }
        /* Nothing can move: the nearest one bounces. */
        if (!to) to = first;
    }
    pointer.wheel = gesture ? to : nil;
    if (!to) return;
    if (to->wants & BN_WANTS_WHEEL) {
        if (e.scrollingDeltaX == 0 && e.scrollingDeltaY == 0) return;
        bn_push((BnEvent){.kind = BN_EV_WHEEL, .id = to->nid, .a = 0 - e.scrollingDeltaX, .b = 0 - e.scrollingDeltaY, .c = e.hasPreciseScrollingDeltas, .mods = mods_of(e.modifierFlags)});
        return;
    }
    to->glide_since = 0;
    busy = YES;
    [to->inner scrollWheel:e];
    busy = NO;
}

/* ---- the cursor ---- */

static NSCursor *cursor_named(uint8_t c) {
#ifndef GNUSTEP
    if (@available(macOS 15.0, *)) {
        NSCursorFrameResizeDirections all = NSCursorFrameResizeDirectionsAll;
        switch (c) {
        case BN_CURSOR_RESIZE_X: return [NSCursor frameResizeCursorFromPosition:NSCursorFrameResizePositionRight inDirections:all];
        case BN_CURSOR_RESIZE_Y: return [NSCursor frameResizeCursorFromPosition:NSCursorFrameResizePositionTop inDirections:all];
        case BN_CURSOR_RESIZE_NWSE: return [NSCursor frameResizeCursorFromPosition:NSCursorFrameResizePositionTopLeft inDirections:all];
        case BN_CURSOR_RESIZE_NESW: return [NSCursor frameResizeCursorFromPosition:NSCursorFrameResizePositionTopRight inDirections:all];
        case BN_CURSOR_ZOOM_IN: return NSCursor.zoomInCursor;
        case BN_CURSOR_ZOOM_OUT: return NSCursor.zoomOutCursor;
        default: break;
        }
    }
#endif
    static NSCursor *none;
    switch (c) {
    case BN_CURSOR_POINTER: return NSCursor.pointingHandCursor;
    case BN_CURSOR_TEXT: return NSCursor.IBeamCursor;
    case BN_CURSOR_CROSSHAIR: return NSCursor.crosshairCursor;
    /* Before macOS 15 AppKit had no public arrows for corners. */
    case BN_CURSOR_MOVE: case BN_CURSOR_GRAB: case BN_CURSOR_RESIZE_NWSE: case BN_CURSOR_RESIZE_NESW: return NSCursor.openHandCursor;
    case BN_CURSOR_GRABBING: return NSCursor.closedHandCursor;
    case BN_CURSOR_NOT_ALLOWED: return NSCursor.operationNotAllowedCursor;
    case BN_CURSOR_RESIZE_X: case BN_CURSOR_COL_RESIZE: return NSCursor.resizeLeftRightCursor;
    case BN_CURSOR_RESIZE_Y: case BN_CURSOR_ROW_RESIZE: return NSCursor.resizeUpDownCursor;
    case BN_CURSOR_NONE:
        if (!none) none = [[NSCursor alloc] initWithImage:[[NSImage alloc] initWithSize:NSMakeSize(1, 1)] hotSpot:NSMakePoint(0, 0)];
        return none;
    default: return NSCursor.arrowCursor;
    }
}

void bn_show_cursor(void) {
    BNView *hit = hovered.lastObject;
    /* AppKit's fields and controls set theirs, unless the app has chosen one. */
    for (BNView *v = hit; v; v = bn_parent(v)) {
        if (v->look.cursor != BN_CURSOR_AUTO) { [cursor_named(v->look.cursor) set]; return; }
        if (selectable(v)) { [NSCursor.IBeamCursor set]; return; }
        if (v->inner && !v->holder) return;
    }
    [NSCursor.arrowCursor set];
}

/* ---- drops ---- */

static __weak BNView *drop_on;

static void drag_over(BNView *v) {
    BNView *was = drop_on;
    if (was == v) return;
    if (was) bn_push((BnEvent){.kind = BN_EV_DRAG_OVER, .id = was->nid, .a = 0});
    if (v) bn_push((BnEvent){.kind = BN_EV_DRAG_OVER, .id = v->nid, .a = 1});
    drop_on = v;
}

static BNView *drop_target(id<NSDraggingInfo> info) {
    BNView *v = bn_hit(info.draggingLocation);
    while (v && !(v->wants & BN_WANTS_DROP)) v = bn_parent(v);
    return v;
}

NSDragOperation bn_drag(id<NSDraggingInfo> info, BOOL over) {
    drag_over(over ? drop_target(info) : nil);
    return drop_on ? NSDragOperationCopy : NSDragOperationNone;
}

BOOL bn_drop(id<NSDraggingInfo> info) {
    BNView *v = drop_target(info);
    drag_over(nil);
    if (!v) return NO;
    NSPasteboard *board = info.draggingPasteboard;
    NSMutableArray *paths = [NSMutableArray array];
#ifdef GNUSTEP
    [paths addObjectsFromArray:[board propertyListForType:NSFilenamesPboardType] ?: @[]];
#else
    for (NSURL *u in [board readObjectsForClasses:@[[NSURL class]] options:@{NSPasteboardURLReadingFileURLsOnlyKey: @(YES)}]) {
        if (u.path) [paths addObject:u.path];
    }
#endif
    if (paths.count) {
        /* A name may hold a line break but never this. */
        bn_push((BnEvent){.kind = BN_EV_DROP_FILES, .id = v->nid, .text = [paths componentsJoinedByString:@"\x1f"].UTF8String});
        return YES;
    }
    NSString *text = [board stringForType:NSPasteboardTypeString];
    if (!text) return NO;
    bn_push((BnEvent){.kind = BN_EV_DROP_TEXT, .id = v->nid, .text = text.UTF8String});
    return YES;
}

/* ---- where AppKit hands things over ---- */

@implementation BNView (Input)
- (BOOL)acceptsFirstResponder { return invited == self; }
- (BOOL)acceptsFirstMouse:(NSEvent *)e { (void)e; return YES; }
- (BOOL)mouseDownCanMoveWindow { return NO; }
- (void)mouseDown:(NSEvent *)e { mouse_down(e); }
- (void)mouseDragged:(NSEvent *)e { mouse_dragged(e); }
- (void)mouseUp:(NSEvent *)e { mouse_up(e); }
- (void)mouseMoved:(NSEvent *)e { mouse_moved(e); }
- (void)rightMouseDown:(NSEvent *)e { context(e); }
- (void)rightMouseUp:(NSEvent *)e { (void)e; }
- (void)scrollWheel:(NSEvent *)e { wheel(e); }
- (void)keyDown:(NSEvent *)e { type_key(self, e); }
- (void)keyUp:(NSEvent *)e { bn_key(e); }
- (void)flagsChanged:(NSEvent *)e { bn_key(e); }
- (void)copy:(id)sender {
    (void)sender;
    if (!text || !selected.length) return;
    NSPasteboard *b = NSPasteboard.generalPasteboard;
    [b declareTypes:@[NSPasteboardTypeString] owner:nil];
    [b setString:[text.shown substringWithRange:selected] forType:NSPasteboardTypeString];
}
- (void)selectAll:(id)sender {
    (void)sender;
    if (!text) return;
    selected = NSMakeRange(0, text.shown.length);
    bn_view_change(self, YES);
}
- (BOOL)validateMenuItem:(NSMenuItem *)i {
    if (sel_isEqual(i.action, @selector(copy:))) return text && selected.length > 0;
    if (sel_isEqual(i.action, @selector(selectAll:))) return text && text->head.selectable;
    return YES;
}
- (NSComparisonResult)compareInTree:(BNView *)other {
    NSMutableArray *a = [NSMutableArray array], *b = [NSMutableArray array];
    for (BNView *v = self; v; v = bn_parent(v)) [a insertObject:v atIndex:0];
    for (BNView *v = other; v; v = bn_parent(v)) [b insertObject:v atIndex:0];
    for (NSUInteger i = 0; i < a.count && i < b.count; i++) {
        if (a[i] == b[i]) continue;
        NSArray *all = i ? bn_children(a[i - 1]) : bn_children(bn_stage);
        return [all indexOfObject:a[i]] < [all indexOfObject:b[i]] ? NSOrderedAscending : NSOrderedDescending;
    }
    return a.count < b.count ? NSOrderedAscending : a.count > b.count ? NSOrderedDescending : NSOrderedSame;
}
@end

@implementation BNStage {
    NSTrackingArea *_moves, *_cursor;
}
- (void)setFrameSize:(NSSize)s {
    BOOL new_size = !NSEqualSizes(s, self.frame.size);
    [super setFrameSize:s];
    if (new_size) bn_push_env();
}
- (NSView *)hitTest:(NSPoint)p {
    NSPoint q = [self.superview convertPoint:p toView:nil];
    return NSPointInRect(on_stage(q), self.bounds) ? view_at(q) : nil;
}
#ifndef GNUSTEP
- (void)updateTrackingAreas {
    [super updateTrackingAreas];
    if (_moves) return;
    _moves = [[NSTrackingArea alloc] initWithRect:NSZeroRect options:NSTrackingMouseMoved | NSTrackingMouseEnteredAndExited | NSTrackingActiveAlways | NSTrackingInVisibleRect owner:self userInfo:nil];
    _cursor = [[NSTrackingArea alloc] initWithRect:NSZeroRect options:NSTrackingCursorUpdate | NSTrackingActiveInKeyWindow | NSTrackingInVisibleRect owner:self userInfo:nil];
    [self addTrackingArea:_moves];
    [self addTrackingArea:_cursor];
}
#endif
- (void)viewDidMoveToWindow { [super viewDidMoveToWindow]; bn_push_env(); }
- (void)viewDidChangeBackingProperties { [super viewDidChangeBackingProperties]; bn_surroundings_changed(); }
#ifndef GNUSTEP
- (void)viewDidChangeEffectiveAppearance { [super viewDidChangeEffectiveAppearance]; bn_surroundings_changed(); }
#endif
- (void)mouseEntered:(NSEvent *)e { mouse_moved(e); }
- (void)mouseExited:(NSEvent *)e {
    (void)e;
    pointer_in = NO;
    if (!pointer.held) hover_at(NSMakePoint(0, 0), NO);
}
- (void)cursorUpdate:(NSEvent *)e { (void)e; bn_show_cursor(); }
- (NSDragOperation)draggingEntered:(id<NSDraggingInfo>)info { return bn_drag(info, YES); }
- (NSDragOperation)draggingUpdated:(id<NSDraggingInfo>)info { return bn_drag(info, YES); }
- (void)draggingExited:(id<NSDraggingInfo>)info { bn_drag(info, NO); }
- (BOOL)performDragOperation:(id<NSDraggingInfo>)info { return bn_drop(info); }
@end

@implementation BNWindow {
    int _depth;
}
- (BOOL)canBecomeKeyWindow { return YES; }
- (BOOL)canBecomeMainWindow { return YES; }
- (void)sendEvent:(NSEvent *)e {
    switch (e.type) {
    case NSEventTypeLeftMouseDown: case NSEventTypeRightMouseDown: case NSEventTypeOtherMouseDown:
        swallow = press_outside(e);
        if (swallow) return;
        by_keys = NO;
        break;
    case NSEventTypeKeyDown:
        /* The app may move the focus itself, as with the arrow keys in a menu. */
        if (!(e.modifierFlags & (NSEventModifierFlagCommand | NSEventModifierFlagControl | NSEventModifierFlagOption))) by_keys = YES;
        break;
    case NSEventTypeLeftMouseDragged: case NSEventTypeRightMouseDragged: case NSEventTypeOtherMouseDragged:
    case NSEventTypeLeftMouseUp: case NSEventTypeRightMouseUp: case NSEventTypeOtherMouseUp:
        if (swallow) return;
        break;
    default: break;
    }
    [super sendEvent:e];
}
/* Editing ends and begins inside of one call: the app hears of the focus when it is over. */
- (BOOL)makeFirstResponder:(NSResponder *)r {
    _depth++;
    BOOL done = [super makeFirstResponder:r];
    if (--_depth == 0) bn_focus_changed();
    return done;
}
/* Keys while nothing has the focus. */
- (void)keyDown:(NSEvent *)e { bn_key(e); }
- (void)keyUp:(NSEvent *)e { bn_key(e); }
- (void)flagsChanged:(NSEvent *)e { bn_key(e); }

- (BOOL)windowShouldClose:(id)sender {
    (void)sender;
    bn_push((BnEvent){.kind = BN_EV_CLOSE});
    return NO; /* the app closes the window with bn_close */
}
- (void)windowDidBecomeKey:(NSNotification *)n { (void)n; bn_push_env(); bn_focus_changed(); }
- (void)windowDidResignKey:(NSNotification *)n { (void)n; bn_push_env(); bn_focus_changed(); }
@end
