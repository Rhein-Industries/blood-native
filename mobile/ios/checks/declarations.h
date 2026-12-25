/* What the UIKit host uses of UIKit and its neighbours, written from Apple's public documentation, on top
 * of GNUstep's Foundation and TextKit. Only for type checks and an imitation on Linux. */
#ifndef FAKE_UIKIT_H
#define FAKE_UIKIT_H
#import <AppKit/AppKit.h>
#import "appkit_gnustep.h"
#undef CF_RETURNS_RETAINED
#undef CF_RETURNS_NOT_RETAINED
#define CF_RETURNS_RETAINED __attribute__((cf_returns_retained))
#define CF_RETURNS_NOT_RETAINED __attribute__((cf_returns_not_retained))
#undef NSFontDescriptorSystemDesignSerif
#undef NSFontDescriptorSystemDesignRounded
#undef NSCompositingOperationSourceOver

#define NSItemProvider AppleItemProvider
#define NSUserActivity AppleUserActivity
#define DESIGNATED __attribute__((objc_designated_initializer))
#define ESC __attribute__((noescape))
#undef NS_DESIGNATED_INITIALIZER
#ifndef NS_DESIGNATED_INITIALIZER
#define NS_DESIGNATED_INITIALIZER DESIGNATED
#endif
#undef NS_UNAVAILABLE
#ifndef NS_UNAVAILABLE
#define NS_UNAVAILABLE __attribute__((unavailable))
#endif

/* ---- Foundation that GNUstep declares nothing for ---- */
@interface NSProcessInfo (Apple)
@property (readonly, getter=isiOSAppOnMac) BOOL iOSAppOnMac;
@end
#ifdef FAKE_NEEDS_CLOCK
#endif
extern NSNotificationName const FakeClock;
#ifndef NSSystemClockDidChangeNotification
#define NSSystemClockDidChangeNotification FakeClock
#endif

/* ---- Dispatch ---- */
typedef NSObject *dispatch_object_t;
typedef dispatch_object_t dispatch_queue_t, dispatch_group_t;
typedef void (^dispatch_block_t)(void);
dispatch_queue_t dispatch_get_main_queue(void);
void dispatch_async(dispatch_queue_t queue, dispatch_block_t block);
typedef uint64_t dispatch_time_t;
#define DISPATCH_TIME_NOW 0ull
#define NSEC_PER_SEC 1000000000ull
dispatch_time_t dispatch_time(dispatch_time_t when, int64_t delta);
void dispatch_after(dispatch_time_t when, dispatch_queue_t queue, dispatch_block_t block);
typedef unsigned int qos_class_t;
#define QOS_CLASS_USER_INITIATED 25u
dispatch_queue_t dispatch_get_global_queue(intptr_t which, uintptr_t flags);
dispatch_group_t dispatch_group_create(void) __attribute__((ns_returns_retained));
void dispatch_group_enter(dispatch_group_t group);
void dispatch_group_leave(dispatch_group_t group);
void dispatch_group_notify(dispatch_group_t group, dispatch_queue_t queue, dispatch_block_t block);

/* ---- Network ---- */
typedef NSObject *nw_path_monitor_t, *nw_path_t;
typedef enum { nw_path_status_invalid = 0, nw_path_status_satisfied = 1, nw_path_status_unsatisfied = 2, nw_path_status_satisfiable = 3 } nw_path_status_t;
typedef enum {
    nw_interface_type_other = 0,
    nw_interface_type_wifi = 1,
    nw_interface_type_cellular = 2,
    nw_interface_type_wired = 3,
    nw_interface_type_loopback = 4
} nw_interface_type_t;
nw_path_monitor_t nw_path_monitor_create(void) __attribute__((ns_returns_retained));
void nw_path_monitor_set_queue(nw_path_monitor_t m, dispatch_queue_t q);
void nw_path_monitor_set_update_handler(nw_path_monitor_t m, void (^h)(nw_path_t path));
void nw_path_monitor_start(nw_path_monitor_t m);
nw_path_status_t nw_path_get_status(nw_path_t p);
bool nw_path_uses_interface_type(nw_path_t p, nw_interface_type_t t);
bool nw_path_is_expensive(nw_path_t p);
bool nw_path_is_constrained(nw_path_t p);

/* ---- Core Graphics, Core Text, Core Image, Core Animation ---- */
#define CGRectZero NSZeroRect
#define CGPointZero NSZeroPoint
#define CGSizeZero NSZeroSize
extern const CGRect CGRectNull;
static inline bool CGRectIsNull(CGRect r) { return isinf(r.origin.x) || isinf(r.origin.y); }
static inline bool CGRectIsEmpty(CGRect r) { return CGRectIsNull(r) || r.size.width == 0 || r.size.height == 0; }
static inline CGFloat CGRectGetMinX(CGRect r) { return r.origin.x; }
static inline CGFloat CGRectGetMinY(CGRect r) { return r.origin.y; }
static inline CGFloat CGRectGetMaxX(CGRect r) { return r.origin.x + r.size.width; }
static inline CGFloat CGRectGetMaxY(CGRect r) { return r.origin.y + r.size.height; }
static inline CGFloat CGRectGetMidX(CGRect r) { return r.origin.x + r.size.width / 2; }
static inline CGFloat CGRectGetMidY(CGRect r) { return r.origin.y + r.size.height / 2; }
static inline CGRect CGRectUnion(CGRect a, CGRect b) {
    CGFloat x = MIN(a.origin.x, b.origin.x), y = MIN(a.origin.y, b.origin.y);
    return CGRectMake(x, y, MAX(CGRectGetMaxX(a), CGRectGetMaxX(b)) - x, MAX(CGRectGetMaxY(a), CGRectGetMaxY(b)) - y);
}
CGRect CGRectIntersection(CGRect a, CGRect b);
static inline bool CGRectIntersectsRect(CGRect a, CGRect b) { return !CGRectIsEmpty(CGRectIntersection(a, b)); }
static inline CGRect CGRectOffset(CGRect r, CGFloat x, CGFloat y) { return CGRectMake(r.origin.x + x, r.origin.y + y, r.size.width, r.size.height); }
static inline CGRect CGRectIntegral(CGRect r) {
    CGFloat x = floor(r.origin.x), y = floor(r.origin.y);
    return CGRectMake(x, y, ceil(CGRectGetMaxX(r)) - x, ceil(CGRectGetMaxY(r)) - y);
}
static inline bool CGPointEqualToPoint(CGPoint a, CGPoint b) { return a.x == b.x && a.y == b.y; }
static inline bool CGSizeEqualToSize(CGSize a, CGSize b) { return a.width == b.width && a.height == b.height; }
static inline bool CGRectEqualToRect(CGRect a, CGRect b) { return CGPointEqualToPoint(a.origin, b.origin) && CGSizeEqualToSize(a.size, b.size); }
static inline bool CGRectContainsRect(CGRect a, CGRect b) { return CGRectEqualToRect(CGRectUnion(a, b), a); }
static inline bool CGRectContainsPoint(CGRect r, CGPoint p) { return p.x >= r.origin.x && p.y >= r.origin.y && p.x < CGRectGetMaxX(r) && p.y < CGRectGetMaxY(r); }
bool CGAffineTransformEqualToTransform(CGAffineTransform a, CGAffineTransform b);

typedef const struct __CTFont *CTFontRef;
typedef uint32_t CTFontSymbolicTraits;
CTFontRef CTFontCreateCopyWithSymbolicTraits(CTFontRef f, CGFloat size, const CGAffineTransform *m, CTFontSymbolicTraits value, CTFontSymbolicTraits mask) CF_RETURNS_RETAINED;

@interface CIImage : NSObject
+ (CIImage *)imageWithCGImage:(CGImageRef)i;
@property (readonly) CGRect extent;
- (CIImage *)imageByClampingToExtent;
- (CIImage *)imageByApplyingGaussianBlurWithSigma:(double)s;
@end
@interface CIContext : NSObject
+ (CIContext *)context;
- (CGImageRef)createCGImage:(CIImage *)i fromRect:(CGRect)r CF_RETURNS_RETAINED;
@end
@interface CADisplayLink : NSObject
+ (CADisplayLink *)displayLinkWithTarget:(id)target selector:(SEL)sel;
- (void)addToRunLoop:(NSRunLoop *)loop forMode:(NSRunLoopMode)mode;
- (void)invalidate;
@end

@interface UTType : NSObject
@property (readonly) NSString *identifier;
@property (readonly) NSString *preferredMIMEType, *preferredFilenameExtension;
@property (readonly, getter=isDynamic) BOOL dynamic;
+ (instancetype)typeWithIdentifier:(NSString *)identifier;
+ (instancetype)typeWithFilenameExtension:(NSString *)extension;
+ (instancetype)typeWithMIMEType:(NSString *)type;
- (BOOL)conformsToType:(UTType *)type;
@end
extern UTType *UTTypeData, *UTTypeImage, *UTTypeFolder, *UTTypeText, *UTTypeUTF8PlainText, *UTTypeURL, *UTTypeHTML, *UTTypeRTF, *UTTypeFlatRTFD, *UTTypeWebArchive, *UTTypePNG,
    *UTTypeJPEG, *UTTypeGIF, *UTTypeWebP;

