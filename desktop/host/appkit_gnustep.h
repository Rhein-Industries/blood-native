/* For checks on Linux only: what the AppKit host uses of Core Graphics, Core Animation, Core Text
 * and newer AppKit, and GNUstep does not have. appkit_gnustep.m does it with Cairo. A Mac never
 * compiles this. */
#ifndef BLOOD_NATIVE_APPKIT_GNUSTEP_H
#define BLOOD_NATIVE_APPKIT_GNUSTEP_H

#import <AppKit/AppKit.h>

/* GNUstep reads its settings for the mouse with the first click, and while it waits for them the
 * release of the button gets ahead of the press. This reads them now.
 * And the modes that AppKit's own loops run in are not among the common ones, as they are on a Mac. */
void bn_gnustep_begin(void);

/* What the user has chosen in the system's settings. Checks change it while the host runs, and views
 * and notifications say so as on a Mac. */
typedef struct { BOOL dark, contrast, still, rtl; } BnSettings;
void bn_gnustep_settings(BnSettings s);
extern BOOL bn_gnustep_logs_out; /* the next request to quit comes from a logout */

/* ---- Core Graphics ---- */

typedef struct CGPath *CGPathRef, *CGMutablePathRef;
typedef struct CGGradient *CGGradientRef;
typedef struct CGColorSpace *CGColorSpaceRef;
typedef const void *BnCF;
typedef const struct BnString *CFAttributedStringRef;
#define CFRelease(x) bn_cf_release((BnCF)(x))
#define CFRetain(x) bn_cf_retain((BnCF)(x))
void bn_cf_release(BnCF x);
BnCF bn_cf_retain(BnCF x);

typedef enum { kCGLineCapButt, kCGLineCapRound, kCGLineCapSquare } CGLineCap;
typedef enum { kCGLineJoinMiter, kCGLineJoinRound, kCGLineJoinBevel } CGLineJoin;
typedef enum { kCGTextFill, kCGTextStroke, kCGTextFillStroke, kCGTextInvisible, kCGTextFillClip, kCGTextStrokeClip, kCGTextFillStrokeClip, kCGTextClip } CGTextDrawingMode;
typedef enum { kCGInterpolationDefault, kCGInterpolationNone, kCGInterpolationLow, kCGInterpolationHigh, kCGInterpolationMedium } CGInterpolationQuality;
enum { kCGGradientDrawsBeforeStartLocation = 1, kCGGradientDrawsAfterEndLocation = 2 };
typedef uint32_t CGGradientDrawingOptions;
typedef enum {
    kCGBlendModeNormal, kCGBlendModeMultiply, kCGBlendModeScreen, kCGBlendModeOverlay, kCGBlendModeDarken, kCGBlendModeLighten,
    kCGBlendModeColorDodge, kCGBlendModeColorBurn, kCGBlendModeSoftLight, kCGBlendModeHardLight, kCGBlendModeDifference,
    kCGBlendModeExclusion, kCGBlendModeHue, kCGBlendModeSaturation, kCGBlendModeColor, kCGBlendModeLuminosity, kCGBlendModeClear,
    kCGBlendModeCopy, kCGBlendModeSourceIn, kCGBlendModeSourceOut, kCGBlendModeSourceAtop, kCGBlendModeDestinationOver,
    kCGBlendModeDestinationIn, kCGBlendModeDestinationOut, kCGBlendModeDestinationAtop, kCGBlendModeXOR, kCGBlendModePlusDarker,
    kCGBlendModePlusLighter
} CGBlendMode;

#define CF_RETURNS_RETAINED
#define CF_RETURNS_NOT_RETAINED
#define kCGColorSpaceSRGB @"sRGB"
#define CGRectMake(x, y, w, h) ((CGRect){{(x), (y)}, {(w), (h)}})
#define CGPointMake(x, y) ((CGPoint){(x), (y)})
#define CGSizeMake(w, h) ((CGSize){(w), (h)})
static inline CGRect CGRectInset(CGRect r, CGFloat dx, CGFloat dy) { return NSInsetRect(r, dx, dy); }

