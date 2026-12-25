/* Checks of the AppKit host: keys that the app has first, what a field does with Enter and what it tells, texts that the
 * app types, what is pasted and dropped, and the menus of texts. */
#import "appkit_checks.h"
#include <math.h>
#include <stdio.h>

enum { NOT_SAID, NO_, YES_ };
static void typing(uint64_t id, int on_return, uint32_t tells, int correct, int flags, double most) {
    order(BN_OP_TYPING); u64(id); u8(0); u8(0); u8(correct); u8(0); u8(0); u8(0); u8(0); u8(on_return); u32(0); u32(0); u8(flags); u32(tells); f64(most);
}
static void take_keys(uint32_t mods, const char *name) { order(BN_OP_TAKE_KEYS); if (!name) { u16(0); return; } u16(1); u32(mods); str(name); }
static void pass(int on) { begin(); order(BN_OP_PASS_KEY); u8(on); apply(); }
static NSString *text_in(uint64_t id) { return bn_field_text(bn_find(id)); }
static BOOL key_is(const Seen *s, const char *name, int more) { size_t n = strlen(name); return s->kind == BN_EV_KEY && !strncmp(s->text, name, n) && s->text[n] == 0x1f && s->c == more; }

/* ---- keys ---- */

static void keys_taken_first(void) {
    make(2, 1, 0, BN_KIND_INPUT, 0, 0, 200, 24); field(2, "", PLAIN, 0);
    make(3, 1, 2, BN_KIND_INPUT, 0, 30, 200, 60); field(3, "", LINES, 0);
    make(4, 1, 3, BN_KIND_INPUT, 0, 100, 200, 24); field(4, "", SECRET, 0);
    make(5, 1, 4, 0, 0, 130, 200, 24); wants(5, BN_WANTS_KEYS | BN_FOCUSABLE);
    take_keys(0, "ArrowDown"); focus_on(2); apply(); run(10);
    for (uint64_t id = 2; id < 4; id++) {
        begin(); focus_on(id); take_keys(0, "a"); apply(); run(1);
        half_key('a', 0, YES); run(1);
        CHECK(count == 1); CHECK(key_is(event(BN_EV_KEY, id), "a", 4)); CHECK(text_in(id).length == 0);
        /* What is typed while it waits stays behind it. */
        half_key('b', 0, YES); run(1);
        CHECK(count == 0); CHECK(text_in(id).length == 0);
        /* The app has no use for it: the field gets both, and nobody hears of the key again. */
        pass(1); run(1);
        CHECK([text_in(id) isEqual:@"ab"]); CHECK(number_of(BN_EV_KEY) == 0); CHECK(said(BN_EV_TEXT, id, "ab"));
        half_key('a', 0, YES); half_key('a', 0, YES); run(1);
        CHECK(number_of(BN_EV_KEY) == 1);
        pass(0); run(1);
        CHECK(number_of(BN_EV_KEY) == 1); /* the second one has its turn */
        pass(0); half_key('c', 0, YES); run(1);
        CHECK([text_in(id) isEqual:@"abc"]);
        /* An answer that nobody waits for. */
        pass(1); run(1);
        CHECK([text_in(id) isEqual:@"abc"]);
    }
    /* What comes up keeps its place behind what waits. */
    begin(); take_keys(0, "a"); apply();
    half_key('a', 0, YES); half_key(NSEndFunctionKey, 0, YES); half_key(NSEndFunctionKey, 0, NO); half_key('a', 0, NO); run(1);
    CHECK(number_of(BN_EV_KEY) == 1);
    pass(0); run(1);
    CHECK(number_of(BN_EV_KEY) == 2); /* the field used the End key when that went down */
    CHECK(key_is(&seen[count - 1], "a", 0)); CHECK(seen[count - 1].a == 0); CHECK(key_is(&seen[count - 2], "End", 0)); CHECK(seen[count - 2].a == 0);
    /* Shift counts, and a star is every key. */
    begin(); take_keys(BN_SHIFT, "Tab"); apply();
    half_key('\t', 0, YES); run(1);
    CHECK(key_is(event(BN_EV_KEY, 3), "Tab", 0));
    half_key(NSBackTabCharacter, NSEventModifierFlagShift, YES); run(1);
    CHECK(key_is(event(BN_EV_KEY, 3), "Tab", 4)); CHECK(event(BN_EV_KEY, 3)->mods == BN_SHIFT);
    pass(0);
    begin(); take_keys(0, "*"); apply();
    half_key('x', 0, YES); run(1);
    CHECK(key_is(event(BN_EV_KEY, 3), "x", 4));
    pass(0);
    /* Nothing of a password, and nothing that an input method works with. */
    begin(); focus_on(4); apply(); run(1);
    half_key('x', 0, YES); run(1);
    CHECK(number_of(BN_EV_KEY) == 0); CHECK([text_in(4) isEqual:@"x"]);
    /* What types nothing there is as anywhere. */
    half_key(0x1b, 0, YES); run(1);
    CHECK(key_is(event(BN_EV_KEY, 4), "Escape", 4));
    pass(0);
    half_key(0x7f, 0, YES); run(1);
    CHECK(number_of(BN_EV_KEY) == 0); CHECK(text_in(4).length == 0);
    begin(); focus_on(3); typing(3, 0, 0, 0, 4, 0); apply(); run(1);
    half_key('x', 0, YES); run(1);
    CHECK([text_in(3) isEqual:@"abcx"]);
    begin(); typing(3, 0, 0, 0, 0, 0); apply();
    probe(BN_PROBE_COMPOSE, 3, 0, "n");
    half_key('y', 0, YES); run(1);
    CHECK(number_of(BN_EV_KEY) == 0);
    probe(BN_PROBE_COMPOSE, 3, 0, "");
    /* Elsewhere the app has every key first anyway. */
    begin(); focus_on(5); apply(); run(1);
    half_key('x', 0, YES); run(1);
    CHECK(key_is(event(BN_EV_KEY, 5), "x", 0));
    begin(); take_keys(0, NULL); apply();
}

