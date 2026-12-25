/* Core Graphics, Core Animation and Core Text on Cairo, as far as the AppKit host uses them, so
 * that its code runs and draws on Linux with GNUstep. Written from Apple's documentation; it is no
 * proof of how a Mac draws. Not part of the package. */
#import "appkit_gnustep.h"
#import <GNUstepGUI/GSDisplayServer.h>
#import <GNUstepGUI/GSFontInfo.h>
#include <cairo.h>
#include <math.h>
#include <objc/runtime.h>

@interface NSObject (BnMouse)
- (void)initializeMouse;
@end
@interface NSRunLoop (BnPrivate)
- (void)addCommonMode:(NSString *)mode;
@end

void bn_gnustep_begin(void) {
    for (NSString *mode in @[NSEventTrackingRunLoopMode, NSModalPanelRunLoopMode]) [NSRunLoop.mainRunLoop addCommonMode:mode];
    if ([GSCurrentServer() respondsToSelector:@selector(initializeMouse)]) [GSCurrentServer() initializeMouse];
}

/* ---- objects behind the C types ---- */

@interface BnCGPath : NSObject {
@public
    cairo_t *cr; /* holds the path, on a surface nobody sees */
}
@end
@implementation BnCGPath
- (instancetype)init {
    if ((self = [super init])) {
        cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_A8, 1, 1);
        cr = cairo_create(s);
        cairo_surface_destroy(s);
    }
    return self;
}
- (void)dealloc { cairo_destroy(cr); }
@end

@interface BnCGColor : NSObject { @public CGFloat v[4]; } @end
@implementation BnCGColor
@end

@interface BnCGGradient : NSObject { @public size_t n; CGFloat *parts, *at; } @end
@implementation BnCGGradient
- (void)dealloc { free(parts); free(at); }
@end

@interface BnCGImage : NSObject { @public cairo_surface_t *surface; int w, h; } @end
@implementation BnCGImage
- (void)dealloc { cairo_surface_destroy(surface); }
@end

@interface BnCTLine : NSObject { @public NSString *text; NSFont *font; NSColor *color; BOOL from_context; } @end
@implementation BnCTLine
@end

typedef struct {
    CGFloat alpha, blur;
    CGSize offset;
    CGFloat fill[4], stroke[4], shadow[4];
    cairo_operator_t op;
    CGTextDrawingMode text_mode;
} State;

struct CGContext {
    cairo_t *cr;
    cairo_matrix_t base; /* the space of shadows, which no later transform reaches */
    State now, saved[64];
    int depth;
    State *layers[16];
    int layer;
    CGPoint pen;
    cairo_path_t *text_clip;
};

#define PATH(p) ((__bridge BnCGPath *)(void *)(p))->cr

void bn_cf_release(BnCF x) { if (x) { id o = (__bridge_transfer id)(void *)x; (void)o; } }
BnCF bn_cf_retain(BnCF x) { return x ? (__bridge_retained void *)(__bridge id)(void *)x : NULL; }

/* ---- geometry ---- */

const CGAffineTransform CGAffineTransformIdentity = {1, 0, 0, 1, 0, 0};
CGAffineTransform CGAffineTransformMake(CGFloat a, CGFloat b, CGFloat c, CGFloat d, CGFloat tx, CGFloat ty) { return (CGAffineTransform){a, b, c, d, tx, ty}; }
CGAffineTransform CGAffineTransformMakeTranslation(CGFloat tx, CGFloat ty) { return (CGAffineTransform){1, 0, 0, 1, tx, ty}; }
CGAffineTransform CGAffineTransformConcat(CGAffineTransform a, CGAffineTransform b) {
    return (CGAffineTransform){a.a * b.a + a.b * b.c, a.a * b.b + a.b * b.d, a.c * b.a + a.d * b.c, a.c * b.b + a.d * b.d, a.tx * b.a + a.ty * b.c + b.tx, a.tx * b.b + a.ty * b.d + b.ty};
}
CGAffineTransform CGAffineTransformTranslate(CGAffineTransform t, CGFloat x, CGFloat y) { return CGAffineTransformConcat((CGAffineTransform){1, 0, 0, 1, x, y}, t); }
CGAffineTransform CGAffineTransformScale(CGAffineTransform t, CGFloat x, CGFloat y) { return CGAffineTransformConcat((CGAffineTransform){x, 0, 0, y, 0, 0}, t); }
CGAffineTransform CGAffineTransformRotate(CGAffineTransform t, CGFloat a) { return CGAffineTransformConcat((CGAffineTransform){cos(a), sin(a), -sin(a), cos(a), 0, 0}, t); }
CGAffineTransform CGAffineTransformInvert(CGAffineTransform t) {
    CGFloat d = t.a * t.d - t.b * t.c;
    if (d == 0) return t;
    return (CGAffineTransform){t.d / d, -t.b / d, -t.c / d, t.a / d, (t.c * t.ty - t.d * t.tx) / d, (t.b * t.tx - t.a * t.ty) / d};
}
CGPoint CGPointApplyAffineTransform(CGPoint p, CGAffineTransform t) { return (CGPoint){p.x * t.a + p.y * t.c + t.tx, p.x * t.b + p.y * t.d + t.ty}; }
CGRect CGRectApplyAffineTransform(CGRect r, CGAffineTransform t) {
    CGFloat x0 = INFINITY, y0 = INFINITY, x1 = -INFINITY, y1 = -INFINITY;
    for (int i = 0; i < 4; i++) {
        CGPoint p = CGPointApplyAffineTransform((CGPoint){r.origin.x + (i & 1 ? r.size.width : 0), r.origin.y + (i & 2 ? r.size.height : 0)}, t);
        x0 = MIN(x0, p.x); y0 = MIN(y0, p.y); x1 = MAX(x1, p.x); y1 = MAX(y1, p.y);
    }
    return CGRectMake(x0, y0, x1 - x0, y1 - y0);
}
static cairo_matrix_t matrix(CGAffineTransform t) { return (cairo_matrix_t){t.a, t.b, t.c, t.d, t.tx, t.ty}; }
CATransform3D CATransform3DMakeAffineTransform(CGAffineTransform t) { return (CATransform3D){t.a, t.b, 0, 0, t.c, t.d, 0, 0, 0, 0, 1, 0, t.tx, t.ty, 0, 1}; }

/* ---- paths ---- */

