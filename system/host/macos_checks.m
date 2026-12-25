/* Checks of the macOS side of the package `system`, without an app: requests go in as bytes, and what the
 * app would hear comes out of bn_posted. The window is the one of desktop/host/appkit.m.
 *
 * scripts/check-gnustep.sh runs them on Linux, where the menus, the window, the clipboard, dialogs and
 * message boxes are GNUstep's, and what that lacks is only seen to be refused. scripts/first-mac.sh runs
 * them on a Mac. They take the clipboard and show windows, but change no setting. */
#import "macos.h"
#include "../../desktop/host/native_host.h"
#import <objc/runtime.h>
#include <math.h>
#include <stdio.h>

static int passed, failures;
static void check(BOOL ok, const char *what, int line) {
    if (ok) { passed++; return; }
    failures++;
    printf("FAIL macos_checks.m, line %d: %s\n", line, what);
}
#define CHECK(x) check((x), #x, __LINE__)

/* ---- asking and hearing ---- */

static NSMutableData *ask(uint8_t kind, NSString *tag) { return sys_event(kind, tag); }
static void hand(NSMutableData *o) { bn_sys_ask(o.bytes, o.length); }
#define text sys_put_text
#define u8 sys_put_u8
#define u32 sys_put_u32
#define f64 sys_put_f64

/* What came, each as its kind, its tag and the bytes behind them. */
@interface Heard : NSObject {
@public
    int kind;
    NSString *tag;
    NSData *rest;
}
@end
@implementation Heard
@end
static NSMutableArray<Heard *> *heard;

static uint32_t turn(void *app) {
    (void)app;
    static uint8_t bytes[1 << 20];
    for (size_t n; (n = bn_posted());) {
        bn_read_post(bytes, sizeof bytes);
        In in = {bytes, bytes + n};
        if (![sys_text(&in) isEqual:@"system"]) continue;
        Heard *h = [Heard new];
        h->kind = sys_u8(&in);
        h->tag = sys_text(&in);
        h->rest = [NSData dataWithBytes:in.at length:(size_t)(in.end - in.at)];
        [heard addObject:h];
    }
    bn_sys_settled(0);
    return 0;
}
static void run(double ms) {
    heard = [NSMutableArray array];
    double stop = bn_now() + ms;
    do { bn_wait(MAX(stop - bn_now(), 0), turn, NULL); turn(NULL); } while (bn_now() < stop);
}
static Heard *last(int kind, NSString *tag) {
    Heard *found = nil;
    for (Heard *h in heard) if (h->kind == kind && [h->tag isEqual:tag]) found = h;
    return found;
}
static In inside(Heard *h) { return (In){h->rest.bytes, (const uint8_t *)h->rest.bytes + h->rest.length}; }
static int answers_to(NSString *tag) { int n = 0; for (Heard *h in heard) n += [h->tag isEqual:tag]; return n; }
/* Why it failed, or -1 if it did not. */
static int refused(NSString *tag) { Heard *h = last(BN_TELL_FAILED, tag); if (!h) return -1; In in = inside(h); return sys_u8(&in); }
static BOOL done(NSMutableData *o, NSString *tag) {
    hand(o);
    run(60);
    Heard *no = last(BN_TELL_FAILED, tag);
    if (no) { In in = inside(no); sys_u8(&in); printf("%s: %s\n", tag.UTF8String, sys_text(&in).UTF8String); }
    return last(BN_TELL_DONE, tag) && answers_to(tag) == 1;
}

/* ---- the window ---- */

typedef struct { int mode; double w, h, x, y; BOOL minimized, visible, focused; } Told;
static BOOL window_told(Told *t) {
    Heard *h = last(BN_TELL_WINDOW, @"");
    if (!h) return NO;
    In in = inside(h);
    t->mode = sys_u8(&in); t->w = sys_f64(&in); t->h = sys_f64(&in); t->x = sys_maybe(&in); t->y = sys_maybe(&in);
    t->minimized = sys_u8(&in); t->visible = sys_u8(&in); t->focused = sys_u8(&in);
    return YES;
}
static NSMutableData *placed(int how, double x, double y, double w, double h) {
    NSMutableData *o = ask(BN_ASK_WINDOW_CHANGE, @"w");
    u8(o, (uint8_t)how);
    sys_put_maybe(o, x); sys_put_maybe(o, y); sys_put_maybe(o, w); sys_put_maybe(o, h);
    u8(o, 0);
    return o;
}
static BOOL near(double a, double b) { return fabs(a - b) < 1.5; }

