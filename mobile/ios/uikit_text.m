/* Texts and their sizes: the same code as on macOS, and below it what that needs of UIKit. */
#import "uikit_names.h"
#include "../../desktop/host/appkit_text.m"

@implementation UIFont (BNNames)
+ (CGFloat)bn_readingSize { return [UIFont preferredFontForTextStyle:UIFontTextStyleBody].pointSize; }
@end
@implementation UIColor (BNNames)
+ (UIColor *)bn_selectionColor { return [bn_stage.tintColor ?: UIColor.systemBlueColor colorWithAlphaComponent:0.25]; }
@end
@implementation NSLayoutManager (BNNames)
- (CGFloat)bn_lineHeightOf:(UIFont *)f { return f.lineHeight; }
@end
@implementation NSAttributedString (BNNames)
- (NSRange)bn_wordAt:(NSUInteger)i {
    NSString *s = self.string;
    __block NSRange found = [s rangeOfComposedCharacterSequenceAtIndex:i];
    NSRange line = [s paragraphRangeForRange:found];
    [s enumerateSubstringsInRange:line options:NSStringEnumerationByWords | NSStringEnumerationSubstringNotRequired usingBlock:^(NSString *word, NSRange r, NSRange around, BOOL *stop) {
        (void)word, (void)around;
        if (NSLocationInRange(i, r)) { found = r; *stop = YES; }
        else if (r.location > i) *stop = YES;
    }];
    return found;
}
@end

@implementation BNFaces
+ (instancetype)sharedFontManager {
    static BNFaces *one;
    if (!one) one = [BNFaces new];
    return one;
}
/* The same weight in the other face, or nil where the family has none. */
- (UIFont *)convertFont:(UIFont *)f toHaveTrait:(UIFontDescriptorSymbolicTraits)t {
    CTFontRef face = CTFontCreateCopyWithSymbolicTraits((__bridge CTFontRef)f, 0, NULL, (CTFontSymbolicTraits)t, (CTFontSymbolicTraits)t);
    return (__bridge_transfer UIFont *)face;
}
- (UIFontDescriptorSymbolicTraits)traitsOfFont:(UIFont *)f { return f.fontDescriptor.symbolicTraits; }
@end

@implementation BNContext {
    CGContextRef _context;
}
static BNContext *drawn_to;
+ (instancetype)graphicsContextWithCGContext:(CGContextRef)c flipped:(BOOL)flipped {
    (void)flipped; /* a layer's context counts downwards on iOS as it is */
    BNContext *it = [self new];
    it->_context = c;
    return it;
}
+ (BNContext *)currentContext { return drawn_to; }
+ (void)setCurrentContext:(BNContext *)c { drawn_to = c; UIGraphicsPushContext(c->_context); }
+ (void)saveGraphicsState {}
+ (void)restoreGraphicsState { UIGraphicsPopContext(); drawn_to = nil; }
@end
