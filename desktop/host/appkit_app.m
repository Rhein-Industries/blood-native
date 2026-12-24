// Ported from nsh crates/nsh-platform-macos/src/{app,chrome,system,window_state}.rs and crates/nsh-platform-apple/src/{locale,network}.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
/* The app as the system knows it: how it starts, is asked to end and comes back from the Dock, its
 * standard menus, the mode of its window, what the user has set in the system, and the commands that
 * are about none of the views.
 *
 * The package `system` adds to it. It is `bn_companion`, and what AppKit asks an app's delegate and is
 * not answered here goes to it: links and files to open, the menu of the Dock icon, Handoff. */
#import "appkit_host.h"
#import "appkit_words.h"
#include <math.h>
#ifndef GNUSTEP
#include <signal.h>
#import <Network/Network.h>
#endif

id<NSApplicationDelegate> bn_companion;
double bn_logout_seconds = 110;
static NSString *app_name;
@interface BNApp : NSObject <NSApplicationDelegate>
@end
@interface BNApp (Later)
- (void)goOn:(void (^)(void))next;
- (void)outOfTime;
@end
static BNApp *app;
static BOOL leaving; /* the system waits for bn_leave to say whether the app may end */

/* ---- what the app is told of its surroundings ---- */

static NSMutableDictionary<NSString *, NSString *> *told;

/* Sends what is not what the app was told last. */
static void tell_facts(NSDictionary<NSString *, NSString *> *facts) {
    if (!bn_window) return;
    NSMutableArray *parts = [NSMutableArray array];
    for (NSString *name in [facts.allKeys sortedArrayUsingSelector:@selector(compare:)]) {
        if ([told[name] isEqual:facts[name]]) continue;
        told[name] = facts[name];
        [parts addObject:name];
        [parts addObject:facts[name]];
    }
    if (parts.count) bn_push((BnEvent){.kind = BN_EV_FACTS, .text = [parts componentsJoinedByString:@"\x1f"]});
}

static NSString *accent(void) {
#ifdef GNUSTEP
    return @"";
#else
    __block NSColor *c = nil;
    /* The color has a shade for light and one for dark. */
    [bn_stage.effectiveAppearance performAsCurrentDrawingAppearance:^{ c = [NSColor.controlAccentColor colorUsingColorSpace:NSColorSpace.sRGBColorSpace]; }];
    if (!c) return @"";
    return [NSString stringWithFormat:@"%02x%02x%02xff", (int)lround(c.redComponent * 255), (int)lround(c.greenComponent * 255), (int)lround(c.blueComponent * 255)];
#endif
}

/* Nothing of the app can be seen: it is hidden, its window is put away, or others cover it. */
static BOOL is_out_of_sight(void) {
    if (NSApp.isHidden) return YES;
    if (!bn_is_shown()) return bn_starts_hidden() != 0;
#ifdef GNUSTEP
    return !bn_window.isVisible || bn_window.isMiniaturized;
#else
    return !(NSApp.occlusionState & NSApplicationOcclusionStateVisible);
#endif
}

static void tell_life(void) {
    static BOOL was_away;
    BOOL away = is_out_of_sight();
    /* Once for each time out of sight what was decoded from pictures goes. It is made again when it is drawn. */
    if (away && !was_away) bn_forget_images();
    was_away = away;
    tell_facts(@{@"background": away ? @"1" : @"0"});
}

static NSInteger minutes_ahead(void) { return NSTimeZone.localTimeZone.secondsFromGMT / 60; }

/* The core counts on from here by itself. */
static void tell_clock(void) {
    [told removeObjectForKey:@"clock"];
    tell_facts(@{@"clock": [NSString stringWithFormat:@"%.0f %ld", NSDate.date.timeIntervalSince1970 * 1000, (long)minutes_ahead()]});
}

/* The hour may have changed for summer, of which nobody says a word. */
static void check_clock(void) {
    NSArray *was = [told[@"clock"] componentsSeparatedByString:@" "];
    if (was.count == 2 && [was[1] integerValue] != minutes_ahead()) tell_clock();
}

