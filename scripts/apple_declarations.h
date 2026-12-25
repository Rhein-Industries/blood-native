/* What the AppKit host and the macOS side of the package `system` use of Apple's frameworks where GNUSTEP is not defined, and neither GNUstep's
 * headers nor desktop/host/appkit_gnustep.h declare. `scripts/check-gnustep.sh --types` reads their
 * sources with these, so that the lines which only a Mac compiles are at least type-checked.
 * It is no copy of Apple's headers: only what is used is here, with the types Apple documents. */
#ifndef BLOOD_NATIVE_APPLE_DECLARATIONS_H
#define BLOOD_NATIVE_APPLE_DECLARATIONS_H
#import <AppKit/AppKit.h>
#import "appkit_gnustep.h"
#undef BN_LAYERED_VIEW
#undef CF_RETURNS_RETAINED
#undef CF_RETURNS_NOT_RETAINED
#define CF_RETURNS_RETAINED __attribute__((cf_returns_retained))
#define CF_RETURNS_NOT_RETAINED __attribute__((cf_returns_not_retained))

/* ---- Core Foundation, Core Graphics, Dispatch ---- */

typedef const struct __CFDictionary *CFDictionaryRef;
CFDictionaryRef CGSessionCopyCurrentDictionary(void) CF_RETURNS_RETAINED;

typedef NSObject *dispatch_object_t;
typedef dispatch_object_t dispatch_queue_t, dispatch_source_t;
typedef const struct dispatch_source_type_s *dispatch_source_type_t;
extern const struct dispatch_source_type_s _dispatch_source_type_memorypressure;
#define DISPATCH_SOURCE_TYPE_MEMORYPRESSURE (&_dispatch_source_type_memorypressure)
enum { DISPATCH_MEMORYPRESSURE_WARN = 2, DISPATCH_MEMORYPRESSURE_CRITICAL = 4 };
dispatch_queue_t dispatch_get_main_queue(void);
dispatch_source_t dispatch_source_create(dispatch_source_type_t type, uintptr_t handle, uintptr_t mask, dispatch_queue_t queue);
void dispatch_source_set_event_handler(dispatch_source_t source, void (^handler)(void));
void dispatch_resume(dispatch_object_t object);

/* ---- Core Animation and Core Image ---- */

@interface CADisplayLink : NSObject
- (void)addToRunLoop:(NSRunLoop *)loop forMode:(NSRunLoopMode)mode;
- (void)invalidate;
@end
@interface CIFilter : NSObject
+ (CIFilter *)filterWithName:(NSString *)name withInputParameters:(NSDictionary<NSString *, id> *)params;
@end
extern NSString *const kCIInputRadiusKey;

/* ---- AppKit: views, windows, the app ---- */

@interface NSView (BnApple)
@property (strong) CALayer *layer;
@property BOOL wantsLayer, clipsToBounds, layerUsesCoreImageFilters;
@property CGFloat alphaValue;
- (void)updateTrackingAreas;
- (void)addTrackingArea:(NSTrackingArea *)area;
- (CADisplayLink *)displayLinkWithTarget:(id)target selector:(SEL)selector;
- (NSBitmapImageRep *)bitmapImageRepForCachingDisplayInRect:(NSRect)rect;
- (void)cacheDisplayInRect:(NSRect)rect toBitmapImageRep:(NSBitmapImageRep *)rep;
@end
typedef NSInteger NSWindowTabbingMode;
enum { NSWindowTabbingModeDisallowed = 2 };
@interface NSWindow (BnApple)
@property NSWindowTabbingMode tabbingMode;
- (void)toggleFullScreen:(id)sender;
@end
@interface NSApplication (BnApple)
@property (strong) NSAppearance *appearance;
@end
extern NSNotificationName const NSFontSetChangedNotification;

/* ---- AppKit: input ---- */

