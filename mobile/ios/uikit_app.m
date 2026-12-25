// Ported from nsh crates/nsh-platform-ios/src/{application,app}.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
/* What the system tells the app as a whole: why it started, what opened it, and what a server sent. All of it goes on
 * to the package `system`; an app without that never hears of it. What comes before there is a page waits. */
#import "uikit_app.h"
#import "uikit_ask.h"

/* ---- starting ---- */

@implementation BNApp
/* A press on a notification may be what starts the app. */
- (BOOL)application:(UIApplication *)app willFinishLaunchingWithOptions:(NSDictionary *)options {
    (void)app, (void)options;
    sys_notices_begin();
    return YES;
}
- (BOOL)application:(UIApplication *)app didFinishLaunchingWithOptions:(NSDictionary *)options {
    (void)app;
    if (options.count) {
        NSMutableData *o = sys_event(BN_TELL_STARTED_BY, @"");
        sys_put_text(o, sys_json(options));
        sys_tell(o);
    }
    return YES;
}
@end

NSString *bn_delegate(void) {
    NSBundle *b = NSBundle.mainBundle;
    NSString *own = [b objectForInfoDictionaryKey:@"BNAppDelegate"];
    if ([own isKindOfClass:[NSString class]] && own.length) return own;
    NSArray *modes = [b objectForInfoDictionaryKey:@"UIBackgroundModes"];
    NSNumber *takes = [b objectForInfoDictionaryKey:@"BNRemoteNotifications"];
    BOOL push = ([modes isKindOfClass:[NSArray class]] && [modes containsObject:@"remote-notification"]) || ([takes isKindOfClass:[NSNumber class]] && takes.boolValue);
    return NSStringFromClass(push ? [BNPushApp class] : [BNApp class]);
}

/* ---- links, files and other devices ---- */

/* iOS puts a copy of a file for the app into the folder Inbox among its documents, and never empties it. */
static BOOL is_in_inbox(NSURL *u) {
    NSString *documents = NSSearchPathForDirectoriesInDomains(NSDocumentDirectory, NSUserDomainMask, YES).firstObject;
    return [[u.URLByDeletingLastPathComponent.path stringByResolvingSymlinksInPath] isEqual:[[documents stringByAppendingPathComponent:@"Inbox"] stringByResolvingSymlinksInPath]];
}

static void tell_opened(uint8_t kind, NSString *what) {
    if (!what.length) return;
    NSMutableData *o = sys_event(kind, @"");
    sys_put_text(o, what);
    sys_tell(o);
}

void bn_opened(NSSet<UIOpenURLContext *> *what) {
    for (UIOpenURLContext *c in what) {
        NSURL *u = c.URL;
        if (!u.isFileURL) { tell_opened(BN_TELL_LINK, u.absoluteString); continue; }
        /* A file of another app can be read only for now, so the app gets a copy. */
        dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
            BOOL lent = [u startAccessingSecurityScopedResource];
            NSURL *kept = sys_keep(u, u.lastPathComponent, is_in_inbox(u));
            if (lent) [u stopAccessingSecurityScopedResource];
            if (kept) tell_opened(BN_TELL_OPEN, kept.path); else NSLog(@"“%@” was to be opened and cannot be read", u.lastPathComponent);
        });
    }
}

void bn_continues(NSUserActivity *activity) { tell_opened(BN_TELL_LINK, sys_continued(activity)); }

/* ---- what servers send ---- */

static NSMutableArray<NSString *> *asked; /* the requests that wait for a token */
static NSString *latest;                  /* the one that hears of another token later, or nil */
static NSString *token_known;

static void answer_all(void (^how)(NSString *tag)) {
    NSArray<NSString *> *all = asked;
    asked = nil;
    for (NSString *tag in all) how(tag);
}

/* The system waits for the app to have done what a server asked for, and thinks ill of one that says nothing for
 * thirty seconds. */
static const double PATIENCE = 25;
static NSMutableDictionary<NSString *, void (^)(UIBackgroundFetchResult)> *work;

static BOOL work_done(NSString *tag, UIBackgroundFetchResult result) {
    void (^done)(UIBackgroundFetchResult) = work[tag];
    [work removeObjectForKey:tag];
    if (done) done(result);
    return done != nil;
}

@implementation BNPushApp
- (void)application:(UIApplication *)app didRegisterForRemoteNotificationsWithDeviceToken:(NSData *)token {
    (void)app;
    NSMutableString *digits = [NSMutableString string];
    for (NSUInteger i = 0; i < token.length; i++) [digits appendFormat:@"%02x", ((const uint8_t *)token.bytes)[i]];
    /* Other code may have asked the system for it as well, which is no news. */
    if (!asked.count && latest && ![digits isEqual:token_known]) asked = [NSMutableArray arrayWithObject:latest];
    token_known = digits;
    answer_all(^(NSString *tag) {
        NSMutableData *o = sys_event(BN_TELL_PUSH_READY, tag);
        sys_put_text(o, digits);
        sys_tell(o);
    });
}
- (void)application:(UIApplication *)app didFailToRegisterForRemoteNotificationsWithError:(NSError *)error {
    (void)app;
    answer_all(^(NSString *tag) { sys_failed_with(tag, error); });
}
- (void)application:(UIApplication *)app didReceiveRemoteNotification:(NSDictionary *)info fetchCompletionHandler:(void (^)(UIBackgroundFetchResult))done {
    (void)app;
    static uint32_t count;
    NSString *tag = [NSString stringWithFormat:@"push-%u", ++count];
    if (!work) work = [NSMutableDictionary dictionary];
    work[tag] = done;
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(PATIENCE * NSEC_PER_SEC)), dispatch_get_main_queue(), ^{ work_done(tag, UIBackgroundFetchResultNoData); });
    NSMutableData *o = sys_event(BN_TELL_PUSHED, tag);
    sys_put_u8(o, BN_PUSH_WORK);
    sys_put_text(o, @"");
    sys_put_text(o, @"");
    sys_put_text(o, sys_json(info));
    sys_tell(o);
}
@end

void sys_push(uint8_t kind, NSString *tag, In *in) {
    UIApplication *app = UIApplication.sharedApplication;
    if (kind == BN_ASK_PUSH_DONE) {
        uint8_t how = sys_u8(in);
        if (work_done(tag, how == 1 ? UIBackgroundFetchResultNewData : how == 2 ? UIBackgroundFetchResultFailed : UIBackgroundFetchResultNoData)) sys_done(tag);
        else sys_failed(tag, BN_NO_MISSING, @"no work of this name waits, or it took too long");
        return;
    }
    if (!sys_u8(in)) {
        answer_all(^(NSString *other) { sys_failed(other, BN_NO_WITHDRAWN, @"the app no longer wants it"); });
        [app unregisterForRemoteNotifications];
        latest = nil;
        sys_done(tag);
        return;
    }
    if (![app.delegate respondsToSelector:@selector(application:didRegisterForRemoteNotificationsWithDeviceToken:)]) {
        sys_failed(tag, BN_NO_UNAVAILABLE, @"the package of the app does not say that it takes remote notifications: see mobile/ios/README.md");
        return;
    }
    if (!asked) asked = [NSMutableArray array];
    [asked addObject:tag];
    latest = tag;
    [app registerForRemoteNotifications];
}

/* The device goes on taking them, as another start of the app expects. */
void sys_push_stop(void) {
    asked = nil;
    latest = nil;
    for (NSString *tag in work.allKeys) work_done(tag, UIBackgroundFetchResultNoData);
}