static cairo_t *path_in(CGMutablePathRef p, const CGAffineTransform *m) {
    cairo_t *cr = PATH(p);
    cairo_identity_matrix(cr);
    if (m) { cairo_matrix_t k = matrix(*m); cairo_set_matrix(cr, &k); }
    return cr;
}
static void add_path(cairo_t *to, CGPathRef p) {
    cairo_identity_matrix(PATH(p));
    cairo_path_t *c = cairo_copy_path(PATH(p));
    if (c->num_data) cairo_append_path(to, c);
    cairo_path_destroy(c);
}
CGMutablePathRef CGPathCreateMutable(void) { return (__bridge_retained void *)[BnCGPath new]; }
void CGPathRelease(CGPathRef p) { bn_cf_release(p); }
bool CGPathIsEmpty(CGPathRef p) { cairo_path_t *c = cairo_copy_path(PATH(p)); bool none = c->num_data == 0; cairo_path_destroy(c); return none; }
void CGPathAddPath(CGMutablePathRef p, const CGAffineTransform *m, CGPathRef other) { add_path(path_in(p, m), other); }
CGPathRef CGPathCreateCopyByTransformingPath(CGPathRef p, const CGAffineTransform *m) { CGMutablePathRef q = CGPathCreateMutable(); CGPathAddPath(q, m, p); return q; }
void CGPathMoveToPoint(CGMutablePathRef p, const CGAffineTransform *m, CGFloat x, CGFloat y) { cairo_move_to(path_in(p, m), x, y); }
void CGPathAddLineToPoint(CGMutablePathRef p, const CGAffineTransform *m, CGFloat x, CGFloat y) { cairo_line_to(path_in(p, m), x, y); }
void CGPathAddCurveToPoint(CGMutablePathRef p, const CGAffineTransform *m, CGFloat ax, CGFloat ay, CGFloat bx, CGFloat by, CGFloat x, CGFloat y) { cairo_curve_to(path_in(p, m), ax, ay, bx, by, x, y); }
void CGPathAddQuadCurveToPoint(CGMutablePathRef p, const CGAffineTransform *m, CGFloat cx, CGFloat cy, CGFloat x, CGFloat y) {
    double x0, y0;
    cairo_t *cr = path_in(p, m);
    cairo_get_current_point(cr, &x0, &y0);
    cairo_curve_to(cr, x0 + 2.0 / 3 * (cx - x0), y0 + 2.0 / 3 * (cy - y0), x + 2.0 / 3 * (cx - x), y + 2.0 / 3 * (cy - y), x, y);
}
/* Core Graphics counts angles in a y-up space: `clockwise` there is against the clock here. */
void CGPathAddArc(CGMutablePathRef p, const CGAffineTransform *m, CGFloat x, CGFloat y, CGFloat r, CGFloat a, CGFloat b, bool clockwise) {
    if (clockwise) cairo_arc_negative(path_in(p, m), x, y, r, a, b); else cairo_arc(path_in(p, m), x, y, r, a, b);
}
void CGPathAddArcToPoint(CGMutablePathRef p, const CGAffineTransform *m, CGFloat x1, CGFloat y1, CGFloat x2, CGFloat y2, CGFloat r) {
    cairo_t *cr = path_in(p, m);
    double x0, y0;
    cairo_get_current_point(cr, &x0, &y0);
    double ax = x0 - x1, ay = y0 - y1, bx = x2 - x1, by = y2 - y1, la = hypot(ax, ay), lb = hypot(bx, by), cross = ax * by - ay * bx;
    if (r <= 0 || la == 0 || lb == 0 || fabs(cross) < 1e-9 * la * lb) { cairo_line_to(cr, x1, y1); return; }
    double half = acos(MAX(-1, MIN(1, (ax * bx + ay * by) / (la * lb)))) / 2, t = r / tan(half), k = r / sin(half);
    double mx = ax / la + bx / lb, my = ay / la + by / lb, lm = hypot(mx, my), cx = x1 + mx / lm * k, cy = y1 + my / lm * k;
    double a0 = atan2(y1 + ay / la * t - cy, x1 + ax / la * t - cx), a1 = atan2(y1 + by / lb * t - cy, x1 + bx / lb * t - cx);
    if (cross < 0) cairo_arc(cr, cx, cy, r, a0, a1); else cairo_arc_negative(cr, cx, cy, r, a0, a1);
}
void CGPathAddRect(CGMutablePathRef p, const CGAffineTransform *m, CGRect r) { cairo_rectangle(path_in(p, m), r.origin.x, r.origin.y, r.size.width, r.size.height); }
void CGPathCloseSubpath(CGMutablePathRef p) { cairo_close_path(PATH(p)); }
void CGPathApply(CGPathRef p, void *info, void (*use)(void *, const CGPathElement *)) {
    cairo_identity_matrix(PATH(p));
    cairo_path_t *c = cairo_copy_path(PATH(p));
    for (int i = 0; i < c->num_data; i += c->data[i].header.length) {
        CGPoint at[3];
        const cairo_path_data_t *d = &c->data[i];
        for (int k = 1; k < d->header.length; k++) at[k - 1] = CGPointMake(d[k].point.x, d[k].point.y);
        static const CGPathElementType types[] = {[CAIRO_PATH_MOVE_TO] = kCGPathElementMoveToPoint, [CAIRO_PATH_LINE_TO] = kCGPathElementAddLineToPoint, [CAIRO_PATH_CURVE_TO] = kCGPathElementAddCurveToPoint, [CAIRO_PATH_CLOSE_PATH] = kCGPathElementCloseSubpath};
        use(info, &(CGPathElement){types[d->header.type], at});
    }
    cairo_path_destroy(c);
}

/* ---- colors, gradients, images ---- */

CGColorRef CGColorCreateSRGB(CGFloat r, CGFloat g, CGFloat b, CGFloat a) {
    BnCGColor *c = [BnCGColor new];
    c->v[0] = r; c->v[1] = g; c->v[2] = b; c->v[3] = a;
    return (__bridge_retained void *)c;
}
void CGColorRelease(CGColorRef c) { bn_cf_release(c); }
static void color_parts(CGColorRef c, CGFloat out[4]) {
    if (c) memcpy(out, ((__bridge BnCGColor *)(void *)c)->v, sizeof(CGFloat) * 4); else memset(out, 0, sizeof(CGFloat) * 4);
}
CGColorSpaceRef CGColorSpaceCreateWithName(NSString *name) { return (__bridge_retained void *)[name mutableCopy]; }
void CGColorSpaceRelease(CGColorSpaceRef s) { bn_cf_release(s); }
CGGradientRef CGGradientCreateWithColorComponents(CGColorSpaceRef s, const CGFloat *parts, const CGFloat *at, size_t n) {
    (void)s;
    BnCGGradient *g = [BnCGGradient new];
    g->n = n;
    g->parts = malloc(sizeof(CGFloat) * 4 * (n + 1));
    g->at = malloc(sizeof(CGFloat) * (n + 1));
    memcpy(g->parts, parts, sizeof(CGFloat) * 4 * n);
    memcpy(g->at, at, sizeof(CGFloat) * n);
    return (__bridge_retained void *)g;
}
void CGGradientRelease(CGGradientRef g) { bn_cf_release(g); }

#define IMAGE(i) ((__bridge BnCGImage *)(void *)(i))
size_t CGImageGetWidth(CGImageRef i) { return i ? (size_t)IMAGE(i)->w : 0; }
size_t CGImageGetHeight(CGImageRef i) { return i ? (size_t)IMAGE(i)->h : 0; }
CGImageRef CGImageRetain(CGImageRef i) { return (CGImageRef)bn_cf_retain(i); }
void CGImageRelease(CGImageRef i) { bn_cf_release(i); }
CGImageRef CGImageCreateWithImageInRect(CGImageRef i, CGRect r) {
    CGRect all = {{0, 0}, {IMAGE(i)->w, IMAGE(i)->h}}, part = NSIntersectionRect(NSIntegralRect(r), all);
    if (NSIsEmptyRect(part)) return NULL;
    BnCGImage *o = [BnCGImage new];
    o->w = (int)part.size.width;
    o->h = (int)part.size.height;
    o->surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, o->w, o->h);
    cairo_t *cr = cairo_create(o->surface);
    cairo_set_source_surface(cr, IMAGE(i)->surface, -part.origin.x, -part.origin.y);
    cairo_paint(cr);
    cairo_destroy(cr);
    return (__bridge_retained void *)o;
}

@implementation NSImage (BnGNUstep)
- (CGImageRef)CGImageForProposedRect:(NSRect *)r context:(NSGraphicsContext *)c hints:(NSDictionary *)h {
    (void)r, (void)c, (void)h;
    NSBitmapImageRep *rep = nil;
    for (NSImageRep *one in self.representations) if ([one isKindOfClass:[NSBitmapImageRep class]]) rep = (NSBitmapImageRep *)one;
    if (!rep) return NULL;
    BnCGImage *o = [BnCGImage new];
    o->w = (int)rep.pixelsWide;
    o->h = (int)rep.pixelsHigh;
    o->surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, o->w, o->h);
    unsigned char *data = cairo_image_surface_get_data(o->surface);
    int stride = cairo_image_surface_get_stride(o->surface);
    for (int y = 0; y < o->h; y++) {
        for (int x = 0; x < o->w; x++) {
            NSColor *k = [[rep colorAtX:x y:y] colorUsingColorSpaceName:NSDeviceRGBColorSpace];
            CGFloat a = k.alphaComponent;
            uint32_t v = (uint32_t)lround(a * 255) << 24 | (uint32_t)lround(k.redComponent * a * 255) << 16 | (uint32_t)lround(k.greenComponent * a * 255) << 8 | (uint32_t)lround(k.blueComponent * a * 255);
            memcpy(data + y * stride + x * 4, &v, 4);
        }
    }
    cairo_surface_mark_dirty(o->surface);
    return (__bridge_retained void *)o;
}
@end

/* ---- drawing ---- */

static CGContextRef context_on(cairo_t *cr) {
    CGContextRef c = calloc(1, sizeof *c);
    c->cr = cr;
    cairo_get_matrix(cr, &c->base);
    c->now.alpha = 1;
    c->now.fill[3] = c->now.stroke[3] = 1;
    c->now.op = CAIRO_OPERATOR_OVER;
    cairo_set_line_width(cr, 1);
    return c;
}
static void context_end(CGContextRef c) {
    if (c->text_clip) cairo_path_destroy(c->text_clip);
    free(c);
}

CGContextRef CGBitmapContextCreate(void *data, size_t w, size_t h, size_t bits, size_t row, CGColorSpaceRef s, uint32_t info) {
    (void)bits, (void)s, (void)info;
    cairo_surface_t *to = cairo_image_surface_create_for_data(data, CAIRO_FORMAT_ARGB32, (int)w, (int)h, (int)row);
    cairo_t *cr = cairo_create(to);
    cairo_surface_destroy(to);
    /* These count upwards. */
    cairo_translate(cr, 0, (double)h);
    cairo_scale(cr, 1, -1);
    return context_on(cr);
}
void CGContextRelease(CGContextRef c) {
    cairo_t *cr = c->cr;
    cairo_surface_flush(cairo_get_target(cr));
    context_end(c);
    cairo_destroy(cr);
}

