#import "imitation.h"
#include <cairo.h>
#include <objc/runtime.h>
#include <math.h>
#include <unistd.h>
BOOL fake_moving;
void (^fake_moved)(id);
FakeWorld fake = {.w = 390,
                  .h = 844,
                  .safe = {47, 0, 34, 0},
                  .idiom = 0,
                  .across = 1,
                  .down = 2,
                  .body = 17,
                  .held = UIDeviceOrientationPortrait,
                  .shown = UIInterfaceOrientationPortrait,
                  .net = "wifi"};
NSMutableArray<NSString *> *fake_log;
UIWindow *fake_window;
#define LOG(...) [fake_log addObject:[NSString stringWithFormat:__VA_ARGS__]]
const CGRect CGRectNull = {{INFINITY, INFINITY}, {0, 0}};
NSNotificationName const FakeClock = @"clock";
CGRect CGRectIntersection(CGRect a, CGRect b) {
    if (CGRectIsNull(a) || CGRectIsNull(b)) return CGRectNull;
    CGFloat x = MAX(a.origin.x, b.origin.x), y = MAX(a.origin.y, b.origin.y), r = MIN(CGRectGetMaxX(a), CGRectGetMaxX(b)), t = MIN(CGRectGetMaxY(a), CGRectGetMaxY(b));
    return r < x || t < y ? CGRectNull : CGRectMake(x, y, r - x, t - y);
}
bool CGAffineTransformEqualToTransform(CGAffineTransform a, CGAffineTransform b) { return !memcmp(&a, &b, sizeof a); }
@implementation NSProcessInfo (Apple)
- (BOOL)isiOSAppOnMac {
    return NO;
}
@end
@implementation NSValue (UI)
- (CGRect)CGRectValue {
    return self.rectValue;
}
@end

/* ---- dispatch, network, clocks ---- */
@interface FakeCall : NSObject {
  @public
    dispatch_block_t b;
}
@end
@implementation FakeCall
- (void)go {
    @autoreleasepool {
        b();
    }
}
@end
dispatch_queue_t dispatch_get_main_queue(void) { return (id)NSRunLoop.mainRunLoop; }
dispatch_queue_t dispatch_get_global_queue(intptr_t w, uintptr_t f) {
    (void)w, (void)f;
    return nil;
}
dispatch_time_t dispatch_time(dispatch_time_t w, int64_t d) { return w + (uint64_t)d; }
void dispatch_after(dispatch_time_t w, dispatch_queue_t q, dispatch_block_t b) {
    (void)q;
    FakeCall *c = [FakeCall new];
    c->b = [b copy];
    [c performSelector:@selector(go) withObject:nil afterDelay:(double)w / 1e9];
}
void dispatch_async(dispatch_queue_t q, dispatch_block_t b) {
    (void)q;
    FakeCall *c = [FakeCall new];
    c->b = [b copy];
    [c performSelectorOnMainThread:@selector(go) withObject:nil waitUntilDone:NO modes:@[ NSRunLoopCommonModes, NSDefaultRunLoopMode ]];
}
@interface FakeGroup : NSObject {
  @public
    int n;
    dispatch_block_t b;
}
@end
@implementation FakeGroup
@end
dispatch_group_t dispatch_group_create(void) { return [FakeGroup new]; }
void dispatch_group_enter(dispatch_group_t g) { ((FakeGroup *)g)->n++; }
static void group_look(FakeGroup *g) {
    if (g->n == 0 && g->b) {
        dispatch_async(nil, g->b);
        g->b = nil;
    }
}
void dispatch_group_leave(dispatch_group_t g) {
    ((FakeGroup *)g)->n--;
    group_look((FakeGroup *)g);
}
void dispatch_group_notify(dispatch_group_t g, dispatch_queue_t q, dispatch_block_t b) {
    (void)q;
    ((FakeGroup *)g)->b = [b copy];
    group_look((FakeGroup *)g);
}
@interface FakeNet : NSObject {
  @public
    void (^h)(nw_path_t);
}
@end
@implementation FakeNet
@end
nw_path_monitor_t nw_path_monitor_create(void) { return [FakeNet new]; }
void nw_path_monitor_set_queue(nw_path_monitor_t m, dispatch_queue_t q) { (void)m, (void)q; }
void nw_path_monitor_set_update_handler(nw_path_monitor_t m, void (^h)(nw_path_t)) { ((FakeNet *)m)->h = [h copy]; }
void nw_path_monitor_start(nw_path_monitor_t m) {
    dispatch_async(nil, ^{ ((FakeNet *)m)->h(@"path"); });
}
nw_path_status_t nw_path_get_status(nw_path_t p) {
    (void)p;
    return strcmp(fake.net, "none") ? nw_path_status_satisfied : nw_path_status_unsatisfied;
}
bool nw_path_uses_interface_type(nw_path_t p, nw_interface_type_t t) {
    (void)p;
    return !strcmp(fake.net, t == nw_interface_type_wifi ? "wifi" : t == nw_interface_type_cellular ? "cellular" : t == nw_interface_type_wired ? "wired" : "?");
}
bool nw_path_is_expensive(nw_path_t p) {
    (void)p;
    return !strcmp(fake.net, "cellular");
}
bool nw_path_is_constrained(nw_path_t p) {
    (void)p;
    return false;
}
@implementation CADisplayLink {
    NSTimer *_t;
    id _to;
    SEL _s;
}
+ (CADisplayLink *)displayLinkWithTarget:(id)t selector:(SEL)s {
    CADisplayLink *l = [self new];
    l->_to = t;
    l->_s = s;
    return l;
}
- (void)tick:(NSTimer *)t {
    (void)t;
    ((void (*)(id, SEL, id))[_to methodForSelector:_s])(_to, _s, self);
}
- (void)addToRunLoop:(NSRunLoop *)l forMode:(NSRunLoopMode)m {
    _t = [NSTimer timerWithTimeInterval:1.0 / 60 target:self selector:@selector(tick:) userInfo:nil repeats:YES];
    [l addTimer:_t forMode:m];
    [l addTimer:_t forMode:NSDefaultRunLoopMode];
}
- (void)invalidate {
    [_t invalidate];
    _t = nil;
    _to = nil;
}
@end
void fake_wait(double s) {
    NSDate *end = [NSDate dateWithTimeIntervalSinceNow:s];
    while (end.timeIntervalSinceNow > 0) @autoreleasepool {
            [NSRunLoop.mainRunLoop runMode:NSDefaultRunLoopMode beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.004]];
        }
}

/* ---- fonts, colors, pictures ---- */
UIFontWeight const UIFontWeightUltraLight = -0.8, UIFontWeightThin = -0.6, UIFontWeightLight = -0.4, UIFontWeightRegular = 0, UIFontWeightMedium = 0.23, UIFontWeightSemibold = 0.3,
                   UIFontWeightBold = 0.4, UIFontWeightHeavy = 0.56, UIFontWeightBlack = 0.62;
UIFontTextStyle const UIFontTextStyleBody = @"body";
UIFontDescriptorSystemDesign const UIFontDescriptorSystemDesignSerif = @"serif", UIFontDescriptorSystemDesignRounded = @"rounded";
NSString *const UIFontDescriptorFamilyAttribute = @"NSFontFamilyAttribute", *const UIFontDescriptorTraitsAttribute = @"NSCTFontTraitsAttribute",
                *const UIFontWeightTrait = @"NSCTFontWeightTrait", *const UIFontDescriptorCascadeListAttribute = @"NSCTFontCascadeListAttribute";