/* What the user has set for language and country. Region and language are chosen apart, so the region's
 * customs are told also where nothing was changed. */
static void tell_customs(void) {
    static NSString *const days[] = {@"sun", @"mon", @"tue", @"wed", @"thu", @"fri", @"sat"};
    NSLocale *locale = NSLocale.currentLocale;
    NSUserDefaults *set = NSUserDefaults.standardUserDefaults;
    NSUInteger first = NSCalendar.currentCalendar.firstWeekday;
    NSString *measures = [locale objectForKey:NSLocaleMeasurementSystem], *degrees = [set stringForKey:@"AppleTemperatureUnit"];
    NSString *date = [set dictionaryForKey:@"AppleICUDateFormatStrings"][@"1"];
    if (![date isKindOfClass:[NSString class]] || !date.length) {
        NSDateFormatter *f = [NSDateFormatter new];
        f.locale = locale;
        f.dateStyle = NSDateFormatterShortStyle;
        f.timeStyle = NSDateFormatterNoStyle;
        date = f.dateFormat;
    }
    tell_facts(@{
        @"languages": [NSLocale.preferredLanguages componentsJoinedByString:@","] ?: @"",
        @"time_zone": NSTimeZone.systemTimeZone.name ?: @"",
        @"hours": [set boolForKey:@"AppleICUForce24HourTime"] ? @"24" : [set boolForKey:@"AppleICUForce12HourTime"] ? @"12" : @"",
        @"first_weekday": first >= 1 && first <= 7 ? days[first - 1] : @"",
        @"units": [measures isEqual:@"Metric"] ? @"metric" : [measures isEqual:@"U.S."] ? @"us" : [measures isEqual:@"U.K."] ? @"uk" : @"",
        @"temperature": [degrees isEqual:@"Celsius"] ? @"celsius" : [degrees isEqual:@"Fahrenheit"] ? @"fahrenheit" : @"",
        @"short_date": date ?: @"",
    });
}

/* The first of the languages, for hosts and apps that know of no more. */
static void tell_language(void) {
    NSString *language = NSLocale.preferredLanguages.firstObject;
    if (language) bn_push((BnEvent){.kind = BN_EV_LOCALE, .text = language});
}

#ifndef GNUSTEP
static NSString *network = nil;

static void watch_network(void) {
    static nw_path_monitor_t monitor;
    if (monitor) return;
    monitor = nw_path_monitor_create();
    nw_path_monitor_set_queue(monitor, dispatch_get_main_queue());
    nw_path_monitor_set_update_handler(monitor, ^(nw_path_t path) {
        nw_path_status_t status = nw_path_get_status(path);
        /* One that has to be brought up first, such as a VPN on demand, counts as a connection. */
        NSString *kind = status == nw_path_status_invalid ? @"" : status == nw_path_status_unsatisfied ? @"none"
            : nw_path_uses_interface_type(path, nw_interface_type_wifi) ? @"wifi"
            : nw_path_uses_interface_type(path, nw_interface_type_cellular) ? @"cellular"
            : nw_path_uses_interface_type(path, nw_interface_type_wired) ? @"wired" : @"other";
        BOOL sparse = NO;
        if (@available(macOS 10.15, *)) sparse = nw_path_is_constrained(path);
        network = [NSString stringWithFormat:@"%@%@%@", kind, nw_path_is_expensive(path) ? @" expensive" : @"", sparse ? @" constrained" : @""];
        tell_facts(@{@"network": network});
    });
    nw_path_monitor_start(monitor);
}
#endif

