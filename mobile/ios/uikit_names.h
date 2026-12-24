/* Lets the parts of the AppKit host that need little more of AppKit than its names (texts, looks and
 * drawings) be compiled for iOS: the names stand for what UIKit has in their place. Only the files
 * that include one of those parts include this one. */
#ifndef BLOOD_NATIVE_UIKIT_NAMES_H
#define BLOOD_NATIVE_UIKIT_NAMES_H

#import "uikit_host.h"

/* Those files import appkit_host.h, whose declarations are in uikit_host.h here. */
#define BLOOD_NATIVE_APPKIT_HOST_H

typedef CGRect NSRect;
typedef CGPoint NSPoint;
typedef UIFontWeight NSFontWeight;
typedef UIFontDescriptorSystemDesign NSFontDescriptorSystemDesign;
#define NSZeroRect CGRectZero
#define NSMakeRect CGRectMake
#define NSMakePoint CGPointMake
#define NSMakeSize CGSizeMake
#define NSMinX CGRectGetMinX
#define NSMinY CGRectGetMinY
#define NSMaxX CGRectGetMaxX
#define NSMaxY CGRectGetMaxY
#define NSMidY CGRectGetMidY
#define NSOffsetRect CGRectOffset
#define NSUnionRect bn_union
#define NSIsEmptyRect CGRectIsEmpty
#define NSPointInRect(p, r) CGRectContainsPoint(r, p)

/* AppKit leaves out what is empty. */
static inline CGRect bn_union(CGRect a, CGRect b) { return CGRectIsEmpty(a) ? b : CGRectIsEmpty(b) ? a : CGRectUnion(a, b); }

#define NSFont UIFont
#define NSFontDescriptor UIFontDescriptor
#define NSFontFamilyAttribute UIFontDescriptorFamilyAttribute
#define NSFontTraitsAttribute UIFontDescriptorTraitsAttribute
#define NSFontWeightTrait UIFontWeightTrait
#define NSFontCascadeListAttribute UIFontDescriptorCascadeListAttribute
#define NSFontDescriptorSystemDesignSerif UIFontDescriptorSystemDesignSerif
#define NSFontDescriptorSystemDesignRounded UIFontDescriptorSystemDesignRounded
#define NSFontWeightUltraLight UIFontWeightUltraLight
#define NSFontWeightThin UIFontWeightThin
#define NSFontWeightLight UIFontWeightLight
#define NSFontWeightRegular UIFontWeightRegular
#define NSFontWeightMedium UIFontWeightMedium
#define NSFontWeightSemibold UIFontWeightSemibold
#define NSFontWeightBold UIFontWeightBold
#define NSFontWeightHeavy UIFontWeightHeavy
#define NSFontWeightBlack UIFontWeightBlack
/* A text without a size of its own has the one that the core counts with when the user wants them larger. */
#define systemFontSize bn_readingSize

#define NSColor UIColor
#define colorWithSRGBRed colorWithRed
#define selectedTextBackgroundColor bn_selectionColor
#define NSCompositingOperationSourceOver kCGBlendModeNormal
#define NSRectFillUsingOperation UIRectFillUsingBlendMode
#define defaultLineHeightForFont bn_lineHeightOf
#define doubleClickAtIndex bn_wordAt

@interface UIFont (BNNames)
@property (class, readonly) CGFloat bn_readingSize;
@end
@interface UIColor (BNNames)
@property (class, readonly) UIColor *bn_selectionColor;
@end
@interface NSLayoutManager (BNNames)
- (CGFloat)bn_lineHeightOf:(UIFont *)f;
@end
@interface NSAttributedString (BNNames)
- (NSRange)bn_wordAt:(NSUInteger)i;
@end

/* What AppKit's font manager is asked for: the italic face of a font. */
#define NSFontManager BNFaces
#define NSItalicFontMask UIFontDescriptorTraitItalic
@interface BNFaces : NSObject
+ (instancetype)sharedFontManager;
- (UIFont *)convertFont:(UIFont *)f toHaveTrait:(UIFontDescriptorSymbolicTraits)t;
- (UIFontDescriptorSymbolicTraits)traitsOfFont:(UIFont *)f;
@end

/* A Core Graphics context that UIKit's own drawing goes to. */
#define NSGraphicsContext BNContext
@interface BNContext : NSObject
@property (class, strong) BNContext *currentContext;
+ (instancetype)graphicsContextWithCGContext:(CGContextRef)c flipped:(BOOL)flipped;
+ (void)saveGraphicsState;
+ (void)restoreGraphicsState;
@end

/* An image with its picture upright, whatever the camera noted. */
#define NSImage BNPicture
#define NSImageRep BNPicture
#define NSBitmapImageRep BNPicture
@interface BNPicture : NSObject
@property (readonly) NSArray<BNPicture *> *representations;
@property (readonly) NSInteger pixelsWide;
@property (readonly) CGImageRef CGImage;
- (instancetype)initWithData:(NSData *)d;
- (CGImageRef)CGImageForProposedRect:(CGRect *)r context:(id)c hints:(id)h;
@end

/* The parts of a color, as it is in the surroundings of the moment. */
#define NSColorSpace BNSpace
#define colorUsingColorSpace bn_colorIn
#define redComponent bn_red
#define greenComponent bn_green
#define blueComponent bn_blue
#define alphaComponent bn_alpha
@interface BNSpace : NSObject
@property (class, readonly) BNSpace *sRGBColorSpace;
@end
@interface UIColor (BNParts)
- (UIColor *)bn_colorIn:(BNSpace *)s;
@property (readonly) CGFloat bn_red, bn_green, bn_blue, bn_alpha;
@end

#endif
