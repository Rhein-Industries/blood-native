// Ported from nsh crates/nsh-platform-ios/src/{app,surface,system}.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
/* Tells the app about its place on the screen: its size, what the notch and the keyboard take of it, dark
 * and light, and whether anybody looks. The bar at the top and the ways in which the screen may turn are
 * here as well. */
#import "uikit_controller.h"
#import "uikit_host.h"

static __weak BNController *shown;

/* What the app has asked for. It says so once, and it holds for the next controller too. */
static struct {
    BOOL full, hides;                    /* the bar at the top */
    UIStatusBarStyle bar;
    UIUserInterfaceStyle style;
    UIInterfaceOrientationMask turns;    /* 0: all that the app allows */
    NSString *language;                  /* that the app is in, or nil for the user's */
    BOOL back;                           /* only in `noted`: uikit_touch.m keeps this one */
} asked, noted;

@implementation BNController {
    NSData *_saved;
    BOOL _watches;                 /* asks how the device is held, while a page says how the screen may turn */
    UIInterfaceOrientation _usual; /* how the screen stood when that began */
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
    self.overrideUserInterfaceStyle = asked.style;
    bn_set_active(UIApplication.sharedApplication.applicationState == UIApplicationStateActive);
    bn_set_background(UIApplication.sharedApplication.applicationState == UIApplicationStateBackground);
    bn_begin(self.view, _saved);
    _saved = nil;

    NSNotificationCenter *all = NSNotificationCenter.defaultCenter;
    const struct { __unsafe_unretained NSNotificationName name; SEL what; } heard[] = {
        {UIKeyboardWillChangeFrameNotification, @selector(keyboardMoves:)}, {UIKeyboardWillHideNotification, @selector(keyboardMoves:)},
        {UIApplicationDidBecomeActiveNotification, @selector(toFront:)}, {UIApplicationWillResignActiveNotification, @selector(toBack:)},
        {UIApplicationWillEnterForegroundNotification, @selector(wakes:)}, {UIApplicationDidEnterBackgroundNotification, @selector(rests:)},
        {UIApplicationWillTerminateNotification, @selector(ends:)}, {UIApplicationDidReceiveMemoryWarningNotification, @selector(runsShort:)},
        {UIApplicationSignificantTimeChangeNotification, @selector(clockChanged:)}, {NSSystemClockDidChangeNotification, @selector(clockChanged:)}, {NSSystemTimeZoneDidChangeNotification, @selector(clockChanged:)},
        {UIAccessibilityVoiceOverStatusDidChangeNotification, @selector(factsChanged:)},
        {UIAccessibilityReduceMotionStatusDidChangeNotification, @selector(surroundingsChanged:)}, {NSCurrentLocaleDidChangeNotification, @selector(languageChanged:)},
        {UITextInputCurrentInputModeDidChangeNotification, @selector(surroundingsChanged:)}};
    for (size_t i = 0; i < sizeof heard / sizeof *heard; i++) [all addObserver:self selector:heard[i].what name:heard[i].name object:nil];
    [self registerForTraitChanges:@[UITraitUserInterfaceStyle.class, UITraitAccessibilityContrast.class, UITraitDisplayScale.class, UITraitLayoutDirection.class] withHandler:^(id<UITraitEnvironment> who, UITraitCollection *before) {
        (void)who, (void)before;
        bn_surroundings_changed();
    }];
    [self registerForTraitChanges:@[UITraitHorizontalSizeClass.class, UITraitVerticalSizeClass.class] withHandler:^(id<UITraitEnvironment> who, UITraitCollection *before) {
        (void)who, (void)before;
        bn_push_facts();
    }];
    /* The size that the user chose for reading, and bold letters. */
    [self registerForTraitChanges:@[UITraitPreferredContentSizeCategory.class, UITraitLegibilityWeight.class] withHandler:^(id<UITraitEnvironment> who, UITraitCollection *before) {
        (void)who, (void)before;
        bn_fonts_changed();
    }];
}

- (void)viewWillAppear:(BOOL)animated {
    [super viewWillAppear:animated];
    [self dress:asked.style];
}