void bn_tell_surroundings(void) {
    told = [NSMutableDictionary dictionary];
    tell_language();
    tell_customs();
    tell_clock();
#ifdef GNUSTEP
    tell_facts(@{@"can": @"hide stick", @"device": @"desktop"});
#else
    NSOperatingSystemVersion v = NSProcessInfo.processInfo.operatingSystemVersion;
    tell_facts(@{
        @"can": @"hide haptics announce tray stick",
        @"device": @"desktop",
        @"version": [NSString stringWithFormat:@"%ld.%ld.%ld", (long)v.majorVersion, (long)v.minorVersion, (long)v.patchVersion],
        @"screen_reader": NSWorkspace.sharedWorkspace.isVoiceOverEnabled ? @"1" : @"0",
    });
    if (network) tell_facts(@{@"network": network}); else watch_network();
#endif
    bn_tell_look();
    tell_life();
}

void bn_tell_look(void) { if (told) tell_facts(@{@"accent": accent()}); }

/* ---- the window's mode ---- */

/* AppKit takes a second to fill the screen or to leave it, and does nothing about the mode meanwhile. The
 * last that was wanted then is done after it. */
static BOOL turning;
static void (^afterwards)(void);
static BOOL fills_when_shown;
/* The window is to go away once it is still. Kept apart from `afterwards`, so that a mode wanted meanwhile
 * does not take its place. */
static BOOL hides;

static void when_still(void (^what)(void)) { if (turning) afterwards = what; else what(); }

BOOL bn_is_turning(void) { return turning; }

static BOOL is_full(void) { return (bn_window.styleMask & NSWindowStyleMaskFullScreen) != 0; }

static void turn_full(void) {
#ifndef GNUSTEP
    [bn_window toggleFullScreen:nil];
#endif
}

static void go_away(void) {
    if (!is_full()) { [bn_window orderOut:nil]; tell_life(); return; }
    /* A window that goes away while it fills the screen leaves a black one behind. */
    hides = fills_when_shown = YES;
    turn_full();
}

void bn_window_turns(BOOL now) {
    turning = now;
    if (now || (!afterwards && !hides)) return;
    void (^held)(void) = afterwards;
    afterwards = nil;
    void (^next)(void) = ^{
        if (held) held();
        /* What was held may have begun another turn. It goes after that one. */
        if (hides && !turning) { hides = NO; go_away(); }
    };
    /* AppKit is not through with it before this call returns. */
    [NSObject cancelPreviousPerformRequestsWithTarget:app selector:@selector(goOn:) object:nil];
    [app performSelector:@selector(goOn:) withObject:next afterDelay:0 inModes:@[NSRunLoopCommonModes]];
}

void bn_set_mode(uint8_t mode) {
    fills_when_shown = NO;
    when_still(^{
        BOOL full = is_full();
        if (mode == BN_MODE_FULL) {
            if (full) return;
            if (bn_window.isVisible || bn_window.isMiniaturized) turn_full(); else fills_when_shown = YES;
        } else if (full) {
            afterwards = ^{ bn_set_mode(mode); };
            turn_full();
        } else if ((mode == BN_MODE_ZOOMED) != bn_window.isZoomed) {
            [bn_window zoom:nil];
        }
    });
}

/* Back to what it was before it filled the screen. */
static void leave_full(void) {
    fills_when_shown = NO;
    when_still(^{ if (is_full()) turn_full(); });
}

void bn_show_window(BOOL on) {
    if (!on) {
        if (turning) hides = YES; else go_away();
        return;
    }
    afterwards = nil;
    hides = NO;
    if (NSApp.isHidden) [NSApp unhide:nil];
    [NSApp activateIgnoringOtherApps:YES];
    if (bn_window.isMiniaturized) [bn_window deminiaturize:nil];
    [bn_window makeKeyAndOrderFront:nil];
    if (fills_when_shown) bn_set_mode(BN_MODE_FULL);
    tell_life();
}

/* ---- menus ---- */

static NSMenuItem *add(NSMenu *m, NSString *title, SEL action, NSString *key, NSEventModifierFlags mods) {
    NSMenuItem *i = [[NSMenuItem alloc] initWithTitle:title action:action keyEquivalent:key];
    if (key.length) i.keyEquivalentModifierMask = mods;
    [m addItem:i];
    return i;
}

