// Ported from nsh crates/nsh-platform-apple/src/{media_session,handoff}.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
/* What plays, and going on on another device, on macOS and iOS. */
#ifdef GNUSTEP
#import "macos.h"
#else
#import "apple.h"
#import <MediaPlayer/MediaPlayer.h>
#endif
#if TARGET_OS_IPHONE
#import <AVFAudio/AVFAudio.h>
#import <UIKit/UIKit.h>
#endif
#include <math.h>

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

#if TARGET_OS_IPHONE
/* iOS shows the player only of an app whose sound is its own, and that takes over from others, so only once
 * something plays. One that has chosen how its sound mixes keeps that. */
static BOOL claimed;
static NSString *before; /* what the sound was like, if this has changed it */
static void claim_sound(void) {
    if (claimed) return;
    claimed = YES;
    AVAudioSession *s = AVAudioSession.sharedInstance;
    NSString *was = s.category;
    if (([was isEqual:AVAudioSessionCategorySoloAmbient] || [was isEqual:AVAudioSessionCategoryAmbient]) && [s setCategory:AVAudioSessionCategoryPlayback error:NULL]) {
        [s setActive:YES error:NULL];
        before = was;
    }
    [UIApplication.sharedApplication beginReceivingRemoteControlEvents];
}
static void give_back_sound(void) {
    if (!claimed) return;
    claimed = NO;
    [UIApplication.sharedApplication endReceivingRemoteControlEvents];
    /* What played before in other apps may go on. Not if other code has chosen something else by now. */
    AVAudioSession *s = AVAudioSession.sharedInstance;
    if (before && [s.category isEqual:AVAudioSessionCategoryPlayback]) {
        [s setActive:NO withOptions:AVAudioSessionSetActiveOptionNotifyOthersOnDeactivation error:NULL];
        [s setCategory:before error:NULL];
    }
    before = nil;
}
static void set_state(MPNowPlayingPlaybackState s) { (void)s; /* iOS goes by the sound itself */ }
#else
static void claim_sound(void) {}
static void give_back_sound(void) {}
/* The system shows the player of the app that says it plays. */
static void set_state(MPNowPlayingPlaybackState s) { MPNowPlayingInfoCenter.defaultCenter.playbackState = s; }
#endif

void sys_media_stop(void) {
    if (!targets) return;
    give_back_sound();
    for (NSArray *t in targets) { MPRemoteCommand *c = t[0]; [c removeTarget:t[1]]; c.enabled = NO; }
    targets = nil;
    MPNowPlayingInfoCenter.defaultCenter.nowPlayingInfo = nil;
    set_state(MPNowPlayingPlaybackStateUnknown);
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
    if (playback == 1) claim_sound();
    info[MPNowPlayingInfoPropertyPlaybackRate] = playback == 1 ? @1.0 : @0.0;
    /* An app that only answers to the keys shows no empty player. */
    MPNowPlayingInfoCenter.defaultCenter.nowPlayingInfo = known || playback ? info : nil;
    set_state(playback == 1 ? MPNowPlayingPlaybackStatePlaying : playback == 2 ? MPNowPlayingPlaybackStatePaused : known ? MPNowPlayingPlaybackStateStopped : MPNowPlayingPlaybackStateUnknown);
    sys_done(tag);
}
#else
void sys_media(NSString *tag, In *in) { (void)in; sys_none(tag, @"player of its own"); }
void sys_media_stop(void) {}
#endif

/* ---- another device ---- */

#ifndef GNUSTEP
static NSUserActivity *going_on;
static NSString *offered; /* its address */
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
    offered = nil;
}

void sys_handoff(NSString *tag, In *in) {
    NSString *address = sys_maybe_text(in);
    /* The same again only comes to the front: what another device shows of it stays. */
    if (address && [address isEqual:offered]) { [going_on becomeCurrent]; sys_done(tag); return; }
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
    offered = address;
    sys_done(tag);
}
#else
NSString *sys_continued(NSUserActivity *a) { (void)a; return nil; }
void sys_handoff(NSString *tag, In *in) { (void)in; sys_none(tag, @"other devices to go on with"); }
void sys_handoff_stop(void) {}
#endif