@interface NSTextInputContext (BnApple)
- (BOOL)handleEvent:(NSEvent *)event;
- (void)discardMarkedText;
- (void)invalidateCharacterCoordinates;
@end
@interface NSResponder (BnApple)
@property (readonly, strong) NSTextInputContext *inputContext;
@end
@interface NSEvent (BnApple)
- (NSString *)charactersByApplyingModifiers:(NSEventModifierFlags)modifiers;
@end
typedef NSUInteger NSCursorFrameResizePosition, NSCursorFrameResizeDirections;
enum { NSCursorFrameResizePositionTop = 1, NSCursorFrameResizePositionRight = 8, NSCursorFrameResizePositionTopLeft = 3, NSCursorFrameResizePositionTopRight = 9 };
enum { NSCursorFrameResizeDirectionsAll = 3 };
@interface NSCursor (BnApple)
@property (class, readonly, strong) NSCursor *zoomInCursor, *zoomOutCursor;
+ (NSCursor *)frameResizeCursorFromPosition:(NSCursorFrameResizePosition)position inDirections:(NSCursorFrameResizeDirections)directions;
@end
extern NSPasteboardType const NSPasteboardTypeFileURL;
typedef NSString *NSPasteboardReadingOptionKey;
extern NSPasteboardReadingOptionKey const NSPasteboardURLReadingFileURLsOnlyKey;
@interface NSPasteboard (BnApple)
@property (readonly, copy) NSArray<NSPasteboardItem *> *pasteboardItems;
- (NSInteger)clearContents;
- (BOOL)writeObjects:(NSArray *)objects;
- (NSArray *)readObjectsForClasses:(NSArray<Class> *)classes options:(NSDictionary<NSPasteboardReadingOptionKey, id> *)options;
@end

/* ---- AppKit: text and pictures ---- */

@interface NSFontDescriptor (BnApple)
- (NSFontDescriptor *)fontDescriptorWithDesign:(NSFontDescriptorSystemDesign)design;
@end
@interface NSTextView (BnApple)
+ (instancetype)textViewUsingTextLayoutManager:(BOOL)yes;
- (NSRect)firstRectForCharacterRange:(NSRange)range actualRange:(NSRangePointer)actual;
- (void)setMarkedText:(id)string selectedRange:(NSRange)selected replacementRange:(NSRange)replaced;
@end
@interface NSLayoutManager (BnApple)
- (NSUInteger)getGlyphsInRange:(NSRange)range glyphs:(CGGlyph *)glyphs properties:(NSInteger *)properties characterIndexes:(NSUInteger *)indexes bidiLevels:(unsigned char *)levels;
@end
@interface NSTextField (BnApple)
@property (getter=isAutomaticTextCompletionEnabled) BOOL automaticTextCompletionEnabled;
@end
@interface NSBitmapImageRep (BnApple)
@property (readonly) CGImageRef CGImage;
@end
@interface NSGraphicsContext (BnApple)
+ (NSGraphicsContext *)graphicsContextWithCGContext:(CGContextRef)context flipped:(BOOL)flipped;
@end

@interface NSSpellChecker (BnApple)
@property (class, readonly, getter=isAutomaticQuoteSubstitutionEnabled) BOOL automaticQuoteSubstitutionEnabled;
@property (class, readonly, getter=isAutomaticDashSubstitutionEnabled) BOOL automaticDashSubstitutionEnabled;
@property (class, readonly, getter=isAutomaticTextReplacementEnabled) BOOL automaticTextReplacementEnabled;
@property (class, readonly, getter=isAutomaticSpellingCorrectionEnabled) BOOL automaticSpellingCorrectionEnabled;
@end
@interface NSTextView (BnAppleTyping)
@property (getter=isAutomaticSpellingCorrectionEnabled) BOOL automaticSpellingCorrectionEnabled;
@property (copy) NSString *contentType;
@end
@interface NSTextField (BnAppleTyping)
@property (copy) NSString *contentType;
@end
extern NSString *const NSTextContentTypeAddressCity,
    *const NSTextContentTypeAddressState,
    *const NSTextContentTypeBirthdate,
    *const NSTextContentTypeCountryName,
    *const NSTextContentTypeCreditCardExpiration,
    *const NSTextContentTypeCreditCardName,
    *const NSTextContentTypeCreditCardNumber,
    *const NSTextContentTypeCreditCardSecurityCode,
    *const NSTextContentTypeEmailAddress,
    *const NSTextContentTypeFamilyName,
    *const NSTextContentTypeFullStreetAddress,
    *const NSTextContentTypeGivenName,
    *const NSTextContentTypeJobTitle,
    *const NSTextContentTypeName,
    *const NSTextContentTypeNewPassword,
    *const NSTextContentTypeNickname,
    *const NSTextContentTypeOneTimeCode,
    *const NSTextContentTypeOrganizationName,
    *const NSTextContentTypePassword,
    *const NSTextContentTypePostalCode,
    *const NSTextContentTypeTelephoneNumber,
    *const NSTextContentTypeURL,
    *const NSTextContentTypeUsername;

