/* Checks of appkit_app.m and appkit_table.m: how the app starts, is asked to end and comes back, its
 * menus, the commands that are about no view, and what VoiceOver is told of tables, texts and actions. */
#import "appkit_checks.h"

#ifdef GNUSTEP
@interface BNView (More)
- (NSArray *)accessibilityRows;
- (NSArray *)accessibilitySelectedRows;
- (NSArray *)accessibilityColumns;
- (NSArray *)accessibilityVisibleCells;
- (NSInteger)accessibilityRowCount;
- (NSInteger)accessibilityColumnCount;
- (id)accessibilityCellForColumn:(NSInteger)column row:(NSInteger)row;
- (id)accessibilityHeader;
- (NSArray *)accessibilityColumnHeaderUIElements;
- (NSInteger)accessibilityIndex;
- (NSRange)accessibilityRowIndexRange;
- (NSRange)accessibilityColumnIndexRange;
- (NSInteger)accessibilityNumberOfCharacters;
- (NSString *)accessibilitySelectedText;
- (NSRange)accessibilitySelectedTextRange;
- (NSInteger)accessibilityInsertionPointLineNumber;
- (NSRange)accessibilityRangeForLine:(NSInteger)line;
- (NSRect)accessibilityFrameForRange:(NSRange)r;
@end
@interface NSObject (More)
- (NSInteger)accessibilityIndex;
- (NSArray *)accessibilityRows;
- (id)accessibilityHeader;
@end
#endif

#ifdef GNUSTEP
static Method answers;
static int answered; /* 0 not, 1 no, 2 yes */

/* What the system would hear is only noted, as a yes ends the process. */
static void note_answers(void) {
    answers = class_getInstanceMethod([NSApplication class], @selector(replyToApplicationShouldTerminate:));
    method_setImplementation(answers, imp_implementationWithBlock(^(id me, BOOL yes) { (void)me; answered = yes ? 2 : 1; }));
}

static void answer(int what) { begin(); order(BN_OP_ANSWER); u8(what); apply(); }
#endif

static void asked_to_end(void) {
    [bn_window performClose:nil];
    run(50);
    CHECK(got(BN_EV_CLOSE, 0)); CHECK(event(BN_EV_CLOSE, 0)->code == BN_CLOSE_WINDOW);
    CHECK(bn_window != nil);
    [NSApp terminate:nil];
    run(50);
    CHECK(got(BN_EV_CLOSE, 0)); CHECK(event(BN_EV_CLOSE, 0)->code == BN_CLOSE_QUIT);
#ifdef GNUSTEP
    id<NSApplicationDelegate> d = NSApp.delegate;
    note_answers();
    /* A logout waits, and hears no once the app says that it stays. */
    bn_gnustep_logs_out = YES;
    CHECK([d applicationShouldTerminate:NSApp] == NSTerminateLater);
    run(50);
    CHECK(event(BN_EV_CLOSE, 0)->code == BN_CLOSE_LOGOUT);
    answer(BN_WAIT);
    run(50);
    CHECK(answered == 0);
    answer(BN_STAY);
    run(50);
    CHECK(answered == 1);
    /* Nobody waits any more. */
    answered = 0;
    answer(BN_STAY);
    run(50);
    CHECK(answered == 0);
    /* An app that never answers does not hold up the system for ever. */
    bn_logout_seconds = 0.1;
    CHECK([d applicationShouldTerminate:NSApp] == NSTerminateLater);
    run(400);
    CHECK(answered == 1);
    /* One that ends says yes. */
    answered = 0;
    bn_logout_seconds = 110;
    CHECK([d applicationShouldTerminate:NSApp] == NSTerminateLater);
    bn_leave_loops();
    run(50);
    CHECK(answered == 2);
    bn_gnustep_logs_out = NO;
#endif
}

