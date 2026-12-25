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

NSRect bn_on_screen(BNView *v, NSRect r) {
    NSWindow *w = v.window;
    return w ? [w convertRectToScreen:[bn_stage convertRect:CGRectApplyAffineTransform(r, to_stage(v)) toView:nil]] : NSZeroRect;
}

NSRect bn_in_sight(BNView *v) { return CGRectApplyAffineTransform(bn_stage.bounds, CGAffineTransformInvert(to_stage(v))); }

static BOOL contains(BNView *v, NSPoint local) { return local.x >= 0 && local.y >= 0 && local.x < v.bounds.size.width && local.y < v.bounds.size.height; }

/* `contains` for a view that takes presses beyond its edges. */
static BOOL reaches(BNView *v, NSPoint local) {
    const BnSides *more = &v->touch.slop;
    return local.x >= -more->left && local.y >= -more->top && local.x < v.bounds.size.width + more->right && local.y < v.bounds.size.height + more->bottom;
}

/* The node at `p`, a point in the space of the parent of `v`. Children may reach out of `v`
 * unless it clips them. A disabled node is there as well: what is behind it is not meant. `open` says
 * whether what is around it lets it be pointed at, which one with BN_FINDS_ALL does not mind. */
static BNView *hit_in(BNView *v, NSPoint p, BOOL open) {
    if (v.isHidden) return nil;
    open = v->touch.finds == BN_FINDS_ALL || (open && !v->look.inert && !(v->wants & BN_NO_POINTER));
    p = CGPointApplyAffineTransform(p, CGAffineTransformInvert(bn_to_parent(v)));
    if (contains(v, p) || !v->wrap) {
        for (BNView *c in bn_children(v).reverseObjectEnumerator) {
            BNView *found = hit_in(c, p, open && v->touch.finds != BN_FINDS_ITSELF);
            if (found) return found;
        }
    }
    return open && v->touch.finds != BN_FINDS_INSIDE && reaches(v, p) ? v : nil;
}

static BOOL is_modal(BNView *v) { return v->layer_no > 0 && v->wants & BN_MODAL; }