static int closes;
@interface Closer : NSObject
@end
@implementation Closer
- (void)closeIt:(id)sender { (void)sender; closes++; }
@end

/* A key with Command that a menu has goes to the app first. As AppKit does it: the window is asked before the menus. */
static void command_key(char c, NSEventModifierFlags more) {
    NSString *s = [NSString stringWithFormat:@"%c", c];
    [NSApp sendEvent:[NSEvent keyEventWithType:NSEventTypeKeyDown location:NSMakePoint(0, 0) modifierFlags:NSEventModifierFlagCommand | more timestamp:0 windowNumber:bn_window.windowNumber context:nil characters:s charactersIgnoringModifiers:s isARepeat:NO keyCode:8]];
}

static void shortcuts_before_menus(void) {
    static Closer *closer;
    closer = [Closer new];
    NSMenu *was = NSApp.mainMenu, *bar = [[NSMenu alloc] initWithTitle:@""], *m = [[NSMenu alloc] initWithTitle:@"File"];
    [bar addItemWithTitle:@"File" action:NULL keyEquivalent:@""].submenu = m;
    [m addItemWithTitle:@"Close" action:@selector(closeIt:) keyEquivalent:@"w"].target = closer;
    [m addItemWithTitle:@"All" action:@selector(closeIt:) keyEquivalent:@"W"].target = closer;
    [m addItemWithTitle:@"Quit" action:@selector(closeIt:) keyEquivalent:@"q"].target = closer;
    NSApp.mainMenu = bar;
    make(2, 1, 0, 0, 0, 0, 100, 30); wants(2, BN_WANTS_KEYS | BN_FOCUSABLE);
    make(3, 1, 2, BN_KIND_INPUT, 0, 40, 100, 24); field(3, "abc", PLAIN, 0);
    focus_on(2); apply(); run(10);
    for (uint64_t id = 2; id < 4; id++) {
        begin(); focus_on(id); apply(); run(1);
        closes = 0;
        command_key('w', 0); run(1);
        CHECK(key_is(event(BN_EV_KEY, id), "w", 4)); CHECK(event(BN_EV_KEY, id)->mods == BN_SUPER); CHECK(closes == 0);
        pass(0); run(1);
        CHECK(closes == 0); CHECK(count == 0);
        command_key('w', 0); pass(1); run(1);
        CHECK(closes == 1); CHECK(number_of(BN_EV_KEY) == 1);
        command_key('W', NSEventModifierFlagShift); run(1);
        CHECK(number_of(BN_EV_KEY) == 1); pass(0);
        /* This one is the system's. */
        closes = 0;
        command_key('q', 0); run(1);
        CHECK(closes == 1); CHECK(number_of(BN_EV_KEY) == 0);
    }
    /* An app that never answers does not hold up the keys. */
    command_key('w', 0); run(20);
    CHECK(closes == 1);
    run(700);
    CHECK(closes == 2); CHECK(number_of(BN_EV_KEY) == 0);
    /* One that no menu has comes as it always did, once. */
    begin(); focus_on(2); apply(); run(1);
    command_key('k', 0); run(1);
    CHECK(number_of(BN_EV_KEY) == 1); CHECK(key_is(event(BN_EV_KEY, 2), "k", 0));
    NSApp.mainMenu = was;
}

static void keys_taken_away(void) {
    /* Those that earlier checks left down. */
    [(id<NSWindowDelegate>)bn_window windowDidResignKey:[NSNotification notificationWithName:NSWindowDidResignKeyNotification object:bn_window]];
    make(2, 1, 0, 0, 0, 0, 100, 30); wants(2, BN_WANTS_KEYS | BN_FOCUSABLE);
    focus_on(2); apply(); run(10);
    half_key('x', 0, YES); run(1);
    [(id<NSWindowDelegate>)bn_window windowDidResignKey:[NSNotification notificationWithName:NSWindowDidResignKeyNotification object:bn_window]]; run(1);
    CHECK(number_of(BN_EV_KEY) == 1); CHECK(key_is(event(BN_EV_KEY, 2), "x", 2)); CHECK(event(BN_EV_KEY, 2)->a == 0);
    [(id<NSWindowDelegate>)bn_window windowDidResignKey:[NSNotification notificationWithName:NSWindowDidResignKeyNotification object:bn_window]]; run(1);
    CHECK(number_of(BN_EV_KEY) == 0);
#ifndef GNUSTEP
    /* Left and right by their numbers, and one that is let go while the other is held. */
    static const struct { unsigned short code; NSEventModifierFlags after; const char *name, *place; int down; } all[] = {
        {0x38, NSEventModifierFlagShift, "Shift", "ShiftLeft", 1}, {0x3c, NSEventModifierFlagShift, "Shift", "ShiftRight", 1}, {0x38, NSEventModifierFlagShift, "Shift", "ShiftLeft", 0},
        {0x3c, 0, "Shift", "ShiftRight", 0}, {0x3f, NSEventModifierFlagFunction, "Fn", "Fn", 1}, {0x3f, 0, "Fn", "Fn", 0}};
    for (size_t i = 0; i < sizeof all / sizeof *all; i++) {
        [bn_window flagsChanged:[NSEvent keyEventWithType:NSEventTypeFlagsChanged location:NSMakePoint(0, 0) modifierFlags:all[i].after timestamp:0 windowNumber:bn_window.windowNumber context:nil characters:@"" charactersIgnoringModifiers:@"" isARepeat:NO keyCode:all[i].code]]; run(1);
        CHECK(number_of(BN_EV_KEY) == 1); CHECK(key_is(event(BN_EV_KEY, 2), all[i].name, 0)); CHECK(strstr(event(BN_EV_KEY, 2)->text, all[i].place) != NULL); CHECK(event(BN_EV_KEY, 2)->a == all[i].down);
    }
    /* Shift went down, and came up where nobody saw it, as over an open menu. */
    for (int i = 0; i < 2; i++) {
        unsigned short code = i ? 0x3b : 0x38;
        [bn_window flagsChanged:[NSEvent keyEventWithType:NSEventTypeFlagsChanged location:NSMakePoint(0, 0) modifierFlags:i ? NSEventModifierFlagControl : NSEventModifierFlagShift timestamp:0 windowNumber:bn_window.windowNumber context:nil characters:@"" charactersIgnoringModifiers:@"" isARepeat:NO keyCode:code]];
    }
    run(1);
    CHECK(number_of(BN_EV_KEY) == 3); CHECK(key_is(&seen[1], "Shift", 0)); CHECK(seen[1].a == 0); CHECK(key_is(&seen[2], "Control", 0)); CHECK(seen[2].a == 1);
#endif
}

