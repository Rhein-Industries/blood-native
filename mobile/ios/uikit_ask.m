// Ported from nsh crates/nsh-platform-ios/src/system.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
/* Who answers what of the package `system`, and the small answers. Blood hands a request over in the middle of an
 * update; it is looked at in the next turn of the main loop, when the app is at rest. */
#import "uikit_ask.h"
#import <objc/runtime.h>
#include <math.h>

/* ---- answers ---- */

@implementation BNAnswer {
    NSMutableData *_otherwise; /* nil once the answer was given */
}
+ (instancetype)otherwise:(NSMutableData *)event {
    BNAnswer *a = [self new];
    a->_otherwise = event;
    return a;
}
- (BOOL)give:(NSMutableData *)event {
    @synchronized (self) {
        if (!_otherwise) return NO;
        _otherwise = nil;
    }
    sys_tell(event);
    return YES;
}
- (void)forget { @synchronized (self) { _otherwise = nil; } }
- (void)dealloc { if (_otherwise) sys_tell(_otherwise); }
@end

/* ---- showing ---- */

static UIViewController *top(void) {
    UIViewController *c = bn_stage.window.rootViewController;
    while (c.presentedViewController && !c.presentedViewController.isBeingDismissed) c = c.presentedViewController;
    return c;
}

static char leaving; /* on what is to go as soon as it can */

static void leave(UIViewController *c) {
    /* UIKit takes nothing away that is still coming up. */
    if (c.presentingViewController && !c.isBeingPresented && !c.isBeingDismissed) [c.presentingViewController dismissViewControllerAnimated:YES completion:nil];
}