BNView *bn_hit(NSPoint in_window) {
    NSPoint p = on_stage(in_window);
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

/* The view that AppKit sends the event to. */
static NSView *view_at(NSPoint in_window) {
    BNView *v = bn_hit(in_window);
    /* The bars of a scrolling view lie over what it holds. */
    for (BNView *s = v; s; s = bn_parent(s)) {
        if (!s->holder) continue;
        NSScrollView *area = (NSScrollView *)s->inner;
        /* Also in what is scaled or turned: the bar finds its place by itself. */
        NSView *h = [area hitTest:bn_local(s, in_window)];
        if ([h isKindOfClass:[NSScroller class]] && h.superview == area) return h;
    }
    /* In what is scaled or turned AppKit would look elsewhere: its views there get the mouse from here. */
    if (v && v->inner && !v->holder && !bn_is_bent(v)) {
        NSView *h = [v->inner hitTest:[v convertPoint:in_window fromView:nil]];
        if (h) return h;
    }
    return v ?: bn_stage;
}

uint32_t bn_mods(NSEventModifierFlags f) {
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

static __weak BNView *pressed_from;
BNView *bn_focused_before(void) { return pressed_from; }

BNView *bn_focused(void) { return bn_owner(bn_window.firstResponder); }

/* The focus stays where it is when the window goes to the back. */
void bn_focus_changed(void) {
    BNView *was = last, *now = bn_focused();
    if (bn_applying || (was && was->silent)) return;
    if (now == was && (!now || now->focused)) return;
    last = now;
    if (space_on != now) let_space_go();
    if (was && was != now && was->focused) {
        was->focused = NO;
        if (was->wants & BN_WANTS_FOCUS) bn_say(was, (BnEvent){.kind = BN_EV_FOCUS});
        if (was->text && was->selected.length) { was->selected = NSMakeRange(0, 0); bn_view_change(was, YES); }
        bn_stop_composing(was);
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

/* The place of a key on the keyboard, whatever is printed on it. */
NSString *bn_place_name(unsigned short code) {
    static NSString *const names[] = {
        @"KeyA", @"KeyS", @"KeyD", @"KeyF", @"KeyH", @"KeyG", @"KeyZ", @"KeyX", @"KeyC", @"KeyV", @"IntlBackslash", @"KeyB", @"KeyQ", @"KeyW", @"KeyE", @"KeyR",
        @"KeyY", @"KeyT", @"Digit1", @"Digit2", @"Digit3", @"Digit4", @"Digit6", @"Digit5", @"Equal", @"Digit9", @"Digit7", @"Minus", @"Digit8", @"Digit0", @"BracketRight", @"KeyO",
        @"KeyU", @"BracketLeft", @"KeyI", @"KeyP", @"Enter", @"KeyL", @"KeyJ", @"Quote", @"KeyK", @"Semicolon", @"Backslash", @"Comma", @"Slash", @"KeyN", @"KeyM", @"Period",
        @"Tab", @"Space", @"Backquote", @"Backspace", [0x35] = @"Escape", @"MetaRight", @"MetaLeft", @"ShiftLeft", @"CapsLock", @"AltLeft", @"ControlLeft", @"ShiftRight", @"AltRight", @"ControlRight", @"Fn",
        [0x40] = @"F17", @"NumpadDecimal", [0x43] = @"NumpadMultiply", [0x45] = @"NumpadAdd", [0x47] = @"NumLock", [0x4b] = @"NumpadDivide", @"NumpadEnter", [0x4e] = @"NumpadSubtract", @"F18",
        @"F19", @"NumpadEqual", @"Numpad0", @"Numpad1", @"Numpad2", @"Numpad3", @"Numpad4", @"Numpad5", @"Numpad6", @"Numpad7", @"F20", @"Numpad8", @"Numpad9", @"IntlYen", @"IntlRo", @"NumpadComma",
        @"F5", @"F6", @"F7", @"F3", @"F8", @"F9", @"Lang2", @"F11", @"Lang1", @"F13", @"F16", @"F14", [0x6d] = @"F10", @"ContextMenu", @"F12", [0x71] = @"F15",
        @"Help", @"Home", @"PageUp", @"Delete", @"F4", @"End", @"F2", @"PageDown", @"F1", @"ArrowLeft", @"ArrowRight", @"ArrowDown", @"ArrowUp"};
    return (code < sizeof names / sizeof *names ? names[code] : nil) ?: @"";
}

static NSString *place_of(NSEvent *e) {
#ifdef GNUSTEP
    (void)e;
    return @""; /* its numbers are those of X11 */
#else
    return bn_place_name(e.keyCode);
#endif
}

/* What a key types without modifiers, in the layout at work. */
static NSString *base_of(NSEvent *e) {
    if (!e || e.type == NSEventTypeFlagsChanged) return @"";
    NSString *s = nil;
#ifndef GNUSTEP
    if (@available(macOS 10.15, *)) s = [e charactersByApplyingModifiers:0];
#endif
    if (!s) s = e.charactersIgnoringModifiers.lowercaseString;
    return is_letter(s) && prints([s characterAtIndex:0]) ? s : @"";
}

/* The name of a key as on the web, or nil if it has none. */
NSString *bn_key_name(NSEvent *e) {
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

/* What BN_EV_KEY says in `c`. */
enum { COMPOSES = 1, TAKEN_AWAY = 2, WAITS = 4 };

/* The keys that are down, by their numbers: when the window loses the keyboard nobody says that they come up. */
static NSMutableDictionary<NSNumber *, NSString *> *down_keys;

static double age_of(NSEvent *e) {
    double ago = e.timestamp > 0 ? (NSProcessInfo.processInfo.systemUptime - e.timestamp) * 1000 : 0;
    return ago > 0 && ago < 10000 ? ago : 0;
}

static void push_key(BNView *v, NSEvent *e, NSString *name, NSString *typed, uint32_t mods, BOOL down, BOOL repeat, int more) {
    if (down && e && bn_is_passed(e)) return;
    NSString *text = [NSString stringWithFormat:@"%@\x1f%@\x1f%@\x1f%@", name, typed ?: @"", e ? place_of(e) : @"", base_of(e)];
    if (e) {
        if (!down_keys) down_keys = [NSMutableDictionary dictionary];
        if (down) down_keys[@(e.keyCode)] = text; else [down_keys removeObjectForKey:@(e.keyCode)];
    }
    if (bn_is_composing(v)) more |= COMPOSES;
    bn_push((BnEvent){.kind = BN_EV_KEY, .id = v ? v->nid : 1, .a = down, .b = repeat, .c = more, .mods = mods, .text = text, .ago = e ? age_of(e) : 0});
}

/* What is held down will be let go elsewhere. */
static void let_keys_go(void) {
    NSArray<NSString *> *all = down_keys.allValues;
    [down_keys removeAllObjects];
    BNView *v = bn_focused();
    for (NSString *text in all) bn_push((BnEvent){.kind = BN_EV_KEY, .id = v ? v->nid : 1, .c = TAKEN_AWAY, .text = text});
}

/* The menu key opens the menu of the nearest view that has one, at its lower corner. */
BOOL bn_open_context(BNView *v) {
    while (v && !(v->wants & BN_WANTS_CONTEXT)) v = bn_parent(v);
    if (!v) return NO;
    bn_say(v, (BnEvent){.kind = BN_EV_CONTEXT, .a = bn_is_rtl() ? v.bounds.size.width : 0, .b = v.bounds.size.height});
    return YES;
}

/* Assistive tools ask with these for more or for less. */
void bn_ask_for_key(BNView *v, NSString *name) {
    push_key(v, nil, name, @"", 0, YES, NO, 0);
    push_key(v, nil, name, @"", 0, NO, NO, 0);
}

/* ---- the selection in a text ---- */

static BOOL selectable(BNView *v) { return v && v->text && v->text->head.selectable; }

/* From one end to the other, of which only `moving` changes from now on. */
static void select_between(BNView *v, NSUInteger fixed, NSUInteger moving) {
    v->fixed = fixed;
    v->moving = moving;
    NSRange r = NSMakeRange(MIN(fixed, moving), MAX(fixed, moving) - MIN(fixed, moving));
    if (NSEqualRanges(r, v->selected)) return;
    v->selected = r;
    bn_view_change(v, YES);
}

/* What the keys do to the selection, as in AppKit's own texts: Shift and an arrow moves its end by a
 * letter or a line, with Option by a word or a paragraph, with Command as far as it goes. Shift with
 * Home and End reaches the ends of the text, and Escape clears it. */
static BOOL selection_key(BNView *v, NSString *name, uint32_t mods) {
    if (!selectable(v)) return NO;
    if ([name isEqual:@"Escape"] && !mods) {
        if (!v->selected.length) return NO;
        v->across = -1;
        select_between(v, v->moving, v->moving);
        return YES;
    }
    if (!(mods & BN_SHIFT) || mods & BN_CTRL) return NO;
    BOOL left = [name isEqual:@"ArrowLeft"], up = [name isEqual:@"ArrowUp"], home = [name isEqual:@"Home"];
    BOOL across = left || [name isEqual:@"ArrowRight"], down = up || [name isEqual:@"ArrowDown"], all = home || [name isEqual:@"End"];
    uint32_t more = mods & ~(uint32_t)BN_SHIFT;
    if ((!across && !down && !all) || (more && (all || (more != BN_ALT && more != BN_SUPER)))) return NO;
    BnStep step = all ? BN_BY_ALL : across ? (more == BN_ALT ? BN_BY_WORD : more == BN_SUPER ? BN_BY_LINE_END : BN_BY_LETTER)
                                           : (more == BN_ALT ? BN_BY_PARAGRAPH : more == BN_SUPER ? BN_BY_ALL : BN_BY_LINE);
    /* What is written from the right goes on to the left. */
    BOOL back = across ? left != [v->text rightToLeft:v->moving] : up || home;
    select_between(v, v->fixed, [v->text from:v->moving by:step back:back across:&v->across]);
    return YES;
}

/* Returns whether the key did something here instead of going to the app. Keys go to the focused
 * node, or to the page when nothing has the focus. `e` is what it came with, if anything. */
static BOOL send_key(NSEvent *e, NSString *name, NSString *typed, uint32_t mods, BOOL down, BOOL repeat) {
    BNView *v = bn_owner(bn_window.firstResponder), *over = top_overlay();
    BOOL enter = [name isEqual:@"Enter"], space = [name isEqual:@" "];
    if (!down && space && space_on) {
        BNView *held = space_on;
        BOOL still = held->active;
        let_space_go();
        if (still) bn_press(held);
        return YES;
    }
    /* A dialog over the text has the keys. */
    if (down && (!over || over == overlay_of(v)) && selection_key(v, name, mods)) return YES;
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
    push_key(v, e, name, typed, mods, down, repeat, 0);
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
    if (!send_key(nil, name, typed, mods, YES, NO)) after_key(name, mods);
    send_key(nil, name, typed, mods, NO, NO);
}

/* A modifier comes with the flags as they are after it, which do not tell the left one from the right one: its number
 * does. Caps Lock turns something on or off instead of being held. */
static NSEventModifierFlags held;
static NSMutableSet<NSNumber *> *held_codes;

static void modifier_key(NSEvent *e) {
    static const struct { NSEventModifierFlags flag; __unsafe_unretained NSString *name; unsigned short left, right; } keys[] = {
        {NSEventModifierFlagShift, @"Shift", 0x38, 0x3c}, {NSEventModifierFlagControl, @"Control", 0x3b, 0x3e}, {NSEventModifierFlagOption, @"Alt", 0x3a, 0x3d},
        {NSEventModifierFlagCommand, @"Meta", 0x37, 0x36}, {NSEventModifierFlagCapsLock, @"CapsLock", 0x39, 0x39}, {NSEventModifierFlagFunction, @"Fn", 0x3f, 0x3f}};
    NSEventModifierFlags now = e.modifierFlags;
    BOOL known = NO;
    if (!held_codes) held_codes = [NSMutableSet set];
#ifndef GNUSTEP
    NSNumber *code = @(e.keyCode);
    /* Those that were let go while a menu or another window had the keyboard: the flags know. */
    for (size_t i = 0; i < sizeof keys / sizeof *keys; i++) {
        for (int side = 0; side < 2; side++) {
            NSNumber *old = @(side ? keys[i].right : keys[i].left);
            if (now & keys[i].flag || [old isEqual:code] || ![held_codes containsObject:old]) continue;
            [held_codes removeObject:old];
            [down_keys removeObjectForKey:old];
            BNView *v = bn_focused();
            bn_push((BnEvent){.kind = BN_EV_KEY, .id = v ? v->nid : 1, .mods = bn_mods(now), .text = [NSString stringWithFormat:@"%@\x1f\x1f%@\x1f", keys[i].name, bn_place_name(old.unsignedShortValue)]});
        }
    }
    for (size_t i = 0; i < sizeof keys / sizeof *keys; i++) {
        if (e.keyCode != keys[i].left && e.keyCode != keys[i].right) continue;
        known = YES;
        BOOL on = (now & keys[i].flag) != 0, was = [held_codes containsObject:code], locks = keys[i].flag == NSEventModifierFlagCapsLock;
        /* With the other one still held the flag stays. */
        BOOL down = locks ? on : on && !was;
        if (!locks) { if (down) [held_codes addObject:code]; else if (was) [held_codes removeObject:code]; else break; /* it went down elsewhere */ }
        send_key(e, keys[i].name, @"", bn_mods(now), down, NO);
    }
#endif
    /* What the number does not say the flags do. That one is held without its key for F1 and the arrows. */
    for (size_t i = 0; i < sizeof keys / sizeof *keys && !known; i++) {
        BOOL down = (now & keys[i].flag) != 0;
        if (keys[i].flag == NSEventModifierFlagFunction || down == ((held & keys[i].flag) != 0)) continue;
        send_key(e, keys[i].name, @"", bn_mods(now), down, NO);
    }
    held = now;
}

static void key_down(NSEvent *e) {
    NSString *name = bn_key_name(e);
    uint32_t mods = bn_mods(e.modifierFlags);
    if (bn_types_elsewhere(e)) return;
    if (name && !send_key(e, name, typed_by(e, name), mods, YES, e.isARepeat)) after_key(name, mods);
}

void bn_key(NSEvent *e) {
    if (e.type == NSEventTypeFlagsChanged) modifier_key(e);
    else if (e.type == NSEventTypeKeyDown) key_down(e);
    else if (e.type == NSEventTypeKeyUp) {
        NSString *name = bn_key_name(e);
        if (name) send_key(e, name, typed_by(e, name), bn_mods(e.modifierFlags), NO, NO);
    }
}

void bn_send_waiting_key(NSEvent *e) {
    NSString *name = bn_key_name(e);
    push_key(bn_focused(), e, name, typed_by(e, name), bn_mods(e.modifierFlags), YES, e.isARepeat, WAITS);
}

BOOL bn_command_key(void) {
    NSEvent *e = bn_event();
    if (e.type == NSEventTypeKeyDown) key_down(e);
    return YES;
}

/* ---- typing into a node ---- */

/* A node with BN_WANTS_TEXT is an editor that the app draws. While it has the focus the system's input
 * methods work in it as in any text: what is typed comes from them, and only the keys they leave go to
 * the app as keys. The text itself is the app's, so they are told of nothing but what they compose. */

BOOL bn_types(BNView *v) { return v && !v->edit && v->wants & BN_WANTS_TEXT; }

static NSString *plain(id s) { return [s isKindOfClass:[NSAttributedString class]] ? [(NSAttributedString *)s string] : s; }

static double bytes_before(NSString *s, NSUInteger at) { return (double)[[s substringToIndex:MIN(at, s.length)] lengthOfBytesUsingEncoding:NSUTF8StringEncoding]; }

static void say_marked(BNView *v) {
    NSString *s = v->marked ?: @"";
    NSRange r = v->marked_part;
    bn_say(v, (BnEvent){.kind = BN_EV_COMPOSE, .a = bytes_before(s, r.location), .b = bytes_before(s, NSMaxRange(r)), .text = s});
}

static void mark(BNView *v, NSString *s, NSRange part) {
    NSString *was = v->marked;
    NSRange old = v->marked_part;
    v->marked = s.length ? [s copy] : nil;
    v->marked_part = v->marked ? NSMakeRange(MIN(part.location, s.length), MIN(part.length, s.length - MIN(part.location, s.length))) : NSMakeRange(0, 0);
    /* Some input methods say the same again and again. */
    if ((!was && !v->marked) || ([was isEqual:v->marked] && NSEqualRanges(old, v->marked_part))) return;
    say_marked(v);
}

void bn_stop_composing(BNView *v) {
    if (!v || !v->marked) return;
#ifndef GNUSTEP
    [[v inputContext] discardMarkedText];
#endif
    mark(v, nil, NSMakeRange(0, 0));
}

void bn_type_at(BNView *v, NSRect caret) {
    v->type_at = caret;
    v->types_at = YES;
#ifndef GNUSTEP
    if (v->focused) [[v inputContext] invalidateCharacterCoordinates];
#endif
}

static BOOL passed_on; /* the input method had no use for the key being handled */

@interface BNView (Typing) <NSTextInputClient>
@end
@implementation BNView (Typing)
#ifndef GNUSTEP
- (NSTextInputContext *)inputContext { return bn_types(self) ? [super inputContext] : nil; }
#endif
- (void)insertText:(id)s replacementRange:(NSRange)r {
    (void)r;
    NSString *t = plain(s);
    mark(self, nil, NSMakeRange(0, 0));
    if (t.length) bn_say(self, (BnEvent){.kind = BN_EV_KEY_TEXT, .text = t});
}
/* AppKit's name for what a key does in a text. The app has names of its own: it gets the key. */
- (void)doCommandBySelector:(SEL)s { (void)s; passed_on = YES; }
- (void)setMarkedText:(id)s selectedRange:(NSRange)a replacementRange:(NSRange)r { (void)r; mark(self, plain(s), a); }
/* It ends with the text as it is. */
- (void)unmarkText { if (marked) [self insertText:marked replacementRange:NSMakeRange(NSNotFound, 0)]; }
- (NSRange)selectedRange { return marked ? marked_part : NSMakeRange(0, 0); }
- (NSRange)markedRange { return marked ? NSMakeRange(0, marked.length) : NSMakeRange(NSNotFound, 0); }
- (BOOL)hasMarkedText { return marked != nil; }
- (NSAttributedString *)attributedSubstringForProposedRange:(NSRange)r actualRange:(NSRangePointer)a { (void)r, (void)a; return nil; }
- (NSArray *)validAttributesForMarkedText { return @[]; }
/* Where the window with the choices opens: at the caret, or below the node while the app has not said
 * where that is. */
- (NSRect)firstRectForCharacterRange:(NSRange)r actualRange:(NSRangePointer)a {
    if (a) *a = r;
    return bn_on_screen(self, types_at ? type_at : self.bounds);
}
- (NSUInteger)characterIndexForPoint:(NSPoint)p { (void)p; return NSNotFound; }
@end

static void type_key(BNView *v, NSEvent *e) {
    if (!bn_types(v)) { bn_key(e); return; }
    BOOL shortcut = !v->marked && e.modifierFlags & (NSEventModifierFlagCommand | NSEventModifierFlagControl);
    passed_on = NO;
#ifdef GNUSTEP
    /* There are no input methods: letters are typed and the rest is left. */
    NSString *t = typed_by(e, bn_key_name(e));
    if (!shortcut && t.length) [v insertText:t replacementRange:NSMakeRange(NSNotFound, 0)]; else passed_on = YES;
#else
    if (shortcut || ![v.inputContext handleEvent:e]) passed_on = YES;
#endif
    if (passed_on) key_down(e);
}

/* The menu of the app works in such a node, too. By keys these commands come as keys. */
static BOOL by_menu(void) { return bn_event().type != NSEventTypeKeyDown; }

void bn_edit_by_key(BNView *v, NSString *name, uint32_t mods) {
    push_key(v, nil, name, @"", mods | BN_SUPER, YES, NO, 0);
    push_key(v, nil, name, @"", mods | BN_SUPER, NO, NO, 0);
}

/* ---- pointer ---- */

static struct {
    __weak BNView *drags, *presses, *selects;
    NSUInteger anchor;
    NSInteger clicks;
    uint32_t down;            /* a bit for each button, numbered as in BN_EV_POINTER */
    uint32_t told;            /* those of them that `drags` heard of */
    __weak BNView *inside;    /* a field or control that is scaled or turned */
    __weak BNView *carries;   /* moves the window once the pointer has moved */
    __weak BNView *packed;    /* is dragged out with what it carries */
    NSPoint from;
} pointer;
static __weak BNView *linked; /* the text whose link was pressed */
static NSString *link_down;

static BOOL swallow; /* this press only closed an overlay */
static BOOL pointer_in, stale;
static NSPoint pointer_at; /* in the window, when it was last heard of */
static NSArray<BNView *> *hovered; /* from the page to the node under the pointer */
enum { MAIN = 1 }; /* the bit of the main button */

void bn_set_hovered(BNView *v, BOOL on) {
    if (v->hovered == on || !(v->wants & BN_WANTS_HOVER)) return;
    v->hovered = on;
    bn_say(v, (BnEvent){.kind = BN_EV_HOVER, .a = on});
}

NSString *bn_place(NSPoint in_window) {
    NSPoint p = on_stage(in_window);
    return [NSString stringWithFormat:@"%.10g\x1f%.10g", p.x, p.y];
}

/* The first three buttons of AppKit are the left, the right and the middle one. */
static uint32_t button_of(NSEvent *e) {
    if (e.type == NSEventTypeRightMouseDown || e.type == NSEventTypeRightMouseUp || e.type == NSEventTypeRightMouseDragged) return 2;
    if (e.type != NSEventTypeOtherMouseDown && e.type != NSEventTypeOtherMouseUp && e.type != NSEventTypeOtherMouseDragged) return 0;
    return e.buttonNumber > 2 ? (uint32_t)MIN(e.buttonNumber, 7) : 1;
}

static void push_pointer(BNView *v, uint32_t phase, uint32_t button, NSPoint in_window, NSEventModifierFlags f, NSInteger clicks, NSEvent *e) {
    NSPoint p = bn_local(v, in_window);
    BnPen pen = bn_pen(e);
    if (phase == BN_POINTER_DOWN) pointer.told |= 1u << button;
    if (phase == BN_POINTER_UP) { pointer.told &= ~(1u << button); pen.pressure = 0; }
    if (phase == BN_POINTER_CANCEL) pointer.told = 0;
    NSString *text = bn_place(in_window);
    if (pen.what != BN_POINTS_MOUSE) text = [text stringByAppendingFormat:@"\x1f%.6g\x1f%.6g\x1f%.6g", pen.pressure, pen.tilt_x, pen.tilt_y];
    bn_say(v, (BnEvent){.kind = BN_EV_POINTER, .a = p.x, .b = p.y, .c = (double)clicks, .mods = bn_mods(f), .code = phase | button << 8 | (uint32_t)pen.what << 16 | pointer.down << 24, .text = text});
}

/* The innermost view that follows the pointer. */
static BNView *follower(BNView *v) {
    while (v && !(v->wants & BN_WANTS_POINTER)) v = bn_parent(v);
    return v;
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
    if (done) bn_say(v, (BnEvent){.kind = BN_EV_LINK, .text = link});
    return done;
}

static void hover_at(NSPoint in_window, BOOL in) {
    if (in) pointer_at = in_window;
    NSMutableArray<BNView *> *now = [NSMutableArray array];
    for (BNView *v = in ? bn_usable(bn_hit(in_window)) : nil; v; v = bn_parent(v)) [now addObject:v];
    now = [now.reverseObjectEnumerator.allObjects mutableCopy];
    /* While a button is down only what was pressed, and what holds it, can be under the pointer. */
    if (pointer.down & MAIN) {
        NSMutableSet *ours = [NSMutableSet set];
        for (BNView *v = pointer.presses ?: pointer.drags; v; v = bn_parent(v)) [ours addObject:v];
        for (NSUInteger i = now.count; i-- > 0;) if (![ours containsObject:now[i]] && ![hovered containsObject:now[i]]) [now removeObjectAtIndex:i];
    }
    for (BNView *v in hovered.reverseObjectEnumerator) if (![now containsObject:v]) bn_set_hovered(v, NO);
    for (BNView *v in now) bn_set_hovered(v, YES);
    hovered = now;
    bn_hint_for(pointer.down ? nil : now.lastObject);
}

void bn_hover_again(void) { stale = YES; }

void bn_settle(void) {
    if (!stale || !bn_window) return;
    stale = NO;
    if (!pointer_in) return;
    hover_at(bn_window.mouseLocationOutsideOfEventStream, YES);
    bn_show_cursor();
}

void bn_forget(BNView *v) {
    if (last == v) last = nil;
    if (pointer.drags == v) pointer.drags = nil;
    if (pointer.presses == v) pointer.presses = nil;
    if (pointer.selects == v) pointer.selects = nil;
    if (pointer.packed == v) pointer.packed = nil;
    bn_gesture_forget(v);
    bn_goods_forget(v);
    if (pointer.inside == v) pointer.inside = nil;
    if (pointer.carries == v) pointer.carries = nil;
    if (linked == v) linked = nil;
    if (space_on == v) space_on = nil;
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
    if (!bn_types(v)) bn_stop_composing(v);
    if (!(told & BN_WANTS_DROP)) bn_goods_forget(v);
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
        bn_say(v, (BnEvent){.kind = BN_EV_DISMISS, .a = 1, .text = on});
        if (!(v->wants & BN_PRESS_THROUGH)) any = YES;
    }
    return any;
}

static void select_to(BNView *v, NSEvent *e) {
    NSRect in = bn_inside(v);
    NSPoint p = bn_local(v, e.locationInWindow);
    NSUInteger at = [v->text indexAt:NSMakePoint(p.x - in.origin.x, p.y - in.origin.y)];
    NSRange a = [v->text wordAt:pointer.anchor clicks:pointer.clicks], b = [v->text wordAt:at clicks:pointer.clicks];
    NSRange r = NSUnionRange(a, b);
    v->across = -1;
    if (at < pointer.anchor) select_between(v, NSMaxRange(r), r.location); else select_between(v, r.location, NSMaxRange(r));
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
        if (selectable(v)) {
            /* As in AppKit's own texts the word there is meant if nothing is selected there. */
            NSRect in = bn_inside(v);
            NSPoint p = bn_local(v, e.locationInWindow);
            NSUInteger at = [v->text indexAt:NSMakePoint(p.x - in.origin.x, p.y - in.origin.y)];
            invited = v;
            [bn_window makeFirstResponder:v];
            invited = nil;
            if (!v->selected.length || !NSLocationInRange(at, NSMakeRange(v->selected.location, v->selected.length + 1))) {
                NSRange word = [v->text wordAt:at clicks:2];
                if (at < v->text.shown.length) select_between(v, word.location, NSMaxRange(word));
            }
            bn_open_text_menu(v, e);
            return YES;
        }
        if (bn_types(v)) { bn_focus(v); bn_open_text_menu(v, e); return YES; }
        if (v->edit && bn_is_bent(v)) { bn_bent_menu(v, e); return YES; }
    }
    return NO;
}

/* What a double click on a title bar does is the user's choice. */
static void click_title(void) {
    NSString *what = [[NSUserDefaults standardUserDefaults] stringForKey:@"AppleActionOnDoubleClick"];
    if ([what isEqual:@"Minimize"]) [bn_window performMiniaturize:nil];
    else if (![what isEqual:@"None"]) [bn_window performZoom:nil];
}

/* The release can go elsewhere, as when a menu opens or another app comes to the front. */
static void let_go(NSPoint in_window, NSEventModifierFlags f) {
    BNView *d = pointer.drags, *p = pointer.presses;
    pointer.drags = pointer.presses = pointer.selects = pointer.carries = pointer.packed = linked = nil;
    if (pointer.inside) bn_bent_up(pointer.inside, nil);
    pointer.inside = nil;
    pointer.down = 0;
    if (d && pointer.told) push_pointer(d, BN_POINTER_CANCEL, (uint32_t)__builtin_ctz(pointer.told), in_window, f, 1, nil);
    if (p) set_active(p, NO);
}

void bn_let_go(NSPoint in_window) { let_go(in_window, NSEvent.modifierFlags); }

void bn_take_finger(uint32_t finger, BNView *node) {
    if (finger || !node || !pointer.down) return;
    BNView *p = pointer.presses, *s = pointer.selects;
    pointer.presses = pointer.selects = pointer.carries = pointer.packed = linked = nil;
    if (p) set_active(p, NO);
    if (s) select_between(s, pointer.anchor, pointer.anchor);
}

/* A press on an empty place beside a field ends its editing, so that a list hears its keys again. What can be pressed
 * or dragged but does not take the focus leaves it on purpose, such as the choices below the field. */
static void leave_field(BNView *hit) {
    BNView *f = bn_focused();
    if (!f || !f->edit) return;
    BNView *own = overlay_of(f), *in = overlay_of(hit);
    if (own != in) return;
    for (BNView *v = hit; v; v = bn_parent(v)) if (v->wants & (BN_WANTS_PRESS | BN_WANTS_POINTER | BN_FOCUSABLE | BN_WINDOW_DRAG | BN_RESIZE_ANY) || (v->inner && !v->holder) || selectable(v)) return;
    [bn_window makeFirstResponder:nil];
}

/* Buttons besides the main one press nothing: they are for who follows the pointer. Those at the side are for the
 * whole window if nothing there wants them. */
static void aux_down(NSEvent *e) {
    uint32_t button = button_of(e);
    if (pointer.down & 1u << button) let_go(e.locationInWindow, e.modifierFlags);
    pointer.down |= 1u << button;
    BNView *hit = bn_hit(e.locationInWindow), *to = pointer.drags;
    if (!to && hit && bn_enabled(hit)) to = follower(hit);
    if (!to && button >= 3) to = bn_find(1);
    if (to != pointer.drags) pointer.told = 0;
    pointer.drags = to;
    if (to) push_pointer(to, BN_POINTER_DOWN, button, e.locationInWindow, e.modifierFlags, e.clickCount, e);
    if (button == 2) context(e);
}

static void aux_moved(NSEvent *e) {
    if (pointer.drags && pointer.told & 1u << button_of(e)) push_pointer(pointer.drags, BN_POINTER_MOVE, button_of(e), e.locationInWindow, e.modifierFlags, 1, e);
}

static void aux_up(NSEvent *e) {
    uint32_t button = button_of(e);
    BNView *d = pointer.drags;
    if (!(pointer.down & 1u << button)) return; /* it was told that this one is up */
    pointer.down &= ~(1u << button);
    if (!pointer.down) pointer.drags = nil;
    if (d && pointer.told & 1u << button) push_pointer(d, BN_POINTER_UP, button, e.locationInWindow, e.modifierFlags, 1, e);
    stale = YES;
}

static void mouse_down(NSEvent *e) {
    if (pointer.down & MAIN || !pointer.down) let_go(e.locationInWindow, e.modifierFlags);
    if (e.modifierFlags & NSEventModifierFlagControl && context(e)) return;
    BNView *claims = nil, *focus = nil, *hit = bn_hit(e.locationInWindow), *follows = pointer.drags ?: follower(hit);
    pointer.down |= MAIN;
    pointer.from = e.locationInWindow;
    by_keys = by_tab = NO;
    /* A press on a disabled view is not meant for what is around it. */
    if (!hit) { leave_field(nil); return; }
    if (!bn_enabled(hit)) return;
    /* One in a field or a control comes here only if that is scaled or turned, or beside it. */
    if (hit->inner && !hit->holder && bn_is_bent(hit)) { pointer.inside = hit; bn_bent_down(hit, e); return; }
    /* One between a field and its border is meant for the field. */
    if (hit->edit) { bn_focus(hit); return; }
    BNView *carries = nil;
    for (BNView *v = hit; v && !claims; v = bn_parent(v)) {
        if (!focus && takes_focus(v) && !v->edit && v->kind != BN_KIND_CONTROL) focus = v;
        if (v->carried && !pointer.packed) pointer.packed = v;
        link_down = link_at(v, e.locationInWindow);
        if (link_down) linked = v;
        if (link_down || selectable(v) || pressable(v) || (v->wants & BN_WANTS_POINTER && !v->shares)) claims = v;
        else if (v->wants & BN_WINDOW_DRAG && !carries) carries = v;
    }
    for (BNView *v = claims; v && !pointer.packed; v = bn_parent(v)) if (v->carried) pointer.packed = v;
    /* One that has the pointer for itself does not get what something further in is pressed with. */
    if (follows && (follows->shares || claims == follows || follows == pointer.drags)) {
        if (follows != pointer.drags) pointer.told = 0;
        pointer.drags = follows;
        push_pointer(follows, BN_POINTER_DOWN, 0, e.locationInWindow, e.modifierFlags, e.clickCount, e);
    }
    if (linked) { if (focus) bn_focus(focus); return; }
    /* A part of a title bar moves the window once the pointer moves. Until then it is a click, which
     * what is around it may want. */
    if (carries && e.clickCount == 2) { click_title(); return; }
    pointer.carries = carries;
    if (focus) bn_focus(focus);
    else if (!claims && !follows && !carries) leave_field(hit);
    if (claims && pressable(claims)) {
        pointer.presses = claims;
        set_active(claims, YES);
    } else if (claims && selectable(claims)) {
        NSRect in = bn_inside(claims);
        NSPoint p = bn_local(claims, e.locationInWindow);
        NSUInteger at = [claims->text indexAt:NSMakePoint(p.x - in.origin.x, p.y - in.origin.y)];
        BOOL more = e.modifierFlags & NSEventModifierFlagShift && bn_owner(bn_window.firstResponder) == claims;
        pointer.selects = claims;
        pointer.clicks = e.clickCount;
        pointer.anchor = more ? claims->fixed : at;
        invited = claims;
        [bn_window makeFirstResponder:claims];
        invited = nil;
        select_to(claims, e);
        bn_view_change(claims, YES);
    }
}

static void mouse_dragged(NSEvent *e) {
    BNView *d = pointer.drags, *s = pointer.selects, *in = pointer.inside;
    if (pointer.carries) {
        if (hypot(e.locationInWindow.x - pointer.from.x, e.locationInWindow.y - pointer.from.y) <= 3) return;
        /* The window server takes over, and the release may never arrive. */
        let_go(e.locationInWindow, e.modifierFlags);
        [bn_window performWindowDragWithEvent:e];
        return;
    }
    if (in) { bn_bent_moved(in, e); return; }
    if (pointer.packed && hypot(e.locationInWindow.x - pointer.from.x, e.locationInWindow.y - pointer.from.y) > 4) {
        BNView *packed = pointer.packed;
        pointer.packed = nil;
        /* It leaves the window with what it carries, and the release never arrives. */
        if (bn_carry(packed, e)) { let_go(e.locationInWindow, e.modifierFlags); return; }
    }
    if (d && pointer.told & MAIN) push_pointer(d, BN_POINTER_MOVE, 0, e.locationInWindow, e.modifierFlags, 1, e);
    if (s) { [s autoscroll:e]; select_to(s, e); }
    hover_at(e.locationInWindow, NSPointInRect(on_stage(e.locationInWindow), bn_stage.bounds));
}

static void mouse_up(NSEvent *e) {
    BNView *d = pointer.drags, *p = pointer.presses, *l = linked, *in = pointer.inside;
    pointer.presses = pointer.selects = pointer.inside = pointer.carries = pointer.packed = linked = nil;
    BOOL was = (pointer.down & MAIN) != 0;
    pointer.down &= ~(uint32_t)MAIN;
    if (!pointer.down) pointer.drags = nil;
    if (in) bn_bent_up(in, e);
    if (d && was && pointer.told & MAIN) push_pointer(d, BN_POINTER_UP, 0, e.locationInWindow, e.modifierFlags, 1, e);
    if (p) {
        NSPoint at = bn_local(p, e.locationInWindow);
        set_active(p, NO);
        /* The mouse counts as finger 0. */
        if (reaches(p, at) && pressable(p) && bn_enabled(p)) bn_say(p, (BnEvent){.kind = BN_EV_PRESS, .a = (double)MAX(e.clickCount, 1), .b = at.x, .c = at.y, .d = 1, .mods = bn_mods(e.modifierFlags), .text = bn_place(e.locationInWindow)});
    }
    /* A link opens where the button is let go, if that is still on it. */
    if (l && bn_enabled(l) && [link_down isEqual:link_at(l, e.locationInWindow)]) bn_press_link(l, link_down);
    stale = YES;
}

static void mouse_moved(NSEvent *e) {
    if (pointer.down && e.type == NSEventTypeMouseMoved) let_go(e.locationInWindow, e.modifierFlags);
    pointer_in = NSPointInRect(on_stage(e.locationInWindow), bn_stage.bounds);
    hover_at(e.locationInWindow, pointer_in);
    if (!pointer_in) return;
    BNView *v = follower(hovered.lastObject);
    if (v) push_pointer(v, BN_POINTER_HOVER, 0, e.locationInWindow, e.modifierFlags, 1, e);
    bn_show_cursor();
}

static void wheel(NSEvent *e) {
    bn_wheel((BnTurn){.at = e.locationInWindow, .dx = e.scrollingDeltaX, .dy = e.scrollingDeltaY, .precise = e.hasPreciseScrollingDeltas, .phase = e.phase, .momentum = e.momentumPhase, .mods = e.modifierFlags, .event = e});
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
        if (link_at(v, pointer_at)) { [NSCursor.pointingHandCursor set]; return; }
        if (selectable(v)) { [NSCursor.IBeamCursor set]; return; }
        if (v->inner && !v->holder) {
            if (bn_is_bent(v)) [(v->edit ? NSCursor.IBeamCursor : NSCursor.arrowCursor) set];
            return;
        }
    }
    [NSCursor.arrowCursor set];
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
- (void)rightMouseDown:(NSEvent *)e { aux_down(e); }
- (void)rightMouseDragged:(NSEvent *)e { aux_moved(e); }
- (void)rightMouseUp:(NSEvent *)e { aux_up(e); }
- (void)otherMouseDown:(NSEvent *)e { aux_down(e); }
- (void)otherMouseDragged:(NSEvent *)e { aux_moved(e); }
- (void)otherMouseUp:(NSEvent *)e { aux_up(e); }
- (void)tabletProximity:(NSEvent *)e { bn_pen(e); }
#ifndef GNUSTEP
/* AppKit counts against the clock. */
- (void)magnifyWithEvent:(NSEvent *)e { bn_pinch(e.locationInWindow, e.magnification, 0, e.phase, NO); }
- (void)rotateWithEvent:(NSEvent *)e { bn_pinch(e.locationInWindow, 0, 0 - (double)e.rotation, e.phase, YES); }
- (void)smartMagnifyWithEvent:(NSEvent *)e { bn_smart_zoom(e.locationInWindow); }
#endif
- (void)scrollWheel:(NSEvent *)e { wheel(e); }
- (void)keyDown:(NSEvent *)e { type_key(self, e); }
- (void)keyUp:(NSEvent *)e { bn_key(e); }
- (void)flagsChanged:(NSEvent *)e { bn_key(e); }
- (void)cut:(id)sender { (void)sender; bn_edit_by_key(self, @"x", 0); }
- (void)paste:(id)sender {
    (void)sender;
    if (typing.tells & (BN_TELLS_PASTE | BN_HOLDS_PASTE)) {
        NSString *all = bn_goods_in(NSPasteboard.generalPasteboard, typing.paste_most);
        if (all) bn_say(self, (BnEvent){.kind = BN_EV_PASTED, .text = all});
        if (typing.tells & BN_HOLDS_PASTE) return;
    }
    NSString *s = [NSPasteboard.generalPasteboard stringForType:NSPasteboardTypeString];
    bn_say(self, (BnEvent){.kind = BN_EV_PASTE, .text = (s ?: @"")});
}
- (void)undo:(id)sender { (void)sender; bn_edit_by_key(self, @"z", 0); }
- (void)redo:(id)sender { (void)sender; bn_edit_by_key(self, @"Z", BN_SHIFT); }
- (void)copy:(id)sender {
    (void)sender;
    if (bn_types(self)) { bn_edit_by_key(self, @"c", 0); return; }
    if (!text || !selected.length) return;
    bn_copy([text.shown substringWithRange:selected]);
}
- (void)selectAll:(id)sender {
    (void)sender;
    if (bn_types(self)) { bn_edit_by_key(self, @"a", 0); return; }
    across = -1;
    if (text) select_between(self, 0, text.shown.length);
}
/* These four are for an editor that the app draws. Elsewhere they are looked for further out, as
 * undoing in a field is, which the window does. */
- (BOOL)respondsToSelector:(SEL)s {
    if (sel_isEqual(s, @selector(cut:)) || sel_isEqual(s, @selector(paste:)) || sel_isEqual(s, @selector(undo:)) || sel_isEqual(s, @selector(redo:))) return bn_types(self) && focused;
    return [super respondsToSelector:s];
}
- (BOOL)validateMenuItem:(NSMenuItem *)i {
    if (bn_types(self)) return by_menu();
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
- (void)viewDidChangeEffectiveAppearance { [super viewDidChangeEffectiveAppearance]; bn_surroundings_changed(); }
- (void)mouseEntered:(NSEvent *)e { mouse_moved(e); }
- (void)mouseExited:(NSEvent *)e {
    (void)e;
    pointer_in = NO;
    if (!pointer.down) hover_at(NSMakePoint(0, 0), NO);
}
- (void)cursorUpdate:(NSEvent *)e { (void)e; bn_show_cursor(); }
- (NSDragOperation)draggingEntered:(id<NSDraggingInfo>)info { return bn_drag(info, YES); }
- (NSDragOperation)draggingUpdated:(id<NSDraggingInfo>)info { return bn_drag(info, YES); }
- (void)draggingExited:(id<NSDraggingInfo>)info { bn_drag(info, NO); }
- (BOOL)performDragOperation:(id<NSDraggingInfo>)info { return bn_drop(info); }
@end

@implementation BNWindow {
    int _depth;
    NSText *_line_editor;
}
- (id)windowWillReturnFieldEditor:(NSWindow *)w toObject:(id)field {
    (void)w;
    NSText *t = bn_line_editor(_line_editor, field);
    if (t) _line_editor = t;
    return t;
}
- (BOOL)canBecomeKeyWindow { return YES; }
- (BOOL)canBecomeMainWindow { return YES; }
- (void)sendEvent:(NSEvent *)e {
    switch (e.type) {
    case NSEventTypeLeftMouseDown: case NSEventTypeRightMouseDown: case NSEventTypeOtherMouseDown:
        bn_hint_gone(nil);
        by_keys = by_tab = NO;
        pressed_from = bn_focused();
        swallow = press_outside(e);
        if (swallow) return;
        break;
    case NSEventTypeScrollWheel: bn_hint_gone(nil); break;
    case NSEventTypeKeyUp: case NSEventTypeFlagsChanged: if (bn_key_first(e)) return; break;
    case NSEventTypeKeyDown:
        bn_hint_gone(nil);
        if (bn_key_first(e)) return;
        /* The app may move the focus itself, as with the arrow keys in a menu. */
        if (!(e.modifierFlags & (NSEventModifierFlagCommand | NSEventModifierFlagControl | NSEventModifierFlagOption))) by_keys = YES;
        by_tab = is_plain_tab(bn_key_name(e), bn_mods(e.modifierFlags));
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
/* AppKit asks the window about keys with Command before the menus. */
- (BOOL)performKeyEquivalent:(NSEvent *)e { return bn_key_first(e) || [super performKeyEquivalent:e]; }
/* Keys while nothing has the focus. */
- (void)keyDown:(NSEvent *)e { bn_key(e); }
- (void)keyUp:(NSEvent *)e { bn_key(e); }
- (void)flagsChanged:(NSEvent *)e { bn_key(e); }

- (BOOL)windowShouldClose:(id)sender {
    (void)sender;
    bn_push((BnEvent){.kind = BN_EV_CLOSE, .code = BN_CLOSE_WINDOW});
    return NO; /* the app closes the window with bn_close, or hides it */
}
/* What is held down now was not pressed here. */
- (void)windowDidBecomeKey:(NSNotification *)n {
    (void)n;
    held = NSEvent.modifierFlags;
    [held_codes removeAllObjects];
    bn_push_env();
}
/* What is held down will be let go elsewhere. */
- (void)windowDidResignKey:(NSNotification *)n {
    (void)n;
    let_go(self.mouseLocationOutsideOfEventStream, 0);
    let_space_go();
    let_keys_go();
    [held_codes removeAllObjects];
    bn_hint_gone(nil);
    bn_stop_composing(bn_owner(self.firstResponder));
    bn_push_env();
}
/* A view may get its new size without a word. */
- (void)windowDidResize:(NSNotification *)n { (void)n; bn_sized(); }
- (void)windowWillEnterFullScreen:(NSNotification *)n { (void)n; bn_window_turns(YES); }
- (void)windowWillExitFullScreen:(NSNotification *)n { (void)n; bn_window_turns(YES); }
- (void)windowDidEnterFullScreen:(NSNotification *)n { (void)n; bn_window_turns(NO); bn_push_env(); }
- (void)windowDidExitFullScreen:(NSNotification *)n { (void)n; bn_window_turns(NO); bn_push_env(); }
- (void)windowDidFailToEnterFullScreen:(NSWindow *)w { (void)w; bn_window_turns(NO); }
- (void)windowDidFailToExitFullScreen:(NSWindow *)w { (void)w; bn_window_turns(NO); }
- (void)windowDidMiniaturize:(NSNotification *)n { (void)n; bn_push_env(); }
- (void)windowDidDeminiaturize:(NSNotification *)n { (void)n; bn_push_env(); }
/* Whether it fills the screen, which a new size alone does not say. */
- (void)windowDidMove:(NSNotification *)n { (void)n; bn_push_env(); }
@end
