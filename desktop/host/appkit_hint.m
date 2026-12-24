// Ported from nsh crates/nsh-platform-macos/src/{popup,text}.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
/* A text that was cut shows whole in a small window below it while the pointer rests on it. A tooltip
 * of the app's own goes first. Screen readers get the whole text from the view itself. */
#import "appkit_host.h"
#include <math.h>

/* As the tooltips of `base`, which come after 500 ms, and a little later than those. */
enum { REST = 600, WIDEST = 320, PAD_X = 6, PAD_Y = 3, BELOW = 4 };

@interface BNHint : NSView {
@public
    BNText *text;
}
@end
@implementation BNHint
- (BOOL)isFlipped { return YES; }
- (void)drawRect:(NSRect)part {
    (void)part;
    [NSColor.windowBackgroundColor set];
    NSRectFill(self.bounds);
    [NSColor.gridColor set];
    NSFrameRect(self.bounds);
    [text drawAt:NSMakePoint(PAD_X, PAD_Y) selected:NSMakeRange(0, 0) in:self.bounds];
}
#ifndef GNUSTEP
- (BOOL)isAccessibilityElement { return NO; }
#endif
@end

static __weak BNView *rests; /* the cut text under the pointer */
static NSTimer *patience;
static NSPanel *panel;

static BOOL app_has_one(void) {
    for (BNView *v in bn_children(bn_stage)) if (v->access.role == BN_ROLE_TOOLTIP) return YES;
    return NO;
}

static NSPanel *make_panel(void) {
    NSPanel *p = [[NSPanel alloc] initWithContentRect:NSMakeRect(0, 0, 10, 10) styleMask:NSWindowStyleMaskBorderless | NSWindowStyleMaskNonactivatingPanel backing:NSBackingStoreBuffered defer:YES];
    p.releasedWhenClosed = NO;
    p.level = NSPopUpMenuWindowLevel;
    p.ignoresMouseEvents = YES;
    p.hasShadow = YES;
    p.hidesOnDeactivate = YES;
    p.contentView = [[BNHint alloc] initWithFrame:NSMakeRect(0, 0, 10, 10)];
    return p;
}

static void show(BNView *v) {
    if (!panel) panel = make_panel();
    BNHint *h = (BNHint *)panel.contentView;
    BnTextStyle small = {.size = (float)[NSFont toolTipsFontOfSize:0].pointSize};
    h->text = [[BNText alloc] initWithString:v->text->plain style:small align:0];
    [h->text layOut:WIDEST slack:0];
    NSSize s = NSMakeSize(ceil(h->text->w) + 2 * PAD_X, ceil(h->text->h) + 2 * PAD_Y);
    NSRect at = bn_on_screen(v, v.bounds), all = (bn_window.screen ?: NSScreen.mainScreen).visibleFrame;
    /* Below the text, or above it where the screen ends, and never beyond its sides. */
    NSPoint p = NSMakePoint(NSMinX(at), NSMinY(at) - BELOW - s.height);
    if (p.y < NSMinY(all)) p.y = NSMaxY(at) + BELOW;
    p.x = MAX(NSMinX(all), MIN(p.x, NSMaxX(all) - s.width));
    [panel setFrame:NSMakeRect(round(p.x), round(p.y), s.width, s.height) display:NO];
    h.needsDisplay = YES;
    [panel orderFront:nil];
}

static void leave(void) {
    [patience invalidate];
    patience = nil;
    rests = nil;
    if (panel.isVisible) [panel orderOut:nil];
}

@interface BNPatience : NSObject
@end
@implementation BNPatience
+ (void)over:(NSTimer *)t {
    (void)t;
    patience = nil;
    BNView *v = rests;
    if (v && v->text->cut && v.window && bn_window.isKeyWindow && !app_has_one()) show(v);
}
@end

void bn_hint_for(BNView *v) {
    if (v && !(v->text && v->text->cut)) v = nil;
    if (v && v == rests) {
        if (panel.isVisible && app_has_one()) [panel orderOut:nil];
        return;
    }
    leave();
    if (!v) return;
    rests = v;
    patience = [NSTimer timerWithTimeInterval:REST / 1000.0 target:[BNPatience class] selector:@selector(over:) userInfo:nil repeats:NO];
    [NSRunLoop.mainRunLoop addTimer:patience forMode:NSRunLoopCommonModes];
}

void bn_hint_gone(BNView *v) {
    if (v ? rests == v : rests != nil || panel.isVisible) {
        BNView *was = rests;
        leave();
        /* After a press or a key it stays away until the pointer has been elsewhere. */
        if (!v) rests = was;
    }
}