static void goes_and_comes(void) {
    apply();
    begin(); order(BN_OP_SHOW); u8(0); apply();
    run(100);
    CHECK(!bn_window.isVisible);
    begin(); make(5, 1, 0, 0, 0, 0, 10, 10); apply();
    CHECK(bn_find(5) != nil);
    CHECK(!bn_window.isVisible); /* a change does not bring it back */
    CHECK(![NSApp.delegate applicationShouldHandleReopen:NSApp hasVisibleWindows:NO]);
    run(50);
    CHECK(got(BN_EV_REOPEN, 0));
    begin(); order(BN_OP_SHOW); u8(1); apply();
    run(100);
    CHECK(bn_window.isVisible);
}

/* A second is spent filling the screen or leaving it, and what is asked meanwhile is held. */
static void hidden_while_it_turns(void) {
    apply();
    bn_window_turns(YES);
    bn_show_window(NO);
    bn_set_mode(BN_MODE_NORMAL); /* asked after it, which does not undo it */
    CHECK(bn_window.isVisible);
    bn_window_turns(NO);
    run(100);
    CHECK(!bn_window.isVisible);
    bn_show_window(YES);
    run(100);
    CHECK(bn_window.isVisible);
}

/* Out of sight, what was decoded of pictures goes. */
static void forgets_out_of_sight(void) {
    apply();
    NSString *dot = @"data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR4nGP4z8DwHwAFAAH/iZk9HQAAAABJRU5ErkJggg==";
    CGImageRef before = CGImageRetain(bn_load_image(dot));
    CHECK(before != NULL); CHECK(bn_load_image(dot) == before);
    bn_show_window(NO);
    run(100);
    CHECK(bn_load_image(dot) != before);
    CGImageRelease(before);
    bn_show_window(YES);
    run(100);
}

static void surroundings(void) {
    bn_tell_surroundings();
    run(50);
    NSMutableString *all = [NSMutableString string];
    for (int i = 0; i < count; i++) if (seen[i].kind == BN_EV_FACTS) [all appendFormat:@"%s\x1f", seen[i].text];
    for (NSString *name in @[@"can\x1fhide", @"device\037desktop", @"clock\0371", @"languages\x1f", @"time_zone\x1f", @"first_weekday\x1f", @"units\x1f"]) check([all rangeOfString:name].length > 0, name.UTF8String, __FILE_NAME__, __LINE__);
    /* What did not change is not told again. */
    bn_tell_look();
    run(50);
    CHECK(number_of(BN_EV_FACTS) == 0);
    [NSWorkspace.sharedWorkspace.notificationCenter postNotificationName:NSWorkspaceDidWakeNotification object:nil];
    run(50);
    CHECK(said(BN_EV_FACTS, 0, "woke\0371"));
    [NSWorkspace.sharedWorkspace.notificationCenter postNotificationName:NSWorkspaceDidWakeNotification object:nil];
    run(50);
    CHECK(said(BN_EV_FACTS, 0, "woke\0371"));
}

static NSMenuItem *item_with(SEL action, NSMenu *m) {
    for (NSMenuItem *i in m.itemArray) {
        if (i.action && sel_isEqual(i.action, action)) return i;
        NSMenuItem *in = i.submenu ? item_with(action, i.submenu) : nil;
        if (in) return in;
    }
    return nil;
}
static NSArray<NSString *> *spoken_languages;