static void box_blur(unsigned char *data, int w, int h, int stride, double sigma) {
    int r = (int)lround(sigma * 3 * sqrt(2 * M_PI) / 4 / 2);
    if (r < 1) return;
    int n = MAX(w, h);
    unsigned char *line = malloc((size_t)n);
    for (int pass = 0; pass < 6; pass++) {
        int across = pass % 2 == 0, count = across ? w : h, lines = across ? h : w, step = across ? 1 : stride;
        for (int k = 0; k < lines; k++) {
            unsigned char *p = data + (across ? k * stride : k);
            int sum = 0;
            for (int i = 0; i < count; i++) line[i] = p[i * step];
            for (int i = -r; i <= r; i++) sum += i >= 0 && i < count ? line[i] : 0;
            for (int i = 0; i < count; i++) {
                p[i * step] = (unsigned char)(sum / (2 * r + 1));
                sum += (i + r + 1 < count ? line[i + r + 1] : 0) - (i - r >= 0 ? line[i - r] : 0);
            }
        }
    }
    free(line);
}

/* Paints the blurred shape that `draw` makes, in device space, moved by `dx`, `dy`. */
static void paint_shadow(cairo_t *cr, const CGFloat color[4], double alpha, double sigma, double dx, double dy, void (^draw)(cairo_t *)) {
    double x0, y0, x1, y1;
    cairo_save(cr);
    cairo_matrix_t at;
    cairo_get_matrix(cr, &at);
    cairo_identity_matrix(cr);
    cairo_clip_extents(cr, &x0, &y0, &x1, &y1);
    double reach = ceil(sigma * 3) + 2;
    x0 = floor(x0 - reach - fabs(dx)); y0 = floor(y0 - reach - fabs(dy)); x1 = ceil(x1 + reach + fabs(dx)); y1 = ceil(y1 + reach + fabs(dy));
    int w = (int)(x1 - x0), h = (int)(y1 - y0);
    if (w > 0 && h > 0 && w < 8000 && h < 8000) {
        cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_A8, w, h);
        cairo_t *m = cairo_create(s);
        cairo_translate(m, dx - x0, dy - y0);
        cairo_transform(m, &at);
        draw(m);
        cairo_destroy(m);
        cairo_surface_flush(s);
        box_blur(cairo_image_surface_get_data(s), w, h, cairo_image_surface_get_stride(s), sigma);
        cairo_surface_mark_dirty(s);
        cairo_set_source_rgba(cr, color[0], color[1], color[2], color[3] * alpha);
        cairo_mask_surface(cr, s, x0, y0);
        cairo_surface_destroy(s);
    }
    cairo_restore(cr);
}

/* Where GNUstep's own context stands while a view draws. */
static cairo_matrix_t focus;

/* One drawing operation with the shadow, alpha and blend mode of the context. */
static void paint(CGContextRef c, void (^draw)(cairo_t *)) {
    State *s = &c->now;
    cairo_t *cr = c->cr;
    cairo_path_t *path = cairo_copy_path(cr);
    void (^whole)(cairo_t *) = ^(cairo_t *to) {
        if (to != cr) {
            cairo_new_path(to);
            if (path->num_data) cairo_append_path(to, path);
            cairo_set_line_width(to, cairo_get_line_width(cr));
            cairo_set_line_cap(to, cairo_get_line_cap(cr));
            cairo_set_line_join(to, cairo_get_line_join(cr));
            cairo_set_miter_limit(to, cairo_get_miter_limit(cr));
            int n = cairo_get_dash_count(cr);
            double dash[n + 1], from;
            cairo_get_dash(cr, dash, &from);
            cairo_set_dash(to, dash, n, from);
        }
        draw(to);
    };
    if (s->shadow[3] > 0) {
        cairo_new_path(cr);
        const cairo_matrix_t *b = &c->base;
        double dx = s->offset.width * b->xx + s->offset.height * b->xy, dy = s->offset.width * b->yx + s->offset.height * b->yy;
        paint_shadow(cr, s->shadow, s->alpha, s->blur / 2 * sqrt(fabs(b->xx * b->yy - b->xy * b->yx)), dx, dy, whole);
        if (path->num_data) cairo_append_path(cr, path);
    }
    if (s->alpha >= 1) {
        cairo_set_operator(cr, s->op);
        whole(cr);
    } else {
        cairo_push_group(cr);
        cairo_set_operator(cr, CAIRO_OPERATOR_OVER);
        if (path->num_data) cairo_append_path(cr, path);
        whole(cr);
        cairo_pop_group_to_source(cr);
        cairo_set_operator(cr, s->op);
        cairo_paint_with_alpha(cr, s->alpha);
    }
    cairo_set_operator(cr, CAIRO_OPERATOR_OVER);
    cairo_new_path(cr);
    cairo_path_destroy(path);
}

