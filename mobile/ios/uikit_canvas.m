/* Drawings and images: the same code as on macOS, and below it what that needs of UIKit. */
#import "uikit_names.h"
#include "../../desktop/host/appkit_canvas.m"

@implementation BNPicture {
    CGImageRef _image;
}
- (instancetype)initWithData:(NSData *)d {
    if ((self = [super init])) {
        UIImage *i = [UIImage imageWithData:d];
        if (i && i.imageOrientation != UIImageOrientationUp) {
            UIGraphicsImageRendererFormat *f = [UIGraphicsImageRendererFormat preferredFormat];
            f.scale = i.scale;
            CGSize size = i.size;
            i = [[[UIGraphicsImageRenderer alloc] initWithSize:size format:f] imageWithActions:^(UIGraphicsImageRendererContext *c) {
                (void)c;
                [i drawInRect:CGRectMake(0, 0, size.width, size.height)];
            }];
        }
        _image = CGImageRetain(i.CGImage);
    }
    return self;
}
- (void)dealloc { CGImageRelease(_image); }
- (NSArray<BNPicture *> *)representations { return _image ? @[self] : @[]; }
- (NSInteger)pixelsWide { return (NSInteger)CGImageGetWidth(_image); }
- (CGImageRef)CGImage { return _image; }
- (CGImageRef)CGImageForProposedRect:(CGRect *)r context:(id)c hints:(id)h { (void)r, (void)c, (void)h; return _image; }
@end

@implementation BNSpace
+ (BNSpace *)sRGBColorSpace { return nil; }
@end
@implementation UIColor (BNParts)
- (UIColor *)bn_colorIn:(BNSpace *)s { (void)s; return self; }
static CGFloat part_of(UIColor *c, int i) {
    CGFloat p[4] = {0, 0, 0, 1};
    [c getRed:&p[0] green:&p[1] blue:&p[2] alpha:&p[3]];
    return MAX(0, MIN(p[i], 1));
}
- (CGFloat)bn_red { return part_of(self, 0); }
- (CGFloat)bn_green { return part_of(self, 1); }
- (CGFloat)bn_blue { return part_of(self, 2); }
- (CGFloat)bn_alpha { return part_of(self, 3); }
@end