static void standard_menus(void) {
    NSMenu *bar = NSApp.mainMenu;
    CHECK(bar.numberOfItems == 3);
    CHECK([item_with(@selector(terminate:), bar).title isEqual:@"Quit Checks"]);
    CHECK([item_with(@selector(performClose:), bar).keyEquivalent isEqual:@"w"]);
    CHECK([item_with(@selector(orderFrontStandardAboutPanel:), bar).title isEqual:@"About Checks"]);
    NSMenuItem *full = item_with(NSSelectorFromString(@"toggleFullScreen:"), bar);
    CHECK(full.keyEquivalentModifierMask == (NSEventModifierFlagCommand | NSEventModifierFlagControl));
    NSMenu *first = [bar itemAtIndex:0].submenu;
    CHECK([first itemWithTitle:@"Services"].submenu != nil);
    CHECK([first indexOfItemWithTitle:@"Services"] < [first indexOfItem:item_with(@selector(hide:), first)]);
    Method m = class_getClassMethod([NSLocale class], @selector(preferredLanguages));
    IMP was = method_getImplementation(m);
    method_setImplementation(m, imp_implementationWithBlock(^NSArray *(id me) { (void)me; return spoken_languages; }));
    struct { NSString *language, *quit; } all[] = {{@"de-AT", @"Checks beenden"}, {@"zh-Hant-TW", @"結束 Checks"}, {@"zh-TW", @"結束 Checks"}, {@"zh-Hans-CN", @"退出 Checks"}, {@"xx", @"Quit Checks"}};
    for (size_t i = 0; i < sizeof all / sizeof *all; i++) {
        spoken_languages = @[all[i].language, @"en"];
        [NSNotificationCenter.defaultCenter postNotificationName:NSCurrentLocaleDidChangeNotification object:nil];
        CHECK([item_with(@selector(terminate:), NSApp.mainMenu).title isEqual:all[i].quit]);
        run(20);
        CHECK(said(BN_EV_LOCALE, 0, all[i].language.UTF8String));
    }
    method_setImplementation(m, was);
    [NSNotificationCenter.defaultCenter postNotificationName:NSCurrentLocaleDidChangeNotification object:nil];
    /* Menus of the app's own get the menu of services as well, and are not taken away by another language. */
    NSMenu *own = [[NSMenu alloc] initWithTitle:@""], *app = [[NSMenu alloc] initWithTitle:@"A"];
    [app addItemWithTitle:@"Quit" action:@selector(terminate:) keyEquivalent:@"q"];
    [own addItemWithTitle:@"A" action:NULL keyEquivalent:@""].submenu = app;
    bn_set_menu_bar(own, nil);
    CHECK([[app itemAtIndex:0].title isEqual:@"Services"]); CHECK(app.numberOfItems == 3);
    [NSNotificationCenter.defaultCenter postNotificationName:NSCurrentLocaleDidChangeNotification object:nil];
    CHECK(NSApp.mainMenu == own);
    bn_set_menu_bar(own, nil);
    CHECK(app.numberOfItems == 3);
    bn_set_menu_bar(nil, nil);
    CHECK(NSApp.mainMenu.numberOfItems == 3); CHECK(NSApp.mainMenu != own);
}

static void edits(void) {
    apply();
    begin();
    make(2, 1, 0, BN_KIND_INPUT, 10, 10, 200, 30); field(2, "one two", PLAIN, 0); wants(2, BN_FOCUSABLE);
    make(3, 1, 2, BN_KIND_INPUT, 10, 50, 200, 30); field(3, "", PLAIN, 0); wants(3, BN_FOCUSABLE);
    apply();
    run(50);
    begin(); order(BN_OP_EDIT); u8(BN_EDIT_SELECT_ALL); u64(2); order(BN_OP_EDIT); u8(BN_EDIT_COPY); u64(0); apply();
    run(50);
    CHECK(bn_find(2)->focused);
    begin(); order(BN_OP_EDIT); u8(BN_EDIT_PASTE); u64(3); apply();
    run(50);
    CHECK(said(BN_EV_TEXT, 3, "one two"));
    CHECK(bn_find(3)->focused);
    begin(); order(BN_OP_EDIT); u8(BN_EDIT_CUT); u64(99); order(BN_OP_EDIT); u8(200); u64(3); apply(); /* no such node, no such command */
    run(50);
    CHECK(!got(BN_EV_TEXT, 3));
}

static void unknown_commands(void) {
    apply();
    begin();
    order(BN_OP_ANNOUNCE); u8(1); str("three results");
    order(BN_OP_READER_FOCUS); u64(1);
    order(BN_OP_READER_FOCUS); u64(12345);
    order(BN_OP_HAPTIC); u8(BN_TAP_ERROR);
    order(BN_OP_APPEARANCE); u8(2);
    order(BN_OP_APPEARANCE); u8(0);
    order(BN_OP_STATUS_BAR); u8(1); u8(0); u8(0);
    order(250); str("from a later version");
    apply();
    run(50);
    CHECK(bn_find(1) != nil);
}

