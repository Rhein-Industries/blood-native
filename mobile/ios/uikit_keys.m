// Ported from nsh crates/nsh-platform-ios/src/{keyboard,keymap,input}.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
/* The focus, the keys of a keyboard that is attached, and typing into a node that draws its own text.
 * UIKit names keys by their place, so their names come from the tables here. It says once that a key
 * went down and never that it is still held, so repeating is up to this file as well. */
#import "uikit_host.h"

BOOL bn_by_keys;
static BOOL by_tab;               /* Tab was the last key */
static __weak UIResponder *holder; /* the one of ours that hears the keys */
static int nested;                /* one takes the focus from another in the middle of this */
static __weak BNView *last, *space_on; /* the node that the space bar holds down */

/* ---- who has the focus ---- */

BNView *bn_owner(UIResponder *r) {
    for (UIView *v = [r isKindOfClass:[UIView class]] ? (UIView *)r : nil; v; v = v.superview) if ([v isKindOfClass:[BNView class]]) return v == bn_stage ? nil : (BNView *)v;
    return nil;
}

BNView *bn_focused(void) { return bn_owner(holder); }

BOOL bn_takes(UIResponder *r, BOOL (^take)(void)) {
    nested++;
    BOOL done = take();
    nested--;
    if (done) holder = r;
    if (!nested) bn_focus_changed();
    return done;
}

BOOL bn_leaves(UIResponder *r, BOOL (^leave)(void)) {
    nested++;
    BOOL done = leave();
    nested--;
    if (done && holder == r) holder = nil;
    if (!nested) bn_focus_changed();
    /* Nobody else may have anything to tell the app, but the next key has to reach it. */
    if (!holder) dispatch_async(dispatch_get_main_queue(), ^{ bn_focus_settle(); });
    return done;
}

static void let_space_go(void) {
    BNView *v = space_on;
    space_on = nil;
    bn_set_pressed(v, NO);
}

/* UIKit's controls do not show that they have the focus. */
static void ring(BNView *v, BOOL on) {
    if (v->kind != BN_KIND_CONTROL) return;
    v.layer.borderWidth = on ? 2 : 0;
    v.layer.cornerRadius = on ? 6 : 0;
    v.layer.borderColor = on ? [(bn_stage.tintColor ?: UIColor.systemBlueColor) resolvedColorWithTraitCollection:v.traitCollection].CGColor : NULL;
}

void bn_focus_changed(void) {
    BNView *was = last, *now = bn_focused();
    /* One that is gone may live on for a moment. */
    if (was && bn_find(was->nid) != was) was = nil;
    if (bn_applying || (was && was->silent)) return;
    if (now == was && (!now || now->focused)) { last = now; return; }
    last = now;
    if (space_on != now) let_space_go();
    if (was && was != now && was->focused) {
        was->focused = NO;
        ring(was, NO);
        if (was->wants & BN_WANTS_FOCUS) bn_say(was, (BnEvent){.kind = BN_EV_FOCUS});
    }
    if (now && !now->focused) {
        now->focused = YES;
        ring(now, bn_by_keys);
        /* A field always shows where one types. */
        if (now->wants & BN_WANTS_FOCUS) bn_say(now, (BnEvent){.kind = BN_EV_FOCUS, .a = 1, .b = bn_by_keys || now->edit});
    }
}

/* Finds out who hears the keys in this app, which UIKit does not tell. */
static __weak UIResponder *asked;
@interface UIResponder (BNAsked)
- (void)bn_tell:(id)sender;
@end
@implementation UIResponder (BNAsked)
- (void)bn_tell:(id)sender { (void)sender; asked = self; }
@end

/* Without a focus the keys are for the page, so the stage takes them. The view of another part of an
 * app that has more than this keeps its own. */
void bn_focus_settle(void) {
    if (holder || !bn_stage.window.isKeyWindow) return;
    asked = nil;
    [UIApplication.sharedApplication sendAction:@selector(bn_tell:) to:nil from:nil forEvent:nil];
    if (!asked || [asked isKindOfClass:[UIWindow class]] || [asked isKindOfClass:[UIApplication class]]) [bn_stage becomeFirstResponder];
}

/* ---- giving it ---- */

static BOOL has_keys(BNView *v) { return v->kind == BN_KIND_CONTROL ? v->control <= BN_SLIDER : (v->wants & BN_FOCUSABLE) != 0; }

BOOL bn_may_take_focus(BNView *v) { return !v->edit && !v->typer && has_keys(v) && bn_enabled(v); }

static BOOL give_focus(BNView *v, BOOL tabbed) {
    if (!v || (!v->edit && !v->typer && !has_keys(v)) || !bn_enabled(v) || bn_hidden(v)) return NO;
    if (bn_focused() == v) return YES;
    if (![v->edit ?: v->typer ?: v becomeFirstResponder]) return NO;
    if (v->edit) bn_edit_begins(v, tabbed);
    return YES;
}

