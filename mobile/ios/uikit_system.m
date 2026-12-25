// Ported from nsh crates/nsh-platform-ios/src/{surface,system,haptics}.rs and nsh-platform-apple/src/network.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
/* What surrounds the app besides its window, as BN_EV_FACTS of desktop/host/bn_wire.h has it, and small
 * things the app asks of the system. */
#import "uikit_host.h"
#import <CoreTelephony/CTCellularData.h>
#import <Network/Network.h>
#import <objc/message.h>

/* ---- the user's habits ---- */

/* The day a week begins with, as the calendar of `where` has it. */
static NSString *first_day(NSLocale *where) {
    static NSString *const days[] = {@"sun", @"mon", @"tue", @"wed", @"thu", @"fri", @"sat"};
    NSCalendar *c = [[NSCalendar alloc] initWithCalendarIdentifier:NSCalendarIdentifierGregorian];
    c.locale = where;
    NSUInteger n = c.firstWeekday;
    return n >= 1 && n <= 7 ? days[n - 1] : @"";
}

/* The user's own clock comes out here as well: iOS puts it into the pattern. */
static NSString *hours(NSLocale *where) {
    NSString *pattern = [NSDateFormatter dateFormatFromTemplate:@"j" options:0 locale:where];
    return [pattern rangeOfCharacterFromSet:[NSCharacterSet characterSetWithCharactersInString:@"Hk"]].location != NSNotFound ? @"24" : @"12";
}

static NSString *units(NSLocale *where) {
    NSString *s = [where objectForKey:NSLocaleMeasurementSystem];
    return [s isEqual:@"Metric"] ? @"metric" : [s isEqual:@"U.S."] ? @"us" : [s isEqual:@"U.K."] ? @"uk" : @"";
}

/* Set apart from the region it is a part of the name: en_US@mu=celsius. */
static NSString *temperature(NSLocale *where) {
    NSString *s = where.localeIdentifier.lowercaseString;
    BOOL named = [s containsString:@"mu=celsius"] || [s containsString:@"mu-celsius"];
    return named ? @"celsius" : [s containsString:@"mu=fahrenhe"] || [s containsString:@"mu-fahrenhe"] ? @"fahrenheit" : @"";
}

/* What the user set, or nothing if it is what goes with the language anyway. */
static NSString *own(NSString *set, NSString *usual) { return [set isEqual:usual] ? @"" : set; }

/* ---- the network ---- */

static NSString *network = @""; /* nothing until the system has said something */
static BOOL cellular_off;       /* the user took it from this app */

/* It says so only as long as somebody keeps it. */
static void watch_cellular(void) {
    static CTCellularData *data;
    data = [CTCellularData new];
    data.cellularDataRestrictionDidUpdateNotifier = ^(CTCellularDataRestrictedState s) {
        dispatch_async(dispatch_get_main_queue(), ^{ cellular_off = s == kCTCellularDataRestricted; bn_push_facts(); });
    };
}

static void watch_network(void) {
    static nw_path_monitor_t monitor;
    if (monitor) return;
    monitor = nw_path_monitor_create();
    nw_path_monitor_set_queue(monitor, dispatch_get_main_queue());
    nw_path_monitor_set_update_handler(monitor, ^(nw_path_t path) {
        /* A connection that comes up when it is asked for is one. */
        BOOL there = nw_path_get_status(path) == nw_path_status_satisfied || nw_path_get_status(path) == nw_path_status_satisfiable;
        NSMutableString *s = [NSMutableString stringWithString:!there ? @"none"
            : nw_path_uses_interface_type(path, nw_interface_type_wifi) ? @"wifi"
            : nw_path_uses_interface_type(path, nw_interface_type_cellular) ? @"cellular"
            : nw_path_uses_interface_type(path, nw_interface_type_wired) ? @"wired" : @"other"];
        if (there && nw_path_is_expensive(path)) [s appendString:@" expensive"];
        if (there && nw_path_is_constrained(path)) [s appendString:@" constrained"];
        network = s;
        bn_push_facts();
    });
    nw_path_monitor_start(monitor);
    watch_cellular();
}

static NSString *connection(void) { return !cellular_off ? network : network.length ? [network stringByAppendingString:@" cellular-off"] : @"cellular-off"; }

/* ---- what the device keeps ---- */

/* These came with iOS 26 and 27.1. They are asked for by name, so that the host builds with older SDKs. */
#define ASK(type, ...) ((type(*)(id, SEL, ##__VA_ARGS__))(void *)objc_msgSend)