static void window(void) {
    uint8_t all[4096];
    size_t n = bn_sys_displays(NULL, 0);
    CHECK(n > 4 && n < sizeof all); CHECK(bn_sys_displays(all, sizeof all) == n);
    In in = {all, all + n};
    CHECK(sys_u32(&in) == NSScreen.screens.count);
    CHECK(sys_text(&in).length > 0);
    sys_text(&in);
    CHECK(sys_f64(&in) == 0); CHECK(sys_f64(&in) == 0); CHECK(sys_f64(&in) == ((NSScreen *)NSScreen.screens.firstObject).frame.size.width);
    Told t;
    CHECK(done(placed(3, 100, 120, 500, 300), @"w"));
    run(400);
    double place[5];
    bn_sys_window(place, 5);
    CHECK(near(place[0], 500)); CHECK(near(place[1], 300)); CHECK(place[2] == 0); CHECK(near(place[3], 100)); CHECK(near(place[4], 120));
    /* What is not given stays. */
    CHECK(done(placed(3, NAN, 60, NAN, NAN), @"w"));
    run(400);
    bn_sys_window(place, 5);
    CHECK(near(place[0], 500)); CHECK(near(place[3], 100)); CHECK(near(place[4], 60));
    /* Several steps in a row are told once, when it rests. */
    for (int i = 0; i < 5; i++) hand(placed(3, 100 + 10 * i, 60, NAN, NAN));
    run(600);
    int told = 0;
    for (Heard *h in heard) told += h->kind == BN_TELL_WINDOW;
    CHECK(told <= 2);
    CHECK(window_told(&t)); CHECK(near(t.x, 140)); CHECK(near(t.y, 60)); CHECK(near(t.w, 500)); CHECK(t.visible);
    /* One that fills the screen keeps the size and the place it goes back to. */
    NSMutableData *o = ask(BN_ASK_WINDOW_CHANGE, @"w");
    u8(o, 0); u8(o, BN_MODE_ZOOMED);
    CHECK(done(o, @"w"));
    run(600);
    CHECK(window_told(&t) && t.mode == BN_MODE_ZOOMED); CHECK(near(t.x, 140)); CHECK(near(t.w, 500));
    o = ask(BN_ASK_WINDOW_CHANGE, @"w");
    u8(o, 4); u8(o, 0); f64(o, 420); f64(o, 240); u8(o, 1); f64(o, 50); u8(o, 1); f64(o, 70);
    CHECK(done(o, @"w"));
    run(600);
    CHECK(window_told(&t) && t.mode == BN_MODE_NORMAL); CHECK(near(t.w, 420)); CHECK(near(t.h, 240)); CHECK(near(t.x, 50)); CHECK(near(t.y, 70));
    o = ask(BN_ASK_WINDOW_CHANGE, @"w");
    u8(o, 5); text(o, @"");
    CHECK(done(o, @"w"));
    NSRect room = bn_window.screen.visibleFrame;
    CHECK(near(NSMidX(bn_window.frame), NSMidX(room)));
    o = ask(BN_ASK_WINDOW_CHANGE, @"w");
    u8(o, 5); text(o, @"no such display");
    hand(o); run(50);
    CHECK(refused(@"w") == BN_NO_MISSING);
    /* What was placed a moment ago is where a window that fills the screen goes back to. */
    hand(placed(3, 130, 90, 380, 260));
    o = ask(BN_ASK_WINDOW_CHANGE, @"w"); u8(o, 0); u8(o, BN_MODE_ZOOMED); hand(o);
    run(600);
    CHECK(window_told(&t) && t.mode == BN_MODE_ZOOMED); CHECK(near(t.x, 130)); CHECK(near(t.y, 90)); CHECK(near(t.w, 380)); CHECK(near(t.h, 260));
#ifdef GNUSTEP
    /* Its zoom does not go back. */
    o = ask(BN_ASK_WINDOW_CHANGE, @"w"); u8(o, 4); u8(o, 0); f64(o, 380); f64(o, 260); u8(o, 1); f64(o, 130); u8(o, 1); f64(o, 90); hand(o);
#else
    o = ask(BN_ASK_WINDOW_CHANGE, @"w"); u8(o, 0); u8(o, BN_MODE_NORMAL); hand(o);
#endif
    run(600);
    CHECK(window_told(&t) && t.mode == BN_MODE_NORMAL); CHECK(near(t.x, 130)); CHECK(near(t.w, 380));
    /* Away and back. */
    o = ask(BN_ASK_WINDOW, @"w"); u8(o, 0);
    CHECK(done(o, @"w"));
    CHECK(!bn_window.isVisible); CHECK(window_told(&t) && !t.visible);
    o = ask(BN_ASK_WINDOW, @"w"); u8(o, 1);
    CHECK(done(o, @"w"));
    CHECK(bn_window.isVisible);
}