void CGContextSaveGState(CGContextRef c) { cairo_save(c->cr); if (c->depth < 64) c->saved[c->depth++] = c->now; }
void CGContextRestoreGState(CGContextRef c) { if (c->depth) { cairo_restore(c->cr); c->now = c->saved[--c->depth]; } }
void CGContextTranslateCTM(CGContextRef c, CGFloat x, CGFloat y) { cairo_translate(c->cr, x, y); }
void CGContextScaleCTM(CGContextRef c, CGFloat x, CGFloat y) { cairo_scale(c->cr, x, y); }
void CGContextConcatCTM(CGContextRef c, CGAffineTransform t) { cairo_matrix_t m = matrix(t); cairo_transform(c->cr, &m); }
void CGContextSetAlpha(CGContextRef c, CGFloat a) { c->now.alpha = a; }
void CGContextSetBlendMode(CGContextRef c, CGBlendMode m) {
    static const cairo_operator_t ops[] = {
        CAIRO_OPERATOR_OVER, CAIRO_OPERATOR_MULTIPLY, CAIRO_OPERATOR_SCREEN, CAIRO_OPERATOR_OVERLAY, CAIRO_OPERATOR_DARKEN, CAIRO_OPERATOR_LIGHTEN,
        CAIRO_OPERATOR_COLOR_DODGE, CAIRO_OPERATOR_COLOR_BURN, CAIRO_OPERATOR_SOFT_LIGHT, CAIRO_OPERATOR_HARD_LIGHT, CAIRO_OPERATOR_DIFFERENCE,
        CAIRO_OPERATOR_EXCLUSION, CAIRO_OPERATOR_HSL_HUE, CAIRO_OPERATOR_HSL_SATURATION, CAIRO_OPERATOR_HSL_COLOR, CAIRO_OPERATOR_HSL_LUMINOSITY,
        CAIRO_OPERATOR_CLEAR, CAIRO_OPERATOR_SOURCE, CAIRO_OPERATOR_IN, CAIRO_OPERATOR_OUT, CAIRO_OPERATOR_ATOP, CAIRO_OPERATOR_DEST_OVER,
        CAIRO_OPERATOR_DEST_IN, CAIRO_OPERATOR_DEST_OUT, CAIRO_OPERATOR_DEST_ATOP, CAIRO_OPERATOR_XOR, CAIRO_OPERATOR_ADD, CAIRO_OPERATOR_ADD};
    c->now.op = ops[m];
}
void CGContextSetShadowWithColor(CGContextRef c, CGSize offset, CGFloat blur, CGColorRef color) { c->now.offset = offset; c->now.blur = blur; color_parts(color, c->now.shadow); }
void CGContextBeginTransparencyLayer(CGContextRef c, NSDictionary *info) {
    (void)info;
    State *s = malloc(sizeof *s);
    *s = c->now;
    if (c->layer < 16) c->layers[c->layer++] = s;
    cairo_push_group(c->cr);
    c->now.alpha = 1;
    c->now.shadow[3] = 0;
    c->now.op = CAIRO_OPERATOR_OVER;
}
void CGContextEndTransparencyLayer(CGContextRef c) {
    cairo_pattern_t *p = cairo_pop_group(c->cr);
    State *s = c->layers[--c->layer];
    c->now = *s;
    free(s);
    cairo_new_path(c->cr);
    paint(c, ^(cairo_t *to) {
        cairo_set_source(to, p);
        cairo_paint(to);
    });
    cairo_pattern_destroy(p);
}
void CGContextAddPath(CGContextRef c, CGPathRef p) { add_path(c->cr, p); }
void CGContextAddRect(CGContextRef c, CGRect r) { cairo_rectangle(c->cr, r.origin.x, r.origin.y, r.size.width, r.size.height); }
static void source(cairo_t *cr, const CGFloat v[4]) { cairo_set_source_rgba(cr, v[0], v[1], v[2], v[3]); }
static void fill(CGContextRef c, cairo_fill_rule_t rule) {
    paint(c, ^(cairo_t *cr) { source(cr, c->now.fill); cairo_set_fill_rule(cr, rule); cairo_fill(cr); });
}
void CGContextFillPath(CGContextRef c) { fill(c, CAIRO_FILL_RULE_WINDING); }
void CGContextEOFillPath(CGContextRef c) { fill(c, CAIRO_FILL_RULE_EVEN_ODD); }
void CGContextStrokePath(CGContextRef c) { paint(c, ^(cairo_t *cr) { source(cr, c->now.stroke); cairo_stroke(cr); }); }
void CGContextFillRect(CGContextRef c, CGRect r) { cairo_new_path(c->cr); CGContextAddRect(c, r); CGContextFillPath(c); }
void CGContextClearRect(CGContextRef c, CGRect r) {
    cairo_save(c->cr);
    cairo_new_path(c->cr);
    CGContextAddRect(c, r);
    cairo_set_operator(c->cr, CAIRO_OPERATOR_CLEAR);
    cairo_fill(c->cr);
    cairo_restore(c->cr);
}
/* Cairo cannot outline a stroke, so the clip that follows is made of pixels: see clip_stroke. */
static const char stroked;
static cairo_user_data_key_t stroke_key;
void CGContextReplacePathWithStrokedPath(CGContextRef c) { cairo_set_user_data(c->cr, &stroke_key, (void *)&stroked, NULL); }
static cairo_pattern_t *stroke_mask(CGContextRef c) {
    if (!cairo_get_user_data(c->cr, &stroke_key)) return NULL;
    cairo_set_user_data(c->cr, &stroke_key, NULL, NULL);
    cairo_path_t *p = cairo_copy_path(c->cr);
    cairo_push_group_with_content(c->cr, CAIRO_CONTENT_ALPHA);
    cairo_append_path(c->cr, p);
    cairo_set_source_rgba(c->cr, 0, 0, 0, 1);
    cairo_stroke(c->cr);
    cairo_path_destroy(p);
    return cairo_pop_group(c->cr);
}
static cairo_user_data_key_t mask_key;
void CGContextClip(CGContextRef c) {
    cairo_pattern_t *m = stroke_mask(c);
    if (m) { cairo_set_user_data(c->cr, &mask_key, m, (cairo_destroy_func_t)cairo_pattern_destroy); cairo_new_path(c->cr); return; }
    cairo_set_fill_rule(c->cr, CAIRO_FILL_RULE_WINDING);
    cairo_clip(c->cr);
}
void CGContextEOClip(CGContextRef c) { cairo_set_fill_rule(c->cr, CAIRO_FILL_RULE_EVEN_ODD); cairo_clip(c->cr); }
void CGContextClipToRect(CGContextRef c, CGRect r) { cairo_new_path(c->cr); CGContextAddRect(c, r); CGContextClip(c); }
CGRect CGContextGetClipBoundingBox(CGContextRef c) {
    double x0, y0, x1, y1;
    cairo_clip_extents(c->cr, &x0, &y0, &x1, &y1);
    return CGRectMake(x0, y0, x1 - x0, y1 - y0);
}
void CGContextSetFillColorWithColor(CGContextRef c, CGColorRef color) { color_parts(color, c->now.fill); }
void CGContextSetStrokeColorWithColor(CGContextRef c, CGColorRef color) { color_parts(color, c->now.stroke); }
void CGContextSetShouldAntialias(CGContextRef c, bool on) { cairo_set_antialias(c->cr, on ? CAIRO_ANTIALIAS_DEFAULT : CAIRO_ANTIALIAS_NONE); }
void CGContextSetLineWidth(CGContextRef c, CGFloat w) { cairo_set_line_width(c->cr, w); }
void CGContextSetLineCap(CGContextRef c, CGLineCap k) { cairo_set_line_cap(c->cr, k == kCGLineCapRound ? CAIRO_LINE_CAP_ROUND : k == kCGLineCapSquare ? CAIRO_LINE_CAP_SQUARE : CAIRO_LINE_CAP_BUTT); }
void CGContextSetLineJoin(CGContextRef c, CGLineJoin k) { cairo_set_line_join(c->cr, k == kCGLineJoinRound ? CAIRO_LINE_JOIN_ROUND : k == kCGLineJoinBevel ? CAIRO_LINE_JOIN_BEVEL : CAIRO_LINE_JOIN_MITER); }
void CGContextSetMiterLimit(CGContextRef c, CGFloat m) { cairo_set_miter_limit(c->cr, m); }
void CGContextSetLineDash(CGContextRef c, CGFloat phase, const CGFloat *lengths, size_t n) { cairo_set_dash(c->cr, lengths, (int)n, phase); }

static void draw_gradient(CGContextRef c, CGGradientRef g, cairo_pattern_t *p) {
    BnCGGradient *k = (__bridge BnCGGradient *)(void *)g;
    for (size_t i = 0; i < k->n; i++) cairo_pattern_add_color_stop_rgba(p, k->at[i], k->parts[i * 4], k->parts[i * 4 + 1], k->parts[i * 4 + 2], k->parts[i * 4 + 3]);
    cairo_pattern_t *mask = cairo_get_user_data(c->cr, &mask_key);
    paint(c, ^(cairo_t *cr) {
        cairo_set_source(cr, p);
        if (mask) cairo_mask(cr, mask); else cairo_paint(cr);
    });
    cairo_set_user_data(c->cr, &mask_key, NULL, NULL);
    cairo_pattern_destroy(p);
}
void CGContextDrawLinearGradient(CGContextRef c, CGGradientRef g, CGPoint a, CGPoint b, CGGradientDrawingOptions o) { (void)o; draw_gradient(c, g, cairo_pattern_create_linear(a.x, a.y, b.x, b.y)); }
void CGContextDrawRadialGradient(CGContextRef c, CGGradientRef g, CGPoint a, CGFloat ra, CGPoint b, CGFloat rb, CGGradientDrawingOptions o) { (void)o; draw_gradient(c, g, cairo_pattern_create_radial(a.x, a.y, ra, b.x, b.y, rb)); }
void CGContextDrawImage(CGContextRef c, CGRect r, CGImageRef i) {
    if (!i) return;
    cairo_new_path(c->cr);
    paint(c, ^(cairo_t *cr) {
        cairo_save(cr);
        cairo_translate(cr, r.origin.x, r.origin.y + r.size.height);
        cairo_scale(cr, r.size.width / IMAGE(i)->w, -r.size.height / IMAGE(i)->h);
        cairo_rectangle(cr, 0, 0, IMAGE(i)->w, IMAGE(i)->h);
        cairo_clip(cr);
        cairo_set_source_surface(cr, IMAGE(i)->surface, 0, 0);
        cairo_paint(cr);
        cairo_restore(cr);
    });
}
void CGContextSetInterpolationQuality(CGContextRef c, CGInterpolationQuality q) { (void)c, (void)q; }

/* ---- lines of text ---- */

NSString *const kCTForegroundColorFromContextAttributeName = @"CTForegroundColorFromContext";
#define LINE(l) ((__bridge BnCTLine *)(void *)(l))