extern const CGAffineTransform CGAffineTransformIdentity;
CGAffineTransform CGAffineTransformMake(CGFloat a, CGFloat b, CGFloat c, CGFloat d, CGFloat tx, CGFloat ty);
CGAffineTransform CGAffineTransformMakeTranslation(CGFloat tx, CGFloat ty);
CGAffineTransform CGAffineTransformTranslate(CGAffineTransform t, CGFloat tx, CGFloat ty);
CGAffineTransform CGAffineTransformScale(CGAffineTransform t, CGFloat sx, CGFloat sy);
CGAffineTransform CGAffineTransformRotate(CGAffineTransform t, CGFloat angle);
CGAffineTransform CGAffineTransformConcat(CGAffineTransform a, CGAffineTransform b);
CGAffineTransform CGAffineTransformInvert(CGAffineTransform t);
CGPoint CGPointApplyAffineTransform(CGPoint p, CGAffineTransform t);
CGRect CGRectApplyAffineTransform(CGRect r, CGAffineTransform t);

CGMutablePathRef CGPathCreateMutable(void);
CGPathRef CGPathCreateCopyByTransformingPath(CGPathRef p, const CGAffineTransform *m);
void CGPathRelease(CGPathRef p);
bool CGPathIsEmpty(CGPathRef p);
void CGPathMoveToPoint(CGMutablePathRef p, const CGAffineTransform *m, CGFloat x, CGFloat y);
void CGPathAddLineToPoint(CGMutablePathRef p, const CGAffineTransform *m, CGFloat x, CGFloat y);
void CGPathAddQuadCurveToPoint(CGMutablePathRef p, const CGAffineTransform *m, CGFloat cx, CGFloat cy, CGFloat x, CGFloat y);
void CGPathAddCurveToPoint(CGMutablePathRef p, const CGAffineTransform *m, CGFloat ax, CGFloat ay, CGFloat bx, CGFloat by, CGFloat x, CGFloat y);
void CGPathAddArc(CGMutablePathRef p, const CGAffineTransform *m, CGFloat x, CGFloat y, CGFloat r, CGFloat from, CGFloat to, bool clockwise);
void CGPathAddArcToPoint(CGMutablePathRef p, const CGAffineTransform *m, CGFloat x1, CGFloat y1, CGFloat x2, CGFloat y2, CGFloat r);
void CGPathAddRect(CGMutablePathRef p, const CGAffineTransform *m, CGRect r);
void CGPathAddPath(CGMutablePathRef p, const CGAffineTransform *m, CGPathRef other);
void CGPathCloseSubpath(CGMutablePathRef p);
typedef enum { kCGPathElementMoveToPoint, kCGPathElementAddLineToPoint, kCGPathElementAddQuadCurveToPoint, kCGPathElementAddCurveToPoint, kCGPathElementCloseSubpath } CGPathElementType;
typedef struct { CGPathElementType type; CGPoint *points; } CGPathElement;
void CGPathApply(CGPathRef p, void *info, void (*use)(void *info, const CGPathElement *e));

CGColorRef CGColorCreateSRGB(CGFloat r, CGFloat g, CGFloat b, CGFloat a);
void CGColorRelease(CGColorRef c);
CGColorSpaceRef CGColorSpaceCreateWithName(NSString *name);
void CGColorSpaceRelease(CGColorSpaceRef s);
CGGradientRef CGGradientCreateWithColorComponents(CGColorSpaceRef s, const CGFloat *parts, const CGFloat *at, size_t n);
void CGGradientRelease(CGGradientRef g);
size_t CGImageGetWidth(CGImageRef i);
size_t CGImageGetHeight(CGImageRef i);
CGImageRef CGImageCreateWithImageInRect(CGImageRef i, CGRect r);
CGImageRef CGImageRetain(CGImageRef i);
void CGImageRelease(CGImageRef i);

