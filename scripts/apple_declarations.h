/* What the AppKit host uses of Apple's frameworks where GNUSTEP is not defined, and neither GNUstep's
 * headers nor desktop/host/appkit_gnustep.h declare. `scripts/check-gnustep.sh --types` reads the
 * host's sources with these, so that the lines which only a Mac compiles are at least type-checked.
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
@interface NSAccessibilityElement (BnAppleSpoken)
BN_SPOKEN
@end

#endif