- (void)dealloc {
    [NSNotificationCenter.defaultCenter removeObserver:self];
    if (_watches) [UIDevice.currentDevice endGeneratingDeviceOrientationNotifications];
    if (!shown) bn_close_stage();
}

- (void)toFront:(NSNotification *)n { (void)n; bn_set_active(YES); }
- (void)toBack:(NSNotification *)n { (void)n; bn_set_active(NO); }
- (void)wakes:(NSNotification *)n {
    (void)n;
    bn_rest(NO);
    bn_set_background(NO);
    /* iOS lets nothing run in an app that is not seen, so for it the device has slept. */
    bn_push_woke();
    bn_push_clock();
    bn_run();
}
/* The app hears of it before it sleeps, for this may be the last that it hears. */
- (void)rests:(NSNotification *)n { (void)n; bn_set_background(YES); bn_run(); bn_rest(YES); }
- (void)ends:(NSNotification *)n { (void)n; bn_leave_asked(BN_CLOSE_TERMINATE); }
- (void)runsShort:(NSNotification *)n { (void)n; bn_forget_images(); }
/* Some of these come from other threads. */
- (void)clockChanged:(NSNotification *)n { (void)n; dispatch_async(dispatch_get_main_queue(), ^{ bn_push_clock(); }); }
- (void)factsChanged:(NSNotification *)n { (void)n; bn_push_facts(); }
- (void)surroundingsChanged:(NSNotification *)n { (void)n; bn_push_env(); }
- (void)languageChanged:(NSNotification *)n {
    (void)n;
    bn_push_language();
    bn_push_facts();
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
        bn_set_keyboard(height, MAX(seconds.doubleValue, 0) * 1000, curve.integerValue);
        bn_run();
        bn_keyboard_covers(height);
        bn_following = NO;
    };
    if (seconds.doubleValue <= 0) { follow(); return; }
    UIViewAnimationOptions how = (UIViewAnimationOptions)curve.unsignedIntegerValue << 16 | UIViewAnimationOptionBeginFromCurrentState | UIViewAnimationOptionAllowUserInteraction;
    [UIView animateWithDuration:seconds.doubleValue delay:0 options:how animations:follow completion:nil];
}

/* ---- the bar at the top ---- */

- (BOOL)prefersStatusBarHidden { return asked.full || asked.hides; }
- (UIStatusBarStyle)preferredStatusBarStyle { return asked.bar; }
- (UIStatusBarAnimation)preferredStatusBarUpdateAnimation { return UIStatusBarAnimationFade; }
- (BOOL)prefersHomeIndicatorAutoHidden { return asked.full; }
- (void)fill:(BOOL)on {
    if (asked.full == on) return;
    asked.full = on;
    [self setNeedsStatusBarAppearanceUpdate];
    [self setNeedsUpdateOfHomeIndicatorAutoHidden];
}
- (void)bar:(UIStatusBarStyle)style hidden:(BOOL)hidden animated:(BOOL)animated {
    asked.bar = style;
    asked.hides = hidden;
    void (^update)(void) = ^{ [self setNeedsStatusBarAppearanceUpdate]; };
    if (animated && bn_may_move()) [UIView animateWithDuration:0.25 animations:update]; else update();
}

/* ---- light and dark ---- */

- (void)dress:(UIUserInterfaceStyle)style {
    asked.style = style;
    self.overrideUserInterfaceStyle = style;
    /* The window of an app that is only this, so that what the system shows in it goes along. */
    UIWindow *w = self.viewIfLoaded.window;
    if (w.rootViewController == self) w.overrideUserInterfaceStyle = style;
}

/* ---- turning ---- */

- (UIInterfaceOrientationMask)supportedInterfaceOrientations { return asked.turns ?: [super supportedInterfaceOrientations]; }

/* How the interface stands when the device is held this way: it turns against the device. One that lies flat says nothing. */
static UIInterfaceOrientation as_held(UIDevice *device) {
    switch (device.orientation) {
    case UIDeviceOrientationPortrait: return UIInterfaceOrientationPortrait;
    case UIDeviceOrientationPortraitUpsideDown: return UIInterfaceOrientationPortraitUpsideDown;
    case UIDeviceOrientationLandscapeLeft: return UIInterfaceOrientationLandscapeRight;
    case UIDeviceOrientationLandscapeRight: return UIInterfaceOrientationLandscapeLeft;
    default: return UIInterfaceOrientationUnknown;
    }
}

