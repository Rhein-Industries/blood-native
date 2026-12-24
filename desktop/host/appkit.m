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

/* In later versions of bn_wire.h; the core ignores what it does not know. */
enum { ENV_APPLE = 64, OS_MACOS = 1, EV_LOCALE = 24 };

NSWindow *bn_window;
BNView *bn_stage;
static NSMutableDictionary<NSNumber *, BNView *> *views;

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

BOOL bn_may_move(void) {
#ifdef GNUSTEP
    return YES;
#else
    return !NSWorkspace.sharedWorkspace.accessibilityDisplayShouldReduceMotion;
#endif
}

/* ---- the queue ---- */

@interface BNQueued : NSObject {
@public
    BnEvent ev; /* its text is in `text` */
    NSData *text;
    double time;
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
    return a->kind == BN_EV_SCROLL || a->kind == BN_EV_ENV || a->kind == BN_EV_FRAME || a->kind == BN_EV_TEXT || a->kind == BN_EV_NUMBER;
}

/* AppKit only returns from waiting for an event with an event. */
static void interrupt(void) {
    if (!waiting) return;
    waiting = NO;
    [NSApp postEvent:[NSEvent otherEventWithType:NSEventTypeApplicationDefined location:NSMakePoint(0, 0) modifierFlags:0 timestamp:0 windowNumber:0 context:nil subtype:0 data1:0 data2:0] atStart:NO];
}

void bn_push(BnEvent ev) {
    if (!events) events = [NSMutableArray array];
    BNQueued *q = events.lastObject;
    if (!q || !replaces(&q->ev, &ev)) {
        q = [BNQueued new];
        [events addObject:q];
    }
    q->ev = ev;
    q->ev.text = NULL;
    q->text = ev.text ? [NSData dataWithBytes:ev.text length:strlen(ev.text)] : nil;
    q->time = bn_now();
    interrupt();
}

static void put(const void *p, size_t n) { [current appendBytes:p length:n]; }

static BOOL take(void) {
    if (!current) current = [NSMutableData data];
    current.length = 0;
    BNQueued *q = events.firstObject;
    if (!q) return NO;
    const BnEvent *e = &q->ev;
    uint32_t len = (uint32_t)q->text.length;
    put(&e->kind, 1); put(&e->id, 8); put(&q->time, 8);
    put(&e->a, 8); put(&e->b, 8); put(&e->c, 8); put(&e->d, 8);
    put(&e->mods, 4); put(&e->code, 4); put(&len, 4);
    if (len) put(q->text.bytes, len);
    [events removeObjectAtIndex:0];
    return YES;
}

static void handle(NSEvent *e) {
    /* AppKit keeps the release of a key to itself while Command is held. */
    if (e.type == NSEventTypeKeyUp && e.modifierFlags & NSEventModifierFlagCommand) [bn_window sendEvent:e];
    else [NSApp sendEvent:e];
    [NSApp updateWindows];
    bn_focus_changed();
}

/* Brings views up to date that changed while an event was handled. */
static void tidy(void) {
    bn_view_flush();
    bn_settle();
    bn_view_flush();
}

size_t bn_next(double ms) {
    @autoreleasepool {
        NSDate *until = ms < 0 ? NSDate.distantFuture : ms == 0 ? NSDate.distantPast : [NSDate dateWithTimeIntervalSinceNow:ms / 1000];
        for (;;) {
            @autoreleasepool {
                tidy();
                if (events.count || atomic_exchange(&woken, 0)) break;
                waiting = YES;
                NSEvent *e = [NSApp nextEventMatchingMask:NSEventMaskAny untilDate:until inMode:NSDefaultRunLoopMode dequeue:YES];
                waiting = NO;
                if (!e) break;
                handle(e);
            }
        }
        return take() ? current.length : 0;
    }
}

void bn_read(uint8_t *out, size_t cap) {
    if (current) memcpy(out, current.bytes, MIN(cap, current.length));
}