/* An accent begins in the field that typing goes to, although that has no focus. */
static void typing_elsewhere(void) {
    make(2, 1, 0, BN_KIND_INPUT, 0, 0, 200, 24); field(2, "", PLAIN, 0); wants(2, BN_WANTS_FOCUS);
    order(BN_OP_TYPE_INTO); u64(2); apply(); run(10);
    NSEvent *accent = [NSEvent keyEventWithType:NSEventTypeKeyDown location:NSMakePoint(0, 0) modifierFlags:0 timestamp:0 windowNumber:bn_window.windowNumber context:nil characters:@"" charactersIgnoringModifiers:@"" isARepeat:NO keyCode:0x32];
    CHECK(bn_types_elsewhere(accent)); run(1);
    CHECK(event(BN_EV_FOCUS, 2)->a == 1);
    CHECK(!bn_types_elsewhere(accent));
    begin(); order(BN_OP_BLUR); order(BN_OP_TYPE_INTO); u64(0); apply();
    CHECK(!bn_types_elsewhere(accent));
}

/* ---- fields ---- */

static void enter_sends(void) {
    make(2, 1, 0, BN_KIND_INPUT, 0, 0, 200, 60); field(2, "", LINES, 0); typing(2, BN_DOES_SEND, 0, 0, 0, 0);
    focus_on(2); apply(); run(10);
    key('a', 0); key(13, 0); run(1);
    CHECK(got(BN_EV_SUBMIT, 2)); CHECK([text_in(2) isEqual:@"a"]);
    begin(); typing(2, BN_DOES_SEND, BN_TELLS_TYPING, 0, 0, 0); apply();
    key(13, NSEventModifierFlagShift); key('b', 0); run(1);
    CHECK(number_of(BN_EV_TYPING) == 2); CHECK(said(BN_EV_TYPING, 2, "Enter"));
    CHECK([text_in(2) isEqual:@"a\nb"]); CHECK(number_of(BN_EV_SUBMIT) == 0); CHECK(said(BN_EV_TEXT, 2, "a\n"));
    begin(); typing(2, BN_DOES_BREAK, 0, 0, 0, 0); apply();
    key(13, 0); run(1);
    CHECK([text_in(2) isEqual:@"a\nb\n"]); CHECK(number_of(BN_EV_SUBMIT) == 0);
}

static void insert(uint64_t id, const char *s) { begin(); order(BN_OP_INSERT); u64(id); str(s); apply(); }

static void texts_typed_by_the_app(void) {
    for (int how = PLAIN; how <= LINES; how += LINES) {
        begin(); if (how == PLAIN) make(1, 0, 0, 0, 0, 0, 400, 300);
        make(2, 1, 0, BN_KIND_INPUT, 0, 0, 200, 40); field(2, "one two", how, 0); typing(2, 0, BN_TELLS_TYPING, 0, 0, 0); focus_on(2);
        order(BN_OP_SELECT); u64(2); u64(4); u64(7); apply(); run(5);
        insert(2, "\u00e9!"); run(1);
        CHECK([text_in(2) isEqual:@"one \u00e9!"]); CHECK(said(BN_EV_TEXT, 2, "one \u00e9!")); CHECK(NSEqualRanges(bn_field_caret(bn_find(2)), NSMakeRange(6, 0)));
        CHECK(number_of(BN_EV_TYPING) == 0); /* nobody pressed a key */
        begin(); order(BN_OP_EDIT); u8(BN_EDIT_UNDO); u64(2); apply(); run(5);
        CHECK([text_in(2) isEqual:@"one two"]);
        begin(); field(2, "x", how, 3); apply();
        insert(2, "abcdef"); run(1);
        CHECK([text_in(2) isEqual:@"xab"]);
        /* Without the focus as well. */
        begin(); order(BN_OP_BLUR); field(2, "", how, 0); apply(); run(1);
        insert(2, "word"); run(1);
        CHECK(said(BN_EV_TEXT, 2, "word"));
        begin(); field(2, "fixed", how | READ_ONLY, 0); apply();
        insert(2, "word"); run(1);
        CHECK([text_in(2) isEqual:@"fixed"]); CHECK(count == 0);
        begin(); take_away(2); apply();
    }
    /* An editor that the app draws hears of it as of any text. */
    begin(); make(3, 1, 0, 0, 0, 0, 100, 30); wants(3, BN_WANTS_TEXT | BN_FOCUSABLE); focus_on(3); apply(); run(1);
    NSView<NSTextInputClient> *v = (id)bn_find(3);
    [v setMarkedText:@"ni" selectedRange:NSMakeRange(2, 0) replacementRange:NSMakeRange(NSNotFound, 0)]; run(1);
    begin(); order(BN_OP_END_COMPOSING); u64(3); apply(); run(1);
    CHECK(said(BN_EV_KEY_TEXT, 3, "ni")); CHECK(!v.hasMarkedText);
    insert(3, "smile"); run(1);
    CHECK(said(BN_EV_KEY_TEXT, 3, "smile"));
    /* What was being composed is not lost. */
    [v setMarkedText:@"ni" selectedRange:NSMakeRange(2, 0) replacementRange:NSMakeRange(NSNotFound, 0)]; run(1);
    insert(3, "!"); run(1);
    CHECK(said(BN_EV_KEY_TEXT, 3, "ni")); CHECK(number_of(BN_EV_KEY_TEXT) == 2); CHECK(!strcmp(seen[count - 1].text, "!"));
    /* A key that comes up meanwhile is the input method's. */
    [v setMarkedText:@"ni" selectedRange:NSMakeRange(2, 0) replacementRange:NSMakeRange(NSNotFound, 0)]; run(1);
    half_key('i', 0, NO); run(1);
    CHECK(key_is(event(BN_EV_KEY, 3), "i", 1));
    [v setMarkedText:@"" selectedRange:NSMakeRange(0, 0) replacementRange:NSMakeRange(NSNotFound, 0)]; run(1);
}

