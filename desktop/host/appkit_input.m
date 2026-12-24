// Ported from nsh crates/nsh-platform-macos/src/{input,keyboard,window,popup,file_drop,cursor,text_input}.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
/* Pointer, keys, focus, overlays and drops. AppKit finds views by their frames and knows neither
 * transforms nor what a node lets through, so the stage takes every event of its nodes, finds the
 * node itself and goes up from it. AppKit's own controls get theirs directly. */
#import "appkit_host.h"
#include <math.h>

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

NSRect bn_in_sight(BNView *v) { return CGRectApplyAffineTransform(bn_stage.bounds, CGAffineTransformInvert(to_stage(v))); }

static BOOL contains(BNView *v, NSPoint local) { return local.x >= 0 && local.y >= 0 && local.x < v.bounds.size.width && local.y < v.bounds.size.height; }

/* The node at `p`, a point in the space of the parent of `v`. Children may reach out of `v`
 * unless it clips them. A disabled node is there as well: what is behind it is not meant. */
static BNView *hit_in(BNView *v, NSPoint p) {
    if (v.isHidden || v->look.inert || v->wants & BN_NO_POINTER) return nil;
    p = CGPointApplyAffineTransform(p, CGAffineTransformInvert(bn_to_parent(v)));
    BOOL inside = contains(v, p);
    if (!inside && v->wrap) return nil;
    for (BNView *c in bn_children(v).reverseObjectEnumerator) {
        BNView *found = hit_in(c, p);
        if (found) return found;
    }
    return inside ? v : nil;
}

static BOOL is_modal(BNView *v) { return v->layer_no > 0 && v->wants & BN_MODAL; }