/* ---- gestures, and what is dragged ---- */

typedef struct __CGEvent *CGEventRef;
enum { kCGMouseEventButtonNumber = 3 };
CGEventRef CGEventCreateCopy(CGEventRef event);
void CGEventSetIntegerValueField(CGEventRef event, uint32_t field, int64_t value);
@interface NSEvent (BnAppleGestures)
@property (readonly) CGFloat magnification;
@property (readonly) CGEventRef CGEvent;
+ (NSEvent *)eventWithCGEvent:(CGEventRef)event;
@end
@interface NSResponder (BnAppleGestures)
- (void)smartMagnifyWithEvent:(NSEvent *)event;
@end
@interface NSScrollView (BnApple)
@property NSEdgeInsets scrollerInsets;
@end
@interface NSTextInputContext (BnAppleSource)
- (instancetype)initWithClient:(id<NSTextInputClient>)client;
@property (copy) NSString *selectedKeyboardInputSource;
@end
@interface NSFilePromiseReceiver : NSObject
@property (class, readonly, copy) NSArray<NSString *> *readableDraggedTypes;
@property (readonly, copy) NSArray<NSString *> *fileTypes;
- (void)receivePromisedFilesAtDestination:(NSURL *)folder options:(NSDictionary *)options operationQueue:(NSOperationQueue *)queue reader:(void (^)(NSURL *file, NSError *error))reader;
@end
@interface NSDraggingItem : NSObject
- (instancetype)initWithPasteboardWriter:(id)writer;
- (void)setDraggingFrame:(NSRect)frame contents:(id)contents;
@end
@interface NSView (BnAppleDragging)
- (NSDraggingSession *)beginDraggingSessionWithItems:(NSArray<NSDraggingItem *> *)items event:(NSEvent *)event source:(id<NSDraggingSource>)source;
- (void)showDefinitionForAttributedString:(NSAttributedString *)text atPoint:(NSPoint)point;
@end
extern NSPasteboardType const NSPasteboardTypeURL;
@interface NSApplication (BnAppleServices)
- (void)registerServicesMenuSendTypes:(NSArray<NSPasteboardType> *)send returnTypes:(NSArray<NSPasteboardType> *)back;
@end

/* ---- AppKit: what assistive tools are told ---- */

#define BN_SPOKEN \
    @property (copy) NSString *accessibilityLabel, *accessibilityHelp, *accessibilityValueDescription, *accessibilityIdentifier; \
    @property (copy) NSAccessibilityRole accessibilityRole; \
    @property (copy) NSAccessibilitySubrole accessibilitySubrole; \
    @property (strong) id accessibilityValue, accessibilityMinValue, accessibilityMaxValue; \
    @property (weak) id accessibilityParent; \
    @property (copy) NSURL *accessibilityURL; \
    @property (copy) NSArray *accessibilitySelectedChildren, *accessibilityLinkedUIElements; \
    @property (getter=isAccessibilityElement) BOOL accessibilityElement; \
    @property (getter=isAccessibilityEnabled) BOOL accessibilityEnabled; \
    @property (getter=isAccessibilityExpanded) BOOL accessibilityExpanded; \
    @property (getter=isAccessibilityFocused) BOOL accessibilityFocused; \
    @property (getter=isAccessibilityHidden) BOOL accessibilityHidden; \
    @property (getter=isAccessibilityRequired) BOOL accessibilityRequired; \
    @property NSRect accessibilityFrame; \
    @property NSAccessibilityOrientation accessibilityOrientation; \
    - (BOOL)accessibilityPerformPress; \
    - (BOOL)accessibilityPerformShowMenu; \
    - (BOOL)accessibilityPerformIncrement; \
    - (BOOL)accessibilityPerformDecrement; \
    - (id)accessibilityHitTest:(NSPoint)point;
@interface NSView (BnAppleSpoken)
BN_SPOKEN
@end
@interface NSCell (BnAppleSpoken)
BN_SPOKEN
- (BOOL)isAccessibilitySelectorAllowed:(SEL)selector;
@end
@interface NSAccessibilityElement (BnAppleSpoken)
BN_SPOKEN
@end

