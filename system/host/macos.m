// Ported from nsh crates/nsh-platform-macos/src/{app,window,chrome}.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
/* Bytes, starting once, what opens the app, and who answers what. */
#import "macos.h"
#include <fcntl.h>
#include <math.h>
#include <sys/file.h>
#include <unistd.h>

#if !__has_feature(objc_arc)
#error "compile the package `system` with -fobjc-arc"
#endif

NSString *sys_app_id, *sys_app_name;

/* ---- bytes ---- */

static const uint8_t *part(In *in, size_t n) {
    if ((size_t)(in->end - in->at) < n) { in->at = in->end; return NULL; }
    const uint8_t *p = in->at;
    in->at += n;
    return p;
}
uint8_t sys_u8(In *in) { const uint8_t *p = part(in, 1); return p ? *p : 0; }
uint32_t sys_u32(In *in) { uint32_t x = 0; const uint8_t *p = part(in, 4); if (p) memcpy(&x, p, 4); return x; }
double sys_f64(In *in) { double x = 0; const uint8_t *p = part(in, 8); if (p) memcpy(&x, p, 8); return x; }
double sys_maybe(In *in) { return sys_u8(in) ? sys_f64(in) : NAN; }
NSData *sys_bytes(In *in) {
    size_t n = sys_u32(in), left = (size_t)(in->end - in->at);
    if (n > left) n = left;
    const uint8_t *p = part(in, n);
    return [NSData dataWithBytes:p length:n];
}
NSString *sys_text(In *in) { return [[NSString alloc] initWithData:sys_bytes(in) encoding:NSUTF8StringEncoding] ?: @""; }
NSString *sys_maybe_text(In *in) { return sys_u8(in) ? sys_text(in) : nil; }
NSArray<NSString *> *sys_texts(In *in) {
    NSMutableArray *all = [NSMutableArray array];
    for (uint32_t n = sys_u32(in); n > 0 && in->at < in->end; n--) [all addObject:sys_text(in)];
    return all;
}

NSMutableData *sys_event(uint8_t kind, NSString *tag) {
    NSMutableData *o = [NSMutableData data];
    sys_put_u8(o, kind);
    sys_put_text(o, tag);
    return o;
}
void sys_put_u8(NSMutableData *o, uint8_t x) { [o appendBytes:&x length:1]; }
void sys_put_u32(NSMutableData *o, uint32_t x) { [o appendBytes:&x length:4]; }
void sys_put_f64(NSMutableData *o, double x) { [o appendBytes:&x length:8]; }
void sys_put_maybe(NSMutableData *o, double x) { sys_put_u8(o, !isnan(x)); if (!isnan(x)) sys_put_f64(o, x); }
void sys_put_bytes(NSMutableData *o, NSData *bytes) { sys_put_u32(o, (uint32_t)bytes.length); if (bytes) [o appendData:bytes]; }
/* Half of a letter that takes two units becomes a mark instead of taking the whole text with it. */
void sys_put_text(NSMutableData *o, NSString *text) { sys_put_bytes(o, [text dataUsingEncoding:NSUTF8StringEncoding] ?: [text dataUsingEncoding:NSUTF8StringEncoding allowLossyConversion:YES]); }
void sys_put_texts(NSMutableData *o, NSArray<NSString *> *all) {
    sys_put_u32(o, (uint32_t)all.count);
    for (NSString *s in all) sys_put_text(o, s);
}
void sys_put_rect(NSMutableData *o, NSRect r) { sys_put_f64(o, r.origin.x); sys_put_f64(o, r.origin.y); sys_put_f64(o, r.size.width); sys_put_f64(o, r.size.height); }
void sys_tell(NSMutableData *o) { bn_post((const uint8_t *)"system", 6, o.bytes, o.length); }