CTLineRef CTLineCreateWithAttributedString(CFAttributedStringRef from) {
    NSAttributedString *s = (__bridge NSAttributedString *)(void *)from;
    BnCTLine *l = [BnCTLine new];
    l->text = [s.string copy];
    if (s.length) {
        l->font = [s attribute:NSFontAttributeName atIndex:0 effectiveRange:NULL];
        l->color = [s attribute:NSForegroundColorAttributeName atIndex:0 effectiveRange:NULL];
        l->from_context = [[s attribute:kCTForegroundColorFromContextAttributeName atIndex:0 effectiveRange:NULL] boolValue];
    }
    return (__bridge_retained void *)l;
}
static void use_font(cairo_t *cr, NSFont *f) {
    if (!f) f = [NSFont systemFontOfSize:13];
    NSFontTraitMask t = [[NSFontManager sharedFontManager] traitsOfFont:f];
    cairo_select_font_face(cr, f.familyName.UTF8String, t & NSItalicFontMask ? CAIRO_FONT_SLANT_ITALIC : CAIRO_FONT_SLANT_NORMAL, t & NSBoldFontMask ? CAIRO_FONT_WEIGHT_BOLD : CAIRO_FONT_WEIGHT_NORMAL);
    cairo_set_font_size(cr, f.pointSize);
}
double CTLineGetTypographicBounds(CTLineRef l, CGFloat *ascent, CGFloat *descent, CGFloat *leading) {
    cairo_t *cr = ((BnCGPath *)[BnCGPath new])->cr;
    BnCGPath *keep = [BnCGPath new];
    cr = keep->cr;
    use_font(cr, LINE(l)->font);
    cairo_font_extents_t f;
    cairo_text_extents_t t;
    cairo_font_extents(cr, &f);
    cairo_text_extents(cr, LINE(l)->text.UTF8String, &t);
    if (ascent) *ascent = f.ascent;
    if (descent) *descent = f.descent;
    if (leading) *leading = 0;
    return t.x_advance;
}
void CGContextSetTextMatrix(CGContextRef c, CGAffineTransform t) { (void)c, (void)t; }
void CGContextSetTextPosition(CGContextRef c, CGFloat x, CGFloat y) { c->pen = CGPointMake(x, y); }
void CGContextSetTextDrawingMode(CGContextRef c, CGTextDrawingMode m) { c->now.text_mode = m; }
void CTLineDraw(CTLineRef l, CGContextRef c) {
    cairo_t *cr = c->cr;
    cairo_new_path(cr);
    cairo_save(cr);
    /* Text stands upright in a y-up space. */
    cairo_translate(cr, c->pen.x, c->pen.y);
    cairo_scale(cr, 1, -1);
    use_font(cr, LINE(l)->font);
    cairo_move_to(cr, 0, 0);
    cairo_text_path(cr, LINE(l)->text.UTF8String);
    cairo_restore(cr);
    CGTextDrawingMode m = c->now.text_mode;
    if (m == kCGTextStroke) CGContextStrokePath(c);
    else if (m == kCGTextFill) CGContextFillPath(c);
    else {
        if (m == kCGTextStrokeClip) CGContextReplacePathWithStrokedPath(c);
        CGContextClip(c);
    }
}

/* ---- layers ---- */

@interface CALayer ()
@property (weak) BnLayeredView *owner;
- (void)changed;
- (void)drawIn:(cairo_t *)cr;
@end

@implementation CALayer {
    NSArray<CALayer *> *_layers;
    CGRect _bounds;
    CGPoint _position, _anchorPoint;
    CATransform3D _transform;
}
@synthesize bounds = _bounds, position = _position, anchorPoint = _anchorPoint, transform = _transform, sublayers = _layers;
+ (instancetype)layer { return [self new]; }
- (instancetype)init {
    if ((self = [super init])) {
        _layers = @[];
        _anchorPoint = CGPointMake(0.5, 0.5);
        _transform = CATransform3DMakeAffineTransform(CGAffineTransformIdentity);
        self.opacity = 1;
        self.contentsScale = 1;
        self.shadowRadius = 3;
    }
    return self;
}
- (void)dealloc {
    CGColorRelease(_backgroundColor);
    CGColorRelease(_borderColor);
    CGColorRelease(_shadowColor);
    CGPathRelease(_shadowPath);
}
- (void)setBackgroundColor:(CGColorRef)c { CFRetain(c); CGColorRelease(_backgroundColor); _backgroundColor = c; [self changed]; }
- (void)setBorderColor:(CGColorRef)c { CFRetain(c); CGColorRelease(_borderColor); _borderColor = c; [self changed]; }
- (void)setShadowColor:(CGColorRef)c { CFRetain(c); CGColorRelease(_shadowColor); _shadowColor = c; [self changed]; }
- (void)setShadowPath:(CGPathRef)p { CFRetain(p); CGPathRelease(_shadowPath); _shadowPath = p; [self changed]; }
- (void)addSublayer:(CALayer *)l { [l removeFromSuperlayer]; _layers = [_layers arrayByAddingObject:l]; l->_superlayer = self; [self changed]; }
- (void)removeFromSuperlayer { CALayer *s = _superlayer; [self changed]; _superlayer = nil; if (s) s->_layers = [s->_layers filteredArrayUsingPredicate:[NSPredicate predicateWithFormat:@"SELF != %@", self]]; }
- (void)setNeedsDisplay { [self changed]; }
- (void)changed {
    CALayer *l = self;
    while (l.superlayer) l = l.superlayer;
    BnLayeredView *v = l.owner;
    [v.window.contentView setNeedsDisplay:YES];
}
- (void)setPosition:(CGPoint)p { _position = p; [self changed]; [_owner performSelector:@selector(layerMoved)]; }
- (void)setAnchorPoint:(CGPoint)p { _anchorPoint = p; [_owner performSelector:@selector(layerMoved)]; }
- (void)setTransform:(CATransform3D)t { _transform = t; [self changed]; [_owner performSelector:@selector(layerMoved)]; }
- (CGRect)bounds { BnLayeredView *v = _owner; return v ? v.bounds : _bounds; }
- (void)setBounds:(CGRect)b { _bounds = b; [self changed]; }
- (CGRect)frame { return CGRectMake(_position.x - _anchorPoint.x * _bounds.size.width, _position.y - _anchorPoint.y * _bounds.size.height, _bounds.size.width, _bounds.size.height); }
- (void)setFrame:(CGRect)f { _bounds.size = f.size; _position = CGPointMake(f.origin.x + _anchorPoint.x * f.size.width, f.origin.y + _anchorPoint.y * f.size.height); [self changed]; }

- (void)outline:(cairo_t *)cr {
    CGRect b = self.bounds;
    double r = MIN(self.cornerRadius, MIN(b.size.width, b.size.height) / 2), x = b.origin.x, y = b.origin.y, w = b.size.width, h = b.size.height;
    if (r <= 0) { cairo_rectangle(cr, x, y, w, h); return; }
    cairo_new_sub_path(cr);
    cairo_arc(cr, x + w - r, y + r, r, -M_PI / 2, 0);
    cairo_arc(cr, x + w - r, y + h - r, r, 0, M_PI / 2);
    cairo_arc(cr, x + r, y + h - r, r, M_PI / 2, M_PI);
    cairo_arc(cr, x + r, y + r, r, M_PI, 3 * M_PI / 2);
    cairo_close_path(cr);
}
- (void)place:(cairo_t *)cr {
    CGRect b = self.bounds;
    cairo_matrix_t m = {_transform.m11, _transform.m12, _transform.m21, _transform.m22, _transform.m41, _transform.m42};
    cairo_translate(cr, _position.x, _position.y);
    cairo_transform(cr, &m);
    cairo_translate(cr, -_anchorPoint.x * b.size.width - b.origin.x, -_anchorPoint.y * b.size.height - b.origin.y);
}
- (BOOL)contentsAreFlipped { return YES; }
- (void)drawContent:(cairo_t *)cr {
    if (![self.delegate respondsToSelector:@selector(drawLayer:inContext:)]) return;
    CGRect b = self.bounds;
    cairo_save(cr);
    cairo_rectangle(cr, b.origin.x, b.origin.y, b.size.width, b.size.height);
    cairo_clip(cr);
    /* Into a group, so that what clears the layer leaves alone what lies below it. */
    cairo_push_group(cr);
    CGContextRef c = context_on(cr);
    /* A plain call, since the runtime would note that only this file knows what a context is. */
    SEL draw = @selector(drawLayer:inContext:);
    void (*f)(id, SEL, CALayer *, CGContextRef);
    f = (__typeof__(f))(void *)[(NSObject *)self.delegate methodForSelector:draw];
    f(self.delegate, draw, self, c);
    context_end(c);
    cairo_pop_group_to_source(cr);
    cairo_paint(cr);
    cairo_restore(cr);
}
- (void)drawInside:(cairo_t *)cr below:(BOOL)below {
    NSArray *all = [_layers sortedArrayUsingDescriptors:@[[[NSSortDescriptor alloc] initWithKey:@"zPosition" ascending:YES]]];
    for (CALayer *l in all) if (!_owner || (l.zPosition < 0) == below) [l drawIn:cr];
}