/* ---- loops of the system ---- */

static NSWindow *panel;
static int turns;
static BOOL ends;
static uint32_t take_turn(void *app) {
    (void)app;
    while (bn_next(0)) turns++;
    return ends;
}
@interface BNLoops : NSObject
@end
@implementation BNLoops
+ (void)runPanel { [NSApp runModalForWindow:panel]; [panel orderOut:nil]; }
+ (void)push { bn_push((BnEvent){.kind = BN_EV_REOPEN}); }
+ (void)finish { ends = YES; bn_push((BnEvent){.kind = BN_EV_REOPEN}); }
@end

static void turns_in_loops(void) {
    NSArray *modal = @[NSModalPanelRunLoopMode];
    panel = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 100, 50) styleMask:NSWindowStyleMaskTitled backing:NSBackingStoreBuffered defer:NO];
    panel.releasedWhenClosed = NO;
    turns = 0;
    ends = NO;
    [BNLoops performSelector:@selector(runPanel) withObject:nil afterDelay:0];
    [BNLoops performSelector:@selector(push) withObject:nil afterDelay:0.1 inModes:modal];
    [BNLoops performSelector:@selector(finish) withObject:nil afterDelay:0.4 inModes:modal];
    double from = bn_now();
    /* The app hears of things while the panel is open, and can end from there. */
    bn_wait(5000, take_turn, NULL);
    CHECK(turns >= 1);
    CHECK(bn_ending());
    CHECK(!NSApp.modalWindow);
    CHECK(bn_now() - from < 3000);
    bn_wait(0, take_turn, NULL);
    CHECK(!bn_ending());
}

/* ---- the package `system` ---- */

@interface BNFriend : NSObject <NSApplicationDelegate>
@end
static int asked_friend;
@implementation BNFriend
- (NSMenu *)applicationDockMenu:(NSApplication *)a { (void)a; asked_friend++; return nil; }
@end

static void companion(void) {
    BNFriend *f = [BNFriend new];
    SEL dock = @selector(applicationDockMenu:);
    CHECK(![NSApp.delegate respondsToSelector:dock]);
    bn_companion = f;
    CHECK([NSApp.delegate respondsToSelector:dock]);
    [(BNFriend *)NSApp.delegate applicationDockMenu:NSApp];
    CHECK(asked_friend == 1);
    bn_companion = nil;
    CHECK(![NSApp.delegate respondsToSelector:dock]);
}

/* ---- what VoiceOver is told ---- */

enum { PLACE = 512, ACTIONS = 0x40000, TEXT = 0x100000 };

static void own_actions(void) {
    apply();
    begin();
    make(2, 1, 0, 0, 10, 10, 100, 40);
    said_of(2, BN_ROLE_SLIDER, ACTIONS, 0, 0, 0, "Mail", "", "");
    u16(3); str("archive"); str("Archive"); str("increment"); str(""); str("activate"); str("");
    apply();
    BNView *v = bn_find(2);
    CHECK(v->actions.count == 3);
    CHECK([v isAccessibilitySelectorAllowed:@selector(accessibilityPerformIncrement)]);
    CHECK(![v isAccessibilitySelectorAllowed:@selector(accessibilityPerformDecrement)]);
    CHECK([v accessibilityPerformIncrement]);
    CHECK([v accessibilityPerformPress]);
    CHECK(bn_act(v, @"archive")); CHECK(!bn_act(v, @"delete"));
    run(50);
    CHECK(number_of(BN_EV_ACTION) == 3); CHECK(said(BN_EV_ACTION, 2, "increment"));
    begin(); wants(2, BN_DISABLED); apply();
    CHECK(!bn_act(v, @"archive"));
}