/* ---- menus ---- */

enum { ACTION, SUBMENU, SEPARATOR, HEADING };
static void entry(NSMutableData *o, uint32_t number, uint32_t parent, uint8_t kind, NSString *label, NSString *id_, NSString *role, BOOL disabled, uint8_t check, uint8_t mods, NSString *key) {
    u32(o, number); u32(o, parent); u8(o, kind); text(o, label); text(o, id_); text(o, role); u8(o, disabled); u8(o, check); u8(o, 0);
    text(o, @""); text(o, @""); text(o, @""); u8(o, mods); text(o, key);
}

static void choose(NSMenu *m, NSInteger at) {
    NSMenuItem *i = [m itemAtIndex:at];
    [NSApp sendAction:i.action to:i.target from:i];
}

static void menus(void) {
    NSMutableData *o = ask(BN_ASK_MENU_BAR, @"bar");
    u32(o, 14);
    entry(o, 1, 0, SUBMENU, @"Notes", @"", @"", NO, 0, 0, @"");
    entry(o, 14, 1, ACTION, @"About %{app}", @"", @"about", NO, 0, 0, @"");
    entry(o, 2, 1, ACTION, @"Quit Notes", @"", @"quit", NO, 0, 8, @"q");
    entry(o, 3, 0, SUBMENU, @"File", @"file", @"", NO, 0, 0, @"");
    entry(o, 4, 3, ACTION, @"New", @"new", @"", NO, 0, 8 | 4, @"n");
    entry(o, 5, 3, SEPARATOR, @"", @"", @"", NO, 0, 0, @"");
    entry(o, 6, 3, ACTION, @"Read only", @"lock", @"", NO, 2, 0, @"f5");
    entry(o, 7, 3, ACTION, @"Print", @"print", @"", YES, 0, 0, @"backspace");
    entry(o, 8, 3, SUBMENU, @"More", @"", @"", NO, 0, 0, @"");
    entry(o, 9, 8, HEADING, @"Rare", @"", @"", NO, 0, 0, @"");
    entry(o, 10, 8, ACTION, @"Export", @"export", @"", NO, 1, 0, @"");
    entry(o, 11, 0, SUBMENU, @"Window", @"", @"", NO, 0, 0, @"");
    entry(o, 12, 11, ACTION, @"Minimize", @"", @"minimize", NO, 0, 8, @"m");
    entry(o, 13, 0, ACTION, @"Help", @"help", @"", NO, 0, 0, @"");
    CHECK(done(o, @"bar"));
    NSMenu *bar = NSApp.mainMenu;
    CHECK(bar.numberOfItems == 4);
    CHECK([[[bar itemAtIndex:0].submenu itemAtIndex:0].title isEqual:@"About Checks"]);
    NSMenu *file = [bar itemAtIndex:1].submenu;
    CHECK(file.numberOfItems == 5); CHECK([file itemAtIndex:1].isSeparatorItem);
    NSMenuItem *new = [file itemAtIndex:0];
    CHECK([new.keyEquivalent isEqual:@"n"]); CHECK(new.keyEquivalentModifierMask == (NSEventModifierFlagCommand | NSEventModifierFlagShift));
    CHECK([file itemAtIndex:2].state == NSControlStateValueOn);
    CHECK([[file itemAtIndex:2].keyEquivalent characterAtIndex:0] == NSF5FunctionKey);
    CHECK([file itemAtIndex:3].action == NULL);
    CHECK(NSApp.windowsMenu == [bar itemAtIndex:2].submenu);
    CHECK([[bar itemAtIndex:0].submenu itemWithTitle:@"Services"] != nil);
    choose(file, 0);
    run(50);
    Heard *h = last(BN_TELL_MENU_CHOSEN, @"bar");
    CHECK(h != nil);
    if (h) { In in = inside(h); CHECK([sys_text(&in) isEqual:@"new"]); CHECK(!sys_text(&in).length); }
    choose([file itemAtIndex:4].submenu, 1);
    run(50);
    h = last(BN_TELL_MENU_CHOSEN, @"bar");
    if (h) { In in = inside(h); CHECK([sys_text(&in) isEqual:@"export"]); }
    /* A command at the top stands in a menu of its own. */
    CHECK([[bar itemAtIndex:3].submenu itemAtIndex:0].action != NULL);
    /* An old item that is still open somewhere says what it always meant. */
    NSMenuItem *old = [file itemAtIndex:0];
    o = ask(BN_ASK_MENU_BAR, @"bar"); u32(o, 0);
    CHECK(done(o, @"bar"));
    CHECK(NSApp.mainMenu != bar); CHECK(NSApp.mainMenu.numberOfItems == 3);
    [NSApp sendAction:old.action to:old.target from:old];
    run(50);
    CHECK(last(BN_TELL_MENU_CHOSEN, @"bar") != nil);
    /* The Dock asks the app's delegate for its menu. */
    o = ask(BN_ASK_DOCK_MENU, @"dock"); u32(o, 1); entry(o, 1, 0, ACTION, @"New note", @"new", @"", NO, 0, 0, @"");
    CHECK(done(o, @"dock"));
    NSMenu *dock = [(id)NSApp.delegate applicationDockMenu:NSApp];
    CHECK(dock.numberOfItems == 1);
    if (dock) choose(dock, 0);
    run(50);
    CHECK(last(BN_TELL_MENU_CHOSEN, @"dock") != nil);
    o = ask(BN_ASK_DOCK_MENU, @"dock"); u32(o, 0);
    CHECK(done(o, @"dock"));
    CHECK([(id)NSApp.delegate applicationDockMenu:NSApp] == nil);
}