/* Draws with an alpha and a mask: what was there, then what is there now through both. */
static void through(cairo_t *cr, double alpha, void (^mask)(cairo_t *), void (^draw)(void)) {
    if (alpha >= 1 && !mask) { draw(); return; }
    cairo_surface_t *to = cairo_get_target(cr);
    double ox, oy, x0, y0, x1, y1;
    cairo_surface_get_device_offset(to, &ox, &oy);
    cairo_t *all = cairo_create(to);
    cairo_clip_extents(all, &x0, &y0, &x1, &y1);
    int w = (int)ceil(x1 + ox), h = (int)ceil(y1 + oy);
    cairo_surface_t *copy[2];
    for (int i = 0; i < 2; i++) {
        cairo_surface_flush(to);
        copy[i] = cairo_surface_create_similar(to, CAIRO_CONTENT_COLOR, w, h);
        cairo_surface_set_device_offset(copy[i], 0, 0);
        cairo_t *k = cairo_create(copy[i]);
        cairo_set_source_surface(k, to, ox, oy);
        cairo_paint(k);
        cairo_destroy(k);
        if (i == 0) draw();
    }
    cairo_set_source_surface(all, copy[0], -ox, -oy);
    cairo_paint(all);
    if (mask) {
        cairo_push_group_with_content(all, CAIRO_CONTENT_ALPHA);
        cairo_matrix_t m;
        cairo_get_matrix(cr, &m);
        cairo_set_matrix(all, &m);
        mask(all);
        cairo_identity_matrix(all);
        cairo_pattern_t *p = cairo_pop_group(all);
        cairo_push_group(all);
        cairo_set_source_surface(all, copy[1], -ox, -oy);
        cairo_mask(all, p);
        cairo_pop_group_to_source(all);
        cairo_paint_with_alpha(all, alpha);
        cairo_pattern_destroy(p);
    } else {
        cairo_set_source_surface(all, copy[1], -ox, -oy);
        cairo_paint_with_alpha(all, alpha);
    }
    cairo_destroy(all);
    cairo_surface_destroy(copy[0]);
    cairo_surface_destroy(copy[1]);
}

- (void)drawMask:(cairo_t *)cr {
    if (self.masksToBounds) { cairo_new_path(cr); [self outline:cr]; cairo_set_source_rgba(cr, 0, 0, 0, 1); cairo_fill(cr); }
    if (!self.mask) return;
    if (self.masksToBounds) { cairo_push_group(cr); }
    [self.mask drawIn:cr];
    if (self.masksToBounds) { cairo_pattern_t *p = cairo_pop_group(cr); cairo_set_operator(cr, CAIRO_OPERATOR_IN); cairo_set_source(cr, p); cairo_paint(cr); cairo_pattern_destroy(p); cairo_set_operator(cr, CAIRO_OPERATOR_OVER); }
}
- (void)drawIn:(cairo_t *)cr {
    if (self.hidden || self.opacity <= 0) return;
    cairo_save(cr);
    [self place:cr];
    BOOL masked = self.mask || self.masksToBounds;
    through(cr, self.opacity, masked ? ^(cairo_t *to) { [self drawMask:to]; } : NULL, ^{
        CGFloat k[4];
        color_parts(self.shadowColor, k);
        if (self.shadowOpacity > 0 && k[3] > 0 && self.shadowPath) {
            cairo_matrix_t m;
            cairo_get_matrix(cr, &m);
            double dx = self.shadowOffset.width * m.xx + self.shadowOffset.height * m.xy, dy = self.shadowOffset.width * m.yx + self.shadowOffset.height * m.yy;
            paint_shadow(cr, k, self.shadowOpacity, self.shadowRadius * sqrt(fabs(m.xx * m.yy - m.xy * m.yx)), dx, dy, ^(cairo_t *to) { cairo_new_path(to); add_path(to, self.shadowPath); cairo_fill(to); });
        }
        color_parts(self.backgroundColor, k);
        if (k[3] > 0) { cairo_new_path(cr); [self outline:cr]; source(cr, k); cairo_fill(cr); }
        [self drawContent:cr];
        [self drawInside:cr below:YES];
        color_parts(self.borderColor, k);
        if (self.borderWidth > 0 && k[3] > 0) {
            /* The border lies inside the bounds. */
            CGRect b = self.bounds;
            CGFloat r = self.cornerRadius, t = self.borderWidth;
            cairo_new_path(cr);
            [self outline:cr];
            CGRect was = _bounds;
            self->_bounds = CGRectInset(b, t, t);
            self->_cornerRadius = MAX(r - t, 0);
            [self outline:cr];
            self->_bounds = was;
            self->_cornerRadius = r;
            source(cr, k);
            cairo_set_fill_rule(cr, CAIRO_FILL_RULE_EVEN_ODD);
            cairo_fill(cr);
            cairo_set_fill_rule(cr, CAIRO_FILL_RULE_WINDING);
        }
    });
    cairo_restore(cr);
}
@end

@implementation CAShapeLayer
- (instancetype)init {
    if ((self = [super init])) {
        self.fillColor = CGColorCreateSRGB(0, 0, 0, 1);
        CGColorRelease(self.fillColor);
        self.lineWidth = 1;
        self.fillRule = kCAFillRuleNonZero;
    }
    return self;
}
- (void)dealloc { CGPathRelease(_path); CGColorRelease(_fillColor); CGColorRelease(_strokeColor); }
- (void)setPath:(CGPathRef)p { CFRetain(p); CGPathRelease(_path); _path = p; [self changed]; }
- (void)setFillColor:(CGColorRef)c { CFRetain(c); CGColorRelease(_fillColor); _fillColor = c; [self changed]; }
- (void)setStrokeColor:(CGColorRef)c { CFRetain(c); CGColorRelease(_strokeColor); _strokeColor = c; [self changed]; }
- (BOOL)contentsAreFlipped { return YES; }
- (void)drawContent:(cairo_t *)cr {
    CGFloat k[4];
    if (!self.path) return;
    cairo_save(cr);
    cairo_new_path(cr);
    add_path(cr, self.path);
    color_parts(self.fillColor, k);
    source(cr, k);
    cairo_set_fill_rule(cr, [self.fillRule isEqual:kCAFillRuleEvenOdd] ? CAIRO_FILL_RULE_EVEN_ODD : CAIRO_FILL_RULE_WINDING);
    if (k[3] > 0) cairo_fill_preserve(cr);
    color_parts(self.strokeColor, k);
    source(cr, k);
    cairo_set_line_width(cr, self.lineWidth);
    cairo_set_line_cap(cr, [self.lineCap isEqual:kCALineCapRound] ? CAIRO_LINE_CAP_ROUND : CAIRO_LINE_CAP_BUTT);
    double dash[8];
    int n = 0;
    for (NSNumber *d in self.lineDashPattern) if (n < 8) dash[n++] = d.doubleValue;
    cairo_set_dash(cr, dash, n, 0);
    if (k[3] > 0) cairo_stroke(cr);
    cairo_restore(cr);
}
@end

@implementation CAGradientLayer
- (instancetype)init {
    if ((self = [super init])) {
        self.type = kCAGradientLayerAxial;
        self.startPoint = CGPointMake(0.5, 0);
        self.endPoint = CGPointMake(0.5, 1);
    }
    return self;
}
static void mix(NSArray *colors, NSArray<NSNumber *> *at, double t, CGFloat out[4]) {
    NSUInteger i = 0;
    while (i < at.count && at[i].doubleValue < t) i++;
    CGFloat a[4], b[4];
    color_parts((__bridge CGColorRef)colors[i == 0 ? 0 : i - 1], a);
    color_parts((__bridge CGColorRef)colors[MIN(i, at.count - 1)], b);
    double lo = at[i == 0 ? 0 : i - 1].doubleValue, hi = at[MIN(i, at.count - 1)].doubleValue, k = hi > lo ? (t - lo) / (hi - lo) : 0;
    for (int j = 0; j < 4; j++) out[j] = a[j] + (b[j] - a[j]) * k;
}
- (BOOL)contentsAreFlipped { return YES; }
- (void)drawContent:(cairo_t *)cr {
    CGRect b = self.bounds;
    double w = b.size.width, h = b.size.height;
    CGPoint s = self.startPoint, e = self.endPoint;
    if (!self.colors.count) return;
    cairo_save(cr);
    cairo_rectangle(cr, b.origin.x, b.origin.y, w, h);
    cairo_clip(cr);
    cairo_translate(cr, b.origin.x, b.origin.y);
    if ([self.type isEqual:kCAGradientLayerConic]) {
        double from = atan2((e.y - s.y) * h, (e.x - s.x) * w), far = hypot(w, h) * 2;
        cairo_set_antialias(cr, CAIRO_ANTIALIAS_NONE);
        for (int i = 0; i < 720; i++) {
            CGFloat k[4];
            mix(self.colors, self.locations, (i + 0.5) / 720, k);
            source(cr, k);
            cairo_move_to(cr, s.x * w, s.y * h);
            cairo_arc(cr, s.x * w, s.y * h, far, from + i * M_PI / 360, from + (i + 1.02) * M_PI / 360);
            cairo_fill(cr);
        }
        cairo_restore(cr);
        return;
    }
    cairo_pattern_t *p;
    if ([self.type isEqual:kCAGradientLayerRadial]) {
        cairo_translate(cr, s.x * w, s.y * h);
        cairo_scale(cr, fabs(e.x - s.x) * w, fabs(e.y - s.y) * h);
        p = cairo_pattern_create_radial(0, 0, 0, 0, 0, 1);
    } else {
        p = cairo_pattern_create_linear(s.x * w, s.y * h, e.x * w, e.y * h);
    }
    for (NSUInteger i = 0; i < self.colors.count; i++) {
        CGFloat k[4];
        color_parts((__bridge CGColorRef)self.colors[i], k);
        cairo_pattern_add_color_stop_rgba(p, self.locations[i].doubleValue, k[0], k[1], k[2], k[3]);
    }
    cairo_set_source(cr, p);
    cairo_paint(cr);
    cairo_pattern_destroy(p);
    cairo_restore(cr);
}
@end

