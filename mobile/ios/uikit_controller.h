/* The screen that shows the app of the library. uikit_main.m puts it into an app of its own; an app
 * that has other screens too leaves that file out and shows this controller where it wants. There is
 * one app in the library, so there can be one such controller at a time. */
#import <UIKit/UIKit.h>

@interface BNController : UIViewController
/* `state` is what `state` returned before the system ended the app, or nil. An app that still runs
 * ignores it and goes on where it was. */
- (instancetype)initWithState:(NSData *)state NS_DESIGNATED_INITIALIZER;
- (instancetype)initWithCoder:(NSCoder *)coder NS_UNAVAILABLE;
- (instancetype)initWithNibName:(NSString *)name bundle:(NSBundle *)bundle NS_UNAVAILABLE;
/* What the app wants to have when it is started again, or nil. */
@property (readonly) NSData *state;
@end