BOOL bn_focus(BNView *v) { return give_focus(v, NO); }

/* The app moves the focus. Tab into a field selects what is in it. */
void bn_apply_focus(BNView *v) { if (v) give_focus(v, by_tab); }

BOOL bn_has_focus(BNView *v) {
    BNView *f = bn_focused();
    while (f && f != v) f = bn_parent(f);
    return f != nil;
}

void bn_blur(void) { if (bn_focused()) [holder resignFirstResponder]; }
void bn_drop_focus(BNView *v) { if (bn_has_focus(v)) bn_blur(); }

/* ---- what a key is called ---- */

static NSString *numbered(NSString *letter, int n) { return [NSString stringWithFormat:@"%@%d", letter, n]; }

/* The name of a key that types nothing, as on the web, or nil. `u` is its number in the USB
 * standard, as UIKeyboardHIDUsage has it. */
static NSString *named(NSInteger u) {
    static NSString *const some[] = {
        [0x28] = @"Enter", [0x29] = @"Escape", [0x2a] = @"Backspace", [0x2b] = @"Tab", [0x2c] = @" ", [0x39] = @"CapsLock", [0x46] = @"PrintScreen", [0x47] = @"ScrollLock", [0x48] = @"Pause",
        [0x49] = @"Insert", [0x4a] = @"Home", [0x4b] = @"PageUp", [0x4c] = @"Delete", [0x4d] = @"End", [0x4e] = @"PageDown", [0x4f] = @"ArrowRight", [0x50] = @"ArrowLeft", [0x51] = @"ArrowDown",
        [0x52] = @"ArrowUp", [0x53] = @"NumLock", [0x58] = @"Enter", [0x65] = @"ContextMenu", [0x75] = @"Help"};
    static NSString *const modifiers[] = {@"Control", @"Shift", @"Alt", @"Meta"};
    if (u >= 0x3a && u <= 0x45) return numbered(@"F", (int)(u - 0x3a) + 1);
    if (u >= 0x68 && u <= 0x73) return numbered(@"F", (int)(u - 0x68) + 13);
    if (u >= 0xe0 && u <= 0xe7) return modifiers[(u - 0xe0) % 4];
    return u >= 0 && u < (NSInteger)(sizeof some / sizeof *some) ? some[u] : nil;
}

/* Where a key is, as KeyboardEvent.code has it, whatever it types there; "" for one without a name. */
static NSString *place_of(NSInteger u) {
    static NSString *const some[] = {
        [0x2c] = @"Space", [0x2d] = @"Minus", [0x2e] = @"Equal", [0x2f] = @"BracketLeft", [0x30] = @"BracketRight", [0x31] = @"Backslash", [0x32] = @"Backslash", [0x33] = @"Semicolon", [0x34] = @"Quote",
        [0x35] = @"Backquote", [0x36] = @"Comma", [0x37] = @"Period", [0x38] = @"Slash", [0x54] = @"NumpadDivide", [0x55] = @"NumpadMultiply", [0x56] = @"NumpadSubtract", [0x57] = @"NumpadAdd",
        [0x58] = @"NumpadEnter", [0x62] = @"Numpad0", [0x63] = @"NumpadDecimal", [0x64] = @"IntlBackslash", [0x66] = @"Power", [0x67] = @"NumpadEqual", [0x87] = @"IntlRo", [0x88] = @"KanaMode",
        [0x89] = @"IntlYen", [0x8a] = @"Convert", [0x8b] = @"NonConvert", [0x90] = @"Lang1", [0x91] = @"Lang2", [0x92] = @"Lang3", [0x93] = @"Lang4", [0x94] = @"Lang5",
        [0xe0] = @"ControlLeft", [0xe1] = @"ShiftLeft", [0xe2] = @"AltLeft", [0xe3] = @"MetaLeft", [0xe4] = @"ControlRight", [0xe5] = @"ShiftRight", [0xe6] = @"AltRight", [0xe7] = @"MetaRight"};
    if (u >= 0x04 && u <= 0x1d) return [NSString stringWithFormat:@"Key%c", (char)('A' + u - 0x04)];
    if (u >= 0x1e && u <= 0x27) return numbered(@"Digit", (int)(u - 0x1e + 1) % 10);
    if (u >= 0x59 && u <= 0x61) return numbered(@"Numpad", (int)(u - 0x59) + 1);
    return (u >= 0 && u < (NSInteger)(sizeof some / sizeof *some) ? some[u] : nil) ?: named(u) ?: @"";
}

/* What a key of an American keyboard types. On a Greek or Russian one, Command and the key with C on
 * it is still Command+C. */
