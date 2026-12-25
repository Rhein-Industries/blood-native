/* More checks of what the user does with the AppKit host: typing into what the app draws, menus on
 * the right button, cursors, moving the window, the system's settings, selecting with the keys, texts
 * that were cut, families of fonts, and the mouse in what is scaled or turned. */
#import "appkit_checks.h"
#include <math.h>
#include <stdio.h>

/* ---- typing into what the app draws ---- */

static void copy_out(const char *s) { begin(); order(BN_OP_COPY); str(s); apply(); }

/* What an input method does, call by call as AppKit makes them. */
static void input_methods(void) {
    enum { EDITOR = BN_WANTS_TEXT | BN_WANTS_KEYS | BN_WANTS_FOCUS | BN_FOCUSABLE | BN_TAB_STOP };
    make(2, 1, 0, 0, 20, 30, 200, 60); wants(2, EDITOR);
    make(3, 1, 2, 0, 20, 100, 200, 60); wants(3, EDITOR);
    focus_on(2); apply(); run(10);
    NSView<NSTextInputClient> *v = (id)bn_find(2);
    NSRange none = NSMakeRange(NSNotFound, 0);
    [v insertText:@"\u00e9" replacementRange:none]; run(1);
    CHECK(count == 1); CHECK(said(BN_EV_KEY_TEXT, 2, "\u00e9"));
    /* The part that is worked on is counted in bytes. */
    [v setMarkedText:@"\u4f60h" selectedRange:NSMakeRange(1, 1) replacementRange:none]; run(1);
    CHECK(count == 1); CHECK(said(BN_EV_COMPOSE, 2, "\u4f60h")); CHECK(event(BN_EV_COMPOSE, 2)->a == 3); CHECK(event(BN_EV_COMPOSE, 2)->b == 4);
    CHECK(v.hasMarkedText); CHECK(NSEqualRanges(v.markedRange, NSMakeRange(0, 2))); CHECK(NSEqualRanges(v.selectedRange, NSMakeRange(1, 1)));
    /* The same once more is no news. */
    [v setMarkedText:@"\u4f60h" selectedRange:NSMakeRange(1, 1) replacementRange:none]; run(1);
    CHECK(count == 0);
    [v setMarkedText:@"\u4f60h" selectedRange:NSMakeRange(2, 0) replacementRange:none]; run(1);
    CHECK(count == 1); CHECK(event(BN_EV_COMPOSE, 2)->a == 4);
    [v insertText:[[NSAttributedString alloc] initWithString:@"\u4f60\u597d"] replacementRange:none]; run(1);
    CHECK(count == 2); CHECK(said(BN_EV_COMPOSE, 2, "")); CHECK(said(BN_EV_KEY_TEXT, 2, "\u4f60\u597d"));
    CHECK(!v.hasMarkedText); CHECK(v.markedRange.location == NSNotFound);
    /* It may end with the text as it is, or with nothing. */
    [v setMarkedText:@"a" selectedRange:NSMakeRange(1, 0) replacementRange:none]; [v unmarkText]; run(1);
    CHECK(said(BN_EV_KEY_TEXT, 2, "a")); CHECK(seen[count - 1].kind == BN_EV_KEY_TEXT);
    [v setMarkedText:@"b" selectedRange:NSMakeRange(1, 0) replacementRange:none]; [v setMarkedText:@"" selectedRange:NSMakeRange(0, 0) replacementRange:none]; run(1);
    CHECK(number_of(BN_EV_COMPOSE) == 2); CHECK(!strcmp(seen[count - 1].text, "")); CHECK(number_of(BN_EV_KEY_TEXT) == 0);
    [v unmarkText]; run(1);
    CHECK(count == 0);
    /* The focus goes elsewhere: nothing is typed. */
    [v setMarkedText:@"c" selectedRange:NSMakeRange(1, 0) replacementRange:none]; run(1);
    begin(); focus_on(3); apply(); run(1);
    CHECK(said(BN_EV_COMPOSE, 2, "")); CHECK(number_of(BN_EV_KEY_TEXT) == 0); CHECK(!v.hasMarkedText);
    /* So does the wish to have text. */
    begin(); focus_on(2); apply(); run(1);
    [v setMarkedText:@"d" selectedRange:NSMakeRange(1, 0) replacementRange:none]; run(1);
    begin(); wants(2, BN_WANTS_KEYS | BN_FOCUSABLE); apply();
    CHECK(!v.hasMarkedText);

    /* The window with the choices: below the node, then where the app says the caret is, also in a
     * view that is scaled. */
    NSRect home = [bn_window convertRectToScreen:[bn_stage convertRect:bn_stage.bounds toView:nil]], r;
    NSRange actual = {9, 9};
    r = [v firstRectForCharacterRange:NSMakeRange(0, 1) actualRange:&actual];
    CHECK(NSEqualRects(r, NSMakeRect(NSMinX(home) + 20, NSMaxY(home) - 90, 200, 60))); CHECK(NSEqualRanges(actual, NSMakeRange(0, 1)));
    begin(); order(BN_OP_TYPE_AT); u64(2); f32(40); f32(10); f32(1); f32(14); apply();
    r = [v firstRectForCharacterRange:NSMakeRange(0, 1) actualRange:NULL];
    CHECK(NSEqualRects(r, NSMakeRect(NSMinX(home) + 60, NSMaxY(home) - 54, 1, 14)));
    begin(); look(2, TRANSFORM); transform(0, 0, 2, 2, 0, 0); apply();
    r = [v firstRectForCharacterRange:NSMakeRange(0, 1) actualRange:NULL];
    CHECK(NSEqualRects(r, NSMakeRect(NSMinX(home) + 100, NSMaxY(home) - 78, 2, 28)));
}

/* Half a letter and a letter of value 0 take nothing else with them. */
static void odd_texts(void) {
    make(2, 1, 0, 0, 20, 30, 200, 60); wants(2, BN_WANTS_TEXT | BN_FOCUSABLE);
    focus_on(2); apply(); run(10);
    unichar half[] = {'a', 0xd83d, 'b'}, nothing[] = {'a', 0, 'b'};
    NSView<NSTextInputClient> *v = (id)bn_find(2);
    [v insertText:[NSString stringWithCharacters:half length:3] replacementRange:NSMakeRange(NSNotFound, 0)]; run(1);
    const char *t = event(BN_EV_KEY_TEXT, 2)->text;
    CHECK(t[0] == 'a'); CHECK(strlen(t) > 2 && t[strlen(t) - 1] == 'b');
    [v insertText:[NSString stringWithCharacters:nothing length:3] replacementRange:NSMakeRange(NSNotFound, 0)];
    uint8_t bytes[200];
    CHECK(bn_next(0) == BN_EVENT_HEAD + 3); /* the length counts */
    bn_read(bytes, sizeof bytes);
    CHECK(!memcmp(bytes + BN_EVENT_HEAD, "a\0b", 3));
}

/* Letters are typed, and every other key is the app's. */
static void keys_in_an_editor(void) {
    make(2, 1, 0, 0, 0, 0, 200, 60); wants(2, BN_WANTS_TEXT | BN_WANTS_KEYS | BN_FOCUSABLE);
    make(3, 1, 2, 0, 0, 70, 200, 60); wants(3, BN_WANTS_KEYS | BN_FOCUSABLE);
    make(4, 1, 3, BN_KIND_INPUT, 0, 140, 200, 24); field(4, "abc", PLAIN, 0);
    focus_on(2); apply(); run(10);
    half_key('x', 0, YES); run(1);
    CHECK(count == 1); CHECK(said(BN_EV_KEY_TEXT, 2, "x"));
    half_key(NSLeftArrowFunctionKey, 0, YES); half_key('\t', 0, YES); half_key(13, 0, YES); half_key(' ', 0, YES); run(1);
    CHECK(number_of(BN_EV_KEY) == 3); CHECK(said(BN_EV_KEY_TEXT, 2, " "));
    half_key('b', NSEventModifierFlagControl, YES); run(1);
    CHECK(number_of(BN_EV_KEY) == 1); CHECK(event(BN_EV_KEY, 2)->mods == BN_CTRL); CHECK(!strncmp(event(BN_EV_KEY, 2)->text, "b\x1f\x1f", 3)); /* it types nothing */
    /* What only wants keys gets letters as keys. */
    begin(); focus_on(3); apply();
    half_key('x', 0, YES); run(1);
    CHECK(number_of(BN_EV_KEY_TEXT) == 0); CHECK(!strncmp(event(BN_EV_KEY, 3)->text, "x\x1fx\x1f", 4)); CHECK(event(BN_EV_KEY, 3)->text[strlen(event(BN_EV_KEY, 3)->text) - 1] == 'x');

    CHECK([bn_place_name(0) isEqual:@"KeyA"]); CHECK([bn_place_name(6) isEqual:@"KeyZ"]); CHECK([bn_place_name(0x24) isEqual:@"Enter"]);
    CHECK([bn_place_name(0x31) isEqual:@"Space"]); CHECK([bn_place_name(0x38) isEqual:@"ShiftLeft"]); CHECK([bn_place_name(0x2f) isEqual:@"Period"]);
    CHECK([bn_place_name(0x52) isEqual:@"Numpad0"]); CHECK([bn_place_name(0x60) isEqual:@"F5"]); CHECK([bn_place_name(0x7a) isEqual:@"F1"]);
    CHECK([bn_place_name(0x73) isEqual:@"Home"]); CHECK([bn_place_name(0x7e) isEqual:@"ArrowUp"]); CHECK([bn_place_name(0x34) isEqual:@""]); CHECK([bn_place_name(999) isEqual:@""]);
}