@interface BNWaker : NSObject
@end
@implementation BNWaker
+ (void)wake { interrupt(); }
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
#ifdef GNUSTEP
    return NO;
#else
    NSAppearanceName n = [bn_stage.effectiveAppearance bestMatchFromAppearancesWithNames:@[NSAppearanceNameAqua, NSAppearanceNameDarkAqua]];
    return [n isEqual:NSAppearanceNameDarkAqua];
#endif
}

void bn_push_env(void) {
    static BnEvent last;
    if (!bn_stage) { last.kind = 0; return; }
    NSSize s = bn_stage.bounds.size;
    uint32_t flags = ENV_APPLE;
    if (prefers_dark()) flags |= 1;
    if (!bn_may_move()) flags |= 2;
#ifndef GNUSTEP
    if (NSWorkspace.sharedWorkspace.accessibilityDisplayShouldIncreaseContrast) flags |= 4;
#endif
    if (NSApp.userInterfaceLayoutDirection == NSUserInterfaceLayoutDirectionRightToLeft) flags |= 8;
    if (bn_window.isKeyWindow) flags |= 16;
    BnEvent now = {.kind = BN_EV_ENV, .a = s.width, .b = s.height, .c = bn_scale(), .mods = flags, .code = OS_MACOS};
    if (now.kind == last.kind && now.a == last.a && now.b == last.b && now.c == last.c && now.mods == last.mods) return;
    last = now;
    bn_push(now);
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
    bn_push((BnEvent){.kind = BN_EV_CLOSE});
    return NSTerminateCancel;
}
- (void)displayOptionsChanged:(NSNotification *)n { (void)n; bn_surroundings_changed(); }
#ifdef GNUSTEP
- (void)application:(NSApplication *)a openFiles:(NSArray *)files { (void)a, (void)files; /* the program's own arguments */ }
#else
/* Links and documents that the user opens with this app. */
- (void)application:(NSApplication *)a openURLs:(NSArray<NSURL *> *)urls {
    (void)a;
    for (NSURL *u in urls) bn_push((BnEvent){.kind = BN_EV_OPEN_URL, .text = u.absoluteString.UTF8String});
}
- (BOOL)applicationSupportsSecureRestorableState:(NSApplication *)a { (void)a; return YES; }
#endif
@end

/* ---- window ---- */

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
        [NSApplication sharedApplication];
        if (NSScreen.screens.count == 0) return 0;
        bn_now();
        NSString *name = bn_string((BnStr){(const char *)title, (uint32_t)title_len});
        if (!app) {
            app = [BNApp new];
            /* Arguments are the program's own, not files to open. */
            [NSUserDefaults.standardUserDefaults registerDefaults:@{@"NSTreatUnknownArgumentsAsOpen": @"NO"}];
            NSApp.delegate = app;
            [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
#ifndef GNUSTEP
            [NSWorkspace.sharedWorkspace.notificationCenter addObserver:app selector:@selector(displayOptionsChanged:) name:NSWorkspaceAccessibilityDisplayOptionsDidChangeNotification object:nil];
#endif
            make_menu(name);
            [NSApp finishLaunching];
        }
        NSString *language = NSLocale.preferredLanguages.firstObject;
        if (language) bn_push((BnEvent){.kind = EV_LOCALE, .text = language.UTF8String});
        views = [NSMutableDictionary dictionary];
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
        bn_stage = stage;
        w.contentView = stage;
#ifdef GNUSTEP
        [stage registerForDraggedTypes:@[NSFilenamesPboardType, NSPasteboardTypeString]];
#else
        [stage registerForDraggedTypes:@[NSPasteboardTypeFileURL, NSPasteboardTypeString]];
#endif
        [w center];
        [w makeFirstResponder:nil];
        [NSApp activateIgnoringOtherApps:YES];
        [w makeKeyAndOrderFront:nil];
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
        [events removeAllObjects];
    }
}

/* ---- changes ---- */

