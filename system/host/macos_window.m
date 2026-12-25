// Ported from nsh crates/nsh-platform-macos/src/window_state.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
/* The window and the displays. */
#import "macos.h"
#include <math.h>
#ifndef GNUSTEP
#import <CoreGraphics/CoreGraphics.h>
#endif

#define REST 0.15 /* seconds a window stands still before its place and size are told */

/* AppKit counts up from the bottom of the main display, the first in the list. */
static double main_height(void) { NSScreen *first = NSScreen.screens.firstObject; return first.frame.size.height; }
NSRect sys_from_top(NSRect r) { return NSMakeRect(r.origin.x, main_height() - NSMaxY(r), r.size.width, r.size.height); }

/* ---- displays ---- */

/* The number of a display changes from one start to the next, who made it does not. */
static NSString *id_of(NSScreen *s) {
    if (!s) return @"";
    uint32_t n = [s.deviceDescription[@"NSScreenNumber"] unsignedIntValue];
#ifdef GNUSTEP
    return [NSString stringWithFormat:@"screen %u", n];
#else
    uint32_t serial = CGDisplaySerialNumber(n);
    NSString *who = [NSString stringWithFormat:@"%x:%x:", CGDisplayVendorNumber(n), CGDisplayModelNumber(n)];
    return [who stringByAppendingString:serial ? [NSString stringWithFormat:@"%x", serial] : [NSString stringWithFormat:@"unit%u", CGDisplayUnitNumber(n)]];
#endif
}

static NSData *displays_now(void) {
    NSMutableData *o = [NSMutableData data];
    NSArray<NSScreen *> *all = NSScreen.screens;
    sys_put_u32(o, (uint32_t)all.count);
    for (NSScreen *s in all) {
        NSString *name = @"";
        double rate = 0;
        NSRect notch = NSZeroRect;
#ifndef GNUSTEP
        if (@available(macOS 10.15, *)) name = s.localizedName;
        if (@available(macOS 12.0, *)) {
            rate = (double)s.maximumFramesPerSecond;
            /* What is left of the top edge beside the camera. */
            NSRect left = s.auxiliaryTopLeftArea, right = s.auxiliaryTopRightArea;
            double from = s.frame.origin.x + left.size.width, to = NSMaxX(s.frame) - right.size.width, high = s.safeAreaInsets.top;
            if (left.size.width > 0 && right.size.width > 0 && high > 0 && to > from) notch = NSMakeRect(from, NSMaxY(s.frame) - high, to - from, high);
        }
#endif
        sys_put_text(o, id_of(s));
        sys_put_text(o, name);
        sys_put_rect(o, sys_from_top(s.frame));
        sys_put_rect(o, sys_from_top(s.visibleFrame));
        sys_put_u8(o, s == all.firstObject);
        sys_put_f64(o, s.backingScaleFactor > 0 ? s.backingScaleFactor : 1);
        sys_put_f64(o, rate);
        sys_put_u32(o, !NSIsEmptyRect(notch));
        if (!NSIsEmptyRect(notch)) sys_put_rect(o, sys_from_top(notch));
    }
    return o;
}

size_t bn_sys_displays(uint8_t *out, size_t cap) {
    @autoreleasepool {
        NSData *all = displays_now();
        memcpy(out, all.bytes, MIN(cap, (size_t)all.length));
        return all.length;
    }
}

static void tell_displays(void) {
    static NSData *last;
    NSData *now = displays_now();
    if ([now isEqual:last]) return;
    last = now;
    NSMutableData *o = sys_event(BN_TELL_DISPLAYS, @"");
    [o appendData:now];
    sys_tell(o);
}

/* ---- the window ---- */

typedef struct {
    uint8_t mode;
    NSRect normal; /* its frame when it does not fill the screen */
    NSSize size;   /* of its content then */
    BOOL minimized, visible, focused;
    NSRect frame;
    double scale;
} State;

static State told;
static NSString *told_display;
static BOOL has_told;
static void (^when_normal)(void); /* waits until the window has left the full screen */

static NSSize content_size(NSRect frame) {
    return bn_window ? [bn_window contentRectForFrameRect:frame].size : frame.size;
}

static State state_now(void) {
    State s = told;
    NSWindow *w = bn_window;
    s.minimized = w.isMiniaturized;
    s.visible = w.isVisible && !s.minimized && !NSApp.isHidden;
    s.focused = w.isKeyWindow;
    if (!w) return s;
    s.frame = w.frame;
    s.scale = w.backingScaleFactor > 0 ? w.backingScaleFactor : 1;
    /* One that is away keeps its mode: what fills the screen has to leave it before it can go. */
    if (s.visible) s.mode = w.styleMask & NSWindowStyleMaskFullScreen ? BN_MODE_FULL : w.isZoomed ? BN_MODE_ZOOMED : BN_MODE_NORMAL;
    if (s.mode == BN_MODE_NORMAL && !s.minimized) s.normal = s.frame;
    s.size = content_size(s.normal);
    return s;
}

static BOOL is_normal(NSWindow *w) { return !(w.styleMask & NSWindowStyleMaskFullScreen) && !bn_is_turning() && !w.isZoomed; }

