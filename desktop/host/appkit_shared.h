/* What appkit_text.m, appkit_look.m and appkit_canvas.m have for the rest of a host. mobile/ios compiles
 * those three files for UIKit, so both hosts read their declarations from here, and what one of them
 * needs new cannot be forgotten in the other. Whoever includes this has the frameworks and bn_wire.h
 * already, and says what the classes for fonts and colors are called there. */
#ifndef BLOOD_NATIVE_APPKIT_SHARED_H
#define BLOOD_NATIVE_APPKIT_SHARED_H

/* ---- appkit_text.m ---- */

/* How far one key moves the end of a selection. */
typedef enum { BN_BY_LETTER, BN_BY_WORD, BN_BY_LINE_END, BN_BY_LINE, BN_BY_PARAGRAPH, BN_BY_ALL } BnStep;

/* The text of one node, laid out once and drawn as it was measured. */
@interface BNText : NSObject {
@public
    BnText head;
    NSString *plain;  /* as the app gave it */
    BOOL has_links, cut; /* `cut`: it ends in an ellipsis for lack of room */
    double w, h, baseline;
    double left;      /* where the longest line starts: below 0 if it goes on to the left of its room */
}
- (instancetype)initWithText:(BnIn *)in;
- (instancetype)initWithString:(NSString *)s style:(BnTextStyle)t align:(uint8_t)align;
/* Breaks the lines; a width below 0 leaves them as long as they are. Sizes are rounded to pixels
 * after measuring: with a little `slack` the lines break as they did then. */
- (void)layOut:(double)width slack:(double)slack;
- (NSUInteger)lines;
/* How far ink may reach beyond the box of the lines. */
- (double)overhang;
/* Draws the lines that reach into `part`. */
- (void)drawAt:(CGPoint)p selected:(NSRange)range in:(CGRect)part;
- (NSUInteger)indexAt:(CGPoint)p;
- (NSString *)linkAt:(CGPoint)p;      /* nil where there is none */
- (void)eachLink:(void (^)(NSString *link, NSString *words))use;
/* The links and what is between them, in order. `range` is of what is shown, and empty for what was
 * cut away; `link` is nil between them. */
- (void)eachPart:(void (^)(NSString *link, NSString *words, NSRange range))use;
- (CGRect)boxOf:(NSRange)range;       /* around all of it, over several lines too */
- (NSRange)wordAt:(NSUInteger)i clicks:(NSInteger)clicks;
/* Where the end of a selection goes from `at`. `x` is how far across a movement from line to line
 * began, or below 0. */
- (NSUInteger)from:(NSUInteger)at by:(BnStep)step back:(BOOL)back across:(double *)x;
- (BOOL)rightToLeft:(NSUInteger)at;   /* the paragraph there */
- (NSString *)shown;
- (BOOL)hides;                       /* more than line breaks was cut away */
@end

BN_FONT *bn_font(BnTextStyle t);
double bn_line_height(BN_FONT *f);
void bn_forget_fonts(void);           /* others may be there now */
NSString *bn_cased(NSString *s, uint8_t text_case, BOOL *inside_word);
void bn_with_appkit(CGContextRef c, void (^draw)(void));

/* ---- appkit_look.m ---- */

@interface BNLook : NSObject
- (instancetype)initOn:(CALayer *)host;
- (void)show:(const BnLook *)l width:(double)w height:(double)h;
@end
CGColorRef bn_color(uint32_t c) CF_RETURNS_RETAINED;
BN_COLOR *bn_ns_color(uint32_t c);
/* The outline of a view, `grow` larger on every side. */
CGMutablePathRef bn_outline(const BnLook *l, double w, double h, double grow) CF_RETURNS_RETAINED;
/* Rounds and clips `layer`, which has the size of the view less `inset` on every side. */
void bn_clip(CALayer *layer, const BnLook *l, double w, double h, BnSides inset);
BnStop *bn_unroll(const BnGradient *g, double reach, int *n);

/* ---- appkit_canvas.m ---- */

/* `up`: the context itself counts upwards, below the transform that turns it. */
void bn_canvas_paint(CGContextRef c, BnIn *in, BN_COLOR *ink, BOOL up);
CGImageRef bn_load_image(NSString *uri) CF_RETURNS_NOT_RETAINED; /* a file or a data: address */
void bn_forget_images(void);          /* those that nothing shows */

#endif