@implementation NSFont (UI)
- (CGFloat)lineHeight {
    return self.ascender - self.descender;
}
+ (UIFont *)preferredFontForTextStyle:(UIFontTextStyle)s {
    (void)s;
    return [NSFont systemFontOfSize:fake.body];
}
@end
@implementation NSFontDescriptor (UI)
- (UIFontDescriptor *)fontDescriptorWithDesign:(UIFontDescriptorSystemDesign)d {
    (void)d;
    return nil;
}
@end
CTFontRef CTFontCreateCopyWithSymbolicTraits(CTFontRef f, CGFloat size, const CGAffineTransform *m, CTFontSymbolicTraits v, CTFontSymbolicTraits k) {
    (void)size, (void)m, (void)v, (void)k;
    return (__bridge_retained CTFontRef)[[NSFontManager sharedFontManager] convertFont:(__bridge NSFont *)f toHaveTrait:NSItalicFontMask];
}
static NSColor *now_color;
static NSColor *rgb(double r, double g, double b, double a) { return [NSColor colorWithCalibratedRed:r green:g blue:b alpha:a]; }
@implementation NSColor (UI)
+ (UIColor *)systemBlueColor {
    return rgb(0, 0.48, 1, 1);
}
+ (UIColor *)systemBackgroundColor {
    return fake.dark ? rgb(0, 0, 0, 1) : rgb(1, 1, 1, 1);
}
+ (UIColor *)secondaryLabelColor {
    return rgb(0.5, 0.5, 0.55, 1);
}
+ (UIColor *)colorWithRed:(CGFloat)r green:(CGFloat)g blue:(CGFloat)b alpha:(CGFloat)a {
    return rgb(r, g, b, a);
}
- (BOOL)getRed:(CGFloat *)r green:(CGFloat *)g blue:(CGFloat *)b alpha:(CGFloat *)a {
    NSColor *c = [self colorUsingColorSpaceName:NSDeviceRGBColorSpace];
    if (!c) return NO;
    *r = c.redComponent;
    *g = c.greenComponent;
    *b = c.blueComponent;
    *a = c.alphaComponent;
    return YES;
}
- (CGColorRef)CGColor {
    CGFloat p[4] = {0, 0, 0, 1};
    NSColor *q = [self colorUsingColorSpaceName:NSDeviceRGBColorSpace];
    if (q) {
        p[0] = q.redComponent;
        p[1] = q.greenComponent;
        p[2] = q.blueComponent;
        p[3] = q.alphaComponent;
    }
    CGColorRef c = CGColorCreateSRGB(p[0], p[1], p[2], p[3]);
    static NSMutableArray *keep;
    if (!keep) keep = [NSMutableArray array];
    [keep addObject:(__bridge_transfer id)(void *)c];
    return c;
}
- (UIColor *)resolvedColorWithTraitCollection:(UITraitCollection *)t {
    (void)t;
    return self;
}
- (void)fake_set {
    now_color = self;
}
+ (NSColor *)fake_label {
    return fake.dark ? rgb(1, 1, 1, 1) : rgb(0, 0, 0, 1);
}
@end
static CGContextRef pushed[16];
static int depth;
void UIGraphicsPushContext(CGContextRef c) { pushed[depth++] = c; }
void UIGraphicsPopContext(void) { depth--; }
void UIRectFillUsingBlendMode(CGRect r, CGBlendMode m) {
    (void)m;
    CGContextSetFillColorWithColor(pushed[depth - 1], now_color.CGColor);
    CGContextFillRect(pushed[depth - 1], r);
}
@implementation NSLayoutManager (Fake)
- (void)fake_draw:(NSRange)g at:(NSPoint)p {
    if (!depth || !g.length) return;
    CGContextRef c = pushed[depth - 1];
    NSRange run;
    for (NSUInteger i = g.location; i < NSMaxRange(g); i = MAX(NSMaxRange(run), i + 1)) {
        NSRect f = [self lineFragmentRectForGlyphAtIndex:i effectiveRange:&run];
        NSPoint at = [self locationForGlyphAtIndex:i];
        NSRange chars = [self characterRangeForGlyphRange:NSIntersectionRange(run, g) actualGlyphRange:NULL];
        NSMutableAttributedString *s = [[self.textStorage attributedSubstringFromRange:chars] mutableCopy];
        [s enumerateAttribute:NSForegroundColorAttributeName
                      inRange:NSMakeRange(0, s.length)
                      options:0
                   usingBlock:^(NSColor *k, NSRange r, BOOL *stop) {
                       (void)r, (void)stop;
                       if (k) CGContextSetFillColorWithColor(c, k.CGColor);
                   }];
        NSString *t = [s.string stringByTrimmingCharactersInSet:NSCharacterSet.newlineCharacterSet];
        NSAttributedString *one = [s attributedSubstringFromRange:NSMakeRange(0, t.length)];
        if (!one.length) continue;
        CTLineRef l = CTLineCreateWithAttributedString((__bridge CFAttributedStringRef)one);
        CGContextSaveGState(c);
        CGContextTranslateCTM(c, p.x + f.origin.x + at.x, p.y + f.origin.y + at.y);
        CGContextScaleCTM(c, 1, -1);
        CGContextSetTextPosition(c, 0, 0);
        CTLineDraw(l, c);
        CGContextRestoreGState(c);
        CFRelease(l);
    }
}
@end
static void draw_words(CGContextRef c, NSString *s, NSFont *f, NSColor *k, CGPoint base) {
    if (!s.length) return;
    CTLineRef l = CTLineCreateWithAttributedString((__bridge CFAttributedStringRef)[[NSAttributedString alloc] initWithString:s attributes:@{NSFontAttributeName : f}]);
    CGContextSaveGState(c);
    CGContextSetFillColorWithColor(c, k.CGColor);
    CGContextTranslateCTM(c, base.x, base.y);
    CGContextScaleCTM(c, 1, -1);
    CGContextSetTextPosition(c, 0, 0);
    CTLineDraw(l, c);
    CGContextRestoreGState(c);
    CFRelease(l);
}
static void swap(Class c, SEL a, SEL b) { method_exchangeImplementations(class_getInstanceMethod(c, a), class_getInstanceMethod(c, b)); }
@implementation UIImage {
    NSImage *_i;
}
+ (UIImage *)imageWithData:(NSData *)d {
    NSImage *i = [[NSImage alloc] initWithData:d];
    if (!i) return nil;
    UIImage *u = [self new];
    u->_i = i;
    return u;
}
+ (UIImage *)systemImageNamed:(NSString *)n {
    (void)n;
    return [self new];
}
- (CGFloat)scale {
    return 1;
}
- (CGSize)size {
    return _i.size;
}
- (CGImageRef)CGImage {
    return [_i CGImageForProposedRect:NULL context:nil hints:nil];
}
- (void)drawInRect:(CGRect)r {
    (void)r;
}
@end
#define EMPTY(n)                                                                                                                                                                   \
    @implementation n                                                                                                                                                              \
    @end
@implementation UIGraphicsImageRendererFormat
+ (instancetype)preferredFormat {
    return [self new];
}
@end
EMPTY(UIGraphicsImageRendererContext)
@implementation UIGraphicsImageRenderer
- (instancetype)initWithSize:(CGSize)s format:(UIGraphicsImageRendererFormat *)f {
    (void)s, (void)f;
    return [super init];
}
- (UIImage *)imageWithActions:(void (^)(UIGraphicsImageRendererContext *))a {
    (void)a;
    return nil;
}
@end
@implementation CIImage
+ (CIImage *)imageWithCGImage:(CGImageRef)i {
    (void)i;
    return [self new];
}
- (CGRect)extent {
    return CGRectZero;
}
- (CIImage *)imageByClampingToExtent {
    return self;
}
- (CIImage *)imageByApplyingGaussianBlurWithSigma:(double)s {
    (void)s;
    return self;
}
@end
@implementation CIContext
+ (CIContext *)context {
    return [self new];
}
- (CGImageRef)createCGImage:(CIImage *)i fromRect:(CGRect)r {
    (void)i, (void)r;
    return NULL;
}
@end

/* ---- traits ---- */
@implementation UITraitCollection
- (CGFloat)displayScale {
    return 2;
}
- (UIUserInterfaceStyle)userInterfaceStyle {
    UIUserInterfaceStyle s = fake_window.rootViewController.overrideUserInterfaceStyle;
    return s ?: fake.dark ? UIUserInterfaceStyleDark : UIUserInterfaceStyleLight;
}
- (UIUserInterfaceSizeClass)horizontalSizeClass {
    return fake.across;
}
- (UIUserInterfaceSizeClass)verticalSizeClass {
    return fake.down;
}
- (UIAccessibilityContrast)accessibilityContrast {
    return fake.contrast ? UIAccessibilityContrastHigh : UIAccessibilityContrastNormal;
}
- (void)performAsCurrentTraitCollection:(void (^)(void))a {
    a();
}
@end
EMPTY(UITraitUserInterfaceStyle)
EMPTY(UITraitAccessibilityContrast) EMPTY(UITraitDisplayScale) EMPTY(UITraitLayoutDirection) EMPTY(UITraitPreferredContentSizeCategory) EMPTY(UITraitLegibilityWeight)
    EMPTY(UITraitHorizontalSizeClass) EMPTY(UITraitVerticalSizeClass)

    /* ---- responders ---- */
    static __weak UIResponder *first;
UIResponder *fake_first(void) { return first; }
@implementation UIResponder {
    NSUndoManager *_undo;
}
- (UIResponder *)nextResponder {
    return nil;
}
- (BOOL)canBecomeFirstResponder {
    return NO;
}
- (BOOL)isFirstResponder {
    return first == self;
}
- (NSUndoManager *)undoManager {
    return _undo ?: (_undo = [NSUndoManager new]);
}
- (NSArray *)keyCommands {
    return nil;
}
- (BOOL)becomeFirstResponder {
    if (first == self) return YES;
    if (!self.canBecomeFirstResponder) return NO;
    UIResponder *was = first;
    if (was && ![was resignFirstResponder]) return NO;
    first = self;
    return YES;
}
- (BOOL)resignFirstResponder {
    if (first == self) first = nil;
    return YES;
}
- (void)reloadInputViews {
    LOG(@"keyboard anew");
}
- (BOOL)canPerformAction:(SEL)a withSender:(id)s {
    (void)a, (void)s;
    return NO;
}
- (void)pressesBegan:(NSSet *)p withEvent:(UIPressesEvent *)e {
    [self.nextResponder pressesBegan:p withEvent:e];
}
- (void)pressesEnded:(NSSet *)p withEvent:(UIPressesEvent *)e {
    [self.nextResponder pressesEnded:p withEvent:e];
}
- (void)pressesCancelled:(NSSet *)p withEvent:(UIPressesEvent *)e {
    [self.nextResponder pressesCancelled:p withEvent:e];
}
@end
#define BITS(n, v) UIAccessibilityTraits n = v;
BITS(UIAccessibilityTraitNone, 0)
BITS(UIAccessibilityTraitButton, 1) BITS(UIAccessibilityTraitLink, 2) BITS(UIAccessibilityTraitSearchField, 4) BITS(UIAccessibilityTraitImage, 8)
    BITS(UIAccessibilityTraitHeader, 16) BITS(UIAccessibilityTraitAdjustable, 32) BITS(UIAccessibilityTraitUpdatesFrequently, 64) BITS(UIAccessibilityTraitStaticText, 128)
        BITS(UIAccessibilityTraitNotEnabled, 256) BITS(UIAccessibilityTraitSelected, 512) BITS(UIAccessibilityTraitKeyboardKey, 1024)
            BITS(UIAccessibilityTraitSummaryElement, 2048) UIAccessibilityNotifications UIAccessibilityAnnouncementNotification = 1,
                                                                                        UIAccessibilityScreenChangedNotification = 2, UIAccessibilityLayoutChangedNotification = 3;
