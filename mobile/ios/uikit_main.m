// Ported from nsh crates/nsh-platform-ios/src/app.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
/* An app with one window that shows what the library draws. Info.plist names BNScene as the delegate
 * of its scene; see project.yml. uikit_app.m has the delegate of the app. */
#import "uikit_app.h"
#import "uikit_controller.h"

@interface BNScene : UIResponder <UIWindowSceneDelegate>
@property (strong) UIWindow *window;
@end
@implementation BNScene {
    BNController *_screen;
}

/* What the user was doing is kept with the scene. iOS forgets it when the user throws the app out of
 * the list of apps, as it should. */
static NSString *const STATE = @"state";
static NSString *kind_of_state(void) { return [NSBundle.mainBundle.bundleIdentifier stringByAppendingString:@".state"]; }

- (void)scene:(UIScene *)scene willConnectToSession:(UISceneSession *)session options:(UISceneConnectionOptions *)options {
    if (![scene isKindOfClass:[UIWindowScene class]]) return;
    id state = session.stateRestorationActivity.userInfo[STATE];
    _screen = [[BNController alloc] initWithState:[state isKindOfClass:[NSData class]] ? state : nil];
    self.window = [[UIWindow alloc] initWithWindowScene:(UIWindowScene *)scene];
    self.window.rootViewController = _screen;
    [self.window makeKeyAndVisible];
    /* What started the app comes with its scene. */
    bn_opened(options.URLContexts);
    for (NSUserActivity *a in options.userActivities) bn_continues(a);
}

- (void)scene:(UIScene *)scene openURLContexts:(NSSet<UIOpenURLContext *> *)what { (void)scene; bn_opened(what); }
- (void)scene:(UIScene *)scene continueUserActivity:(NSUserActivity *)activity { (void)scene; bn_continues(activity); }

- (NSUserActivity *)stateRestorationActivityForScene:(UIScene *)scene {
    (void)scene;
    NSData *state = _screen.state;
    if (!state) return nil;
    NSUserActivity *a = [[NSUserActivity alloc] initWithActivityType:kind_of_state()];
    [a addUserInfoEntriesFromDictionary:@{STATE: state}];
    return a;
}

/* iOS may take the window of an app away that is not seen. The app itself lives on, and is drawn
 * anew in the next one. */
- (void)sceneDidDisconnect:(UIScene *)scene {
    (void)scene;
    self.window.rootViewController = nil;
    self.window = nil;
    _screen = nil;
}
@end

int main(int argc, char *argv[]) {
    @autoreleasepool { return UIApplicationMain(argc, argv, nil, bn_delegate()); }
}