/* Its place becomes the one that it comes back to, before it has rested there. */
static void keep_normal(NSWindow *w) {
    told.normal = w.frame;
    told.size = [w contentRectForFrameRect:w.frame].size;
}

static void tell_window(State s) {
    told = s;
    has_told = YES;
    told_display = id_of(bn_window.screen);
    NSRect at = sys_from_top(s.normal);
    NSMutableData *o = sys_event(BN_TELL_WINDOW, @"");
    sys_put_u8(o, s.mode);
    sys_put_f64(o, s.size.width), sys_put_f64(o, s.size.height);
    sys_put_maybe(o, at.origin.x), sys_put_maybe(o, at.origin.y);
    sys_put_u8(o, s.minimized), sys_put_u8(o, s.visible), sys_put_u8(o, s.focused);
    sys_put_u8(o, s.visible);
    if (s.visible) sys_put_rect(o, sys_from_top(s.frame));
    sys_put_text(o, told_display);
    sys_put_f64(o, s.scale);
    sys_tell(o);
}

@interface BNWatch : NSObject {
    BOOL moves; /* and has not rested yet */
}
@end
@implementation BNWatch
/* AppKit animates from one size to another. What it goes through on the way is no place of the window. */
- (void)moved:(NSNotification *)n {
    (void)n;
    moves = YES;
    [NSObject cancelPreviousPerformRequestsWithTarget:self selector:@selector(rested) object:nil];
    [self performSelector:@selector(rested) withObject:nil afterDelay:REST inModes:@[NSRunLoopCommonModes, NSModalPanelRunLoopMode]];
}
- (void)rested {
    if (!bn_window) return;
#ifndef GNUSTEP
    if (bn_window.inLiveResize) { [self moved:nil]; return; }
#endif
    moves = NO;
    State s = state_now();
    if (has_told && NSEqualRects(s.frame, told.frame) && NSEqualRects(s.normal, told.normal) && s.mode == told.mode) return;
    tell_window(s);
}
/* It came, went, or got or lost the keyboard. */
- (void)changed:(NSNotification *)n {
    (void)n;
    if (!bn_window) return;
    State s = state_now();
    if (s.minimized == told.minimized && s.visible == told.visible && s.focused == told.focused && s.scale == told.scale && [id_of(bn_window.screen) isEqual:told_display]) return;
    /* A mode that is still on its way is told once it has come to rest. */
    s.mode = told.mode;
    s.normal = told.normal;
    s.size = told.size;
    tell_window(s);
    [self moved:nil];
}
- (void)leftFull:(NSNotification *)n {
    void (^then)(void) = when_normal;
    when_normal = nil;
    if (then) sys_soon(then);
    [self moved:n];
}
/* Moved a moment ago, and the app ends. */
- (void)closes:(NSNotification *)n {
    NSWindow *w = n.object;
    if (moves && told.mode == BN_MODE_NORMAL && is_normal(w)) keep_normal(w);
    moves = NO;
}
- (void)screens:(NSNotification *)n { tell_displays(); [self changed:n]; [self moved:n]; }
@end

static BNWatch *watch;

void bn_sys_opened(const double *place, size_t len) {
    @autoreleasepool {
        NSWindow *w = bn_window;
        if (!w) return;
        NSRect r = w.frame;
        if (len > 2 && !isnan(place[1]) && !isnan(place[2])) {
            r.origin = NSMakePoint(place[1], main_height() - place[2] - r.size.height);
            [w setFrame:r display:NO];
        }
        told = (State){.normal = w.frame, .size = content_size(w.frame), .frame = w.frame, .scale = 1};
        has_told = NO;
        uint8_t mode = len > 0 && place[0] >= 0 && place[0] <= BN_MODE_FULL ? (uint8_t)place[0] : BN_MODE_NORMAL;
        told.mode = mode;
        if (mode != BN_MODE_NORMAL) bn_set_mode(mode);
        watch = [BNWatch new];
        NSNotificationCenter *c = NSNotificationCenter.defaultCenter;
        for (NSString *n in @[NSWindowDidMoveNotification, NSWindowDidResizeNotification]) [c addObserver:watch selector:@selector(moved:) name:n object:w];
        for (NSString *n in @[NSWindowDidMiniaturizeNotification, NSWindowDidDeminiaturizeNotification, NSWindowDidBecomeKeyNotification, NSWindowDidResignKeyNotification, NSWindowDidChangeScreenNotification]) {
            [c addObserver:watch selector:@selector(changed:) name:n object:w];
        }
        [c addObserver:watch selector:@selector(closes:) name:NSWindowWillCloseNotification object:w];
        for (NSString *n in @[NSApplicationDidHideNotification, NSApplicationDidUnhideNotification]) [c addObserver:watch selector:@selector(changed:) name:n object:nil];
#ifndef GNUSTEP
        [c addObserver:watch selector:@selector(changed:) name:NSWindowDidChangeOcclusionStateNotification object:w];
        [c addObserver:watch selector:@selector(changed:) name:NSWindowDidChangeBackingPropertiesNotification object:w];
        [c addObserver:watch selector:@selector(moved:) name:NSWindowDidEnterFullScreenNotification object:w];
        [c addObserver:watch selector:@selector(leftFull:) name:NSWindowDidExitFullScreenNotification object:w];
#endif
        [c addObserver:watch selector:@selector(screens:) name:NSApplicationDidChangeScreenParametersNotification object:nil];
        tell_displays();
        tell_window(state_now());
    }
}