static void what_fields_tell(void) {
    for (int how = PLAIN; how <= LINES; how += LINES) {
        begin(); if (how == PLAIN) make(1, 0, 0, 0, 0, 0, 400, 300);
        make(2, 1, 0, BN_KIND_INPUT, 20, 10, 200, 60); field(2, "ab", how, 0); typing(2, 0, BN_TELLS_CARET | BN_TELLS_COMPOSING | BN_TELLS_TYPING, 0, 0, 0); focus_on(2);
        order(BN_OP_SELECT); u64(2); u64(2); u64(2); apply(); run(5);
        const Seen *c = event(BN_EV_CARET, 2);
        double x = c->a, high = c->d;
        CHECK(x > 5); CHECK(x < 40); CHECK(c->c == 1); CHECK(high > 8); CHECK(high < 30); CHECK(c->b >= -1); CHECK(c->b < 40);
        run(5);
        CHECK(count == 0);
        half_key('m', 0, YES); run(5);
        CHECK(said(BN_EV_TYPING, 2, "m")); CHECK(event(BN_EV_TYPING, 2) < event(BN_EV_TEXT, 2)); CHECK(event(BN_EV_CARET, 2)->a > x + 3); CHECK(number_of(BN_EV_TYPING) == 1);
        half_key(0x7f, 0, YES); run(5);
        CHECK(said(BN_EV_TYPING, 2, "Backspace")); CHECK(fabs(event(BN_EV_CARET, 2)->a - x) < 0.5);
        half_key(NSHomeFunctionKey, 0, YES); begin(); order(BN_OP_SELECT); u64(2); u64(0); u64(0); apply(); run(5);
        CHECK(event(BN_EV_CARET, 2)->a < x - 5);
        probe(BN_PROBE_COMPOSE, 2, 0, "ni"); run(5);
        CHECK(said(BN_EV_COMPOSING, 2, "ni"));
        probe(BN_PROBE_COMPOSE, 2, 0, "ni"); run(5);
        CHECK(number_of(BN_EV_COMPOSING) == 0);
        probe(BN_PROBE_COMPOSE, 2, 0, ""); run(5);
        CHECK(said(BN_EV_COMPOSING, 2, ""));
        if (how == LINES) {
            double y = event(BN_EV_CARET, 2)->b;
            begin(); field(2, "a\nb\n", how, 0); order(BN_OP_SELECT); u64(2); u64(0); u64(0); apply(); run(5);
            y = bn_find(2)->told_caret.origin.y;
            begin(); order(BN_OP_SELECT); u64(2); u64(4); u64(4); apply(); run(5);
            CHECK(fabs(event(BN_EV_CARET, 2)->b - y - 2 * high) < high / 2 + 1);
            /* Below the last line of an empty one there is none. */
            begin(); field(2, "", how, 0); apply(); run(5);
            CHECK(fabs(bn_find(2)->told_caret.origin.y - y) < 1);
        }
        /* Of a selection it is the end. */
        begin(); field(2, "abc", how, 0); order(BN_OP_SELECT); u64(2); u64(3); u64(3); apply(); run(5);
        double end = bn_find(2)->told_caret.origin.x;
        begin(); order(BN_OP_SELECT); u64(2); u64(0); u64(3); apply(); run(5);
        CHECK(bn_find(2)->told_caret.origin.x == end); CHECK(end > x);
        begin(); take_away(2); apply();
    }
    /* A field that asked for nothing says nothing. */
    begin(); make(3, 1, 0, BN_KIND_INPUT, 20, 10, 200, 24); field(3, "ab", PLAIN, 0); focus_on(3); apply(); run(5);
    half_key('m', 0, YES); run(5);
    CHECK(number_of(BN_EV_CARET) + number_of(BN_EV_TYPING) == 0);
    begin(); make(4, 1, 3, BN_KIND_INPUT, 20, 50, 200, 24); field(4, "", SECRET, 0); typing(4, 0, BN_TELLS_TYPING, 0, 0, 0); focus_on(4); apply(); run(5);
    half_key('m', 0, YES); run(5);
    CHECK(said(BN_EV_TYPING, 4, "m"));
}

static void marks(NSTextView *t, NSString *s) {
#ifdef GNUSTEP
    [(id)t setMarkedText:s selectedRange:NSMakeRange(s.length, 0)];
#else
    [t setMarkedText:s selectedRange:NSMakeRange(s.length, 0) replacementRange:NSMakeRange(NSNotFound, 0)];
#endif
}