void sys_done(NSString *tag) { sys_tell(sys_event(BN_TELL_DONE, tag)); }
void sys_failed(NSString *tag, uint8_t reason, NSString *why) {
    NSMutableData *o = sys_event(BN_TELL_FAILED, tag);
    sys_put_u8(o, reason);
    sys_put_text(o, why);
    sys_tell(o);
}
void sys_failed_with(NSString *tag, NSError *error) {
    uint8_t reason = BN_NO_BROKEN;
    if ([error.domain isEqual:NSCocoaErrorDomain]) {
        if (error.code == NSFileNoSuchFileError || error.code == NSFileReadNoSuchFileError) reason = BN_NO_MISSING;
        if (error.code == NSFileReadNoPermissionError || error.code == NSFileWriteNoPermissionError || error.code == NSUserCancelledError) reason = BN_NO_DENIED;
        if (error.code == NSFeatureUnsupportedError) reason = BN_NO_UNAVAILABLE;
    }
    sys_failed(tag, reason, error.localizedDescription ?: @"the system does not say why");
}
void sys_none(NSString *tag, NSString *what) { sys_failed(tag, BN_NO_UNAVAILABLE, [@"this system has no " stringByAppendingString:what]); }

/* ---- later ---- */

@interface BNSoon : NSObject
@end
@implementation BNSoon
+ (void)run:(void (^)(void))what { what(); }
@end
void sys_soon(void (^what)(void)) {
    [BNSoon performSelector:@selector(run:) withObject:[what copy] afterDelay:0 inModes:@[NSRunLoopCommonModes, NSModalPanelRunLoopMode]];
}
void sys_calmly(void (^what)(void)) { [BNSoon performSelector:@selector(run:) withObject:[what copy] afterDelay:0 inModes:@[NSDefaultRunLoopMode, NSModalPanelRunLoopMode]]; }

/* ---- pictures and sheets ---- */

static NSData *data_in(NSString *address) {
    NSRange comma = [address rangeOfString:@","];
    if (comma.location == NSNotFound) return nil;
    NSString *head = [address substringToIndex:comma.location], *rest = [address substringFromIndex:NSMaxRange(comma)];
    if ([head hasSuffix:@";base64"]) return [[NSData alloc] initWithBase64EncodedString:rest options:NSDataBase64DecodingIgnoreUnknownCharacters];
    return [rest.stringByRemovingPercentEncoding dataUsingEncoding:NSUTF8StringEncoding];
}

NSImage *sys_icon(NSString *from, double side) {
    if (!from.length) return nil;
    BOOL inside = [from hasPrefix:@"data:"];
    BOOL shape = inside ? [from hasPrefix:@"data:image/svg+xml"] : [from.pathExtension.lowercaseString isEqual:@"svg"];
    NSString *path = [from hasPrefix:@"file:"] ? [NSURL URLWithString:from].path : from;
    NSImage *i = inside ? [[NSImage alloc] initWithData:data_in(from) ?: NSData.data] : [[NSImage alloc] initWithContentsOfFile:path];
    NSSize s = i.size;
    if (!i || s.width <= 0 || s.height <= 0) return nil;
    double fit = side / MAX(s.width, s.height);
    i.size = NSMakeSize(s.width * fit, s.height * fit);
#ifndef GNUSTEP
    i.template = shape;
#else
    (void)shape;
#endif
    return i;
}

NSWindow *sys_sheet_window(void) {
    NSWindow *w = bn_window;
    BOOL placed = w.isVisible && !w.isMiniaturized && w.screen && !NSApp.isHidden;
#ifndef GNUSTEP
    if (!NSApp.isActive && !(w.occlusionState & NSWindowOcclusionStateVisible)) placed = NO;
#endif
    if (!placed) [NSApp activateIgnoringOtherApps:YES];
    return placed ? w : nil;
}

/* ---- starting ---- */

void sys_launched(NSArray<NSString *> *args, NSString *folder) {
    NSMutableData *o = sys_event(BN_TELL_LAUNCHED, @"");
    sys_put_texts(o, args);
    sys_put_u8(o, folder != nil);
    if (folder) sys_put_text(o, folder);
    sys_tell(o);
    /* Before the first picture the window comes by itself. */
    if (bn_window && bn_is_shown()) bn_show_window(YES);
}