BNView *bn_hit(NSPoint in_window) {
    NSPoint p = on_stage(in_window);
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

/* Whether the user is at the keyboard, so that the focus should show, and pressed Tab last. */
static BOOL by_keys, by_tab;
static __weak BNView *last;
static __weak BNView *space_on; /* the node that the space bar holds down */

static void set_active(BNView *v, BOOL on) {
    if (v->active == on) return;
    v->active = on;
    if (v->wants & BN_WANTS_ACTIVE) bn_say(v, (BnEvent){.kind = BN_EV_ACTIVE, .a = on});
}

static void let_space_go(void) {
    BNView *v = space_on;
    space_on = nil;
    if (v) set_active(v, NO);
}

/* The focus stays where it is when the window goes to the back. */
void bn_focus_changed(void) {
    BNView *was = last, *now = bn_owner(bn_window.firstResponder);
    if (bn_applying || (was && was->silent)) return;
    if (now == was && (!now || now->focused)) return;
    last = now;
    if (space_on != now) let_space_go();
    if (was && was != now && was->focused) {
        was->focused = NO;
        if (was->wants & BN_WANTS_FOCUS) bn_say(was, (BnEvent){.kind = BN_EV_FOCUS});
        if (was->text && was->selected.length) { was->selected = NSMakeRange(0, 0); bn_view_change(was, YES); }
    }
    if (now && !now->focused) {
        now->focused = YES;
        /* A field always shows where one types. */
        if (now->wants & BN_WANTS_FOCUS) bn_say(now, (BnEvent){.kind = BN_EV_FOCUS, .a = 1, .b = by_keys || now->edit});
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

/* Tab into a field selects what is in it, also when it is the app that moves the focus then. */
void bn_apply_focus(BNView *v) { if (v) give_focus(v, by_tab); }

BOOL bn_has_focus(BNView *v) {
    BNView *f = bn_owner(bn_window.firstResponder);
    while (f && f != v) f = bn_parent(f);
    return f != nil;
}

void bn_drop_focus(BNView *v) { if (bn_has_focus(v)) [bn_window makeFirstResponder:nil]; }

static BNView *overlay_of(BNView *v) {
    while (v && v->parent_id) v = bn_parent(v);
    return v && v->layer_no > 0 ? v : nil;
}

static BNView *top_overlay(void) {
    for (BNView *v in bn_children(bn_stage).reverseObjectEnumerator) {
        if (v->layer_no == 0) return nil;
        if (!(v->wants & BN_PASSIVE)) return v;
    }
    return nil;
}

/* Whether the page is out of reach. Then the app moves the focus on Tab. */
static BOOL modal_open(void) {
    for (BNView *v in bn_children(bn_stage)) if (is_modal(v)) return YES;
    return NO;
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

static BOOL is_letter(NSString *s) { return s.length && [s rangeOfComposedCharacterSequenceAtIndex:0].length == s.length; }

static BOOL prints(unichar c) { return c >= 0x20 && !(c >= 0x7f && c < 0xa0) && !(c >= 0xe000 && c <= 0xf8ff); }

/* The character on a key of an American keyboard. On a Greek or Russian one, Command and the key
 * with C on it is still Command+C. */
static NSString *latin(NSEvent *e) {
    static const char keys[] = "asdfhgzxcv\0bqweryt123465=97-80]ou[ip\0lj'k;\\,/nm.\0\0`";
    unsigned short code = e.keyCode;
    char c = code < sizeof keys ? keys[code] : 0;
    if (!c) return nil;
    NSString *s = [NSString stringWithFormat:@"%c", c];
    return e.modifierFlags & NSEventModifierFlagShift ? s.uppercaseString : s;
}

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
    /* Command and Control change the characters, and what Option types is not what the key says. */
    if (!(e.modifierFlags & (NSEventModifierFlagCommand | NSEventModifierFlagControl | NSEventModifierFlagOption))) return typed.length && prints([typed characterAtIndex:0]) ? typed : prints(c) ? plain : nil;
    return (c > 0x7f ? latin(e) : nil) ?: prints(c) ? plain : nil;
}

/* What a key types into a field. */
static NSString *typed_by(NSEvent *e, NSString *name) {
    NSEventModifierFlags f = e.modifierFlags;
    if (f & (NSEventModifierFlagCommand | NSEventModifierFlagControl) || !is_letter(name)) return @"";
    if (!(f & NSEventModifierFlagOption)) return name;
    NSString *s = e.characters;
    return s.length && prints([s characterAtIndex:0]) ? s : @"";
}

static void push_key(BNView *v, NSString *name, NSString *typed, uint32_t mods, BOOL down, BOOL repeat) {
    NSString *text = [NSString stringWithFormat:@"%@\x1f%@", name, typed ?: @""];
    bn_push((BnEvent){.kind = BN_EV_KEY, .id = v ? v->nid : 1, .a = down, .b = repeat, .mods = mods, .text = text.UTF8String});
}

/* The menu key opens the menu of the nearest view that has one, at its lower corner. */
BOOL bn_open_context(BNView *v) {
    while (v && !(v->wants & BN_WANTS_CONTEXT)) v = bn_parent(v);
    if (!v) return NO;
    BOOL rtl = NSApp.userInterfaceLayoutDirection == NSUserInterfaceLayoutDirectionRightToLeft;
    bn_say(v, (BnEvent){.kind = BN_EV_CONTEXT, .a = rtl ? v.bounds.size.width : 0, .b = v.bounds.size.height});
    return YES;
}

/* Returns whether the key did something here instead of going to the app. Keys go to the focused
 * node, or to the page when nothing has the focus. */
static BOOL send_key(NSString *name, NSString *typed, uint32_t mods, BOOL down, BOOL repeat) {
    BNView *v = bn_owner(bn_window.firstResponder), *over = top_overlay();
    BOOL enter = [name isEqual:@"Enter"], space = [name isEqual:@" "];
    if (!down && space && space_on) {
        BNView *held = space_on;
        BOOL still = held->active;
        let_space_go();
        if (still) bn_press(held);
        return YES;
    }
    if (down && !mods && over && [name isEqual:@"Escape"]) {
        bn_say(over, (BnEvent){.kind = BN_EV_DISMISS});
        return YES;
    }
    if ((enter || space) && v && !(mods & ~(uint32_t)BN_SHIFT)) {
        /* AppKit's own controls know the space bar only. */
        if (enter && v->kind == BN_KIND_CONTROL && v->inner && v->control <= BN_SWITCH) {
            if (down && !repeat) bn_press_control(v);
            return YES;
        }
        if (!v->edit && v->wants & BN_WANTS_PRESS && !(v->wants & BN_WANTS_KEYS)) {
            if (!down || repeat) return YES;
            /* The space bar holds it down, like the pointer. */
            if (space) { space_on = v; set_active(v, YES); } else bn_press(v);
            return YES;
        }
    }
    if (down && ([name isEqual:@"ContextMenu"] || ([name isEqual:@"F10"] && mods == BN_SHIFT)) && bn_open_context(v)) return YES;
    push_key(v, name, typed, mods, down, repeat);
    return NO;
}

static BOOL is_plain_tab(NSString *name, uint32_t mods) { return [name isEqual:@"Tab"] && !(mods & ~(uint32_t)BN_SHIFT); }

/* Moves the focus where the app does not do it. */
static void after_key(NSString *name, uint32_t mods) {
    if (!BN_ENV_CORE_KEYS && is_plain_tab(name, mods) && !modal_open()) bn_move_focus((mods & BN_SHIFT) != 0);
}

void bn_type_key(NSString *name, uint32_t mods) {
    static NSString *const modifiers[] = {@"Shift", @"Control", @"Alt", @"Meta", @"CapsLock"};
    BOOL modifier = NO;
    for (size_t i = 0; i < sizeof modifiers / sizeof *modifiers; i++) if ([name isEqual:modifiers[i]]) modifier = YES;
    if (!modifier) { by_keys = YES; by_tab = is_plain_tab(name, mods); }
    NSString *typed = !(mods & ~(uint32_t)BN_SHIFT) && is_letter(name) ? name : @"";
    if (!send_key(name, typed, mods, YES, NO)) after_key(name, mods);
    send_key(name, typed, mods, NO, NO);
}

/* A modifier comes with the flags as they are after it; the app gets those before. */
static NSEventModifierFlags held;

static void modifier_key(NSEvent *e) {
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
    if (name && !send_key(name, typed ?: typed_by(e, name), mods, YES, e.isARepeat)) after_key(name, mods);
}

void bn_key(NSEvent *e) {
    if (e.type == NSEventTypeFlagsChanged) modifier_key(e);
    else if (e.type == NSEventTypeKeyDown) key_down(e, nil);
    else if (e.type == NSEventTypeKeyUp) {
        NSString *name = key_name(e);
        if (name) send_key(name, typed_by(e, name), mods_of(e.modifierFlags), NO, NO);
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
static __weak BNView *linked; /* the text whose link was pressed */
static NSString *link_down;

static BOOL swallow; /* this press only closed an overlay */
static BOOL pointer_in, stale;
static NSArray<BNView *> *hovered; /* from the page to the node under the pointer */
static __weak BNView *drop_on;     /* the node that something is dragged over */

void bn_set_hovered(BNView *v, BOOL on) {
    if (v->hovered == on || !(v->wants & BN_WANTS_HOVER)) return;
    v->hovered = on;
    bn_say(v, (BnEvent){.kind = BN_EV_HOVER, .a = on});
}

/* code: the phase in the low byte (0 down, 1 move, 2 up, 3 cancel, 4 hover), then the button. */
static void push_pointer(BNView *v, uint32_t phase, NSPoint in_window, NSEventModifierFlags f, NSInteger clicks) {
    NSPoint p = bn_local(v, in_window);
    bn_say(v, (BnEvent){.kind = BN_EV_POINTER, .a = p.x, .b = p.y, .c = (double)clicks, .mods = mods_of(f), .code = phase});
}

/* The link of a text that is under the pointer, or nil. */
static NSString *link_at(BNView *v, NSPoint in_window) {
    if (!v->text) return nil;
    NSRect in = bn_inside(v);
    NSPoint p = bn_local(v, in_window);
    return [v->text linkAt:NSMakePoint(p.x - in.origin.x, p.y - in.origin.y)];
}

/* A text with links is not pressed itself: its links are. */
static BOOL pressable(BNView *v) { return v->wants & BN_WANTS_PRESS && !(v->text && v->text->has_links); }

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

static void hover_at(NSPoint in_window, BOOL in) {
    NSMutableArray<BNView *> *now = [NSMutableArray array];
    for (BNView *v = in ? usable(bn_hit(in_window)) : nil; v; v = bn_parent(v)) [now addObject:v];
    now = [now.reverseObjectEnumerator.allObjects mutableCopy];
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
    if (linked == v) linked = nil;
    if (space_on == v) space_on = nil;
    if (drop_on == v) drop_on = nil;
    if ([hovered containsObject:v]) {
        NSMutableArray *rest = [hovered mutableCopy];
        [rest removeObject:v];
        hovered = rest;
    }
    stale = YES;
}

/* The core forgets what a view no longer wants to hear of, so nobody waits for its end. */
void bn_unwanted(BNView *v) {
    BOOL on = bn_enabled(v);
    uint32_t told = on ? v->wants : 0;
    if (!(told & BN_WANTS_HOVER)) v->hovered = NO;
    if (!(told & BN_WANTS_ACTIVE)) v->active = NO;
    if (!(told & BN_WANTS_PRESS)) {
        if (pointer.presses == v) pointer.presses = nil;
        if (space_on == v) space_on = nil;
    }
    if (!(told & BN_WANTS_POINTER) && pointer.drags == v) pointer.drags = nil;
    if (!on) bn_drop_focus(v);
    else if (bn_owner(bn_window.firstResponder) == v && !takes_focus(v) && !(v->text && v->text->head.selectable)) [bn_window makeFirstResponder:nil];
}

/* A press beside the open overlays closes those above what was pressed and does nothing else. */
static BOOL press_outside(NSEvent *e) {
    if (!NSPointInRect(on_stage(e.locationInWindow), bn_stage.bounds)) return NO;
    BNView *hit = bn_hit(e.locationInWindow), *in = overlay_of(hit);
    /* A press on a notice is not one beside what is open. */
    if (in && in->wants & BN_PASSIVE) return NO;
    NSString *on = [NSString stringWithFormat:@"%llu", (unsigned long long)(hit ? hit->nid : 0)];
    BOOL any = NO;
    for (BNView *v in bn_children(bn_stage).reverseObjectEnumerator) {
        if (v == in || v->layer_no == 0) break;
        if (v->wants & BN_PASSIVE) continue;
        bn_say(v, (BnEvent){.kind = BN_EV_DISMISS, .a = 1, .text = on.UTF8String});
        if (!(v->wants & BN_PRESS_THROUGH)) any = YES;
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
    if (!hit || !bn_enabled(hit)) return NO;
    for (BNView *v = hit; v; v = bn_parent(v)) {
        if (v->wants & BN_WANTS_CONTEXT) {
            NSPoint p = bn_local(v, e.locationInWindow);
            bn_say(v, (BnEvent){.kind = BN_EV_CONTEXT, .a = p.x, .b = p.y});
            return YES;
        }
        if (selectable(v)) { open_text_menu(v, e); return YES; }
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
static void let_go(NSPoint in_window, NSEventModifierFlags f) {
    BNView *d = pointer.drags, *p = pointer.presses;
    pointer.drags = pointer.presses = pointer.selects = linked = nil;
    pointer.held = NO;
    if (d) push_pointer(d, 3, in_window, f, 1);
    if (p) set_active(p, NO);
}

static void mouse_down(NSEvent *e) {
    let_go(e.locationInWindow, e.modifierFlags);
    if (e.modifierFlags & NSEventModifierFlagControl && context(e)) return;
    BNView *claims = nil, *focus = nil, *hit = bn_hit(e.locationInWindow);
    pointer.held = YES;
    by_keys = by_tab = NO;
    /* A press on a disabled view is not meant for what is around it. */
    if (!hit || !bn_enabled(hit)) return;
    /* One between a field and its border is meant for the field. */
    if (hit->edit) { bn_focus(hit); return; }
    for (BNView *v = hit; v && !claims; v = bn_parent(v)) {
        if (!focus && takes_focus(v) && !v->edit && v->kind != BN_KIND_CONTROL) focus = v;
        link_down = link_at(v, e.locationInWindow);
        if (link_down) { linked = v; if (focus) bn_focus(focus); return; }
        if (selectable(v) || pressable(v) || v->wants & (BN_WANTS_POINTER | BN_WINDOW_DRAG)) claims = v;
    }
    if (claims && !selectable(claims) && claims->wants & BN_WINDOW_DRAG && !pressable(claims)) {
        drag_window(e);
        return;
    }
    if (claims && claims->wants & BN_WANTS_POINTER) {
        pointer.drags = claims;
        push_pointer(claims, 0, e.locationInWindow, e.modifierFlags, e.clickCount);
    }
    if (focus) bn_focus(focus);
    if (claims && pressable(claims)) {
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
    if (d) push_pointer(d, 1, e.locationInWindow, e.modifierFlags, 1);
    if (s) { [s autoscroll:e]; select_to(s, e); }
    hover_at(e.locationInWindow, NSPointInRect(on_stage(e.locationInWindow), bn_stage.bounds));
}

static void mouse_up(NSEvent *e) {
    BNView *d = pointer.drags, *p = pointer.presses, *l = linked;
    pointer.drags = pointer.presses = pointer.selects = linked = nil;
    pointer.held = NO;
    if (d) push_pointer(d, 2, e.locationInWindow, e.modifierFlags, 1);
    if (p) {
        set_active(p, NO);
        if (contains(p, bn_local(p, e.locationInWindow)) && pressable(p) && bn_enabled(p)) bn_say(p, (BnEvent){.kind = BN_EV_PRESS, .a = (double)MAX(e.clickCount, 1), .mods = mods_of(e.modifierFlags)});
    }
    /* A link opens where the button is let go, if that is still on it. */
    if (l && bn_enabled(l) && [link_down isEqual:link_at(l, e.locationInWindow)]) bn_press_link(l, link_down);
    stale = YES;
}

static void mouse_moved(NSEvent *e) {
    if (pointer.held && e.type == NSEventTypeMouseMoved) let_go(e.locationInWindow, e.modifierFlags);
    pointer_in = NSPointInRect(on_stage(e.locationInWindow), bn_stage.bounds);
    hover_at(e.locationInWindow, pointer_in);
    if (!pointer_in) return;
    for (BNView *v = hovered.lastObject; v; v = bn_parent(v)) if (v->wants & BN_WANTS_POINTER) push_pointer(v, 4, e.locationInWindow, e.modifierFlags, 1);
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
        for (BNView *v = usable(bn_hit(e.locationInWindow)); v && !to; v = bn_parent(v)) {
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
        bn_say(to, (BnEvent){.kind = BN_EV_WHEEL, .a = 0 - e.scrollingDeltaX, .b = 0 - e.scrollingDeltaY, .c = e.hasPreciseScrollingDeltas, .mods = mods_of(e.modifierFlags)});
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
        if (link_at(v, bn_window.mouseLocationOutsideOfEventStream)) { [NSCursor.pointingHandCursor set]; return; }
        if (selectable(v)) { [NSCursor.IBeamCursor set]; return; }
        if (v->inner && !v->holder) return;
    }
    [NSCursor.arrowCursor set];
}

/* ---- drops ---- */

static void drag_over(BNView *v) {
    BNView *was = drop_on;
    if (was == v) return;
    if (was) bn_say(was, (BnEvent){.kind = BN_EV_DRAG_OVER});
    if (v) bn_say(v, (BnEvent){.kind = BN_EV_DRAG_OVER, .a = 1});
    drop_on = v;
}

static BNView *drop_target(id<NSDraggingInfo> info) {
    BNView *v = usable(bn_hit(info.draggingLocation));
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
        bn_say(v, (BnEvent){.kind = BN_EV_DROP_FILES, .text = [paths componentsJoinedByString:@"\x1f"].UTF8String});
        return YES;
    }
    NSString *text = [board stringForType:NSPasteboardTypeString];
    if (!text) return NO;
    bn_say(v, (BnEvent){.kind = BN_EV_DROP_TEXT, .text = text.UTF8String});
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
    bn_copy([text.shown substringWithRange:selected]);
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
    if (!new_size) return;
    bn_look_again(nil);
    bn_push_env();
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
        by_keys = by_tab = NO;
        swallow = press_outside(e);
        if (swallow) return;
        break;
    case NSEventTypeKeyDown:
        /* The app may move the focus itself, as with the arrow keys in a menu. */
        if (!(e.modifierFlags & (NSEventModifierFlagCommand | NSEventModifierFlagControl | NSEventModifierFlagOption))) by_keys = YES;
        by_tab = is_plain_tab(key_name(e), mods_of(e.modifierFlags));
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
/* What is held down now was not pressed here. */
- (void)windowDidBecomeKey:(NSNotification *)n {
    (void)n;
    held = NSEvent.modifierFlags;
    bn_push_env();
}
/* What is held down will be let go elsewhere. */
- (void)windowDidResignKey:(NSNotification *)n {
    (void)n;
    let_go(self.mouseLocationOutsideOfEventStream, 0);
    let_space_go();
    bn_push_env();
}
@end