/* Command and a key, as AppKit asks the window about it before the menu. */
static BOOL command(char c) {
    NSString *s = [NSString stringWithFormat:@"%c", c];
    return [bn_window performKeyEquivalent:[NSEvent keyEventWithType:NSEventTypeKeyDown location:NSMakePoint(0, 0) modifierFlags:NSEventModifierFlagCommand timestamp:0 windowNumber:bn_window.windowNumber context:nil characters:s charactersIgnoringModifiers:s isARepeat:NO keyCode:8]];
}

/* The app has a use for the key that waits. */
static void used_it(void) { begin(); order(BN_OP_PASS_KEY); u8(0); apply(); }

static void edit_commands(void) {
    make(2, 1, 0, 0, 0, 0, 200, 60); wants(2, BN_WANTS_TEXT | BN_WANTS_KEYS | BN_FOCUSABLE);
    make(3, 1, 2, BN_KIND_INPUT, 0, 70, 200, 24); field(3, "abc", PLAIN, 0);
    make(4, 1, 3, BN_KIND_TEXT, 0, 100, 200, 20); text(4, "to select", YES);
    focus_on(2); apply(); run(10);
    CHECK(command('v')); run(1);
    CHECK(count == 1); CHECK(event(BN_EV_KEY, 2)->mods == BN_SUPER); CHECK(event(BN_EV_KEY, 2)->text[0] == 'v');
    used_it();
    CHECK(!command('q'));
    /* Without a focus they are the page's. */
    begin(); order(BN_OP_BLUR); apply();
    CHECK(command('z')); run(1);
    CHECK(got(BN_EV_KEY, 1));
    used_it();
    begin(); focus_on(3); apply();
    CHECK(!command('v'));
    click(5, 110, 2);
    CHECK(!command('c')); CHECK(!command('a')); CHECK(command('x'));
    used_it();
}

static void pasting(void) {
    make(2, 1, 0, 0, 0, 0, 200, 60); wants(2, BN_WANTS_TEXT | BN_WANTS_KEYS | BN_FOCUSABLE);
    make(3, 1, 2, BN_KIND_INPUT, 0, 70, 200, 24); field(3, "abc", PLAIN, 0);
    focus_on(2); apply(); run(10);
    copy_out("from \u00e9");
    begin(); order(BN_OP_PASTE); u64(2); apply(); run(1);
    CHECK(said(BN_EV_PASTE, 2, "from \u00e9"));
    [NSPasteboard.generalPasteboard declareTypes:@[] owner:nil];
    begin(); order(BN_OP_PASTE); u64(2); apply(); run(1);
    CHECK(said(BN_EV_PASTE, 2, ""));
    /* The app's menu, with the mouse. */
    copy_out("menu");
    CHECK([NSApp targetForAction:@selector(paste:)] == bn_find(2));
    [NSApp sendAction:@selector(paste:) to:nil from:nil]; [NSApp sendAction:@selector(cut:) to:nil from:nil]; run(1);
    CHECK(said(BN_EV_PASTE, 2, "menu")); CHECK(number_of(BN_EV_KEY) == 2); CHECK(event(BN_EV_KEY, 2)->mods == BN_SUPER); CHECK(event(BN_EV_KEY, 2)->text[0] == 'x');
    /* A field does all of this itself, and nothing around it is asked. */
    begin(); focus_on(3); apply();
    CHECK(![[NSApp targetForAction:@selector(paste:)] isKindOfClass:[BNView class]]); CHECK(![[NSApp targetForAction:NSSelectorFromString(@"undo:")] isKindOfClass:[BNView class]]);
}

static void picture(uint64_t id, const char *uri) { content(id); u8(0); u32(0); f32(0); str(uri); close_content(); }

static void loaded_pictures(void) {
    make(2, 1, 0, BN_KIND_IMAGE, 0, 0, 20, 20); picture(2, RED_DOT); wants(2, BN_WANTS_LOAD);
    make(3, 1, 2, BN_KIND_IMAGE, 0, 30, 20, 20); wants(3, BN_WANTS_LOAD); picture(3, "data:image/png;base64,AAAA");
    make(4, 1, 3, BN_KIND_IMAGE, 0, 60, 20, 20); picture(4, RED_DOT);
    apply(); run(10);
    CHECK(number_of(BN_EV_LOADED) == 2); CHECK(event(BN_EV_LOADED, 2)->a == 1); CHECK(event(BN_EV_LOADED, 3)->a == 0);
    begin(); picture(2, RED_DOT); wants(2, BN_WANTS_LOAD | BN_WANTS_HOVER); wants(4, BN_WANTS_LOAD); apply(); run(1);
    CHECK(number_of(BN_EV_LOADED) == 1); CHECK(event(BN_EV_LOADED, 4)->a == 1);
    begin(); picture(3, RED_DOT); picture(2, "/nowhere.png"); apply(); run(1);
    CHECK(event(BN_EV_LOADED, 3)->a == 1); CHECK(event(BN_EV_LOADED, 2)->a == 0);
}

/* ---- the mouse ---- */

static void context_menus(void) {
    make(2, 1, 0, 0, 10, 20, 200, 100); wants(2, BN_WANTS_CONTEXT | BN_WANTS_PRESS);
    make(3, 2, 0, 0, 30, 30, 50, 30); wants(3, BN_WANTS_PRESS | BN_WANTS_ACTIVE);
    apply(); run(10);
    mouse(NSEventTypeRightMouseDown, 45, 55, 1); mouse(NSEventTypeRightMouseUp, 45, 55, 1); run(1);
    CHECK(count == 1); CHECK(event(BN_EV_CONTEXT, 2)->a == 35); CHECK(event(BN_EV_CONTEXT, 2)->b == 35);
    held_down = NSEventModifierFlagControl;
    click(45, 55, 1); run(1);
    held_down = 0;
    CHECK(count == 1); CHECK(got(BN_EV_CONTEXT, 2));
    /* Where nothing has a menu, Ctrl and a click is a click. */
    begin(); wants(2, 0); apply();
    mouse(NSEventTypeRightMouseDown, 45, 55, 1); mouse(NSEventTypeRightMouseUp, 45, 55, 1); run(1);
    CHECK(count == 0);
    held_down = NSEventModifierFlagControl;
    click(45, 55, 1); run(1);
    held_down = 0;
    CHECK(got(BN_EV_PRESS, 3)); CHECK(event(BN_EV_PRESS, 3)->mods == BN_CTRL);
    begin(); wants(2, BN_WANTS_CONTEXT | BN_DISABLED); apply();
    mouse(NSEventTypeRightMouseDown, 45, 55, 1); run(1);
    CHECK(count == 0);
}

static void cursor_of(uint64_t id, int c) { look(id, 1024); u8(c); }
/* `run` lets the host work off a movement, as it does before it gives out an event. */
static BOOL shows_cursor(double x, double y, NSCursor *c) {
    [bn_stage mouseMoved:mouse_event(NSEventTypeMouseMoved, x, y, 0)];
    return [NSCursor.currentCursor isEqual:c];
}