void CGContextSaveGState(CGContextRef c);
void CGContextRestoreGState(CGContextRef c);
void CGContextTranslateCTM(CGContextRef c, CGFloat x, CGFloat y);
void CGContextScaleCTM(CGContextRef c, CGFloat x, CGFloat y);
void CGContextConcatCTM(CGContextRef c, CGAffineTransform t);
void CGContextSetAlpha(CGContextRef c, CGFloat a);
void CGContextSetBlendMode(CGContextRef c, CGBlendMode m);
void CGContextSetShadowWithColor(CGContextRef c, CGSize offset, CGFloat blur, CGColorRef color);
void CGContextBeginTransparencyLayer(CGContextRef c, NSDictionary *info);
void CGContextEndTransparencyLayer(CGContextRef c);
void CGContextAddPath(CGContextRef c, CGPathRef p);
void CGContextAddRect(CGContextRef c, CGRect r);
void CGContextFillPath(CGContextRef c);
void CGContextEOFillPath(CGContextRef c);
void CGContextStrokePath(CGContextRef c);
void CGContextReplacePathWithStrokedPath(CGContextRef c);
void CGContextClip(CGContextRef c);
void CGContextEOClip(CGContextRef c);
void CGContextClipToRect(CGContextRef c, CGRect r);
CGRect CGContextGetClipBoundingBox(CGContextRef c);
/* Only for what is asked for here: 8 bits a part, blue first, dimmed by the alpha. */
enum { kCGImageAlphaPremultipliedFirst = 2, kCGBitmapByteOrder32Little = 2 << 12 };
CGContextRef CGBitmapContextCreate(void *data, size_t w, size_t h, size_t bits, size_t row, CGColorSpaceRef s, uint32_t info);
void CGContextRelease(CGContextRef c);
void CGContextFillRect(CGContextRef c, CGRect r);
void CGContextClearRect(CGContextRef c, CGRect r);
void CGContextSetFillColorWithColor(CGContextRef c, CGColorRef color);
void CGContextSetStrokeColorWithColor(CGContextRef c, CGColorRef color);
void CGContextSetShouldAntialias(CGContextRef c, bool on);
void CGContextSetLineWidth(CGContextRef c, CGFloat w);
void CGContextSetLineCap(CGContextRef c, CGLineCap cap);
void CGContextSetLineJoin(CGContextRef c, CGLineJoin join);
void CGContextSetMiterLimit(CGContextRef c, CGFloat m);
void CGContextSetLineDash(CGContextRef c, CGFloat phase, const CGFloat *lengths, size_t n);
void CGContextDrawLinearGradient(CGContextRef c, CGGradientRef g, CGPoint a, CGPoint b, CGGradientDrawingOptions o);
void CGContextDrawRadialGradient(CGContextRef c, CGGradientRef g, CGPoint a, CGFloat ra, CGPoint b, CGFloat rb, CGGradientDrawingOptions o);
void CGContextDrawImage(CGContextRef c, CGRect r, CGImageRef i);
void CGContextSetInterpolationQuality(CGContextRef c, CGInterpolationQuality q);
void CGContextSetTextMatrix(CGContextRef c, CGAffineTransform t);
void CGContextSetTextPosition(CGContextRef c, CGFloat x, CGFloat y);
void CGContextSetTextDrawingMode(CGContextRef c, CGTextDrawingMode m);

/* ---- Core Text ---- */

typedef struct CTLine *CTLineRef;
extern NSString *const kCTForegroundColorFromContextAttributeName;
#define kCTFontAttributeName NSFontAttributeName
#define kCTKernAttributeName NSKernAttributeName
CTLineRef CTLineCreateWithAttributedString(CFAttributedStringRef s);
double CTLineGetTypographicBounds(CTLineRef l, CGFloat *ascent, CGFloat *descent, CGFloat *leading);
void CTLineDraw(CTLineRef l, CGContextRef c);

/* ---- Core Animation ---- */

typedef struct { CGFloat m11, m12, m13, m14, m21, m22, m23, m24, m31, m32, m33, m34, m41, m42, m43, m44; } CATransform3D;
CATransform3D CATransform3DMakeAffineTransform(CGAffineTransform t);
#define CGAffineTransformMakeScale(x, y) CGAffineTransformScale(CGAffineTransformIdentity, (x), (y))