static NSString *latin(NSInteger u) {
    static const char rest[] = "-=[]\\\\;'`,./";
    char c = u >= 0x04 && u <= 0x1d ? (char)('a' + u - 0x04) : u >= 0x1e && u <= 0x27 ? "1234567890"[u - 0x1e] : u >= 0x2d && u <= 0x38 ? rest[u - 0x2d] : 0;
    return c ? [NSString stringWithFormat:@"%c", c] : nil;
}

static BOOL prints(NSString *s) {
    unichar c = s.length ? [s characterAtIndex:0] : 0;
    return c >= 0x20 && !(c >= 0x7f && c < 0xa0) && !(c >= 0xe000 && c <= 0xf8ff) && [s rangeOfComposedCharacterSequenceAtIndex:0].length == s.length;
}

/* A key as the app hears of it. */
@interface BNKey : NSObject {
@public
    NSString *name, *typed, *code, *base;
    uint32_t mods;
}
@end
@implementation BNKey
@end

static BNKey *key_of(UIKey *k) {
    BNKey *out = [BNKey new];
    NSInteger u = k.keyCode;
    NSString *plain = k.charactersIgnoringModifiers, *all = k.characters, *name = named(u);
    uint32_t mods = bn_mods(k.modifierFlags);
    if (!name) {
        /* Command and Control change the characters, and what Option types is not what the key says. */
        if (!(mods & (BN_CTRL | BN_ALT | BN_SUPER))) name = prints(all) ? all : prints(plain) ? plain : nil;
        else {
            name = prints(plain) ? plain : nil;
            if (!name || [name characterAtIndex:0] > 0x7f) name = latin(u) ?: name;
            if (mods & BN_SHIFT) name = name.uppercaseString;
        }
    }
    if (!name) return nil;
    out->name = name;
    out->typed = !(mods & (BN_CTRL | BN_SUPER)) && prints(all) && (u == 0x2c || !named(u)) ? all : @"";
    out->code = place_of(u);
    out->base = prints(plain) ? plain : @"";
    out->mods = mods;
    return out;
}

/* A modifier comes with the flags as they are after it; the app gets those before. */
static BOOL is_modifier(UIKey *k) { return (k.keyCode >= 0xe0 && k.keyCode <= 0xe7) || k.keyCode == 0x39 || k.keyCode == 0x53; }
static uint32_t own_mod(BNKey *k) { return [k->name isEqual:@"Shift"] ? BN_SHIFT : [k->name isEqual:@"Control"] ? BN_CTRL : [k->name isEqual:@"Alt"] ? BN_ALT : [k->name isEqual:@"Meta"] ? BN_SUPER : 0; }

/* ---- what a key does ---- */

/* What BN_EV_KEY says in `c`. */
enum { TAKEN_AWAY = 2, WAITS = 4 };

/* The keys that the app knows to be down, by their places. */
static NSMutableDictionary<NSString *, BNKey *> *down_keys;

static void push_key(BNView *v, BNKey *k, BOOL down, BOOL repeat, int more) {
    NSString *text = [NSString stringWithFormat:@"%@\x1f%@\x1f%@\x1f%@", k->name, k->typed ?: @"", k->code ?: @"", k->base ?: @""];
    if (!down_keys) down_keys = [NSMutableDictionary dictionary];
    if (k->code.length) { if (down) down_keys[k->code] = k; else [down_keys removeObjectForKey:k->code]; }
    bn_push((BnEvent){.kind = BN_EV_KEY, .id = v ? v->nid : 1, .a = down, .b = repeat, .c = more, .mods = k->mods, .text = text.UTF8String});
}

static BOOL is_plain_tab(BNKey *k) { return [k->name isEqual:@"Tab"] && !(k->mods & ~(uint32_t)BN_SHIFT); }

/* Keys go to the node with the focus, or to the page when nothing has it. Some do something here
 * instead of going to the app. */