static void cursors(void) {
    make(2, 1, 0, 0, 0, 0, 100, 50); cursor_of(2, BN_CURSOR_POINTER);
    make(3, 2, 0, 0, 0, 0, 50, 25);
    make(4, 2, 3, 0, 50, 0, 50, 25); cursor_of(4, BN_CURSOR_CROSSHAIR);
    make(5, 1, 2, BN_KIND_TEXT, 0, 60, 200, 20); text(5, "to select", YES);
    make(6, 1, 5, BN_KIND_TEXT, 0, 90, 300, 20); content(6); u8(0); u32(0); u8(0); u8(1); u32(2); link_part("go on ", ""); link_part("there", "app:x"); close_content();
    make(7, 1, 6, 0, 0, 120, 100, 50); cursor_of(7, BN_CURSOR_GRAB); wants(7, BN_WANTS_POINTER);
    apply(); run(10);
    CHECK(shows_cursor(10, 40, NSCursor.pointingHandCursor)); CHECK(shows_cursor(10, 10, NSCursor.pointingHandCursor));
    CHECK(shows_cursor(60, 10, NSCursor.crosshairCursor)); CHECK(shows_cursor(10, 65, NSCursor.IBeamCursor));
    CHECK(shows_cursor(8, 97, NSCursor.arrowCursor)); CHECK(shows_cursor(55, 97, NSCursor.pointingHandCursor));
    CHECK(shows_cursor(300, 250, NSCursor.arrowCursor));
    /* The app closes the hand while something is dragged. */
    CHECK(shows_cursor(10, 130, NSCursor.openHandCursor));
    mouse(NSEventTypeLeftMouseDown, 10, 130, 1); run(1);
    begin(); cursor_of(7, BN_CURSOR_GRABBING); apply();
    bn_show_cursor();
    CHECK([NSCursor.currentCursor isEqual:NSCursor.closedHandCursor]);
    mouse(NSEventTypeLeftMouseDragged, 20, 140, 1); mouse(NSEventTypeLeftMouseUp, 20, 140, 1);
    bn_show_cursor();
    CHECK([NSCursor.currentCursor isEqual:NSCursor.closedHandCursor]);
    begin(); cursor_of(7, BN_CURSOR_NOT_ALLOWED); apply();
    CHECK(shows_cursor(20, 140, NSCursor.operationNotAllowedCursor));
}

static int window_drags, window_zooms;

/* A part of the page that moves the window, with a button in it. */
static void moving_the_window(void) {
    static BOOL watched;
    if (!watched) {
        watched = YES;
        method_setImplementation(class_getInstanceMethod([NSWindow class], @selector(performWindowDragWithEvent:)), imp_implementationWithBlock(^(id me, NSEvent *e) { (void)me, (void)e; window_drags++; }));
        method_setImplementation(class_getInstanceMethod([NSWindow class], @selector(performZoom:)), imp_implementationWithBlock(^(id me, id from) { (void)me, (void)from; window_zooms++; }));
    }
    window_drags = window_zooms = 0;
    make(2, 1, 0, 0, 0, 0, 400, 100); wants(2, BN_WANTS_PRESS | BN_WANTS_ACTIVE);
    make(3, 2, 0, 0, 0, 0, 400, 40); wants(3, BN_WINDOW_DRAG);
    make(4, 3, 0, 0, 10, 10, 50, 20); wants(4, BN_WANTS_PRESS);
    make(5, 3, 4, BN_KIND_TEXT, 100, 10, 100, 20); text(5, "Title", NO);
    apply(); run(10);
    mouse(NSEventTypeLeftMouseDown, 110, 20, 1); mouse(NSEventTypeLeftMouseDragged, 111, 21, 1);
    CHECK(window_drags == 0);
    mouse(NSEventTypeLeftMouseDragged, 120, 20, 1);
    CHECK(window_drags == 1);
    mouse(NSEventTypeLeftMouseDragged, 130, 20, 1); mouse(NSEventTypeLeftMouseUp, 130, 20, 1); run(1);
    CHECK(window_drags == 1); CHECK(number_of(BN_EV_PRESS) == 0); CHECK(number_of(BN_EV_ACTIVE) == 2);
    /* Without a movement it is a click on what is around it. */
    click(110, 20, 1); run(1);
    CHECK(window_drags == 1); CHECK(got(BN_EV_PRESS, 2));
    /* What is in it keeps its own presses. */
    mouse(NSEventTypeLeftMouseDown, 20, 20, 1); mouse(NSEventTypeLeftMouseDragged, 40, 20, 1); mouse(NSEventTypeLeftMouseUp, 40, 20, 1); run(1);
    CHECK(window_drags == 1); CHECK(got(BN_EV_PRESS, 4));
    /* The user may have chosen something else in the system's settings. */
    NSString *what = [[NSUserDefaults standardUserDefaults] stringForKey:@"AppleActionOnDoubleClick"];
    if (!what || [what isEqual:@"Maximize"]) {
        click(110, 20, 2); run(1);
        CHECK(window_zooms == 1);
    }
}

/* ---- the system's settings ---- */

static void set_dark(BOOL on) {
#ifdef GNUSTEP
    bn_gnustep_settings((BnSettings){.dark = on});
#else
    NSApp.appearance = [NSAppearance appearanceNamed:on ? NSAppearanceNameDarkAqua : NSAppearanceNameAqua];
#endif
}

static void settings_that_change(void) {
    make(2, 1, 0, BN_KIND_TEXT, 0, 0, 100, 20); text(2, "ink", NO); apply();
    set_dark(NO); run(10);
    set_dark(YES); run(50);
    CHECK(number_of(BN_EV_ENV) == 1); CHECK(event(BN_EV_ENV, 0)->mods & BN_ENV_DARK); CHECK(event(BN_EV_ENV, 0)->a == 400);
    set_dark(YES); run(10);
    CHECK(number_of(BN_EV_ENV) == 0);
#ifdef GNUSTEP
    bn_gnustep_settings((BnSettings){.dark = YES, .still = YES}); run(10);
    CHECK(event(BN_EV_ENV, 0)->mods & BN_ENV_LESS_MOTION); CHECK(event(BN_EV_ENV, 0)->mods & BN_ENV_DARK); CHECK(!bn_may_move());
    /* What would move stands at its end at once. */
    begin(); look(1, COLOR | ANIMATED); u32(0xffffffff); f32(1000); f32(0); u32(31); f32(0); f32(0); f32(1); f32(1); frame(1, 0, 0, 300, 300); apply();
    CHECK(!bn_find(1)->easing); CHECK(bn_find(1).frame.size.width == 300);
    bn_gnustep_settings((BnSettings){.contrast = YES}); run(10);
    uint32_t mods = event(BN_EV_ENV, 0)->mods;
    CHECK(mods & BN_ENV_CONTRAST); CHECK(!(mods & (BN_ENV_DARK | BN_ENV_LESS_MOTION)));
#else
    NSApp.appearance = nil;
#endif
    set_dark(NO); run(10);
    /* So does the size, and a press of another window. */
    begin(); order(BN_OP_RESIZE); f32(420); f32(310); apply(); run(50);
    CHECK(event(BN_EV_ENV, 0)->a == 420); CHECK(event(BN_EV_ENV, 0)->b == 310);
    begin(); order(BN_OP_RESIZE); f32(400); f32(300); apply(); run(50);
    /* Another language, and fonts that were put in. */
    [NSNotificationCenter.defaultCenter postNotificationName:NSCurrentLocaleDidChangeNotification object:nil]; run(1);
    CHECK(number_of(BN_EV_LOCALE) == 1);
}

/* ---- selecting with the keys ---- */

static NSString *chosen(uint64_t id) { BNView *v = bn_find(id); return [v->text.shown substringWithRange:v->selected]; }
static NSString *after(unichar c, NSEventModifierFlags mods) { half_key(c, mods | NSEventModifierFlagShift, YES); return chosen(2); }

