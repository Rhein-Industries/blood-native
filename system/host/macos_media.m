// Ported from nsh crates/nsh-platform-macos/src/screen_color.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
/* A color from the screen, and sharing with other apps. */
#import "macos.h"
#include <math.h>

/* ---- a color from the screen ---- */

void sys_color(NSString *tag) {
#ifndef GNUSTEP
    if (@available(macOS 10.15, *)) {
        static NSColorSampler *sampler; /* nobody says that it keeps itself while it shows */
        sampler = [NSColorSampler new];
        [sampler showSamplerWithSelectionHandler:^(NSColor *picked) {
            NSColor *c = [picked colorUsingColorSpace:NSColorSpace.sRGBColorSpace];
            NSMutableData *o = sys_event(BN_TELL_COLOR, tag);
            sys_put_u8(o, c != nil);
            if (c) {
                double parts[] = {c.redComponent, c.greenComponent, c.blueComponent, c.alphaComponent};
                uint32_t all = 0;
                for (int i = 0; i < 4; i++) all = all << 8 | (uint32_t)lround(MIN(MAX(parts[i], 0), 1) * 255);
                sys_put_u32(o, all);
            }
            sys_tell(o);
        }];
        return;
    }
#endif
    sys_none(tag, @"way to pick a color from the screen");
}

/* ---- sharing ---- */

#ifndef GNUSTEP
@interface BNShare : NSObject <NSSharingServicePickerDelegate, NSSharingServiceDelegate> {
@public
    NSString *tag, *title;
}
@end
static NSMutableSet<BNShare *> *shares; /* those that are not over: AppKit keeps neither of its delegates */
@implementation BNShare
- (void)ended:(BOOL)shared with:(NSString *)app {
    NSMutableData *o = sys_event(BN_TELL_SHARE_ENDED, tag);
    sys_put_u8(o, shared);
    sys_put_text(o, app ?: @"");
    sys_tell(o);
    [shares removeObject:self];
}
- (id<NSSharingServiceDelegate>)sharingServicePicker:(NSSharingServicePicker *)p delegateForSharingService:(NSSharingService *)s { (void)p, (void)s; return self; }
- (void)sharingServicePicker:(NSSharingServicePicker *)p didChooseSharingService:(NSSharingService *)s {
    (void)p;
    if (!s) { [self ended:NO with:nil]; return; }
    if (title.length) s.subject = title;
}
- (void)sharingService:(NSSharingService *)s didShareItems:(NSArray *)items { (void)items; [self ended:YES with:s.title]; }
- (void)sharingService:(NSSharingService *)s didFailToShareItems:(NSArray *)items error:(NSError *)e { (void)s, (void)items, (void)e; [self ended:NO with:nil]; }
@end
#endif

void sys_share(NSString *tag, In *in) {
#ifdef GNUSTEP
    (void)in;
    sys_none(tag, @"way to share with other apps");
#else
    NSString *title = sys_text(in), *text = sys_text(in), *address = sys_text(in);
    NSMutableArray *items = [NSMutableArray array];
    if (text.length) [items addObject:text];
    if (address.length && [NSURL URLWithString:address]) [items addObject:[NSURL URLWithString:address]];
    for (NSString *p in sys_texts(in)) {
        if (![NSFileManager.defaultManager fileExistsAtPath:p]) { sys_failed(tag, BN_NO_MISSING, [NSString stringWithFormat:@"“%@” does not exist", p]); return; }
        [items addObject:[NSURL fileURLWithPath:p]];
    }
    NSView *v = bn_window.contentView; /* counts down from the top, as the app does */
    if (!v) { sys_failed(tag, BN_NO_MISSING, @"there is no window"); return; }
    NSRect at = NSMakeRect(NSMidX(v.bounds), NSMidY(v.bounds), 1, 1);
    if (sys_u8(in)) { double x = sys_f64(in), y = sys_f64(in), w = sys_f64(in), h = sys_f64(in); at = NSMakeRect(x, y, MAX(w, 1), MAX(h, 1)); }
    BNShare *s = [BNShare new];
    s->tag = tag;
    s->title = title;
    if (!shares) shares = [NSMutableSet set];
    [shares addObject:s];
    NSSharingServicePicker *p = [[NSSharingServicePicker alloc] initWithItems:items];
    p.delegate = s;
    /* It opens a menu, in a loop of AppKit's own. */
    sys_calmly(^{ [p showRelativeToRect:at ofView:v preferredEdge:NSRectEdgeMaxY]; });
#endif
}