/* On an iPad in a window the buttons of the window cover a corner. The system says so as an inset that both sides get
 * for round corners, so only what one side has over the other counts. */
UIEdgeInsets bn_safe_area(void) {
    UIEdgeInsets e = bn_stage.safeAreaInsets;
    Class regions = NSClassFromString(@"UIViewLayoutRegion");
    SEL make = NSSelectorFromString(@"safeAreaLayoutRegionWithCornerAdaptation:"), measure = NSSelectorFromString(@"edgeInsetsForLayoutRegion:");
    if (![regions respondsToSelector:make] || ![bn_stage respondsToSelector:measure]) return e;
    const NSInteger across = 1; /* UIViewLayoutRegionAdaptivityAxisHorizontal */
    id region = ASK(id, NSInteger)(regions, make, across);
    /* Not a message like the others: Intel's chips have another way for a result of this size. */
    UIEdgeInsets c = ((UIEdgeInsets(*)(id, SEL, id))(void *)[bn_stage methodForSelector:measure])(bn_stage, measure, region);
    if (c.left > c.right) e.left = MAX(e.left, c.left);
    else if (c.right > c.left) e.right = MAX(e.right, c.right);
    return e;
}

static NSString *reserved(void) {
    static NSString *const kinds[][2] = {{@"occlusionRegionKind", @"covered"}, {@"divisionRegionKind", @"fold"}};
    Class kind = NSClassFromString(@"UIViewReservedRegionKind");
    SEL find = NSSelectorFromString(@"reservedRegionsOfKind:");
    NSMutableArray<NSString *> *all = [NSMutableArray array];
    for (int i = 0; i < 2 && [bn_stage respondsToSelector:find]; i++) {
        SEL name = NSSelectorFromString(kinds[i][0]);
        if (![kind respondsToSelector:name]) continue;
        NSArray *found = ASK(id, id)(bn_stage, find, ASK(id)(kind, name));
        for (id one in found) {
            CGRect r = [[one valueForKey:@"frame"] CGRectValue];
            [all addObject:[NSString stringWithFormat:@"%@ %g %g %g %g", kinds[i][1], r.origin.x, r.origin.y, r.size.width, r.size.height]];
        }
    }
    return [all componentsJoinedByString:@";"];
}

/* A screen that folds keeps its size, so nothing else says that the areas are others now. */
void bn_watch_fold(UIView *stage) {
    Class hinge = NSClassFromString(@"UIHingeInteraction");
    SEL make = NSSelectorFromString(@"initWithUpdateHandler:");
    if (![hinge instancesRespondToSelector:make]) return;
    id<UIInteraction> i = ASK(id, void (^)(id, id))([hinge alloc], make, ^(id who, id update) { (void)who, (void)update; bn_push_facts(); });
    if (i) [stage addInteraction:i];
}

/* ---- telling ---- */

static BOOL behind; /* nothing of the app can be seen */
static NSMutableDictionary<NSString *, NSString *> *told;

static void push(NSArray<NSString *> *parts) {
    if (parts.count) bn_push((BnEvent){.kind = BN_EV_FACTS, .text = [parts componentsJoinedByString:@"\x1f"].UTF8String});
}

static NSString *class_name(UIUserInterfaceSizeClass c) { return c == UIUserInterfaceSizeClassCompact ? @"compact" : c == UIUserInterfaceSizeClassRegular ? @"regular" : @""; }

/* An app for the iPad can run on a Mac, too, which has no hand to tap and no settings page for it. */
static BOOL on_mac(void) { return NSProcessInfo.processInfo.isiOSAppOnMac; }

static NSString *device(void) {
    switch (UIDevice.currentDevice.userInterfaceIdiom) {
    case UIUserInterfaceIdiomPhone: return @"phone";
    case UIUserInterfaceIdiomTV: return @"tv";
    case UIUserInterfaceIdiomMac: return @"desktop";
    default: return on_mac() ? @"desktop" : @"tablet";
    }
}