static NSView *nest_of(BNView *v) { return v->parent_id ? bn_nest(bn_find(v->parent_id)) : bn_stage; }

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
    BNView *f = bn_owner(bn_window.firstResponder);
    while (f && f != v) f = bn_parent(f);
    if (!f) { insert(v, after); return; }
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
    if (in->bad || (parent && !bn_find(parent)) || bn_find(id)) return;
    BNView *v = [[BNView alloc] initWithFrame:NSZeroRect];
    v->nid = id;
    v->parent_id = parent;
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
    [moving removeObject:v];
    [views removeObjectForKey:@(v->nid)];
}

static void remove_view(BNView *v) {
    if (!v) return;
    BNView *f = bn_owner(bn_window.firstResponder);
    for (BNView *at = f; at; at = bn_parent(at)) {
        if (at != v) continue;
        f->silent = YES;
        [bn_window makeFirstResponder:nil];
        break;
    }
    forget(v);
    [v removeFromSuperview];
}

static void enable_all(BNView *v, BOOL on) {
    on = on && !(v->wants & BN_DISABLED);
    if (v->inner) bn_enable_inner(v, on);
    for (BNView *c in bn_children(v)) enable_all(c, on);
}

static void set_wants(BNView *v, uint32_t wants) {
    uint32_t was = v->wants;
    v->wants = wants;
    if (!((was ^ wants) & BN_DISABLED)) return;
    enable_all(v, bn_enabled(v));
    BNView *f = bn_owner(bn_window.firstResponder);
    if (f && !bn_enabled(f)) [bn_window makeFirstResponder:nil];
}

static void copy_text(NSString *s) {
    NSPasteboard *b = NSPasteboard.generalPasteboard;
    [b declareTypes:@[NSPasteboardTypeString] owner:nil];
    [b setString:s forType:NSPasteboardTypeString];
}

static BOOL apply(BnIn *in) {
    if (!bn_window || bn_u32(in) != BN_WIRE_VERSION) return NO;
    while (!in->bad) {
        uint8_t op = bn_u8(in);
        /* Commands act on the views as the changes before them left them. */
        if (op == BN_OP_END || op >= BN_OP_FOCUS) bn_view_flush();
        if (op == BN_OP_END) return !in->bad;
        switch (op) {
        case BN_OP_CREATE: create(in); break;
        case BN_OP_REMOVE: remove_view(bn_find(bn_u64(in))); break;
        case BN_OP_MOVE: { BNView *v = bn_find(bn_u64(in)); uint64_t after = bn_u64(in); if (v) move_view(v, after); break; }
        case BN_OP_FRAME: {
            BNView *v = bn_find(bn_u64(in));
            BnRect r; BnSides s;
            r.x = bn_f32(in); r.y = bn_f32(in); r.w = bn_f32(in); r.h = bn_f32(in);
            s.top = bn_f32(in); s.right = bn_f32(in); s.bottom = bn_f32(in); s.left = bn_f32(in);
            if (v) bn_view_set_box(v, r, s);
            break;
        }
        case BN_OP_LOOK: { BNView *v = bn_find(bn_u64(in)); BnLook l = bn_look(in); if (v) bn_view_set_look(v, l); else bn_look_free(&l); break; }
        case BN_OP_CONTENT: {
            BNView *v = bn_find(bn_u64(in));
            uint32_t n = bn_u32(in);
            const uint8_t *p = n ? bn_take(in, n) : NULL;
            if (v && !in->bad) bn_view_set_content(v, [NSData dataWithBytes:p length:n]);
            break;
        }
        case BN_OP_WANTS: { BNView *v = bn_find(bn_u64(in)); uint32_t w = bn_u32(in); if (v) set_wants(v, w); break; }
        case BN_OP_ACCESS: { BNView *v = bn_find(bn_u64(in)); BnAccess a = bn_access(in); if (v) bn_view_set_access(v, a); break; }
        case BN_OP_EXTENT: {
            BNView *v = bn_find(bn_u64(in));
            float w = bn_f32(in), h = bn_f32(in);
            if (v && v->holder) { v->extent_w = w; v->extent_h = h; bn_view_change(v, NO); }
            break;
        }
        case BN_OP_FOCUS: bn_focus(bn_find(bn_u64(in))); break;
        case BN_OP_BLUR: [bn_window makeFirstResponder:nil]; break;
        case BN_OP_REVEAL: bn_reveal(bn_find(bn_u64(in))); break;
        case BN_OP_SCROLL_TO: { BNView *v = bn_find(bn_u64(in)); float x = bn_f32(in), y = bn_f32(in); bn_scroll_to(v, x, y, bn_u8(in)); break; }
        case BN_OP_SELECT: { BNView *v = bn_find(bn_u64(in)); uint64_t a = bn_u64(in), b = bn_u64(in); bn_select(v, a, b); break; }
        case BN_OP_TITLE: bn_window.title = bn_string(bn_str(in)); break;
        case BN_OP_COPY: copy_text(bn_string(bn_str(in))); break;
        case BN_OP_OPEN_URL: { NSURL *u = [NSURL URLWithString:bn_string(bn_str(in))]; if (u) [NSWorkspace.sharedWorkspace openURL:u]; break; }
        case BN_OP_RESIZE: { float w = bn_f32(in), h = bn_f32(in); if (w > 0 && h > 0) [bn_window setContentSize:NSMakeSize(w, h)]; break; }
        case BN_OP_MINIMIZE: [bn_window miniaturize:nil]; break;
        case BN_OP_MAXIMIZE: if (!bn_window.isZoomed) [bn_window zoom:nil]; break;
        case BN_OP_FULLSCREEN: {
            BOOL on = bn_u8(in) != 0;
#ifndef GNUSTEP
            if (on != ((bn_window.styleMask & NSWindowStyleMaskFullScreen) != 0)) [bn_window toggleFullScreen:nil];
#else
            (void)on;
#endif
            break;
        }
        default: in->bad = 1;
        }
    }
    bn_view_flush();
    return NO;
}