static void selecting_by_keys(void) {
    enum { OPTION = NSEventModifierFlagOption, COMMAND = NSEventModifierFlagCommand };
    make(2, 1, 0, BN_KIND_TEXT, 10, 10, 300, 100); text(2, "one two, three\nfour \U0001f600 five\n\nsix", YES);
    make(3, 1, 2, 0, 0, 150, 50, 50); wants(3, BN_FOCUSABLE | BN_WANTS_KEYS);
    apply(); run(10);
    /* A double click takes a word; keys move its end. */
    NSRect word = [bn_find(2)->text boxOf:NSMakeRange(4, 3)];
    click(10 + NSMidX(word), 10 + NSMidY(word), 2);
    CHECK([chosen(2) isEqual:@"two"]);
    CHECK([after(NSRightArrowFunctionKey, 0) isEqual:@"two,"]); CHECK([after(NSLeftArrowFunctionKey, 0) isEqual:@"two"]);
    CHECK([after(NSRightArrowFunctionKey, OPTION) isEqual:@"two, three"]);
    CHECK([after(NSRightArrowFunctionKey, 0) isEqual:@"two, three\n"]);
    CHECK([after(NSRightArrowFunctionKey, OPTION) isEqual:@"two, three\nfour"]);
    CHECK([after(NSRightArrowFunctionKey, COMMAND) isEqual:@"two, three\nfour \U0001f600 five"]);
    CHECK([after(NSLeftArrowFunctionKey, COMMAND) isEqual:@"two, three\n"]);
    CHECK([after(NSEndFunctionKey, 0) isEqual:@"two, three\nfour \U0001f600 five\n\nsix"]);
    CHECK([after(NSHomeFunctionKey, 0) isEqual:@"one "]);
    CHECK([after(NSRightArrowFunctionKey, OPTION) isEqual:@" "]);
    CHECK([after(NSRightArrowFunctionKey, 0) isEqual:@""]);
    /* Up and down stay as far across as they began, past a line with nothing in it. */
    CHECK([after(NSDownArrowFunctionKey, 0) hasPrefix:@"two, three\nfou"]);
    NSUInteger far = chosen(2).length;
    CHECK([after(NSDownArrowFunctionKey, 0) isEqual:@"two, three\nfour \U0001f600 five\n"]);
    CHECK(after(NSDownArrowFunctionKey, 0).length > far + 8); after(NSUpArrowFunctionKey, 0); after(NSUpArrowFunctionKey, 0);
    CHECK(chosen(2).length == far);
    CHECK([after(NSDownArrowFunctionKey, OPTION) isEqual:@"two, three\nfour \U0001f600 five"]);
    CHECK([after(NSUpArrowFunctionKey, OPTION) isEqual:@"two, three\n"]);
    CHECK([after(NSUpArrowFunctionKey, COMMAND) isEqual:@"one "]);
    run(1);
    CHECK(number_of(BN_EV_KEY) == 0);
    /* Shift and a click do the same with the mouse, from where it began. */
    held_down = NSEventModifierFlagShift;
    NSRect last = [bn_find(2)->text boxOf:NSMakeRange(9, 5)];
    click(10 + NSMaxX(last) - 1, 10 + NSMidY(last), 1);
    held_down = 0;
    CHECK([chosen(2) isEqual:@"two, three"]);
    /* Escape clears it, and goes to the app after that. */
    half_key(0x1b, 0, YES); run(1);
    CHECK(chosen(2).length == 0); CHECK(number_of(BN_EV_KEY) == 0);
    half_key(0x1b, 0, YES); run(1);
    CHECK(number_of(BN_EV_KEY) == 1);
    /* An overlay over it has the keys. */
    [NSApp sendAction:@selector(selectAll:) to:nil from:nil];
    begin(); make_overlay(9, 1, 1, 200, 200, 50, 50); apply();
    half_key(0x1b, 0, YES); run(1);
    CHECK(got(BN_EV_DISMISS, 9)); CHECK(chosen(2).length > 0);
    begin(); take_away(9); focus_on(3); apply(); run(1);
    CHECK(chosen(2).length == 0);
    half_key(NSRightArrowFunctionKey, NSEventModifierFlagShift, YES); run(1);
    CHECK(number_of(BN_EV_KEY) == 1);
    /* What is written from the right goes on to the left. */
    begin(); text(2, "\u05d0\u05d1\u05d2 \u05d3\u05d4", YES); apply(); run(1);
    click(10 + bn_find(2)->text->w + 200, 12, 1);
    BNView *v = bn_find(2);
    v->fixed = v->moving = 0;
    half_key(NSLeftArrowFunctionKey, NSEventModifierFlagShift, YES);
    CHECK([chosen(2) isEqual:@"\u05d0"]);
    half_key(NSRightArrowFunctionKey, NSEventModifierFlagShift, YES);
    CHECK(chosen(2).length == 0);
}

/* Whatever is written there, every step of every kind ends at the edge of a letter, and enough of them
 * reach the end. */
static void steps_in_any_text(void) {
    static NSString *const all[] = {@"", @"\n", @"\n\n\n", @"a\r\nb\r\n", @"  ", @"e\u0301\u0301 \U0001f468\u200d\U0001f469\u200d\U0001f467\U0001f1e6\U0001f1f9", @"\u05e9\u05dc\u05d5\u05dd abc \u0645\u0631\u062d\u0628\u0627\n123 \u05d0",
        @"\u4f60\u597d\u4e16\u754c\u4f60\u597d\u4e16\u754c\u4f60\u597d\u4e16\u754c", @"one two  three\tfour, five.\nsix-seven don't", @"averyveryveryverylongwordwithoutanyplacetobreakit"};
    size_t whole = sizeof all / sizeof *all;
    int wrong = 0, stuck = 0;
    apply();
    for (size_t i = 0; i <= whole; i++) {
        unichar broken[] = {0xdc00, 'a', 0xd83d, ' ', 0xd83d, '\n', 0xdc00};
        NSString *s = i < whole ? all[i] : [NSString stringWithCharacters:broken length:7];
        BNText *t = [[BNText alloc] initWithString:s style:(BnTextStyle){.size = 14} align:0];
        for (int width = 0; width < 200; width += 60) {
            [t layOut:width slack:0];
            for (int step = BN_BY_LETTER; step <= BN_BY_ALL; step++) for (int back = 0; back < 2; back++) {
                NSUInteger at = back ? s.length : 0, steps = 0;
                double x = -1;
                while (steps++ < 200 && at != (back ? 0 : s.length)) {
                    NSUInteger next = [t from:at by:(BnStep)step back:back across:&x];
                    if (next > s.length || (i < whole && next < s.length && [s rangeOfComposedCharacterSequenceAtIndex:next].location != next) || (back ? next > at : next < at)) wrong++;
                    if (next == at) break;
                    at = next;
                }
                /* The end of a line is as far as that one goes. */
                if (step != BN_BY_LINE_END && at != (back ? 0 : s.length)) stuck++;
            }
            for (NSUInteger k = 0; k <= s.length + 1; k++) for (int clicks = 1; clicks < 4; clicks++) if (NSMaxRange([t wordAt:k clicks:clicks]) > s.length + 1) wrong++;
        }
    }
    CHECK(wrong == 0); CHECK(stuck == 0);
}

/* ---- texts that were cut ---- */

static void line(uint64_t id, const char *s) { content(id); u8(0); u32(1); u8(0); u8(0); u32(1); str(s); str(""); style(); close_content(); }

#ifdef GNUSTEP
static NSPanel *hint(void) {
    for (NSWindow *w in NSApp.windows) if ([w isKindOfClass:[NSPanel class]] && w.isVisible && [NSStringFromClass([w.contentView class]) isEqual:@"BNHint"]) return (NSPanel *)w;
    return nil;
}
static NSString *hinted(void) {
    NSView *h = hint().contentView;
    return h ? ((BNText *)object_getIvar(h, class_getInstanceVariable([h class], "text")))->plain : nil;
}
static void rest_at(double x, double y) { [bn_stage mouseMoved:mouse_event(NSEventTypeMouseMoved, x, y, 0)]; }
#endif

static void cut_texts(void) {
    make(2, 1, 0, BN_KIND_TEXT, 10, 10, 80, 20); line(2, "a label that is longer than its row");
    make(3, 1, 2, BN_KIND_TEXT, 10, 40, 80, 20); line(3, "short");
    make(4, 1, 3, BN_KIND_TEXT, 10, 70, 80, 20); line(4, "another label that is longer than its row");
    apply(); run(20);
    CHECK(bn_find(2)->text->cut); CHECK(!bn_find(3)->text->cut);
#ifdef GNUSTEP
    /* On a Mac the pointer itself is asked again after every change: this needs a hand there. */
    [bn_window makeKeyWindow];
    rest_at(20, 20); run(200);
    CHECK(!hint());
    run(600);
    CHECK([hinted() isEqual:@"a label that is longer than its row"]);
    NSRect at = hint().frame, of = bn_on_screen(bn_find(2), bn_find(2).bounds);
    CHECK(NSMaxY(at) < NSMinY(of)); CHECK(NSMinX(at) == NSMinX(of));
    CHECK(hint().ignoresMouseEvents); CHECK(!hint().isKeyWindow);
    rest_at(20, 50);
    CHECK(!hint());
    run(800);
    CHECK(!hint());
    /* A press hides it until the pointer comes back. */
    rest_at(20, 80); run(800);
    CHECK([hinted() hasPrefix:@"another"]);
    click(20, 80, 1); rest_at(21, 80); run(800);
    CHECK(!hint());
    /* From one row to the next it comes at once, but not after a while. */
    rest_at(20, 50); rest_at(20, 20); run(800);
    CHECK([hinted() hasPrefix:@"a label"]);
    rest_at(20, 80);
    CHECK([hinted() hasPrefix:@"another"]);
    rest_at(20, 50); run(400); rest_at(20, 20); run(100);
    CHECK(!hint());
    /* A line break at the end is nothing that was cut, and no text makes it larger than the screen. */
    rest_at(20, 50);
    begin(); line(2, "short\n"); apply(); run(1); rest_at(20, 20); run(800);
    CHECK(!hint());
    NSMutableString *much = [NSMutableString string];
    for (int i = 0; i < 40000; i++) [much appendFormat:@"word %d ", i];
    rest_at(20, 50);
    begin(); line(2, much.UTF8String); apply(); run(1); rest_at(20, 20); run(1500);
    CHECK(hint() != nil); CHECK(hint().frame.size.height > 100); CHECK(hint().frame.size.height < 500); CHECK(hint().frame.size.width <= 480);
    rest_at(20, 50);
    begin(); line(2, "a label that is longer than its row"); apply();
    rest_at(20, 50); run(400);
    /* The app's own tooltip goes first, and one that shows goes with its text. */
    rest_at(20, 50);
    begin(); order(BN_OP_CREATE); u64(9); u64(0); u64(1); u8(0); u32(1); u8(BN_ROLE_TOOLTIP); frame(9, 200, 200, 50, 20); wants(9, BN_PASSIVE | BN_NO_POINTER); apply();
    rest_at(20, 20); run(800);
    CHECK(!hint());
    begin(); take_away(9); apply(); run(1);
    rest_at(20, 50); rest_at(20, 20); run(800);
    CHECK(hint() != nil);
    begin(); take_away(2); apply();
    CHECK(!hint());
    rest_at(300, 250);
#endif
}