/* ---- fonts, colors, pictures ---- */
@class UIView, UIWindow, UIViewController, UIImage, UITraitCollection, UIWindowScene, UIScene, UIEvent, UITouch, UIMenu, UIMenuElement;
@compatibility_alias UIFont NSFont;
@compatibility_alias UIColor NSColor;
@compatibility_alias UIFontDescriptor NSFontDescriptor;
typedef CGFloat UIFontWeight;
typedef NSString *UIFontTextStyle, *UIFontDescriptorSystemDesign, *UIFontDescriptorAttributeName;
typedef uint32_t UIFontDescriptorSymbolicTraits;
enum { UIFontDescriptorTraitItalic = 1, UIFontDescriptorTraitBold = 2 };
extern UIFontWeight const UIFontWeightUltraLight, UIFontWeightThin, UIFontWeightLight, UIFontWeightRegular, UIFontWeightMedium, UIFontWeightSemibold, UIFontWeightBold,
    UIFontWeightHeavy, UIFontWeightBlack;
extern UIFontTextStyle const UIFontTextStyleBody;
extern UIFontDescriptorSystemDesign const UIFontDescriptorSystemDesignSerif, UIFontDescriptorSystemDesignRounded;
extern NSString *const UIFontDescriptorFamilyAttribute, *const UIFontDescriptorTraitsAttribute, *const UIFontWeightTrait, *const UIFontDescriptorCascadeListAttribute;
@interface NSFont (UI)
@property (readonly) CGFloat lineHeight;
+ (UIFont *)preferredFontForTextStyle:(UIFontTextStyle)s;
@end
@interface NSFontDescriptor (UI)
- (UIFontDescriptor *)fontDescriptorWithDesign:(UIFontDescriptorSystemDesign)d;
@end

@interface NSColor (UI)
@property (class, readonly) UIColor *systemBlueColor, *systemBackgroundColor, *secondaryLabelColor;
@property (readonly) CGColorRef CGColor;
+ (UIColor *)colorWithRed:(CGFloat)r green:(CGFloat)g blue:(CGFloat)b alpha:(CGFloat)a;
- (BOOL)getRed:(CGFloat *)r green:(CGFloat *)g blue:(CGFloat *)b alpha:(CGFloat *)a;
- (UIColor *)resolvedColorWithTraitCollection:(UITraitCollection *)t;
@end
void UIRectFillUsingBlendMode(CGRect r, CGBlendMode m);
void UIGraphicsPushContext(CGContextRef c);
void UIGraphicsPopContext(void);
typedef NS_ENUM(NSInteger, UIImageOrientation) { UIImageOrientationUp };
@interface UIImage : NSObject
+ (UIImage *)imageWithData:(NSData *)d;
+ (UIImage *)systemImageNamed:(NSString *)n;
@property (readonly) UIImageOrientation imageOrientation;
@property (readonly) CGFloat scale;
@property (readonly) CGSize size;
@property (readonly) CGImageRef CGImage;
- (void)drawInRect:(CGRect)r;
@end
@interface UIGraphicsImageRendererFormat : NSObject
+ (instancetype)preferredFormat;
@property CGFloat scale;
@end
@interface UIGraphicsImageRendererContext : NSObject
@end
@interface UIGraphicsImageRenderer : NSObject
- (instancetype)initWithSize:(CGSize)s format:(UIGraphicsImageRendererFormat *)f;
- (UIImage *)imageWithActions:(void(ESC ^)(UIGraphicsImageRendererContext *c))a;
@end

/* ---- geometry and traits ---- */
typedef struct {
    CGFloat top, left, bottom, right;
} UIEdgeInsets;
typedef struct {
    CGFloat top, leading, bottom, trailing;
} NSDirectionalEdgeInsets;
static inline UIEdgeInsets UIEdgeInsetsMake(CGFloat t, CGFloat l, CGFloat b, CGFloat r) { return (UIEdgeInsets){t, l, b, r}; }
static inline NSDirectionalEdgeInsets NSDirectionalEdgeInsetsMake(CGFloat t, CGFloat l, CGFloat b, CGFloat r) { return (NSDirectionalEdgeInsets){t, l, b, r}; }
static inline BOOL UIEdgeInsetsEqualToEdgeInsets(UIEdgeInsets a, UIEdgeInsets b) { return a.top == b.top && a.left == b.left && a.bottom == b.bottom && a.right == b.right; }
typedef NS_OPTIONS(NSUInteger, UIRectEdge) { UIRectEdgeTop = 1, UIRectEdgeLeft = 2, UIRectEdgeBottom = 4, UIRectEdgeRight = 8 };
typedef NS_ENUM(NSInteger, UIUserInterfaceStyle) { UIUserInterfaceStyleUnspecified, UIUserInterfaceStyleLight, UIUserInterfaceStyleDark };
typedef NS_ENUM(NSInteger, UIUserInterfaceSizeClass) { UIUserInterfaceSizeClassUnspecified, UIUserInterfaceSizeClassCompact, UIUserInterfaceSizeClassRegular };
typedef NS_ENUM(NSInteger, UIAccessibilityContrast) { UIAccessibilityContrastUnspecified = -1, UIAccessibilityContrastNormal, UIAccessibilityContrastHigh };
typedef NS_ENUM(NSInteger, UIUserInterfaceLayoutDirection) { UIUserInterfaceLayoutDirectionLeftToRight, UIUserInterfaceLayoutDirectionRightToLeft };
typedef NS_ENUM(NSInteger, UIUserInterfaceIdiom) {
    UIUserInterfaceIdiomUnspecified = -1,
    UIUserInterfaceIdiomPhone,
    UIUserInterfaceIdiomPad,
    UIUserInterfaceIdiomTV,
    UIUserInterfaceIdiomCarPlay,
    UIUserInterfaceIdiomMac = 5,
    UIUserInterfaceIdiomVision = 6
};
@interface UITraitCollection : NSObject
@property (readonly) CGFloat displayScale;
@property (readonly) UIUserInterfaceStyle userInterfaceStyle;
@property (readonly) UIUserInterfaceSizeClass horizontalSizeClass, verticalSizeClass;
@property (readonly) UIAccessibilityContrast accessibilityContrast;
- (void)performAsCurrentTraitCollection:(void(ESC ^)(void))a;
@end
@protocol UITrait <NSObject>
@end
typedef Class UITraitType;
#define TRAIT(n)                                                                                                                                                                   \
    @interface n : NSObject                                                                                                                                                        \
    @end
TRAIT(UITraitUserInterfaceStyle)
TRAIT(UITraitAccessibilityContrast) TRAIT(UITraitDisplayScale) TRAIT(UITraitLayoutDirection) TRAIT(UITraitPreferredContentSizeCategory) TRAIT(UITraitLegibilityWeight)
    TRAIT(UITraitHorizontalSizeClass) TRAIT(UITraitVerticalSizeClass) @protocol UITraitEnvironment<NSObject>
@property (readonly) UITraitCollection *traitCollection;
@end
@protocol UITraitChangeRegistration <NSObject>
@end
typedef void (^UITraitChangeHandler)(id<UITraitEnvironment> who, UITraitCollection *before);
@protocol UICoordinateSpace <NSObject>
@property (readonly) CGRect bounds;
@end

/* ---- responders and events ---- */
typedef NS_OPTIONS(NSInteger, UIKeyModifierFlags) {
    UIKeyModifierAlphaShift = 1 << 16,
    UIKeyModifierShift = 1 << 17,
    UIKeyModifierControl = 1 << 18,
    UIKeyModifierAlternate = 1 << 19,
    UIKeyModifierCommand = 1 << 20,
    UIKeyModifierNumericPad = 1 << 21
};
@interface UIKey : NSObject
@property (readonly) NSString *characters, *charactersIgnoringModifiers;
@property (readonly) UIKeyModifierFlags modifierFlags;
@property (readonly) NSInteger keyCode;
@end
@interface UIPress : NSObject
@property (readonly) UIKey *key;
@end
typedef NS_ENUM(NSInteger, UIEventType) {
    UIEventTypeTouches,
    UIEventTypeMotion,
    UIEventTypeRemoteControl,
    UIEventTypePresses,
    UIEventTypeScroll = 10,
    UIEventTypeHover = 11,
    UIEventTypeTransform = 14
};
typedef NS_OPTIONS(NSInteger, UIEventButtonMask) { UIEventButtonMaskPrimary = 1, UIEventButtonMaskSecondary = 2 };
@interface UIEvent : NSObject
@property (readonly) UIEventType type;
@property (readonly) NSTimeInterval timestamp;
@property (readonly) UIKeyModifierFlags modifierFlags;
@property (readonly) UIEventButtonMask buttonMask;
@end
@interface UIPressesEvent : UIEvent
@end
typedef NS_ENUM(NSInteger, UITouchType) { UITouchTypeDirect, UITouchTypeIndirect, UITouchTypePencil, UITouchTypeIndirectPointer };
@interface UITouch : NSObject
@property (readonly) NSTimeInterval timestamp;
@property (readonly) NSUInteger tapCount;
@property (readonly) UITouchType type;
- (CGPoint)locationInView:(UIView *)v;
@end
@class UIKeyCommand;
@protocol UIResponderStandardEditActions <NSObject>
@optional
- (void)cut:(id)sender;
- (void)copy:(id)sender;
- (void)paste:(id)sender;
- (void)selectAll:(id)sender;
@end
@interface UIResponder : NSObject <UIResponderStandardEditActions>
@property (readonly) UIResponder *nextResponder;
@property (readonly) BOOL canBecomeFirstResponder, isFirstResponder;
@property (readonly) NSUndoManager *undoManager;
@property (readonly) NSArray<UIKeyCommand *> *keyCommands;
@property (strong) UIView *inputView;
- (BOOL)becomeFirstResponder;
- (BOOL)resignFirstResponder;
- (void)reloadInputViews;
- (BOOL)canPerformAction:(SEL)a withSender:(id)sender;
- (void)pressesBegan:(NSSet<UIPress *> *)p withEvent:(UIPressesEvent *)e;
- (void)pressesEnded:(NSSet<UIPress *> *)p withEvent:(UIPressesEvent *)e;
- (void)pressesCancelled:(NSSet<UIPress *> *)p withEvent:(UIPressesEvent *)e;
@end