/* ---- the clipboard ---- */

static BOOL has(uint8_t kind) { hand(ask(kind, @"has")); run(60); Heard *h = last(BN_TELL_HAS, @"has"); In in = h ? inside(h) : (In){0}; return h && sys_u8(&in); }

static void clipboard(void) {
    NSMutableData *o = ask(BN_ASK_COPY, @"c"); text(o, @"für dich"); u8(o, 1); text(o, @"<b>für dich</b>");
    CHECK(done(o, @"c"));
    CHECK(has(BN_ASK_HAS_TEXT)); CHECK(!has(BN_ASK_HAS_IMAGE));
    hand(ask(BN_ASK_PASTE, @"p")); run(60);
    Heard *h = last(BN_TELL_TEXT, @"p");
    CHECK(h != nil);
    if (h) { In in = inside(h); CHECK(sys_u8(&in)); CHECK([sys_text(&in) isEqual:@"für dich"]); CHECK([sys_maybe_text(&in) isEqual:@"<b>für dich</b>"]); }
    /* Data of the app's own, and a text for everybody else. */
    const uint8_t card[] = {0, 1, 255, 0};
    o = ask(BN_ASK_COPY_DATA, @"c"); u32(o, 2);
    text(o, @"application/x-notes-card"); sys_put_bytes(o, [NSData dataWithBytes:card length:4]); text(o, @"text/plain"); sys_put_bytes(o, [NSData dataWithBytes:"card" length:4]);
    CHECK(done(o, @"c"));
    for (NSString *kind in @[@"application/x-notes-card", @"text/plain", @"application/x-other"]) {
        o = ask(BN_ASK_PASTE_DATA, @"d"); text(o, kind); hand(o); run(60);
        h = last(BN_TELL_DATA, @"d");
        CHECK(h != nil);
        if (!h) continue;
        In in = inside(h);
        CHECK([sys_text(&in) isEqual:kind]);
        BOOL there = sys_u8(&in) != 0;
        CHECK(there == ![kind isEqual:@"application/x-other"]);
        if (there) CHECK([sys_bytes(&in) isEqual:[NSData dataWithBytes:[kind isEqual:@"text/plain"] ? (const void *)"card" : card length:4]]);
    }
    hand(ask(BN_ASK_PASTE, @"p")); run(60);
    h = last(BN_TELL_TEXT, @"p");
    if (h) { In in = inside(h); CHECK(sys_u8(&in)); CHECK([sys_text(&in) isEqual:@"card"]); CHECK(!sys_u8(&in)); }
    /* What Safari copies is a list with the page in it. One that is broken is none. */
    NSString *archive = @"com.apple.webarchive";
    NSDictionary *main = @{@"WebResourceData": [@"<b>é</b>" dataUsingEncoding:NSUTF16LittleEndianStringEncoding], @"WebResourceTextEncodingName": @"UTF-16LE"};
    for (NSData *d in @[[NSPropertyListSerialization dataWithPropertyList:@{@"WebMainResource": main} format:NSPropertyListBinaryFormat_v1_0 options:0 error:NULL],
                        [NSPropertyListSerialization dataWithPropertyList:@{@"WebMainResource": @[@1]} format:NSPropertyListBinaryFormat_v1_0 options:0 error:NULL], [NSData dataWithBytes:"no list" length:7]]) {
        static int nth;
        [NSPasteboard.generalPasteboard declareTypes:@[archive] owner:nil];
        [NSPasteboard.generalPasteboard setData:d forType:archive];
        hand(ask(BN_ASK_PASTE, @"p")); run(60);
        h = last(BN_TELL_TEXT, @"p");
        CHECK(h != nil);
        if (h) { In in = inside(h); BOOL there = sys_u8(&in) != 0; CHECK(there == !nth); if (there) { CHECK(!sys_text(&in).length); CHECK([sys_maybe_text(&in) isEqual:@"<b>é</b>"]); } }
        nth++;
    }
    /* A picture comes back as one that every app reads. */
    NSBitmapImageRep *r = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL pixelsWide:3 pixelsHigh:2 bitsPerSample:8 samplesPerPixel:4 hasAlpha:YES isPlanar:NO colorSpaceName:NSDeviceRGBColorSpace bytesPerRow:0 bitsPerPixel:0];
    memset(r.bitmapData, 200, (size_t)(r.bytesPerRow * 2));
    [NSPasteboard.generalPasteboard declareTypes:@[NSPasteboardTypeTIFF] owner:nil];
    [NSPasteboard.generalPasteboard setData:r.TIFFRepresentation forType:NSPasteboardTypeTIFF];
    CHECK(has(BN_ASK_HAS_IMAGE)); CHECK(!has(BN_ASK_HAS_TEXT));
    hand(ask(BN_ASK_PASTE_IMAGE, @"i")); run(200);
    h = last(BN_TELL_IMAGE, @"i");
    CHECK(h != nil);
    if (h) {
        In in = inside(h);
        CHECK(sys_u8(&in));
        NSData *png = sys_bytes(&in);
        CHECK(png.length > 8 && !memcmp(png.bytes, "\x89PNG", 4));
        for (NSData *d in @[png, r.TIFFRepresentation]) {
            o = ask(BN_ASK_COPY_IMAGE, @"c"); sys_put_bytes(o, d);
            CHECK(done(o, @"c"));
            CHECK(has(BN_ASK_HAS_IMAGE));
        }
    }
    o = ask(BN_ASK_COPY_IMAGE, @"c"); sys_put_bytes(o, [NSData dataWithBytes:"no picture at all" length:17]);
    hand(o); run(60);
    CHECK(refused(@"c") == BN_NO_INVALID);
    o = ask(BN_ASK_COPY_FILES, @"c"); sys_put_texts(o, @[@"/tmp/a b", @"/tmp/ü"]);
    CHECK(done(o, @"c"));
    hand(ask(BN_ASK_PASTE_FILES, @"f")); run(60);
    h = last(BN_TELL_FILES, @"f");
    if (h) { In in = inside(h); CHECK([sys_texts(&in) isEqual:(@[@"/tmp/a b", @"/tmp/ü"])]); }
    o = ask(BN_ASK_COPY_FILES, @"c"); sys_put_texts(o, @[@"a"]);
    hand(o); run(60);
    CHECK(refused(@"c") == BN_NO_INVALID);
}