static void send_key(BNKey *k, BOOL down, BOOL repeat) {
    BNView *v = bn_focused(), *over = bn_top_overlay();
    BOOL enter = [k->name isEqual:@"Enter"], space = [k->name isEqual:@" "];
    if (!down && space && space_on) {
        BNView *held = space_on;
        BOOL still = held->active;
        let_space_go();
        if (still) bn_press(held);
        return;
    }
    if (down && !k->mods && over && [k->name isEqual:@"Escape"]) {
        /* Held down it closes one, and not what is below as well. */
        if (!repeat) bn_say(over, (BnEvent){.kind = BN_EV_DISMISS});
        return;
    }
    if (v && v->kind == BN_KIND_CONTROL && !k->mods) {
        if ((enter || space) && v->control <= BN_SWITCH) {
            if (down && !repeat) bn_press_control(v);
            return;
        }
        BOOL more = [k->name isEqual:bn_is_rtl() ? @"ArrowLeft" : @"ArrowRight"] || [k->name isEqual:@"ArrowUp"], less = [k->name isEqual:bn_is_rtl() ? @"ArrowRight" : @"ArrowLeft"] || [k->name isEqual:@"ArrowDown"];
        if (v->control == BN_SLIDER && (more || less)) {
            if (down) bn_step_control(v, more);
            return;
        }
    }
    if ((enter || space) && v && !(k->mods & ~(uint32_t)BN_SHIFT) && !v->edit && v->wants & BN_WANTS_PRESS && !(v->wants & BN_WANTS_KEYS)) {
        if (!down || repeat) return;
        /* The space bar holds it down, like a finger. */
        if (space) { space_on = v; bn_set_pressed(v, YES); } else bn_press(v);
        return;
    }
    /* A field has a menu of its own. */
    if (down && !(v && v->edit) && ([k->name isEqual:@"ContextMenu"] || ([k->name isEqual:@"F10"] && k->mods == BN_SHIFT)) && bn_open_context(v)) return;
    /* Tab is among these: the core moves the focus. */
    push_key(v, k, down, repeat, 0);
}

/* The numbers of keys that a field did not get. */
static NSMutableSet<NSNumber *> *held_back;

/* A key that is held down comes again and again, as with other systems. */
static NSTimer *again;
static NSInteger again_key;

static void stop_repeating(void) {
    [again invalidate];
    again = nil;
}

static void repeat_after(BNKey *k, double seconds) {
    again = [NSTimer timerWithTimeInterval:seconds repeats:NO block:^(NSTimer *t) {
        if (t != again) return;
        send_key(k, YES, YES);
        repeat_after(k, 0.05);
    }];
    [NSRunLoop.mainRunLoop addTimer:again forMode:NSRunLoopCommonModes];
}

void bn_let_keys_go(void) {
    stop_repeating();
    let_space_go();
    [held_back removeAllObjects];
    /* Nobody else says that they come up. */
    BNView *v = bn_focused();
    for (BNKey *k in down_keys.allValues) push_key(v, k, NO, NO, TAKEN_AWAY);
}

/* ---- keys that the app has before a field does ---- */

static NSArray<NSArray *> *taken; /* the modifiers and the name of each */
static int late;                  /* so many answers belong to keys that did not wait for them */
static enum { NONE, PASSED, USED } answer;

void bn_take_keys(BnIn *in) {
    NSMutableArray *all = [NSMutableArray array];
    for (uint16_t n = bn_u16(in); n > 0 && !in->bad; n--) {
        uint32_t mods = bn_u32(in);
        BnStr name = bn_str(in);
        if (!in->bad) [all addObject:@[@(mods), bn_string(name)]];
    }
    if (!in->bad) taken = all;
}

void bn_take_no_keys(void) { taken = nil; }
void bn_pass_key(BOOL on) { if (late > 0) late--; else answer = on ? PASSED : USED; }

/* The names are those of BN_EV_KEY; Shift says nothing about a sign that is typed with it, such as "?". */
static BOOL is_taken(BNKey *k) {
    BOOL letter = k->name.length == 1 && ![k->name.lowercaseString isEqual:k->name.uppercaseString], sign = k->name.length == 1 && !letter && ![k->name isEqual:@" "];
    for (NSArray *one in taken) {
        uint32_t with = [one[0] unsignedIntValue];
        if ([one[1] isEqual:@"*"]) return YES;
        if ([one[1] caseInsensitiveCompare:k->name] == NSOrderedSame && (with == k->mods || (sign && (with | BN_SHIFT) == (k->mods | BN_SHIFT)))) return YES;
    }
    return NO;
}

/* What a field on an iPad does with Command or Control and a key: moving, deleting, and what the edit menu has. */
static BOOL edits_with(BNKey *k) {
    static NSString *const names[] = {@"ArrowLeft", @"ArrowRight", @"ArrowUp", @"ArrowDown", @"Backspace", @"Delete", @"Home", @"End", @" "};
    for (size_t i = 0; i < sizeof names / sizeof *names; i++) if ([k->name isEqual:names[i]]) return YES;
    return k->name.length == 1 && [k->mods & BN_SUPER ? @"acvxzbiu" : @"abdefhknoptv" containsString:k->name.lowercaseString];
}

/* Whether the app has a use for it. It answers in the update that the key brings. In the middle of another one it cannot,
 * and the key goes on. */