/* ---- accessibility ---- */
typedef uint64_t UIAccessibilityTraits;
typedef uint32_t UIAccessibilityNotifications;
extern UIAccessibilityTraits UIAccessibilityTraitNone, UIAccessibilityTraitButton, UIAccessibilityTraitLink, UIAccessibilityTraitSearchField, UIAccessibilityTraitImage,
    UIAccessibilityTraitHeader, UIAccessibilityTraitAdjustable, UIAccessibilityTraitUpdatesFrequently, UIAccessibilityTraitStaticText, UIAccessibilityTraitNotEnabled,
    UIAccessibilityTraitSelected, UIAccessibilityTraitKeyboardKey, UIAccessibilityTraitSummaryElement;
extern UIAccessibilityNotifications UIAccessibilityAnnouncementNotification, UIAccessibilityScreenChangedNotification, UIAccessibilityLayoutChangedNotification;
void UIAccessibilityPostNotification(UIAccessibilityNotifications n, id argument);
typedef NSString *UIAccessibilityPriority;
extern UIAccessibilityPriority const UIAccessibilityPriorityHigh, UIAccessibilityPriorityDefault, UIAccessibilityPriorityLow;
extern NSString *const UIAccessibilitySpeechAttributeAnnouncementPriority;
BOOL UIAccessibilityIsVoiceOverRunning(void);
BOOL UIAccessibilityIsReduceMotionEnabled(void);
CGRect UIAccessibilityConvertFrameToScreenCoordinates(CGRect r, UIView *v);
typedef NS_ENUM(NSInteger, UIAccessibilityContainerType) {
    UIAccessibilityContainerTypeNone,
    UIAccessibilityContainerTypeDataTable,
    UIAccessibilityContainerTypeList,
    UIAccessibilityContainerTypeLandmark,
    UIAccessibilityContainerTypeSemanticGroup
};
@class UIAccessibilityCustomAction;
typedef BOOL (^UIAccessibilityCustomActionHandler)(UIAccessibilityCustomAction *a);
@interface UIAccessibilityCustomAction : NSObject
- (instancetype)initWithName:(NSString *)name actionHandler:(UIAccessibilityCustomActionHandler)h;
@property (copy) NSString *name;
@property (copy) UIAccessibilityCustomActionHandler actionHandler;
@end
#define SPOKEN                                                                                                                                                                     \
    @property (copy) NSString *accessibilityLabel, *accessibilityHint, *accessibilityValue, *accessibilityIdentifier;                                                              \
    @property UIAccessibilityTraits accessibilityTraits;                                                                                                                           \
    @property CGRect accessibilityFrame;                                                                                                                                           \
    @property CGPoint accessibilityActivationPoint;                                                                                                                                \
    @property BOOL isAccessibilityElement, accessibilityElementsHidden, accessibilityViewIsModal;                                                                                  \
    @property (strong) NSArray *accessibilityElements;                                                                                                                             \
    @property UIAccessibilityContainerType accessibilityContainerType;                                                                                                             \
    @property (strong) NSArray<UIAccessibilityCustomAction *> *accessibilityCustomActions;                                                                                         \
    -(BOOL)accessibilityActivate;                                                                                                                                                  \
    -(void)accessibilityIncrement;                                                                                                                                                 \
    -(void)accessibilityDecrement;                                                                                                                                                 \
    -(BOOL)accessibilityPerformEscape;                                                                                                                                             \
    -(BOOL)accessibilityPerformMagicTap;
@interface UIAccessibilityElement : UIResponder
SPOKEN
- (instancetype)initWithAccessibilityContainer:(id)c;
@end

/* ---- views ---- */
@protocol UIInteraction <NSObject>
@end
@class UIGestureRecognizer;
typedef NS_OPTIONS(NSUInteger, UIViewAutoresizing) { UIViewAutoresizingFlexibleWidth = 2, UIViewAutoresizingFlexibleHeight = 16 };
typedef NS_OPTIONS(NSUInteger, UIViewAnimationOptions) { UIViewAnimationOptionAllowUserInteraction = 2, UIViewAnimationOptionBeginFromCurrentState = 4 };
@interface UIView : UIResponder <CALayerDelegate, UICoordinateSpace, UITraitEnvironment>
SPOKEN
- (instancetype)initWithFrame:(CGRect)f DESIGNATED;
@property (readonly, strong) CALayer *layer;
@property CGRect frame, bounds;
@property CGPoint center;
@property CGAffineTransform transform;
@property CGFloat alpha;
@property (getter=isHidden) BOOL hidden;
@property BOOL clipsToBounds, userInteractionEnabled, multipleTouchEnabled;
@property (copy) UIColor *backgroundColor;
@property (strong) UIColor *tintColor;
@property UIViewAutoresizing autoresizingMask;
@property UIUserInterfaceStyle overrideUserInterfaceStyle;
@property (readonly) UIView *superview;
@property (readonly, copy) NSArray<UIView *> *subviews;
@property (readonly) UIWindow *window;
@property (readonly) UIEdgeInsets safeAreaInsets;
@property (readonly) CGSize intrinsicContentSize;
@property (readonly) UIUserInterfaceLayoutDirection effectiveUserInterfaceLayoutDirection;
@property (class, readonly) NSTimeInterval inheritedAnimationDuration;
@property (copy) NSArray<UIGestureRecognizer *> *gestureRecognizers;
- (void)addSubview:(UIView *)v;
- (void)insertSubview:(UIView *)v atIndex:(NSInteger)i;
- (void)insertSubview:(UIView *)v aboveSubview:(UIView *)s;
- (void)removeFromSuperview;
- (void)didMoveToWindow;
- (void)layoutSubviews;
- (void)layoutIfNeeded;
- (void)safeAreaInsetsDidChange;
- (CGSize)sizeThatFits:(CGSize)s;
- (CGRect)frameForAlignmentRect:(CGRect)r;
- (UIView *)hitTest:(CGPoint)p withEvent:(UIEvent *)e;
- (BOOL)pointInside:(CGPoint)p withEvent:(UIEvent *)e;
- (CGPoint)convertPoint:(CGPoint)p fromView:(UIView *)v;
- (CGPoint)convertPoint:(CGPoint)p toView:(UIView *)v;
- (CGRect)convertRect:(CGRect)r fromView:(UIView *)v;
- (CGRect)convertRect:(CGRect)r toView:(UIView *)v;
- (CGRect)convertRect:(CGRect)r fromCoordinateSpace:(id<UICoordinateSpace>)s;
- (void)addGestureRecognizer:(UIGestureRecognizer *)g;
- (void)addInteraction:(id<UIInteraction>)i;
+ (void)animateWithDuration:(NSTimeInterval)d delay:(NSTimeInterval)w options:(UIViewAnimationOptions)o animations:(void (^)(void))a completion:(void (^)(BOOL finished))c;
+ (void)animateWithDuration:(NSTimeInterval)d animations:(void (^)(void))a;
@end
@interface UIScreen : NSObject
@property (readonly) id<UICoordinateSpace> coordinateSpace;
@end
@interface UIWindow : UIView
- (instancetype)initWithWindowScene:(UIWindowScene *)s;
@property (strong) UIViewController *rootViewController;
@property (readonly, getter=isKeyWindow) BOOL keyWindow;
@property (weak) UIWindowScene *windowScene;
@property (readonly) UIScreen *screen;
- (void)makeKeyAndVisible;
@end
@interface UILabel : UIView
@property (strong) UIFont *font;
@property (copy) NSString *text;
@end

