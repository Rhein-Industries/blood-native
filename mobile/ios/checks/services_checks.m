#import "imitation.h"
#import <UserNotifications/UserNotifications.h>
#import <MediaPlayer/MediaPlayer.h>
#import "../uikit_controller.h"
#import "../uikit_ask.h"
#import "../uikit_app.h"
static int checks, bad;
#define CHECK(...)                                                                                                                                                                 \
    do {                                                                                                                                                                           \
        checks++;                                                                                                                                                                  \
        if (!(__VA_ARGS__)) {                                                                                                                                                      \
            bad++;                                                                                                                                                                 \
            printf("FAILED line %d: %s\n   app: %s\n   log: %s\n", __LINE__, #__VA_ARGS__, newest(0).UTF8String,                                                                   \
                   [[fake_log subarrayWithRange:NSMakeRange(fake_log.count > 4 ? fake_log.count - 4 : 0, MIN(4, fake_log.count))] componentsJoinedByString:@" | "].UTF8String);    \
        }                                                                                                                                                                          \
    } while (0)
void bn_sys_ask(const uint8_t *bytes, size_t len);
size_t bn_posted(void);
void bn_read_post(uint8_t *out, size_t cap);
static void texts(BNView *v, NSMutableArray *out) {
    if (v->text) [out addObject:v->text->plain];
    for (BNView *c in bn_children(v)) texts(c, out);
}
static NSArray<NSString *> *all_texts(void) {
    NSMutableArray *a = [NSMutableArray array];
    texts(bn_stage, a);
    return a;
}
/* What the app heard, the latest first. */
static NSString *newest(NSUInteger n) {
    NSArray *a = all_texts();
    NSUInteger i = [a indexOfObjectPassingTest:^BOOL(NSString *s, NSUInteger k, BOOL *stop) {
        (void)k, (void)stop;
        return [s hasPrefix:@"Phone "] || [s hasPrefix:@"Device.Phone"] || [s hasPrefix:@"Device.Tablet"] || [s hasPrefix:@"Tablet "];
    }];
    return i != NSNotFound && i + 1 + n < a.count ? a[i + 1 + n] : @"";
}
static BOOL heard(NSString *s) {
    for (NSUInteger i = 0; i < 40; i++)
        if ([newest(i) containsString:s]) return YES;
    return NO;
}
static BNView *button_in(BNView *v, NSString *s) {
    if (v->kind == BN_KIND_CONTROL && [v->inner isKindOfClass:[UIButton class]] && [((UIButton *)v->inner).configuration.title isEqual:s]) return v;
    for (BNView *c in bn_children(v)) {
        BNView *f = button_in(c, s);
        if (f) return f;
    }
    return nil;
}
static void press(NSString *s) {
    [fake_log removeAllObjects];
    BNView *v = button_in(bn_stage, s);
    if (!v) {
        printf("no button %s\n", s.UTF8String);
        bad++;
        return;
    }
    [(UIControl *)v->inner performSelector:@selector(fakeTap)];
    fake_wait(0.12);
}
static BOOL logged(NSString *s) {
    for (NSString *l in fake_log)
        if ([l containsString:s]) return YES;
    return NO;
}
/* Until it was heard, for the app has much to work off after some of this. */
static BOOL heard_soon(NSString *s) {
    for (int i = 0; i < 2000 && !heard(s); i++) fake_wait(0.01);
    return heard(s);
}
static void hand(NSData *d) {
    [fake_log removeAllObjects];
    bn_sys_ask(d.bytes, d.length);
    fake_wait(0.08);
}
/* What an update of the app has for `cx.language`. */
static BOOL speak_in(NSString *tag) {
    NSMutableData *o = [NSMutableData data], *op = [NSMutableData data];
    sys_put_u8(op, 0);
    sys_put_text(op, tag);
    sys_put_u32(o, BN_WIRE_VERSION);
    sys_put_u8(o, BN_OP_LANGUAGE);
    sys_put_bytes(o, op);
    sys_put_u8(o, BN_OP_END);
    return bn_apply(o.bytes, o.length) != 0;
}
#define ask sys_event
/* What came with iOS 26 and 27.1. */
static int folded;
static double corner;
static BOOL waits;
static void (^hinge)(id, id);
static void (^moved)(id);
@interface UIViewLayoutRegion : NSObject
@end
@implementation UIViewLayoutRegion
+ (id)safeAreaLayoutRegionWithCornerAdaptation:(NSInteger)a {
    return a == 1 ? [self new] : nil;
}
@end
@interface UIViewReservedRegionKind : NSObject
@end
@implementation UIViewReservedRegionKind
+ (id)occlusionRegionKind {
    return @"camera";
}
+ (id)divisionRegionKind {
    return @"fold";
}
@end
@interface FakeRegion : NSObject
@property CGRect frame;
@end
@implementation FakeRegion
@end
@interface UIHingeInteraction : NSObject <UIInteraction>
@end
@implementation UIHingeInteraction
- (instancetype)initWithUpdateHandler:(void (^)(id, id))h {
    hinge = [h copy];
    return [super init];
}
@end
@implementation UIView (Newer)
- (UIEdgeInsets)edgeInsetsForLayoutRegion:(id)r {
    (void)r;
    UIEdgeInsets e = self.safeAreaInsets;
    e.left += 9 + corner;
    e.right += 9;
    return e;
}
- (NSArray *)reservedRegionsOfKind:(id)k {
    if ([k isEqual:@"camera"]) return @[];
    NSMutableArray *a = [NSMutableArray array];
    for (int i = 0; i < folded; i++) {
        FakeRegion *r = [FakeRegion new];
        r.frame = CGRectMake(0, 400, 390, 20);
        [a addObject:r];
    }
    return a;
}
@end
__attribute__((constructor)) static void before(void) {
    @autoreleasepool {
        fake_plist = @{@"UIBackgroundModes" : @[ @"remote-notification" ], @"NSUserActivityTypes" : @[ @"org.example.services.url" ]};
        fake_launch = @{@"remote" : @{@"aps" : @{@"badge" : @3}, @"yes" : @YES}, @"url" : [NSURL URLWithString:@"notes://x"]};
    }
}