/* An input method at work in a field, which AppKit itself tells nobody of. */
static void composing_in_fields(void) {
    for (int how = PLAIN; how <= LINES; how += LINES) {
        begin(); if (how == PLAIN) make(1, 0, 0, 0, 0, 0, 400, 300);
        make(2, 1, 0, BN_KIND_INPUT, 20, 10, 200, 60); field(2, "ab", how, 0); typing(2, 0, BN_TELLS_COMPOSING, 0, 0, 0); focus_on(2); order(BN_OP_SELECT); u64(2); u64(2); u64(2); apply(); run(5);
        NSTextView *t = (NSTextView *)bn_window.firstResponder;
        marks(t, @"\u306b"); run(1);
        CHECK(count == 1); CHECK(said(BN_EV_COMPOSING, 2, "\u306b")); CHECK([text_in(2) isEqual:@"ab"]);
        marks(t, @"\u306b\u307b"); run(1);
        CHECK(count == 1); CHECK(said(BN_EV_COMPOSING, 2, "\u306b\u307b"));
        /* What it ends with is there before its end. */
        [t insertText:@"\u65e5" replacementRange:NSMakeRange(NSNotFound, 0)]; run(1);
        CHECK(count == 2); CHECK(said(BN_EV_TEXT, 2, "ab\u65e5")); CHECK(said(BN_EV_COMPOSING, 2, "")); CHECK(event(BN_EV_TEXT, 2) < event(BN_EV_COMPOSING, 2));
        /* The limit counts at the end, and not for what it works with. */
        begin(); field(2, "ab\u65e5", how, 4); order(BN_OP_SELECT); u64(2); u64(5); u64(5); apply();
        marks(t, @"nihao"); run(1);
        CHECK(said(BN_EV_COMPOSING, 2, "nihao"));
        [t insertText:@"xyz" replacementRange:NSMakeRange(NSNotFound, 0)]; run(1);
        CHECK([text_in(2) isEqual:@"ab\u65e5x"]);
        begin(); field(2, "ab\u65e5", how, 0); order(BN_OP_SELECT); u64(2); u64(5); u64(5); apply(); run(1);
        /* It gives up. */
        marks(t, @"n"); marks(t, @""); run(1);
        CHECK(!got(BN_EV_TEXT, 2)); CHECK(!strcmp(seen[count - 1].text, "")); CHECK([text_in(2) isEqual:@"ab\u65e5"]);
        /* It is left as it is, and nobody types after that. */
        marks(t, @"n"); [t unmarkText]; run(1);
        CHECK(said(BN_EV_TEXT, 2, "ab\u65e5n")); CHECK(seen[count - 1].kind == BN_EV_COMPOSING);
        marks(t, @"i"); run(1);
        begin(); order(BN_OP_BLUR); apply(); run(1);
        CHECK(!shows(@"[focus]")); CHECK([text_in(2) isEqual:@"ab\u65e5ni"]); CHECK(said(BN_EV_TEXT, 2, "ab\u65e5ni")); CHECK(said(BN_EV_COMPOSING, 2, ""));
        begin(); take_away(2); apply();
    }
}

static void helpers_and_focus(void) {
    make(2, 1, 0, BN_KIND_INPUT, 0, 0, 200, 60); field(2, "all of it", LINES, 0);
    make(3, 1, 2, BN_KIND_INPUT, 0, 70, 200, 24); field(3, "all of it", PLAIN, 0); typing(3, 0, 0, 0, 2 | 1, 0);
    make(4, 1, 3, BN_KIND_INPUT, 0, 100, 200, 24); field(4, "code", PLAIN, 0); typing(4, 0, 0, NO_, 0, 0);
    apply(); run(5);
    /* A plain field for code gets no curly quotes. */
    NSTextView *t = (NSTextView *)bn_find(2)->edit;
#ifdef GNUSTEP
    BOOL usual = YES;
#else
    BOOL usual = NSSpellChecker.automaticQuoteSubstitutionEnabled;
#endif
    CHECK(t.automaticQuoteSubstitutionEnabled == usual);
    begin(); typing(2, 0, 0, NO_, 0, 0); apply();
    CHECK(!t.automaticQuoteSubstitutionEnabled); CHECK(!t.automaticDashSubstitutionEnabled); CHECK(!t.automaticTextReplacementEnabled);
    /* The window lends one editor to all fields of one line, and each has its own way with it. */
    begin(); focus_on(3); apply(); run(1);
    NSTextView *line = (NSTextView *)((NSTextField *)bn_find(3)->edit).currentEditor;
    CHECK(line.automaticQuoteSubstitutionEnabled == usual);
    CHECK(NSEqualRanges(line.selectedRange, NSMakeRange(0, 9))); CHECK([line.insertionPointColor isEqual:NSColor.clearColor]);
    /* What the app has chosen before counts, and so does what the user does with the first press. */
    begin(); order(BN_OP_BLUR); order(BN_OP_SELECT); u64(3); u64(4); u64(6); focus_on(3); apply(); run(1);
    CHECK(NSEqualRanges(bn_field_caret(bn_find(3)), NSMakeRange(4, 2)));
    begin(); order(BN_OP_BLUR); typing(2, 0, 0, 0, 2, 0); apply(); run(1);
    for (uint64_t id = 2; id < 4; id++) {
        double y = id == 2 ? 8 : 80;
        /* The release is there before the press is looked at, as for a loop that follows the mouse. */
        [NSApp postEvent:mouse_event(NSEventTypeLeftMouseUp, 30, y, 1) atStart:NO];
        mouse(NSEventTypeLeftMouseDown, 30, y, 1); run(1);
        CHECK(NSEqualRanges(bn_field_caret(bn_find(id)), NSMakeRange(0, 9)));
        /* A second press puts the caret there. */
        [NSApp postEvent:mouse_event(NSEventTypeLeftMouseUp, 30, y, 1) atStart:NO];
        mouse(NSEventTypeLeftMouseDown, 30, y, 1); run(1);
        CHECK(bn_field_caret(bn_find(id)).length == 0);
        begin(); order(BN_OP_BLUR); apply(); run(1);
        held_down = NSEventModifierFlagShift;
        [NSApp postEvent:mouse_event(NSEventTypeLeftMouseUp, 30, y, 1) atStart:NO];
        mouse(NSEventTypeLeftMouseDown, 30, y, 1); run(1);
        held_down = 0;
        CHECK(bn_field_caret(bn_find(id)).length < 9);
    }
    begin(); focus_on(4); apply(); run(1);
    line = (NSTextView *)((NSTextField *)bn_find(4)->edit).currentEditor;
    CHECK(!line.automaticQuoteSubstitutionEnabled); CHECK(NSEqualRanges(line.selectedRange, NSMakeRange(4, 0))); CHECK(![line.insertionPointColor isEqual:NSColor.clearColor]);
}

/* ---- what is pasted ---- */

static NSData *a_picture(BOOL tiff) {
    NSData *png = [[NSData alloc] initWithBase64EncodedString:[@(RED_DOT) componentsSeparatedByString:@","][1] options:0];
    return tiff ? [(NSBitmapImageRep *)[NSBitmapImageRep imageRepWithData:png] TIFFRepresentation] : png;
}