/* ---- boxes and dialogs ---- */

void bn_wake_appkit(void);
static NSMutableDictionary<NSString *, NSString *> *keys_of;
@interface BNPresser : NSObject
@end
@implementation BNPresser
/* Presses the button with this title in whatever box is open, as soon as there is one. The keys of the buttons
 * seen on the way are noted. */
+ (void)press:(NSString *)title {
    NSMutableArray *views = [NSMutableArray array];
    for (NSWindow *w in NSApp.windows) if (w != bn_window && w.isVisible && w.contentView) [views addObject:w.contentView];
    if (NSApp.modalWindow.contentView) [views addObject:NSApp.modalWindow.contentView];
    NSButton *found = nil;
    for (NSUInteger i = 0; i < views.count; i++) {
        NSView *v = views[i];
        if ([v isKindOfClass:[NSButton class]]) {
            NSButton *b = (NSButton *)v;
            if (b.title) keys_of[b.title] = b.keyEquivalent ?: @"";
            if (!found && [b.title isEqual:title]) found = b;
        }
        [views addObjectsFromArray:v.subviews];
    }
    if (found) { [found performClick:nil]; bn_wake_appkit(); return; }
    [self performSelector:_cmd withObject:title afterDelay:0.1 inModes:@[NSDefaultRunLoopMode, NSModalPanelRunLoopMode]];
}
+ (void)close:(NSArray<NSString *> *)tags { for (NSString *t in tags) hand(ask(BN_ASK_CLOSE_ALERT, t)); }
@end
static void press_soon(NSString *title) { [BNPresser performSelector:@selector(press:) withObject:title afterDelay:0.2 inModes:@[NSDefaultRunLoopMode, NSModalPanelRunLoopMode]]; }
static void give_up(void) { [NSObject cancelPreviousPerformRequestsWithTarget:[BNPresser class]]; }

