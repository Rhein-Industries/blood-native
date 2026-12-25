// Ported from nsh crates/nsh-platform-macos/src/{keyboard,keymap}.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
/* Keys that the app has before AppKit does. A key of the app's own, or one that a menu would take, waits until the app
 * has said whether it has a use for it. If not, it goes on as if nothing had been. The app answers within the
 * update that the key brings, so nobody notices the wait. */
#import "appkit_host.h"

@interface BNWaiting : NSObject {
@public
    NSEvent *e;
    BOOL asked; /* the app has it. Otherwise it only waits for those before it */
}
@end
@implementation BNWaiting
/* A core that knows nothing of this never answers. The time runs only while the app waits for events, so a slow one is not
 * meant. */
- (void)unanswered { bn_key_passed(YES); }
@end

static NSArray<NSArray *> *taken;
static NSMutableArray<BNWaiting *> *line;
static NSEvent *passed; /* goes on right now */
static __weak NSEvent *seen; /* was looked at already: AppKit shows a key with Command to the window twice */
static uint64_t typed_to;

NSEvent *bn_event(void) { return passed ?: NSApp.currentEvent; }

BOOL bn_is_passed(NSEvent *e) { return passed && e == passed; }

void bn_take_keys(NSArray<NSArray *> *keys) { taken = keys; }
void bn_type_goes_to(uint64_t id) { typed_to = id; }

void bn_keys_end(void) {
    taken = nil;
    typed_to = 0;
    for (BNWaiting *w in line) [NSObject cancelPreviousPerformRequestsWithTarget:w];
    [line removeAllObjects];
}

/* Whether the app wants this key first. The names are those of BN_EV_KEY; Shift says nothing about a sign that is typed with
 * it, such as "?". */
static BOOL is_taken(NSString *name, uint32_t mods) {
    for (NSArray *k in taken) {
        NSString *want = k[1];
        uint32_t with = [k[0] unsignedIntValue];
        if ([want isEqual:@"*"]) return YES;
        if ([want caseInsensitiveCompare:name] != NSOrderedSame) continue;
        BOOL letter = name.length == 1 && ![name.lowercaseString isEqual:name.uppercaseString], sign = name.length == 1 && !letter && ![name isEqual:@" "];
        if (with == mods || (sign && (with | BN_SHIFT) == (mods | BN_SHIFT))) return YES;
    }
    return NO;
}

static const NSEventModifierFlags HELD = NSEventModifierFlagShift | NSEventModifierFlagControl | NSEventModifierFlagOption | NSEventModifierFlagCommand;

/* Whether it changes the text of the field it goes to. */
static BOOL types(NSString *name, uint32_t mods) {
    return !(mods & (BN_SUPER | BN_CTRL)) && ([name rangeOfComposedCharacterSequenceAtIndex:0].length == name.length || [name isEqual:@"Backspace"] || [name isEqual:@"Delete"]);
}

/* Whether something in the menus has this key. */
static BOOL menu_has(NSMenu *m, NSString *key, NSEventModifierFlags mods) {
    for (NSMenuItem *i in m.itemArray) {
        if (i.submenu && menu_has(i.submenu, key, mods)) return YES;
        NSString *own = i.keyEquivalent;
        if (!own.length || [own caseInsensitiveCompare:key] != NSOrderedSame) continue;
        NSEventModifierFlags with = i.keyEquivalentModifierMask & HELD;
        /* A capital letter stands for Shift. */
        if (![own isEqual:own.lowercaseString]) with |= NSEventModifierFlagShift;
        if (with == mods) return YES;
    }
    return NO;
}

/* These are the system's in every app, and nsh leaves them to it as well. */
static BOOL is_reserved(NSString *name, uint32_t mods) {
    NSString *k = name.lowercaseString;
    if (mods == BN_SUPER) return [k isEqual:@"q"] || [k isEqual:@"h"] || [k isEqual:@"m"];
    return (mods == (BN_SUPER | BN_ALT) && [k isEqual:@"h"]) || (mods == (BN_SUPER | BN_CTRL) && [k isEqual:@"f"]);
}

/* What the Edit menu does belongs to a field, and to a text with a selection as far as it can do it. Elsewhere it is the
 * app's: its editors and lists have their own way to copy or to undo. */
static BOOL edits_here(BNView *v, NSString *name, uint32_t mods) {
    if ((mods & ~(uint32_t)BN_SHIFT) != BN_SUPER || !v) return NO;
    NSString *k = name.lowercaseString;
    if (v->edit) return [@[@"a", @"c", @"v", @"x", @"z"] containsObject:k];
    return v->text && v->text->head.selectable && ([k isEqual:@"a"] || ([k isEqual:@"c"] && v->selected.length));
}