@class CALayer;
@protocol CAAction <NSObject>
@end
@protocol CALayerDelegate <NSObject>
@optional
- (void)drawLayer:(CALayer *)layer inContext:(CGContextRef)c;
@end

@interface CALayer : NSObject
@property (nonatomic) CGRect frame, bounds;
@property (nonatomic) CGPoint position, anchorPoint;
@property (nonatomic) CGFloat zPosition, contentsScale, cornerRadius, borderWidth, shadowRadius;
@property (nonatomic) float opacity, shadowOpacity;
@property (nonatomic, getter=isHidden) BOOL hidden;
@property (nonatomic) BOOL masksToBounds;
@property (nonatomic) CGSize shadowOffset;
@property (nonatomic) CATransform3D transform;
@property (nonatomic) CGColorRef backgroundColor, borderColor, shadowColor;
@property (nonatomic) CGPathRef shadowPath;
@property (nonatomic, copy) NSArray *filters;
@property (nonatomic, strong) id contents; /* always nil: layers are drawn anew every time */
@property (nonatomic, strong) CALayer *mask;
@property (nonatomic, weak) id<CALayerDelegate> delegate;
@property (nonatomic, copy, readonly) NSArray<CALayer *> *sublayers;
@property (nonatomic, weak, readonly) CALayer *superlayer;
+ (instancetype)layer;
- (void)addSublayer:(CALayer *)l;
- (void)removeFromSuperlayer;
- (void)setNeedsDisplay;
- (BOOL)contentsAreFlipped; /* YES: layers here count downwards */
@end

#define kCAFillRuleNonZero @"non-zero"
#define kCAFillRuleEvenOdd @"even-odd"
#define kCALineCapButt @"butt"
#define kCALineCapRound @"round"
@interface CAShapeLayer : CALayer
@property (nonatomic) CGPathRef path;
@property (nonatomic) CGColorRef fillColor, strokeColor;
@property (nonatomic, copy) NSString *fillRule, *lineCap;
@property (nonatomic) CGFloat lineWidth;
@property (nonatomic, copy) NSArray<NSNumber *> *lineDashPattern;
@end

#define kCAGradientLayerAxial @"axial"
#define kCAGradientLayerRadial @"radial"
#define kCAGradientLayerConic @"conic"
@interface CAGradientLayer : CALayer
@property (nonatomic, copy) NSArray *colors;
@property (nonatomic, copy) NSArray<NSNumber *> *locations;
@property (nonatomic) CGPoint startPoint, endPoint;
@property (nonatomic, copy) NSString *type;
@end

@interface CATransaction : NSObject
+ (void)begin;
+ (void)commit;
+ (void)setDisableActions:(BOOL)off;
@end

/* ---- AppKit ---- */

/* A view that draws its layer and everything in it, and that is not clipped by its parents. */
@interface BnLayeredView : NSView {
    CALayer *_layer;
}
@property (nonatomic, readonly) CALayer *layer;
@property (nonatomic) BOOL wantsLayer;
@property (nonatomic) BOOL layerUsesCoreImageFilters;
@property (nonatomic) CGFloat alphaValue;
@end
#define BN_LAYERED_VIEW BnLayeredView

#define NSEventMaskAny NSAnyEventMask
#define NSEventSubtypeTabletPoint NSTabletPointEventSubtype
#define NSEventSubtypeTabletProximity NSTabletProximityEventSubtype
#define NSPointingDeviceTypeEraser NSEraserPointingDevice
#define NSBitmapImageFileTypePNG NSPNGFileType
#define NSButtonTypeMomentaryPushIn NSMomentaryPushInButton
#define NSButtonTypeSwitch NSSwitchButton
#define NSBezelStyleRounded NSRoundedBezelStyle
#define NSCompositingOperationSourceOver NSCompositeSourceOver
typedef NSString *NSFontDescriptorSystemDesign;
#define NSFontDescriptorSystemDesignSerif @"serif"
#define NSFontDescriptorSystemDesignRounded @"rounded"