/* ---- controls ---- */
typedef NS_OPTIONS(NSUInteger, UIControlEvents) { UIControlEventValueChanged = 1 << 12, UIControlEventPrimaryActionTriggered = 1 << 13, UIControlEventEditingChanged = 1 << 17 };
typedef NS_ENUM(NSInteger, UIControlContentHorizontalAlignment) {
    UIControlContentHorizontalAlignmentCenter,
    UIControlContentHorizontalAlignmentLeft,
    UIControlContentHorizontalAlignmentRight,
    UIControlContentHorizontalAlignmentFill,
    UIControlContentHorizontalAlignmentLeading,
    UIControlContentHorizontalAlignmentTrailing
};
@interface UIControl : UIView
@property (getter=isEnabled) BOOL enabled;
@property (getter=isSelected) BOOL selected;
@property (readonly, getter=isTracking) BOOL tracking;
@property UIControlContentHorizontalAlignment contentHorizontalAlignment;
- (void)addTarget:(id)t action:(SEL)a forControlEvents:(UIControlEvents)e;
- (void)sendActionsForControlEvents:(UIControlEvents)e;
@end
@interface UIBackgroundConfiguration : NSObject
@property (strong) UIColor *backgroundColor;
@end
@interface UIButtonConfiguration : NSObject
@property (class, readonly) UIButtonConfiguration *plainButtonConfiguration, *borderedButtonConfiguration;
+ (instancetype)plainButtonConfiguration;
+ (instancetype)borderedButtonConfiguration;
@property (copy) NSString *title;
@property NSLineBreakMode titleLineBreakMode;
@property (strong) UIImage *image;
@property CGFloat imagePadding;
@property NSDirectionalEdgeInsets contentInsets;
@property (strong) UIColor *baseForegroundColor;
@property (strong) UIBackgroundConfiguration *background;
@property (copy) UIColor * (^imageColorTransformer)(UIColor *c);
@end
typedef NS_ENUM(NSInteger, UIButtonType) { UIButtonTypeCustom, UIButtonTypeSystem };
@interface UIButton : UIControl
+ (instancetype)buttonWithType:(UIButtonType)t;
@property (strong) UIButtonConfiguration *configuration;
@property (readonly) UILabel *titleLabel;
@end
@interface UISwitch : UIControl
@property (getter=isOn) BOOL on;
- (void)setOn:(BOOL)on animated:(BOOL)a;
@end
@interface UISlider : UIControl
@property float value, minimumValue, maximumValue;
@end
typedef NS_ENUM(NSInteger, UIProgressViewStyle) { UIProgressViewStyleDefault, UIProgressViewStyleBar };
@interface UIProgressView : UIView
- (instancetype)initWithProgressViewStyle:(UIProgressViewStyle)s;
@property float progress;
@end
typedef NS_ENUM(NSInteger, UIActivityIndicatorViewStyle) { UIActivityIndicatorViewStyleMedium = 100, UIActivityIndicatorViewStyleLarge = 101 };
@interface UIActivityIndicatorView : UIView
- (instancetype)initWithActivityIndicatorStyle:(UIActivityIndicatorViewStyle)s;
@property UIActivityIndicatorViewStyle activityIndicatorViewStyle;
- (void)startAnimating;
@end

/* ---- typing ---- */
typedef NS_ENUM(NSInteger, UITextStorageDirection) { UITextStorageDirectionForward, UITextStorageDirectionBackward };
typedef NS_ENUM(NSInteger, UITextLayoutDirection) { UITextLayoutDirectionRight = 2, UITextLayoutDirectionLeft, UITextLayoutDirectionUp, UITextLayoutDirectionDown };
typedef NS_ENUM(NSInteger, UITextAutocapitalizationType) {
    UITextAutocapitalizationTypeNone,
    UITextAutocapitalizationTypeWords,
    UITextAutocapitalizationTypeSentences,
    UITextAutocapitalizationTypeAllCharacters
};
typedef NS_ENUM(NSInteger, UITextAutocorrectionType) { UITextAutocorrectionTypeDefault, UITextAutocorrectionTypeNo, UITextAutocorrectionTypeYes };
typedef NS_ENUM(NSInteger, UITextSpellCheckingType) { UITextSpellCheckingTypeDefault, UITextSpellCheckingTypeNo, UITextSpellCheckingTypeYes };
typedef NS_ENUM(NSInteger, UITextSmartQuotesType) { UITextSmartQuotesTypeDefault, UITextSmartQuotesTypeNo, UITextSmartQuotesTypeYes };
typedef NS_ENUM(NSInteger, UITextSmartDashesType) { UITextSmartDashesTypeDefault, UITextSmartDashesTypeNo, UITextSmartDashesTypeYes };
typedef NS_ENUM(NSInteger, UITextSmartInsertDeleteType) { UITextSmartInsertDeleteTypeDefault, UITextSmartInsertDeleteTypeNo, UITextSmartInsertDeleteTypeYes };
typedef NS_ENUM(NSInteger, UIKeyboardType) {
    UIKeyboardTypeDefault,
    UIKeyboardTypeASCIICapable,
    UIKeyboardTypeNumbersAndPunctuation,
    UIKeyboardTypeURL,
    UIKeyboardTypeNumberPad,
    UIKeyboardTypePhonePad,
    UIKeyboardTypeNamePhonePad,
    UIKeyboardTypeEmailAddress,
    UIKeyboardTypeDecimalPad
};
typedef NS_ENUM(NSInteger, UIReturnKeyType) {
    UIReturnKeyDefault,
    UIReturnKeyGo,
    UIReturnKeyGoogle,
    UIReturnKeyJoin,
    UIReturnKeyNext,
    UIReturnKeyRoute,
    UIReturnKeySearch,
    UIReturnKeySend,
    UIReturnKeyYahoo,
    UIReturnKeyDone
};
typedef NSString *UITextContentType;
extern UITextContentType const UITextContentTypePassword, UITextContentTypeEmailAddress, UITextContentTypeTelephoneNumber, UITextContentTypeURL;
@protocol UITextInputTraits <NSObject>
@optional
@property UITextAutocapitalizationType autocapitalizationType;
@property UITextAutocorrectionType autocorrectionType;
@property UITextSpellCheckingType spellCheckingType;
@property UITextSmartQuotesType smartQuotesType;
@property UITextSmartDashesType smartDashesType;
@property UITextSmartInsertDeleteType smartInsertDeleteType;
@property UIKeyboardType keyboardType;
@property UIReturnKeyType returnKeyType;
@property (getter=isSecureTextEntry) BOOL secureTextEntry;
@property (copy) UITextContentType textContentType;
@end
@protocol UIKeyInput <UITextInputTraits>
@property (readonly) BOOL hasText;
- (void)insertText:(NSString *)s;
- (void)deleteBackward;
@end
@interface UITextPosition : NSObject
@end
@interface UITextRange : NSObject
@property (readonly, getter=isEmpty) BOOL empty;
@property (readonly) UITextPosition *start, *end;
@end
@interface UITextSelectionRect : NSObject
@end
@protocol UITextInput;
@protocol UITextInputDelegate <NSObject>
- (void)selectionWillChange:(id<UITextInput>)t;
- (void)selectionDidChange:(id<UITextInput>)t;
@end
@protocol UITextInputTokenizer <NSObject>
@end
@protocol UITextInput <UIKeyInput>
- (NSString *)textInRange:(UITextRange *)r;
- (void)replaceRange:(UITextRange *)r withText:(NSString *)s;
@property (copy) UITextRange *selectedTextRange;
@property (readonly) UITextRange *markedTextRange;
@property (copy) NSDictionary<NSString *, id> *markedTextStyle;
- (void)setMarkedText:(NSString *)s selectedRange:(NSRange)r;
- (void)unmarkText;
@property (readonly) UITextPosition *beginningOfDocument, *endOfDocument;
- (UITextRange *)textRangeFromPosition:(UITextPosition *)a toPosition:(UITextPosition *)b;
- (UITextPosition *)positionFromPosition:(UITextPosition *)p offset:(NSInteger)n;
- (UITextPosition *)positionFromPosition:(UITextPosition *)p inDirection:(UITextLayoutDirection)d offset:(NSInteger)n;
- (NSComparisonResult)comparePosition:(UITextPosition *)a toPosition:(UITextPosition *)b;
- (NSInteger)offsetFromPosition:(UITextPosition *)a toPosition:(UITextPosition *)b;
@property (weak) id<UITextInputDelegate> inputDelegate;
@property (readonly) id<UITextInputTokenizer> tokenizer;
- (UITextPosition *)positionWithinRange:(UITextRange *)r farthestInDirection:(UITextLayoutDirection)d;
- (UITextRange *)characterRangeByExtendingPosition:(UITextPosition *)p inDirection:(UITextLayoutDirection)d;
- (NSWritingDirection)baseWritingDirectionForPosition:(UITextPosition *)p inDirection:(UITextStorageDirection)d;
- (void)setBaseWritingDirection:(NSWritingDirection)w forRange:(UITextRange *)r;
- (CGRect)firstRectForRange:(UITextRange *)r;
- (CGRect)caretRectForPosition:(UITextPosition *)p;
- (NSArray<UITextSelectionRect *> *)selectionRectsForRange:(UITextRange *)r;
- (UITextPosition *)closestPositionToPoint:(CGPoint)p;
- (UITextPosition *)closestPositionToPoint:(CGPoint)p withinRange:(UITextRange *)r;
- (UITextRange *)characterRangeAtPoint:(CGPoint)p;
@end
@interface UITextInputStringTokenizer : NSObject <UITextInputTokenizer>
- (instancetype)initWithTextInput:(UIResponder<UITextInput> *)t;
@end
#define TYPES                                                                                                                                                                      \
    @property UITextAutocapitalizationType autocapitalizationType;                                                                                                                 \
    @property UITextAutocorrectionType autocorrectionType;                                                                                                                         \
    @property UITextSpellCheckingType spellCheckingType;                                                                                                                           \
    @property UITextSmartQuotesType smartQuotesType;                                                                                                                               \
    @property UITextSmartDashesType smartDashesType;                                                                                                                               \
    @property UIKeyboardType keyboardType;                                                                                                                                         \
    @property UIReturnKeyType returnKeyType;                                                                                                                                       \
    @property (getter=isSecureTextEntry) BOOL secureTextEntry;                                                                                                                     \
    @property (copy) UITextContentType textContentType;