static NSMenu *add_menu(NSMenu *bar, NSString *title) {
    NSMenu *m = [[NSMenu alloc] initWithTitle:title];
    add(bar, title, NULL, @"", 0).submenu = m;
    return m;
}

/* The words for the user's language, in the way AppKit chooses one: the first that there are words for. */
static NSString *const *words_now(void) {
    for (NSString *language in NSLocale.preferredLanguages) {
        NSString *tag = [language stringByReplacingOccurrencesOfString:@"_" withString:@"-"];
        if ([tag hasPrefix:@"zh-TW"] || [tag hasPrefix:@"zh-HK"] || [tag hasPrefix:@"zh-MO"]) tag = @"zh-Hant";
        for (; tag.length; tag = [tag componentsSeparatedByString:@"-"].count > 1 ? [tag substringToIndex:[tag rangeOfString:@"-" options:NSBackwardsSearch].location] : @"") {
            for (size_t i = 0; i < sizeof words / sizeof *words; i++) if ([words[i][W_LANGUAGE] isEqual:tag]) return words[i];
        }
    }
    return words[0];
}

static NSMenu *standard_menus(NSMenu **window) {
    const NSEventModifierFlags cmd = NSEventModifierFlagCommand;
    NSString *const *w = words_now();
    NSString *(^named)(int) = ^(int i) { return [w[i] stringByReplacingOccurrencesOfString:@"%@" withString:app_name]; };
    NSMenu *bar = [[NSMenu alloc] initWithTitle:@""], *m = add_menu(bar, app_name);
    add(m, named(W_ABOUT), @selector(orderFrontStandardAboutPanel:), @"", 0);
    [m addItem:NSMenuItem.separatorItem];
    add(m, named(W_HIDE), @selector(hide:), @"h", cmd);
    add(m, w[W_OTHERS], @selector(hideOtherApplications:), @"h", cmd | NSEventModifierFlagOption);
    add(m, w[W_ALL], @selector(unhideAllApplications:), @"", 0);
    [m addItem:NSMenuItem.separatorItem];
    add(m, named(W_QUIT), @selector(terminate:), @"q", cmd);
    m = add_menu(bar, w[W_EDIT]);
    add(m, w[W_UNDO], NSSelectorFromString(@"undo:"), @"z", cmd);
    add(m, w[W_REDO], NSSelectorFromString(@"redo:"), @"Z", cmd);
    [m addItem:NSMenuItem.separatorItem];
    add(m, w[W_CUT], @selector(cut:), @"x", cmd);
    add(m, w[W_COPY], @selector(copy:), @"c", cmd);
    add(m, w[W_PASTE], @selector(paste:), @"v", cmd);
    add(m, w[W_SELECT], @selector(selectAll:), @"a", cmd);
    m = add_menu(bar, w[W_WINDOW]);
    add(m, w[W_MINIMIZE], @selector(performMiniaturize:), @"m", cmd);
    add(m, w[W_ZOOM], @selector(performZoom:), @"", 0);
    add(m, w[W_FULL], NSSelectorFromString(@"toggleFullScreen:"), @"f", cmd | NSEventModifierFlagControl);
    [m addItem:NSMenuItem.separatorItem];
    add(m, w[W_CLOSE], @selector(performClose:), @"w", cmd);
    *window = m;
    return bar;
}

/* AppKit's own word for it, or the English one. */
static NSString *services_title(void) {
    NSBundle *appkit = [NSBundle bundleWithIdentifier:@"com.apple.AppKit"];
    return [appkit localizedStringForKey:@"Services" value:@"Services" table:@"Services"] ?: @"Services";
}

/* The menu that AppKit fills with what other apps offer for the selection, above Hide in the app's menu, or
 * else above Quit or at the end. One that the app has made itself stays. */
