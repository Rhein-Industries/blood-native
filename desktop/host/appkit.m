// Ported from nsh crates/nsh-platform-macos/src/{window,mount,edit_menu}.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
/* AppKit host: the window, the event queue and the tree of views. See native_host.h for the
 * interface and appkit_view.m for what a view is. Compile with -fobjc-arc.
 *
 * GNUSTEP is defined only by scripts/check-gnustep.sh, which runs these files on Linux against
 * GNUstep's version of AppKit, with appkit_gnustep.m for what that lacks. */
#import "appkit_host.h"
#include <math.h>
#include <stdatomic.h>
#include <time.h>

#if !__has_feature(objc_arc)
#error "compile the AppKit host with -fobjc-arc"
#endif

NSWindow *bn_window;
BNView *bn_stage;
BOOL bn_applying;
static NSMutableDictionary<NSNumber *, BNView *> *views;
static uint64_t births;
static BOOL shown;      /* the window is on screen */
static double fonts;    /* how often the system's fonts changed */

BNView *bn_find(uint64_t id) { return views[@(id)]; }

NSString *bn_string(BnStr s) { return [[NSString alloc] initWithBytes:s.p length:s.len encoding:NSUTF8StringEncoding] ?: @""; }

double bn_now(void) {
    static double started;
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    double now = (double)t.tv_sec * 1000 + (double)t.tv_nsec / 1e6;
    if (started == 0) started = now;
    return now - started;
}

double bn_scale(void) {
    double s = bn_window ? bn_window.backingScaleFactor : NSScreen.mainScreen.backingScaleFactor;
    return s > 0 ? s : 1;
}

BOOL bn_is_rtl(void) { return NSApp.userInterfaceLayoutDirection == NSUserInterfaceLayoutDirectionRightToLeft; }

BOOL bn_may_move(void) {
    return !NSWorkspace.sharedWorkspace.accessibilityDisplayShouldReduceMotion;
}

/* ---- the queue ---- */

@interface BNQueued : NSObject {
@public
    BnEvent ev; /* its text is in `text` */
    NSData *text;
    double time;
    uint64_t born; /* of the view that it is about, or 0 */
}
@end
@implementation BNQueued
@end

static NSMutableArray<BNQueued *> *events;
static NSMutableData *current; /* the event bn_next returned */
static BOOL waiting;
static atomic_int woken;

/* Only the last of these matters while the app has not looked yet. */
static BOOL replaces(const BnEvent *a, const BnEvent *b) {
    if (a->kind != b->kind || a->id != b->id) return NO;
    if (a->kind == BN_EV_POINTER) return a->code == b->code && (a->code & 0xff) != 0 && (a->code & 0xff) != 2 && (a->code & 0xff) != 3;
    return a->kind == BN_EV_SCROLL || a->kind == BN_EV_ENV || a->kind == BN_EV_FRAME || a->kind == BN_EV_TEXT || a->kind == BN_EV_NUMBER || a->kind == BN_EV_SELECT;
}

/* What only the user can bring about. AppKit reports some changes of the app the same way. */
static BOOL is_users(uint8_t kind) {
    return kind == BN_EV_TEXT || kind == BN_EV_SELECT || kind == BN_EV_NUMBER || kind == BN_EV_TOGGLE || kind == BN_EV_PRESS || kind == BN_EV_SUBMIT;
}

/* While the user sizes the window, has a menu open or drags in a field, AppKit runs a loop of its own
 * in a mode of its own, from inside of bn_next. The app gets its turns there. */
static BOOL in_own_loop(void) {
    NSString *mode = NSRunLoop.currentRunLoop.currentMode;
    return mode && ![mode isEqual:NSDefaultRunLoopMode];
}

@interface BNTurn : NSObject
@end
@implementation BNTurn
static BOOL asked;
+ (void)now { asked = NO; if (!bn_applying) bn_turn(); }
/* Waits for such a loop, if there is one, so that it never comes in the middle of something. */
+ (void)ask {
    if (asked) return;
    asked = YES;
    [self performSelector:@selector(now) withObject:nil afterDelay:0 inModes:@[NSEventTrackingRunLoopMode, NSModalPanelRunLoopMode]];
}
@end

/* AppKit only returns from waiting for an event with an event. */
static void interrupt(void) {
    if (!waiting) return;
    waiting = NO;
    [NSApp postEvent:[NSEvent otherEventWithType:NSEventTypeApplicationDefined location:NSMakePoint(0, 0) modifierFlags:0 timestamp:0 windowNumber:0 context:nil subtype:0 data1:0 data2:0] atStart:NO];
}

/* Half of a letter that takes two units, as broken input can hold, becomes a mark instead of taking the
 * whole text with it. */