typedef NSString *NSAccessibilityRole, *NSAccessibilitySubrole;
#define NSAccessibilityTabButtonSubrole @"AXTabButton"
#define NSAccessibilityToggleSubrole @"AXToggle"
/* Written to standard error: nobody listens here. */
void NSAccessibilityPostNotificationWithUserInfo(id element, NSString *name, NSDictionary *info);

@interface NSView (BnGNUstep)
- (BOOL)isAccessibilitySelectorAllowed:(SEL)s;
- (NSArray *)accessibilityChildren;
- (BOOL)isAccessibilityElement;
- (void)viewWillDraw;
- (void)viewDidChangeBackingProperties;
- (void)viewDidChangeEffectiveAppearance;
- (NSRect)alignmentRectForFrame:(NSRect)f;
- (NSRect)frameForAlignmentRect:(NSRect)f;
@end

/* What a field's cell passes on to AppKit, which only asks where AppKit has an answer. */
@interface NSCell (BnGNUstep)
- (NSString *)accessibilityRole;
- (BOOL)isAccessibilityExpanded;
- (NSArray *)accessibilitySelectedChildren;
- (NSArray *)accessibilityLinkedUIElements;
- (BOOL)isAccessibilitySelectorAllowed:(SEL)s;
@end

@interface NSWindow (BnGNUstep)
- (NSPoint)convertPointFromScreen:(NSPoint)p;
- (void)performWindowDragWithEvent:(NSEvent *)e; /* does nothing */
- (BOOL)inLiveResize; /* NO */
@end

extern NSString *const NSWorkspaceAccessibilityDisplayOptionsDidChangeNotification;
@interface NSWorkspace (BnGNUstep)
- (BOOL)accessibilityDisplayShouldReduceMotion;
- (BOOL)accessibilityDisplayShouldIncreaseContrast;
@end

@interface NSAppearance (BnGNUstep)
- (void)performAsCurrentDrawingAppearance:(void (^)(void))draw;
@end

@interface NSTextView (BnGNUstep)
@property (nonatomic) BOOL automaticQuoteSubstitutionEnabled, automaticDashSubstitutionEnabled, automaticTextReplacementEnabled;
- (void)insertText:(id)s replacementRange:(NSRange)r;
- (NSUInteger)characterIndexForInsertionAtPoint:(NSPoint)p;
@end

@interface NSTextContainer (BnGNUstep)
@property (nonatomic) NSSize size;
- (instancetype)initWithSize:(NSSize)s;
@end

@interface NSColorSpace (BnGNUstep)
+ (NSColorSpace *)sRGBColorSpace;
@end

@interface NSColor (BnGNUstep)
+ (NSColor *)placeholderTextColor;
@end

@interface NSApplication (BnGNUstep)
- (BOOL)setActivationPolicy:(NSApplicationActivationPolicy)p;
- (NSUserInterfaceLayoutDirection)userInterfaceLayoutDirection;
@end

@interface NSEvent (BnGNUstep)
- (CGFloat)scrollingDeltaX;
- (CGFloat)scrollingDeltaY;
- (BOOL)hasPreciseScrollingDeltas;
@end

@interface NSAttributedString (BnGNUstep)
- (void)enumerateAttribute:(NSString *)name inRange:(NSRange)range options:(NSUInteger)o usingBlock:(void (^)(id value, NSRange range, BOOL *stop))block;
- (void)enumerateAttributesInRange:(NSRange)range options:(NSUInteger)o usingBlock:(void (^)(NSDictionary *a, NSRange range, BOOL *stop))block;
@end

@interface NSFont (BnGNUstep)
+ (NSFont *)systemFontOfSize:(CGFloat)size weight:(CGFloat)weight;
+ (NSFont *)monospacedSystemFontOfSize:(CGFloat)size weight:(CGFloat)weight;
@end

/* While this is set, what is asked to be read out goes into it. */
extern NSMutableArray<NSString *> *bn_heard;

/* Draws with AppKit where `c` draws. On a Mac this makes `c` AppKit's current context. */
void bn_gnustep_with_context(CGContextRef c, void (^draw)(void));

#endif