/* ---- the app and what surrounds it ---- */

typedef NSUInteger NSApplicationOcclusionState, NSWindowOcclusionState;
enum { NSApplicationOcclusionStateVisible = 1 << 1 };
enum { NSWindowOcclusionStateVisible = 1 << 1 };
@class NSDockTile, NSStatusBarButton;
@interface NSApplication (BnAppleLife)
@property (readonly) NSApplicationOcclusionState occlusionState;
@property (readonly, strong) NSDockTile *dockTile;
@end
@interface NSWindow (BnAppleLife)
@property (readonly) NSWindowOcclusionState occlusionState;
@property (readonly) BOOL inLiveResize;
@end
extern NSNotificationName const NSApplicationDidChangeOcclusionStateNotification, NSWindowDidChangeOcclusionStateNotification, NSWindowDidChangeBackingPropertiesNotification,
    NSWindowDidEnterFullScreenNotification, NSWindowDidExitFullScreenNotification,
    NSSystemClockDidChangeNotification;
@interface NSWorkspace (BnAppleLife)
@property (readonly, getter=isVoiceOverEnabled) BOOL voiceOverEnabled;
- (NSURL *)URLForApplicationToOpenURL:(NSURL *)url;
- (void)activateFileViewerSelectingURLs:(NSArray<NSURL *> *)urls;
@end
@interface NSColor (BnAppleLife)
@property (class, readonly, strong) NSColor *controlAccentColor, *labelColor, *systemRedColor, *systemYellowColor;
+ (NSColor *)colorWithSRGBRed:(CGFloat)red green:(CGFloat)green blue:(CGFloat)blue alpha:(CGFloat)alpha;
+ (NSColor *)colorWithWhite:(CGFloat)white alpha:(CGFloat)alpha;
@end
typedef struct { NSInteger majorVersion, minorVersion, patchVersion; } NSOperatingSystemVersion;
typedef uint64_t NSActivityOptions;
#define NSActivityIdleSystemSleepDisabled (1ULL << 20)
#define NSActivityIdleDisplaySleepDisabled (1ULL << 40)
@interface NSProcessInfo (BnApple)
@property (readonly) NSOperatingSystemVersion operatingSystemVersion;
- (id<NSObject>)beginActivityWithOptions:(NSActivityOptions)options reason:(NSString *)reason;
- (void)endActivity:(id<NSObject>)activity;
@end
@interface NSAppleEventDescriptor (BnApple)
- (NSAppleEventDescriptor *)attributeDescriptorForKeyword:(uint32_t)keyword;
@end
@interface NSAppleEventManager (BnApple)
+ (NSAppleEventManager *)sharedAppleEventManager;
@property (readonly) NSAppleEventDescriptor *currentAppleEvent;
@end
typedef NSInteger NSHapticFeedbackPattern;
enum { NSHapticFeedbackPatternGeneric, NSHapticFeedbackPatternAlignment, NSHapticFeedbackPatternLevelChange };
typedef NSUInteger NSHapticFeedbackPerformanceTime;
enum { NSHapticFeedbackPerformanceTimeDefault, NSHapticFeedbackPerformanceTimeNow };
@protocol NSHapticFeedbackPerformer <NSObject>
- (void)performFeedbackPattern:(NSHapticFeedbackPattern)pattern performanceTime:(NSHapticFeedbackPerformanceTime)time;
@end
@interface NSHapticFeedbackManager : NSObject
@property (class, readonly, strong) id<NSHapticFeedbackPerformer> defaultPerformer;
@end
/* What GNUstep has under this name and a few others is not like Apple's. */
#define NSUserActivity BnAppleUserActivity
@interface NSUserActivity : NSObject
- (instancetype)initWithActivityType:(NSString *)type;
@property (readonly, copy) NSString *activityType;
@property (copy) NSDictionary *userInfo;
@property (copy) NSURL *webpageURL;
@property (getter=isEligibleForHandoff) BOOL eligibleForHandoff;
- (void)becomeCurrent;
- (void)invalidate;
@end
extern NSString *const NSUserActivityTypeBrowsingWeb;
dispatch_queue_t dispatch_get_global_queue(intptr_t identifier, uintptr_t flags);
void dispatch_async(dispatch_queue_t queue, void (^block)(void));
enum { QOS_CLASS_USER_INITIATED = 0x19 };
extern const struct dispatch_source_type_s _dispatch_source_type_signal;
#define DISPATCH_SOURCE_TYPE_SIGNAL (&_dispatch_source_type_signal)
#ifndef API_AVAILABLE
#define API_AVAILABLE(...) __attribute__((availability(macos, introduced = 13.0)))
#endif