static NSMenu *services_in(NSMenu *bar) {
    NSMenu *first = bar.numberOfItems ? [bar itemAtIndex:0].submenu : nil;
    NSString *title = services_title();
    if (!first) return nil;
    NSInteger at = first.numberOfItems, quit = -1;
    for (NSInteger i = first.numberOfItems - 1; i >= 0; i--) {
        NSMenuItem *item = [first itemAtIndex:i];
        if (item.submenu && [item.title isEqual:title]) return item.submenu;
        if (item.action && sel_isEqual(item.action, @selector(hide:))) at = i;
        if (item.action && sel_isEqual(item.action, @selector(terminate:))) quit = i;
    }
    if (at == first.numberOfItems && quit >= 0) at = quit;
    NSMenuItem *item = [[NSMenuItem alloc] initWithTitle:title action:NULL keyEquivalent:@""];
    item.submenu = [[NSMenu alloc] initWithTitle:title];
    if (at < first.numberOfItems) [first insertItem:NSMenuItem.separatorItem atIndex:at];
    [first insertItem:item atIndex:at];
    if (at > 0 && ![first itemAtIndex:at - 1].isSeparatorItem) [first insertItem:NSMenuItem.separatorItem atIndex:at];
    return item.submenu;
}

static BOOL standard; /* the app has given no menus of its own */

void bn_set_menu_bar(NSMenu *bar, NSMenu *window) {
    standard = !bar;
    if (!bar) bar = standard_menus(&window);
    NSMenu *services = services_in(bar);
    NSApp.mainMenu = bar;
    if (services) NSApp.servicesMenu = services;
    /* AppKit lists the open windows at its end. */
#ifdef GNUSTEP
    /* This one trips over each window that it takes out of the old menu. */
    for (int i = 0; i < 9 && NSApp.windowsMenu != window; i++) @try { NSApp.windowsMenu = window; } @catch (NSException *e) {}
#else
    NSApp.windowsMenu = window;
#endif
}

/* ---- the end ---- */

/* Logging out, restarting and shutting down give a reason with their request to quit. */
static BOOL is_logout(void) {
#ifdef GNUSTEP
    return bn_gnustep_logs_out;
#else
    NSAppleEventDescriptor *e = NSAppleEventManager.sharedAppleEventManager.currentAppleEvent;
    return [e attributeDescriptorForKeyword:'why?'] != nil;
#endif
}

/* Answers the system that waits, outside of what the app is doing. */
static void answer_logout(BOOL yes) {
    if (!leaving) return;
    leaving = NO;
    [NSObject cancelPreviousPerformRequestsWithTarget:app selector:@selector(outOfTime) object:nil];
    [app performSelector:@selector(replyToLogout:) withObject:@(yes) afterDelay:0 inModes:@[NSRunLoopCommonModes, NSModalPanelRunLoopMode]];
}

/* The app has said that it ends, but a loop of the system's is still running and has to end first. If the
 * system asked it to, AppKit ends the process there. */
void bn_leave_loops(void) {
    if (leaving) { answer_logout(YES); return; }
    if (NSApp.modalWindow) {
        [NSApp stopModalWithCode:NSModalResponseAbort];
        bn_wake_appkit(); /* it looks only once it has an event */
    }
#ifndef GNUSTEP
    [NSApp.mainMenu cancelTracking];
#endif
}