/* ---- families of fonts ---- */

static NSFont *font(const char *families, int weight) { return bn_font((BnTextStyle){.size = 14, .weight = (uint16_t)weight, .family = {families, (uint32_t)strlen(families)}}); }

static void font_families(void) {
    apply();
    NSString *system = [NSFont systemFontOfSize:14 weight:NSFontWeightRegular].familyName, *mono = [NSFont monospacedSystemFontOfSize:14 weight:NSFontWeightRegular].familyName, *other = nil;
    for (NSString *f in NSFontManager.sharedFontManager.availableFontFamilies) if (![f isEqual:system] && ![f isEqual:mono] && ![f hasPrefix:@"."] && f.UTF8String[0] < 0x7f) { other = f; break; }
    char list[300];
    CHECK([font("", 400).familyName isEqual:system]); CHECK([font("No Such Font", 400).familyName isEqual:system]);
    CHECK([font("monospace", 400).familyName isEqual:mono]); CHECK([font(" No Such Font , ui-monospace, serif", 400).familyName isEqual:mono]);
    CHECK([font("system-ui, monospace", 400).familyName isEqual:system]);
    /* In quotes it is a name like any other, which may hold a comma. */
    CHECK([font("\"No, Such\", monospace", 400).familyName isEqual:mono]); CHECK([font("'monospace'", 400).familyName isEqual:system] || [mono.lowercaseString isEqual:@"monospace"]);
    CHECK([font("\"No \\\"Such\\\", serif\", monospace", 400).familyName isEqual:mono]); CHECK([font("\"x\\", 400).familyName isEqual:system]);
    CHECK([font("\"open", 400).familyName isEqual:system]); CHECK([font(",,", 400).familyName isEqual:system]);
    CHECK(other != nil);
    if (other) {
        snprintf(list, sizeof list, "nothing,\"%s\" x, monospace", other.UTF8String);
        CHECK([font(list, 400).familyName isEqual:other]);
        snprintf(list, sizeof list, "\"\\%s\"", other.UTF8String);
        CHECK([font(list, 400).familyName isEqual:other]);
    }
    CHECK(font("monospace", 700) != font("monospace", 400));
#ifndef GNUSTEP
    /* The system's designs are faces of their own. */
    NSString *plain = font("", 400).fontName;
    CHECK(![font("serif", 400).fontName isEqual:plain]); CHECK(![font("ui-rounded", 400).fontName isEqual:plain]); CHECK(![font("ui-serif", 400).fontName isEqual:font("ui-rounded", 400).fontName]);
    CHECK([font("monospace, serif", 400).fontDescriptor objectForKey:NSFontCascadeListAttribute] != nil);
#endif
}

/* ---- the mouse in what is scaled or turned ---- */

static void bent_controls(void) {
    /* The page is twice as large and a little aside, so that what is at x, y shows at 40 + 2x, 20 + 2y. */
    make(2, 1, 0, 0, 40, 20, 200, 140); look(2, TRANSFORM); transform(0, 0, 2, 2, 0, 0);
    make(3, 2, 0, BN_KIND_CONTROL, 0, 0, 100, 24); control(3, BN_BUTTON, 0, "OK");
    make(4, 2, 3, BN_KIND_CONTROL, 0, 30, 100, 20); control(4, BN_CHECKBOX, 0, "Yes");
    make(5, 2, 4, BN_KIND_CONTROL, 0, 60, 120, 20); control(5, BN_SLIDER, 0, "");
    make(6, 2, 5, BN_KIND_INPUT, 0, 90, 120, 20); field(6, "some words", PLAIN, 0); wants(6, BN_WANTS_FOCUS);
    make(7, 2, 6, BN_KIND_INPUT, 0, 112, 120, 24); field(7, "more here", LINES, 0);
    apply(); run(20);
#define X(x) (40 + 2 * (x))
#define Y(y) (20 + 2 * (y))
    /* Where AppKit has the button there is nothing now. */
    CHECK(under(X(50), Y(12)) == 3);
    click(X(90), Y(12), 1); run(5);
    CHECK(number_of(BN_EV_PRESS) == 1); CHECK(got(BN_EV_PRESS, 3));
    mouse(NSEventTypeLeftMouseDown, X(90), Y(12), 1); mouse(NSEventTypeLeftMouseDragged, X(150), Y(12), 1); mouse(NSEventTypeLeftMouseUp, X(150), Y(12), 1); run(5);
    CHECK(number_of(BN_EV_PRESS) == 0);
    click(X(10), Y(40), 1); run(5);
    CHECK(event(BN_EV_TOGGLE, 4)->a == 1);
    mouse(NSEventTypeLeftMouseDown, X(60), Y(70), 1); run(5);
    CHECK(fabs(event(BN_EV_NUMBER, 5)->a - 5) < 0.6);
    mouse(NSEventTypeLeftMouseDragged, X(119), Y(70), 1); mouse(NSEventTypeLeftMouseUp, X(119), Y(70), 1); run(5);
    CHECK(event(BN_EV_NUMBER, 5)->a == 10);
    for (uint64_t id = 6; id < 8; id++) {
        double y = Y(id == 6 ? 100 : 118);
        click(X(118), y, 1); run(5);
        BNView *v = bn_find(id);
        NSUInteger all = bn_field_text(v).length;
        CHECK(v->focused); CHECK(NSEqualRanges(bn_field_caret(v), NSMakeRange(all, 0)));
        click(X(1), y, 1);
        CHECK(NSEqualRanges(bn_field_caret(v), NSMakeRange(0, 0)));
        /* Dragged to the end, and two clicks for a word. */
        mouse(NSEventTypeLeftMouseDown, X(1), y, 1); mouse(NSEventTypeLeftMouseDragged, X(118), y, 1); mouse(NSEventTypeLeftMouseUp, X(118), y, 1);
        CHECK(NSEqualRanges(bn_field_caret(v), NSMakeRange(0, all)));
        click(X(8), y, 2);
        CHECK(NSEqualRanges(bn_field_caret(v), NSMakeRange(0, 4)));
        held_down = NSEventModifierFlagShift;
        click(X(118), y, 1);
        held_down = 0;
        CHECK(NSEqualRanges(bn_field_caret(v), NSMakeRange(0, all)));
    }
    /* The choices of an input method open at the letters, twice as large as those are for AppKit. */
    for (uint64_t n = 6; n < 8; n++) {
        begin(); focus_on(n); apply();
        BNView *v = bn_find(n);
        NSView<NSTextInputClient> *t = n == 6 ? (id)((NSTextField *)v->edit).currentEditor : (id)v->edit;
        CHECK([t respondsToSelector:@selector(firstRectForCharacterRange:actualRange:)]);
        CHECK([((NSTextView *)t).insertionPointColor isEqual:NSColor.labelColor]);
        NSRect all = bn_on_screen(v, v.bounds), r = [t firstRectForCharacterRange:NSMakeRange(4, 1) actualRange:NULL];
        CHECK(NSMinX(r) > NSMinX(all) + 30); CHECK(NSMaxX(r) < NSMaxX(all)); CHECK(NSMinY(r) > NSMinY(all) - 8); CHECK(NSMaxY(r) < NSMaxY(all) + 8); CHECK(r.size.height > 20);
    }
    [bn_window makeFirstResponder:nil];
    /* Turned to stand on end, about its middle at 140, 90. */
    begin(); look(2, TRANSFORM); transform(0, 0, 1, 1, 90, 0.5); apply(); run(5);
    NSPoint p = CGPointApplyAffineTransform(CGPointMake(90, 12), bn_to_parent(bn_find(2)));
    CHECK(under(p.x, p.y) == 3);
    click(p.x, p.y, 1); run(5);
    CHECK(got(BN_EV_PRESS, 3));
    begin(); wants(3, BN_DISABLED); apply();
    click(p.x, p.y, 1); run(5);
    CHECK(number_of(BN_EV_PRESS) == 0);
    /* It goes away while it is held down. */
    begin(); wants(3, 0); apply();
    mouse(NSEventTypeLeftMouseDown, p.x, p.y, 1);
    begin(); take_away(3); apply();
    mouse(NSEventTypeLeftMouseUp, p.x, p.y, 1); run(5);
    CHECK(number_of(BN_EV_PRESS) == 0);
    [bn_window makeFirstResponder:nil];
}