/* What AppKit asks of an app and the package `desktop` leaves to this one. */
@interface BNSystem : NSObject <NSApplicationDelegate>
@end
@implementation BNSystem
- (void)applicationWillFinishLaunching:(NSNotification *)n { (void)n; sys_notices_begin(); }
/* Links of the app's schemes and files of its types, also those that started it. */
- (void)application:(NSApplication *)a openURLs:(NSArray<NSURL *> *)urls {
    (void)a;
    NSMutableArray *all = [NSMutableArray array];
    for (NSURL *u in urls) if (u.absoluteString) [all addObject:u.absoluteString];
    sys_launched(all, nil);
}
- (BOOL)application:(NSApplication *)a continueUserActivity:(NSUserActivity *)activity restorationHandler:(void (^)(NSArray *))restore {
    (void)a, (void)restore;
    NSString *address = sys_continued(activity);
    if (address) sys_launched(@[address], nil);
    return address != nil;
}
- (NSMenu *)applicationDockMenu:(NSApplication *)a { (void)a; return sys_dock_menu(); }
/* The system ends the process, as when the user logs out. */
- (void)applicationWillTerminate:(NSNotification *)n { (void)n; bn_sys_stop(); }
- (void)startedAgain:(NSNotification *)n {
    NSArray *args = n.userInfo[@"args"];
    NSString *folder = n.userInfo[@"folder"];
    sys_launched([args isKindOfClass:[NSArray class]] ? args : @[], [folder isKindOfClass:[NSString class]] ? folder : nil);
}
@end

static BNSystem *companion;
static int lock = -1;

/* Launch Services starts an app only once, but a program can be started otherwise too. Whoever has this file
 * locked is the one that runs; the lock ends with it, however it does. */
static BOOL is_first(void) {
    NSMutableString *name = [sys_app_id mutableCopy];
    [name replaceOccurrencesOfString:@"/" withString:@"_" options:0 range:NSMakeRange(0, name.length)];
    NSString *path = [NSTemporaryDirectory() stringByAppendingPathComponent:[name stringByAppendingString:@".running"]];
    int file = open(path.fileSystemRepresentation, O_RDWR | O_CREAT | O_CLOEXEC, 0600);
    /* Where no file can be written this is the only one, as far as anybody can tell. */
    if (file < 0) return YES;
    if (flock(file, LOCK_EX | LOCK_NB) != 0) { close(file); return NO; }
    lock = file;
    return YES;
}

static NSString *started_again(void) { return [sys_app_id stringByAppendingString:@".started-again"]; }

uint32_t bn_sys_start(const uint8_t *id, size_t id_len, const uint8_t *name, size_t name_len, uint32_t single, const uint8_t *args, size_t args_len) {
    @autoreleasepool {
        sys_app_id = [[NSString alloc] initWithBytes:id length:id_len encoding:NSUTF8StringEncoding] ?: @"";
        sys_app_name = [[NSString alloc] initWithBytes:name length:name_len encoding:NSUTF8StringEncoding] ?: @"";
#ifdef GNUSTEP
        @try { [NSApplication sharedApplication]; } @catch (NSException *e) { return 2; }
#else
        CFDictionaryRef session = CGSessionCopyCurrentDictionary();
        if (!session) return 2;
        CFRelease(session);
        [NSApplication sharedApplication];
#endif
        NSDistributedNotificationCenter *others = NSDistributedNotificationCenter.defaultCenter;
        if (single) {
            if (!is_first()) {
                In in = {args, args + args_len};
                NSDictionary *info = @{@"args": sys_texts(&in), @"folder": NSFileManager.defaultManager.currentDirectoryPath ?: @""};
                /* A sandbox lets no more through than the name. */
                if (NSProcessInfo.processInfo.environment[@"APP_SANDBOX_CONTAINER_ID"]) info = nil;
                [others postNotificationName:started_again() object:nil userInfo:info deliverImmediately:YES];
                return 0;
            }
        }
        companion = [BNSystem new];
        if (single) {
            [others addObserver:companion selector:@selector(startedAgain:) name:started_again() object:nil suspensionBehavior:NSNotificationSuspensionBehaviorDeliverImmediately];
        }
        bn_companion = companion;
        return 1;
    }
}

/* ---- what the system knows of apps ---- */

uint32_t bn_sys_opens(const uint8_t *kind, size_t len) {
    @autoreleasepool {
        NSString *type = [[NSString alloc] initWithBytes:kind length:len encoding:NSUTF8StringEncoding], *scheme = @"x-scheme-handler/";
        /* For kinds of files the system asks for a file. */
        if (![type hasPrefix:scheme]) return 0;
        NSURL *u = [NSURL URLWithString:[[type substringFromIndex:scheme.length] stringByAppendingString:@"://"]];
#ifdef GNUSTEP
        return (void)u, 0;
#else
        return u && [NSWorkspace.sharedWorkspace URLForApplicationToOpenURL:u] != nil;
#endif
    }
}
void bn_sys_refresh(const uint8_t *folder, size_t len) { (void)folder, (void)len; }

