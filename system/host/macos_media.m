// Ported from nsh crates/nsh-platform-apple/src/{media_session,handoff}.rs and crates/nsh-platform-macos/src/screen_color.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
/* What plays, a color from the screen, sharing with other apps, and going on on another device. */
#import "macos.h"
#include <math.h>
#ifndef GNUSTEP
#import <MediaPlayer/MediaPlayer.h>
#endif

/* ---- what plays ---- */

#ifndef GNUSTEP
enum { PLAY = 1, PAUSE = 2, STOP = 4 };
static uint8_t playback, answers; /* 0 stopped, 1 playing, 2 paused; the controls that the app takes */
static NSArray<NSArray *> *targets; /* commands and what hears them */

static MPRemoteCommandHandlerStatus press(uint8_t what) {
    if (!(answers & what)) return MPRemoteCommandHandlerStatusCommandFailed;
    NSMutableData *o = sys_event(BN_TELL_MEDIA, @"");
    sys_put_u8(o, what == PLAY ? 0 : what == PAUSE ? 1 : 2);
    sys_tell(o);
    return MPRemoteCommandHandlerStatusSuccess;
}

static void take_commands(void) {
    MPRemoteCommandCenter *c = MPRemoteCommandCenter.sharedCommandCenter;
    if (!targets) {
        NSMutableArray *t = [NSMutableArray array];
        [t addObject:@[c.playCommand, [c.playCommand addTargetWithHandler:^(MPRemoteCommandEvent *e) { (void)e; return press(PLAY); }]]];
        [t addObject:@[c.pauseCommand, [c.pauseCommand addTargetWithHandler:^(MPRemoteCommandEvent *e) { (void)e; return press(PAUSE); }]]];
        [t addObject:@[c.stopCommand, [c.stopCommand addTargetWithHandler:^(MPRemoteCommandEvent *e) { (void)e; return press(STOP); }]]];
        /* The one key of a keyboard or a headset. */
        [t addObject:@[c.togglePlayPauseCommand, [c.togglePlayPauseCommand addTargetWithHandler:^MPRemoteCommandHandlerStatus(MPRemoteCommandEvent *e) {
            (void)e;
            const uint8_t order[2][3] = {{PLAY, PAUSE, 0}, {PAUSE, STOP, PLAY}};
            for (int i = 0; i < 3; i++) if (answers & order[playback == 1][i]) return press(order[playback == 1][i]);
            return MPRemoteCommandHandlerStatusCommandFailed;
        }]]];
        targets = t;
    }
    c.playCommand.enabled = (answers & PLAY) != 0;
    c.pauseCommand.enabled = (answers & PAUSE) != 0;
    c.stopCommand.enabled = (answers & STOP) != 0;
    c.togglePlayPauseCommand.enabled = (answers & (PLAY | PAUSE)) != 0;
}

void sys_media_stop(void) {
    if (!targets) return;
    for (NSArray *t in targets) { MPRemoteCommand *c = t[0]; [c removeTarget:t[1]]; c.enabled = NO; }
    targets = nil;
    MPNowPlayingInfoCenter.defaultCenter.nowPlayingInfo = nil;
    MPNowPlayingInfoCenter.defaultCenter.playbackState = MPNowPlayingPlaybackStateUnknown;
}

void sys_media(NSString *tag, In *in) {
    BOOL known = sys_u8(in) != 0;
    NSMutableDictionary *info = [NSMutableDictionary dictionary];
    if (known) {
        info[MPMediaItemPropertyTitle] = sys_text(in);
        info[MPMediaItemPropertyArtist] = sys_maybe_text(in);
        info[MPMediaItemPropertyAlbumTitle] = sys_maybe_text(in);
    }
    playback = sys_u8(in);
    answers = sys_u8(in);
    if (!known && !playback && !answers) { sys_media_stop(); sys_done(tag); return; }
    take_commands();
    info[MPNowPlayingInfoPropertyPlaybackRate] = playback == 1 ? @1.0 : @0.0;
    /* An app that only answers to the keys shows no empty player. */
    MPNowPlayingInfoCenter.defaultCenter.nowPlayingInfo = known || playback ? info : nil;
    /* The system shows the player of the app that says it plays. */
    MPNowPlayingInfoCenter.defaultCenter.playbackState = playback == 1 ? MPNowPlayingPlaybackStatePlaying : playback == 2 ? MPNowPlayingPlaybackStatePaused : known ? MPNowPlayingPlaybackStateStopped : MPNowPlayingPlaybackStateUnknown;
    sys_done(tag);
}
#else
void sys_media(NSString *tag, In *in) { (void)in; sys_none(tag, @"player of its own"); }
void sys_media_stop(void) {}
#endif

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

/* ---- another device ---- */

#ifndef GNUSTEP
static NSUserActivity *going_on;
static NSString *const address_key = @"url";

/* The kind of an address of the app's own scheme, which the package of the app has to name. */
static NSString *own_kind(void) { return [NSBundle.mainBundle.bundleIdentifier stringByAppendingString:@".url"]; }

NSString *sys_continued(NSUserActivity *a) {
    if ([a.activityType isEqual:NSUserActivityTypeBrowsingWeb]) return a.webpageURL.absoluteString;
    id address = [a.activityType isEqual:own_kind()] ? a.userInfo[address_key] : nil;
    return [address isKindOfClass:[NSString class]] ? address : nil;
}

void sys_handoff_stop(void) {
    [going_on invalidate];
    going_on = nil;
}

void sys_handoff(NSString *tag, In *in) {
    NSString *address = sys_maybe_text(in);
    sys_handoff_stop();
    if (!address) { sys_done(tag); return; }
    NSURL *u = [NSURL URLWithString:address];
    NSString *scheme = u.scheme.lowercaseString;
    if (!scheme) { sys_failed(tag, BN_NO_INVALID, [NSString stringWithFormat:@"“%@” is not an address", address]); return; }
    if ([scheme isEqual:@"http"] || [scheme isEqual:@"https"]) {
        going_on = [[NSUserActivity alloc] initWithActivityType:NSUserActivityTypeBrowsingWeb];
        going_on.webpageURL = u;
    } else {
        NSArray *kinds = [NSBundle.mainBundle objectForInfoDictionaryKey:@"NSUserActivityTypes"];
        if (![kinds isKindOfClass:[NSArray class]] || ![kinds containsObject:own_kind() ?: @""]) {
            sys_failed(tag, BN_NO_UNAVAILABLE, @"the package of the app does not say that it goes on with its own addresses");
            return;
        }
        going_on = [[NSUserActivity alloc] initWithActivityType:own_kind()];
        going_on.userInfo = @{address_key: address};
    }
    going_on.eligibleForHandoff = YES;
    [going_on becomeCurrent];
    sys_done(tag);
}
#else
NSString *sys_continued(NSUserActivity *a) { (void)a; return nil; }
void sys_handoff(NSString *tag, In *in) { (void)in; sys_none(tag, @"other devices to go on with"); }
void sys_handoff_stop(void) {}
#endif