/* AppKit's bar in a view that is twice as large. GNUstep shows none by itself. */
static void bent_bars(void) {
    make(2, 1, 0, 0, 40, 20, 150, 120); look(2, TRANSFORM); transform(0, 0, 2, 2, 0, 0);
    make(3, 2, 0, BN_KIND_SCROLL, 0, 0, 150, 120); scrolls(3, 0, 1, (BnScroll){0}); wants(3, BN_WANTS_SCROLL);
    order(BN_OP_EXTENT); u64(3); f32(150); f32(1200);
    apply(); run(20);
    BNView *v = bn_find(3);
    NSScrollView *s = (NSScrollView *)v->inner;
    s.scrollerStyle = NSScrollerStyleLegacy; s.autohidesScrollers = NO;
    if (![s.verticalScroller isKindOfClass:NSClassFromString(@"BNScroller")]) s.verticalScroller = [[NSClassFromString(@"BNScroller") alloc] initWithFrame:NSMakeRect(0, 0, 16, 120)];
    s.hasVerticalScroller = YES;
    [s tile]; [s reflectScrolledClipView:s.contentView];
    NSScroller *bar = s.verticalScroller;
    NSRect knob = [v convertRect:[bar rectForPart:NSScrollerKnob] fromView:bar];
    CHECK(knob.size.height > 4);
    double x = X(NSMidX(knob)), y = Y(NSMidY(knob));
    CHECK([bn_stage hitTest:[bn_stage.superview convertPoint:spot(x, y) fromView:nil]] == bar);
    mouse(NSEventTypeLeftMouseDown, x, y, 1); mouse(NSEventTypeLeftMouseDragged, x, y + 20, 1); run(5);
    /* As far as the knob went by 10 of its points. */
    double room = [bar rectForPart:NSScrollerKnobSlot].size.height - knob.size.height, most = v->holder.frame.size.height - s.contentView.bounds.size.height;
    CHECK(fabs(bn_scrolled(v).y - 10 / room * most) < 0.2 * most / room);
    mouse(NSEventTypeLeftMouseUp, x, y + 20, 1); run(5);
    click(x, Y(115), 1); run(400);
    CHECK(bn_scrolled(v).y > 10 / room * most + 60);
}

/* ---- what assistive tools are told ---- */

static NSAccessibilityElement *element(NSArray *all, NSUInteger i) { return i < all.count ? all[i] : nil; }

static void links_for_voiceover(void) {
    make(2, 1, 0, BN_KIND_TEXT, 10, 10, 300, 20);
    content(2); u8(0); u32(0); u8(0); u8(1); u32(4); link_part("see ", ""); link_part("one", "https://example.org/1"); link_part(" and ", ""); link_part("two", "app:two"); close_content();
    make(3, 1, 2, BN_KIND_TEXT, 10, 40, 300, 20); said_of(3, BN_ROLE_HEADING, 256, 0, 0, 0, "", "", ""); u32(2);
    content(3); u8(0); u32(0); u8(0); u8(1); u32(2); link_part("Part ", ""); link_part("three", "app:three"); close_content();
    apply(); run(10);
    BNView *v = bn_find(2);
    NSArray *parts = v.accessibilityChildren;
    CHECK(!v.isAccessibilityElement); CHECK(parts.count == 4);
    CHECK([element(parts, 0).accessibilityRole isEqual:NSAccessibilityStaticTextRole]); CHECK([element(parts, 0).accessibilityValue isEqual:@"see "]);
    CHECK([element(parts, 1).accessibilityRole isEqual:NSAccessibilityLinkRole]); CHECK([element(parts, 1).accessibilityLabel isEqual:@"one"]);
    CHECK([element(parts, 1).accessibilityURL.absoluteString isEqual:@"https://example.org/1"]);
    CHECK([element(parts, 3) accessibilityPerformPress]); run(1);
    CHECK(said(BN_EV_LINK, 2, "app:two")); CHECK(![element(parts, 0) accessibilityPerformPress]);
    /* Each has its place, and what is under the finger or the mouse is found. */
    NSRect a = element(parts, 1).accessibilityFrame, b = element(parts, 3).accessibilityFrame, all = v.accessibilityFrame;
    CHECK(NSContainsRect(all, a)); CHECK(NSMaxX(a) < NSMinX(b)); CHECK(a.size.width > 5); CHECK(a.size.width < 60);
    CHECK([v accessibilityHitTest:NSMakePoint(NSMidX(b), NSMidY(b))] == element(parts, 3));
    CHECK([v accessibilityHitTest:NSMakePoint(NSMinX(all) + 2, NSMidY(b))] == element(parts, 0));
    CHECK(v.accessibilityChildren[1] == parts[1]);
    /* The text goes on while a tool holds its parts, and then loses some of them. */
    begin(); content(2); u8(0); u32(0); u8(0); u8(1); u32(5); link_part("see ", ""); link_part("one more", "app:more"); link_part(" and ", ""); link_part("two", "app:two"); link_part(" and so on", ""); close_content(); apply();
    CHECK([element(parts, 1).accessibilityLabel isEqual:@"one more"]); CHECK(element(parts, 1).accessibilityFrame.size.width > a.size.width); CHECK(v.accessibilityChildren.count == 5); CHECK(v.accessibilityChildren[3] == parts[3]);
    begin(); content(2); u8(0); u32(0); u8(0); u8(1); u32(1); link_part("one", "https://example.org/1"); close_content(); apply();
    CHECK(![element(parts, 3) accessibilityPerformPress]); CHECK(NSIsEmptyRect(element(parts, 3).accessibilityFrame));
    /* One that the app names or explains is read as a whole, with its links inside. */
    begin(); said_of(2, 0, 0, 0, 0, 0, "", "opens a page", ""); apply();
    CHECK(v.isAccessibilityElement); CHECK([v.accessibilityHelp isEqual:@"opens a page"]); CHECK(v.accessibilityChildren.count == 1); CHECK([element(v.accessibilityChildren, 0).accessibilityRole isEqual:NSAccessibilityLinkRole]);
    begin(); said_of(2, 0, 0, 0, 0, 0, "", "", "");
    content(2); u8(0); u32(0); u8(0); u8(1); u32(4); link_part("see ", ""); link_part("one", "https://example.org/1"); link_part(" and ", ""); link_part("two", "app:two"); close_content(); apply();
    parts = v.accessibilityChildren;
    /* A heading stays one element, with the link in it. */
    BNView *h = bn_find(3);
    CHECK(h.isAccessibilityElement); CHECK([h.accessibilityLabel isEqual:@"Part three"]); CHECK(h.accessibilityChildren.count == 1);
    CHECK([element(h.accessibilityChildren, 0).accessibilityLabel isEqual:@"three"]);
    CHECK([h accessibilityPerformPress]); run(1);
    CHECK(said(BN_EV_LINK, 3, "app:three"));
    begin(); wants(1, BN_DISABLED); apply();
    CHECK(![element(parts, 3) accessibilityPerformPress]);
}

/* A number that is typed: a screen reader asks its field for more. */
static void number_fields(void) {
    make(2, 1, 0, BN_KIND_INPUT, 0, 0, 100, 24); field(2, "3", PLAIN, 0); said_of(2, BN_ROLE_SPIN_BUTTON, 1024, 0, 0, 0, "Count", "", ""); f64(3); f64(0); f64(INFINITY);
    make(3, 1, 2, BN_KIND_INPUT, 0, 30, 100, 24); field(3, "words", PLAIN, 0);
    apply(); run(10);
    NSView *count_field = bn_find(2)->edit, *plain_field = bn_find(3)->edit;
    CHECK([(id)count_field accessibilityPerformIncrement]); run(1);
    CHECK(number_of(BN_EV_KEY) == 2); CHECK(!strncmp(event(BN_EV_KEY, 2)->text, "ArrowUp\x1f", 8));
    CHECK([count_field isAccessibilitySelectorAllowed:@selector(accessibilityPerformIncrement)]); CHECK(![plain_field isAccessibilitySelectorAllowed:@selector(accessibilityPerformIncrement)]); CHECK(![(id)plain_field accessibilityPerformIncrement]);
}