static NSMutableData *box(NSString *tag, NSArray *buttons, uint32_t cancel, uint32_t preferred) {
    NSMutableData *o = ask(BN_ASK_ALERT, tag);
    text(o, @"Delete the note?"); text(o, @"It cannot be brought back."); sys_put_texts(o, buttons); u32(o, cancel); u32(o, preferred); u8(o, 0); u32(o, BN_SYS_NONE);
    return o;
}
static uint32_t chosen(NSString *tag) {
    Heard *h = last(BN_TELL_CHOSEN, tag);
    if (!h) return 1000;
    In in = inside(h);
    return sys_u32(&in);
}

static void boxes(void) {
    /* While the window is away the box stands for itself, and the app goes on. */
    bn_show_window(NO);
    run(100);
    press_soon(@"Delete");
    hand(box(@"a", @[@"Cancel", @"Delete"], 0, 1));
    hand(ask(BN_ASK_HAS_TEXT, @"meanwhile"));
    run(1500);
    CHECK(chosen(@"a") == 1); CHECK(last(BN_TELL_HAS, @"meanwhile") != nil); CHECK(answers_to(@"a") == 1);
    /* Two at once come one after the other. */
    press_soon(@"Yes"); press_soon(@"No");
    hand(box(@"b", @[@"Yes"], BN_SYS_NONE, 0));
    hand(box(@"c", @[@"No", @"Maybe", @"Later"], 2, 0));
    run(2500);
    CHECK(chosen(@"b") == 0); CHECK(chosen(@"c") == 0);
    /* Of three or more a button that has Enter goes to the top: one that is not there keeps its place. */
    keys_of = [NSMutableDictionary dictionary];
    press_soon(@"Keep");
    hand(box(@"d", @[@"Keep", @"Discard", @"Wait"], BN_SYS_NONE, 2));
    run(1500);
    CHECK(chosen(@"d") == 0); CHECK([keys_of[@"Wait"] isEqual:@""]); CHECK([keys_of[@"Keep"] isEqual:@""]);
    press_soon(@"Store");
    hand(box(@"e", @[@"Store", @"Drop", @"Wait"], BN_SYS_NONE, 0));
    run(1500);
    CHECK([keys_of[@"Store"] isEqual:@"\r"]);
    give_up();
    /* The app takes back the one that is open, and one that waits behind it. */
    hand(box(@"f", @[@"Stay"], BN_SYS_NONE, 0));
    [BNPresser performSelector:@selector(close:) withObject:@[@"g", @"f"] afterDelay:0.3 inModes:@[NSDefaultRunLoopMode, NSModalPanelRunLoopMode]];
    hand(box(@"g", @[@"Too"], BN_SYS_NONE, 0));
    run(1500);
    CHECK(chosen(@"f") == BN_SYS_NONE); CHECK(chosen(@"g") == BN_SYS_NONE); CHECK(last(BN_TELL_DONE, @"f") && last(BN_TELL_DONE, @"g")); CHECK(!NSApp.modalWindow);
    hand(ask(BN_ASK_CLOSE_ALERT, @"f")); run(50);
    CHECK(refused(@"f") == BN_NO_MISSING);
    bn_show_window(YES);
    run(100);
}

