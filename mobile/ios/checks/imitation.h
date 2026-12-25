/* What a check sets in the imitation of UIKit, and what it sees of it. */
#import <UIKit/UIKit.h> /* declarations.h */
typedef struct {
    CGFloat w, h;
    UIEdgeInsets safe;
    BOOL dark, contrast, rtl, still, reader;
    int idiom;
    UIUserInterfaceSizeClass across, down;
    double body;
    UIDeviceOrientation held;
    UIInterfaceOrientation shown;
    UIApplicationState state;
    const char *net;
} FakeWorld;
extern FakeWorld fake;
extern NSMutableArray<NSString *> *fake_log; /* what the host asked the system for */
extern UIWindow *fake_window;
void fake_play(void); /* the check */
void fake_wait(double seconds);
void fake_resize(CGFloat w, CGFloat h);
void fake_traits(Class one);                       /* tells those that asked for it */
void fake_touch(int finger, CGPoint p, int phase); /* 0 down, 1 move, 2 up, 3 cancel */
void fake_tap(CGPoint p);
void fake_swipe(UIView *scroll, CGPoint by);
void fake_type(NSString *s);
void fake_key(NSInteger usage, NSString *chars, NSString *plain, UIKeyModifierFlags f);
UIResponder *fake_first(void);
void fake_picture(const char *path);
@interface UIGestureRecognizer (Fake)
- (void)fakeState:(UIGestureRecognizerState)s at:(CGPoint)p moved:(CGPoint)t speed:(CGPoint)v;
@end
/* ---- services ---- */
@class UNNotificationRequest;
extern int fake_picks;     /* how many photos or files the user picks next */
extern BOOL fake_no_paste; /* the user does not let the app paste */
extern BOOL fake_no_push;
extern NSString *fake_language;  /* the language that iOS has the app in */
extern NSDictionary *fake_plist; /* over the program's own */
extern NSDictionary *fake_launch;
UIViewController *fake_top(void);
void fake_choose(NSString *title); /* presses a button of the alert, nil to throw it away */
void fake_answer(BOOL picked);     /* the picker or the sheet shown */
void fake_drop_top(void);          /* the system takes away what is shown */
void fake_notice(NSString *how, NSString *id_, NSString *thread, NSDictionary *info, NSString *action);
int fake_shown_as(void); /* the options of the last notification in front */
id fake_app(void);
UIOpenURLContext *fake_url(NSString *s);
void fake_scene_with(UISceneConnectionOptions *o, NSArray *urls, NSArray *activities);
extern BOOL fake_slow; /* what is shown only comes up with fake_arrive */
void fake_arrive(void);
void fake_pull_down(void); /* the user pulls the sheet down, and UIKit keeps it a while */
extern BOOL fake_moving;
extern void (^fake_moved)(id); /* a transition, and what waits for its end */
