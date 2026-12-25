// Ported from nsh crates/nsh-platform-macos/src/{window,login_item}.rs and crates/nsh-platform-apple/src/notifications.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
/* The app's icon in the Dock, keeping the computer awake, and starting at login. */
#import "macos.h"
#include <math.h>
#ifndef GNUSTEP
#import <ServiceManagement/ServiceManagement.h>
#endif

/* ---- the Dock ---- */

#ifndef GNUSTEP
/* The icon with a bar at its foot. The Dock shows a picture of it, made anew when it is told to. */
@interface BNTile : NSView {
@public
    uint8_t state; /* 1 running, 2 paused, 3 failed */
    double share;  /* NaN if nobody knows */
}
@end
@implementation BNTile
- (void)drawRect:(NSRect)dirty {
    (void)dirty;
    NSRect all = self.bounds;
    [NSApp.applicationIconImage drawInRect:all];
    double w = all.size.width, h = all.size.height;
    NSRect groove = NSMakeRect(w * 0.1, h * 0.08, w * 0.8, h * 0.1), full = NSInsetRect(groove, h * 0.015, h * 0.015);
    [[NSColor colorWithWhite:0 alpha:0.7] set];
    [[NSBezierPath bezierPathWithRoundedRect:groove xRadius:groove.size.height / 2 yRadius:groove.size.height / 2] fill];
    NSColor *c = state == 3 ? NSColor.systemRedColor : state == 2 ? NSColor.systemYellowColor : isnan(share) ? [NSColor colorWithWhite:1 alpha:0.5] : NSColor.whiteColor;
    [c set];
    full.size.width = MAX(full.size.width * (isnan(share) ? 1 : MIN(MAX(share, 0), 1)), full.size.height);
    [[NSBezierPath bezierPathWithRoundedRect:full xRadius:full.size.height / 2 yRadius:full.size.height / 2] fill];
}
@end
#endif

static void set_progress(uint8_t state, double share) {
#ifndef GNUSTEP
    NSDockTile *tile = NSApp.dockTile;
    if (!state) {
        tile.contentView = nil;
    } else {
        BNTile *v = [tile.contentView isKindOfClass:[BNTile class]] ? (BNTile *)tile.contentView : [[BNTile alloc] initWithFrame:(NSRect){{0, 0}, tile.size}];
        v->state = state;
        v->share = share;
        tile.contentView = v;
    }
    [tile display];
#else
    (void)state, (void)share;
#endif
}

void sys_dock(uint8_t kind, NSString *tag, In *in) {
#ifdef GNUSTEP
    (void)kind, (void)in, (void)set_progress;
    sys_none(tag, @"Dock");
#else
    static NSInteger asking = -1;
    switch (kind) {
    case BN_ASK_BADGE: { uint32_t n = sys_u32(in); NSApp.dockTile.badgeLabel = n ? [NSString stringWithFormat:@"%u", n] : nil; break; }
    case BN_ASK_PROGRESS: {
        uint8_t state = sys_u8(in);
        BOOL known = sys_u8(in) != 0;
        double share = sys_f64(in);
        set_progress(state, known ? share : NAN);
        break;
    }
    case BN_ASK_ATTENTION: {
        BOOL on = sys_u8(in) != 0, critical = sys_u8(in) != 0;
        if (asking >= 0) [NSApp cancelUserAttentionRequest:asking];
        /* AppKit does nothing while the app is in front, and stops once it comes there. */
        asking = on ? [NSApp requestUserAttention:critical ? NSCriticalRequest : NSInformationalRequest] : -1;
        break;
    }
    default: break;
    }
    sys_done(tag);
#endif
}

/* ---- staying awake ---- */

static NSMutableDictionary<NSString *, id> *awake;

void sys_awake(uint8_t kind, NSString *tag, In *in) {
#ifdef GNUSTEP
    (void)kind, (void)in, (void)awake;
    sys_none(tag, @"way to stay awake");
#else
    if (!awake) awake = [NSMutableDictionary dictionary];
    if (awake[tag]) [NSProcessInfo.processInfo endActivity:awake[tag]];
    [awake removeObjectForKey:tag];
    if (kind == BN_ASK_KEEP_AWAKE) {
        NSString *why = sys_text(in);
        BOOL computer = sys_u8(in) != 0, screen = sys_u8(in) != 0;
        NSActivityOptions what = (computer ? NSActivityIdleSystemSleepDisabled : 0) | (screen ? NSActivityIdleDisplaySleepDisabled : 0);
        /* The end of the app ends it. */
        if (what) awake[tag] = [NSProcessInfo.processInfo beginActivityWithOptions:what reason:why.length ? why : sys_app_name];
    }
    sys_done(tag);
#endif
}

/* The program may go on without the app. */
void sys_dock_stop(void) {
#ifndef GNUSTEP
    for (id one in awake.allValues) [NSProcessInfo.processInfo endActivity:one];
    [awake removeAllObjects];
    NSApp.dockTile.badgeLabel = nil;
    set_progress(0, 0);
#endif
}

/* ---- starting at login ---- */

static void tell_autostart(NSString *tag, BOOL on, BOOL waits) {
    NSMutableData *o = sys_event(BN_TELL_AUTOSTART, tag);
    sys_put_u8(o, on);
    sys_put_u8(o, waits);
    sys_tell(o);
}

#ifndef GNUSTEP
/* A call that fails may have been needless: what counts is the state it leaves. An error that says no is
 * told by its number in the domain of these errors: not permitted, a signature that is none, no right, and the
 * user's own no. */
API_AVAILABLE(macos(13.0)) static void set_autostart(NSString *tag, uint8_t set) {
    SMAppService *s = SMAppService.mainAppService;
    NSError *e = nil;
    BOOL ok = set == 2 ? [s registerAndReturnError:&e] : set == 1 ? [s unregisterAndReturnError:&e] : YES;
    SMAppServiceStatus now = s.status;
    BOOL ours = [e.domain isEqual:@"SMAppServiceErrorDomain"];
    if (set == 2 && now == SMAppServiceStatusRequiresApproval) {
        sys_failed(tag, BN_NO_DENIED, @"the person has to allow it first, in the system's settings under Login Items");
    } else if (ok || now == (set == 2 ? SMAppServiceStatusEnabled : SMAppServiceStatusNotRegistered) || (set == 1 && now == SMAppServiceStatusNotFound && ours && e.code == 6)) {
        tell_autostart(tag, now == SMAppServiceStatusEnabled, now == SMAppServiceStatusRequiresApproval);
    } else {
        BOOL refused = ours && (e.code == 1 || e.code == 3 || e.code == 4 || e.code == 11);
        sys_failed(tag, refused ? BN_NO_DENIED : BN_NO_BROKEN, [NSString stringWithFormat:@"%@ (%@ %ld)", e.localizedDescription, e.domain, (long)e.code]);
    }
}
#endif

void sys_autostart(NSString *tag, In *in) {
    uint8_t set = sys_u8(in);
#ifndef GNUSTEP
    if (!NSBundle.mainBundle.bundleIdentifier) { sys_failed(tag, BN_NO_UNAVAILABLE, @"only an app in a package can start at login"); return; }
    if (@available(macOS 13.0, *)) { set_autostart(tag, set); return; }
    sys_failed(tag, BN_NO_UNAVAILABLE, @"apps set this themselves from macOS 13 on");
#else
    (void)set, (void)tell_autostart;
    sys_none(tag, @"list of apps that start at login");
#endif
}