void sys_dismiss(UIViewController *c) {
    if (!c) return;
    objc_setAssociatedObject(c, &leaving, @YES, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    leave(c);
}

/* Without a window to show it in `c` goes, and says itself that nothing was chosen. */
static void show(UIViewController *c, void (^then)(void)) {
    if (objc_getAssociatedObject(c, &leaving)) return;
    UIViewController *over = top();
    /* UIKit drops what is shown over something that moves. */
    if (over.isBeingPresented || over.presentedViewController.isBeingDismissed) {
        id<UIViewControllerTransitionCoordinator> moves = over.transitionCoordinator;
        BOOL waits = [moves animateAlongsideTransition:nil completion:^(id<UIViewControllerTransitionCoordinatorContext> x) {
            (void)x;
            dispatch_async(dispatch_get_main_queue(), ^{ show(c, then); });
        }];
        if (waits) return;
    }
    __weak UIViewController *shown = c;
    [over presentViewController:c animated:YES completion:^{
        if (then) then();
        if (shown && objc_getAssociatedObject(shown, &leaving)) leave(shown);
    }];
}

void sys_present(UIViewController *c, id with, void (^then)(void)) {
    static char kept;
    if (with) objc_setAssociatedObject(c, &kept, with, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    if ([with conformsToProtocol:@protocol(UIAdaptivePresentationControllerDelegate)]) c.presentationController.delegate = with;
    c.overrideUserInterfaceStyle = bn_appearance();
    show(c, then);
}

/* Not on an iPhone: with a source given iOS 26 draws a list of actions there as a bubble without its cancel button. */
void sys_point(UIViewController *c, CGRect at) {
    UIPopoverPresentationController *p = c.popoverPresentationController;
    if (!p || !bn_stage || UIDevice.currentDevice.userInterfaceIdiom == UIUserInterfaceIdiomPhone) return;
    CGRect all = bn_stage.bounds;
    BOOL free = CGRectIsNull(at);
    p.sourceView = bn_stage;
    p.sourceRect = free ? CGRectMake(CGRectGetMidX(all), CGRectGetMaxY(all), 0, 0) : at;
    p.permittedArrowDirections = free ? 0 : UIPopoverArrowDirectionAny;
}

CGRect sys_rect(In *in) {
    if (!sys_u8(in)) return CGRectNull;
    double x = sys_f64(in), y = sys_f64(in), w = sys_f64(in), h = sys_f64(in);
    return isfinite(x + y + w + h) ? CGRectMake(x, y, MAX(w, 1), MAX(h, 1)) : CGRectNull;
}

/* ---- files ---- */

NSURL *sys_keep(NSURL *from, NSString *name, BOOL move) {
    NSFileManager *files = NSFileManager.defaultManager;
    NSURL *folder = [NSURL fileURLWithPath:[NSTemporaryDirectory() stringByAppendingPathComponent:NSUUID.UUID.UUIDString] isDirectory:YES];
    /* A name that came from elsewhere is one part of a path, whatever it says. */
    NSString *safe = [name stringByReplacingOccurrencesOfString:@"/" withString:@":"];
    if (!safe.length || [safe isEqual:@"."] || [safe isEqual:@".."]) safe = @"file";
    NSURL *to = [folder URLByAppendingPathComponent:safe];
    if (![files createDirectoryAtURL:folder withIntermediateDirectories:YES attributes:nil error:NULL]) return nil;
    return (move ? [files moveItemAtURL:from toURL:to error:NULL] : [files copyItemAtURL:from toURL:to error:NULL]) ? to : nil;
}

void sys_tell_files(NSString *tag, NSArray<NSURL *> *files) {
    NSMutableArray<NSString *> *paths = [NSMutableArray array];
    for (NSURL *u in files) if (u.path) [paths addObject:u.path];
    NSMutableData *o = sys_event(BN_TELL_FILES, tag);
    sys_put_texts(o, paths);
    sys_tell(o);
}

/* ---- small ones ---- */

static void open_url(NSString *tag, NSString *address) {
    NSURL *u = [NSURL URLWithString:address];
    if (!u.scheme.length) { sys_failed(tag, BN_NO_INVALID, [NSString stringWithFormat:@"“%@” is not an address", address]); return; }
    [UIApplication.sharedApplication openURL:u options:@{} completionHandler:^(BOOL opened) {
        if (opened) sys_done(tag); else sys_failed(tag, BN_NO_MISSING, [NSString stringWithFormat:@"no app opens “%@”", address]);
    }];
}

/* iOS sleeps when its screen goes dark, so both that may be asked for come to the same. */
static NSMutableSet<NSString *> *why;
static void keep_awake(uint8_t kind, NSString *tag) {
    if (!why) why = [NSMutableSet set];
    if (kind == BN_ASK_KEEP_AWAKE) [why addObject:tag]; else [why removeObject:tag];
    UIApplication.sharedApplication.idleTimerDisabled = why.count > 0;
    sys_done(tag);
}

/* What the edit menu does, to whatever has the focus. */
static void perform(NSString *tag, NSString *role) {
    NSDictionary<NSString *, NSString *> *all = @{@"cut": @"cut:", @"copy": @"copy:", @"paste": @"paste:", @"selectAll": @"selectAll:"};
    if (!all[role]) sys_none(tag, @"such command");
    else if ([UIApplication.sharedApplication sendAction:NSSelectorFromString(all[role]) to:nil from:nil forEvent:nil]) sys_done(tag);
    else sys_failed(tag, BN_NO_MISSING, @"nothing here does that now");
}

static BOOL needs_window(uint8_t kind) { return kind == BN_ASK_OPEN || kind == BN_ASK_PICTURES || kind == BN_ASK_ALERT || kind == BN_ASK_SHARE; }

static void answer(uint8_t kind, NSString *tag, In *in) {
    if (needs_window(kind) && !top()) { sys_failed(tag, BN_NO_MISSING, @"there is no window"); return; }
    switch (kind) {
    case BN_ASK_OPEN: case BN_ASK_SAVE: sys_files(kind, tag, in); break;
    case BN_ASK_PICTURES: sys_pictures(tag, in); break;
    case BN_ASK_OPEN_URL: open_url(tag, sys_text(in)); break;
    case BN_ASK_ALERT: sys_alert(tag, in); break;
    case BN_ASK_CLOSE_ALERT: sys_alert_close(tag); break;
    case BN_ASK_COPY: case BN_ASK_COPY_IMAGE: case BN_ASK_COPY_FILES: case BN_ASK_COPY_DATA: case BN_ASK_PASTE: case BN_ASK_PASTE_IMAGE:
    case BN_ASK_PASTE_FILES: case BN_ASK_PASTE_DATA: case BN_ASK_HAS_TEXT: case BN_ASK_HAS_IMAGE: sys_clipboard(kind, tag, in); break;
    case BN_ASK_NOTIFY: case BN_ASK_WITHDRAW: case BN_ASK_WITHDRAW_ALL: case BN_ASK_MAY_NOTIFY: case BN_ASK_BADGE: case BN_ASK_IN_FRONT:
    case BN_ASK_WITHDRAW_THREAD: sys_notices(kind, tag, in); break;
    case BN_ASK_PUSH: case BN_ASK_PUSH_DONE: sys_push(kind, tag, in); break;
    case BN_ASK_KEEP_AWAKE: case BN_ASK_LET_SLEEP: keep_awake(kind, tag); break;
    case BN_ASK_MEDIA: sys_media(tag, in); break;
    case BN_ASK_SHARE: sys_share(tag, in); break;
    case BN_ASK_HANDOFF: sys_handoff(tag, in); break;
    case BN_ASK_PERFORM: perform(tag, sys_text(in)); break;
    case BN_ASK_OPEN_PATH: case BN_ASK_REVEAL: case BN_ASK_TRASH: sys_failed(tag, BN_NO_UNAVAILABLE, @"iOS has no file manager for the files of an app: share them instead"); break;
    default: sys_failed(tag, BN_NO_UNAVAILABLE, @"iOS has no such thing"); break;
    }
}

void bn_sys_ask(const uint8_t *bytes, size_t len) {
    NSData *all = [NSData dataWithBytes:bytes length:len];
    dispatch_async(dispatch_get_main_queue(), ^{
        In in = {all.bytes, (const uint8_t *)all.bytes + all.length};
        uint8_t kind = sys_u8(&in);
        NSString *tag = sys_text(&in);
        /* What goes wrong ends the request and not the app. */
        @try { answer(kind, tag, &in); }
        @catch (NSException *x) { sys_failed(tag, BN_NO_BROKEN, x.reason ?: x.name); }
    });
}

/* The app has ended itself, but its program goes on and may start it anew. Nothing of the one before goes on or
 * answers the next. */
void bn_sys_stop(void) {
    sys_alert_stop();
    sys_push_stop();
    sys_media_stop();
    sys_handoff_stop();
    [why removeAllObjects];
    UIApplication.sharedApplication.idleTimerDisabled = NO;
}
