// Ported from nsh crates/nsh-platform-apple/src/notifications.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
/* Notifications, on macOS and iOS. The system has them only for an app in a package, as it keeps the person's permission by the
 * package's name; it ends a program without one that asks. Those that other code shows are left to it: the
 * app hears of them, but keeps them apart from its own, which carry a mark. */
#ifdef GNUSTEP
#import "macos.h"
#else
#import "apple.h"
#endif
#ifndef GNUSTEP
#import <UserNotifications/UserNotifications.h>

static NSString *const mark = @"blood";

static UNUserNotificationCenter *center(void) { return NSBundle.mainBundle.bundleIdentifier ? UNUserNotificationCenter.currentNotificationCenter : nil; }

static BOOL is_ours(UNNotificationRequest *r) { return r.content.userInfo[mark] != nil; }

/* ---- those of others: what a server sent, or other code in the app showed ---- */

/* How they show while the app is in front, by thread, and for all others under an empty name. */
static NSMutableDictionary<NSString *, NSNumber *> *in_front;

static void tell_other(uint8_t how, UNNotificationRequest *r) {
    NSMutableData *o = sys_event(BN_TELL_PUSHED, @"");
    sys_put_u8(o, how);
    sys_put_text(o, r.identifier);
    sys_put_text(o, r.content.threadIdentifier);
    sys_put_text(o, sys_json(r.content.userInfo));
    sys_tell(o);
}

static void set_in_front(NSString *tag, In *in) {
    NSString *thread = sys_text(in);
    NSNumber *how = sys_u8(in) ? @(sys_u8(in)) : nil;
    @synchronized (mark) {
        if (!in_front) in_front = [NSMutableDictionary dictionary];
        in_front[thread] = how;
    }
    sys_done(tag);
}

@interface BNNotices : NSObject <UNUserNotificationCenterDelegate>
@end
@implementation BNNotices
/* Also while the app is in front. */
- (void)userNotificationCenter:(UNUserNotificationCenter *)c willPresentNotification:(UNNotification *)n withCompletionHandler:(void (^)(UNNotificationPresentationOptions))done {
    (void)c;
    UNNotificationRequest *q = n.request;
    uint8_t show = BN_SHOW_BANNER | BN_SHOW_LIST | BN_SHOW_SOUND | BN_SHOW_BADGE;
    if (!is_ours(q)) {
        NSNumber *set;
        @synchronized (mark) { set = in_front[q.content.threadIdentifier] ?: in_front[@""]; }
        if (set) show = set.unsignedCharValue;
        tell_other(BN_PUSH_ARRIVED, q);
    }
    UNNotificationPresentationOptions how = (show & BN_SHOW_SOUND ? UNNotificationPresentationOptionSound : 0) | (show & BN_SHOW_BADGE ? UNNotificationPresentationOptionBadge : 0);
    if (@available(macOS 11.0, *)) how |= (show & BN_SHOW_BANNER ? UNNotificationPresentationOptionBanner : 0) | (show & BN_SHOW_LIST ? UNNotificationPresentationOptionList : 0);
#if !TARGET_OS_IPHONE
    else if (show & BN_SHOW_BANNER) how |= UNNotificationPresentationOptionAlert;
#endif
    done(how);
}
- (void)userNotificationCenter:(UNUserNotificationCenter *)c didReceiveNotificationResponse:(UNNotificationResponse *)r withCompletionHandler:(void (^)(void))done {
    (void)c;
    UNNotificationRequest *q = r.notification.request;
    if (is_ours(q)) {
        NSString *what = r.actionIdentifier;
        if ([what isEqual:UNNotificationDismissActionIdentifier]) {
            sys_tell(sys_event(BN_TELL_NOTICE_CLOSED, q.identifier));
        } else {
            NSMutableData *o = sys_event(BN_TELL_NOTICE_PRESSED, q.identifier);
            sys_put_text(o, [what isEqual:UNNotificationDefaultActionIdentifier] ? @"" : what);
            sys_tell(o);
        }
    } else if ([r.actionIdentifier isEqual:UNNotificationDefaultActionIdentifier]) {
        tell_other(BN_PUSH_PRESSED, q);
    }
    done();
}
@end

static BNNotices *listener;

/* Sets of buttons, which the system knows by their names: those of this run, and those that were there. */
static NSMutableDictionary<NSString *, UNNotificationCategory *> *sets;
static NSSet<UNNotificationCategory *> *earlier;
enum { MOST_SETS = 200 };

/* The system takes all of them at once. Those of other code stay, and those of earlier runs, whose notifications
 * may still show and would lose their buttons. */