static BOOL uses(BNView *v, BNKey *k) {
    /* An app that failed over one owes no answer any more. */
    if (!bn_is_waiting(v, BN_EV_KEY)) late = 0;
    answer = NONE;
    push_key(v, k, YES, NO, WAITS);
    bn_run();
    if (answer == NONE) late++;
    if (answer == USED) return YES;
    /* It comes up in the field. */
    if (k->code.length) [down_keys removeObjectForKey:k->code];
    return NO;
}

/* What the field that has the focus does with the key itself: everything but what means nothing in it. */
static BOOL is_for_text(BNKey *k, BNView *v) {
    static NSString *const others[] = {@"Escape", @"Tab", @"PageUp", @"PageDown", @"Insert", @"ContextMenu", @"PrintScreen", @"Pause", @"Help", @"ScrollLock"};
    for (size_t i = 0; i < sizeof others / sizeof *others; i++) if ([k->name isEqual:others[i]]) return NO;
    if (k->name.length > 1 && [k->name characterAtIndex:0] == 'F') return NO;
    if (v->one_line && ([k->name isEqual:@"ArrowUp"] || [k->name isEqual:@"ArrowDown"])) return NO;
    return YES;
}

/* Command with one of these keys may come as a key, as an action of the edit menu, or as both. */
static double key_at, menu_at; /* when one last came in either way, and which */
static NSString *key_was, *menu_was;
static BOOL all_chosen;        /* the user has just selected everything */
static BOOL edits(BNKey *k) { return k->mods == BN_SUPER && k->name.length == 1 && [@"xcva" containsString:k->name]; }
static BOOL just(double t, NSString *was, NSString *now) { return [was isEqual:now] && bn_now() - t < 100; }

void bn_choice_ends(void) { all_chosen = NO; }

/* For a node that draws its own text: what types something, and what works on that. */
static BOOL is_typing(BNKey *k) {
    if (k->mods & (BN_CTRL | BN_SUPER)) return NO;
    return k->typed.length || [k->name isEqual:@"Enter"] || (!k->mods && [k->name isEqual:@"Backspace"]);
}

BOOL bn_presses(NSSet<UIPress *> *presses, BOOL down, UIView *in) {
    BNView *v = bn_owner(in), *typing = in ? nil : bn_focused();
    /* What a text passes on comes by here again on its way up. */
    if (typing && (typing->edit || typing->typer)) return NO;
    BOOL ours = YES;
    for (UIPress *p in presses) {
        if (!p.key) { ours = NO; continue; }
        BOOL modifier = is_modifier(p.key);
        BNKey *k = key_of(p.key);
        if (!modifier) { bn_by_keys = YES; by_tab = k && is_plain_tab(k); }
        /* A key that means something to an input method while it is at work is its own. */
        BOOL composes = v && ((UIView<UITextInput> *)in).markedTextRange;
        BOOL text = v && k && !modifier && (composes || (v->edit ? is_for_text(k, v) : is_typing(k)));
        NSNumber *number = @(p.key.keyCode);
        if (!down && [held_back containsObject:number]) {
            [held_back removeObject:number];
            if (p.key.keyCode == again_key) stop_repeating();
            if (k) push_key(v, k, NO, NO, 0);
            continue;
        }
        /* The app is asked first about what it wants before the field has it, and about shortcuts that mean nothing in a field.
         * Nothing that is typed into one with a secret goes elsewhere. */
        BOOL secret = v && (v->typing.secret || v->purpose == 1);
        BOOL asked_first = down && text && !composes && ((!secret && is_taken(k)) || (k->mods & (BN_SUPER | BN_CTRL) && !edits_with(k)));
        if (asked_first && uses(v, k)) {
            if (!held_back) held_back = [NSMutableSet set];
            [held_back addObject:number];
            stop_repeating();
            again_key = p.key.keyCode;
            repeat_after(k, 0.5);
            continue;
        }
        if (!k || text) { ours = NO; continue; }
        if (modifier) {
            uint32_t own = own_mod(k);
            k->mods = down ? k->mods & ~own : k->mods | own;
            /* The text has to know of it as well. */
            if (v) ours = NO;
        }
        if (down) {
            if (v && !v->edit && edits(k)) { if (just(menu_at, menu_was, k->name)) continue; key_at = bn_now(); key_was = k->name; }
            if (!modifier) bn_choice_ends();
            send_key(k, YES, NO);
            stop_repeating();
            if (!modifier) { again_key = p.key.keyCode; repeat_after(k, 0.5); }
        } else {
            if (p.key.keyCode == again_key) stop_repeating();
            send_key(k, NO, NO);
        }
    }
    return ours;
}

/* UIKit moves the focus on Tab in its own way, unless a command of the app comes first. Command and
 * Tab belongs to the system. */