@implementation BNApp
/* The app ends when it has closed its window, not in the middle of a call. */
- (NSApplicationTerminateReply)applicationShouldTerminate:(NSApplication *)a {
    (void)a;
    if (!bn_window) return NSTerminateNow;
    BOOL logout = is_logout();
    bn_push((BnEvent){.kind = BN_EV_CLOSE, .code = logout ? BN_CLOSE_LOGOUT : BN_CLOSE_QUIT});
    if (!logout) return NSTerminateCancel;
    if (!leaving) {
        leaving = YES;
        /* The system gives up after two minutes and says that the app is to blame. */
        [self performSelector:@selector(outOfTime) withObject:nil afterDelay:bn_logout_seconds inModes:@[NSRunLoopCommonModes, NSModalPanelRunLoopMode]];
    }
    return NSTerminateLater;
}
- (void)goOn:(void (^)(void))next { if (bn_window) next(); }
- (void)outOfTime { answer_logout(NO); }
- (void)replyToLogout:(NSNumber *)yes { [NSApp replyToApplicationShouldTerminate:yes.boolValue]; }
- (BOOL)applicationShouldTerminateAfterLastWindowClosed:(NSApplication *)a { (void)a; return NO; }
/* Its icon in the Dock was pressed, or it was opened again. The app shows the window. */
- (BOOL)applicationShouldHandleReopen:(NSApplication *)a hasVisibleWindows:(BOOL)visible {
    (void)a, (void)visible;
    bn_push((BnEvent){.kind = BN_EV_REOPEN});
    return NO;
}
- (void)displayOptionsChanged:(NSNotification *)n { (void)n; bn_surroundings_changed(); }
- (void)customsChanged:(NSNotification *)n {
    (void)n;
    tell_language();
    tell_customs();
    if (standard) bn_set_menu_bar(nil, nil);
}
- (void)clockChanged:(NSNotification *)n {
    (void)n;
    static BOOL inside;
    if (inside) return;
    /* Foundation keeps the zone until it is told, and may say again that it changed. */
    inside = YES;
    [NSTimeZone resetSystemTimeZone];
    inside = NO;
    tell_customs();
    tell_clock();
}
- (void)woke:(NSNotification *)n { (void)n; [told removeObjectForKey:@"woke"]; tell_facts(@{@"woke": @"1"}); tell_clock(); }
- (void)lifeChanged:(NSNotification *)n { (void)n; tell_life(); check_clock(); }
/* AppKit's text views do not say so when they undo something. */
- (void)undone:(NSNotification *)n {
    (void)n;
    BNView *v = bn_owner(bn_window.firstResponder);
    if (v && v->edit) bn_edited(v);
}
- (void)fontsChanged:(NSNotification *)n { (void)n; bn_fonts_changed(); }
- (void)observeValueForKeyPath:(NSString *)path ofObject:(id)of change:(NSDictionary *)change context:(void *)context {
    (void)path, (void)of, (void)change, (void)context;
#ifndef GNUSTEP
    tell_facts(@{@"screen_reader": NSWorkspace.sharedWorkspace.isVoiceOverEnabled ? @"1" : @"0"});
#endif
}
/* AppKit asks once, as it gets its delegate, what that can do. */
- (BOOL)respondsToSelector:(SEL)s { return [super respondsToSelector:s] || [bn_companion respondsToSelector:s]; }
- (id)forwardingTargetForSelector:(SEL)s { return [bn_companion respondsToSelector:s] ? bn_companion : [super forwardingTargetForSelector:s]; }
#ifdef GNUSTEP
- (void)application:(NSApplication *)a openFiles:(NSArray *)files { (void)a, (void)files; /* the program's own arguments */ }
#else
- (BOOL)applicationSupportsSecureRestorableState:(NSApplication *)a { (void)a; return YES; }
#endif
@end

#ifndef GNUSTEP
/* When the system runs short of memory, what can be made again goes. */
static void drop_when_short(void) {
    static dispatch_source_t shortage;
    shortage = dispatch_source_create(DISPATCH_SOURCE_TYPE_MEMORYPRESSURE, 0, DISPATCH_MEMORYPRESSURE_WARN | DISPATCH_MEMORYPRESSURE_CRITICAL, dispatch_get_main_queue());
    dispatch_source_set_event_handler(shortage, ^{ bn_forget_images(); bn_forget_fonts(); });
    dispatch_resume(shortage);
}

/* Another program that asks this one to end, as `kill` does. */
static void ask_when_told_to_end(void) {
    static dispatch_source_t end;
    signal(SIGTERM, SIG_IGN);
    end = dispatch_source_create(DISPATCH_SOURCE_TYPE_SIGNAL, SIGTERM, 0, dispatch_get_main_queue());
    dispatch_source_set_event_handler(end, ^{
        if (bn_window) bn_push((BnEvent){.kind = BN_EV_CLOSE, .code = BN_CLOSE_TERMINATE}); else exit(128 + SIGTERM);
    });
    dispatch_resume(end);
}