static void tables(void) {
    apply();
    begin();
    make(2, 1, 0, 0, 0, 0, 300, 200); said_of(2, BN_ROLE_TABLE, 0, 0, 0, 0, "Prices", "", "");
    make(3, 2, 0, 0, 0, 0, 300, 20); said_of(3, BN_ROLE_ROW, 0, 0, 0, 0, "", "", "");
    make(10, 3, 0, 0, 0, 0, 100, 20); said_of(10, BN_ROLE_COLUMN_HEADER, 0, 0, 0, 0, "Name", "", "");
    make(11, 3, 10, 0, 100, 0, 100, 20); said_of(11, BN_ROLE_COLUMN_HEADER, 0, 0, 0, 0, "Price", "", "");
    /* Rows may lie in groups and boxes. */
    make(4, 2, 3, 0, 0, 20, 300, 100); said_of(4, BN_ROLE_ROW_GROUP, 0, 0, 0, 0, "", "", "");
    make(5, 4, 0, 0, 0, 0, 300, 20); said_of(5, BN_ROLE_ROW, 0, 0, 2, 0, "", "", "");
    make(12, 5, 0, 0, 0, 0, 100, 20); said_of(12, BN_ROLE_CELL, 0, 0, 0, 0, "Tea", "", "");
    make(13, 5, 12, 0, 100, 0, 100, 20); said_of(13, BN_ROLE_CELL, 0, 0, 0, 0, "3", "", "");
    apply();
    run(20);
    BNView *t = bn_find(2);
    CHECK(t.accessibilityRowCount == 2); CHECK(t.accessibilityColumnCount == 2);
    CHECK([t.accessibilityRows isEqual:(@[bn_find(3), bn_find(5)])]);
    CHECK([t.accessibilitySelectedRows isEqual:@[bn_find(5)]]);
    CHECK([t accessibilityCellForColumn:1 row:1] == bn_find(13));
    CHECK([t accessibilityCellForColumn:1 row:7] == nil); CHECK([t accessibilityCellForColumn:-1 row:0] == nil);
    CHECK(t.accessibilityHeader == bn_find(3));
    CHECK([bn_find(13).accessibilityColumnHeaderUIElements isEqual:@[bn_find(11)]]);
    CHECK(NSEqualRanges(bn_find(13).accessibilityRowIndexRange, NSMakeRange(1, 1)));
    CHECK(NSEqualRanges(bn_find(13).accessibilityColumnIndexRange, NSMakeRange(1, 1)));
    CHECK(bn_find(5).accessibilityIndex == 1);
    CHECK(t.accessibilityVisibleCells.count == 4);
    CHECK(t.accessibilityColumns.count == 2);
    id column = t.accessibilityColumns[1];
    CHECK([column accessibilityRows].count == 2); CHECK([column accessibilityHeader] == bn_find(11));
    /* Only the rows in view are there: they say which they are. A column stays the same element. */
    begin(); said_of(5, BN_ROLE_ROW, PLACE, 0, 2, 0, "", "", ""); u32(501); u32(1000); apply();
    /* The row of headers says nothing and comes before them. */
    CHECK(t.accessibilityRowCount == 1001);
    CHECK(bn_find(3).accessibilityIndex == 0); CHECK(bn_find(5).accessibilityIndex == 501);
    CHECK([t accessibilityCellForColumn:0 row:501] == bn_find(12));
    CHECK([t accessibilityCellForColumn:0 row:0] == bn_find(10));
    CHECK(t.accessibilityColumns[1] == column);
    CHECK([t isAccessibilitySelectorAllowed:@selector(accessibilityRows)]);
    CHECK(![bn_find(5) isAccessibilitySelectorAllowed:@selector(accessibilityRows)]);
    CHECK([bn_find(1) accessibilityRows] == nil);
    /* Only the columns in view, behind a cell with the number of the row, and a header over both. */
    begin();
    make(14, 5, 0, 0, 200, 0, 20, 20); said_of(14, BN_ROLE_ROW_HEADER, 0, 0, 0, 0, "501", "", "");
    make(15, 3, 0, 0, 200, 0, 20, 20); said_of(15, BN_ROLE_COLUMN_HEADER, 0, 0, 0, 0, "Goods", "", "");
    said_of(12, BN_ROLE_CELL, PLACE, 0, 0, 0, "Tea", "", ""); u32(7); u32(9);
    said_of(13, BN_ROLE_CELL, PLACE, 0, 0, 0, "3", "", ""); u32(8); u32(9);
    said_of(10, BN_ROLE_COLUMN_HEADER, PLACE, 0, 0, 0, "Name", "", ""); u32(7); u32(9);
    said_of(11, BN_ROLE_COLUMN_HEADER, PLACE, 0, 0, 0, "Price", "", ""); u32(8); u32(9);
    apply();
    CHECK(t.accessibilityColumnCount == 10);
    CHECK([t accessibilityCellForColumn:0 row:501] == bn_find(14)); CHECK([t accessibilityCellForColumn:8 row:501] == bn_find(13));
    CHECK(NSEqualRanges(bn_find(12).accessibilityColumnIndexRange, NSMakeRange(7, 1)));
    CHECK([bn_find(13).accessibilityColumnHeaderUIElements isEqual:@[bn_find(11)]]);
    CHECK([bn_find(14).accessibilityColumnHeaderUIElements isEqual:@[bn_find(15)]] == NO);
}