static void dialogs(void) {
    NSMutableData *o = ask(BN_ASK_REVEAL, @"r"); text(o, @"/no/such/file");
    hand(o); run(50);
    CHECK(refused(@"r") == BN_NO_MISSING);
    o = ask(BN_ASK_OPEN_URL, @"u"); text(o, @"no address");
    hand(o); run(50);
    CHECK(refused(@"u") == BN_NO_INVALID);
    o = ask(BN_ASK_PERFORM, @"x"); text(o, @"dance");
    hand(o); run(50);
    CHECK(refused(@"x") == BN_NO_INVALID);
    o = ask(BN_ASK_RECENT, @"n"); u8(o, 1); text(o, @"notes.txt"); text(o, @"text/plain");
    hand(o); run(50);
    CHECK(refused(@"n") == BN_NO_INVALID);
    hand(ask(BN_ASK_RECENT, @"n")); run(50);
    CHECK(last(BN_TELL_RECENT, @"n") != nil);
}

/* ---- what opens the app ---- */

#ifdef GNUSTEP
@interface NSObject (Opens)
- (void)application:(NSApplication *)a openURLs:(NSArray *)urls;
@end
#endif

static BOOL launched_with(NSArray *args) {
    Heard *h = last(BN_TELL_LAUNCHED, @"");
    if (!h) return NO;
    In in = inside(h);
    return [sys_texts(&in) isEqual:args];
}

static void openings(void) {
    [(id)NSApp.delegate application:NSApp openURLs:@[[NSURL URLWithString:@"notes://today?a=b"], [NSURL fileURLWithPath:@"/tmp/a b.txt"]]];
    run(50);
    CHECK(launched_with(@[@"notes://today?a=b", @"file:///tmp/a%20b.txt"]));
    /* A second start hands over what it was given and ends. */
    NSMutableData *args = [NSMutableData data];
    sys_put_texts(args, @[@"--new", @"x"]);
    CHECK(bn_sys_start((const uint8_t *)"com.example.Checks", 18, (const uint8_t *)"Checks", 6, 1, args.bytes, args.length) == 0);
    run(1000);
    CHECK(launched_with(@[@"--new", @"x"]));
}

/* ---- all of it ---- */