@class UITextField, UITextView;
@protocol UITextFieldDelegate <NSObject>
@optional
- (BOOL)textField:(UITextField *)t shouldChangeCharactersInRange:(NSRange)r replacementString:(NSString *)s;
- (void)textFieldDidChangeSelection:(UITextField *)t;
- (BOOL)textFieldShouldReturn:(UITextField *)t;
@end
typedef NS_ENUM(NSInteger, UITextBorderStyle) { UITextBorderStyleNone };
@interface UITextField : UIControl <UITextInput>
TYPES
@property (copy) NSString *text;
@property UITextBorderStyle borderStyle;
@property (weak) id<UITextFieldDelegate> delegate;
@property (copy) NSDictionary<NSString *, id> *defaultTextAttributes;
@property (copy) NSAttributedString *attributedPlaceholder;
@end
typedef NS_ENUM(NSInteger, UIScrollViewContentInsetAdjustmentBehavior) {
    UIScrollViewContentInsetAdjustmentAutomatic,
    UIScrollViewContentInsetAdjustmentScrollableAxes,
    UIScrollViewContentInsetAdjustmentNever,
    UIScrollViewContentInsetAdjustmentAlways
};
typedef NS_ENUM(NSInteger, UIScrollViewKeyboardDismissMode) {
    UIScrollViewKeyboardDismissModeNone,
    UIScrollViewKeyboardDismissModeOnDrag,
    UIScrollViewKeyboardDismissModeInteractive
};
@class UIPanGestureRecognizer, UIScrollView;
@protocol UIScrollViewDelegate <NSObject>
@optional
- (void)scrollViewDidScroll:(UIScrollView *)s;
- (void)scrollViewWillBeginDragging:(UIScrollView *)s;
- (BOOL)scrollViewShouldScrollToTop:(UIScrollView *)s;
@end
@protocol UIGestureRecognizerDelegate <NSObject>
@optional
- (BOOL)gestureRecognizerShouldBegin:(UIGestureRecognizer *)g;
- (BOOL)gestureRecognizer:(UIGestureRecognizer *)g shouldBeRequiredToFailByGestureRecognizer:(UIGestureRecognizer *)other;
@end
extern const CGFloat UIScrollViewDecelerationRateNormal;
@interface UIScrollView : UIView <UIGestureRecognizerDelegate>
@property (weak) id<UIScrollViewDelegate> delegate;
@property CGPoint contentOffset;
@property CGSize contentSize;
@property UIEdgeInsets contentInset, verticalScrollIndicatorInsets, horizontalScrollIndicatorInsets;
@property (nonatomic) CGFloat decelerationRate;
@property UIScrollViewContentInsetAdjustmentBehavior contentInsetAdjustmentBehavior;
@property UIScrollViewKeyboardDismissMode keyboardDismissMode;
@property (nonatomic) BOOL bounces;
@property (nonatomic) BOOL alwaysBounceHorizontal;
@property BOOL automaticallyAdjustsScrollIndicatorInsets, showsVerticalScrollIndicator, showsHorizontalScrollIndicator, alwaysBounceVertical, scrollsToTop;
@property (getter=isScrollEnabled) BOOL scrollEnabled;
@property (readonly, getter=isDragging) BOOL dragging;
@property (readonly, getter=isDecelerating) BOOL decelerating;
@property (readonly) UIPanGestureRecognizer *panGestureRecognizer;
- (void)setContentOffset:(CGPoint)p animated:(BOOL)a;
- (BOOL)touchesShouldCancelInContentView:(UIView *)v;
@end
/* UIView has this one as well; the class itself is the delegate there. */
@interface UIView (Gestures)
- (BOOL)gestureRecognizerShouldBegin:(UIGestureRecognizer *)g;
@end
@protocol UITextViewDelegate <UIScrollViewDelegate>
@optional
- (BOOL)textView:(UITextView *)t shouldChangeTextInRange:(NSRange)r replacementText:(NSString *)s;
- (void)textViewDidChange:(UITextView *)t;
- (void)textViewDidChangeSelection:(UITextView *)t;
@end
@interface UITextView : UIScrollView <UITextInput>
TYPES
+ (instancetype)textViewUsingTextLayoutManager:(BOOL)yes;
@property (weak) id<UITextViewDelegate> delegate;
@property (copy) NSString *text;
@property (copy) NSAttributedString *attributedText;
@property (copy) NSDictionary<NSString *, id> *typingAttributes;
@property UIEdgeInsets textContainerInset;
@property (readonly) NSTextContainer *textContainer;
@property (readonly) NSTextStorage *textStorage;
@property (getter=isEditable) BOOL editable;
@property (getter=isSelectable) BOOL selectable;
@end

/* ---- gestures ---- */
typedef NS_ENUM(NSInteger, UIGestureRecognizerState) {
    UIGestureRecognizerStatePossible,
    UIGestureRecognizerStateBegan,
    UIGestureRecognizerStateChanged,
    UIGestureRecognizerStateEnded,
    UIGestureRecognizerStateCancelled,
    UIGestureRecognizerStateFailed
};
@interface UIGestureRecognizer : NSObject
- (instancetype)initWithTarget:(id)t action:(SEL)a;
@property UIGestureRecognizerState state;
@property (readonly) UIView *view;
@property (getter=isEnabled) BOOL enabled;
@property BOOL cancelsTouchesInView, delaysTouchesEnded;
@property (weak) id<UIGestureRecognizerDelegate> delegate;
@property (copy) NSArray<NSNumber *> *allowedTouchTypes;
@property (readonly) UIKeyModifierFlags modifierFlags;
- (CGPoint)locationInView:(UIView *)v;
- (BOOL)canPreventGestureRecognizer:(UIGestureRecognizer *)g;
- (BOOL)canBePreventedByGestureRecognizer:(UIGestureRecognizer *)g;
- (void)touchesBegan:(NSSet<UITouch *> *)t withEvent:(UIEvent *)e;
- (void)touchesMoved:(NSSet<UITouch *> *)t withEvent:(UIEvent *)e;
- (void)touchesEnded:(NSSet<UITouch *> *)t withEvent:(UIEvent *)e;
- (void)touchesCancelled:(NSSet<UITouch *> *)t withEvent:(UIEvent *)e;
@end
typedef NS_OPTIONS(NSInteger, UIScrollTypeMask) { UIScrollTypeMaskDiscrete = 1, UIScrollTypeMaskContinuous = 2, UIScrollTypeMaskAll = 3 };
@interface UIPanGestureRecognizer : UIGestureRecognizer
@property UIScrollTypeMask allowedScrollTypesMask;
- (CGPoint)translationInView:(UIView *)v;
- (CGPoint)velocityInView:(UIView *)v;
@end
@interface UIScreenEdgePanGestureRecognizer : UIPanGestureRecognizer
@property UIRectEdge edges;
@end
@interface UIHoverGestureRecognizer : UIGestureRecognizer
@end

/* ---- drops ---- */
@interface NSItemProvider : NSObject
- (instancetype)initWithContentsOfURL:(NSURL *)file;
@property (copy) NSString *suggestedName;
@property (readonly, copy) NSArray<NSString *> *registeredTypeIdentifiers;
- (NSProgress *)loadFileRepresentationForTypeIdentifier:(NSString *)t completionHandler:(void (^)(NSURL *url, NSError *error))h;
@end
@interface UIDragItem : NSObject
@property (readonly) NSItemProvider *itemProvider;
@end
@protocol UIDragDropSession <NSObject>
@property (readonly) NSArray<UIDragItem *> *items;
- (CGPoint)locationInView:(UIView *)v;
- (BOOL)hasItemsConformingToTypeIdentifiers:(NSArray<NSString *> *)t;
- (BOOL)canLoadObjectsOfClass:(Class)c;
@end
@protocol UIDropSession <UIDragDropSession>
- (NSProgress *)loadObjectsOfClass:(Class)c completion:(void (^)(NSArray *objects))h;
@end
typedef NS_ENUM(NSUInteger, UIDropOperation) { UIDropOperationCancel, UIDropOperationForbidden, UIDropOperationCopy, UIDropOperationMove };
@interface UIDropProposal : NSObject
- (instancetype)initWithDropOperation:(UIDropOperation)o;
@end
@class UIDropInteraction;
@protocol UIDropInteractionDelegate <NSObject>
@optional
- (BOOL)dropInteraction:(UIDropInteraction *)i canHandleSession:(id<UIDropSession>)s;
- (UIDropProposal *)dropInteraction:(UIDropInteraction *)i sessionDidUpdate:(id<UIDropSession>)s;
- (void)dropInteraction:(UIDropInteraction *)i sessionDidExit:(id<UIDropSession>)s;
- (void)dropInteraction:(UIDropInteraction *)i sessionDidEnd:(id<UIDropSession>)s;
- (void)dropInteraction:(UIDropInteraction *)i performDrop:(id<UIDropSession>)s;
@end
@interface UIDropInteraction : NSObject <UIInteraction>
- (instancetype)initWithDelegate:(id<UIDropInteractionDelegate>)d;
@end