/* The menu bar shows the name of the bundle. A program without one gets the app's name instead of its
 * file's. */
static void name_program(void) {
    NSMutableDictionary *info = (NSMutableDictionary *)NSBundle.mainBundle.infoDictionary;
    if (!NSBundle.mainBundle.bundleIdentifier && [info isKindOfClass:[NSMutableDictionary class]]) info[@"CFBundleName"] = app_name;
}
#endif

static void watch(NSNotificationCenter *center, SEL what, NSString *name) { [center addObserver:app selector:what name:name object:nil]; }

void bn_app_begin(NSString *name) {
    if (app) return;
    NSNotificationCenter *here = NSNotificationCenter.defaultCenter, *system = NSWorkspace.sharedWorkspace.notificationCenter;
    app = [BNApp new];
    app_name = [NSBundle.mainBundle objectForInfoDictionaryKey:@"CFBundleDisplayName"] ?: [NSBundle.mainBundle objectForInfoDictionaryKey:@"CFBundleName"] ?: name;
    /* Arguments are the program's own, not files to open. */
    [NSUserDefaults.standardUserDefaults registerDefaults:@{@"NSTreatUnknownArgumentsAsOpen": @"NO"}];
    NSApp.delegate = app;
    /* A menu bar app says in its Info.plist that it wants no icon in the Dock. */
    if (![[NSBundle.mainBundle objectForInfoDictionaryKey:@"LSUIElement"] boolValue]) [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
    for (NSString *n in @[NSUndoManagerDidUndoChangeNotification, NSUndoManagerDidRedoChangeNotification]) watch(here, @selector(undone:), n);
    watch(system, @selector(displayOptionsChanged:), NSWorkspaceAccessibilityDisplayOptionsDidChangeNotification);
    watch(system, @selector(woke:), NSWorkspaceDidWakeNotification);
    watch(here, @selector(displayOptionsChanged:), NSSystemColorsDidChangeNotification);
    watch(here, @selector(customsChanged:), NSCurrentLocaleDidChangeNotification);
    watch(here, @selector(clockChanged:), NSSystemTimeZoneDidChangeNotification);
    for (NSString *n in @[NSApplicationDidBecomeActiveNotification, NSApplicationDidResignActiveNotification, NSApplicationDidHideNotification, NSApplicationDidUnhideNotification,
                          NSWindowDidMiniaturizeNotification, NSWindowDidDeminiaturizeNotification]) watch(here, @selector(lifeChanged:), n);
#ifndef GNUSTEP
    watch(here, @selector(lifeChanged:), NSApplicationDidChangeOcclusionStateNotification);
    watch(here, @selector(clockChanged:), NSSystemClockDidChangeNotification);
    watch(here, @selector(fontsChanged:), NSFontSetChangedNotification);
    /* VoiceOver starts and ends without a notification. */
    [NSWorkspace.sharedWorkspace addObserver:app forKeyPath:@"voiceOverEnabled" options:0 context:NULL];
    drop_when_short();
    ask_when_told_to_end();
    name_program();
#endif
    bn_set_menu_bar(nil, nil);
    /* A link or a file that started the app comes in here, and has to find who takes it. */
    [NSApp finishLaunching];
}

void bn_app_end(void) {
    /* The process ends by itself now, which the system sees. */
    leaving = NO;
    [NSObject cancelPreviousPerformRequestsWithTarget:app selector:@selector(outOfTime) object:nil];
    turning = fills_when_shown = NO;
    afterwards = nil;
}

/* ---- commands that are about no view, or about what is in one ---- */

/* What a menu item of this kind would do: the field or text with the focus does it, or what is around it. */
static void edit(uint8_t what, BNView *v) {
    static const char *const names[] = {"undo:", "redo:", "cut:", "copy:", "paste:", "selectAll:"};
    if (what >= sizeof names / sizeof *names) return;
    if (v && !bn_has_focus(v)) bn_apply_focus(v);
    [bn_window.firstResponder tryToPerform:sel_registerName(names[what]) with:nil];
    if (v && v->edit) bn_edited(v);
}

static void announce(NSString *text, BOOL at_once) {
    NSAccessibilityPriorityLevel level = at_once ? NSAccessibilityPriorityHigh : NSAccessibilityPriorityMedium;
    NSAccessibilityPostNotificationWithUserInfo(NSApp, NSAccessibilityAnnouncementRequestedNotification, @{NSAccessibilityAnnouncementKey: text, NSAccessibilityPriorityKey: @(level)});
}

static void tap(uint8_t kind) {
#ifndef GNUSTEP
    /* A trackpad knows three. Without one under the finger nothing happens. */
    NSHapticFeedbackPattern p = kind == BN_TAP_SELECTION ? NSHapticFeedbackPatternAlignment : kind == BN_TAP_SUCCESS ? NSHapticFeedbackPatternLevelChange : NSHapticFeedbackPatternGeneric;
    [NSHapticFeedbackManager.defaultPerformer performFeedbackPattern:p performanceTime:NSHapticFeedbackPerformanceTimeNow];
#else
    (void)kind;
#endif
}

static void set_appearance(uint8_t which) {
#ifndef GNUSTEP
    NSApp.appearance = which == 1 ? [NSAppearance appearanceNamed:NSAppearanceNameAqua] : which == 2 ? [NSAppearance appearanceNamed:NSAppearanceNameDarkAqua] : nil;
#else
    (void)which;
#endif
}

BOOL bn_app_command(uint8_t op, BnIn *in) {
    switch (op) {
    case BN_OP_MINIMIZE: when_still(^{ [bn_window miniaturize:nil]; }); return YES;
    case BN_OP_MAXIMIZE: bn_set_mode(!is_full() && bn_window.isZoomed ? BN_MODE_NORMAL : BN_MODE_ZOOMED); return YES;
    case BN_OP_FULLSCREEN: { BOOL on = bn_u8(in) != 0; if (!in->bad) { if (on) bn_set_mode(BN_MODE_FULL); else leave_full(); } return YES; }
    case BN_OP_RESTORE:
        if (bn_window.isMiniaturized) [bn_window deminiaturize:nil];
        bn_set_mode(BN_MODE_NORMAL);
        return YES;
    case BN_OP_SHOW: { BOOL on = bn_u8(in) != 0; if (!in->bad) bn_after_changes(^{ bn_show_window(on); }); return YES; }
    /* BN_WAIT is what AppKit was told already. */
    case BN_OP_ANSWER: { uint8_t what = bn_u8(in); if (!in->bad && what == BN_STAY) answer_logout(NO); return YES; }
    case BN_OP_APPEARANCE: { uint8_t which = bn_u8(in); if (!in->bad) set_appearance(which); return YES; }
    case BN_OP_ANNOUNCE: {
        BOOL at_once = bn_u8(in) != 0;
        NSString *text = bn_string(bn_str(in));
        if (!in->bad && text.length) bn_after_changes(^{ announce(text, at_once); });
        return YES;
    }
    case BN_OP_READER_FOCUS: {
        uint64_t id = bn_u64(in);
        if (!in->bad) bn_after_changes(^{ bn_reader_goes_to(bn_find(id)); });
        return YES;
    }
    case BN_OP_HAPTIC: { uint8_t kind = bn_u8(in); if (!in->bad) tap(kind); return YES; }
    case BN_OP_EDIT: {
        uint8_t what = bn_u8(in);
        uint64_t id = bn_u64(in);
        /* Afterwards, as what it changes is the user's doing, which the app has to hear. */
        if (!in->bad) bn_after_changes(^{ if (!id || bn_find(id)) edit(what, id ? bn_find(id) : nil); });
        return YES;
    }
    default: return NO;
    }
}
