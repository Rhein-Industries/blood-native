/* The app's delegate, for code in Objective-C or Swift that wants to hear what the system tells it, such as an SDK:
 * make a class from this one, call `super` in each method that is here, and name it in Info.plist as BNAppDelegate. */
#import <UIKit/UIKit.h>

@interface BNApp : UIResponder <UIApplicationDelegate>
- (BOOL)application:(UIApplication *)app willFinishLaunchingWithOptions:(NSDictionary *)options;
- (BOOL)application:(UIApplication *)app didFinishLaunchingWithOptions:(NSDictionary *)options;
@end

/* That of an app which takes what servers send, as Info.plist says: with `remote-notification` among its
 * UIBackgroundModes, or with BNRemoteNotifications if it only shows notifications. Apart from the other because the
 * system goes by what methods there are. */
@interface BNPushApp : BNApp
- (void)application:(UIApplication *)app didRegisterForRemoteNotificationsWithDeviceToken:(NSData *)token;
- (void)application:(UIApplication *)app didFailToRegisterForRemoteNotificationsWithError:(NSError *)error;
- (void)application:(UIApplication *)app didReceiveRemoteNotification:(NSDictionary *)info fetchCompletionHandler:(void (^)(UIBackgroundFetchResult))done;
@end

/* The name of the class above that this app needs. */
NSString *bn_delegate(void);
/* What opened the app, or came to it while it runs: links and files, and what the user goes on with from another
 * device or a web page. For a scene delegate of your own. */
void bn_opened(NSSet<UIOpenURLContext *> *what);
void bn_continues(NSUserActivity *activity);
/* Makes the host the delegate of the notification center unless there is one. Call it before the app has finished
 * launching if BNApp is not its delegate, or a press that starts the app is lost. */
void sys_notices_begin(void);