BOOL bn_is_composing(BNView *v) {
    if (!v) return NO;
    if (v->marked || v->composing) return YES;
    NSResponder *r = bn_window.firstResponder;
    return v->edit && [r isKindOfClass:[NSTextView class]] && [(NSTextView *)r hasMarkedText];
}

static BOOL wanted(NSEvent *e) {
    BNView *v = bn_focused();
    NSString *name = bn_key_name(e);
    uint32_t mods = bn_mods(e.modifierFlags);
    if (!name.length || bn_is_composing(v)) return NO;
    /* Without a field or an editor the app has every key first anyway, but for those of the menus. */
    BOOL secret = v && (v->typing.secret || [v->edit isKindOfClass:[NSSecureTextField class]]);
    /* Nobody hears of what is typed into a password. */
    if (v && !(secret && types(name, mods)) && (v->edit || bn_types(v)) && is_taken(name, mods) && !is_reserved(name, mods)) return YES;
    if (!(mods & BN_SUPER) || is_reserved(name, mods) || edits_here(v, name, mods)) return NO;
    return menu_has(NSApp.mainMenu, e.charactersIgnoringModifiers, e.modifierFlags & HELD);
}

static void ask(BNWaiting *w) {
    w->asked = YES;
    bn_send_waiting_key(w->e);
    [w performSelector:@selector(unanswered) withObject:nil afterDelay:0.5 inModes:@[NSRunLoopCommonModes]];
}

BOOL bn_key_first(NSEvent *e) {
    if (e == passed || e == seen) return NO;
    if (!line) line = [NSMutableArray array];
    /* One that comes up while others wait, or a modifier, keeps its place behind them. */
    BOOL want = e.type == NSEventTypeKeyDown && wanted(e);
    if (!want && !line.count) { seen = e; return NO; }
    BNWaiting *w = [BNWaiting new];
    w->e = e;
    [line addObject:w];
    /* One that only waits is looked at again when its turn comes. */
    if (want && line.count == 1) ask(w);
    return YES;
}

/* Hands on those that nobody has to be asked about, up to the next one that somebody has. */
static void go_on(void) {
    while (line.count && !line[0]->asked) {
        BNWaiting *w = line[0];
        BOOL down = w->e.type == NSEventTypeKeyDown;
        if (down && wanted(w->e)) { ask(w); return; }
        [line removeObjectAtIndex:0];
        seen = w->e;
        /* AppKit keeps the release of a key to itself while Command is held. */
        if (down) [NSApp sendEvent:w->e]; else [bn_window sendEvent:w->e];
    }
}

void bn_key_passed(BOOL on) {
    if (!line.count || !line[0]->asked) return;
    NSEvent *e = line[0]->e;
    [NSObject cancelPreviousPerformRequestsWithTarget:line[0]];
    [line removeObjectAtIndex:0];
    /* What it does then is the user's doing, not part of the app's update. */
    void (^then)(void) = ^{
        if (on) {
            passed = e;
            @try { [NSApp sendEvent:e]; } @finally { passed = nil; }
            bn_focus_changed();
        }
        go_on();
    };
    if (bn_applying) bn_after_changes(then); else then();
}

/* ---- typing that goes to a field without the focus ---- */

#ifndef GNUSTEP
/* Whether the keys go through an input method, such as one for Chinese, rather than a plain layout. */
static BOOL has_input_method(BNView *v) {
    static NSTextInputContext *any;
    if (!any) any = [[NSTextInputContext alloc] initWithClient:(id<NSTextInputClient>)v];
    NSString *source = any.selectedKeyboardInputSource;
    return source.length && ![source hasPrefix:@"com.apple.keylayout."];
}
#endif

BOOL bn_types_elsewhere(NSEvent *e) {
    BNView *to = typed_to ? bn_find(typed_to) : nil, *v = bn_focused();
    if (!to || !to->edit || bn_is_passed(e) || (v && (v->edit || bn_types(v))) || e.modifierFlags & (NSEventModifierFlagCommand | NSEventModifierFlagControl)) return NO;
    /* A key that types nothing by itself, such as an accent, begins something as well. */
    BOOL begins = e.type == NSEventTypeKeyDown && !e.characters.length && !(e.modifierFlags & NSEventModifierFlagFunction);
#ifndef GNUSTEP
    NSString *name = bn_key_name(e);
    begins = begins || (name.length == 1 && ![name isEqual:@" "] && has_input_method(to));
#endif
    if (!begins || !bn_focus(to)) return NO;
    [bn_window.firstResponder keyDown:e];
    return YES;
}