/* ---- assistive tools ask for more ---- */

#define NSAccessibilityCustomAction BnAppleCustomAction
@interface NSAccessibilityCustomAction : NSObject
- (instancetype)initWithName:(NSString *)name handler:(BOOL (^)(void))handler;
@end
@interface NSView (BnAppleActions)
@property (copy) NSArray<NSAccessibilityCustomAction *> *accessibilityCustomActions;
@property (copy) NSArray *accessibilityRows, *accessibilitySelectedRows, *accessibilityColumns;
@property (readonly) NSArray *accessibilityVisibleCells;
@property (copy) NSArray *accessibilityColumnHeaderUIElements;
@property NSInteger accessibilityRowCount, accessibilityColumnCount, accessibilityIndex, accessibilityNumberOfCharacters, accessibilityInsertionPointLineNumber;
@property (strong) id accessibilityHeader;
@property NSRange accessibilityRowIndexRange, accessibilityColumnIndexRange, accessibilitySelectedTextRange;
@property (copy) NSString *accessibilitySelectedText;
- (id)accessibilityCellForColumn:(NSInteger)column row:(NSInteger)row;
- (NSRange)accessibilityRangeForLine:(NSInteger)line;
- (NSRect)accessibilityFrameForRange:(NSRange)range;
@end

/* ---- menus and the menu bar ---- */

enum { NSEventMaskLeftMouseUp = 1 << 2, NSEventMaskRightMouseUp = 1 << 4 };
enum { NSRectEdgeMaxY = NSMaxYEdge };
/* All of it can be left out, which GNUstep does not say. */
@protocol BnAppleMenuDelegate <NSObject>
@optional
- (void)menuNeedsUpdate:(NSMenu *)menu;
@end
#define NSMenuDelegate BnAppleMenuDelegate
@interface NSMenu (BnAppleDelegate)
@property (weak) id<BnAppleMenuDelegate> delegate;
@end
@interface NSObject (BnAppleOpens)
- (void)application:(NSApplication *)app openURLs:(NSArray<NSURL *> *)urls;
@end

@interface NSMenu (BnApple)
- (void)cancelTracking;
@end
@interface NSMenuItem (BnApple)
@property (copy) NSString *subtitle;
+ (instancetype)sectionHeaderWithTitle:(NSString *)title;
@end
@interface NSImage (BnApple)
@property (getter=isTemplate) BOOL template;
@property (class, readonly, copy) NSArray<NSString *> *imageTypes;
+ (instancetype)imageWithSystemSymbolName:(NSString *)name accessibilityDescription:(NSString *)description;
@end
@interface NSStatusItem (BnApple)
@property (readonly, strong) NSStatusBarButton *button;
@property (strong) NSMenu *menu;
@end
@interface NSFont (BnAppleMenus)
+ (NSFont *)menuBarFontOfSize:(CGFloat)size;
@end

/* ---- the screen ---- */

typedef uint32_t CGDirectDisplayID;
uint32_t CGDisplayVendorNumber(CGDirectDisplayID display);
uint32_t CGDisplayModelNumber(CGDirectDisplayID display);
uint32_t CGDisplaySerialNumber(CGDirectDisplayID display);
uint32_t CGDisplayUnitNumber(CGDirectDisplayID display);
@interface NSScreen (BnApple)
@property (readonly, copy) NSString *localizedName;
@property (readonly) NSInteger maximumFramesPerSecond;
@property (readonly) NSEdgeInsets safeAreaInsets;
@property (readonly) NSRect auxiliaryTopLeftArea, auxiliaryTopRightArea;
@end

/* ---- files and message boxes ---- */