#ifdef GNUSTEP
/* In a system written from the right every text starts there, whatever its letters are. */
static void from_the_right(void) {
    apply();
    for (int rtl = 0; rtl < 2; rtl++) {
        bn_gnustep_settings((BnSettings){.rtl = rtl != 0});
        begin(); make(2, 1, 0, BN_KIND_TEXT, 0, 0, 300, 20); text(2, "Latin", NO);
        make(3, 1, 2, BN_KIND_TEXT, 0, 30, 300, 20); text(3, "\u05d0\u05d1\u05d2", NO);
        make(4, 1, 3, BN_KIND_INPUT, 0, 60, 300, 24); field(4, "Latin", PLAIN, 0); apply(); run(1);
        for (uint64_t id = 2; id < 4; id++) {
            NSRect r = [bn_find(id)->text boxOf:NSMakeRange(0, 3)];
            CHECK(rtl ? NSMaxX(r) > 250 : NSMaxX(r) < 100);
        }
        /* Also where no line is broken. What is too long for its box goes on where its letters do. */
        for (int i = 0; i < 6; i++) {
            static const char *const words[] = {"Latin", "\u05d0\u05d1\u05d2 \u05d3\u05d4 \u05d0\u05d1\u05d2 \u05d3\u05d4"};
            begin(); content(3); u8(i / 2); u32(0); u8(0); u8(0); u32(1); str(words[i % 2]); str(""); style(); close_content();
            for (int wide = 0; wide < 2; wide++) {
                frame(3, 0, 30, wide ? 300 : 10, 20); apply();
                BNText *t = bn_find(3)->text;
                NSRect r = [t boxOf:NSMakeRange(0, t.shown.length)];
                BOOL to_right = i / 2 == BN_ALIGN_END ? !rtl : rtl;
                if (wide) CHECK(i / 2 == BN_ALIGN_CENTER ? fabs(NSMidX(r) - 150) < 2 : to_right ? fabs(NSMaxX(r) - 300) < 2 : fabs(NSMinX(r)) < 2);
                else CHECK(i % 2 && to_right && i / 2 != BN_ALIGN_CENTER ? fabs(NSMaxX(r) - 10) < 2 && NSMinX(bn_find(3)->ink.frame) < NSMinX(r) : fabs(NSMinX(r)) < 2);
                begin();
            }
        }
        CHECK(((NSTextField *)bn_find(4)->edit).alignment == (rtl ? NSTextAlignmentRight : NSTextAlignmentLeft));
        begin(); take_away(2); take_away(3); take_away(4); apply();
    }
    bn_gnustep_settings((BnSettings){0});
    run(1);
}
#endif

static void more_for_voiceover(void) {
    make(2, 1, 0, 0, 0, 0, 100, 20); wants(2, BN_WANTS_KEYS | BN_FOCUSABLE);
    said_of(2, BN_ROLE_SLIDER, 64 | 512 | 1024 | 2048 | 8 | 16 | 32, 0, 0, 0, "Volume", "", "loud"); u32(3); u32(9); f64(7); f64(0); f64(INFINITY); u64(3); u64(4); u64(5);
    make(3, 1, 2, BN_KIND_TEXT, 0, 30, 100, 20); text(3, "of the bell", NO);
    make(4, 1, 3, 0, 0, 60, 100, 20); said_of(4, BN_ROLE_BUTTON, 0, 0, 0, 2, "Bold", "", "");
    make(5, 1, 4, 0, 0, 90, 100, 20); said_of(5, BN_ROLE_METER, 1024, 0, 0, 0, "Disk", "", ""); f64(1); f64(0); f64(4);
    make(6, 1, 5, 0, 0, 120, 100, 20); said_of(6, BN_ROLE_SPIN_BUTTON, 1024 | 4, 0, 0, 0, "Count", "", ""); f64(1); f64(0); f64(4);
    apply(); run(10);
    BNView *v = bn_find(2), *bold = bn_find(4), *disk = bn_find(5), *spin = bn_find(6);
    CHECK([v.accessibilityValue isEqual:@7]); CHECK([v.accessibilityMinValue isEqual:@0]); CHECK(v.accessibilityMaxValue == nil); CHECK([v.accessibilityValueDescription isEqual:@"loud"]);
    CHECK([v.accessibilityHelp isEqual:@"of the bell"]); CHECK([v.accessibilityLinkedUIElements isEqual:@[bold]]); CHECK([v.accessibilitySelectedChildren isEqual:@[disk]]);
    CHECK([[v accessibilityAttributeValue:@"AXInvalid"] isEqual:@"true"]); CHECK([[v accessibilityAttributeValue:@"AXARIASetSize"] isEqual:@9]); CHECK([[v accessibilityAttributeNames] containsObject:@"AXElementBusy"]);
    CHECK([v isAccessibilitySelectorAllowed:@selector(accessibilityPerformIncrement)]); CHECK(![disk isAccessibilitySelectorAllowed:@selector(accessibilityPerformIncrement)]);
    /* More is the upper arrow. */
    CHECK([v accessibilityPerformIncrement]); run(1);
    CHECK(number_of(BN_EV_KEY) == 2); CHECK(!strncmp(event(BN_EV_KEY, 2)->text, "ArrowUp\x1f", 8)); CHECK(event(BN_EV_KEY, 2)->a == 1);
    CHECK([bold.accessibilitySubrole isEqual:NSAccessibilityToggleSubrole]); CHECK([bold.accessibilityValue isEqual:@1]);
    CHECK([disk.accessibilityRole isEqual:NSAccessibilityLevelIndicatorRole]); CHECK([spin.accessibilityRole isEqual:NSAccessibilityIncrementorRole]); CHECK(![spin accessibilityPerformIncrement]);
    begin(); said_of(2, BN_ROLE_SLIDER, 0, 0, 0, 0, "Volume", "", ""); apply();
    CHECK(v.accessibilityHelp == nil); CHECK(v.accessibilityValue == nil); CHECK([v accessibilityAttributeValue:@"AXInvalid"] == nil); CHECK(v.accessibilitySelectedChildren.count == 0);
}

#ifdef GNUSTEP
/* What the cell of a field tells, which only AppKit declares for every cell. */
@interface NSCell (Spoken)
@property (readonly) NSString *accessibilityRole;
@property (readonly) BOOL isAccessibilityExpanded;
@property (readonly) NSArray *accessibilitySelectedChildren, *accessibilityLinkedUIElements;
- (NSArray *)accessibilityAttributeNames;
- (id)accessibilityAttributeValue:(NSString *)name;
- (BOOL)isAccessibilitySelectorAllowed:(SEL)s;
@end
#endif

/* A field with a list: what is expanded, the lit row and the list, as bits of bn_access say. */
static void tied(uint64_t id, int role, int expanded, int invalid, uint64_t list, uint64_t lit) {
    order(BN_OP_ACCESS); u64(id);
    u8(role); u32(2048 | (invalid ? 16 : 0)); u8(0); u8(0); u8(expanded); u8(0); str("Fruit"); str(""); str("");
    u64(0); u64(list); u64(lit);
}

