// Ported from nsh crates/nsh-platform-ios/src/{app,surface,system}.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
/* Tells the app about the surroundings: its size, what the notch and the keyboard take of it, dark
 * and light, the size of letters, and whether anybody looks. */
#import "uikit_controller.h"
#import "uikit_host.h"

static __weak BNController *shown;

@implementation BNController {
    NSData *_saved;
    BOOL _full;
}

- (instancetype)initWithState:(NSData *)state {
    if ((self = [super initWithNibName:nil bundle:nil])) _saved = state;
    return self;
}

- (NSData *)state { return bn_saved(); }

- (void)viewDidLoad {
    [super viewDidLoad];
    self.view.backgroundColor = UIColor.systemBackgroundColor;
    shown = self;
    bn_set_active(UIApplication.sharedApplication.applicationState == UIApplicationStateActive);
    bn_begin(self.view, _saved);
    _saved = nil;

    NSNotificationCenter *all = NSNotificationCenter.defaultCenter;
    const struct { __unsafe_unretained NSNotificationName name; SEL what; } heard[] = {
        {UIKeyboardWillChangeFrameNotification, @selector(keyboardMoves:)}, {UIKeyboardWillHideNotification, @selector(keyboardMoves:)},
        {UIApplicationDidBecomeActiveNotification, @selector(toFront:)}, {UIApplicationWillResignActiveNotification, @selector(toBack:)},
        {UIApplicationWillEnterForegroundNotification, @selector(wakes:)}, {UIApplicationDidEnterBackgroundNotification, @selector(rests:)},
        {UIAccessibilityReduceMotionStatusDidChangeNotification, @selector(surroundingsChanged:)}, {NSCurrentLocaleDidChangeNotification, @selector(languageChanged:)},
        {UITextInputCurrentInputModeDidChangeNotification, @selector(surroundingsChanged:)}};
    for (size_t i = 0; i < sizeof heard / sizeof *heard; i++) [all addObserver:self selector:heard[i].what name:heard[i].name object:nil];
    [self registerForTraitChanges:@[UITraitUserInterfaceStyle.class, UITraitAccessibilityContrast.class, UITraitDisplayScale.class, UITraitLayoutDirection.class] withHandler:^(id<UITraitEnvironment> who, UITraitCollection *before) {
        (void)who, (void)before;
        bn_surroundings_changed();
    }];
    /* The size that the user chose for reading, and bold letters. */
    [self registerForTraitChanges:@[UITraitPreferredContentSizeCategory.class, UITraitLegibilityWeight.class] withHandler:^(id<UITraitEnvironment> who, UITraitCollection *before) {
        (void)who, (void)before;
        bn_fonts_changed();
    }];
}

- (void)dealloc {
    [NSNotificationCenter.defaultCenter removeObserver:self];
    if (!shown) bn_end();
}

- (void)toFront:(NSNotification *)n { (void)n; bn_set_active(YES); }
- (void)toBack:(NSNotification *)n { (void)n; bn_set_active(NO); }
- (void)wakes:(NSNotification *)n { (void)n; bn_rest(NO); bn_run(); }
- (void)rests:(NSNotification *)n { (void)n; bn_rest(YES); }
- (void)surroundingsChanged:(NSNotification *)n { (void)n; bn_push_env(); }
- (void)languageChanged:(NSNotification *)n {
    (void)n;
    NSString *language = NSLocale.preferredLanguages.firstObject;
    if (language) bn_push((BnEvent){.kind = BN_EV_LOCALE, .text = language.UTF8String});
}

/* ---- the keyboard ---- */

/* How much of `view` a keyboard at `frame` covers from below, all of them in the same space. One that
 * floats, or that was moved up, stands over the page like any other window and takes nothing away. */
static double covered(CGRect window, CGRect view, CGRect frame) {
    if (!CGRectIntersectsRect(window, frame) || CGRectGetMaxY(frame) < CGRectGetMaxY(window) - 0.5) return 0;
    if (CGRectGetMaxX(frame) <= CGRectGetMinX(view) || CGRectGetMinX(frame) >= CGRectGetMaxX(view)) return 0;
    return MAX(0, MIN(CGRectGetMaxY(view) - CGRectGetMinY(frame), view.size.height));
}

- (void)keyboardMoves:(NSNotification *)n {
    /* It can come up in the middle of the update that gave a field the focus. */
    if (bn_applying) { dispatch_async(dispatch_get_main_queue(), ^{ [self keyboardMoves:n]; }); return; }
    UIWindow *w = self.view.window;
    if (!w || !bn_stage) return;
    NSValue *end = n.userInfo[UIKeyboardFrameEndUserInfoKey];
    NSNumber *seconds = n.userInfo[UIKeyboardAnimationDurationUserInfoKey], *curve = n.userInfo[UIKeyboardAnimationCurveUserInfoKey];
    double height = 0;
    if (end && ![n.name isEqual:UIKeyboardWillHideNotification]) {
        CGRect frame = [self.view convertRect:end.CGRectValue fromCoordinateSpace:w.screen.coordinateSpace];
        height = covered([self.view convertRect:w.bounds fromView:w], self.view.bounds, frame);
    }
    void (^follow)(void) = ^{
        bn_following = YES;
        bn_set_keyboard(height);
        bn_run();
        bn_keyboard_covers(height);
        bn_following = NO;
    };
    if (seconds.doubleValue <= 0) { follow(); return; }
    UIViewAnimationOptions how = (UIViewAnimationOptions)curve.unsignedIntegerValue << 16 | UIViewAnimationOptionBeginFromCurrentState | UIViewAnimationOptionAllowUserInteraction;
    [UIView animateWithDuration:seconds.doubleValue delay:0 options:how animations:follow completion:nil];
}

/* ---- the bar at the top ---- */

- (BOOL)prefersStatusBarHidden { return _full; }
- (BOOL)prefersHomeIndicatorAutoHidden { return _full; }
- (void)fill:(BOOL)on {
    if (_full == on) return;
    _full = on;
    [self setNeedsStatusBarAppearanceUpdate];
    [self setNeedsUpdateOfHomeIndicatorAutoHidden];
}
@end

void bn_set_title(NSString *s) { bn_stage.window.windowScene.title = s; }
void bn_set_fullscreen(BOOL on) { [shown fill:on]; }