/* ---- menus ---- */
@interface UIMenuElement : NSObject
@end
@interface UIAction : UIMenuElement
+ (instancetype)actionWithTitle:(NSString *)t image:(UIImage *)i identifier:(NSString *)n handler:(void (^)(UIAction *a))h;
@end
@interface UIMenu : UIMenuElement
+ (UIMenu *)menuWithChildren:(NSArray<UIMenuElement *> *)c;
@end
@interface UIKeyCommand : UIMenuElement
+ (instancetype)keyCommandWithInput:(NSString *)i modifierFlags:(UIKeyModifierFlags)f action:(SEL)a;
@property (readonly) UIKeyModifierFlags modifierFlags;
@property BOOL wantsPriorityOverSystemBehavior;
@end
@interface UIEditMenuConfiguration : NSObject
+ (instancetype)configurationWithIdentifier:(id<NSCopying>)i sourcePoint:(CGPoint)p;
@end
@class UIEditMenuInteraction;
@protocol UIEditMenuInteractionDelegate <NSObject>
@optional
- (UIMenu *)editMenuInteraction:(UIEditMenuInteraction *)i menuForConfiguration:(UIEditMenuConfiguration *)c suggestedActions:(NSArray<UIMenuElement *> *)s;
@end
@interface UIEditMenuInteraction : NSObject <UIInteraction>
- (instancetype)initWithDelegate:(id<UIEditMenuInteractionDelegate>)d;
- (void)presentEditMenuWithConfiguration:(UIEditMenuConfiguration *)c;
@end
@interface UIPasteboard : NSObject
@property (class, readonly) UIPasteboard *generalPasteboard;
@property (copy) NSString *string;
@property (copy) UIImage *image;
@property (copy) NSArray<NSDictionary<NSString *, id> *> *items;
@property (copy) NSArray<NSItemProvider *> *itemProviders;
@property (readonly) BOOL hasStrings, hasImages;
- (BOOL)containsPasteboardTypes:(NSArray<NSString *> *)types;
- (NSData *)dataForPasteboardType:(NSString *)type;
- (void)setData:(NSData *)data forPasteboardType:(NSString *)type;
@end

/* ---- taps for the hand ---- */
@interface UIFeedbackGenerator : NSObject
- (void)prepare;
@end
typedef NS_ENUM(NSInteger, UIImpactFeedbackStyle) {
    UIImpactFeedbackStyleLight,
    UIImpactFeedbackStyleMedium,
    UIImpactFeedbackStyleHeavy,
    UIImpactFeedbackStyleSoft,
    UIImpactFeedbackStyleRigid
};
@interface UIImpactFeedbackGenerator : UIFeedbackGenerator
- (instancetype)initWithStyle:(UIImpactFeedbackStyle)s;
- (void)impactOccurred;
@end
@interface UISelectionFeedbackGenerator : UIFeedbackGenerator
- (void)selectionChanged;
@end
typedef NS_ENUM(NSInteger, UINotificationFeedbackType) { UINotificationFeedbackTypeSuccess, UINotificationFeedbackTypeWarning, UINotificationFeedbackTypeError };
@interface UINotificationFeedbackGenerator : UIFeedbackGenerator
- (void)notificationOccurred:(UINotificationFeedbackType)t;
@end

/* ---- the app, its scenes and controllers ---- */
typedef NS_ENUM(NSInteger, UIDeviceOrientation) {
    UIDeviceOrientationUnknown,
    UIDeviceOrientationPortrait,
    UIDeviceOrientationPortraitUpsideDown,
    UIDeviceOrientationLandscapeLeft,
    UIDeviceOrientationLandscapeRight,
    UIDeviceOrientationFaceUp,
    UIDeviceOrientationFaceDown
};
typedef NS_ENUM(NSInteger, UIInterfaceOrientation) {
    UIInterfaceOrientationUnknown = UIDeviceOrientationUnknown,
    UIInterfaceOrientationPortrait = UIDeviceOrientationPortrait,
    UIInterfaceOrientationPortraitUpsideDown = UIDeviceOrientationPortraitUpsideDown,
    UIInterfaceOrientationLandscapeLeft = UIDeviceOrientationLandscapeRight,
    UIInterfaceOrientationLandscapeRight = UIDeviceOrientationLandscapeLeft
};
typedef NS_OPTIONS(NSUInteger, UIInterfaceOrientationMask) {
    UIInterfaceOrientationMaskPortrait = 1 << UIInterfaceOrientationPortrait,
    UIInterfaceOrientationMaskLandscapeLeft = 1 << UIInterfaceOrientationLandscapeLeft,
    UIInterfaceOrientationMaskLandscapeRight = 1 << UIInterfaceOrientationLandscapeRight,
    UIInterfaceOrientationMaskPortraitUpsideDown = 1 << UIInterfaceOrientationPortraitUpsideDown
};
typedef NS_ENUM(NSInteger, UIStatusBarStyle) { UIStatusBarStyleDefault, UIStatusBarStyleLightContent, UIStatusBarStyleDarkContent = 3 };
typedef NS_ENUM(NSInteger, UIStatusBarAnimation) { UIStatusBarAnimationNone, UIStatusBarAnimationFade, UIStatusBarAnimationSlide };
@interface UIDevice : NSObject
@property (class, readonly) UIDevice *currentDevice;
@property (readonly) UIUserInterfaceIdiom userInterfaceIdiom;
@property (readonly) UIDeviceOrientation orientation;
@property (readonly) NSString *systemVersion;
- (void)beginGeneratingDeviceOrientationNotifications;
- (void)endGeneratingDeviceOrientationNotifications;
@end
@protocol UIViewControllerTransitionCoordinatorContext <NSObject>
@end
@protocol UIViewControllerTransitionCoordinator <UIViewControllerTransitionCoordinatorContext>
- (BOOL)animateAlongsideTransition:(void (^)(id<UIViewControllerTransitionCoordinatorContext> context))animation
                        completion:(void (^)(id<UIViewControllerTransitionCoordinatorContext> context))completion;
@end
typedef NS_OPTIONS(NSUInteger, UIPopoverArrowDirection) {
    UIPopoverArrowDirectionUp = 1,
    UIPopoverArrowDirectionDown = 2,
    UIPopoverArrowDirectionLeft = 4,
    UIPopoverArrowDirectionRight = 8,
    UIPopoverArrowDirectionAny = 15
};
@class UIPresentationController;
@protocol UIAdaptivePresentationControllerDelegate <NSObject>
@optional
- (void)presentationControllerDidDismiss:(UIPresentationController *)c;
@end
@interface UIPresentationController : NSObject
@property (weak) id<UIAdaptivePresentationControllerDelegate> delegate;
@end
@interface UIPopoverPresentationController : UIPresentationController
@property (strong) UIView *sourceView;
@property CGRect sourceRect;
@property UIPopoverArrowDirection permittedArrowDirections;
@end
@interface UIViewController : UIResponder <UITraitEnvironment>
- (instancetype)initWithNibName:(NSString *)n bundle:(NSBundle *)b DESIGNATED;
- (instancetype)initWithCoder:(NSCoder *)c DESIGNATED;
@property (strong) UIView *view;
@property (readonly) UIView *viewIfLoaded;
@property UIUserInterfaceStyle overrideUserInterfaceStyle;
@property (readonly) UIInterfaceOrientationMask supportedInterfaceOrientations;
@property (readonly) BOOL prefersStatusBarHidden, prefersHomeIndicatorAutoHidden;
@property (readonly) UIStatusBarStyle preferredStatusBarStyle;
@property (readonly) UIStatusBarAnimation preferredStatusBarUpdateAnimation;
- (void)viewDidLoad;
- (void)viewWillAppear:(BOOL)animated;
- (void)setNeedsStatusBarAppearanceUpdate;
- (void)setNeedsUpdateOfHomeIndicatorAutoHidden;
- (void)setNeedsUpdateOfSupportedInterfaceOrientations;
- (id<UITraitChangeRegistration>)registerForTraitChanges:(NSArray<UITraitType> *)t withHandler:(UITraitChangeHandler)h;
@property (readonly) UIViewController *presentedViewController, *presentingViewController;
@property (readonly) UIPresentationController *presentationController;
@property (readonly, getter=isBeingPresented) BOOL beingPresented;
@property (readonly, getter=isBeingDismissed) BOOL beingDismissed;
@property (readonly) id<UIViewControllerTransitionCoordinator> transitionCoordinator;
@property (readonly) UIPopoverPresentationController *popoverPresentationController;
- (void)presentViewController:(UIViewController *)c animated:(BOOL)animated completion:(void (^)(void))done;
- (void)dismissViewControllerAnimated:(BOOL)animated completion:(void (^)(void))done;
@end
@interface NSUserActivity : NSObject
- (instancetype)initWithActivityType:(NSString *)t;
@property (readonly, copy) NSString *activityType;
@property (copy) NSDictionary *userInfo;
@property (copy) NSURL *webpageURL;
@property (getter=isEligibleForHandoff) BOOL eligibleForHandoff;
- (void)addUserInfoEntriesFromDictionary:(NSDictionary *)d;
- (void)becomeCurrent;
- (void)invalidate;
@end
extern NSString *const NSUserActivityTypeBrowsingWeb;
@interface UIOpenURLContext : NSObject
@property (readonly, copy) NSURL *URL;
@end
@interface UISceneSession : NSObject
@property (strong) NSUserActivity *stateRestorationActivity;
@end
@interface UISceneConnectionOptions : NSObject
@property (readonly, copy) NSSet<UIOpenURLContext *> *URLContexts;
@property (readonly, copy) NSSet<NSUserActivity *> *userActivities;
@end
@interface UIScene : UIResponder
@property (copy) NSString *title;
@end
@interface UIWindowSceneGeometryPreferences : NSObject
@end
@interface UIWindowSceneGeometryPreferencesIOS : UIWindowSceneGeometryPreferences
- (instancetype)initWithInterfaceOrientations:(UIInterfaceOrientationMask)m;
@end
@interface UIWindowSceneGeometry : NSObject
@property (readonly) UIInterfaceOrientation interfaceOrientation;
@end
@interface UIWindowScene : UIScene
@property (readonly) UIWindowSceneGeometry *effectiveGeometry;
- (void)requestGeometryUpdateWithPreferences:(UIWindowSceneGeometryPreferences *)p errorHandler:(void (^)(NSError *e))h;
@end
@protocol UISceneDelegate <NSObject>
@optional
- (void)scene:(UIScene *)s willConnectToSession:(UISceneSession *)n options:(UISceneConnectionOptions *)o;
- (void)sceneDidDisconnect:(UIScene *)s;
- (NSUserActivity *)stateRestorationActivityForScene:(UIScene *)s;
- (void)scene:(UIScene *)s openURLContexts:(NSSet<UIOpenURLContext *> *)c;
- (void)scene:(UIScene *)s continueUserActivity:(NSUserActivity *)a;
@end
@protocol UIWindowSceneDelegate <UISceneDelegate>
@optional
@property (strong) UIWindow *window;
@end
typedef NS_ENUM(NSUInteger, UIBackgroundFetchResult) { UIBackgroundFetchResultNewData, UIBackgroundFetchResultNoData, UIBackgroundFetchResultFailed };
@class UIApplication;
@protocol UIApplicationDelegate <NSObject>
@optional
- (BOOL)application:(UIApplication *)a willFinishLaunchingWithOptions:(NSDictionary<NSString *, id> *)o;
- (BOOL)application:(UIApplication *)a didFinishLaunchingWithOptions:(NSDictionary<NSString *, id> *)o;
- (void)application:(UIApplication *)a didRegisterForRemoteNotificationsWithDeviceToken:(NSData *)t;
- (void)application:(UIApplication *)a didFailToRegisterForRemoteNotificationsWithError:(NSError *)e;
- (void)application:(UIApplication *)a didReceiveRemoteNotification:(NSDictionary *)i fetchCompletionHandler:(void (^)(UIBackgroundFetchResult result))h;
@end
typedef NS_ENUM(NSInteger, UIApplicationState) { UIApplicationStateActive, UIApplicationStateInactive, UIApplicationStateBackground };
@interface UIApplication : UIResponder
@property (class, readonly) UIApplication *sharedApplication;
@property (readonly) UIApplicationState applicationState;
@property (assign) id<UIApplicationDelegate> delegate;
@property (getter=isIdleTimerDisabled) BOOL idleTimerDisabled;
- (void)registerForRemoteNotifications;
- (void)unregisterForRemoteNotifications;
- (void)beginReceivingRemoteControlEvents;
- (void)endReceivingRemoteControlEvents;
- (void)openURL:(NSURL *)u options:(NSDictionary *)o completionHandler:(void (^)(BOOL done))h;
- (BOOL)sendAction:(SEL)a to:(id)t from:(id)f forEvent:(UIEvent *)e;
@end
extern NSString *const UIApplicationOpenSettingsURLString;
int UIApplicationMain(int argc, char *argv[], NSString *app, NSString *delegate);
extern NSNotificationName const UIKeyboardWillChangeFrameNotification, UIKeyboardWillHideNotification, UIApplicationDidBecomeActiveNotification,
    UIApplicationWillResignActiveNotification, UIApplicationWillEnterForegroundNotification, UIApplicationDidEnterBackgroundNotification, UIApplicationWillTerminateNotification,
    UIApplicationDidReceiveMemoryWarningNotification, UIApplicationSignificantTimeChangeNotification, UIAccessibilityVoiceOverStatusDidChangeNotification,
    UIAccessibilityReduceMotionStatusDidChangeNotification, UITextInputCurrentInputModeDidChangeNotification;