void bn_push_facts(void) {
    if (!bn_stage.window) return;
    watch_network();
    UITraitCollection *t = bn_stage.traitCollection;
    NSArray<NSString *> *languages = NSLocale.preferredLanguages;
    NSLocale *now = NSLocale.currentLocale, *usual = [NSLocale localeWithLocaleIdentifier:languages.firstObject ?: @"en"];
    NSString *can = on_mac() ? @"announce back stick" : [device() isEqual:@"phone"] ? @"haptics app-settings announce back stick" : @"app-settings announce back stick";
    /* Letters for reading have 17 points at the size that iOS comes with. */
    double body = [UIFont preferredFontForTextStyle:UIFontTextStyleBody].pointSize;
    NSArray<NSString *> *all = @[
        @"can", can, @"device", device(), @"version", UIDevice.currentDevice.systemVersion,
        @"text_scale", [NSString stringWithFormat:@"%g", body / 17],
        @"screen_reader", UIAccessibilityIsVoiceOverRunning() ? @"1" : @"0", @"background", behind ? @"1" : @"0",
        @"width_class", class_name(t.horizontalSizeClass), @"height_class", class_name(t.verticalSizeClass),
        @"network", connection(), @"reserved", reserved(),
        @"languages", [languages componentsJoinedByString:@","], @"time_zone", NSTimeZone.systemTimeZone.name,
        @"hours", own(hours(now), hours(usual)), @"first_weekday", own(first_day(now), first_day(usual)),
        @"units", own(units(now), units(usual)), @"temperature", temperature(now)];
    if (!told) told = [NSMutableDictionary dictionary];
    NSMutableArray<NSString *> *news = [NSMutableArray array];
    for (NSUInteger i = 0; i < all.count; i += 2) {
        NSString *name = all[i], *value = all[i + 1];
        if ([told[name] ?: @"" isEqual:value]) continue;
        told[name] = value;
        [news addObjectsFromArray:@[name, value]];
    }
    push(news);
}

void bn_push_clock(void) {
    [NSTimeZone resetSystemTimeZone];
    NSDate *now = [NSDate date];
    NSInteger ahead = [NSTimeZone.systemTimeZone secondsFromGMTForDate:now] / 60;
    push(@[@"clock", [NSString stringWithFormat:@"%.0f %ld", now.timeIntervalSince1970 * 1000, (long)ahead]]);
    bn_push_facts();
}

void bn_push_woke(void) { push(@[@"woke", @"1"]); }
void bn_forget_facts(void) { told = nil; }
void bn_set_background(BOOL on) { behind = on; bn_push_facts(); }

/* ---- taps for the hand ---- */

static NSMutableDictionary<NSNumber *, UIFeedbackGenerator *> *taps; /* those that the app has used */

static UIFeedbackGenerator *generator(uint8_t tap) {
    static const UIImpactFeedbackStyle styles[] = {UIImpactFeedbackStyleLight, UIImpactFeedbackStyleMedium, UIImpactFeedbackStyleHeavy, UIImpactFeedbackStyleSoft, UIImpactFeedbackStyleRigid};
    if (tap == BN_TAP_SELECTION) return [UISelectionFeedbackGenerator new];
    if (tap >= BN_TAP_SUCCESS) return [UINotificationFeedbackGenerator new];
    return [[UIImpactFeedbackGenerator alloc] initWithStyle:styles[tap - BN_TAP_LIGHT]];
}

void bn_haptic(uint8_t tap) {
    if (tap > BN_TAP_ERROR) return;
    if (!taps) taps = [NSMutableDictionary dictionary];
    /* One for all three ways in which something ends. */
    NSNumber *key = @(MIN(tap, (uint8_t)BN_TAP_SUCCESS));
    UIFeedbackGenerator *g = taps[key] ?: (taps[key] = generator(tap));
    if (tap == BN_TAP_SELECTION) [(UISelectionFeedbackGenerator *)g selectionChanged];
    else if (tap < BN_TAP_SUCCESS) [(UIImpactFeedbackGenerator *)g impactOccurred];
    else [(UINotificationFeedbackGenerator *)g notificationOccurred:tap == BN_TAP_SUCCESS ? UINotificationFeedbackTypeSuccess : tap == BN_TAP_WARNING ? UINotificationFeedbackTypeWarning : UINotificationFeedbackTypeError];
}

/* iOS keeps a generator ready for some seconds, in which a tap comes without delay. */
void bn_haptics_ready(void) { for (UIFeedbackGenerator *g in taps.objectEnumerator) [g prepare]; }

/* ---- the system's settings ---- */

void bn_open_settings(void) {
    NSURL *page = [NSURL URLWithString:UIApplicationOpenSettingsURLString];
    if (page) [UIApplication.sharedApplication openURL:page options:@{} completionHandler:nil];
}
