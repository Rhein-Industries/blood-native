/* What the files share that answer the package `system` on iOS: see system/host/system_host.h for the requests and
 * system/host/apple.h for how they are read and answered. */
#ifndef BLOOD_NATIVE_UIKIT_ASK_H
#define BLOOD_NATIVE_UIKIT_ASK_H
#import "uikit_host.h"
#include "../../system/host/apple.h"

/* One answer to a request, which comes once: the event given first, or `otherwise` if whoever holds this lets go of
 * it before, as when iOS takes a sheet away that nobody has answered. */
@interface BNAnswer : NSObject
+ (instancetype)otherwise:(NSMutableData *)event;
- (void)give:(NSMutableData *)event;
@end

/* Shows `c` over everything the app shows, once nothing else is on its way in or out. It keeps `with` as long as it
 * lives, for UIKit holds no delegate. On an iPad a list of actions points at `at` in the stage, or stands free if that
 * is null. */
void sys_present(UIViewController *c, id with);
void sys_point(UIViewController *c, CGRect at);
CGRect sys_rect(In *in); /* a flag and, if it is 1, a place, else null */

/* A file moved or copied into a folder of its own in the app's temporary ones, or nil. iOS empties those at times
 * while the app does not run. */
NSURL *sys_keep(NSURL *from, NSString *name, BOOL move);
void sys_tell_files(NSString *tag, NSArray<NSURL *> *files);

/* uikit_pick.m */
void sys_pictures(NSString *tag, In *in);
void sys_files(uint8_t kind, NSString *tag, In *in);
/* uikit_alert.m */
void sys_alert(NSString *tag, In *in);
void sys_share(NSString *tag, In *in);
/* uikit_clipboard.m */
void sys_clipboard(uint8_t kind, NSString *tag, In *in);
NSString *sys_page_on_board(void); /* what is on the clipboard as HTML, or nil */
/* uikit_app.m */
void sys_push(uint8_t kind, NSString *tag, In *in);
#endif