/* ---- requests ---- */

/* What the item of a menu with this role does. It goes to whatever has the focus, and from there outwards. */
static void perform(NSString *tag, NSString *role) {
    NSString *action = sys_action_of(role);
    if (!action) { sys_failed(tag, BN_NO_INVALID, [NSString stringWithFormat:@"no item of a menu has the role “%@”", role]); return; }
    if ([NSApp sendAction:NSSelectorFromString(action) to:nil from:nil]) sys_done(tag);
    else sys_failed(tag, BN_NO_MISSING, @"nothing here does that now");
}

void bn_sys_ask(const uint8_t *bytes, size_t len) {
    @autoreleasepool {
        In all = {bytes, bytes + len}, *in = &all;
        uint8_t kind = sys_u8(in);
        NSString *tag = sys_text(in);
        /* What goes wrong ends the request and not the app. */
        @try {
            switch (kind) {
            case BN_ASK_OPEN: case BN_ASK_SAVE: case BN_ASK_OPEN_PATH: case BN_ASK_REVEAL: case BN_ASK_TRASH: case BN_ASK_OPEN_URL: sys_files(kind, tag, in); break;
            case BN_ASK_PICTURES: sys_pictures(tag, in); break;
            case BN_ASK_RECENT: sys_recent(tag, in); break;
            case BN_ASK_ALERT: sys_alert(tag, in); break;
            case BN_ASK_COPY: case BN_ASK_COPY_IMAGE: case BN_ASK_COPY_FILES: case BN_ASK_COPY_DATA: case BN_ASK_PASTE: case BN_ASK_PASTE_IMAGE:
            case BN_ASK_PASTE_FILES: case BN_ASK_PASTE_DATA: case BN_ASK_HAS_TEXT: case BN_ASK_HAS_IMAGE: sys_clipboard(kind, tag, in); break;
            case BN_ASK_NOTIFY: case BN_ASK_WITHDRAW: case BN_ASK_WITHDRAW_ALL: case BN_ASK_MAY_NOTIFY: sys_notices(kind, tag, in); break;
            case BN_ASK_BADGE: case BN_ASK_PROGRESS: case BN_ASK_ATTENTION: sys_dock(kind, tag, in); break;
            case BN_ASK_TRAY: case BN_ASK_NO_TRAY: case BN_ASK_MENU_BAR: case BN_ASK_DOCK_MENU: sys_menus(kind, tag, in); break;
            case BN_ASK_PERFORM: perform(tag, sys_text(in)); break;
            case BN_ASK_SHORTCUT: case BN_ASK_NO_SHORTCUT: sys_keys(kind, tag, in); break;
            case BN_ASK_KEEP_AWAKE: case BN_ASK_LET_SLEEP: sys_awake(kind, tag, in); break;
            case BN_ASK_AUTOSTART: sys_autostart(tag, in); break;
            case BN_ASK_WINDOW: case BN_ASK_WINDOW_CHANGE: sys_window(kind, tag, in); break;
            case BN_ASK_MEDIA: sys_media(tag, in); break;
            case BN_ASK_COLOR: sys_color(tag); break;
            case BN_ASK_SHARE: sys_share(tag, in); break;
            case BN_ASK_HANDOFF: sys_handoff(tag, in); break;
            default: sys_failed(tag, BN_NO_UNAVAILABLE, @"this version of the package cannot do that"); break;
            }
        } @catch (NSException *x) { sys_failed(tag, BN_NO_BROKEN, x.reason ?: x.name); }
    }
}

void bn_sys_settled(uint32_t waiting) { if (!waiting) @autoreleasepool { sys_menus_settled(); } }

void bn_sys_stop(void) {
    @autoreleasepool {
        sys_window_stop();
        sys_alert_stop();
        sys_files_stop();
        sys_dock_stop();
        sys_menus_stop();
        sys_keys_stop();
        sys_media_stop();
        sys_handoff_stop();
        if (companion) [NSDistributedNotificationCenter.defaultCenter removeObserver:companion];
        bn_companion = nil;
        companion = nil;
        /* The next start opens a window. */
        if (lock >= 0) close(lock);
        lock = -1;
    }
}