UIAccessibilityPriority const UIAccessibilityPriorityHigh = @"high", UIAccessibilityPriorityDefault = @"default", UIAccessibilityPriorityLow = @"low";
NSString *const UIAccessibilitySpeechAttributeAnnouncementPriority = @"priority";
void UIAccessibilityPostNotification(UIAccessibilityNotifications n, id a) {
    if ([a isKindOfClass:[NSAttributedString class]])
        LOG(@"say %@: %@", [a attribute:UIAccessibilitySpeechAttributeAnnouncementPriority atIndex:0 effectiveRange:NULL], [a string]);
    else LOG(@"post %u %@", n, [a respondsToSelector:@selector(accessibilityLabel)] ? [a accessibilityLabel] : @"");
}
BOOL UIAccessibilityIsVoiceOverRunning(void) { return fake.reader; }
BOOL UIAccessibilityIsReduceMotionEnabled(void) { return fake.still; }
CGRect UIAccessibilityConvertFrameToScreenCoordinates(CGRect r, UIView *v) { return [fake_window convertRect:r fromView:v]; }
@implementation UIAccessibilityCustomAction
- (instancetype)initWithName:(NSString *)n actionHandler:(UIAccessibilityCustomActionHandler)h {
    if ((self = [super init])) {
        _name = n;
        _actionHandler = [h copy];
    }
    return self;
}
@end
#define SPOKEN_IS                                                                                                                                                                  \
    @synthesize accessibilityLabel, accessibilityHint, accessibilityValue, accessibilityIdentifier, accessibilityTraits, accessibilityFrame, accessibilityActivationPoint,         \
        isAccessibilityElement, accessibilityElementsHidden, accessibilityViewIsModal, accessibilityElements, accessibilityContainerType, accessibilityCustomActions;              \
    -(BOOL)accessibilityActivate {                                                                                                                                                 \
        return NO;                                                                                                                                                                 \
    }                                                                                                                                                                              \
    -(void)accessibilityIncrement{} - (void)accessibilityDecrement{} - (BOOL)accessibilityPerformEscape {                                                                          \
        return NO;                                                                                                                                                                 \
    }                                                                                                                                                                              \
    -(BOOL)accessibilityPerformMagicTap {                                                                                                                                          \
        return NO;                                                                                                                                                                 \
    }
@implementation UIAccessibilityElement
SPOKEN_IS
- (instancetype)initWithAccessibilityContainer:(id)c {
    (void)c;
    return [super init];
}
@end

/* ---- views ---- */
static double inherited;
@interface UIView () {
  @public
    NSMutableArray<UIView *> *_subs;
    __weak UIView *_up;
    CGRect _b;
    CGPoint _c;
    CGAffineTransform _t;
    BOOL _hid;
    NSMutableArray *_rec;
    UITraitCollection *_traits;
    NSMutableArray *_inter;
}
@end
@interface UIGestureRecognizer () {
  @public
    __weak id _to;
    SEL _act;
    __weak UIView *_on;
    CGPoint _at, _moved, _speed;
    UIGestureRecognizerState _st;
}
@end
@implementation UIView
SPOKEN_IS
@synthesize layer = _layer;
- (instancetype)init {
    return [self initWithFrame:CGRectZero];
}
- (instancetype)initWithFrame:(CGRect)f {
    if ((self = [super init])) {
        _layer = [CALayer layer];
        _layer.contentsScale = 2;
        _layer.delegate = self;
        _subs = [NSMutableArray array];
        _rec = [NSMutableArray array];
        _inter = [NSMutableArray array];
        _t = CGAffineTransformIdentity;
        _userInteractionEnabled = YES;
        _traits = [UITraitCollection new];
        self.frame = f;
    }
    return self;
}
- (UITraitCollection *)traitCollection {
    return _traits;
}
- (CGRect)bounds {
    return _b;
}
- (void)setBounds:(CGRect)b {
    CGSize was = _b.size;
    _b = b;
    _layer.bounds = b;
    if (CGSizeEqualToSize(was, b.size)) return;
    for (UIView *v in _subs) {
        CGRect f = v.frame;
        if (v.autoresizingMask & 2) f.size.width += b.size.width - was.width;
        if (v.autoresizingMask & 16) f.size.height += b.size.height - was.height;
        if (v.autoresizingMask) v.frame = f;
    }
    [self layoutSubviews];
}
- (CGPoint)center {
    return _layer.position;
}
- (void)setCenter:(CGPoint)p {
    _layer.position = p;
}
- (CGAffineTransform)transform {
    return _t;
}
- (void)setTransform:(CGAffineTransform)t {
    _t = t;
    _layer.transform = CATransform3DMakeAffineTransform(t);
}
- (CGRect)frame {
    return [self toUp:_b];
}
- (void)setFrame:(CGRect)f {
    self.bounds = (CGRect){_b.origin, f.size};
    CGPoint a = _layer.anchorPoint;
    self.center = CGPointMake(f.origin.x + a.x * f.size.width, f.origin.y + a.y * f.size.height);
}
- (CGAffineTransform)up {
    CGPoint a = _layer.anchorPoint, c = self.center;
    return CGAffineTransformTranslate(CGAffineTransformConcat(_t, CGAffineTransformMakeTranslation(c.x, c.y)), -a.x * _b.size.width - _b.origin.x,
                                      -a.y * _b.size.height - _b.origin.y);
}
- (CGRect)toUp:(CGRect)r {
    return CGRectApplyAffineTransform(r, [self up]);
}
- (CGFloat)alpha {
    return _layer.opacity;
}
- (void)setAlpha:(CGFloat)a {
    _layer.opacity = (float)a;
}
- (BOOL)isHidden {
    return _hid;
}
- (void)setHidden:(BOOL)h {
    _hid = h;
    _layer.hidden = h;
}
- (BOOL)clipsToBounds {
    return _layer.masksToBounds;
}
- (void)setClipsToBounds:(BOOL)c {
    _layer.masksToBounds = c;
}
- (void)setBackgroundColor:(UIColor *)c {
    _backgroundColor = c;
    _layer.backgroundColor = c.CGColor;
}
- (UIView *)superview {
    return _up;
}
- (UIResponder *)nextResponder {
    return _up;
}
- (NSArray *)subviews {
    return [_subs copy];
}
- (UIWindow *)window {
    UIView *v = self;
    while (v && ![v isKindOfClass:[UIWindow class]]) v = v->_up;
    return (UIWindow *)v;
}
- (UIEdgeInsets)safeAreaInsets {
    return self.window ? fake.safe : UIEdgeInsetsMake(0, 0, 0, 0);
}
- (CGSize)intrinsicContentSize {
    return CGSizeMake(-1, -1);
}
- (UIUserInterfaceLayoutDirection)effectiveUserInterfaceLayoutDirection {
    return fake.rtl;
}
+ (NSTimeInterval)inheritedAnimationDuration {
    return inherited;
}
- (void)told {
    [self didMoveToWindow];
    for (UIView *v in self.subviews) [v told];
}
- (void)relayer {
    NSMutableArray *own = [NSMutableArray array];
    for (CALayer *l in _layer.sublayers)
        if (![_subs filteredArrayUsingPredicate:[NSPredicate predicateWithFormat:@"layer == %@", l]].count) [own addObject:l];
    for (UIView *v in _subs) {
        if (v->_layer.superlayer != _layer) [_layer addSublayer:v->_layer];
        [own addObject:v->_layer];
    }
    [_layer setValue:own forKey:@"layers"];
}
- (void)put:(UIView *)v at:(NSUInteger)i {
    UIWindow *was = v.window;
    BOOL here = v->_up == self;
    if (here) {
        NSUInteger k = [_subs indexOfObject:v];
        [_subs removeObjectAtIndex:k];
        if (k < i) i--;
    } else if (v->_up) {
        [v->_up->_subs removeObject:v];
        [v->_layer removeFromSuperlayer];
    }
    [_subs insertObject:v atIndex:MIN(i, _subs.count)];
    v->_up = self;
    [self relayer];
    if (v.window != was) [v told];
}
- (void)addSubview:(UIView *)v {
    [self put:v at:_subs.count];
}
- (void)insertSubview:(UIView *)v atIndex:(NSInteger)i {
    [self put:v at:(NSUInteger)i];
}
- (void)insertSubview:(UIView *)v aboveSubview:(UIView *)s {
    [self put:v at:[_subs indexOfObject:s] + 1];
}
- (void)removeFromSuperview {
    if (!_up) return;
    for (UIResponder *r = first; r; r = r.nextResponder)
        if (r == self) {
            [first resignFirstResponder];
            break;
        }
    [_up->_subs removeObject:self];
    [_layer removeFromSuperlayer];
    _up = nil;
    [self told];
}
- (void)didMoveToWindow {
}
- (void)layoutSubviews {
}
- (void)layoutIfNeeded {
}
- (void)safeAreaInsetsDidChange {
}
- (CGSize)sizeThatFits:(CGSize)s {
    (void)s;
    CGSize i = self.intrinsicContentSize;
    return CGSizeMake(MAX(i.width, 0), MAX(i.height, 0));
}
- (CGRect)frameForAlignmentRect:(CGRect)r {
    return r;
}
- (BOOL)pointInside:(CGPoint)p withEvent:(UIEvent *)e {
    (void)e;
    return CGRectContainsPoint(_b, p);
}
- (UIView *)hitTest:(CGPoint)p withEvent:(UIEvent *)e {
    if (_hid || self.alpha < 0.01 || !_userInteractionEnabled || ![self pointInside:p withEvent:e]) return nil;
    for (UIView *v in _subs.reverseObjectEnumerator) {
        UIView *f = [v hitTest:[v convertPoint:p fromView:self] withEvent:e];
        if (f) return f;
    }
    return self;
}
- (CGAffineTransform)toWindow {
    CGAffineTransform t = CGAffineTransformIdentity;
    for (UIView *v = self; v; v = v->_up) t = CGAffineTransformConcat(t, [v up]);
    return t;
}
- (CGPoint)convertPoint:(CGPoint)p fromView:(UIView *)v {
    CGAffineTransform t = CGAffineTransformConcat(v ? [v toWindow] : CGAffineTransformIdentity, CGAffineTransformInvert([self toWindow]));
    return CGPointApplyAffineTransform(p, t);
}
- (CGPoint)convertPoint:(CGPoint)p toView:(UIView *)v {
    return [v convertPoint:p fromView:self];
}
- (CGRect)convertRect:(CGRect)r fromView:(UIView *)v {
    CGAffineTransform t = CGAffineTransformConcat(v ? [v toWindow] : CGAffineTransformIdentity, CGAffineTransformInvert([self toWindow]));
    return CGRectApplyAffineTransform(r, t);
}
- (CGRect)convertRect:(CGRect)r toView:(UIView *)v {
    return [v convertRect:r fromView:self];
}
- (CGRect)convertRect:(CGRect)r fromCoordinateSpace:(id)s {
    (void)s;
    return [self convertRect:r fromView:fake_window];
}
- (void)addGestureRecognizer:(UIGestureRecognizer *)g {
    [_rec addObject:g];
    g->_on = self;
}
- (NSArray *)gestureRecognizers {
    return _rec;
}
- (void)setGestureRecognizers:(NSArray *)g {
    _rec = [g mutableCopy];
}
- (void)addInteraction:(id)i {
    [_inter addObject:i];
}
- (BOOL)gestureRecognizerShouldBegin:(UIGestureRecognizer *)g {
    (void)g;
    return YES;
}
+ (void)animateWithDuration:(NSTimeInterval)d delay:(NSTimeInterval)w options:(UIViewAnimationOptions)o animations:(void (^)(void))a completion:(void (^)(BOOL))c {
    (void)w, (void)o;
    double was = inherited;
    inherited = d;
    a();
    inherited = was;
    if (c) c(YES);
}
+ (void)animateWithDuration:(NSTimeInterval)d animations:(void (^)(void))a {
    [self animateWithDuration:d delay:0 options:0 animations:a completion:nil];
}
@end
@implementation UIScreen
- (id)coordinateSpace {
    return fake_window;
}
@end
@implementation UIWindow {
    UIScreen *_s;
}
- (instancetype)initWithWindowScene:(UIWindowScene *)s {
    if ((self = [super initWithFrame:CGRectMake(0, 0, fake.w, fake.h)])) {
        _windowScene = s;
        _s = [UIScreen new];
        fake_window = self;
    }
    return self;
}
- (UIScreen *)screen {
    return _s;
}
- (BOOL)isKeyWindow {
    return YES;
}
- (void)setRootViewController:(UIViewController *)c {
    [_rootViewController.viewIfLoaded removeFromSuperview];
    _rootViewController = c;
}
- (void)makeKeyAndVisible {
    UIViewController *c = _rootViewController;
    UIView *v = c.view;
    v.frame = self.bounds;
    v.autoresizingMask = 18;
    [c viewWillAppear:NO];
    [self addSubview:v];
}
@end
@implementation UILabel
@end