uint32_t bn_apply(const uint8_t *bytes, size_t len) {
    @autoreleasepool {
        __block BnIn in = {bytes, bytes + len, 0};
        __block BOOL whole = NO;
        bn_quietly(^{ whole = apply(&in); });
        bn_read_out();
        bn_hover_again();
        return whole;
    }
}

/* ---- tests ---- */

uint32_t bn_probe(uint32_t what, uint64_t id, double a, double b, const uint8_t *text, size_t len) {
    @autoreleasepool {
        BNView *v = bn_find(id);
        NSString *t = len ? bn_string((BnStr){(const char *)text, (uint32_t)len}) : @"";
        if (what == BN_EV_KEY) { bn_send_key(t, (uint32_t)a, YES, NO); return 1; }
        if (!v || !bn_enabled(v)) return 0;
        BOOL done = YES;
        if (what == BN_EV_PRESS && v->kind == BN_KIND_CONTROL) bn_press_control(v);
        else if (what == BN_EV_PRESS && v->wants & BN_WANTS_PRESS) bn_push((BnEvent){.kind = BN_EV_PRESS, .id = id, .a = 1});
        else if (what == BN_EV_TEXT && v->edit) done = bn_type(v, t);
        else if (what == BN_EV_NUMBER && [v->inner isKindOfClass:[NSSlider class]]) bn_set_number(v, a);
        else if (what == BN_EV_FOCUS) done = bn_focus(v);
        else if (what == BN_EV_SCROLL && v->holder) bn_scroll_to(v, a, b, NO);
        else if (what == BN_EV_HOVER) bn_set_hovered(v, a != 0);
        else done = NO;
        return done;
    }
}

/* Where AppKit has the view. Only where a transform bends it, AppKit does not know. */
static NSRect place_on_stage(BNView *v) {
    for (BNView *at = v; at; at = bn_parent(at)) if (at->bent) return bn_on_stage(v);
    return [v convertRect:v.bounds toView:bn_stage];
}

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