@implementation CATransaction
+ (void)begin {}
+ (void)commit {}
+ (void)setDisableActions:(BOOL)off { (void)off; }
@end

static BnSettings settings; /* see bn_gnustep_settings */
BOOL bn_gnustep_logs_out;

/* ---- views ---- */

@interface NSView (BnPrivate)
- (void)unlockFocusNeedsFlush:(BOOL)flush;
- (void)_rebuildCoordinates;
- (void)_invalidateCoordinates;
- (void)_lockFocusInContext:(NSGraphicsContext *)c inRect:(NSRect)r;
- (NSAffineTransform *)_matrixToWindow;
@end

/* GNUstep's Cairo context for the view that has the focus, in window coordinates. */
static cairo_t *window_cairo(NSGraphicsContext *c) {
    Ivar state = class_getInstanceVariable([c class], "gstate");
    id g = state ? object_getIvar(c, state) : nil;
    Ivar ct = g ? class_getInstanceVariable([g class], "_ct") : NULL;
    return ct ? *(cairo_t **)((char *)(__bridge void *)g + ivar_getOffset(ct)) : NULL;
}

@implementation BnLayeredView
@synthesize wantsLayer = _wantsLayer, layerUsesCoreImageFilters = _layerUsesCoreImageFilters;
- (CALayer *)layer {
    if (!_layer) {
        _layer = [CALayer layer];
        _layer.owner = self;
        _layer.anchorPoint = CGPointMake(0, 0);
        _layer.position = self.frame.origin;
    }
    return _layer;
}
- (void)layerMoved {
    if (!_layer) return;
    CGPoint a = _layer.anchorPoint, p = _layer.position;
    CATransform3D t = _layer.transform;
    NSRect f = self.frame;
    BOOL plain = t.m11 == 1 && t.m12 == 0 && t.m21 == 0 && t.m22 == 1 && t.m41 == 0 && t.m42 == 0;
    if (plain && !_frameMatrix) return;
    NSAffineTransform *m = [NSAffineTransform transform], *k = [NSAffineTransform transform];
    [m translateXBy:p.x - f.origin.x yBy:p.y - f.origin.y];
    k.transformStruct = (NSAffineTransformStruct){t.m11, t.m12, t.m21, t.m22, t.m41, t.m42};
    [m prependTransform:k];
    [m translateXBy:-a.x * f.size.width yBy:-a.y * f.size.height];
    _frameMatrix = m;
    [self _invalidateCoordinates];
}
- (void)setFrame:(NSRect)f { [super setFrame:f]; [self layerMoved]; }
- (CGFloat)alphaValue { return self.layer.opacity; }
- (void)setAlphaValue:(CGFloat)a { self.layer.opacity = (float)a; [self.window.contentView setNeedsDisplay:YES]; }
/* Views here may reach over their parents, as they do on a Mac. */
- (void)_rebuildCoordinates {
    BOOL done = _coordinates_valid;
    [super _rebuildCoordinates];
    if (done && _coordinates_valid) return;
    NSView *up = self.superview;
    if ([up isKindOfClass:[BnLayeredView class]]) _visibleRect = [self convertRect:((BnLayeredView *)up)->_visibleRect fromView:up];
    else if (up) _visibleRect = [self convertRect:[up visibleRect] fromView:up];
    else _visibleRect = _bounds;
}
- (NSRect)_geometricVisibleRect { [self _rebuildCoordinates]; return _visibleRect; }
- (BOOL)isOpaque { return NO; }
- (NSAppearance *)effectiveAppearance { return [NSAppearance appearanceNamed:settings.dark ? NSAppearanceNameDarkAqua : NSAppearanceNameAqua]; }
- (void)setNeedsDisplayInRect:(NSRect)r {
    NSView *top = self.window.contentView;
    if (top == self || !top) [super setNeedsDisplayInRect:r]; else [top setNeedsDisplay:YES];
}

- (cairo_t *)cairoIn:(NSGraphicsContext *)c {
    cairo_t *base = window_cairo(c);
    if (!base) return NULL;
    cairo_t *cr = cairo_create(cairo_get_target(base));
    cairo_matrix_t m;
    cairo_get_matrix(base, &m);
    cairo_set_matrix(cr, &m);
    for (NSView *v = self.superview; v; v = v.superview) {
        if ([v isKindOfClass:[BnLayeredView class]]) continue;
        NSRect r = [v convertRect:v.bounds toView:nil];
        cairo_rectangle(cr, r.origin.x, r.origin.y, r.size.width, r.size.height);
        cairo_clip(cr);
    }
    NSAffineTransformStruct t = [self _matrixToWindow].transformStruct;
    cairo_matrix_t k = {t.m11, t.m12, t.m21, t.m22, t.tX, t.tY};
    cairo_transform(cr, &k);
    cairo_get_matrix(cr, &focus);
    return cr;
}

- (void)displayRectIgnoringOpacity:(NSRect)r inContext:(NSGraphicsContext *)c {
    (void)r;
    if (![self canDraw]) return;
    _invalidRect = NSZeroRect;
    [super setNeedsDisplay:NO];
    if (!c) c = self.window.graphicsContext;
    BOOL top = self.window.contentView == self;
    if (top) [self.window disableFlushWindow];
    NSRect seen = [self _geometricVisibleRect];
    if (!NSIsEmptyRect(seen) && self.layer.opacity > 0) {
        void (^layers)(BOOL) = ^(BOOL below) {
            [self _lockFocusInContext:c inRect:seen];
            cairo_t *cr = [self cairoIn:c];
            if (cr) {
                if (top && below) { cairo_set_source_rgb(cr, 0.93, 0.93, 0.93); cairo_paint(cr); }
                if (below) {
                    CGFloat k[4];
                    color_parts(self.layer.backgroundColor, k);
                    if (k[3] > 0) { [self.layer outline:cr]; source(cr, k); cairo_fill(cr); }
                }
                [self.layer drawInside:cr below:below];
                cairo_surface_flush(cairo_get_target(cr));
                cairo_destroy(cr);
            }
            [self unlockFocusNeedsFlush:YES];
        };
        cairo_t *cr = [self cairoIn:c];
        BOOL masked = self.layer.mask || self.layer.masksToBounds;
        through(cr, self.layer.opacity, masked ? ^(cairo_t *to) { [self.layer drawMask:to]; } : NULL, ^{
            layers(YES);
            /* Not those that are far away, which in a long list are nearly all. */
            NSView *page = self.window.contentView;
            NSRect near = NSInsetRect([self convertRect:page.bounds fromView:page], -1000, -1000);
            for (NSView *v in [self.subviews copy]) if (!v.isHidden && NSIntersectsRect(near, NSInsetRect(v.frame, -1, -1))) [v displayRectIgnoringOpacity:v.bounds inContext:c];
            layers(NO);
        });
        cairo_destroy(cr);
    }
    if (top) { [self.window enableFlushWindow]; [self.window flushWindowIfNeeded]; }
}
@end

void bn_gnustep_with_context(CGContextRef c, void (^draw)(void)) {
    /* GNUstep draws with its own context: it gets what was changed since the view began. */
    cairo_matrix_t now, back = focus;
    cairo_get_matrix(c->cr, &now);
    if (cairo_matrix_invert(&back) != CAIRO_STATUS_SUCCESS) return;
    /* now = change * start */
    cairo_matrix_multiply(&now, &now, &back);
    [NSGraphicsContext saveGraphicsState];
    NSAffineTransform *t = [NSAffineTransform transform];
    t.transformStruct = (NSAffineTransformStruct){now.xx, now.yx, now.xy, now.yy, now.x0, now.y0};
    [t concat];
    cairo_surface_flush(cairo_get_target(c->cr));
    draw();
    cairo_surface_mark_dirty(cairo_get_target(c->cr));
    [NSGraphicsContext restoreGraphicsState];
}