@interface UTType : NSObject
+ (instancetype)typeWithFilenameExtension:(NSString *)extension;
+ (instancetype)typeWithMIMEType:(NSString *)type;
@property (readonly) NSString *identifier, *preferredMIMEType;
@property (readonly, getter=isDynamic) BOOL dynamic;
@end
extern UTType *const UTTypeImage;
@interface NSSavePanel (BnApple)
@property (copy) NSArray<UTType *> *allowedContentTypes;
@property (copy) NSString *message;
@end
@interface NSFileManager (BnApple)
- (BOOL)trashItemAtURL:(NSURL *)url resultingItemURL:(NSURL **)to error:(NSError **)error;
@end
@interface NSAlert (BnApple)
@property (strong) NSView *accessoryView;
@end
@interface NSButton (BnApple)
@property BOOL hasDestructiveAction;
@end
@interface NSWindow (BnAppleSheets)
- (void)endSheet:(NSWindow *)sheet returnCode:(NSModalResponse)code;
@end
enum { NSEventMaskKeyDown = NSKeyDownMask };
@interface NSEvent (BnAppleMonitor)
+ (id)addLocalMonitorForEventsMatchingMask:(NSUInteger)mask handler:(NSEvent *(^)(NSEvent *event))handler;
+ (void)removeMonitor:(id)monitor;
@end

/* ---- the clipboard ---- */

extern NSPasteboardType const NSPasteboardTypeHTML;

@interface NSURL (BnApple)
@property (readonly, copy) NSURL *filePathURL;
@end

/* ---- ImageIO ---- */

typedef const struct __CFURL *CFURLRef;
typedef const struct __CFString *CFStringRef;
typedef const struct __CFData *CFDataRef;
typedef const struct __CFArray *CFArrayRef;
typedef struct CGImageSource *CGImageSourceRef;
typedef struct CGImageDestination *CGImageDestinationRef;
static inline id CFBridgingRelease(const void *x) { return (__bridge_transfer id)x; }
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

/* ---- Network ---- */

typedef NSObject *nw_path_monitor_t, *nw_path_t;
typedef enum { nw_path_status_invalid, nw_path_status_satisfied, nw_path_status_unsatisfied, nw_path_status_satisfiable } nw_path_status_t;
typedef enum { nw_interface_type_other, nw_interface_type_wifi, nw_interface_type_cellular, nw_interface_type_wired, nw_interface_type_loopback } nw_interface_type_t;
nw_path_monitor_t nw_path_monitor_create(void) __attribute__((ns_returns_retained));
void nw_path_monitor_set_queue(nw_path_monitor_t monitor, dispatch_queue_t queue);
void nw_path_monitor_set_update_handler(nw_path_monitor_t monitor, void (^handler)(nw_path_t path));
void nw_path_monitor_start(nw_path_monitor_t monitor);
nw_path_status_t nw_path_get_status(nw_path_t path);
bool nw_path_uses_interface_type(nw_path_t path, nw_interface_type_t type);
bool nw_path_is_expensive(nw_path_t path);
bool nw_path_is_constrained(nw_path_t path);

/* ---- ServiceManagement ---- */

typedef NSInteger SMAppServiceStatus;
enum { SMAppServiceStatusNotRegistered, SMAppServiceStatusEnabled, SMAppServiceStatusRequiresApproval, SMAppServiceStatusNotFound };
@interface SMAppService : NSObject
@property (class, readonly, strong) SMAppService *mainAppService;
@property (readonly) SMAppServiceStatus status;
- (BOOL)registerAndReturnError:(NSError **)error;
- (BOOL)unregisterAndReturnError:(NSError **)error;
@end

/* ---- UserNotifications ---- */

typedef NSUInteger UNNotificationPresentationOptions, UNAuthorizationOptions, UNNotificationActionOptions, UNNotificationCategoryOptions;
enum { UNNotificationPresentationOptionBadge = 1, UNNotificationPresentationOptionSound = 2, UNNotificationPresentationOptionAlert = 4, UNNotificationPresentationOptionList = 8, UNNotificationPresentationOptionBanner = 16 };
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
+ (instancetype)categoryWithIdentifier:(NSString *)identifier actions:(NSArray<UNNotificationAction *> *)actions intentIdentifiers:(NSArray<NSString *> *)intents options:(UNNotificationCategoryOptions)options;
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
- (void)userNotificationCenter:(UNUserNotificationCenter *)center willPresentNotification:(UNNotification *)notification withCompletionHandler:(void (^)(UNNotificationPresentationOptions options))done;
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