/* Every request has one answer, also one that is cut off anywhere. */
static void every_request(void) {
    int silent = 0;
    for (int kind = 1; kind <= 45; kind++) {
        /* Those that open something and wait for a person, or that would end the checks. */
        if (kind == BN_ASK_OPEN || kind == BN_ASK_SAVE || kind == BN_ASK_ALERT || kind == BN_ASK_COLOR || kind == BN_ASK_SHARE || kind == BN_ASK_PICTURES || kind == BN_ASK_MAY_NOTIFY || kind == BN_ASK_AUTOSTART) continue;
        NSString *tag = [NSString stringWithFormat:@"t%d", kind];
        hand(ask((uint8_t)kind, tag));
        run(30);
        if (answers_to(tag) != 1) { silent++; printf("%d answers to a request of kind %d\n", answers_to(tag), kind); }
        NSMutableData *o = ask((uint8_t)kind, tag);
        for (int i = 0; i < 12; i++) u8(o, (uint8_t)(i * 37 + kind));
        for (NSUInteger n = 0; n < o.length; n++) bn_sys_ask([o subdataWithRange:NSMakeRange(0, n)].bytes, n);
        run(30);
    }
    CHECK(silent == 0);
    bn_show_window(YES);
#ifdef GNUSTEP
    for (NSNumber *kind in @[@(BN_ASK_BADGE), @(BN_ASK_TRAY), @(BN_ASK_SHORTCUT), @(BN_ASK_NOTIFY), @(BN_ASK_MEDIA), @(BN_ASK_HANDOFF), @(BN_ASK_KEEP_AWAKE), @(BN_ASK_PICTURES)]) {
        hand(ask(kind.unsignedCharValue, @"no")); run(30);
        CHECK(refused(@"no") == BN_NO_UNAVAILABLE);
    }
#endif
}

int main(void) {
    @autoreleasepool {
        const struct { const char *name; void (*run)(void); } all[] = {{"the window and the displays", window}, {"menus", menus}, {"the clipboard", clipboard}, {"message boxes", boxes}, {"what is wrong", dialogs},
            {"what opens the app", openings}, {"every request has an answer", every_request}};
        /* Nothing is really opened. */
        method_setImplementation(class_getInstanceMethod([NSWorkspace class], @selector(openURL:)), imp_implementationWithBlock(^BOOL(id me, NSURL *u) { (void)me, (void)u; return YES; }));
        const char *id_ = "com.example.Checks";
        if (bn_sys_start((const uint8_t *)id_, strlen(id_), (const uint8_t *)"Checks", 6, 1, NULL, 0) != 1 || !bn_open((const uint8_t *)"Checks", 6, 400, 300)) { printf("no screen\n"); return 1; }
        double place[3] = {0, 200, 150};
        bn_sys_opened(place, 3);
        const uint8_t nothing[] = {BN_WIRE_VERSION, 0, 0, 0, BN_OP_END};
        CHECK(bn_apply(nothing, sizeof nothing));
        run(500);
        CHECK(last(BN_TELL_DISPLAYS, @"") != nil);
        Told t = {0};
        CHECK(window_told(&t)); CHECK(near(t.x, 200)); CHECK(near(t.y, 150)); CHECK(near(t.w, 400)); CHECK(near(t.h, 300));
        for (size_t i = 0; i < sizeof all / sizeof *all; i++) {
            @autoreleasepool {
                int before = failures;
                double from = bn_now();
                all[i].run();
                printf("%s %s (%.0f ms)\n", failures == before ? "ok   " : "FAIL ", all[i].name, bn_now() - from);
                fflush(stdout);
            }
        }
        /* The place of a window that is closed is the one it was just given. */
        hand(placed(3, 60, 80, 333, 222));
        bn_close();
        double last_place[5];
        bn_sys_window(last_place, 5);
        CHECK(near(last_place[0], 333)); CHECK(near(last_place[1], 222)); CHECK(near(last_place[3], 60)); CHECK(near(last_place[4], 80));
        bn_sys_stop();
        /* The next start is the first again. */
        CHECK(bn_sys_start((const uint8_t *)id_, strlen(id_), (const uint8_t *)"Checks", 6, 1, NULL, 0) == 1);
        bn_sys_stop();
        printf("%d checks, %d failed\n", passed + failures, failures);
        return failures != 0;
    }
}