static void give_sets(void) {
    @synchronized(sets) {
        NSMutableSet *all = [NSMutableSet setWithArray:sets.allValues];
        /* An app that writes other labels each time would make them more and more. */
        for (UNNotificationCategory *k in earlier) if (!sets[k.identifier] && (earlier.count < MOST_SETS || ![k.identifier hasPrefix:mark])) [all addObject:k];
        [center() setNotificationCategories:all];
    }
}

void sys_notices_begin(void) {
    UNUserNotificationCenter *c = center();
    if (!c) return;
    if (!sets) {
        sets = [NSMutableDictionary dictionary];
        [c getNotificationCategoriesWithCompletionHandler:^(NSSet<UNNotificationCategory *> *known) {
            BOOL late;
            @synchronized(sets) { earlier = known; late = sets.count > 0; }
            if (late) give_sets();
        }];
    }
    /* Another part of the program may have taken them for itself. */
    if (c.delegate) return;
    listener = [BNNotices new];
    c.delegate = listener;
}

static void tell_permission(NSString *tag, UNAuthorizationStatus s) {
    NSMutableData *o = sys_event(BN_TELL_MAY_NOTIFY, tag);
    sys_put_text(o, s == UNAuthorizationStatusNotDetermined ? @"default" : s == UNAuthorizationStatusDenied ? @"denied" : @"granted");
    sys_tell(o);
}
static void look_up_permission(NSString *tag) {
    [center() getNotificationSettingsWithCompletionHandler:^(UNNotificationSettings *s) { tell_permission(tag, s.authorizationStatus); }];
}

/* The name of the set with these buttons, which has to be there before a notification uses it. One without
 * buttons has a set too, or nobody would hear that it was closed. */
static NSString *set_of_buttons(NSArray<NSArray<NSString *> *> *buttons) {
    NSMutableArray *actions = [NSMutableArray array], *parts = [NSMutableArray arrayWithObject:mark];
    for (NSArray<NSString *> *b in buttons) {
        [actions addObject:[UNNotificationAction actionWithIdentifier:b[0] title:b[1] options:UNNotificationActionOptionForeground]];
        [parts addObjectsFromArray:b];
    }
    NSString *name = [parts componentsJoinedByString:@"\x1f"];
    if (!sets[name]) {
        @synchronized(sets) { sets[name] = [UNNotificationCategory categoryWithIdentifier:name actions:actions intentIdentifiers:@[] options:UNNotificationCategoryOptionCustomDismissAction]; }
        give_sets();
    }
    return name;
}

/* The system moves the file into a store of its own, so it gets a copy. */
static UNNotificationAttachment *attachment(NSString *path, NSError **e) {
    NSString *copy = [NSTemporaryDirectory() stringByAppendingPathComponent:[NSUUID.UUID.UUIDString stringByAppendingPathExtension:path.pathExtension.length ? path.pathExtension : @"png"]];
    if (![NSFileManager.defaultManager copyItemAtPath:path toPath:copy error:e]) return nil;
    UNNotificationAttachment *a = [UNNotificationAttachment attachmentWithIdentifier:@"picture" URL:[NSURL fileURLWithPath:copy] options:nil error:e];
    if (!a) [NSFileManager.defaultManager removeItemAtPath:copy error:NULL];
    return a;
}

static void notify(NSString *tag, In *in) {
    UNMutableNotificationContent *c = [UNMutableNotificationContent new];
    c.title = sys_text(in);
    c.body = sys_text(in);
    BOOL silent = sys_u8(in) != 0;
    NSString *sound = sys_text(in);
    NSMutableArray *buttons = [NSMutableArray array];
    for (uint32_t n = sys_u32(in); n > 0 && in->at < in->end; n--) { NSString *id_ = sys_text(in), *label = sys_text(in); [buttons addObject:@[id_, label]]; }
    NSString *picture = sys_text(in);
    double at = sys_f64(in) / 1000; /* since 1970; 0 for now */
    /* The system looks for a sound by its name in the package and in Library/Sounds, and plays its own if there
     * is none. */
    if (!silent) c.sound = sound.length ? [UNNotificationSound soundNamed:sound.lastPathComponent] : UNNotificationSound.defaultSound;
    c.userInfo = @{mark: @YES};
    c.categoryIdentifier = set_of_buttons(buttons);
    if (picture.length) {
        NSError *e = nil;
        UNNotificationAttachment *a = attachment(picture, &e);
        if (!a) { sys_failed_with(tag, e); return; }
        c.attachments = @[a];
    }
    /* The system takes no time that has passed. */
    UNNotificationTrigger *when = at > 0 ? [UNTimeIntervalNotificationTrigger triggerWithTimeInterval:MAX(at - NSDate.date.timeIntervalSince1970, 0.1) repeats:NO] : nil;
    [center() addNotificationRequest:[UNNotificationRequest requestWithIdentifier:tag content:c trigger:when] withCompletionHandler:^(NSError *e) {
        if (!e) sys_done(tag);
        else if ([e.domain isEqual:UNErrorDomain] && e.code == UNErrorCodeNotificationsNotAllowed) sys_failed(tag, BN_NO_DENIED, @"the person has not allowed notifications");
        else sys_failed_with(tag, e);
    }];
}