static NSData *bytes_of(NSString *s) { return [s dataUsingEncoding:NSUTF8StringEncoding] ?: [s dataUsingEncoding:NSUTF8StringEncoding allowLossyConversion:YES]; }

void bn_push(BnEvent ev) {
    if (!bn_window || (bn_applying && is_users(ev.kind))) return;
    if (!events) events = [NSMutableArray array];
    BNView *v = ev.id ? bn_find(ev.id) : nil;
    uint64_t born = v ? v->born : 0;
    BNQueued *q = events.lastObject;
    if (!q || q->born != born || !replaces(&q->ev, &ev)) {
        q = [BNQueued new];
        [events addObject:q];
    }
    q->ev = ev;
    q->ev.text = nil;
    q->text = bytes_of(ev.text);
    q->time = bn_now();
    q->born = born;
    interrupt();
    if (!bn_turning()) [BNTurn ask];
}

void bn_say(BNView *v, BnEvent ev) {
    if (!v || v->silent || bn_find(v->nid) != v) return;
    ev.id = v->nid;
    bn_push(ev);
}

BOOL bn_is_waiting(BNView *v, uint8_t kind) {
    for (BNQueued *q in events) if (q->ev.kind == kind && q->born == v->born) return YES;
    return NO;
}

static void put(const void *p, size_t n) { [current appendBytes:p length:n]; }

/* Moves the next event to `current`. One from a view that is gone is passed over, also if another
 * view has its id by now. */
static BOOL take(void) {
    if (!current) current = [NSMutableData data];
    current.length = 0;
    while (events.count) {
        BNQueued *q = events.firstObject;
        [events removeObjectAtIndex:0];
        const BnEvent *e = &q->ev;
        BNView *v = q->born ? bn_find(e->id) : nil;
        if (q->born && (!v || v->born != q->born)) continue;
        uint32_t len = (uint32_t)q->text.length;
        put(&e->kind, 1); put(&e->id, 8); put(&q->time, 8);
        put(&e->a, 8); put(&e->b, 8); put(&e->c, 8); put(&e->d, 8);
        put(&e->mods, 4); put(&e->code, 4); put(&len, 4);
        if (len) put(q->text.bytes, len);
        return YES;
    }
    return NO;
}

static void handle(NSEvent *e) {
    /* What goes wrong with one event ends that event and not the app, as in AppKit's own loop. */
    @try {
        /* AppKit keeps the release of a key to itself while Command is held. */
        if (e.type == NSEventTypeKeyUp && e.modifierFlags & NSEventModifierFlagCommand) [bn_window sendEvent:e];
        else [NSApp sendEvent:e];
        [NSApp updateWindows];
    } @catch (NSException *x) { [NSApp reportException:x]; }
    bn_focus_changed();
}

/* Brings views up to date that changed while an event was handled. */
static void tidy(void) {
    bn_edits_settle();
    bn_view_flush();
    bn_settle();
    bn_view_flush();
}

size_t bn_next(double ms) {
    @autoreleasepool {
        /* AppKit's events belong to the loop that runs. */
        if (bn_turning()) {
            if (bn_window) tidy();
            return take() ? current.length : 0;
        }
        NSDate *until = ms < 0 ? NSDate.distantFuture : ms > 0 ? [NSDate dateWithTimeIntervalSinceNow:MIN(ms, 1e12) / 1000] : NSDate.distantPast;
        BOOL late = !bn_window;
        for (;;) {
            @autoreleasepool {
                if (bn_window) tidy();
                if (take()) return current.length;
                if (late || atomic_exchange(&woken, 0)) return 0;
                waiting = YES;
                NSEvent *e = [NSApp nextEventMatchingMask:NSEventMaskAny untilDate:until inMode:NSDefaultRunLoopMode dequeue:YES];
                waiting = NO;
                if (e) handle(e); else late = YES;
            }
        }
    }
}

void bn_read(uint8_t *out, size_t cap) {
    if (current) memcpy(out, current.bytes, MIN(cap, current.length));
}

@interface BNWaker : NSObject
@end
@implementation BNWaker
+ (void)wake {
    interrupt();
    if (in_own_loop()) [BNTurn now];
}
@end

void bn_wake(void) {
    @autoreleasepool {
        atomic_store(&woken, 1);
        [BNWaker performSelectorOnMainThread:@selector(wake) withObject:nil waitUntilDone:NO];
    }
}

/* ---- frames ---- */

static NSMutableOrderedSet<BNView *> *moving;
static BOOL frame_wanted;