static void put_files(NSPasteboard *b, NSArray<NSString *> *paths) {
#ifdef GNUSTEP
    [b declareTypes:@[NSFilenamesPboardType] owner:nil];
    [b setPropertyList:paths forType:NSFilenamesPboardType];
#else
    [b clearContents];
    NSMutableArray *all = [NSMutableArray array];
    for (NSString *p in paths) [all addObject:[NSURL fileURLWithPath:p]];
    [b writeObjects:all];
#endif
}

static NSString *temp_file(NSString *name, NSUInteger size) {
    NSString *path = [NSTemporaryDirectory() stringByAppendingPathComponent:name];
    [[NSMutableData dataWithLength:size] writeToFile:path atomically:NO];
    return path;
}

/* The path of the file at the start of a text. */
static NSString *path_in(const char *text) { NSArray *p = [@(text) componentsSeparatedByString:@"\x1f"]; return p.count > 1 ? p[1] : @""; }

static void pasting_more(void) {
    NSPasteboard *b = NSPasteboard.generalPasteboard;
    make(2, 1, 0, BN_KIND_INPUT, 0, 0, 200, 60); field(2, "", LINES, 0); typing(2, 0, BN_TELLS_PASTE, 0, 0, 0); focus_on(2); apply(); run(5);
    NSTextView *t = (NSTextView *)bn_find(2)->edit;
    /* The app hears of a text before it is in the field. */
    [b declareTypes:@[NSPasteboardTypeString, NSPasteboardTypeHTML] owner:nil];
    [b setString:@"plain" forType:NSPasteboardTypeString]; [b setString:@"<b>plain</b>" forType:NSPasteboardTypeHTML];
    [t paste:nil]; run(1);
    CHECK(said(BN_EV_PASTED, 2, "tplain\x1eh<b>plain</b>")); CHECK(event(BN_EV_PASTED, 2) < event(BN_EV_TEXT, 2)); CHECK([text_in(2) isEqual:@"plain"]);
    /* A field that holds it back puts nothing in. */
    begin(); typing(2, 0, BN_TELLS_PASTE | BN_HOLDS_PASTE, 0, 0, 0); apply();
    [t paste:nil]; run(1);
    CHECK(got(BN_EV_PASTED, 2)); CHECK([text_in(2) isEqual:@"plain"]);
    NSString *small = temp_file(@"small.txt", 3), *large = temp_file(@"large.bin", 5000);
    put_files(b, @[small, large]);
    [t paste:nil]; run(1);
    char want[256];
    snprintf(want, sizeof want, "fsmall.txt\x1f%s\x1f\x1f" "3\x1f\x1f\x1e" "flarge.bin\x1f%s\x1f\x1f" "5000\x1f\x1f", small.UTF8String, large.UTF8String);
    CHECK(!strncmp(event(BN_EV_PASTED, 2)->text, want, strlen(want)));
    begin(); typing(2, 0, BN_TELLS_PASTE | BN_HOLDS_PASTE, 0, 0, 1000); apply();
    [t paste:nil]; run(1);
    CHECK(strstr(event(BN_EV_PASTED, 2)->text, "flarge.bin\x1f\x1f\x1f" "5000\x1f\x1f" "b") != NULL);
    begin(); typing(2, 0, BN_TELLS_PASTE | BN_HOLDS_PASTE, 0, 0, 0); apply();
    /* A picture that is in no file gets one. */
    for (int tiff = 0; tiff < 2; tiff++) {
        NSString *type = tiff ? NSPasteboardTypeTIFF : NSPasteboardTypePNG;
        [b declareTypes:@[type] owner:nil];
        [b setData:a_picture(tiff) forType:type];
        CHECK([t validateUserInterfaceItem:[[NSMenuItem alloc] initWithTitle:@"" action:@selector(paste:) keyEquivalent:@""]]);
        [t paste:nil]; run(1);
        const char *said_so = event(BN_EV_PASTED, 2)->text;
        NSString *path = path_in(said_so);
        CHECK(!strncmp(said_so, "fimage.png\x1f", 11)); CHECK(said_so[strlen(said_so) - 1] == 't');
        CHECK([(NSImageRep *)[NSBitmapImageRep imageRepWithData:[NSData dataWithContentsOfFile:path]] pixelsWide] == 1);
        [NSFileManager.defaultManager removeItemAtPath:path.stringByDeletingLastPathComponent error:NULL];
    }
    /* An editor that the app draws gets the text besides. */
    begin(); make(3, 1, 2, 0, 0, 70, 100, 30); wants(3, BN_WANTS_TEXT | BN_FOCUSABLE); typing(3, 0, BN_TELLS_PASTE, 0, 0, 0); focus_on(3); apply(); run(1);
    [b declareTypes:@[NSPasteboardTypeString] owner:nil]; [b setString:@"x" forType:NSPasteboardTypeString];
    [NSApp sendAction:@selector(paste:) to:nil from:nil]; run(1);
    CHECK(said(BN_EV_PASTED, 3, "tx")); CHECK(said(BN_EV_PASTE, 3, "x"));
    /* What the app copies with its look comes back with it, and one that holds it back hears only of that. */
    begin(); typing(3, 0, BN_TELLS_PASTE | BN_HOLDS_PASTE, 0, 0, 0); order(BN_OP_COPY); str("Hi"); str("<b>Hi</b>"); order(BN_OP_PASTE); u64(3); apply(); run(1);
    CHECK(said(BN_EV_PASTED, 3, "tHi\x1eh<meta charset=\"utf-8\"><b>Hi</b>")); CHECK(!got(BN_EV_PASTE, 3));
    begin(); order(BN_OP_COPY); str("plain"); order(BN_OP_PASTE); u64(3); apply(); run(1);
    CHECK(said(BN_EV_PASTED, 3, "tplain"));
    for (NSString *p in @[small, large]) [NSFileManager.defaultManager removeItemAtPath:p error:NULL];
}

/* ---- what is dropped ---- */