static NSArray<NSString *> *names_of(NSArray<UNNotificationRequest *> *all) {
    NSMutableArray *out = [NSMutableArray array];
    for (UNNotificationRequest *r in all) if (is_ours(r)) [out addObject:r.identifier];
    return out;
}

static void withdraw_all(NSString *tag) {
    UNUserNotificationCenter *c = center();
    [c getPendingNotificationRequestsWithCompletionHandler:^(NSArray<UNNotificationRequest *> *waiting) {
        [c removePendingNotificationRequestsWithIdentifiers:names_of(waiting)];
        [c getDeliveredNotificationsWithCompletionHandler:^(NSArray<UNNotification *> *shown) {
            NSMutableArray *all = [NSMutableArray array];
            for (UNNotification *n in shown) [all addObject:n.request];
            [c removeDeliveredNotificationsWithIdentifiers:names_of(all)];
            sys_done(tag);
        }];
    }];
}

/* Takes back what others showed in a thread. The app's own go by their names. */
static void withdraw_thread(NSString *tag, NSString *thread) {
    if (!thread.length) { sys_failed(tag, BN_NO_INVALID, @"a thread has a name"); return; }
    UNUserNotificationCenter *c = center();
    [c getDeliveredNotificationsWithCompletionHandler:^(NSArray<UNNotification *> *shown) {
        NSMutableArray *names = [NSMutableArray array];
        for (UNNotification *n in shown) if (!is_ours(n.request) && [n.request.content.threadIdentifier isEqual:thread]) [names addObject:n.request.identifier];
        [c removeDeliveredNotificationsWithIdentifiers:names];
        sys_done(tag);
    }];
}

#if TARGET_OS_IPHONE
static void badge(NSString *tag, uint32_t count) {
    [center() setBadgeCount:(NSInteger)count withCompletionHandler:^(NSError *e) { if (e) sys_failed_with(tag, e); else sys_done(tag); }];
}
#endif

void sys_notices(uint8_t kind, NSString *tag, In *in) {
    if (!center()) {
        if (kind != BN_ASK_MAY_NOTIFY) { sys_failed(tag, BN_NO_UNAVAILABLE, @"only an app in a package can show notifications"); return; }
        NSMutableData *o = sys_event(BN_TELL_MAY_NOTIFY, tag);
        sys_put_text(o, @"unavailable");
        sys_tell(o);
        return;
    }
    switch (kind) {
    case BN_ASK_MAY_NOTIFY: {
        if (!sys_u8(in)) { look_up_permission(tag); break; }
        /* A no is an error here, so the settings have the answer. */
        [center() requestAuthorizationWithOptions:UNAuthorizationOptionBadge | UNAuthorizationOptionSound | UNAuthorizationOptionAlert completionHandler:^(BOOL yes, NSError *e) {
            (void)yes, (void)e;
            look_up_permission(tag);
        }];
        break;
    }
    case BN_ASK_NOTIFY: notify(tag, in); break;
    case BN_ASK_IN_FRONT: set_in_front(tag, in); break;
    case BN_ASK_WITHDRAW_THREAD: withdraw_thread(tag, sys_text(in)); break;
#if TARGET_OS_IPHONE
    case BN_ASK_BADGE: badge(tag, sys_u32(in)); break;
#endif
    case BN_ASK_WITHDRAW:
        [center() removePendingNotificationRequestsWithIdentifiers:@[tag]];
        [center() removeDeliveredNotificationsWithIdentifiers:@[tag]];
        sys_done(tag);
        break;
    default: withdraw_all(tag); break;
    }
}
#else
void sys_notices_begin(void) {}
void sys_notices(uint8_t kind, NSString *tag, In *in) {
    (void)in;
    if (kind != BN_ASK_MAY_NOTIFY) { sys_none(tag, @"notifications"); return; }
    NSMutableData *o = sys_event(BN_TELL_MAY_NOTIFY, tag);
    sys_put_text(o, @"unavailable");
    sys_tell(o);
}
#endif