/* ---- what is shown over the app ---- */
typedef NS_ENUM(NSInteger, UIAlertActionStyle) { UIAlertActionStyleDefault, UIAlertActionStyleCancel, UIAlertActionStyleDestructive };
typedef NS_ENUM(NSInteger, UIAlertControllerStyle) { UIAlertControllerStyleActionSheet, UIAlertControllerStyleAlert };
@interface UIAlertAction : NSObject
+ (instancetype)actionWithTitle:(NSString *)t style:(UIAlertActionStyle)s handler:(void (^)(UIAlertAction *action))h;
@property (readonly) NSString *title;
@property (readonly) UIAlertActionStyle style;
@property (getter=isEnabled) BOOL enabled;
@end
@interface UIAlertController : UIViewController
+ (instancetype)alertControllerWithTitle:(NSString *)t message:(NSString *)m preferredStyle:(UIAlertControllerStyle)s;
- (void)addAction:(UIAlertAction *)a;
@property (readonly) NSArray<UIAlertAction *> *actions;
@property (strong) UIAlertAction *preferredAction;
- (void)addTextFieldWithConfigurationHandler:(void (^)(UITextField *field))h;
@property (readonly) NSArray<UITextField *> *textFields;
@property (readonly) UIAlertControllerStyle preferredStyle;
@end
extern NSNotificationName const UITextFieldTextDidChangeNotification;
typedef NSString *UIActivityType;
@class UIActivityViewController;
@protocol UIActivityItemSource <NSObject>
- (id)activityViewControllerPlaceholderItem:(UIActivityViewController *)c;
- (id)activityViewController:(UIActivityViewController *)c itemForActivityType:(UIActivityType)t;
@optional
- (NSString *)activityViewController:(UIActivityViewController *)c subjectForActivityType:(UIActivityType)t;
@end
@interface UIActivityViewController : UIViewController
- (instancetype)initWithActivityItems:(NSArray *)i applicationActivities:(NSArray *)a;
@property (copy) void (^completionWithItemsHandler)(UIActivityType type, BOOL completed, NSArray *returned, NSError *error);
@end
@class UIDocumentPickerViewController;
@protocol UIDocumentPickerDelegate <NSObject>
@optional
- (void)documentPicker:(UIDocumentPickerViewController *)c didPickDocumentsAtURLs:(NSArray<NSURL *> *)u;
- (void)documentPickerWasCancelled:(UIDocumentPickerViewController *)c;
@end
@interface UIDocumentPickerViewController : UIViewController
- (instancetype)initForOpeningContentTypes:(NSArray<UTType *> *)t asCopy:(BOOL)c;
@property (weak) id<UIDocumentPickerDelegate> delegate;
@property BOOL allowsMultipleSelection;
@property (copy) NSURL *directoryURL;
@end
@interface UITextField (Services)
@property (copy) NSString *placeholder;
@end
NSData *UIImagePNGRepresentation(UIImage *i);
@interface NSURL (Apple)
- (BOOL)startAccessingSecurityScopedResource;
- (void)stopAccessingSecurityScopedResource;
@end
@interface NSBundle (Apple)
@property (readonly) NSArray<NSString *> *preferredLocalizations;
@end

/* ---- photos, sound, the phone ---- */
@interface PHPickerFilter : NSObject
@property (class, readonly) PHPickerFilter *imagesFilter;
@end
typedef NS_ENUM(NSInteger, PHPickerConfigurationAssetRepresentationMode) {
    PHPickerConfigurationAssetRepresentationModeAutomatic,
    PHPickerConfigurationAssetRepresentationModeCurrent,
    PHPickerConfigurationAssetRepresentationModeCompatible
};
typedef NS_ENUM(NSInteger, PHPickerConfigurationSelection) { PHPickerConfigurationSelectionDefault, PHPickerConfigurationSelectionOrdered };
@interface PHPickerConfiguration : NSObject
@property (copy) PHPickerFilter *filter;
@property NSInteger selectionLimit;
@property PHPickerConfigurationAssetRepresentationMode preferredAssetRepresentationMode;
@property PHPickerConfigurationSelection selection;
@end
@interface PHPickerResult : NSObject
@property (readonly) NSItemProvider *itemProvider;
@end
@class PHPickerViewController;
@protocol PHPickerViewControllerDelegate <NSObject>
- (void)picker:(PHPickerViewController *)p didFinishPicking:(NSArray<PHPickerResult *> *)r;
@end
@interface PHPickerViewController : UIViewController
- (instancetype)initWithConfiguration:(PHPickerConfiguration *)c;
@property (weak) id<PHPickerViewControllerDelegate> delegate;
@end
typedef NSString *AVAudioSessionCategory;
enum { AVAudioSessionSetActiveOptionNotifyOthersOnDeactivation = 1 };
extern AVAudioSessionCategory const AVAudioSessionCategoryAmbient, AVAudioSessionCategorySoloAmbient, AVAudioSessionCategoryPlayback;
@interface AVAudioSession : NSObject
+ (AVAudioSession *)sharedInstance;
@property (readonly) AVAudioSessionCategory category;
- (BOOL)setCategory:(AVAudioSessionCategory)c error:(NSError **)e;
- (BOOL)setActive:(BOOL)a error:(NSError **)e;
- (BOOL)setActive:(BOOL)a withOptions:(NSUInteger)o error:(NSError **)e;
@end
typedef NS_ENUM(NSUInteger, CTCellularDataRestrictedState) { kCTCellularDataRestrictedStateUnknown, kCTCellularDataRestricted, kCTCellularDataNotRestricted };
@interface CTCellularData : NSObject
@property (copy) void (^cellularDataRestrictionDidUpdateNotifier)(CTCellularDataRestrictedState state);
@end