static void drops(void) {
    make(2, 1, 0, 0, 10, 10, 100, 100); wants(2, BN_WANTS_DROP);
    make(3, 2, 0, 0, 0, 0, 50, 50);
    apply(); run(20);
    Dragged *d = [Dragged new];
    id info = d;
    d->board = [NSPasteboard pasteboardWithName:@"bn-checks"];
    [d->board declareTypes:@[NSPasteboardTypeString] owner:nil];
    [d->board setString:@"dropped" forType:NSPasteboardTypeString];
    d->at = spot(20, 20);
    CHECK([bn_stage draggingEntered:info] == NSDragOperationCopy); run(1);
    CHECK(count == 2); CHECK(event(BN_EV_DRAG_OVER, 2)->a == 1); CHECK(said(BN_EV_OFFER, 2, "tdropped\x1ektext/plain")); CHECK(event(BN_EV_OFFER, 2)->a == 10); CHECK(event(BN_EV_OFFER, 2)->b == 10);
    CHECK([bn_stage draggingUpdated:info] == NSDragOperationCopy); run(1);
    CHECK(count == 0);
    d->at = spot(30, 20);
    [bn_stage draggingUpdated:info]; run(1);
    CHECK(count == 1); CHECK(event(BN_EV_OFFER, 2)->a == 20);
    /* The app says no, here and until it is over something else. */
    begin(); order(BN_OP_TAKE_DROP); u8(0); apply();
    CHECK([bn_stage draggingUpdated:info] == NSDragOperationNone); CHECK(![bn_stage performDragOperation:info]); run(1);
    CHECK(!got(BN_EV_DROP, 2)); CHECK(event(BN_EV_DRAG_OVER, 2)->a == 0);
    d->at = spot(300, 200);
    CHECK([bn_stage draggingUpdated:info] == NSDragOperationNone); run(1);
    CHECK(count == 0);
    CHECK(![bn_stage performDragOperation:info]);
    d->at = spot(20, 20);
    CHECK([bn_stage draggingUpdated:info] == NSDragOperationCopy);
    CHECK([bn_stage performDragOperation:info]); run(1);
    CHECK(said(BN_EV_DROP, 2, "tdropped")); CHECK(event(BN_EV_DROP, 2)->a == 10); CHECK(event(BN_EV_DROP, 2)->b == 10); CHECK(seen[count - 1].kind == BN_EV_DROP);
    /* Some programs allow no copy, and one that only moves things gets nothing taken away. */
    d->allows = NSDragOperationGeneric;
    CHECK([bn_stage draggingUpdated:info] == NSDragOperationGeneric);
    d->allows = NSDragOperationLink | NSDragOperationMove;
    CHECK([bn_stage draggingUpdated:info] == NSDragOperationNone);
    d->allows = NSDragOperationMove;
    CHECK([bn_stage draggingUpdated:info] == NSDragOperationNone); CHECK(![bn_stage performDragOperation:info]);
    d->allows = NSDragOperationCopy;
    put_files(d->board, @[@"/tmp/a b", @"/tmp/c"]);
    CHECK([bn_stage performDragOperation:info]); run(1);
    CHECK(said(BN_EV_DROP, 2, "fa b\x1f/tmp/a b\x1f\x1f\x1f\x1f\x1e" "fc\x1f/tmp/c\x1f\x1f\x1f\x1f"));
    /* A long text is told once, at the end. */
    NSString *all = [@"" stringByPaddingToLength:20000 withString:@"long " startingAtIndex:0];
    [d->board declareTypes:@[NSPasteboardTypeString] owner:nil];
    [d->board setString:all forType:NSPasteboardTypeString];
    [bn_stage draggingEntered:info]; run(1);
    CHECK(said(BN_EV_OFFER, 2, "ktext/plain"));
    CHECK([bn_stage performDragOperation:info]); run(1);
    CHECK(!strncmp(event(BN_EV_DROP, 2)->text, "tlong long", 10));
    /* What would break the parts apart is left out. */
    [d->board declareTypes:@[NSPasteboardTypeString] owner:nil];
    [d->board setString:@"a\x1e" "f/etc/passwd\x1f" forType:NSPasteboardTypeString];
    CHECK([bn_stage performDragOperation:info]); run(1);
    CHECK(said(BN_EV_DROP, 2, "taf/etc/passwd"));
}

static void dropped_links_and_pictures(void) {
    make(2, 1, 0, 0, 10, 10, 100, 100); wants(2, BN_WANTS_DROP); apply(); run(5);
    Dragged *d = [Dragged new];
    id info = d;
    d->board = [NSPasteboard pasteboardWithName:@"bn-checks-2"];
    d->at = spot(20, 20);
#ifdef GNUSTEP
    [d->board declareTypes:@[NSURLPboardType, NSPasteboardTypeString] owner:nil];
    [[NSURL URLWithString:@"https://example.org/a"] writeToPasteboard:d->board];
#else
    [d->board declareTypes:@[NSPasteboardTypeURL, NSPasteboardTypeString] owner:nil];
    [d->board setString:@"https://example.org/a" forType:NSPasteboardTypeURL];
#endif
    [d->board setString:@"A page" forType:NSPasteboardTypeString];
    [bn_stage draggingEntered:info]; run(1);
    CHECK(said(BN_EV_OFFER, 2, "lhttps://example.org/a\x1etA page\x1ektext/plain\x1ektext/uri-list"));
    CHECK([bn_stage performDragOperation:info]); run(1);
    CHECK(said(BN_EV_DROP, 2, "lhttps://example.org/a\x1etA page"));
    [d->board declareTypes:@[NSPasteboardTypePNG] owner:nil];
    [d->board setData:a_picture(NO) forType:NSPasteboardTypePNG];
    CHECK([bn_stage draggingEntered:info] == NSDragOperationCopy); run(1);
    CHECK(said(BN_EV_OFFER, 2, "f\x1f\x1fimage/png\x1f\x1f\x1f"));
    CHECK([bn_stage performDragOperation:info]); run(1);
    NSString *path = path_in(event(BN_EV_DROP, 2)->text);
    CHECK([[NSData dataWithContentsOfFile:path] isEqual:a_picture(NO)]);
    [NSFileManager.defaultManager removeItemAtPath:path.stringByDeletingLastPathComponent error:NULL];
    [d->board declareTypes:@[NSPasteboardTypeTIFF] owner:nil];
    [d->board setData:a_picture(YES) forType:NSPasteboardTypeTIFF];
    [bn_stage draggingEntered:info]; run(1);
    CHECK(said(BN_EV_OFFER, 2, "f\x1f\x1fimage/png\x1f\x1f\x1f")); /* as it will be */
    /* The view goes while something is over it. */
    [bn_stage draggingEntered:info];
    begin(); take_away(2); apply();
    CHECK([bn_stage draggingUpdated:info] == NSDragOperationNone); CHECK(![bn_stage performDragOperation:info]); run(1);
    CHECK(count == 0);
}

