/* Stands in for NSStackView in scripts/check-gnustep.sh, because GNUstep 0.30's does not put
 * arranged views into the window. It keeps the arrangement the way Apple documents it and does no
 * layout. */
#import <AppKit/AppKit.h>

@interface BNStack : NSView {
    NSMutableArray *arranged;
    NSUserInterfaceLayoutOrientation orientation;
    NSLayoutAttribute alignment;
    CGFloat spacing;
    NSEdgeInsets edgeInsets;
}
@property NSUserInterfaceLayoutOrientation orientation;
@property NSLayoutAttribute alignment;
@property CGFloat spacing;
@property NSEdgeInsets edgeInsets;
@end

@implementation BNStack
@synthesize orientation, alignment, spacing, edgeInsets;
- (NSArray *)arrangedSubviews { return arranged ? arranged : [NSArray array]; }
- (void)insertArrangedSubview:(NSView *)v atIndex:(NSInteger)i {
    if (!arranged) arranged = [[NSMutableArray alloc] init];
    [arranged removeObject:v];
    [arranged insertObject:v atIndex:(NSUInteger)i];
    if ([v superview] != self) [self addSubview:v];
}
- (void)removeArrangedSubview:(NSView *)v { [arranged removeObject:v]; }
/* A view that leaves the stack leaves the arrangement too. */
- (void)willRemoveSubview:(NSView *)v {
    [super willRemoveSubview:v];
    [arranged removeObject:v];
}
@end

#define NSStackView BNStack