static void drawn_texts(void) {
    apply();
    begin();
    make(2, 1, 0, 0, 10, 10, 200, 60);
    said_of(2, BN_ROLE_TEXT_FIELD, TEXT, 0, 0, 0, "Notes", "", "");
    /* "für dich" and "zwei" are lines of 9 and 4 bytes; "dich" is selected. */
    str("für dich\nzwei"); u64(0); u64(5); u64(9);
    f32(0); f32(0); f32(1); f32(20);
    u32(2); u64(0); u64(10); f32(0); f32(0); f32(90); f32(20); u64(10); u64(14); f32(0); f32(20); f32(40); f32(20);
    apply();
    BNView *v = bn_find(2);
    CHECK([v.accessibilityValue isEqual:@"für dich\nzwei"]);
    CHECK(v.accessibilityNumberOfCharacters == 13);
    CHECK([v.accessibilitySelectedText isEqual:@"dich"]);
    CHECK(NSEqualRanges(v.accessibilitySelectedTextRange, NSMakeRange(4, 4)));
    CHECK(NSEqualRanges([v accessibilityRangeForLine:1], NSMakeRange(9, 4)));
    CHECK(v.accessibilityInsertionPointLineNumber == 0);
    CHECK([v accessibilityRangeForLine:2].location == NSNotFound);
    NSRect zwei = [v accessibilityFrameForRange:NSMakeRange(9, 2)], all = v.accessibilityFrame;
    CHECK(fabs(zwei.size.width - 20) < 0.5); CHECK(fabs(NSMaxY(all) - NSMaxY(zwei) - 20) < 0.5);
    /* A text that can be selected says as much. */
    begin(); make(3, 1, 2, BN_KIND_TEXT, 10, 100, 200, 20); text(3, "some words", YES); wants(3, BN_FOCUSABLE); apply();
    CHECK(bn_find(3).accessibilityNumberOfCharacters == 10);
    begin(); order(BN_OP_EDIT); u8(BN_EDIT_SELECT_ALL); u64(3); apply();
    CHECK([v isAccessibilitySelectorAllowed:@selector(accessibilitySelectedText)]);
}

const Check app_checks[] = {
    {"the app is asked before it ends", asked_to_end}, {"it lives on without its window", goes_and_comes},
    {"hidden while it turns", hidden_while_it_turns}, {"pictures go out of sight", forgets_out_of_sight}, {"what surrounds it", surroundings},
    {"the standard menus", standard_menus}, {"edits by command", edits}, {"commands about nothing", unknown_commands}, {"turns in the system's loops", turns_in_loops},
    {"what the host leaves to others", companion}, {"actions of the app's own", own_actions}, {"tables", tables}, {"texts that the app draws", drawn_texts}, {NULL, NULL}
};