NSArray<UIKeyCommand *> *bn_tab_commands(void) {
    static NSArray<UIKeyCommand *> *all;
    if (all) return all;
    NSMutableArray *out = [NSMutableArray array];
    for (int i = 0; i < 8; i++) {
        UIKeyModifierFlags f = (i & 1 ? UIKeyModifierShift : 0) | (i & 2 ? UIKeyModifierControl : 0) | (i & 4 ? UIKeyModifierAlternate : 0);
        UIKeyCommand *k = [UIKeyCommand keyCommandWithInput:@"\t" modifierFlags:f action:@selector(tab:)];
        k.wantsPriorityOverSystemBehavior = YES;
        [out addObject:k];
    }
    return all = out;
}

static void type_key(NSString *name, NSString *code, uint32_t mods) {
    bn_choice_ends();
    BNKey *k = [BNKey new];
    k->name = name;
    k->code = code;
    k->mods = mods;
    send_key(k, YES, NO);
    send_key(k, NO, NO);
}

void bn_tab(UIKeyCommand *k) {
    bn_by_keys = by_tab = YES;
    type_key(@"Tab", @"Tab", bn_mods(k.modifierFlags));
}

/* ---- typing into a node ---- */

@interface BNPlace : UITextPosition {
@public
    NSUInteger at;
}
@end
@implementation BNPlace
+ (instancetype)at:(NSUInteger)i { BNPlace *p = [self new]; p->at = i; return p; }
@end

@interface BNSpan : UITextRange {
@public
    NSUInteger from, to;
}
@end
@implementation BNSpan
+ (instancetype)from:(NSUInteger)a to:(NSUInteger)b { BNSpan *s = [self new]; s->from = MIN(a, b); s->to = MAX(a, b); return s; }
- (UITextPosition *)start { return [BNPlace at:from]; }
- (UITextPosition *)end { return [BNPlace at:to]; }
- (BOOL)isEmpty { return from == to; }
@end

/* Stands where the app draws its caret. Of the text it knows only what is being composed: the rest
 * belongs to the app, which hears what was typed. */
@interface BNTyper : UIView <UITextInput>
@property (nonatomic, readwrite, strong) UIView *inputView;
@end
@implementation BNTyper {
    NSString *_marked;
    NSRange _chosen; /* in it */
    UITextInputStringTokenizer *_tokens;
    CGPoint _floated; /* where the caret was moved to with the keyboard's space bar, as far as the app has followed */
}
@synthesize inputDelegate, markedTextStyle, autocorrectionType, spellCheckingType, autocapitalizationType, smartQuotesType, smartDashesType, smartInsertDeleteType, keyboardType, keyboardAppearance,
    returnKeyType, textContentType, inlinePredictionType, inputView;
- (instancetype)initWithFrame:(CGRect)f {
    if ((self = [super initWithFrame:f])) {
        self.userInteractionEnabled = NO;
        self.isAccessibilityElement = NO;
        autocorrectionType = UITextAutocorrectionTypeNo;
        spellCheckingType = UITextSpellCheckingTypeNo;
        autocapitalizationType = UITextAutocapitalizationTypeNone;
        smartQuotesType = UITextSmartQuotesTypeNo;
        smartDashesType = UITextSmartDashesTypeNo;
        smartInsertDeleteType = UITextSmartInsertDeleteTypeNo;
    }
    return self;
}
BN_TELLS_FOCUS
- (BOOL)canBecomeFirstResponder { return YES; }
- (void)pressesBegan:(NSSet<UIPress *> *)p withEvent:(UIPressesEvent *)e { if (!bn_presses(p, YES, self)) [super pressesBegan:p withEvent:e]; }
- (void)pressesEnded:(NSSet<UIPress *> *)p withEvent:(UIPressesEvent *)e { if (!bn_presses(p, NO, self)) [super pressesEnded:p withEvent:e]; }
- (void)pressesCancelled:(NSSet<UIPress *> *)p withEvent:(UIPressesEvent *)e { bn_let_keys_go(); [super pressesCancelled:p withEvent:e]; }

/* Offsets that the app gets are in bytes. */
- (void)tell {
    NSUInteger from = [[_marked substringToIndex:_chosen.location] lengthOfBytesUsingEncoding:NSUTF8StringEncoding];
    NSUInteger size = [[_marked substringWithRange:_chosen] lengthOfBytesUsingEncoding:NSUTF8StringEncoding];
    bn_say(bn_owner(self), (BnEvent){.kind = BN_EV_COMPOSE, .a = (double)from, .b = (double)(from + size), .text = (_marked ?: @"").UTF8String});
}
- (void)forget {
    if (!_marked) return;
    _marked = nil;
    _chosen = NSMakeRange(0, 0);
    [self tell];
}