/* ---- sharing ---- */

#define NSSharingService BnAppleSharingService
#define NSSharingServiceDelegate BnAppleSharingServiceDelegate
#define NSSharingServicePicker BnAppleSharingServicePicker
#define NSSharingServicePickerDelegate BnAppleSharingServicePickerDelegate
@class NSSharingService;
@protocol NSSharingServiceDelegate <NSObject>
@optional
- (void)sharingService:(NSSharingService *)service didShareItems:(NSArray *)items;
- (void)sharingService:(NSSharingService *)service didFailToShareItems:(NSArray *)items error:(NSError *)error;
@end
@interface NSSharingService : NSObject
@property (readonly, copy) NSString *title;
@property (copy) NSString *subject;
@end
@class NSSharingServicePicker;
@protocol NSSharingServicePickerDelegate <NSObject>
@optional
- (id<NSSharingServiceDelegate>)sharingServicePicker:(NSSharingServicePicker *)picker delegateForSharingService:(NSSharingService *)service;
- (void)sharingServicePicker:(NSSharingServicePicker *)picker didChooseSharingService:(NSSharingService *)service;
@end
@interface NSSharingServicePicker : NSObject
- (instancetype)initWithItems:(NSArray *)items;
@property (weak) id<NSSharingServicePickerDelegate> delegate;
- (void)showRelativeToRect:(NSRect)rect ofView:(NSView *)view preferredEdge:(NSRectEdge)edge;
@end

/* ---- Carbon ---- */

typedef int32_t OSStatus;
typedef uint32_t UInt32;
typedef uint16_t UniChar;
typedef unsigned long UniCharCount;
typedef struct OpaqueEventRef *EventRef;
typedef struct OpaqueEventTargetRef *EventTargetRef;
typedef struct OpaqueEventHandlerRef *EventHandlerRef;
typedef struct OpaqueEventHandlerCallRef *EventHandlerCallRef;
typedef struct OpaqueEventHotKeyRef *EventHotKeyRef;
typedef struct __TISInputSource *TISInputSourceRef;
typedef struct UCKeyboardLayout UCKeyboardLayout;
typedef struct { UInt32 eventClass, eventKind; } EventTypeSpec;
typedef struct { UInt32 signature, id; } EventHotKeyID;
typedef OSStatus (*EventHandlerUPP)(EventHandlerCallRef call, EventRef event, void *data);
enum { eventNotHandledErr = -9874 };
enum { kEventClassKeyboard = 'keyb', kEventHotKeyPressed = 5, kEventParamDirectObject = '----', typeEventHotKeyID = 'hkid', kEventHotKeyExclusive = 1 };
enum { cmdKey = 1 << 8, shiftKey = 1 << 9, optionKey = 1 << 11, controlKey = 1 << 12 };
enum { kUCKeyActionDisplay = 3, kUCKeyTranslateNoDeadKeysMask = 1 };
EventTargetRef GetApplicationEventTarget(void);
OSStatus InstallEventHandler(EventTargetRef target, EventHandlerUPP handler, unsigned long count, const EventTypeSpec *types, void *data, EventHandlerRef *out);
OSStatus RegisterEventHotKey(UInt32 code, UInt32 modifiers, EventHotKeyID id, EventTargetRef target, UInt32 options, EventHotKeyRef *out);
OSStatus UnregisterEventHotKey(EventHotKeyRef key);
OSStatus GetEventParameter(EventRef event, UInt32 name, UInt32 type, UInt32 *actual_type, unsigned long size, unsigned long *actual_size, void *data);
TISInputSourceRef TISCopyCurrentASCIICapableKeyboardLayoutInputSource(void);
void *TISGetInputSourceProperty(TISInputSourceRef source, CFStringRef key);
extern const CFStringRef kTISPropertyUnicodeKeyLayoutData;
uint8_t LMGetKbdType(void);
OSStatus UCKeyTranslate(const UCKeyboardLayout *layout, uint16_t code, uint16_t action, UInt32 modifiers, UInt32 keyboard, UInt32 options, UInt32 *dead, UniCharCount most, UniCharCount *count, UniChar *out);
const uint8_t *CFDataGetBytePtr(CFDataRef data);

#endif