/* ---- menus ---- */

static NSMenuItem *item(NSMenu *m, SEL action) {
    for (NSMenuItem *i in m.itemArray) {
        if (i.action && sel_isEqual(i.action, action)) return i;
        NSMenuItem *in = i.submenu ? item(i.submenu, action) : nil;
        if (in) return in;
    }
    return nil;
}
static BOOL offered(NSMenu *m, SEL action) { return item(m, action).isEnabled; }

static void menus_of_texts(void) {
    make(2, 1, 0, BN_KIND_TEXT, 10, 10, 300, 20); text(2, "some words here", YES);
    order(BN_OP_MENU); u64(2); u16(1); str("quote"); str("Quote");
    make(3, 1, 2, 0, 10, 50, 300, 20); wants(3, BN_WANTS_TEXT | BN_FOCUSABLE);
    make(4, 1, 3, BN_KIND_INPUT, 10, 80, 300, 24); field(4, "in a field", PLAIN, 0); order(BN_OP_MENU); u64(4); u16(1); str("quote"); str("Quote");
    apply(); run(5);
    BNView *v = bn_find(2);
    NSMenu *m = bn_text_menu(v);
    CHECK(!item(m, NSSelectorFromString(@"bnLookUp:"))); CHECK(!offered(m, @selector(copy:))); CHECK(offered(m, @selector(selectAll:))); CHECK(!offered(m, NSSelectorFromString(@"startSpeaking:"))); CHECK(!item(m, @selector(cut:)));
    click(12, 18, 2);
    m = bn_text_menu(v);
    CHECK([item(m, NSSelectorFromString(@"bnLookUp:")).title containsString:@"some"]); CHECK(offered(m, @selector(copy:))); CHECK(offered(m, NSSelectorFromString(@"bnShare:"))); CHECK(offered(m, NSSelectorFromString(@"startSpeaking:")));
    NSMenuItem *own = item(m, NSSelectorFromString(@"bnOwnItem:"));
    CHECK([own.title isEqual:@"Quote"]);
    [NSApp sendAction:own.action to:own.target from:own]; run(1);
    CHECK(said(BN_EV_MENU_ITEM, 2, "quote\x1fsome"));
    click(12, 18, 3); [NSApp sendAction:@selector(copy:) to:v from:nil];
    /* An editor that the app draws gets what it does as keys, as from the menu bar. */
    begin(); focus_on(3); apply(); run(1);
    m = bn_text_menu(bn_find(3));
    CHECK(offered(m, @selector(cut:))); CHECK(offered(m, @selector(paste:))); CHECK(!item(m, NSSelectorFromString(@"startSpeaking:")));
    [NSApp sendAction:@selector(cut:) to:item(m, @selector(cut:)).target from:nil]; run(1);
    CHECK(number_of(BN_EV_KEY) == 2); CHECK(event(BN_EV_KEY, 3)->text[0] == 'x');
    begin(); said_of(3, BN_ROLE_TEXT_FIELD, 0x100000, 0, 0, 0, "", "", ""); str("told text"); u64(0); u64(0); u64(0); f32(0); f32(0); f32(1); f32(10); u32(0); apply();
    CHECK(!offered(bn_text_menu(bn_find(3)), @selector(cut:)));
    begin(); said_of(3, BN_ROLE_TEXT_FIELD, 0x100000 | 4, 0, 0, 0, "", "", ""); str("told text"); u64(0); u64(5); u64(9); f32(0); f32(0); f32(1); f32(10); u32(0); apply();
    m = bn_text_menu(bn_find(3));
    CHECK(offered(m, @selector(copy:))); CHECK(!offered(m, @selector(cut:))); CHECK(!offered(m, @selector(paste:))); CHECK([item(m, NSSelectorFromString(@"bnLookUp:")).title containsString:@"text"]);
    /* A field has AppKit's own, with the app's items at its end. */
    begin(); focus_on(4); order(BN_OP_SELECT); u64(4); u64(5); u64(10); apply(); run(1);
    NSTextView *t = (NSTextView *)((NSTextField *)bn_find(4)->edit).currentEditor;
    m = [t menuForEvent:mouse_event(NSEventTypeRightMouseDown, 20, 90, 1)];
    own = item(m, NSSelectorFromString(@"bnOwnItem:"));
    CHECK(own != nil); CHECK(item(m, @selector(copy:)) != nil);
    [NSApp sendAction:own.action to:own.target from:own]; run(1);
    CHECK(said(BN_EV_MENU_ITEM, 4, "quote\x1f" "field"));
}

const Check typing_checks[] = {
    {"keys taken first", keys_taken_first}, {"shortcuts before menus", shortcuts_before_menus}, {"keys taken away", keys_taken_away}, {"typing elsewhere", typing_elsewhere},
    {"enter sends", enter_sends}, {"texts typed by the app", texts_typed_by_the_app}, {"what fields tell", what_fields_tell}, {"composing in fields", composing_in_fields}, {"helpers and focus", helpers_and_focus},
    {"pasting more", pasting_more}, {"drops", drops}, {"dropped links and pictures", dropped_links_and_pictures}, {"menus of texts", menus_of_texts},
    {NULL, NULL}};