/* ---- controls ---- */
@implementation UIControl {
    NSMutableArray *_acts;
}
- (instancetype)initWithFrame:(CGRect)f {
    if ((self = [super initWithFrame:f])) _enabled = YES;
    return self;
}
- (void)addTarget:(id)t action:(SEL)a forControlEvents:(UIControlEvents)e {
    if (!_acts) _acts = [NSMutableArray array];
    __weak id w = t;
    [_acts addObject:@[ ^id { return w; }, NSStringFromSelector(a), @(e) ]];
}
- (void)sendActionsForControlEvents:(UIControlEvents)e {
    for (NSArray *a in [_acts copy])
        if ([a[2] unsignedIntegerValue] & e) {
            id t = ((id(^)(void))a[0])();
            SEL s = NSSelectorFromString(a[1]);
            if (t) ((void (*)(id, SEL, id))[t methodForSelector:s])(t, s, self);
        }
}
- (void)fakeTap {
    [self sendActionsForControlEvents:UIControlEventPrimaryActionTriggered];
}
@end
EMPTY(UIBackgroundConfiguration)
@implementation UIButtonConfiguration
- (instancetype)init {
    if ((self = [super init])) _background = [UIBackgroundConfiguration new];
    return self;
}
+ (instancetype)plainButtonConfiguration {
    return [self new];
}
+ (instancetype)borderedButtonConfiguration {
    return [self new];
}
@end
@implementation UIButton {
    UILabel *_l;
}
+ (instancetype)buttonWithType:(UIButtonType)t {
    (void)t;
    return [[self alloc] initWithFrame:CGRectZero];
}
- (UILabel *)titleLabel {
    if (!_l) {
        _l = [[UILabel alloc] initWithFrame:CGRectMake(12, 7, 60, 20)];
        _l.font = [UIFont systemFontOfSize:15];
        [self addSubview:_l];
    }
    return _l;
}
- (CGSize)intrinsicContentSize {
    return CGSizeMake(24 + [_configuration.title sizeWithAttributes:@{NSFontAttributeName : [UIFont systemFontOfSize:15]}].width, 34);
}
- (void)drawLayer:(CALayer *)l inContext:(CGContextRef)c {
    draw_words(c, _configuration.title, [UIFont systemFontOfSize:15], UIColor.systemBlueColor, CGPointMake(12, l.bounds.size.height / 2 + 5));
}
@end
@implementation UISwitch
- (void)setOn:(BOOL)on animated:(BOOL)a {
    (void)a;
    self.on = on;
}
- (CGSize)intrinsicContentSize {
    return CGSizeMake(51, 31);
}
- (void)fakeTap {
    self.on = !self.on;
    [self sendActionsForControlEvents:UIControlEventValueChanged];
}
- (void)drawLayer:(CALayer *)l inContext:(CGContextRef)c {
    (void)l;
    CGContextSetFillColorWithColor(c, (self.on ? rgb(0.2, 0.8, 0.35, 1) : rgb(0.85, 0.85, 0.87, 1)).CGColor);
    CGContextFillRect(c, CGRectMake(0, 0, 51, 31));
    CGContextSetFillColorWithColor(c, rgb(1, 1, 1, 1).CGColor);
    CGContextFillRect(c, CGRectMake(self.on ? 22 : 2, 2, 27, 27));
}
@end
@implementation UISlider
- (CGSize)intrinsicContentSize {
    return CGSizeMake(-1, 34);
}
@end
@implementation UIProgressView
- (instancetype)initWithProgressViewStyle:(UIProgressViewStyle)s {
    (void)s;
    return [super initWithFrame:CGRectZero];
}
- (CGSize)intrinsicContentSize {
    return CGSizeMake(-1, 4);
}
@end
@implementation UIActivityIndicatorView
- (instancetype)initWithActivityIndicatorStyle:(UIActivityIndicatorViewStyle)s {
    (void)s;
    return [super initWithFrame:CGRectZero];
}
- (void)startAnimating {
}
- (CGSize)intrinsicContentSize {
    return CGSizeMake(20, 20);
}
@end