void fake_play(void) {
    /* A press that started the app, before there is a scene. */
    fake_notice(@"press", @"start", @"", @{@"chat" : @"42"}, UNNotificationDefaultActionIdentifier);
    NSString *file = [NSTemporaryDirectory() stringByAppendingPathComponent:@"a note.txt"];
    [@"hello" writeToFile:file atomically:YES encoding:NSUTF8StringEncoding error:NULL];
    id<UIWindowSceneDelegate> scene = [NSClassFromString(@"BNScene") new];
    UIWindowScene *ws = [UIWindowScene new];
    UISceneSession *session = [UISceneSession new];
    UISceneConnectionOptions *o = [UISceneConnectionOptions new];
    NSUserActivity *web = [[NSUserActivity alloc] initWithActivityType:NSUserActivityTypeBrowsingWeb];
    web.webpageURL = [NSURL URLWithString:@"https://example.com/list/7"];
    fake_scene_with(o, @[ fake_url(@"notes://today") ], @[ web ]);
    [scene scene:ws willConnectToSession:session options:o];
    fake_wait(0.5);
    printf("%s\n", [[all_texts() componentsJoinedByString:@"\n"] UTF8String]);
    CHECK(heard(@"StartedBy"));
    CHECK(heard(@"badge"));
    CHECK(heard(@"\\\"yes\\\":true") || heard(@"\"yes\":true"));
    CHECK(heard(@"url\\\":null") || heard(@"url\":null"));
    CHECK(heard(@"Pressed start {\"chat\":\"42\"}"));
    CHECK(heard(@"link notes://today"));
    CHECK(heard(@"link https://example.com/list/7"));
    fake_picture([NSString stringWithFormat:@"%s/services.png", getenv("OUT")].UTF8String);
    [scene scene:ws openURLContexts:[NSSet setWithObject:fake_url([NSURL fileURLWithPath:file].absoluteString)]];
    fake_wait(0.1);
    CHECK([newest(0) hasPrefix:@"open "] && [newest(0) hasSuffix:@"/a note.txt"] && ![newest(0) containsString:[NSString stringWithFormat:@"open %@", file]]);
    CHECK([[NSString stringWithContentsOfFile:[newest(0) substringFromIndex:5] encoding:NSUTF8StringEncoding error:NULL] isEqual:@"hello"]);
    NSUserActivity *own = [[NSUserActivity alloc] initWithActivityType:@"org.example.services.url"];
    own.userInfo = @{@"url" : @"notes://9"};
    [scene scene:ws continueUserActivity:own];
    fake_wait(0.05);
    CHECK([newest(0) isEqual:@"link notes://9"]);
    NSUserActivity *state = [[NSUserActivity alloc] initWithActivityType:@"org.example.services.state"];
    [scene scene:ws continueUserActivity:state];
    fake_wait(0.05);
    CHECK([newest(0) isEqual:@"link notes://9"]);

    /* alerts */
    press(@"Message");
    CHECK(logged(@"show UIAlertController"));
    fake_choose(@"OK");
    fake_wait(0.05);
    CHECK([newest(0) containsString:@"\"message\", button: Option.None"] || [newest(0) containsString:@"button: None"] || [newest(0) containsString:@"message"]);
    printf("%s\n", newest(0).UTF8String);
    press(@"Delete");
    UIAlertController *a = (id)fake_top();
    CHECK(a.preferredStyle == UIAlertControllerStyleActionSheet && a.actions.count == 2 && a.actions[0].style == UIAlertActionStyleDestructive &&
          a.actions[1].style == UIAlertActionStyleCancel && !a.popoverPresentationController.sourceView);
    a = nil;
    fake_choose(@"Delete");
    fake_wait(0.05);
    printf("%s\n", newest(0).UTF8String);
    CHECK([newest(0) containsString:@"delete"] && [newest(0) containsString:@"0"]);
    press(@"Name");
    a = (id)fake_top();
    CHECK(a.preferredAction == a.actions[1] && a.textFields.count == 1 && [a.textFields[0].placeholder isEqual:@"Name"]);
    CHECK(a.actions[0].enabled && !a.actions[1].enabled);
    a.textFields[0].text = @"Ann";
    [NSNotificationCenter.defaultCenter postNotificationName:UITextFieldTextDidChangeNotification object:a.textFields[0]];
    CHECK(a.actions[1].enabled);
    a = nil;
    fake_choose(@"OK");
    fake_wait(0.05);
    printf("%s\n", newest(0).UTF8String);
    CHECK([newest(0) containsString:@"Ann"]);
    /* One that the system takes away is answered all the same, and only once. */
    press(@"Name");
    NSString *was = newest(0);
    fake_drop_top();
    fake_wait(0.1);
    printf("%s\n", newest(0).UTF8String);
    CHECK(![newest(0) isEqual:was] && [newest(0) containsString:@"None"]);
    CHECK([newest(1) isEqual:was]);
    /* On an iPad the actions point at something, and there is a way out. */
    fake.idiom = 1;
    NSMutableData *d = ask(BN_ASK_ALERT, @"pad");
    sys_put_text(d, @"");
    sys_put_text(d, @"");
    sys_put_texts(d, @[ @"Copy" ]);
    sys_put_u32(d, BN_SYS_NONE);
    sys_put_u32(d, BN_SYS_NONE);
    sys_put_u8(d, 0);
    sys_put_u32(d, BN_SYS_NONE);
    sys_put_u8(d, 1);
    sys_put_u8(d, 1);
    for (int i = 1; i < 5; i++) sys_put_f64(d, i * 10);
    hand(d);
    a = (id)fake_top();
    CHECK(a.actions.count == 2 && a.actions[1].style == UIAlertActionStyleCancel);
    CHECK(a.popoverPresentationController.sourceView == bn_stage && CGRectEqualToRect(a.popoverPresentationController.sourceRect, CGRectMake(10, 20, 30, 40)) &&
          a.popoverPresentationController.permittedArrowDirections == UIPopoverArrowDirectionAny);
    a = nil;
    fake_choose(@"Cancel");
    fake_wait(0.05);
    CHECK([newest(0) containsString:@"pad"] && [newest(0) containsString:@"None"]);
    press(@"Delete");
    a = (id)fake_top();
    CHECK(CGRectEqualToRect(a.popoverPresentationController.sourceRect, CGRectMake(195, 844, 0, 0)) && !a.popoverPresentationController.permittedArrowDirections);
    a = nil;
    fake_choose(@"Keep");
    fake_wait(0.05);
    fake.idiom = 0;
    /* two at once: over each other */
    press(@"Message");
    press(@"Name");
    CHECK([fake_top() isKindOfClass:[UIAlertController class]] && ((UIAlertController *)fake_top()).textFields.count == 1);
    fake_choose(@"Cancel");
    fake_choose(@"OK");
    fake_wait(0.05);

    press(@"Message");
    fake_moving = YES;
    press(@"Name");
    CHECK(((UIAlertController *)fake_top()).textFields.count == 0);
    CHECK(fake_moved != nil);
    fake_moving = NO;
    if (fake_moved) fake_moved(nil);
    fake_wait(0.05);
    CHECK(((UIAlertController *)fake_top()).textFields.count == 1);
    fake_choose(@"Cancel");
    fake_choose(@"OK");
    fake_wait(0.05);
    {
        UIViewController *root = fake_window.rootViewController;
        UIView *up = bn_stage.superview;
        [bn_stage removeFromSuperview];
        fake_wait(0.05);
        hand(ask(BN_ASK_ALERT, @"nowhere"));
        [up addSubview:bn_stage];
        fake_wait(0.1);
        (void)root;
        int n = 0;
        for (NSUInteger i = 0; i < 40; i++) n += [newest(i) containsString:@"nowhere"];
        CHECK(n == 1 && heard(@"nowhere failed (missing)"));
    }
    /* sharing, links */
    press(@"Share");
    fake_answer(YES);
    fake_wait(0.05);
    CHECK(logged(@"share 2: Look at this about For you"));
    CHECK([newest(0) containsString:@"shared: true"] && [newest(0) containsString:@"Message"]);
    press(@"Share");
    was = newest(1);
    fake_answer(NO);
    fake_wait(0.05);
    CHECK([newest(0) containsString:@"shared: false"] && [newest(1) containsString:@"shared: true"]);
    press(@"Web page");
    CHECK(logged(@"open https://example.com/") && [newest(0) containsString:@"Done"]);
    d = ask(BN_ASK_OPEN_URL, @"nobody");
    sys_put_text(d, @"nobody://x");
    hand(d);
    CHECK([newest(0) containsString:@"nobody failed (missing)"]);
    press(@"Settings");
    CHECK(logged(@"open app-settings:"));

    /* photos */
    fake_picks = 1;
    press(@"Photo");
    CHECK(logged(@"show PHPicker"));
    fake_answer(YES);
    fake_wait(0.15);
    printf("%s\n", newest(0).UTF8String);
    CHECK(logged(@"photos limit 1 mode 2 ordered 0") && [newest(0) containsString:@"IMG_0.png"] && [newest(0) containsString:@"40"]);
    fake_picks = 5;
    press(@"Photos");
    fake_answer(YES);
    fake_wait(0.2);
    printf("%s\n", newest(0).UTF8String);
    CHECK(logged(@"photos limit 5 mode 1 ordered 1"));
    CHECK([newest(0) componentsSeparatedByString:@"Picture {"].count == 4);
    CHECK([newest(0) containsString:@"width: 3000, height: 4000"] && [newest(0) containsString:@"given.heic"] && [newest(0) containsString:@"image/heic"]);
    press(@"Photo");
    fake_picks = 2;
    fake_answer(YES);
    fake_wait(0.15);
    CHECK([newest(0) containsString:@"width: 1200, height: 1600"]);
    {
        NSString *p = [[newest(0) componentsSeparatedByString:@"path: "].lastObject componentsSeparatedByString:@", name"][0];
        NSString *in = [NSString stringWithContentsOfFile:p encoding:NSUTF8StringEncoding error:NULL];
        printf("%s: %s\n", p.UTF8String, in.UTF8String);
        CHECK([in isEqual:@"image public.jpeg 1200 1600 1 quality 0.8"]);
    }
    press(@"Photo");
    fake_answer(NO);
    fake_wait(0.1);
    CHECK([newest(0) containsString:@"pictures: []"]);
    press(@"Photo");
    was = newest(0);
    fake_drop_top();
    fake_wait(0.1);
    CHECK([newest(0) containsString:@"pictures: []"]);
    /* documents */
    fake_picks = 2;
    press(@"Document");
    fake_answer(YES);
    fake_wait(0.05);
    CHECK(logged(@"documents public.data copy 1 several 1"));
    CHECK([newest(0) containsString:@"/inbox/1.txt"]);
    fake_picks = 1;
    press(@"Folder");
    fake_answer(YES);
    fake_wait(0.05);
    CHECK(logged(@"documents public.folder copy 0 several 0") && logged(@"look into 0.txt"));
    press(@"Text file");
    fake_answer(NO);
    fake_wait(0.05);
    CHECK(logged(@"documents public.plain-text net.daringfireball.markdown copy 1 several 0") && [newest(0) containsString:@"paths: []"]);
    CHECK(![newest(1) containsString:@"paths: []"]);
    d = ask(BN_ASK_SAVE, @"save");
    hand(d);
    CHECK([newest(0) containsString:@"save failed (unavailable)"]);

    /* the clipboard */
    UIPasteboard *b = UIPasteboard.generalPasteboard;
    press(@"Copy");
    CHECK([b.string isEqual:@"bread"] && b.items.count == 1 && b.items[0].count == 2);
    press(@"Has text");
    CHECK([newest(0) containsString:@"has: true"]);
    press(@"Has picture");
    CHECK([newest(0) containsString:@"has: false"]);
    press(@"Paste");
    printf("%s\n", newest(0).UTF8String);
    CHECK([newest(0) containsString:@"bread"] && [newest(0) containsString:@"<b>bread</b>"]);
    fake_no_paste = YES;
    press(@"Paste");
    CHECK([newest(0) containsString:@"paste failed (denied)"]);
    fake_no_paste = NO;
    b.items = @[ @{
        @"com.apple.webarchive" : [NSPropertyListSerialization dataWithPropertyList:@{
            @"WebMainResource" : @{@"WebResourceData" : [@"<i>x</i>" dataUsingEncoding:NSUTF8StringEncoding], @"WebResourceTextEncodingName" : @"UTF-8"}
        }
                                                                             format:NSPropertyListXMLFormat_v1_0
                                                                            options:0
                                                                              error:NULL]
    } ];
    press(@"Paste");
    CHECK([newest(0) containsString:@"<i>x</i>"]);
    b.items = @[];
    press(@"Paste");
    CHECK([newest(0) containsString:@"item: Option.None"] || [newest(0) containsString:@"item: None"]);
    press(@"Paste picture");
    CHECK([newest(0) containsString:@"no picture"]);
    static const uint8_t png[] = "\x89PNG\r\n\x1a\n\0\0\0\rIHDR\0\0\0\2\0\0\0\3";
    b.items = @[ @{@"public.png" : [NSData dataWithBytes:png length:24]} ];
    press(@"Paste picture");
    CHECK([newest(0) containsString:@"a picture"]);
    b.items = @[ @{@"public.utf8-plain-text" : @"no file"} ];
    press(@"Paste files");
    CHECK([newest(0) containsString:@"paths: []"]);
    d = ask(BN_ASK_COPY_FILES, @"files");
    sys_put_texts(d, @[ file ]);
    hand(d);
    CHECK([newest(0) containsString:@"Done"] && b.itemProviders.count == 1);
    press(@"Paste files");
    printf("%s\n", newest(0).UTF8String);
    CHECK([newest(0) containsString:@"/a note.txt"]);
    d = ask(BN_ASK_COPY_FILES, @"files");
    sys_put_texts(d, @[ @"/nowhere" ]);
    hand(d);
    CHECK([newest(0) containsString:@"files failed (missing)"]);
    d = ask(BN_ASK_COPY_DATA, @"data");
    sys_put_u32(d, 2);
    sys_put_text(d, @"application/x-cards");
    sys_put_bytes(d, [NSData dataWithBytes:"\1\2" length:2]);
    sys_put_text(d, @"text/plain");
    sys_put_bytes(d, [@"two" dataUsingEncoding:NSUTF8StringEncoding]);
    hand(d);
    CHECK([b.string isEqual:@"two"]);
    d = ask(BN_ASK_PASTE_DATA, @"data");
    sys_put_text(d, @"application/x-cards");
    hand(d);
    printf("%s\n", newest(0).UTF8String);
    CHECK([newest(0) containsString:@"[1, 2]"]);
    d = ask(BN_ASK_PASTE_DATA, @"data");
    sys_put_text(d, @"application/pdf");
    hand(d);
    CHECK([newest(0) containsString:@"None"]);

    /* notifications */
    press(@"Show");
    CHECK([newest(0) containsString:@"bread failed (denied)"]);
    press(@"Allow");
    CHECK([newest(0) containsString:@"Granted"]);
    press(@"Show");
    CHECK(logged(@"notify bread Bread sound usual after 0") && [newest(0) containsString:@"Done"]);
    press(@"In 5 seconds");
    printf("%s\n", [fake_log.lastObject UTF8String]);
    CHECK(logged(@"notify later Five seconds have passed sound usual after 5") || logged(@"after 4.9"));
    press(@"Badge");
    CHECK(logged(@"badge 3"));
    fake_notice(@"press", @"bread", @"", @{@"blood" : @YES}, @"got");
    fake_wait(0.05);
    CHECK([newest(0) containsString:@"NoticePressed"] && [newest(0) containsString:@"got"]);
    fake_notice(@"press", @"bread", @"", @{@"blood" : @YES}, UNNotificationDismissActionIdentifier);
    fake_wait(0.05);
    CHECK([newest(0) containsString:@"NoticeClosed"]);
    /* those of others */
    fake_notice(@"front", @"o1", @"ann", @{@"aps" : @{@"alert" : @"Hi"}, @"when" : NSDate.date}, nil);
    fake_wait(0.05);
    printf("%s\n", newest(0).UTF8String);
    CHECK([newest(0) hasPrefix:@"PushMoment.Arrived o1"] || [newest(0) hasPrefix:@"Arrived o1"]);
    CHECK(fake_shown_as() == 27);
    CHECK([newest(0) containsString:@"\"when\":null"]);
    d = ask(BN_ASK_IN_FRONT, @"q");
    sys_put_text(d, @"ann");
    sys_put_u8(d, 1);
    sys_put_u8(d, BN_SHOW_LIST | BN_SHOW_BADGE);
    hand(d);
    CHECK([newest(0) containsString:@"Done"]);
    fake_notice(@"front", @"o2", @"ann", @{}, nil);
    CHECK(fake_shown_as() == 9);
    fake_notice(@"front", @"o3", @"bob", @{}, nil);
    CHECK(fake_shown_as() == 27);
    d = ask(BN_ASK_IN_FRONT, @"q");
    sys_put_text(d, @"");
    sys_put_u8(d, 1);
    sys_put_u8(d, 0);
    hand(d);
    fake_notice(@"front", @"o4", @"bob", @{}, nil);
    CHECK(fake_shown_as() == 0);
    fake_notice(@"front", @"own", @"", @{@"blood" : @YES}, nil);
    CHECK(fake_shown_as() == 27);
    d = ask(BN_ASK_IN_FRONT, @"q");
    sys_put_text(d, @"ann");
    sys_put_u8(d, 0);
    hand(d);
    fake_notice(@"front", @"o5", @"ann", @{}, nil);
    CHECK(fake_shown_as() == 0);
    fake_wait(0.05);
    was = newest(0);
    fake_notice(@"press", @"o5", @"ann", @{}, UNNotificationDismissActionIdentifier);
    fake_wait(0.05);
    CHECK([newest(0) isEqual:was]);
    d = ask(BN_ASK_WITHDRAW_THREAD, @"t");
    sys_put_text(d, @"ann");
    hand(d);
    CHECK(logged(@"took back o1") && logged(@"took back o2") && logged(@"took back o5") && !logged(@"took back o3") && !logged(@"bread"));
    press(@"Clear");
    CHECK(logged(@"badge 0") && logged(@"took back bread") && logged(@"no longer later") && !logged(@"took back o3"));
    /* from a server */
    press(@"Push");
    fake_wait(0.05);
    CHECK(logged(@"register") && [newest(0) containsString:@"00ab10"]);
    fake_no_push = YES;
    press(@"Push");
    fake_wait(0.05);
    CHECK([newest(0) containsString:@"push failed"] && [newest(0) containsString:@"simulator"]);
    fake_no_push = NO;
    d = ask(BN_ASK_PUSH, @"push");
    sys_put_u8(d, 0);
    hand(d);
    CHECK(logged(@"unregister") && [newest(0) containsString:@"Done"]);
    __block int fetched = -1, times = 0;
    UIApplication *app = UIApplication.sharedApplication;
    [app.delegate application:app
        didReceiveRemoteNotification:@{
            @"aps" : @{@"content-available" : @1}
        }
        fetchCompletionHandler:^(UIBackgroundFetchResult r) {
            fetched = (int)r;
            times++;
        }];
    fake_wait(0.08);
    CHECK(fetched == UIBackgroundFetchResultNoData && times == 1);
    CHECK([newest(1) containsString:@"content-available"] && [newest(0) containsString:@"Done"]);
    d = ask(BN_ASK_PUSH_DONE, @"push-1");
    sys_put_u8(d, 1);
    hand(d);
    CHECK([newest(0) containsString:@"push-1 failed (missing)"] && times == 1);

    /* the player */
    press(@"Play");
    MPRemoteCommandCenter *m = MPRemoteCommandCenter.sharedCommandCenter;
    NSDictionary *now = MPNowPlayingInfoCenter.defaultCenter.nowPlayingInfo;
    CHECK([now[@"title"] isEqual:@"Solstice"] && [now[@"rate"] doubleValue] == 1 && !m.playCommand.enabled && m.pauseCommand.enabled && logged(@"sound playback") &&
          logged(@"remote on"));
    [m.pauseCommand performSelector:@selector(fake)];
    fake_wait(0.06);
    CHECK(heard(@"MediaPressed"));
    CHECK([MPNowPlayingInfoCenter.defaultCenter.nowPlayingInfo[@"rate"] doubleValue] == 0 && m.playCommand.enabled);
    d = ask(BN_ASK_MEDIA, @"m");
    sys_put_u8(d, 0);
    sys_put_u8(d, 0);
    sys_put_u8(d, 0);
    hand(d);
    CHECK(logged(@"remote off") && !MPNowPlayingInfoCenter.defaultCenter.nowPlayingInfo && !m.playCommand.enabled);
    /* the rest */
    press(@"Handoff");
    CHECK(logged(@"current NSUserActivityTypeBrowsingWeb https://example.com/list"));
    press(@"Stay awake");
    CHECK(app.idleTimerDisabled);
    press(@"Sleep");
    CHECK(!app.idleTimerDisabled);
    press(@"Announce");
    CHECK(logged(@"Three things to get"));
    d = ask(BN_ASK_TRAY, @"tray");
    hand(d);
    CHECK([newest(0) containsString:@"tray failed (unavailable)"]);
    d = ask(BN_ASK_TRASH, @"trash");
    hand(d);
    CHECK([newest(0) containsString:@"trash failed (unavailable)"]);
    /* requests cut short harm nobody */
    int before = checks;
    for (uint8_t k = 0; k < 60; k++)
        for (size_t n = 0; n < 12; n++) {
            if (k == BN_ASK_COPY) continue;
            uint8_t raw[12] = {k, 1, 0, 0, 0, 'x', 1, 0, 0, 0, 1, 1};
            bn_sys_ask(raw, n);
        }
    fake_wait(0.5);
    while (fake_top() != fake_window.rootViewController) fake_drop_top();
    fake_wait(0.1);
    (void)before;
    press(@"Has text");
    CHECK(heard_soon(@"has-text"));
    /* the words of VoiceOver follow the language that iOS has the app in */
    CHECK([[all_texts() componentsJoinedByString:@" "] containsString:@"0 reserved areas"]);
    folded = 1;
    hinge(nil, nil);
    fake_wait(0.05);
    CHECK([[all_texts() componentsJoinedByString:@" "] containsString:@"1 reserved areas"]);
    CHECK(bn_safe_area().left == 0);
    corner = 70;
    CHECK(bn_safe_area().left == 79 && bn_safe_area().right == 0);
    corner = 0;
    extern void (^fake_cellular)(CTCellularDataRestrictedState);
    fake_cellular(kCTCellularDataRestricted);
    fake_wait(0.05);
    CHECK([[all_texts() componentsJoinedByString:@" "] containsString:@"Wifi without cellular"]);
    BNView *box = button_in(bn_stage, @"Copy");
    BnAccess ac = {0};
    ac.checked = 2;
    ac.label = (BnStr){"L", 1};
    BNView *plain_view = bn_parent(box);
    bn_view_set_access(plain_view, ac);
    CHECK([plain_view.accessibilityValue isEqual:@"checked"]);
    fake_language = @"zh-Hant";
    CHECK([plain_view.accessibilityValue isEqual:@"\u5df2\u9078\u53d6"]);
    fake_language = @"ja";
    CHECK([plain_view.accessibilityValue isEqual:@"チェックあり"]);
    fake_language = @"fr";
    CHECK([plain_view.accessibilityValue isEqual:@"checked"]);
    /* and the one that the app chooses, until it goes back to the user's */
    CHECK(speak_in(@"ko-KR") && [plain_view.accessibilityValue isEqual:@"선택됨"]);
    bn_note_asked();
    CHECK(speak_in(@"ja") && [plain_view.accessibilityValue isEqual:@"チェックあり"]);
    /* an app that failed goes back to what it had asked for before */
    bn_asked_as_noted();
    CHECK([plain_view.accessibilityValue isEqual:@"선택됨"]);
    CHECK(speak_in(@"") && [plain_view.accessibilityValue isEqual:@"checked"]);
    /* the app takes a message box back, whatever it is doing */
#define box_of(tag, field, sel)                                                                                                                                                    \
    ({                                                                                                                                                                             \
        NSMutableData *b_ = ask(BN_ASK_ALERT, tag);                                                                                                                                \
        sys_put_text(b_, @"T");                                                                                                                                                    \
        sys_put_text(b_, @"");                                                                                                                                                     \
        sys_put_texts(b_, @[ @"No", @"Yes" ]);                                                                                                                                     \
        sys_put_u32(b_, 0);                                                                                                                                                        \
        sys_put_u32(b_, 1);                                                                                                                                                        \
        sys_put_u8(b_, field);                                                                                                                                                     \
        if (field) {                                                                                                                                                               \
            sys_put_text(b_, @"Ann");                                                                                                                                              \
            sys_put_text(b_, @"");                                                                                                                                                 \
            sys_put_u8(b_, 0);                                                                                                                                                     \
            sys_put_u8(b_, 0);                                                                                                                                                     \
        }                                                                                                                                                                          \
        sys_put_u32(b_, BN_SYS_NONE);                                                                                                                                              \
        sys_put_u8(b_, 0);                                                                                                                                                         \
        sys_put_u8(b_, 0);                                                                                                                                                         \
        sys_put_u8(b_, sel);                                                                                                                                                       \
        b_;                                                                                                                                                                        \
    })
    UIViewController *root = fake_window.rootViewController;
    hand(box_of(@"wait", 0, 0));
    CHECK(fake_top() != root);
    hand(ask(BN_ASK_CLOSE_ALERT, @"wait"));
    CHECK(fake_top() == root);
    CHECK([newest(0) containsString:@"Done"] && [newest(1) containsString:@"wait"] && [newest(1) containsString:@"None"]);
    hand(ask(BN_ASK_CLOSE_ALERT, @"wait"));
    CHECK([newest(0) containsString:@"wait failed (missing)"]);
    hand(box_of(@"wait", 0, 0));
    fake_choose(@"Yes");
    fake_wait(0.05);
    hand(ask(BN_ASK_CLOSE_ALERT, @"wait"));
    CHECK([newest(0) containsString:@"wait failed (missing)"]);
    /* while it is still on its way in */
    fake_slow = YES;
    hand(box_of(@"slow", 0, 0));
    hand(ask(BN_ASK_CLOSE_ALERT, @"slow"));
    CHECK(!logged(@"too early") && fake_top() != root);
    CHECK([newest(0) containsString:@"Done"]);
    fake_arrive();
    fake_slow = NO;
    CHECK(fake_top() == root);
    /* while it waits for another that moves, it never comes up */
    press(@"Message");
    fake_moving = YES;
    hand(box_of(@"late", 0, 0));
    hand(ask(BN_ASK_CLOSE_ALERT, @"late"));
    fake_moving = NO;
    if (fake_moved) fake_moved(nil);
    fake_wait(0.05);
    CHECK(((UIAlertController *)fake_top()).actions.count == 1);
    fake_choose(@"OK");
    fake_wait(0.05);
    CHECK(fake_top() == root);
    /* one that lies over it goes along and is answered, too */
    hand(box_of(@"under", 0, 0));
    hand(box_of(@"over", 0, 0));
    hand(ask(BN_ASK_CLOSE_ALERT, @"under"));
    fake_wait(0.05);
    CHECK(fake_top() == root && heard(@"tag: over"));
    /* what is in the field is selected, or added to */
    hand(box_of(@"field", 1, 1));
    {
        UITextField *f = ((UIAlertController *)fake_top()).textFields[0];
        CHECK([f offsetFromPosition:f.beginningOfDocument toPosition:f.selectedTextRange.start] == 0 && [f offsetFromPosition:f.beginningOfDocument
                                                                                                                   toPosition:f.selectedTextRange.end] == 3);
    }
    fake_choose(@"No");
    hand(box_of(@"field", 1, 0));
    {
        UITextField *f = ((UIAlertController *)fake_top()).textFields[0];
        CHECK([f offsetFromPosition:f.beginningOfDocument toPosition:f.selectedTextRange.start] == 3);
    }
    fake_choose(@"No");
    fake_wait(0.05);
    for (int i = 0; i < 300; i++) @autoreleasepool {
            hand(box_of(@"many", 0, 0));
            hand(ask(BN_ASK_CLOSE_ALERT, @"many"));
        }
    CHECK(fake_top() == root && [newest(0) containsString:@"Done"]);
    /* a sheet that the user pulls down is answered at once, though UIKit keeps it */
    press(@"Photo");
    fake_pull_down();
    fake_wait(0.05);
    CHECK([newest(0) containsString:@"pictures: []"]);
    press(@"Document");
    fake_pull_down();
    fake_wait(0.05);
    CHECK([newest(0) containsString:@"paths: []"]);
    /* a file in the app's own Inbox is moved, as nobody else empties that */
    {
        NSString *inbox = [NSSearchPathForDirectoriesInDomains(NSDocumentDirectory, NSUserDomainMask, YES).firstObject stringByAppendingPathComponent:@"Inbox"],
                 *sent = [inbox stringByAppendingPathComponent:@"sent.txt"];
        [NSFileManager.defaultManager createDirectoryAtPath:inbox withIntermediateDirectories:YES attributes:nil error:NULL];
        [@"hello" writeToFile:sent atomically:YES encoding:NSUTF8StringEncoding error:NULL];
        [scene scene:ws openURLContexts:[NSSet setWithObject:fake_url([NSURL fileURLWithPath:sent].absoluteString)]];
        fake_wait(0.1);
        CHECK([newest(0) hasPrefix:@"open "] && [newest(0) hasSuffix:@"/sent.txt"] && ![NSFileManager.defaultManager fileExistsAtPath:sent]);
        CHECK([NSFileManager.defaultManager fileExistsAtPath:[newest(0) substringFromIndex:5]] && [NSFileManager.defaultManager fileExistsAtPath:file]);
    }
    /* pages in other letters, and with bytes that are none */
    b.items = @[ @{
        @"com.apple.webarchive" : [NSPropertyListSerialization
            dataWithPropertyList:@{@"WebMainResource" : @{@"WebResourceData" : [NSData dataWithBytes:"caf\xe9" length:4], @"WebResourceTextEncodingName" : @"Windows-1252"}}
                          format:NSPropertyListXMLFormat_v1_0
                         options:0
                           error:NULL]
    } ];
    press(@"Paste");
    CHECK([newest(0) containsString:@"caf\u00e9"]);
    b.items = @[ @{@"public.html" : [NSData dataWithBytes:"<b>a\xff</b>" length:9]} ];
    press(@"Paste");
    CHECK([newest(0) containsString:@"<b>a\ufffd</b>"]);
    /* another token later is news, the same one is not */
    [fake_log removeAllObjects];
    press(@"Push");
    fake_wait(0.05);
    was = newest(0);
    [app.delegate application:app didRegisterForRemoteNotificationsWithDeviceToken:[NSData dataWithBytes:"\0\xab\x10" length:3]];
    fake_wait(0.05);
    NSUInteger lines = 0;
    for (NSUInteger i = 0; i < 40; i++) lines += [newest(i) isEqual:was];
    [app.delegate application:app didRegisterForRemoteNotificationsWithDeviceToken:[NSData dataWithBytes:"\7\7" length:2]];
    fake_wait(0.05);
    CHECK([newest(0) containsString:@"0707"] && [newest(0) containsString:@"push"]);
    CHECK([newest(1) isEqual:was]);
    (void)lines;
    d = ask(BN_ASK_PUSH, @"push");
    sys_put_u8(d, 0);
    hand(d);
    was = newest(0);
    [app.delegate application:app didRegisterForRemoteNotificationsWithDeviceToken:[NSData dataWithBytes:"\1" length:1]];
    fake_wait(0.05);
    CHECK([newest(0) isEqual:was]);
    /* how the screen may turn: once more is allowed again it stands as the device is held */
    [fake_log removeAllObjects];
    bn_set_orientations(BN_LANDSCAPE_LEFT);
    CHECK(logged(@"turns 8") && !logged(@"turn to"));
    fake.shown = UIInterfaceOrientationLandscapeRight;
    [fake_log removeAllObjects];
    bn_set_orientations(BN_LANDSCAPE_LEFT | BN_PORTRAIT);
    CHECK(logged(@"turn to 2"));
    fake.shown = UIInterfaceOrientationPortrait;
    bn_set_orientations(BN_LANDSCAPE_LEFT);
    fake.shown = UIInterfaceOrientationLandscapeRight;
    fake.held = UIDeviceOrientationFaceUp;
    [fake_log removeAllObjects];
    bn_set_orientations(BN_LANDSCAPE_LEFT | BN_PORTRAIT);
    CHECK(!logged(@"turn to"));
    bn_set_orientations(0);
    CHECK(logged(@"turn to 2") && logged(@"no more turns"));
    fake.held = UIDeviceOrientationPortrait;
    fake.shown = UIInterfaceOrientationPortrait;
    /* bytes that nobody made */
    srand(7);
    for (int i = 0; i < 6000; i++) @autoreleasepool {
            uint8_t raw[60];
            size_t n = (size_t)(rand() % 60);
            for (size_t k = 0; k < n; k++) raw[k] = (uint8_t)(rand() % 4 ? rand() % 4 : rand());
            if (n) raw[0] = (uint8_t)(rand() % 60);
            if (n && raw[0] == BN_ASK_COPY_FILES) continue;
            bn_sys_ask(raw, n);
            if (i % 200 == 0) {
                fake_wait(0.02);
                while (fake_top() != root) fake_drop_top();
            }
        }
    fake_wait(0.5);
    while (fake_top() != root) fake_drop_top();
    fake_wait(0.2);
    b.items = @[ @{@"public.utf8-plain-text" : @"x"} ];
    press(@"Has text");
    CHECK(heard_soon(@"tag: has-text, has: true"));
    /* an app that has ended leaves nothing behind, and hears nothing of the one before */
    press(@"Play");
    if (!logged(@"sound playback")) press(@"Play");
    press(@"Stay awake");
    press(@"Handoff");
    press(@"Push");
    press(@"Name");
    fetched = -1;
    [app.delegate application:app didReceiveRemoteNotification:@{} fetchCompletionHandler:^(UIBackgroundFetchResult r) { fetched = (int)r; }];
    [fake_log removeAllObjects];
    bn_quit();
    fake_wait(0.05);
    CHECK(fake_top() == root && !app.idleTimerDisabled && fetched >= 0);
    CHECK(!MPNowPlayingInfoCenter.defaultCenter.nowPlayingInfo && logged(@"sound active 0 1") && logged(@"sound solo") && logged(@"remote off"));
    {
        size_t left = 0;
        while (bn_posted()) {
            NSMutableData *p = [NSMutableData dataWithLength:bn_posted()];
            bn_read_post(p.mutableBytes, p.length);
            left += [[[NSString alloc] initWithData:p encoding:NSISOLatin1StringEncoding] containsString:@"name"];
        }
        CHECK(left == 0);
    }
    bn_set_active(YES);
    fake_wait(0.2);
    CHECK(button_in(bn_stage, @"Name") && !heard(@"has-text"));
    printf("%d checks, %d failed\n", checks, bad);
    if (bad) exit(1);
}