/* iOS turns the screen when it stands in a way that is no longer allowed, and leaves it as it is when more is
 * allowed again: that is up to this. */
- (void)turn:(UIInterfaceOrientationMask)which {
    if (which == asked.turns) return;
    UIDevice *device = UIDevice.currentDevice;
    UIWindow *window = self.viewIfLoaded.window;
    UIWindowScene *scene = window.windowScene;
    if (which && !_watches) {
        _watches = YES;
        _usual = scene ? scene.effectiveGeometry.interfaceOrientation : UIInterfaceOrientationUnknown;
        [device beginGeneratingDeviceOrientationNotifications];
    }
    asked.turns = which;
    [self setNeedsUpdateOfSupportedInterfaceOrientations];
    /* The device says it only while it is asked to. */
    UIInterfaceOrientation to = as_held(device);
    if (!which) {
        if (to == UIInterfaceOrientationUnknown) to = _usual;
        if (_watches) [device endGeneratingDeviceOrientationNotifications];
        _watches = NO;
    }
    UIInterfaceOrientationMask one = (UIInterfaceOrientationMask)1 << to;
    /* The screen of an app around this one turns as that says. */
    if (to == UIInterfaceOrientationUnknown || !scene || window.rootViewController != self || !(self.supportedInterfaceOrientations & one) || scene.effectiveGeometry.interfaceOrientation == to) return;
    UIWindowSceneGeometryPreferencesIOS *want = [[UIWindowSceneGeometryPreferencesIOS alloc] initWithInterfaceOrientations:one];
    [scene requestGeometryUpdateWithPreferences:want errorHandler:^(NSError *e) { (void)e; /* it stays as it is */ }];
}
@end

void bn_nothing_asked(void) {
    bn_set_fullscreen(NO);
    bn_set_status_bar(0, NO, NO);
    bn_set_appearance(0);
    bn_set_orientations(0);
    bn_set_language(nil);
}

void bn_note_asked(void) {
    noted = asked;
    noted.back = bn_wants_back();
}

void bn_asked_as_noted(void) {
    [shown fill:noted.full];
    if (asked.bar != noted.bar || asked.hides != noted.hides) [shown bar:noted.bar hidden:noted.hides animated:NO];
    if (asked.style != noted.style) [shown dress:noted.style];
    [shown turn:noted.turns];
    if (bn_wants_back() != noted.back) bn_want_back(noted.back);
    bn_set_language(noted.language);
}

void bn_set_language(NSString *tag) {
    asked.language = tag.length ? tag : nil;
    bn_words_changed();
}
NSString *bn_language(void) { return asked.language ?: NSBundle.mainBundle.preferredLocalizations.firstObject; }

void bn_set_title(NSString *s) { bn_stage.window.windowScene.title = s; }
void bn_set_fullscreen(BOOL on) { [shown fill:on]; }
void bn_set_appearance(uint8_t look) { [shown dress:look == 1 ? UIUserInterfaceStyleLight : look == 2 ? UIUserInterfaceStyleDark : UIUserInterfaceStyleUnspecified]; }
UIUserInterfaceStyle bn_appearance(void) { return asked.style; }
void bn_set_status_bar(uint8_t text, BOOL hidden, BOOL animated) {
    [shown bar:text == 1 ? UIStatusBarStyleLightContent : text == 2 ? UIStatusBarStyleDarkContent : UIStatusBarStyleDefault hidden:hidden animated:animated];
}

/* The wire says where the top of the device is, and UIKit where its lower end is, as on phones with a button. */
void bn_set_orientations(uint32_t which) {
    [shown turn:(which & BN_PORTRAIT ? UIInterfaceOrientationMaskPortrait : 0) | (which & BN_PORTRAIT_UPSIDE_DOWN ? UIInterfaceOrientationMaskPortraitUpsideDown : 0)
        | (which & BN_LANDSCAPE_LEFT ? UIInterfaceOrientationMaskLandscapeRight : 0) | (which & BN_LANDSCAPE_RIGHT ? UIInterfaceOrientationMaskLandscapeLeft : 0)];
}
