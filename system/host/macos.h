/* Shared by the files of the macOS implementation of system_host.h. */
#ifndef BN_SYSTEM_MACOS_H
#define BN_SYSTEM_MACOS_H
#include "system_host.h"
#import <AppKit/AppKit.h>
#ifdef GNUSTEP
/* For checks on Linux: see scripts/check-gnustep.sh. What GNUstep lacks is answered as not there. */
#import "../../desktop/host/appkit_gnustep.h"
@class NSUserActivity;
#endif

/* What the AppKit host of the package `desktop` has for this one: see desktop/host/appkit_host.h. */
extern NSWindow *bn_window; /* nil while there is none */
extern id<NSApplicationDelegate> bn_companion;
enum { BN_MODE_NORMAL, BN_MODE_ZOOMED, BN_MODE_FULL }; /* as in a placement */
void bn_set_mode(uint8_t mode);
BOOL bn_is_turning(void);
void bn_show_window(BOOL on);
BOOL bn_is_shown(void);
void bn_set_menu_bar(NSMenu *bar, NSMenu *window);

/* Reads a request. What is missing reads as nothing. */
typedef struct {
    const uint8_t *at, *end;
} In;
uint8_t sys_u8(In *in);
uint32_t sys_u32(In *in);
double sys_f64(In *in);
double sys_maybe(In *in); /* a flag and, if it is 1, a number, else NaN */
NSString *sys_text(In *in);
NSString *sys_maybe_text(In *in); /* nil if there is none */
NSArray<NSString *> *sys_texts(In *in);
NSData *sys_bytes(In *in);

/* Writes an event. All of these may be used on any thread. */
NSMutableData *sys_event(uint8_t kind, NSString *tag);
void sys_put_u8(NSMutableData *o, uint8_t x);
void sys_put_u32(NSMutableData *o, uint32_t x);
void sys_put_f64(NSMutableData *o, double x);
void sys_put_maybe(NSMutableData *o, double x); /* NaN for none */
void sys_put_bytes(NSMutableData *o, NSData *bytes);
void sys_put_text(NSMutableData *o, NSString *text);
void sys_put_texts(NSMutableData *o, NSArray<NSString *> *all);
void sys_put_rect(NSMutableData *o, NSRect r);
void sys_tell(NSMutableData *o);
void sys_done(NSString *tag);
void sys_failed(NSString *tag, uint8_t reason, NSString *why); /* `reason` is a BN_NO_* */
void sys_failed_with(NSString *tag, NSError *error);
void sys_none(NSString *tag, NSString *what); /* "this system has no ..." */
/* Tells the app what it was opened with, as if it had been started again. */
void sys_launched(NSArray<NSString *> *args, NSString *folder);

extern NSString *sys_app_id, *sys_app_name;

/* Does something in the next turn of the run loop, also in a loop of AppKit's own unless `calmly`. */
void sys_soon(void (^what)(void));
void sys_calmly(void (^what)(void));

/* A picture for a menu or the menu bar, no larger than a square of `side`: a file or a `data:` address. One
 * from an SVG is a shape that takes the color of the text around it. */
NSImage *sys_icon(NSString *from, double side);
/* The window to hang a sheet on, or nil while the user cannot see it. The app has come to the front then. */
NSWindow *sys_sheet_window(void);

/* macos_window.m. Points on the screen count down from the top of the main display. */
void sys_window(uint8_t kind, NSString *tag, In *in);
void sys_window_stop(void);
NSRect sys_from_top(NSRect cocoa);
/* macos_menus.m */
void sys_menus(uint8_t kind, NSString *tag, In *in);
void sys_menus_settled(void);
void sys_menus_stop(void);
NSMenu *sys_dock_menu(void);
NSString *sys_action_of(NSString *role); /* what an item with this role sends to whatever has the focus, or nil */
/* macos_files.m */
void sys_files(uint8_t kind, NSString *tag, In *in);
void sys_pictures(NSString *tag, In *in);
void sys_recent(NSString *tag, In *in);
void sys_files_stop(void);
/* macos_alert.m */
void sys_alert(NSString *tag, In *in);
void sys_alert_stop(void);
/* macos_clipboard.m */
void sys_clipboard(uint8_t kind, NSString *tag, In *in);
/* macos_notices.m */
void sys_notices_begin(void); /* before the app has finished launching, or the press that started it is lost */
void sys_notices(uint8_t kind, NSString *tag, In *in);
/* macos_dock.m */
void sys_dock(uint8_t kind, NSString *tag, In *in);
void sys_awake(uint8_t kind, NSString *tag, In *in);
void sys_dock_stop(void);
void sys_autostart(NSString *tag, In *in);
/* macos_keys.m */
void sys_keys(uint8_t kind, NSString *tag, In *in);
void sys_keys_stop(void);
NSString *sys_keys_label(uint8_t mods, NSString *key); /* as macOS writes them: ⌃⌥⇧⌘K */
/* macos_media.m */
void sys_media(NSString *tag, In *in);
void sys_media_stop(void);
void sys_color(NSString *tag);
void sys_share(NSString *tag, In *in);
void sys_handoff(NSString *tag, In *in);
void sys_handoff_stop(void);
NSString *sys_continued(NSUserActivity *activity); /* the address in one from another device, or nil */
#endif