- (BOOL)hasText { return YES; } /* or the key that deletes would do nothing */
- (void)insertText:(NSString *)s {
    [self forget];
    bn_choice_ends();
    if ([s isEqual:@"\n"]) type_key(@"Enter", @"Enter", 0);
    else if ([s isEqual:@"\t"]) type_key(@"Tab", @"Tab", 0);
    else if (s.length) bn_say(bn_owner(self), (BnEvent){.kind = BN_EV_KEY_TEXT, .text = s.UTF8String});
}
- (void)deleteBackward {
    if (_marked) [self forget]; else type_key(@"Backspace", @"Backspace", 0);
}
- (void)setMarkedText:(NSString *)s selectedRange:(NSRange)r {
    if (!s.length) { [self forget]; return; }
    _marked = [s copy];
    NSUInteger from = r.location == NSNotFound ? s.length : MIN(r.location, s.length);
    _chosen = NSMakeRange(from, MIN(r.length, s.length - from));
    [self tell];
}
/* What was composed stays as it is, so now it is typed. */
- (void)unmarkText {
    NSString *s = _marked;
    [self forget];
    if (s) bn_say(bn_owner(self), (BnEvent){.kind = BN_EV_KEY_TEXT, .text = s.UTF8String});
}
- (void)replaceRange:(UITextRange *)r withText:(NSString *)s { (void)r; [self insertText:s]; }

- (NSUInteger)size { return _marked.length; }
static NSUInteger where(UITextPosition *p) { return p ? ((BNPlace *)p)->at : 0; }
- (NSString *)textInRange:(UITextRange *)r {
    BNSpan *s = (BNSpan *)r;
    return s && s->to <= [self size] ? [_marked substringWithRange:NSMakeRange(s->from, s->to - s->from)] ?: @"" : @"";
}
- (UITextRange *)selectedTextRange { return [BNSpan from:_chosen.location to:NSMaxRange(_chosen)]; }
- (void)setSelectedTextRange:(UITextRange *)r {
    BNSpan *s = (BNSpan *)r;
    if (!_marked || !s || s->to > [self size]) return;
    _chosen = NSMakeRange(s->from, s->to - s->from);
    [self tell];
}
- (UITextRange *)markedTextRange { return _marked ? [BNSpan from:0 to:[self size]] : nil; }
- (UITextPosition *)beginningOfDocument { return [BNPlace at:0]; }
- (UITextPosition *)endOfDocument { return [BNPlace at:[self size]]; }
- (UITextRange *)textRangeFromPosition:(UITextPosition *)a toPosition:(UITextPosition *)b { return [BNSpan from:where(a) to:where(b)]; }
- (UITextPosition *)positionFromPosition:(UITextPosition *)p offset:(NSInteger)n {
    NSInteger at = (NSInteger)where(p) + n;
    return at < 0 || at > (NSInteger)[self size] ? nil : [BNPlace at:(NSUInteger)at];
}
- (UITextPosition *)positionFromPosition:(UITextPosition *)p inDirection:(UITextLayoutDirection)d offset:(NSInteger)n {
    if (d == UITextLayoutDirectionUp || d == UITextLayoutDirectionDown) return p;
    return [self positionFromPosition:p offset:d == UITextLayoutDirectionLeft ? -n : n];
}
- (NSComparisonResult)comparePosition:(UITextPosition *)a toPosition:(UITextPosition *)b { return where(a) < where(b) ? NSOrderedAscending : where(a) > where(b) ? NSOrderedDescending : NSOrderedSame; }
- (NSInteger)offsetFromPosition:(UITextPosition *)a toPosition:(UITextPosition *)b { return (NSInteger)where(b) - (NSInteger)where(a); }
- (id<UITextInputTokenizer>)tokenizer { return _tokens ?: (_tokens = [[UITextInputStringTokenizer alloc] initWithTextInput:self]); }
- (UITextPosition *)positionWithinRange:(UITextRange *)r farthestInDirection:(UITextLayoutDirection)d { return d == UITextLayoutDirectionLeft || d == UITextLayoutDirectionUp ? r.start : r.end; }
- (UITextRange *)characterRangeByExtendingPosition:(UITextPosition *)p inDirection:(UITextLayoutDirection)d {
    return d == UITextLayoutDirectionLeft || d == UITextLayoutDirectionUp ? [BNSpan from:0 to:where(p)] : [BNSpan from:where(p) to:[self size]];
}
- (NSWritingDirection)baseWritingDirectionForPosition:(UITextPosition *)p inDirection:(UITextStorageDirection)d { (void)p, (void)d; return NSWritingDirectionNatural; }
- (void)setBaseWritingDirection:(NSWritingDirection)w forRange:(UITextRange *)r { (void)w, (void)r; }
/* The choices of an input method open beside this. */
- (CGRect)firstRectForRange:(UITextRange *)r { (void)r; return self.bounds; }
- (CGRect)caretRectForPosition:(UITextPosition *)p { (void)p; return self.bounds; }
- (NSArray<UITextSelectionRect *> *)selectionRectsForRange:(UITextRange *)r { (void)r; return @[]; }
- (UITextPosition *)closestPositionToPoint:(CGPoint)p { (void)p; return self.endOfDocument; }
- (UITextPosition *)closestPositionToPoint:(CGPoint)p withinRange:(UITextRange *)r { (void)p; return r.end; }
- (UITextRange *)characterRangeAtPoint:(CGPoint)p { (void)p; return nil; }