/* ---- typing ---- */
UITextContentType const UITextContentTypePassword = @"password", UITextContentTypeEmailAddress = @"email", UITextContentTypeTelephoneNumber = @"tel", UITextContentTypeURL = @"url";
EMPTY(UITextPosition) EMPTY(UITextRange) EMPTY(UITextSelectionRect) @implementation UITextInputStringTokenizer
- (instancetype)initWithTextInput:(UIResponder<UITextInput> *)t {
    (void)t;
    return [super init];
}
@end
@interface FakePos : UITextPosition {
  @public
    NSInteger i;
}
@end
EMPTY(FakePos)
static FakePos *pos(NSInteger i) {
    FakePos *p = [FakePos new];
    p->i = i;
    return p;
}
@interface FakeRange : UITextRange {
  @public
    NSInteger a, b;
}
@end
@implementation FakeRange
- (UITextPosition *)start {
    return pos(a);
}
- (UITextPosition *)end {
    return pos(b);
}
- (BOOL)isEmpty {
    return a == b;
}
@end
static FakeRange *range(NSInteger a, NSInteger b) {
    FakeRange *r = [FakeRange new];
    r->a = MIN(a, b);
    r->b = MAX(a, b);
    return r;
}
#define AT(p) (((FakePos *)(p))->i)
#define TYPING                                                                                                                                                                     \
    @synthesize autocapitalizationType, autocorrectionType, spellCheckingType, smartQuotesType, smartDashesType, keyboardType, returnKeyType, secureTextEntry, textContentType,    \
        inputDelegate, markedTextStyle;                                                                                                                                            \
    -(BOOL)canBecomeFirstResponder {                                                                                                                                               \
        return self.isTypable;                                                                                                                                                     \
    }                                                                                                                                                                              \
    -(BOOL)becomeFirstResponder {                                                                                                                                                  \
        BOOL was = self.isFirstResponder, ok = [super becomeFirstResponder];                                                                                                       \
        if (ok && !was) LOG(@"keyboard up");                                                                                                                                       \
        return ok;                                                                                                                                                                 \
    }                                                                                                                                                                              \
    -(NSString *)raw {                                                                                                                                                             \
        return _s ?: @"";                                                                                                                                                          \
    }                                                                                                                                                                              \
    -(BOOL)hasText {                                                                                                                                                               \
        return _s.length > 0;                                                                                                                                                      \
    }                                                                                                                                                                              \
    -(void)put : (NSString *)s in : (NSRange)r {                                                                                                                                   \
        _s = [[self raw] stringByReplacingCharactersInRange:r withString:s];                                                                                                       \
        _sel = NSMakeRange(r.location + s.length, 0);                                                                                                                              \
        [self.layer setNeedsDisplay];                                                                                                                                              \
    }                                                                                                                                                                              \
    -(void)insertText : (NSString *)s {                                                                                                                                            \
        NSRange r = _mark.length ? _mark : _sel;                                                                                                                                   \
        if ([self asks:r with:s]) {                                                                                                                                                \
            [self put:s in:r];                                                                                                                                                     \
            _mark = NSMakeRange(0, 0);                                                                                                                                             \
            [self edited];                                                                                                                                                         \
            [self selected];                                                                                                                                                       \
        }                                                                                                                                                                          \
    }                                                                                                                                                                              \
    -(void)deleteBackward {                                                                                                                                                        \
        NSRange r = _sel;                                                                                                                                                          \
        if (!r.length) {                                                                                                                                                           \
            if (!r.location) return;                                                                                                                                               \
            r = [_s rangeOfComposedCharacterSequenceAtIndex:r.location - 1];                                                                                                       \
        }                                                                                                                                                                          \
        if ([self asks:r with:@""]) {                                                                                                                                              \
            [self put:@"" in:r];                                                                                                                                                   \
            [self edited];                                                                                                                                                         \
            [self selected];                                                                                                                                                       \
        }                                                                                                                                                                          \
    }                                                                                                                                                                              \
    -(void)setMarkedText : (NSString *)s selectedRange : (NSRange)x {                                                                                                              \
        (void)x;                                                                                                                                                                   \
        NSRange r = _mark.length ? _mark : _sel;                                                                                                                                   \
        if (![self asks:r with:s]) return;                                                                                                                                         \
        [self put:s ?: @"" in:r];                                                                                                                                                  \
        _mark = NSMakeRange(r.location, s.length);                                                                                                                                 \
        [self edited];                                                                                                                                                             \
        [self selected];                                                                                                                                                           \
    }                                                                                                                                                                              \
    -(void)unmarkText {                                                                                                                                                            \
        _mark = NSMakeRange(0, 0);                                                                                                                                                 \
        [self edited];                                                                                                                                                             \
    }                                                                                                                                                                              \
    -(NSString *)textInRange : (UITextRange *)r {                                                                                                                                  \
        return [[self raw] substringWithRange:NSMakeRange((NSUInteger)((FakeRange *)r)->a, (NSUInteger)(((FakeRange *)r)->b - ((FakeRange *)r)->a))];                              \
    }                                                                                                                                                                              \
    -(void)replaceRange : (UITextRange *)r withText : (NSString *)s {                                                                                                              \
        FakeRange *f = (FakeRange *)r;                                                                                                                                             \
        [self put:s in:NSMakeRange((NSUInteger)f->a, (NSUInteger)(f->b - f->a))];                                                                                                  \
        [self edited];                                                                                                                                                             \
        [self selected];                                                                                                                                                           \
    }                                                                                                                                                                              \
    -(UITextRange *)selectedTextRange {                                                                                                                                            \
        return range((NSInteger)_sel.location, (NSInteger)NSMaxRange(_sel));                                                                                                       \
    }                                                                                                                                                                              \
    -(void)setSelectedTextRange : (UITextRange *)r {                                                                                                                               \
        FakeRange *f = (FakeRange *)r;                                                                                                                                             \
        _sel = NSMakeRange((NSUInteger)f->a, (NSUInteger)(f->b - f->a));                                                                                                           \
        [self selected];                                                                                                                                                           \
    }                                                                                                                                                                              \
    -(UITextRange *)markedTextRange {                                                                                                                                              \
        return _mark.length ? range((NSInteger)_mark.location, (NSInteger)NSMaxRange(_mark)) : nil;                                                                                \
    }                                                                                                                                                                              \
    -(UITextPosition *)beginningOfDocument {                                                                                                                                       \
        return pos(0);                                                                                                                                                             \
    }                                                                                                                                                                              \
    -(UITextPosition *)endOfDocument {                                                                                                                                             \
        return pos((NSInteger)[self raw].length);                                                                                                                                  \
    }                                                                                                                                                                              \
    -(UITextRange *)textRangeFromPosition : (UITextPosition *)a toPosition : (UITextPosition *)b {                                                                                 \
        return range(AT(a), AT(b));                                                                                                                                                \
    }                                                                                                                                                                              \
    -(UITextPosition *)positionFromPosition : (UITextPosition *)p offset : (NSInteger)n {                                                                                          \
        NSInteger i = AT(p) + n;                                                                                                                                                   \
        return i < 0 || i > (NSInteger)[self raw].length ? nil : pos(i);                                                                                                           \
    }                                                                                                                                                                              \
    -(UITextPosition *)positionFromPosition : (UITextPosition *)p inDirection : (UITextLayoutDirection)d offset : (NSInteger)n {                                                   \
        (void)d;                                                                                                                                                                   \
        return [self positionFromPosition:p offset:n];                                                                                                                             \
    }                                                                                                                                                                              \
    -(NSComparisonResult)comparePosition : (UITextPosition *)a toPosition : (UITextPosition *)b {                                                                                  \
        return AT(a) < AT(b) ? -1 : AT(a) > AT(b);                                                                                                                                 \
    }                                                                                                                                                                              \
    -(NSInteger)offsetFromPosition : (UITextPosition *)a toPosition : (UITextPosition *)b {                                                                                        \
        return AT(b) - AT(a);                                                                                                                                                      \
    }                                                                                                                                                                              \
    -(id<UITextInputTokenizer>)tokenizer {                                                                                                                                         \
        return nil;                                                                                                                                                                \
    }                                                                                                                                                                              \
    -(UITextPosition *)positionWithinRange : (UITextRange *)r farthestInDirection : (UITextLayoutDirection)d {                                                                     \
        (void)d;                                                                                                                                                                   \
        return r.end;                                                                                                                                                              \
    }                                                                                                                                                                              \
    -(UITextRange *)characterRangeByExtendingPosition : (UITextPosition *)p inDirection : (UITextLayoutDirection)d {                                                               \
        (void)d;                                                                                                                                                                   \
        return range(AT(p), AT(p));                                                                                                                                                \
    }                                                                                                                                                                              \
    -(NSWritingDirection)baseWritingDirectionForPosition : (UITextPosition *)p inDirection : (UITextStorageDirection)d {                                                           \
        (void)p, (void)d;                                                                                                                                                          \
        return NSWritingDirectionNatural;                                                                                                                                          \
    }                                                                                                                                                                              \
    -(void)setBaseWritingDirection : (NSWritingDirection)w forRange : (UITextRange *)r {                                                                                           \
        (void)w, (void)r;                                                                                                                                                          \
    }                                                                                                                                                                              \
    -(CGRect)firstRectForRange : (UITextRange *)r {                                                                                                                                \
        (void)r;                                                                                                                                                                   \
        return self.bounds;                                                                                                                                                        \
    }                                                                                                                                                                              \
    -(CGRect)caretRectForPosition : (UITextPosition *)p {                                                                                                                          \
        return CGRectMake(8.0 * (double)AT(p), 0, 2, 20);                                                                                                                          \
    }                                                                                                                                                                              \
    -(NSArray *)selectionRectsForRange : (UITextRange *)r {                                                                                                                        \
        (void)r;                                                                                                                                                                   \
        return @[];                                                                                                                                                                \
    }                                                                                                                                                                              \
    -(UITextPosition *)closestPositionToPoint : (CGPoint)p {                                                                                                                       \
        (void)p;                                                                                                                                                                   \
        return self.endOfDocument;                                                                                                                                                 \
    }                                                                                                                                                                              \
    -(UITextPosition *)closestPositionToPoint : (CGPoint)p withinRange : (UITextRange *)r {                                                                                        \
        (void)p;                                                                                                                                                                   \
        return r.end;                                                                                                                                                              \
    }                                                                                                                                                                              \
    -(UITextRange *)characterRangeAtPoint : (CGPoint)p {                                                                                                                           \
        (void)p;                                                                                                                                                                   \
        return nil;                                                                                                                                                                \
    }