void bn_sys_window(double *place, size_t len) {
    @autoreleasepool {
        /* The window may be closed by now. */
        State s = bn_window ? state_now() : told;
        NSRect at = sys_from_top(s.normal);
        double all[5] = {s.size.width, s.size.height, s.mode, at.origin.x, at.origin.y};
        for (size_t i = 0; i < len; i++) place[i] = i < 5 ? all[i] : 0;
    }
}

void sys_window_stop(void) {
    if (!watch) return;
    [NSNotificationCenter.defaultCenter removeObserver:watch];
    [NSObject cancelPreviousPerformRequestsWithTarget:watch];
    watch = nil;
    when_normal = nil;
}

/* ---- what the app wants of it ---- */

/* Does `what` with the window in the normal mode. */
static void in_normal(void (^what)(void)) {
    NSWindow *w = bn_window;
    if (w.styleMask & NSWindowStyleMaskFullScreen || bn_is_turning()) {
        when_normal = what;
        bn_set_mode(BN_MODE_NORMAL);
        return;
    }
    if (w.isZoomed) [w zoom:nil];
    what();
}

/* The frame for a size of the content and a top left corner, each NaN for what it has now. */
static NSRect frame_for(double x, double y, double width, double height) {
    NSRect now = bn_window.frame;
    NSSize size = content_size(now);
    if (!isnan(width)) size.width = MIN(MAX(width, 1), 30000);
    if (!isnan(height)) size.height = MIN(MAX(height, 1), 30000);
    NSRect r = [bn_window frameRectForContentRect:NSMakeRect(0, 0, size.width, size.height)];
    double top = isnan(y) ? NSMaxY(now) : main_height() - y;
    return NSMakeRect(isnan(x) ? now.origin.x : x, top - r.size.height, r.size.width, r.size.height);
}

static BOOL center(NSString *id) {
    NSScreen *on = id.length ? nil : bn_window.screen ?: NSScreen.screens.firstObject;
    for (NSScreen *s in NSScreen.screens) if (id.length && [id_of(s) isEqual:id]) on = s;
    if (!on) return NO;
    in_normal(^{
        NSRect room = on.visibleFrame, r = bn_window.frame;
        /* The title bar stays in reach of one that is too high. */
        double x = room.origin.x + MAX((room.size.width - r.size.width) / 2, 0), top = NSMaxY(room) - MAX((room.size.height - r.size.height) / 2, 0);
        [bn_window setFrameOrigin:NSMakePoint(round(x), round(top - r.size.height))];
    });
    return YES;
}

static void change(NSString *tag, In *in) {
    enum { MODE, MINIMIZE, RESTORE, BOUNDS, PLACEMENT, CENTER };
    NSWindow *w = bn_window;
    switch (sys_u8(in)) {
    case MODE:
        if (is_normal(w)) keep_normal(w);
        bn_set_mode(sys_u8(in));
        break;
    case MINIMIZE:
        if (is_normal(w)) keep_normal(w);
        [w miniaturize:nil];
        break;
    case RESTORE: bn_show_window(YES); break;
    case BOUNDS: {
        double x = sys_maybe(in), y = sys_maybe(in), width = sys_maybe(in), height = sys_maybe(in);
        BOOL animated = sys_u8(in) && !NSWorkspace.sharedWorkspace.accessibilityDisplayShouldReduceMotion;
        in_normal(^{ [w setFrame:frame_for(x, y, width, height) display:YES animate:animated]; });
        break;
    }
    case PLACEMENT: {
        uint8_t mode = sys_u8(in);
        double width = sys_f64(in), height = sys_f64(in), x = sys_maybe(in), y = sys_maybe(in);
        in_normal(^{
            [w setFrame:frame_for(x, y, width, height) display:YES];
            /* Known now, for a mode that covers it at once. */
            keep_normal(w);
            if (mode != BN_MODE_NORMAL) bn_set_mode(mode);
        });
        break;
    }
    case CENTER:
        if (!center(sys_text(in))) { sys_failed(tag, BN_NO_MISSING, @"there is no such display"); return; }
        break;
    default: sys_failed(tag, BN_NO_UNAVAILABLE, @"this version of the package cannot do that with a window"); return;
    }
    sys_done(tag);
    [watch changed:nil];
}

void sys_window(uint8_t kind, NSString *tag, In *in) {
    if (!bn_window) { sys_failed(tag, BN_NO_MISSING, @"there is no window"); return; }
    if (kind == BN_ASK_WINDOW_CHANGE) { change(tag, in); return; }
    bn_show_window(sys_u8(in) != 0);
    sys_done(tag);
    [watch changed:nil];
}