static void fields_for_voiceover(void) {
    make(2, 1, 0, BN_KIND_INPUT, 0, 0, 100, 24); field(2, "", PLAIN, 0);
    /* The list and its row come after the field, in the same buffer. */
    tied(2, BN_ROLE_COMBOBOX, 2, 1, 3, 4);
    make(3, 1, 2, 0, 0, 30, 100, 60); said_of(3, BN_ROLE_LISTBOX, 0, 0, 0, 0, "", "", "");
    make(4, 3, 0, 0, 0, 0, 100, 20); said_of(4, BN_ROLE_OPTION, 0, 0, 2, 0, "Apple", "", "");
    make(5, 1, 3, BN_KIND_INPUT, 0, 100, 100, 24); field(5, "", SECRET, 0);
    make(6, 1, 5, BN_KIND_INPUT, 0, 130, 100, 60); field(6, "", LINES, 0);
    tied(6, BN_ROLE_TEXT_FIELD, 0, 1, 0, 0);
    apply(); run(20);
    BNView *in = bn_find(2), *list = bn_find(3), *row = bn_find(4), *secret = bn_find(5), *lines = bn_find(6);
    NSCell *cell = ((NSControl *)in->edit).cell;
    CHECK([cell.accessibilityRole isEqual:NSAccessibilityComboBoxRole]);
    CHECK(cell.isAccessibilityExpanded); CHECK([cell isAccessibilitySelectorAllowed:@selector(isAccessibilityExpanded)]);
    CHECK([cell.accessibilitySelectedChildren isEqual:@[row]]);
    CHECK([cell.accessibilityLinkedUIElements isEqual:@[list]]);
    CHECK([[cell accessibilityAttributeValue:@"AXInvalid"] isEqual:@"true"]); CHECK([[cell accessibilityAttributeNames] containsObject:@"AXInvalid"]);
    /* The editor of a field of several lines answers for itself. */
    CHECK([[(id)lines->edit accessibilityAttributeValue:@"AXInvalid"] isEqual:@"true"]); CHECK([[(id)lines->edit accessibilityAttributeNames] containsObject:@"AXInvalid"]);
    /* So does the one that the window lends to a field with the focus. */
    CHECK(bn_focus(in)); run(10);
    CHECK([[(id)((NSControl *)in->edit).currentEditor accessibilityAttributeValue:@"AXInvalid"] isEqual:@"true"]);
    /* A field that has none of this says nothing about it. */
    NSCell *plain = ((NSControl *)secret->edit).cell;
    CHECK(![plain isAccessibilitySelectorAllowed:@selector(isAccessibilityExpanded)]); CHECK(!plain.accessibilityLinkedUIElements.count);
    CHECK(![[plain accessibilityAttributeNames] containsObject:@"AXInvalid"]);
    /* The list closes and the value is good again. */
    begin(); tied(2, BN_ROLE_COMBOBOX, 1, 0, 0, 0); apply(); run(10);
    CHECK(!cell.isAccessibilityExpanded); CHECK(!cell.accessibilitySelectedChildren.count); CHECK(!cell.accessibilityLinkedUIElements.count);
    CHECK([cell accessibilityAttributeValue:@"AXInvalid"] == nil); CHECK(![[cell accessibilityAttributeNames] containsObject:@"AXInvalid"]);
}

#ifdef GNUSTEP
static void labels_that_change(void) {
    NSMutableArray<NSString *> *read_out = [NSMutableArray array];
    bn_heard = read_out;
    make(2, 1, 0, 0, 0, 0, 100, 20); said_of(2, 0, 0x4000, 0, 0, 0, "3 results", "", ""); u8(1);
    make(3, 1, 2, 0, 0, 30, 100, 20); said_of(3, BN_ROLE_STATUS, 0, 0, 0, 0, "Busy", "", "");
    apply(); run(10);
    CHECK(read_out.count == 0); /* there from the start */
    begin(); said_of(2, 0, 0x4000, 0, 0, 0, "5 results", "", ""); u8(1); said_of(3, BN_ROLE_STATUS, 0, 0, 0, 0, "Idle", "", ""); apply(); run(10);
    CHECK([read_out isEqual:@[@"5 results"]]); /* a status of its own that is not live stays silent */
    [read_out removeAllObjects];
    begin(); make(4, 1, 3, 0, 0, 60, 100, 20); said_of(4, BN_ROLE_ALERT, 0, 0, 0, 0, "Offline", "", ""); apply(); run(10);
    CHECK([read_out isEqual:@[@"Offline"]]);
    [read_out removeAllObjects];
    begin(); said_of(4, BN_ROLE_ALERT, 0, 0, 0, 0, "Back online", "", ""); apply(); run(10);
    CHECK([read_out isEqual:@[@"Back online"]]);
    [read_out removeAllObjects];
    begin(); said_of(4, BN_ROLE_ALERT, 0, 0, 0, 0, "Back online", "", ""); apply(); run(10);
    CHECK(read_out.count == 0);
    bn_heard = nil;
}
#endif

static void texts_for_voiceover(void) {
    make(2, 1, 0, BN_KIND_TEXT, 0, 0, 100, 20); text(2, "3*", NO); said_of(2, 0, 0, 0, 0, 0, "3 stars", "", "");
    make(3, 1, 2, 0, 0, 30, 100, 20); said_of(3, BN_ROLE_OPTION, 0, 0, 0, 0, "Apple", "", "in stock");
    make(4, 1, 3, 0, 0, 60, 100, 20); said_of(4, BN_ROLE_BUTTON, 0, 0, 0, 0, "", "", "");
    order(BN_OP_ACCESS); u64(4); u8(BN_ROLE_BUTTON); u32(2048); u8(0); u8(0); u8(0); u8(0); str("Save"); str("Required"); str(""); u64(5); u64(0); u64(0);
    make(5, 1, 4, BN_KIND_TEXT, 0, 90, 100, 20); text(5, "At least 8 characters", NO);
    make(6, 1, 5, 0, 0, 120, 100, 20); said_of(6, BN_ROLE_BUTTON, 0, 0, 0, 0, "", "", "");
    order(BN_OP_ACCESS); u64(6); u8(BN_ROLE_BUTTON); u32(2048); u8(0); u8(0); u8(0); u8(0); str("Go"); str("Ready?"); str(""); u64(5); u64(0); u64(0);
    apply(); run(10);
    CHECK([bn_find(2).accessibilityValue isEqual:@"3 stars"]); CHECK(bn_find(2).accessibilityLabel == nil);
    CHECK([bn_find(3).accessibilityValue isEqual:@"Apple, in stock"]);
    CHECK([bn_find(4).accessibilityHelp isEqual:@"Required. At least 8 characters"]);
    CHECK([bn_find(6).accessibilityHelp isEqual:@"Ready? At least 8 characters"]);
}

static void cards_for_voiceover(void) {
    /* A card that is read as one, with a button in it that cannot be reached by itself. */
    make(2, 1, 0, 0, 0, 0, 200, 60); said_of(2, 0, 0x2000 | 0x20000 | 0x80000, 0, 0, 0, "", "", ""); str("two days old"); str("card");
    make(3, 2, 0, BN_KIND_TEXT, 0, 0, 100, 20); text(3, "Ada", NO);
    make(4, 2, 3, 0, 0, 20, 100, 20); said_of(4, BN_ROLE_BUTTON, 0, 0, 0, 0, "Open", "", ""); wants(4, BN_WANTS_PRESS);
    make(5, 1, 2, 0, 0, 100, 200, 60); said_of(5, BN_ROLE_LIST, 0x1000, 0, 0, 0, "", "", "");
    make(6, 5, 0, 0, 0, 0, 100, 20); said_of(6, BN_ROLE_BUTTON, 0x8000 | 0x10000, 0, 0, 0, "March", "", ""); u8(2); u8(1);
    make(7, 1, 5, 0, 0, 200, 200, 60); said_of(7, 0, 0x4000, 0, 0, 0, "", "", ""); u8(2);
    apply(); run(10);
    BNView *card = bn_find(2), *list = bn_find(5), *month = bn_find(6);
    CHECK(card.isAccessibilityElement); CHECK(card.accessibilityChildren.count == 0); CHECK([card.accessibilityLabel isEqual:@"Ada Open"]);
    CHECK([card.accessibilityHelp isEqual:@"two days old"]); CHECK([card.accessibilityIdentifier isEqual:@"card"]);
    NSRect in = bn_find(4).accessibilityFrame;
    CHECK([card accessibilityHitTest:NSMakePoint(NSMidX(in), NSMidY(in))] == card);
    CHECK(!list.isAccessibilityElement); CHECK([list.accessibilityChildren containsObject:month] || list.accessibilityChildren.count == 1);
    CHECK([[month accessibilityAttributeValue:@"AXARIACurrent"] isEqual:@"page"]); CHECK([[month accessibilityAttributeValue:@"AXPopupValue"] isEqual:@"menu"]); CHECK([month accessibilityAttributeValue:@"AXARIAPosInSet"] == nil);
}

const Check input_checks[] = {
    {"input methods", input_methods}, {"odd texts", odd_texts}, {"keys in an editor", keys_in_an_editor}, {"edit commands", edit_commands}, {"pasting", pasting}, {"loaded pictures", loaded_pictures},
    {"context menus", context_menus}, {"cursors", cursors}, {"moving the window", moving_the_window}, {"settings that change", settings_that_change},
    {"selecting by keys", selecting_by_keys}, {"steps in any text", steps_in_any_text}, {"cut texts", cut_texts}, {"font families", font_families}, {"bent controls", bent_controls}, {"bent bars", bent_bars},
    {"links for VoiceOver", links_for_voiceover}, {"more for VoiceOver", more_for_voiceover}, {"cards for VoiceOver", cards_for_voiceover}, {"number fields", number_fields},
    {"fields for VoiceOver", fields_for_voiceover}, {"texts for VoiceOver", texts_for_voiceover},
#ifdef GNUSTEP
    {"labels that change", labels_that_change},
    {"from the right", from_the_right},
#endif
     {NULL, NULL}};