@implementation UITextField {
    NSString *_s;
    NSRange _sel, _mark;
}
TYPING
- (BOOL)isTypable {
    return self.isEnabled;
}
- (NSString *)text {
    return [self raw];
}
- (void)setText:(NSString *)s {
    _s = [s copy];
    _sel = NSMakeRange(s.length, 0);
    [self.layer setNeedsDisplay];
    [self selected];
}
- (BOOL)asks:(NSRange)r with:(NSString *)s {
    return [_delegate textField:self shouldChangeCharactersInRange:r replacementString:s];
}
- (void)edited {
    [self sendActionsForControlEvents:UIControlEventEditingChanged];
}
- (void)selected {
    [_delegate textFieldDidChangeSelection:self];
}
- (void)drawLayer:(CALayer *)l inContext:(CGContextRef)c {
    NSFont *f = _defaultTextAttributes[NSFontAttributeName] ?: [NSFont systemFontOfSize:14];
    double y = l.bounds.size.height / 2 + (f.ascender + f.descender) / 2;
    if ([self raw].length)
        draw_words(c, self.secureTextEntry ? [@"" stringByPaddingToLength:_s.length withString:@"•" startingAtIndex:0] : _s, f,
                   _defaultTextAttributes[NSForegroundColorAttributeName] ?: NSColor.labelColor, CGPointMake(0, y));
    else if (_attributedPlaceholder.length)
        draw_words(c, _attributedPlaceholder.string, f, [_attributedPlaceholder attribute:NSForegroundColorAttributeName atIndex:0 effectiveRange:NULL], CGPointMake(0, y));
    if (self.isFirstResponder) {
        CGContextSetFillColorWithColor(c, UIColor.systemBlueColor.CGColor);
        CGContextFillRect(c, CGRectMake([[self raw] sizeWithAttributes:@{NSFontAttributeName : f}].width, l.bounds.size.height / 2 - 9, 2, 18));
    }
}
@end
@interface UIScrollView () {
  @public
    UIPanGestureRecognizer *_pan;
    BOOL _drags;
}
@end
@implementation UIScrollView
@synthesize delegate = _delegate;
- (instancetype)initWithFrame:(CGRect)f {
    if ((self = [super initWithFrame:f])) {
        self.clipsToBounds = YES;
        _pan = [[UIPanGestureRecognizer alloc] initWithTarget:self action:@selector(nothing)];
        [self addGestureRecognizer:_pan];
    }
    return self;
}
- (UIPanGestureRecognizer *)panGestureRecognizer {
    return _pan;
}
- (BOOL)isDragging {
    return _drags;
}
- (BOOL)isDecelerating {
    return NO;
}
- (CGPoint)contentOffset {
    return self.bounds.origin;
}
- (void)setContentOffset:(CGPoint)p {
    if (CGPointEqualToPoint(p, self.bounds.origin)) return;
    self.bounds = (CGRect){p, self.bounds.size};
    if ([_delegate respondsToSelector:@selector(scrollViewDidScroll:)]) [_delegate scrollViewDidScroll:self];
}
- (void)setContentOffset:(CGPoint)p animated:(BOOL)a {
    (void)a;
    self.contentOffset = p;
}
- (BOOL)touchesShouldCancelInContentView:(UIView *)v {
    (void)v;
    return YES;
}
@end
@implementation UITextView {
    NSString *_s;
    NSRange _sel, _mark;
    NSTextStorage *_store;
    NSTextContainer *_box;
}
@dynamic delegate;
TYPING
#define _delegate ((id<UITextViewDelegate>)super.delegate)
+ (instancetype)textViewUsingTextLayoutManager:(BOOL)y {
    (void)y;
    UITextView *t = [[self alloc] initWithFrame:CGRectZero];
    t->_store = [NSTextStorage new];
    t->_box = [[NSTextContainer alloc] initWithSize:NSMakeSize(1e7, 1e7)];
    t.editable = t.selectable = YES;
    return t;
}
- (NSTextContainer *)textContainer {
    return _box;
}
- (NSTextStorage *)textStorage {
    return _store;
}
- (BOOL)isTypable {
    return self.editable;
}
- (NSString *)text {
    return [self raw];
}
- (void)setText:(NSString *)s {
    _s = [s copy];
    _sel = NSMakeRange(s.length, 0);
    [self.layer setNeedsDisplay];
    [self selected];
}
- (void)setAttributedText:(NSAttributedString *)s {
    self.text = s.string;
}
- (NSAttributedString *)attributedText {
    return [[NSAttributedString alloc] initWithString:[self raw]];
}
- (BOOL)asks:(NSRange)r with:(NSString *)s {
    return [_delegate textView:self shouldChangeTextInRange:r replacementText:s];
}
- (void)edited {
    [_delegate textViewDidChange:self];
}
- (void)selected {
    [_delegate textViewDidChangeSelection:self];
}
- (void)drawLayer:(CALayer *)l inContext:(CGContextRef)c {
    (void)l;
    NSFont *f = _typingAttributes[NSFontAttributeName] ?: [NSFont systemFontOfSize:14];
    double y = f.ascender;
    for (NSString *line in [[self raw] componentsSeparatedByString:@"\n"]) {
        draw_words(c, line, f, NSColor.labelColor, CGPointMake(0, y));
        y += f.lineHeight;
    }
}
@end