/* The space bar, held down, moves the caret as a touchpad would. Only the app knows its text, so it gets an arrow key for each
 * line and about each letter that the finger goes. */
- (void)beginFloatingCursorAtPoint:(CGPoint)p { [self forget]; _floated = p; }
- (void)updateFloatingCursorAtPoint:(CGPoint)p {
    double line = MAX(self.bounds.size.height, 12), letter = MAX(MIN(line, 40) * 0.4, 5);
    if (CGRectIsEmpty(bn_owner(self)->type_at)) { line = 20; letter = 8; }
    int down = (int)((p.y - _floated.y) / line), right = (int)((p.x - _floated.x) / letter);
    _floated.x += right * letter;
    _floated.y += down * line;
    for (int i = 0; i < MIN(abs(down), 50); i++) type_key(down > 0 ? @"ArrowDown" : @"ArrowUp", down > 0 ? @"ArrowDown" : @"ArrowUp", 0);
    for (int i = 0; i < MIN(abs(right), 200); i++) type_key(right > 0 ? @"ArrowRight" : @"ArrowLeft", right > 0 ? @"ArrowRight" : @"ArrowLeft", 0);
}
- (void)endFloatingCursor {}

/* The edit menu. Only the app knows what is selected in its text, so it gets the keys that do the same,
 * and there is something to cut or copy for sure only after everything was selected. */
- (BOOL)canPerformAction:(SEL)a withSender:(id)sender {
    if (a == @selector(paste:)) return UIPasteboard.generalPasteboard.hasStrings || bn_can_paste(bn_owner(self));
    if (a == @selector(selectAll:)) return !all_chosen;
    if (a == @selector(cut:) || a == @selector(copy:)) return all_chosen;
    return [super canPerformAction:a withSender:sender];
}
- (BOOL)takes:(NSString *)letter {
    if (just(key_at, key_was, letter)) return NO;
    menu_at = bn_now();
    menu_was = letter;
    [self forget];
    return YES;
}
- (void)paste:(id)sender { (void)sender; if ([self takes:@"v"]) { bn_choice_ends(); bn_paste_into(bn_owner(self)); } }
- (void)cut:(id)sender { (void)sender; if ([self takes:@"x"]) type_key(@"x", @"KeyX", BN_SUPER); }
- (void)copy:(id)sender { (void)sender; if ([self takes:@"c"]) type_key(@"c", @"KeyC", BN_SUPER); }
- (void)selectAll:(id)sender {
    (void)sender;
    if (![self takes:@"a"]) return;
    type_key(@"a", @"KeyA", BN_SUPER);
    all_chosen = YES;
    CGRect r = bn_caret_on_stage(bn_owner(self));
    bn_show_menu(CGPointMake(CGRectGetMidX(r), CGRectGetMinY(r)));
}
@end

void bn_paste_into(BNView *v) {
    if (v && !v->edit && bn_paste(v)) return;
    if (v) bn_say(v, (BnEvent){.kind = BN_EV_PASTE, .text = (UIPasteboard.generalPasteboard.string ?: @"").UTF8String});
}

/* Whoever wants texts gets a keyboard for them, and nobody else: on a phone it takes half of the
 * screen. */
void bn_retype(BNView *v) {
    BOOL want = (v->wants & BN_WANTS_TEXT) != 0 && !v->edit;
    if (want == (v->typer != nil)) return;
    BOOL focused = bn_focused() == v;
    UIView *was = v->typer;
    if (want) {
        v->typer = [[BNTyper alloc] initWithFrame:CGRectIsEmpty(v->type_at) ? v.bounds : v->type_at];
        [v insertSubview:v->typer atIndex:0];
        bn_dress(v);
    } else {
        v->typer = nil;
    }
    if (focused) [v->typer ?: v becomeFirstResponder];
    [was removeFromSuperview];
}

void bn_type_at(BNView *v, CGRect at) {
    v->type_at = at;
    if (!v->typer || CGRectEqualToRect(v->typer.frame, at)) return;
    BNTyper *t = (BNTyper *)v->typer;
    t.frame = at;
    [t.inputDelegate selectionWillChange:t];
    [t.inputDelegate selectionDidChange:t];
}