/* Runs with the display while something moves, and stands still otherwise. */
@interface BNClock : NSObject {
@public
    id source; /* CADisplayLink or NSTimer */
}
@end
@implementation BNClock
- (void)start {
    if (source) return;
#ifndef GNUSTEP
    if (@available(macOS 14.0, *)) {
        CADisplayLink *link = [bn_stage displayLinkWithTarget:self selector:@selector(tick:)];
        [link addToRunLoop:NSRunLoop.mainRunLoop forMode:NSRunLoopCommonModes];
        source = link;
        return;
    }
#endif
    NSTimer *t = [NSTimer timerWithTimeInterval:1.0 / 60 target:self selector:@selector(tick:) userInfo:nil repeats:YES];
    [NSRunLoop.mainRunLoop addTimer:t forMode:NSRunLoopCommonModes];
    source = t;
}
- (void)stop {
    [source invalidate];
    source = nil;
}
- (void)tick:(id)sender {
    (void)sender;
    double now = bn_now();
    for (BNView *v in moving.array.copy) {
        BOOL eases = bn_view_step(v, now), glides = bn_glide_step(v, now);
        if (!eases && !glides) [moving removeObject:v];
    }
    bn_view_flush();
    if (frame_wanted) {
        frame_wanted = NO;
        bn_push((BnEvent){.kind = BN_EV_FRAME});
        if (in_own_loop()) [BNTurn now];
    } else if (!moving.count) {
        [self stop];
    }
}
@end

static BNClock *beat;

void bn_move(BNView *v) {
    if (!moving) moving = [NSMutableOrderedSet orderedSet];
    [moving addObject:v];
    [beat start];
}

void bn_want_frame(void) {
    if (!bn_stage) return;
    frame_wanted = YES;
    [beat start];
}

/* ---- surroundings ---- */

static BOOL prefers_dark(void) {
    NSAppearanceName n = [bn_stage.effectiveAppearance bestMatchFromAppearancesWithNames:@[NSAppearanceNameAqua, NSAppearanceNameDarkAqua]];
    return [n isEqual:NSAppearanceNameDarkAqua];
}

void bn_push_env(void) {
    static BnEvent last;
    if (!bn_stage) { last.kind = 0; return; }
    NSSize s = bn_stage.bounds.size;
    uint32_t flags = BN_ENV_APPLE | BN_ENV_CORE_KEYS;
    if (prefers_dark()) flags |= BN_ENV_DARK;
    if (!bn_may_move()) flags |= BN_ENV_LESS_MOTION;
    if (NSWorkspace.sharedWorkspace.accessibilityDisplayShouldIncreaseContrast) flags |= BN_ENV_CONTRAST;
    if (bn_is_rtl()) flags |= BN_ENV_RTL;
    if (bn_window.isKeyWindow) flags |= BN_ENV_ACTIVE;
    if (bn_window.styleMask & NSWindowStyleMaskFullScreen) flags |= BN_ENV_FULLSCREEN;
    else if (bn_window.isZoomed) flags |= BN_ENV_MAXIMIZED;
    BnEvent now = {.kind = BN_EV_ENV, .a = s.width, .b = s.height, .c = bn_scale(), .d = fonts, .mods = flags, .code = BN_OS_MACOS};
    if (now.kind == last.kind && now.a == last.a && now.b == last.b && now.c == last.c && now.d == last.d && now.mods == last.mods) return;
    last = now;
    bn_push(now);
}

/* The page follows the window at once, also while the user pulls at its edge. */
void bn_sized(void) {
    bn_look_again(nil);
    bn_push_env();
    if (bn_window.inLiveResize) [BNTurn now];
}

static void push_language(void) {
    NSString *language = NSLocale.preferredLanguages.firstObject;
    if (language) bn_push((BnEvent){.kind = BN_EV_LOCALE, .text = language});
}

/* The system's colors, or the size of a pixel, are not what they were. */
void bn_surroundings_changed(void) {
    for (BNView *v in views.allValues) bn_view_change(v, YES);
    bn_push_env();
}

@interface BNApp : NSObject <NSApplicationDelegate>
@end
@implementation BNApp
/* The app ends when it has closed its window, not in the middle of a call. */
- (NSApplicationTerminateReply)applicationShouldTerminate:(NSApplication *)a {
    (void)a;
    if (!bn_window) return NSTerminateNow;
    bn_push((BnEvent){.kind = BN_EV_CLOSE, .code = BN_CLOSE_QUIT});
    return NSTerminateCancel;
}
- (void)displayOptionsChanged:(NSNotification *)n { (void)n; bn_surroundings_changed(); }
- (void)languageChanged:(NSNotification *)n { (void)n; push_language(); }
/* AppKit's text views do not say so when they undo something. */
- (void)undone:(NSNotification *)n {
    (void)n;
    BNView *v = bn_owner(bn_window.firstResponder);
    if (v && v->edit) bn_edited(v);
}
- (void)fontsChanged:(NSNotification *)n {
    (void)n;
    fonts++;
    bn_forget_fonts();
    for (BNView *v in views.allValues) if (v->text) bn_view_set_content(v, v->content);
    bn_push_env();
}
#ifdef GNUSTEP
- (void)application:(NSApplication *)a openFiles:(NSArray *)files { (void)a, (void)files; /* the program's own arguments */ }
#else
- (BOOL)applicationSupportsSecureRestorableState:(NSApplication *)a { (void)a; return YES; }
#endif
@end