#undef _delegate
/* ---- gestures, touches, keys ---- */
@interface UITouch () {
  @public
    CGPoint _p;
    NSTimeInterval _ts;
    NSUInteger _taps;
    UITouchType _ty;
}
@end
@implementation UITouch
- (NSTimeInterval)timestamp {
    return _ts;
}
- (NSUInteger)tapCount {
    return _taps;
}
- (UITouchType)type {
    return _ty;
}
- (CGPoint)locationInView:(UIView *)v {
    return [v convertPoint:_p fromView:fake_window];
}
@end
@implementation UIEvent
- (UIEventType)type {
    return UIEventTypeTouches;
}
- (NSTimeInterval)timestamp {
    return NSDate.timeIntervalSinceReferenceDate;
}
- (UIKeyModifierFlags)modifierFlags {
    return 0;
}
- (UIEventButtonMask)buttonMask {
    return UIEventButtonMaskPrimary;
}
@end
EMPTY(UIPressesEvent)
@interface UIKey () {
  @public
    NSString *_all, *_plain;
    UIKeyModifierFlags _f;
    NSInteger _u;
}
@end
@implementation UIKey
- (NSString *)characters {
    return _all;
}
- (NSString *)charactersIgnoringModifiers {
    return _plain;
}
- (UIKeyModifierFlags)modifierFlags {
    return _f;
}
- (NSInteger)keyCode {
    return _u;
}
@end
@interface UIPress () {
  @public
    UIKey *_k;
}
@end
@implementation UIPress
- (UIKey *)key {
    return _k;
}
@end
@implementation UIGestureRecognizer
- (instancetype)initWithTarget:(id)t action:(SEL)a {
    if ((self = [super init])) {
        _to = t;
        _act = a;
        _enabled = YES;
    }
    return self;
}
- (UIView *)view {
    return _on;
}
- (UIKeyModifierFlags)modifierFlags {
    return 0;
}
- (CGPoint)locationInView:(UIView *)v {
    return [v convertPoint:_at fromView:fake_window];
}
- (BOOL)canPreventGestureRecognizer:(UIGestureRecognizer *)g {
    (void)g;
    return YES;
}
- (BOOL)canBePreventedByGestureRecognizer:(UIGestureRecognizer *)g {
    (void)g;
    return YES;
}
- (void)touchesBegan:(NSSet *)t withEvent:(UIEvent *)e {
    (void)t, (void)e;
}
- (void)touchesMoved:(NSSet *)t withEvent:(UIEvent *)e {
    (void)t, (void)e;
}
- (void)touchesEnded:(NSSet *)t withEvent:(UIEvent *)e {
    (void)t, (void)e;
}
- (void)touchesCancelled:(NSSet *)t withEvent:(UIEvent *)e {
    (void)t, (void)e;
}
- (void)fakeState:(UIGestureRecognizerState)s at:(CGPoint)p moved:(CGPoint)t speed:(CGPoint)v {
    _at = p;
    _moved = t;
    _speed = v;
    if (s == UIGestureRecognizerStateBegan &&
        (!_enabled || ([_delegate respondsToSelector:@selector(gestureRecognizerShouldBegin:)] && ![_delegate gestureRecognizerShouldBegin:self]))) {
        self.state = UIGestureRecognizerStateFailed;
        return;
    }
    if (s != UIGestureRecognizerStateBegan && self.state == UIGestureRecognizerStateFailed) return;
    self.state = s;
    id to = _to;
    if (to) ((void (*)(id, SEL, id))[to methodForSelector:_act])(to, _act, self);
}
@end
@implementation UIPanGestureRecognizer
- (CGPoint)translationInView:(UIView *)v {
    (void)v;
    return _moved;
}
- (CGPoint)velocityInView:(UIView *)v {
    (void)v;
    return _speed;
}
@end
EMPTY(UIScreenEdgePanGestureRecognizer) EMPTY(UIHoverGestureRecognizer) static UITouch *downs[8];
static UIView *hits[8];
void fake_touch(int n, CGPoint p, int phase) {
    UIEvent *e = [UIEvent new];
    if (phase == 0) {
        UITouch *t = [UITouch new];
        t->_taps = 1;
        downs[n] = t;
        t->_p = p;
        hits[n] = [fake_window hitTest:p withEvent:e];
    }
    UITouch *t = downs[n];
    t->_p = p;
    t->_ts = e.timestamp;
    NSSet *s = [NSSet setWithObject:t];
    UIView *on = hits[n];
    for (UIView *v = on; v; v = v.superview)
        for (UIGestureRecognizer *g in [v.gestureRecognizers copy]) {
            if (phase == 0) [g touchesBegan:s withEvent:e];
            else if (phase == 1) [g touchesMoved:s withEvent:e];
            else if (phase == 2) [g touchesEnded:s withEvent:e];
            else [g touchesCancelled:s withEvent:e];
        }
    if (phase == 2)
        for (UIView *v = on; v; v = v.superview)
            if ([v isKindOfClass:[UITextField class]] || [v isKindOfClass:[UITextView class]]) {
                [v becomeFirstResponder];
                break;
            } else if ([v isKindOfClass:[UIControl class]]) {
                if (((UIControl *)v).isEnabled) [v performSelector:@selector(fakeTap)];
                break;
            }
    if (phase >= 2) downs[n] = nil, hits[n] = nil;
}
void fake_tap(CGPoint p) {
    fake_touch(0, p, 0);
    fake_wait(0.02);
    fake_touch(0, p, 2);
    fake_wait(0.05);
}
void fake_swipe(UIView *v, CGPoint by) {
    UIScrollView *s = (UIScrollView *)v;
    UIPanGestureRecognizer *g = s->_pan;
    ((UIGestureRecognizer *)g)->_speed = by;
    ((UIGestureRecognizer *)g)->_moved = by;
    if (![s gestureRecognizerShouldBegin:g]) {
        LOG(@"no scroll");
        return;
    }
    s->_drags = YES;
    if ([s.delegate respondsToSelector:@selector(scrollViewWillBeginDragging:)]) [s.delegate scrollViewWillBeginDragging:s];
    s.contentOffset = CGPointMake(s.contentOffset.x - by.x, s.contentOffset.y - by.y);
    s->_drags = NO;
}
void fake_type(NSString *s) {
    UIResponder *r = first;
    for (NSUInteger i = 0; i < s.length; i++) {
        NSString *one = [s substringWithRange:NSMakeRange(i, 1)];
        if ([one isEqual:@"\n"] && [r isKindOfClass:[UITextField class]]) [((UITextField *)r).delegate textFieldShouldReturn:(UITextField *)r];
        else [(id<UIKeyInput>)r insertText:one];
        fake_wait(0.02);
    }
}
void fake_key(NSInteger u, NSString *all, NSString *plain, UIKeyModifierFlags f) {
    UIKey *k = [UIKey new];
    k->_u = u;
    k->_all = all;
    k->_plain = plain;
    k->_f = f;
    UIPress *p = [UIPress new];
    p->_k = k;
    NSSet *s = [NSSet setWithObject:p];
    UIPressesEvent *e = [UIPressesEvent new];
    [first pressesBegan:s withEvent:e];
    fake_wait(0.02);
    [first pressesEnded:s withEvent:e];
    fake_wait(0.04);
}

/* ---- drops and menus ---- */
EMPTY(UIDragItem)
@implementation UIDropProposal
- (instancetype)initWithDropOperation:(UIDropOperation)o {
    (void)o;
    return [super init];
}
@end
@implementation UIDropInteraction
- (instancetype)initWithDelegate:(id)d {
    (void)d;
    return [super init];
}
@end
EMPTY(UIMenuElement)
@implementation UIAction
+ (instancetype)actionWithTitle:(NSString *)t image:(UIImage *)i identifier:(NSString *)n handler:(void (^)(UIAction *))h {
    (void)t, (void)i, (void)n, (void)h;
    return [self new];
}
@end
@implementation UIMenu
+ (UIMenu *)menuWithChildren:(NSArray *)c {
    (void)c;
    return [self new];
}
@end
@implementation UIKeyCommand {
    UIKeyModifierFlags _f;
}
+ (instancetype)keyCommandWithInput:(NSString *)i modifierFlags:(UIKeyModifierFlags)f action:(SEL)a {
    (void)i, (void)a;
    UIKeyCommand *k = [self new];
    k->_f = f;
    return k;
}
- (UIKeyModifierFlags)modifierFlags {
    return _f;
}
@end
@implementation UIEditMenuConfiguration
+ (instancetype)configurationWithIdentifier:(id)i sourcePoint:(CGPoint)p {
    (void)i, (void)p;
    return [self new];
}
@end
@implementation UIEditMenuInteraction
- (instancetype)initWithDelegate:(id)d {
    (void)d;
    return [super init];
}
- (void)presentEditMenuWithConfiguration:(UIEditMenuConfiguration *)c {
    (void)c;
    LOG(@"edit menu");
}
@end
@implementation UIFeedbackGenerator
- (void)prepare {
}
@end
@implementation UIImpactFeedbackGenerator {
    UIImpactFeedbackStyle _s;
}
- (instancetype)initWithStyle:(UIImpactFeedbackStyle)s {
    if ((self = [super init])) _s = s;
    return self;
}
- (void)impactOccurred {
    LOG(@"tap %ld", (long)_s);
}
@end
@implementation UISelectionFeedbackGenerator
- (void)selectionChanged {
    LOG(@"tap selection");
}
@end
@implementation UINotificationFeedbackGenerator
- (void)notificationOccurred:(UINotificationFeedbackType)t {
    LOG(@"tap end %ld", (long)t);
}
@end