typedef uint32_t CFStringEncoding;
enum { kCFStringEncodingInvalidId = 0xffffffffu };
CFStringEncoding CFStringConvertIANACharSetNameToEncoding(CFStringRef name);
NSStringEncoding CFStringConvertEncodingToNSStringEncoding(CFStringEncoding e);
extern NSString *const NSStringEncodingDetectionSuggestedEncodingsKey, *const NSStringEncodingDetectionUseOnlySuggestedEncodingsKey;
@interface NSString (Detection)
+ (NSStringEncoding)stringEncodingForData:(NSData *)d encodingOptions:(NSDictionary *)o convertedString:(NSString **)s usedLossyConversion:(BOOL *)l;
@end
typedef const struct __CFURL *CFURLRef;
typedef const struct __CFDictionary *CFDictionaryRef;
static inline id CFBridgingRelease(const void *x) { return (__bridge_transfer id)x; }
typedef struct CGImageSource *CGImageSourceRef;
typedef struct CGImageDestination *CGImageDestinationRef;
CGImageSourceRef CGImageSourceCreateWithURL(CFURLRef url, CFDictionaryRef options);
size_t CGImageSourceGetPrimaryImageIndex(CGImageSourceRef source);
CFStringRef CGImageSourceGetType(CGImageSourceRef source);
CFDictionaryRef CGImageSourceCopyPropertiesAtIndex(CGImageSourceRef source, size_t index, CFDictionaryRef options);
CGImageRef CGImageSourceCreateThumbnailAtIndex(CGImageSourceRef source, size_t index, CFDictionaryRef options);
CFArrayRef CGImageDestinationCopyTypeIdentifiers(void);
CGImageDestinationRef CGImageDestinationCreateWithURL(CFURLRef url, CFStringRef type, size_t count, CFDictionaryRef options);
void CGImageDestinationAddImage(CGImageDestinationRef destination, CGImageRef image, CFDictionaryRef properties);
bool CGImageDestinationFinalize(CGImageDestinationRef destination);
extern const CFStringRef kCGImagePropertyPixelWidth, kCGImagePropertyPixelHeight, kCGImagePropertyOrientation, kCGImageSourceCreateThumbnailFromImageAlways,
    kCGImageSourceCreateThumbnailWithTransform, kCGImageSourceThumbnailMaxPixelSize, kCGImageDestinationLossyCompressionQuality;

/* ---- UserNotifications ---- */

typedef NSUInteger UNNotificationPresentationOptions, UNAuthorizationOptions, UNNotificationActionOptions, UNNotificationCategoryOptions;
enum {
    UNNotificationPresentationOptionBadge = 1,
    UNNotificationPresentationOptionSound = 2,
    UNNotificationPresentationOptionAlert = 4,
    UNNotificationPresentationOptionList = 8,
    UNNotificationPresentationOptionBanner = 16
};
enum { UNAuthorizationOptionBadge = 1, UNAuthorizationOptionSound = 2, UNAuthorizationOptionAlert = 4 };
enum { UNNotificationActionOptionForeground = 4 };
enum { UNNotificationCategoryOptionCustomDismissAction = 1 };
typedef NSInteger UNAuthorizationStatus;
enum { UNAuthorizationStatusNotDetermined, UNAuthorizationStatusDenied, UNAuthorizationStatusAuthorized, UNAuthorizationStatusProvisional };
extern NSErrorDomain const UNErrorDomain;
enum { UNErrorCodeNotificationsNotAllowed = 1 };
extern NSString *const UNNotificationDefaultActionIdentifier, *const UNNotificationDismissActionIdentifier;
@interface UNNotificationSound : NSObject
@property (class, readonly, copy) UNNotificationSound *defaultSound;
+ (instancetype)soundNamed:(NSString *)name;
@end
@interface UNNotificationAttachment : NSObject
+ (instancetype)attachmentWithIdentifier:(NSString *)identifier URL:(NSURL *)url options:(NSDictionary *)options error:(NSError **)error;
@end
@interface UNNotificationContent : NSObject
@property (readonly, copy) NSDictionary *userInfo;
@property (readonly, copy) NSString *threadIdentifier;
@end
@interface UNMutableNotificationContent : UNNotificationContent
@property (copy) NSString *title, *body, *categoryIdentifier;
@property (copy) UNNotificationSound *sound;
@property (copy) NSDictionary *userInfo;
@property (copy) NSArray<UNNotificationAttachment *> *attachments;
@end
@interface UNNotificationTrigger : NSObject
@end
@interface UNTimeIntervalNotificationTrigger : UNNotificationTrigger
+ (instancetype)triggerWithTimeInterval:(NSTimeInterval)seconds repeats:(BOOL)repeats;
@end
@interface UNNotificationRequest : NSObject
@property (readonly, copy) NSString *identifier;
@property (readonly, copy) UNNotificationContent *content;
+ (instancetype)requestWithIdentifier:(NSString *)identifier content:(UNNotificationContent *)content trigger:(UNNotificationTrigger *)trigger;
@end
@interface UNNotification : NSObject
@property (readonly, copy) UNNotificationRequest *request;
@end
@interface UNNotificationResponse : NSObject
@property (readonly, copy) UNNotification *notification;
@property (readonly, copy) NSString *actionIdentifier;
@end
@interface UNNotificationSettings : NSObject
@property (readonly) UNAuthorizationStatus authorizationStatus;
@end
@interface UNNotificationAction : NSObject
+ (instancetype)actionWithIdentifier:(NSString *)identifier title:(NSString *)title options:(UNNotificationActionOptions)options;
@end
@interface UNNotificationCategory : NSObject
@property (readonly, copy) NSString *identifier;
+ (instancetype)categoryWithIdentifier:(NSString *)identifier
                               actions:(NSArray<UNNotificationAction *> *)actions
                     intentIdentifiers:(NSArray<NSString *> *)intents
                               options:(UNNotificationCategoryOptions)options;
@end
@protocol UNUserNotificationCenterDelegate;
@interface UNUserNotificationCenter : NSObject
@property (weak) id<UNUserNotificationCenterDelegate> delegate;
+ (UNUserNotificationCenter *)currentNotificationCenter;
- (void)requestAuthorizationWithOptions:(UNAuthorizationOptions)options completionHandler:(void (^)(BOOL granted, NSError *error))done;
- (void)setNotificationCategories:(NSSet<UNNotificationCategory *> *)categories;
- (void)getNotificationCategoriesWithCompletionHandler:(void (^)(NSSet<UNNotificationCategory *> *categories))done;
- (void)getNotificationSettingsWithCompletionHandler:(void (^)(UNNotificationSettings *settings))done;
- (void)addNotificationRequest:(UNNotificationRequest *)request withCompletionHandler:(void (^)(NSError *error))done;
- (void)getPendingNotificationRequestsWithCompletionHandler:(void (^)(NSArray<UNNotificationRequest *> *requests))done;
- (void)removePendingNotificationRequestsWithIdentifiers:(NSArray<NSString *> *)identifiers;
- (void)getDeliveredNotificationsWithCompletionHandler:(void (^)(NSArray<UNNotification *> *notifications))done;
- (void)removeDeliveredNotificationsWithIdentifiers:(NSArray<NSString *> *)identifiers;
#if TARGET_OS_IPHONE
- (void)setBadgeCount:(NSInteger)count withCompletionHandler:(void (^)(NSError *error))done;
#endif
@end
@protocol UNUserNotificationCenterDelegate <NSObject>
@optional
- (void)userNotificationCenter:(UNUserNotificationCenter *)center
       willPresentNotification:(UNNotification *)notification
         withCompletionHandler:(void (^)(UNNotificationPresentationOptions options))done;
- (void)userNotificationCenter:(UNUserNotificationCenter *)center didReceiveNotificationResponse:(UNNotificationResponse *)response withCompletionHandler:(void (^)(void))done;
@end

/* ---- MediaPlayer ---- */

typedef NSInteger MPRemoteCommandHandlerStatus;
enum { MPRemoteCommandHandlerStatusSuccess = 0, MPRemoteCommandHandlerStatusCommandFailed = 200 };
typedef NSUInteger MPNowPlayingPlaybackState;
enum { MPNowPlayingPlaybackStateUnknown, MPNowPlayingPlaybackStatePlaying, MPNowPlayingPlaybackStatePaused, MPNowPlayingPlaybackStateStopped };
@interface MPRemoteCommandEvent : NSObject
@end
@interface MPRemoteCommand : NSObject
@property (getter=isEnabled) BOOL enabled;
- (id)addTargetWithHandler:(MPRemoteCommandHandlerStatus (^)(MPRemoteCommandEvent *event))handler;
- (void)removeTarget:(id)target;
@end
@interface MPRemoteCommandCenter : NSObject
+ (MPRemoteCommandCenter *)sharedCommandCenter;
@property (readonly) MPRemoteCommand *playCommand, *pauseCommand, *stopCommand, *togglePlayPauseCommand;
@end
@interface MPNowPlayingInfoCenter : NSObject
+ (MPNowPlayingInfoCenter *)defaultCenter;
@property (copy) NSDictionary<NSString *, id> *nowPlayingInfo;
@property MPNowPlayingPlaybackState playbackState;
@end
extern NSString *const MPMediaItemPropertyTitle, *const MPMediaItemPropertyArtist, *const MPMediaItemPropertyAlbumTitle, *const MPNowPlayingInfoPropertyPlaybackRate;

extern NSString *const UIKeyboardFrameEndUserInfoKey, *const UIKeyboardAnimationDurationUserInfoKey, *const UIKeyboardAnimationCurveUserInfoKey;
@interface NSValue (UI)
@property (readonly) CGRect CGRectValue;
@end
#endif