/* ---- window ---- */

#ifndef GNUSTEP
/* When the system runs short of memory, what can be made again goes. */
static void drop_when_short(void) {
    static dispatch_source_t shortage;
    shortage = dispatch_source_create(DISPATCH_SOURCE_TYPE_MEMORYPRESSURE, 0, DISPATCH_MEMORYPRESSURE_WARN | DISPATCH_MEMORYPRESSURE_CRITICAL, dispatch_get_main_queue());
    dispatch_source_set_event_handler(shortage, ^{ bn_forget_images(); bn_forget_fonts(); });
    dispatch_resume(shortage);
}
#endif

static NSMenu *submenu(NSMenu *bar, NSString *title) {
    NSMenuItem *item = [[NSMenuItem alloc] initWithTitle:title action:NULL keyEquivalent:@""];
    NSMenu *m = [[NSMenu alloc] initWithTitle:title];
    item.submenu = m;
    [bar addItem:item];
    return m;
}

/* An app needs a menu for Quit and for the editing keys in text fields. */
static void make_menu(NSString *title) {
    NSMenu *bar = [[NSMenu alloc] initWithTitle:@""];
    NSMenu *m = submenu(bar, title);
    [m addItemWithTitle:[@"Hide " stringByAppendingString:title] action:@selector(hide:) keyEquivalent:@"h"];
    NSMenuItem *others = (NSMenuItem *)[m addItemWithTitle:@"Hide Others" action:@selector(hideOtherApplications:) keyEquivalent:@"h"];
    others.keyEquivalentModifierMask = NSEventModifierFlagCommand | NSEventModifierFlagOption;
    [m addItemWithTitle:@"Show All" action:@selector(unhideAllApplications:) keyEquivalent:@""];
    [m addItem:[NSMenuItem separatorItem]];
    [m addItemWithTitle:[@"Quit " stringByAppendingString:title] action:@selector(terminate:) keyEquivalent:@"q"];
    m = submenu(bar, @"Edit");
    [m addItemWithTitle:@"Undo" action:NSSelectorFromString(@"undo:") keyEquivalent:@"z"];
    [m addItemWithTitle:@"Redo" action:NSSelectorFromString(@"redo:") keyEquivalent:@"Z"];
    [m addItem:[NSMenuItem separatorItem]];
    [m addItemWithTitle:@"Cut" action:@selector(cut:) keyEquivalent:@"x"];
    [m addItemWithTitle:@"Copy" action:@selector(copy:) keyEquivalent:@"c"];
    [m addItemWithTitle:@"Paste" action:@selector(paste:) keyEquivalent:@"v"];
    [m addItemWithTitle:@"Select All" action:@selector(selectAll:) keyEquivalent:@"a"];
    m = submenu(bar, @"Window");
    [m addItemWithTitle:@"Minimize" action:@selector(performMiniaturize:) keyEquivalent:@"m"];
    [m addItemWithTitle:@"Zoom" action:@selector(performZoom:) keyEquivalent:@""];
    NSApp.mainMenu = bar;
    NSApp.windowsMenu = m;
}