/* ---- the app ---- */
@implementation UIDevice
+ (UIDevice *)currentDevice {
    static UIDevice *one;
    return one ?: (one = [self new]);
}
- (UIUserInterfaceIdiom)userInterfaceIdiom {
    return fake.idiom;
}
- (UIDeviceOrientation)orientation {
    return fake.held;
}
- (NSString *)systemVersion {
    return @"18.1.2";
}
- (void)beginGeneratingDeviceOrientationNotifications {
    LOG(@"watch turns");
}
- (void)endGeneratingDeviceOrientationNotifications {
    LOG(@"no more turns");
}
@end
static NSMutableArray *handlers;
void fake_traits(Class one) {
    for (NSArray *h in [handlers copy])
        if ([h[0] containsObject:one]) ((UITraitChangeHandler)h[1])(nil, nil);
}
@implementation UIPresentationController
@end
@implementation UIPopoverPresentationController
@end
BOOL fake_slow;
static UIViewController *coming;
static void (^came)(void);
void fake_arrive(void) {
    void (^then)(void) = came;
    coming = nil;
    came = nil;
    if (then) then();
}
@implementation UIViewController {
    UIView *_v;
    UIViewController *_up;
    __weak UIViewController *_below;
    UIPopoverPresentationController *_pop;
    UIPresentationController *_sheet;
    UITraitCollection *_t;
    UIUserInterfaceStyle _over;
}
- (instancetype)initWithNibName:(NSString *)n bundle:(NSBundle *)b {
    (void)n, (void)b;
    _t = [UITraitCollection new];
    return [super init];
}
- (instancetype)initWithCoder:(NSCoder *)c {
    (void)c;
    return [super init];
}
- (UITraitCollection *)traitCollection {
    return _t;
}
- (UIView *)view {
    if (!_v) {
        _v = [[UIView alloc] initWithFrame:CGRectMake(0, 0, fake.w, fake.h)];
        [self viewDidLoad];
    }
    return _v;
}
- (void)setView:(UIView *)v {
    _v = v;
}
- (UIView *)viewIfLoaded {
    return _v;
}
- (UIUserInterfaceStyle)overrideUserInterfaceStyle {
    return _over;
}
- (void)setOverrideUserInterfaceStyle:(UIUserInterfaceStyle)s {
    if (s == _over) return;
    _over = s;
    LOG(@"style %ld", (long)s);
    fake_traits([UITraitUserInterfaceStyle class]);
}
- (UIInterfaceOrientationMask)supportedInterfaceOrientations {
    return UIInterfaceOrientationMaskPortrait | UIInterfaceOrientationMaskLandscapeLeft | UIInterfaceOrientationMaskLandscapeRight;
}
- (BOOL)prefersStatusBarHidden {
    return NO;
}
- (BOOL)prefersHomeIndicatorAutoHidden {
    return NO;
}
- (UIStatusBarStyle)preferredStatusBarStyle {
    return 0;
}
- (UIStatusBarAnimation)preferredStatusBarUpdateAnimation {
    return 0;
}
- (void)viewDidLoad {
}
- (UIViewController *)presentedViewController {
    return _up;
}
- (UIViewController *)presentingViewController {
    return _below && _below->_up == self ? _below : nil;
}
- (UIPresentationController *)presentationController {
    return _sheet ?: (_sheet = [UIPresentationController new]);
}
- (BOOL)isBeingPresented {
    return self == coming || (fake_moving && !_up && self != fake_window.rootViewController);
}
- (BOOL)isBeingDismissed {
    return NO;
}
- (id)transitionCoordinator {
    return fake_moving ? self : nil;
}
- (BOOL)animateAlongsideTransition:(id)a completion:(void (^)(id))c {
    (void)a;
    fake_moved = [c copy];
    return YES;
}
- (UIPopoverPresentationController *)popoverPresentationController {
    return _pop ?: (_pop = [UIPopoverPresentationController new]);
}
- (void)presentViewController:(UIViewController *)c animated:(BOOL)a completion:(void (^)(void))d {
    (void)a;
    if (_up) {
        LOG(@"dropped %@", c.class);
        return;
    }
    _up = c;
    c->_below = self;
    LOG(@"show %@", c.class);
    if (fake_slow) {
        coming = c;
        came = [d copy];
    } else if (d) d();
}
- (void)dismissViewControllerAnimated:(BOOL)a completion:(void (^)(void))d {
    (void)a;
    if (_up == coming && coming) {
        LOG(@"too early %@", _up.class);
        return;
    }
    UIViewController *b = _up ? self : _below;
    LOG(@"gone %@", b->_up.class);
    b->_up = nil;
    if (d) d();
}
- (void)viewWillAppear:(BOOL)a {
    (void)a;
}
- (void)setNeedsStatusBarAppearanceUpdate {
    LOG(@"bar %ld %d", (long)self.preferredStatusBarStyle, self.prefersStatusBarHidden);
}
- (void)setNeedsUpdateOfHomeIndicatorAutoHidden {
}
- (void)setNeedsUpdateOfSupportedInterfaceOrientations {
    LOG(@"turns %lu", (unsigned long)self.supportedInterfaceOrientations);
}
- (id)registerForTraitChanges:(NSArray *)t withHandler:(UITraitChangeHandler)h {
    if (!handlers) handlers = [NSMutableArray array];
    [handlers addObject:@[ t, [h copy] ]];
    return nil;
}
@end
EMPTY(UISceneSession) EMPTY(UIWindowSceneGeometryPreferences) @implementation UIScene
@end
@implementation UIWindowSceneGeometryPreferencesIOS {
  @public
    UIInterfaceOrientationMask _m;
}
- (instancetype)initWithInterfaceOrientations:(UIInterfaceOrientationMask)m {
    if ((self = [super init])) _m = m;
    return self;
}
@end
@implementation UIWindowSceneGeometry
- (UIInterfaceOrientation)interfaceOrientation {
    return fake.shown;
}
@end
@implementation UIWindowScene
- (UIWindowSceneGeometry *)effectiveGeometry {
    return [UIWindowSceneGeometry new];
}
- (void)requestGeometryUpdateWithPreferences:(UIWindowSceneGeometryPreferences *)p errorHandler:(void (^)(NSError *))h {
    (void)h;
    LOG(@"turn to %lu", (unsigned long)((UIWindowSceneGeometryPreferencesIOS *)p)->_m);
}
@end
@implementation UIApplication
@synthesize delegate, idleTimerDisabled;
- (void)registerForRemoteNotifications {
    id<UIApplicationDelegate> d = self.delegate;
    LOG(@"register");
    dispatch_async(nil, ^{
        if (fake_no_push)
            [d application:self
                didFailToRegisterForRemoteNotificationsWithError:[NSError errorWithDomain:@"x" code:3010 userInfo:@{NSLocalizedDescriptionKey : @"not in the simulator"}]];
        else [d application:self didRegisterForRemoteNotificationsWithDeviceToken:[NSData dataWithBytes:"\x00\xab\x10" length:3]];
    });
}
- (void)unregisterForRemoteNotifications {
    LOG(@"unregister");
}
- (void)beginReceivingRemoteControlEvents {
    LOG(@"remote on");
}
- (void)endReceivingRemoteControlEvents {
    LOG(@"remote off");
}
+ (UIApplication *)sharedApplication {
    static UIApplication *one;
    return one ?: (one = [self new]);
}
- (UIApplicationState)applicationState {
    return fake.state;
}
- (void)openURL:(NSURL *)u options:(NSDictionary *)o completionHandler:(void (^)(BOOL))h {
    (void)o;
    LOG(@"open %@", u);
    if (h) h(![u.scheme isEqual:@"nobody"]);
}
- (BOOL)sendAction:(SEL)a to:(id)t from:(id)f forEvent:(UIEvent *)e {
    (void)t, (void)e;
    id r = first ?: self;
    if (![r respondsToSelector:a]) return NO;
    ((void (*)(id, SEL, id))[r methodForSelector:a])(r, a, f);
    return YES;
}
@end
NSString *const UIApplicationOpenSettingsURLString = @"app-settings:";
#define NAME(n) NSNotificationName const n = @ #n;
NAME(UIKeyboardWillChangeFrameNotification)
NAME(UIKeyboardWillHideNotification) NAME(UIApplicationDidBecomeActiveNotification) NAME(UIApplicationWillResignActiveNotification)
    NAME(UIApplicationWillEnterForegroundNotification) NAME(UIApplicationDidEnterBackgroundNotification) NAME(UIApplicationWillTerminateNotification)
        NAME(UIApplicationDidReceiveMemoryWarningNotification) NAME(UIApplicationSignificantTimeChangeNotification) NAME(UIAccessibilityVoiceOverStatusDidChangeNotification)
            NAME(UIAccessibilityReduceMotionStatusDidChangeNotification) NAME(UITextInputCurrentInputModeDidChangeNotification) NSString *const
    UIKeyboardFrameEndUserInfoKey = @"frame",
    *const UIKeyboardAnimationDurationUserInfoKey = @"seconds", *const UIKeyboardAnimationCurveUserInfoKey = @"curve";

void fake_resize(CGFloat w, CGFloat h) {
    fake.w = w;
    fake.h = h;
    fake_window.frame = CGRectMake(0, 0, w, h);
    fake_wait(0.05);
}
@interface CALayer (Private)
- (void)drawIn:(cairo_t *)cr;
@end
void fake_picture(const char *path) {
    cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_RGB24, (int)fake.w * 2, (int)fake.h * 2);
    cairo_t *cr = cairo_create(s);
    cairo_scale(cr, 2, 2);
    cairo_set_source_rgb(cr, 1, 1, 1);
    cairo_paint(cr);
    [fake_window.layer drawIn:cr];
    cairo_destroy(cr);
    cairo_surface_write_to_png(s, path);
    cairo_surface_destroy(s);
}
static void done(NSException *e) {
    fprintf(stderr, "exception %s: %s\n", e.name.UTF8String, e.reason.UTF8String);
    for (NSString *s in e.callStackSymbols) fprintf(stderr, "  %s\n", s.UTF8String);
    _exit(3);
}
int UIApplicationMain(int argc, char *argv[], NSString *app, NSString *delegate) {
    (void)argc, (void)argv, (void)app;
    NSSetUncaughtExceptionHandler(done);
    [NSApplication sharedApplication];
    NSSetUncaughtExceptionHandler(done);
    fake_log = [NSMutableArray array];
    setvbuf(stdout, NULL, _IONBF, 0);
    swap([NSColor class], @selector(set), @selector(fake_set));
    method_exchangeImplementations(class_getClassMethod([NSColor class], @selector(labelColor)), class_getClassMethod([NSColor class], @selector(fake_label)));
    swap([NSLayoutManager class], @selector(drawGlyphsForGlyphRange:atPoint:), @selector(fake_draw:at:));
    static id d;
    d = [NSClassFromString(delegate) new];
    UIApplication.sharedApplication.delegate = d;
    printf("delegate %s\n", delegate.UTF8String);
    [d application:UIApplication.sharedApplication willFinishLaunchingWithOptions:fake_launch];
    [d application:UIApplication.sharedApplication didFinishLaunchingWithOptions:fake_launch];
    @try {
        fake_play();
    } @catch (NSException *e) { done(e); }
    return 0;
}
const CGFloat UIScrollViewDecelerationRateNormal = 0.998;