@implementation NSFont (BnGNUstep)
+ (NSFont *)systemFontOfSize:(CGFloat)size weight:(CGFloat)weight { return weight >= 0.23 ? [NSFont boldSystemFontOfSize:size] : [NSFont systemFontOfSize:size]; }
+ (NSFont *)monospacedSystemFontOfSize:(CGFloat)size weight:(CGFloat)weight {
    NSFont *f = [NSFont userFixedPitchFontOfSize:size];
    return weight >= 0.23 ? [[NSFontManager sharedFontManager] convertFont:f toHaveTrait:NSBoldFontMask] : f;
}
@end

@implementation NSAttributedString (BnGNUstep)
- (void)enumerateAttribute:(NSString *)name inRange:(NSRange)range options:(NSUInteger)o usingBlock:(void (^)(id, NSRange, BOOL *))block {
    (void)o;
    BOOL stop = NO;
    for (NSUInteger at = range.location; at < NSMaxRange(range) && !stop;) {
        NSRange r;
        id v = [self attribute:name atIndex:at longestEffectiveRange:&r inRange:range];
        block(v, r, &stop);
        at = NSMaxRange(r);
    }
}
- (void)enumerateAttributesInRange:(NSRange)range options:(NSUInteger)o usingBlock:(void (^)(NSDictionary *, NSRange, BOOL *))block {
    (void)o;
    BOOL stop = NO;
    for (NSUInteger at = range.location; at < NSMaxRange(range) && !stop;) {
        NSRange r;
        NSDictionary *a = [self attributesAtIndex:at longestEffectiveRange:&r inRange:range];
        block(a, r, &stop);
        at = NSMaxRange(r);
    }
}
@end

NSMutableArray<NSString *> *bn_heard;
void NSAccessibilityPostNotificationWithUserInfo(id element, NSString *name, NSDictionary *info) {
    (void)element;
    if (info[NSAccessibilityAnnouncementKey]) [bn_heard addObject:info[NSAccessibilityAnnouncementKey]];
    fprintf(stderr, "%s: %s\n", name.UTF8String, [info description].UTF8String);
}

@implementation NSView (BnGNUstep)
- (BOOL)isAccessibilitySelectorAllowed:(SEL)s { return [self respondsToSelector:s]; }
- (NSArray *)accessibilityChildren { return self.subviews; }
- (BOOL)isAccessibilityElement { return NO; }
- (void)viewWillDraw {}
- (void)viewDidChangeBackingProperties {}
- (void)viewDidChangeEffectiveAppearance {}
- (NSRect)alignmentRectForFrame:(NSRect)f { return f; }
- (NSRect)frameForAlignmentRect:(NSRect)f { return f; }
@end

@implementation NSWindow (BnGNUstep)
- (NSPoint)convertPointFromScreen:(NSPoint)p { return [self convertScreenToBase:p]; }
- (void)performWindowDragWithEvent:(NSEvent *)e { (void)e; }
- (BOOL)inLiveResize { return NO; }
@end

NSString *const NSWorkspaceAccessibilityDisplayOptionsDidChangeNotification = @"NSWorkspaceAccessibilityDisplayOptionsDidChangeNotification";

void bn_gnustep_settings(BnSettings s) {
    BnSettings was = settings;
    settings = s;
    if (was.dark != s.dark) for (NSWindow *w in NSApp.windows) [w.contentView viewDidChangeEffectiveAppearance];
    if (was.contrast != s.contrast || was.still != s.still) [NSWorkspace.sharedWorkspace.notificationCenter postNotificationName:NSWorkspaceAccessibilityDisplayOptionsDidChangeNotification object:nil];
}

@implementation NSWorkspace (BnGNUstep)
- (BOOL)accessibilityDisplayShouldReduceMotion { return settings.still; }
- (BOOL)accessibilityDisplayShouldIncreaseContrast { return settings.contrast; }
@end

@implementation NSAppearance (BnGNUstep)
- (void)performAsCurrentDrawingAppearance:(void (^)(void))draw {
    NSAppearance *was = NSAppearance.currentAppearance;
    NSAppearance.currentAppearance = self;
    draw();
    NSAppearance.currentAppearance = was;
}
@end

@implementation NSTextView (BnGNUstep)
/* Kept, and of no effect. */
static const char quotes_key, dashes_key, replacement_key;
- (BOOL)automaticQuoteSubstitutionEnabled { return [objc_getAssociatedObject(self, &quotes_key) boolValue]; }
- (void)setAutomaticQuoteSubstitutionEnabled:(BOOL)on { objc_setAssociatedObject(self, &quotes_key, @(on), OBJC_ASSOCIATION_RETAIN); }
- (BOOL)automaticDashSubstitutionEnabled { return [objc_getAssociatedObject(self, &dashes_key) boolValue]; }
- (void)setAutomaticDashSubstitutionEnabled:(BOOL)on { objc_setAssociatedObject(self, &dashes_key, @(on), OBJC_ASSOCIATION_RETAIN); }
- (BOOL)automaticTextReplacementEnabled { return [objc_getAssociatedObject(self, &replacement_key) boolValue]; }
- (void)setAutomaticTextReplacementEnabled:(BOOL)on { objc_setAssociatedObject(self, &replacement_key, @(on), OBJC_ASSOCIATION_RETAIN); }
- (NSUInteger)characterIndexForInsertionAtPoint:(NSPoint)p {
    NSPoint from = self.textContainerOrigin;
    CGFloat part = 0;
    NSUInteger g = [self.layoutManager glyphIndexForPoint:NSMakePoint(p.x - from.x, p.y - from.y) inTextContainer:self.textContainer fractionOfDistanceThroughGlyph:&part];
    return MIN([self.layoutManager characterIndexForGlyphAtIndex:g] + (part > 0.5), self.string.length);
}
- (void)insertText:(id)s replacementRange:(NSRange)r {
    if (self.hasMarkedText) { r = self.markedRange; [self forgetMarked]; }
    if (r.location != NSNotFound) self.selectedRange = r;
    [self insertText:s];
}
/* It has these only as names. Like AppKit's they tell nobody of what they change. */
static const char marked_key;
- (void)forgetMarked { objc_setAssociatedObject(self, &marked_key, nil, OBJC_ASSOCIATION_RETAIN); }
- (NSRange)markedRange { NSValue *r = objc_getAssociatedObject(self, &marked_key); return r ? r.rangeValue : NSMakeRange(NSNotFound, 0); }
- (BOOL)hasMarkedText { return objc_getAssociatedObject(self, &marked_key) != nil; }
- (void)unmarkText { [self forgetMarked]; }
- (void)setMarkedText:(id)s selectedRange:(NSRange)part {
    NSString *t = [s isKindOfClass:[NSAttributedString class]] ? [(NSAttributedString *)s string] : s;
    NSRange at = self.hasMarkedText ? self.markedRange : self.selectedRange;
    if (![self shouldChangeTextInRange:at replacementString:t]) return;
    [self.textStorage replaceCharactersInRange:at withString:t];
    objc_setAssociatedObject(self, &marked_key, t.length ? [NSValue valueWithRange:NSMakeRange(at.location, t.length)] : nil, OBJC_ASSOCIATION_RETAIN);
    self.selectedRange = NSMakeRange(at.location + part.location, part.length);
}
@end

@implementation NSTextContainer (BnGNUstep)
- (instancetype)initWithSize:(NSSize)s { return [self initWithContainerSize:s]; }
- (NSSize)size { return self.containerSize; }
- (void)setSize:(NSSize)s { self.containerSize = s; }
@end

@implementation NSColorSpace (BnGNUstep)
+ (NSColorSpace *)sRGBColorSpace { return [NSColorSpace genericRGBColorSpace]; }
@end

@implementation NSColor (BnGNUstep)
+ (NSColor *)placeholderTextColor { return [NSColor grayColor]; }
@end

@implementation NSApplication (BnGNUstep)
- (BOOL)setActivationPolicy:(NSApplicationActivationPolicy)p { (void)p; return YES; }
- (NSUserInterfaceLayoutDirection)userInterfaceLayoutDirection { return settings.rtl ? NSUserInterfaceLayoutDirectionRightToLeft : NSUserInterfaceLayoutDirectionLeftToRight; }
@end

@implementation NSEvent (BnGNUstep)
- (CGFloat)scrollingDeltaX { return self.deltaX; }
- (CGFloat)scrollingDeltaY { return self.deltaY; }
- (BOOL)hasPreciseScrollingDeltas { return NO; }
@end