uint32_t bn_open(const uint8_t *title, size_t title_len, double width, double height) {
    @autoreleasepool {
        static BNApp *app;
        if (bn_window) return 0;
#ifdef GNUSTEP
        @try { [NSApplication sharedApplication]; } @catch (NSException *e) { return 0; }
        bn_gnustep_begin();
#else
        /* Without a window server, as when one is logged in from elsewhere, AppKit would end the process. */
        CFDictionaryRef session = CGSessionCopyCurrentDictionary();
        if (!session) return 0;
        CFRelease(session);
        [NSApplication sharedApplication];
#endif
        if (NSScreen.screens.count == 0) return 0;
        bn_now();
        NSString *name = bn_string((BnStr){(const char *)title, (uint32_t)title_len});
        if (!app) {
            app = [BNApp new];
            /* Arguments are the program's own, not files to open. */
            [NSUserDefaults.standardUserDefaults registerDefaults:@{@"NSTreatUnknownArgumentsAsOpen": @"NO"}];
            NSApp.delegate = app;
            [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
            for (NSString *name in @[NSUndoManagerDidUndoChangeNotification, NSUndoManagerDidRedoChangeNotification]) [NSNotificationCenter.defaultCenter addObserver:app selector:@selector(undone:) name:name object:nil];
            [NSWorkspace.sharedWorkspace.notificationCenter addObserver:app selector:@selector(displayOptionsChanged:) name:NSWorkspaceAccessibilityDisplayOptionsDidChangeNotification object:nil];
#ifndef GNUSTEP
            [NSNotificationCenter.defaultCenter addObserver:app selector:@selector(fontsChanged:) name:NSFontSetChangedNotification object:nil];
            drop_when_short();
#endif
            [NSNotificationCenter.defaultCenter addObserver:app selector:@selector(displayOptionsChanged:) name:NSSystemColorsDidChangeNotification object:nil];
            [NSNotificationCenter.defaultCenter addObserver:app selector:@selector(languageChanged:) name:NSCurrentLocaleDidChangeNotification object:nil];
            make_menu(name);
            [NSApp finishLaunching];
        }
        views = [NSMutableDictionary dictionary];
        shown = NO;
        beat = [BNClock new];
        NSRect r = NSMakeRect(0, 0, MAX(width, 1), MAX(height, 1));
        BNWindow *w = [[BNWindow alloc] initWithContentRect:r styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskMiniaturizable | NSWindowStyleMaskResizable backing:NSBackingStoreBuffered defer:NO];
        w.releasedWhenClosed = NO;
        w.title = name;
        w.delegate = w;
        w.acceptsMouseMovedEvents = YES;
#ifndef GNUSTEP
        w.tabbingMode = NSWindowTabbingModeDisallowed;
#endif
        BNStage *stage = [[BNStage alloc] initWithFrame:r];
        bn_window = w;
        /* Before the first size, with which the app lays out its first page. */
        push_language();
        bn_stage = stage;
        w.contentView = stage;
#ifdef GNUSTEP
        [stage registerForDraggedTypes:@[NSFilenamesPboardType, NSPasteboardTypeString]];
#else
        [stage registerForDraggedTypes:@[NSPasteboardTypeFileURL, NSPasteboardTypeString]];
#endif
        [w center];
        [w makeFirstResponder:nil];
        bn_push_env();
        return 1;
    }
}

static void remove_view(BNView *v);

void bn_close(void) {
    if (!bn_window) return;
    @autoreleasepool {
        for (BNView *v in bn_children(bn_stage)) remove_view(v);
        [beat stop];
        beat = nil;
        frame_wanted = NO;
        [moving removeAllObjects];
        NSWindow *w = bn_window;
        bn_window = nil;
        bn_stage = nil;
        views = nil;
        w.delegate = nil;
        [w orderOut:nil];
        [w close];
        bn_push_env(); /* forgets the last one */
        [events removeAllObjects];
        current.length = 0;
        /* Lets AppKit take the window off the screen. */
        NSEvent *e;
        while ((e = [NSApp nextEventMatchingMask:NSEventMaskAny untilDate:NSDate.distantPast inMode:NSDefaultRunLoopMode dequeue:YES])) [NSApp sendEvent:e];
    }
}

/* ---- changes ---- */

/* Deeper trees than this are refused: AppKit draws them by recursion. */
enum { MOST_DEEP = 1000 };

static NSView *nest_of(BNView *v) { return v->up ? bn_nest(v->up) : bn_stage; }

/* Whether the view with the id `after` lies in `nest`, or none is meant. */
static BOOL is_in(uint64_t after, NSView *nest) { return !after || bn_find(after).superview == nest; }

static void insert(BNView *v, uint64_t after) {
    BNView *s = after ? bn_find(after) : nil;
    [nest_of(v) addSubview:v positioned:s ? NSWindowAbove : NSWindowBelow relativeTo:s];
}

static NSComparisonResult by_place(NSView *a, NSView *b, void *places) {
    NSMapTable *t = (__bridge NSMapTable *)places;
    return [(NSNumber *)[t objectForKey:a] compare:[t objectForKey:b]];
}

/* A view that is taken out and put back loses the focus inside it, and what is being typed there:
 * such a view stays while the others are sorted around it. */
static void move_view(BNView *v, uint64_t after) {
    if (after == v->nid || !is_in(after, nest_of(v))) return;
    if (!bn_has_focus(v)) { insert(v, after); return; }
    NSMutableArray<NSView *> *order = [nest_of(v).subviews mutableCopy];
    [order removeObject:v];
    NSUInteger i = after ? [order indexOfObject:bn_find(after)] : NSNotFound;
    [order insertObject:v atIndex:i == NSNotFound ? 0 : i + 1];
    NSMapTable *places = [NSMapTable strongToStrongObjectsMapTable];
    for (NSUInteger k = 0; k < order.count; k++) [places setObject:@(k) forKey:order[k]];
    [nest_of(v) sortSubviewsUsingFunction:by_place context:(__bridge void *)places];
}

static void create(BnIn *in) {
    uint64_t id = bn_u64(in), parent = bn_u64(in), after = bn_u64(in);
    uint8_t kind = bn_u8(in);
    uint32_t layer = bn_u32(in);
    uint8_t role = bn_u8(in);
    BNView *p = parent ? bn_find(parent) : bn_stage;
    if (in->bad || !id || kind > BN_KIND_CONTROL || !p || p->depth >= MOST_DEEP || bn_find(id)) return;
    /* A field or a control is AppKit's and takes no others inside. */
    if ((p->kind != BN_KIND_VIEW && p->kind != BN_KIND_SCROLL) || !is_in(after, parent ? bn_nest(p) : bn_stage)) return;
    BNView *v = [[BNView alloc] initWithFrame:NSZeroRect];
    v->nid = id;
    v->born = ++births;
    v->depth = p->depth + 1;
    v->parent_id = parent;
    if (parent) v->up = p;
    v->kind = kind;
    v->layer_no = layer;
    v->access.role = role;
    if (kind == BN_KIND_SCROLL) bn_make_scroll(v);
    views[@(id)] = v;
    insert(v, after);
    bn_view_change(v, YES);
}

static void forget(BNView *v) {
    for (BNView *c in bn_children(v)) forget(c);
    bn_forget(v);
    v->focused = NO;
    v->silent = YES;
    v->up = nil;
    bn_view_forget(v);
    bn_hold_still(v);
    [moving removeObject:v];
    [views removeObjectForKey:@(v->nid)];
}

static void remove_view(BNView *v) {
    if (!v) return;
    bn_drop_focus(v);
    forget(v);
    [v removeFromSuperview];
}

static void enable_all(BNView *v, BOOL on) {
    on = on && !(v->wants & BN_DISABLED);
    if (v->inner) bn_enable_inner(v, on);
    for (BNView *c in bn_children(v)) enable_all(c, on);
}

static void say_loaded(BNView *v) { bn_say(v, (BnEvent){.kind = BN_EV_LOADED, .a = v->image != NULL}); }

static void set_wants(BNView *v, uint32_t wants) {
    uint32_t was = v->wants;
    v->wants = wants;
    /* The picture may be there already. */
    if (wants & ~was & BN_WANTS_LOAD && v->uri) say_loaded(v);
    if ((was ^ wants) & BN_DISABLED) enable_all(v, bn_enabled(v));
    bn_unwanted(v);
}

static void open_url(NSString *s) {
    /* A path is meant as the file there. */
    NSURL *u = s.isAbsolutePath ? [NSURL fileURLWithPath:s] : [NSURL URLWithString:s];
    if (u.scheme.length) [NSWorkspace.sharedWorkspace openURL:u];
}

static void set_box(BNView *v, BnIn *in) {
    BnRect r;
    BnSides s;
    r.x = bn_f32(in); r.y = bn_f32(in); r.w = bn_f32(in); r.h = bn_f32(in);
    s.top = bn_f32(in); s.right = bn_f32(in); s.bottom = bn_f32(in); s.left = bn_f32(in);
    if (v && !in->bad) bn_view_set_box(v, r, s);
}

/* The clipboard belongs to another process, and AppKit throws when that one does not answer. */
void bn_copy(NSString *s) {
    @try {
        NSPasteboard *b = NSPasteboard.generalPasteboard;
        [b declareTypes:@[NSPasteboardTypeString] owner:nil];
        [b setString:s forType:NSPasteboardTypeString];
    } @catch (NSException *e) { NSLog(@"Nothing was copied: %@", e.reason); }
}

/* The answer comes also if the clipboard holds no text. */
static void paste_into(BNView *v) {
    NSString *s = nil;
    @try { s = [NSPasteboard.generalPasteboard stringForType:NSPasteboardTypeString]; }
    @catch (NSException *e) { NSLog(@"Nothing was pasted: %@", e.reason); }
    bn_say(v, (BnEvent){.kind = BN_EV_PASTE, .text = (s ?: @"")});
}

static BOOL apply(BnIn *all) {
    if (!bn_window || bn_u32(all) != BN_WIRE_VERSION) return NO;
    BnIn part, *in = &part;
    while (!all->bad) {
        uint8_t op = bn_next_op(all, in);
        /* Commands act on the views as the changes before them left them. */
        if (op == BN_OP_END || op >= BN_OP_FOCUS) bn_view_flush();
        if (op == BN_OP_END) return !all->bad;
        /* Every operation up to the choice of a text names its node first, and so do two others. */
        BOOL about = (op != BN_OP_CREATE && op != BN_OP_BLUR && op <= BN_OP_SELECT) || op == BN_OP_PASTE || op == BN_OP_TYPE_AT;
        BNView *v = about ? bn_find(bn_u64(in)) : nil;
        switch (op) {
        case BN_OP_CREATE: create(in); break;
        case BN_OP_REMOVE: remove_view(v); break;
        case BN_OP_MOVE: { uint64_t after = bn_u64(in); if (v && !in->bad) move_view(v, after); break; }
        case BN_OP_FRAME: set_box(v, in); break;
        case BN_OP_LOOK: { BnLook l = bn_look(in); if (v && !in->bad) bn_view_set_look(v, l); else bn_look_free(&l); break; }
        case BN_OP_CONTENT: {
            uint32_t n = bn_u32(in);
            const uint8_t *p = n ? bn_take(in, n) : NULL;
            if (v && !in->bad) bn_view_set_content(v, [NSData dataWithBytes:p length:n]);
            break;
        }
        case BN_OP_WANTS: { uint32_t w = bn_u32(in); if (v && !in->bad) set_wants(v, w); break; }
        case BN_OP_ACCESS: { BnAccess a = bn_access(in); if (v && !in->bad) bn_view_set_access(v, a); break; }
        case BN_OP_EXTENT: {
            float w = bn_f32(in), h = bn_f32(in);
            if (v && v->holder && !in->bad) { v->extent_w = w; v->extent_h = h; bn_view_change(v, NO); }
            break;
        }
        case BN_OP_FOCUS: bn_apply_focus(v); break;
        case BN_OP_BLUR: [bn_window makeFirstResponder:nil]; break;
        case BN_OP_REVEAL: bn_reveal(v); break;
        case BN_OP_SCROLL_TO: { float x = bn_f32(in), y = bn_f32(in); BOOL smooth = bn_u8(in) != 0; if (!in->bad) bn_scroll_to(v, x, y, smooth); break; }
        case BN_OP_SELECT: { uint64_t a = bn_u64(in), b = bn_u64(in); if (!in->bad) bn_select(v, a, b); break; }
        case BN_OP_TITLE: { BnStr t = bn_str(in); if (!in->bad) bn_window.title = bn_string(t); break; }
        case BN_OP_COPY: { BnStr t = bn_str(in); if (!in->bad) bn_copy(bn_string(t)); break; }
        case BN_OP_OPEN_URL: { BnStr t = bn_str(in); if (!in->bad) open_url(bn_string(t)); break; }
        case BN_OP_RESIZE: { float w = bn_f32(in), h = bn_f32(in); if (!in->bad && w >= 1 && h >= 1) [bn_window setContentSize:NSMakeSize(MIN(w, 30000), MIN(h, 30000))]; break; }
        case BN_OP_MINIMIZE: [bn_window miniaturize:nil]; break;
        case BN_OP_MAXIMIZE: [bn_window zoom:nil]; break; /* also back */
        case BN_OP_FULLSCREEN: {
            BOOL on = bn_u8(in) != 0;
            if (in->bad) break;
#ifndef GNUSTEP
            if (on != ((bn_window.styleMask & NSWindowStyleMaskFullScreen) != 0)) [bn_window toggleFullScreen:nil];
#else
            (void)on;
#endif
            break;
        }
        case BN_OP_PASTE: if (v && !in->bad) paste_into(v); break;
        case BN_OP_TYPE_AT: {
            NSRect r;
            r.origin.x = bn_f32(in); r.origin.y = bn_f32(in); r.size.width = bn_f32(in); r.size.height = bn_f32(in);
            if (v && !in->bad) bn_type_at(v, r);
            break;
        }
        default: break; /* from a later version of the core */
        }
        all->bad |= part.bad;
    }
    bn_view_flush();
    return NO;
}

uint32_t bn_apply(const uint8_t *bytes, size_t len) {
    @autoreleasepool {
        __block BnIn in = {bytes, bytes + len, 0};
        __block BOOL whole = NO;
        uint64_t since = births;
        bn_applying = YES;
        bn_quietly(^{ whole = apply(&in); });
        /* The window comes with its first content. */
        if (whole && !shown) {
            shown = YES;
            NSResponder *focus = bn_window.firstResponder;
            [NSApp activateIgnoringOtherApps:YES];
            [bn_window makeKeyAndOrderFront:nil];
            /* AppKit gives the focus to the first field by itself. */
            if (bn_window.firstResponder != focus && bn_owner(bn_window.firstResponder) != bn_owner(focus)) [bn_window makeFirstResponder:focus == bn_window ? nil : focus];
        }
        bn_applying = NO;
        bn_focus_changed();
        bn_read_out(since);
        bn_hover_again();
        return whole;
    }
}

/* ---- tests ---- */

uint32_t bn_probe(uint32_t what, uint64_t id, double a, double b, const uint8_t *text, size_t len) {
    @autoreleasepool {
        BNView *v = bn_find(id);
        NSString *t = len ? bn_string((BnStr){(const char *)text, (uint32_t)len}) : @"";
        if (!bn_window) return 0;
        if (what == BN_EV_KEY) { bn_type_key(t, (uint32_t)a); return 1; }
        if (!v || !bn_enabled(v) || !bn_reached(v)) return 0;
        BOOL done = YES;
        if (what == BN_EV_PRESS) done = v->kind == BN_KIND_CONTROL ? bn_press_control(v) : bn_press(v);
        else if (what == BN_EV_LINK) done = bn_press_link(v, t);
        else if (what == BN_EV_TEXT && v->edit) done = bn_type(v, t);
        else if (what == BN_PROBE_COMPOSE && v->edit) bn_compose(v, t);
        else if ((what == BN_EV_KEY_TEXT || what == BN_EV_COMPOSE || what == BN_EV_PASTE) && v->wants & BN_WANTS_TEXT) bn_say(v, (BnEvent){.kind = (uint8_t)what, .a = a, .b = b, .text = t});
        else if (what == BN_EV_DROP_TEXT && v->wants & BN_WANTS_DROP) bn_say(v, (BnEvent){.kind = BN_EV_DROP_TEXT, .a = a, .b = b, .text = t});
        else if (what == BN_EV_NUMBER && [v->inner isKindOfClass:[NSSlider class]]) bn_set_number(v, a);
        else if (what == BN_EV_FOCUS) done = bn_focus(v);
        else if (what == BN_EV_SCROLL && v->holder) bn_scroll_to(v, a, b, NO);
        else if (what == BN_EV_HOVER) bn_set_hovered(v, a != 0);
        else done = NO;
        return done;
    }
}

/* Where AppKit has the view. Only where a transform bends it, AppKit does not know. */
static NSRect place_on_stage(BNView *v) { return bn_is_bent(v) ? bn_on_stage(v) : [v convertRect:v.bounds toView:bn_stage]; }

/* One line for each view: depth, id, kind, its place in the window as AppKit has it, and its text. */
static void dump(BNView *v, int depth, NSMutableString *out) {
    NSRect r = place_on_stage(v);
    [out appendFormat:@"%d %llu %u %g %g %g %g", depth, (unsigned long long)v->nid, v->kind, r.origin.x, r.origin.y, r.size.width, r.size.height];
    if (v->text) [out appendFormat:@" %@", v->text.shown];
    if (v->edit) {
        NSString *s = bn_field_text(v);
        NSUInteger at = MIN(NSMaxRange(bn_field_caret(v)), s.length);
        NSUInteger letters = [[s substringToIndex:at] lengthOfBytesUsingEncoding:NSUTF32LittleEndianStringEncoding] / 4;
        [out appendFormat:@" %@|%lu", s, (unsigned long)letters];
    }
    if (v->kind == BN_KIND_CONTROL && v->inner) {
        if (v->control == BN_BUTTON) [out appendFormat:@" %@", ((NSButton *)v->inner).title];
        if (v->control == BN_CHECKBOX) [out appendFormat:@" %@|%d", ((NSButton *)v->inner).title, ((NSButton *)v->inner).state != 0];
        if (v->control == BN_SWITCH) [out appendFormat:@" %d", ((NSSwitch *)v->inner).state != 0];
        if (v->control == BN_SLIDER) [out appendFormat:@" %.2f", ((NSSlider *)v->inner).doubleValue];
    }
    if (v->holder) [out appendFormat:@" scrolled %g of %g, page %g", bn_scrolled(v).y, v->holder.frame.size.height, ((NSScrollView *)v->inner).contentView.bounds.size.height];
    if (v->focused) [out appendString:@" [focus]"];
    [out appendString:@"\n"];
    for (BNView *c in bn_children(v)) dump(c, depth + 1, out);
}

size_t bn_probe_dump(uint8_t *out, size_t cap) {
    @autoreleasepool {
        NSMutableString *s = [NSMutableString string];
        if (bn_stage) for (BNView *v in bn_children(bn_stage)) dump(v, 0, s);
        NSData *d = [s dataUsingEncoding:NSUTF8StringEncoding];
        if (d.length) memcpy(out, d.bytes, MIN((size_t)d.length, cap));
        return d.length;
    }
}
