// Ported from nsh crates/nsh-platform-macos/src/canvas.rs and nsh-platform-apple/src/canvas_colors.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
/* Replays a drawing with Core Graphics, and reads images. The operations are listed in
 * native/wire.blood. A canvas adds each piece of its path with the transform of that moment, so the
 * path is kept in the space of the view; strokes are drawn in the space of the transform, which
 * also bends the line. */
#import "appkit_host.h"
#include <math.h>

/* ---- images ---- */

@interface BNImage : NSObject {
@public
    CGImageRef image;
    NSDate *changed;
}
@end
@implementation BNImage
- (void)dealloc { CGImageRelease(image); }
@end

/* The bytes of an address such as "data:image/png;base64,iVBO...". */
static NSData *data_in(NSString *uri) {
    NSRange comma = [uri rangeOfString:@","];
    if (comma.location == NSNotFound) return nil;
    NSString *rest = [uri substringFromIndex:NSMaxRange(comma)];
    if ([[uri substringToIndex:comma.location].lowercaseString hasSuffix:@";base64"]) return [[NSData alloc] initWithBase64EncodedString:rest options:NSDataBase64DecodingIgnoreUnknownCharacters];
    return [rest.stringByRemovingPercentEncoding dataUsingEncoding:NSUTF8StringEncoding];
}

static NSCache<NSString *, BNImage *> *known;

void bn_forget_images(void) { [known removeAllObjects]; }

CGImageRef bn_load_image(NSString *uri) {
    if (!known) { known = [NSCache new]; known.countLimit = 256; }
    BOOL inside = [uri.lowercaseString hasPrefix:@"data:"];
    NSDate *changed = inside ? NSDate.distantPast : [[NSFileManager defaultManager] attributesOfItemAtPath:uri error:NULL].fileModificationDate;
    if (!changed) return NULL;
    BNImage *i = [known objectForKey:uri];
    if (i && [i->changed isEqualToDate:changed]) return i->image;
    i = [BNImage new];
    i->changed = changed;
    NSData *bytes = inside ? data_in(uri) : [NSData dataWithContentsOfFile:uri];
    NSImage *from = bytes.length ? [[NSImage alloc] initWithData:bytes] : nil;
#ifndef GNUSTEP
    /* AppKit would pick the picture for the screen; sizes here are those of the largest one. */
    NSBitmapImageRep *best = nil;
    for (NSImageRep *r in from.representations) {
        if ([r isKindOfClass:[NSBitmapImageRep class]] && r.pixelsWide > best.pixelsWide) best = (NSBitmapImageRep *)r;
    }
    i->image = CGImageRetain(best ? best.CGImage : [from CGImageForProposedRect:NULL context:nil hints:nil]);
#else
    i->image = [from CGImageForProposedRect:NULL context:nil hints:nil];
#endif
    [known setObject:i forKey:uri];
    return i->image;
}

/* ---- paints ---- */

typedef struct { uint8_t kind; float at[6]; uint32_t color; uint16_t n; BnStop *stops; } Paint;

static Paint read_paint(BnIn *in) {
    Paint p = {.kind = bn_u8(in)};
    int parts = p.kind == 1 ? 4 : p.kind == 2 ? 6 : p.kind == 3 ? 3 : 0;
    for (int i = 0; i < parts; i++) p.at[i] = bn_f32(in);
    if (parts) p.stops = bn_stops(in, &p.n); else p.color = bn_u32(in);
    return p;
}

static uint32_t color_at(const Paint *p, float t) {
    const BnStop *s = p->stops;
    if (!p->n) return 0;
    if (t <= s[0].at) return s[0].color;
    for (int i = 1; i < p->n; i++) {
        if (t <= s[i].at) return bn_mix_color(s[i - 1].color, s[i].color, s[i].at > s[i - 1].at ? (t - s[i - 1].at) / (s[i].at - s[i - 1].at) : 1);
    }
    return s[p->n - 1].color;
}

static void set_fill(CGContextRef c, uint32_t color) {
    CGColorRef k = bn_color(color);
    CGContextSetFillColorWithColor(c, k);
    CGColorRelease(k);
}

/* Fills the clip with a gradient. */
static void draw_gradient(CGContextRef c, const Paint *p) {
    if (!p->n) return;
    if (p->kind == 3) {
        enum { WEDGES = 360 };
        CGRect in = CGContextGetClipBoundingBox(c);
        if (NSIsEmptyRect(in)) return;
        double far = hypot(fmax(fabs(NSMinX(in) - p->at[1]), fabs(NSMaxX(in) - p->at[1])), fmax(fabs(NSMinY(in) - p->at[2]), fabs(NSMaxY(in) - p->at[2]))) + 1;
        /* Soft edges side by side would let through what is below. */
        CGContextSetShouldAntialias(c, false);
        for (int i = 0; i < WEDGES; i++) {
            CGMutablePathRef w = CGPathCreateMutable();
            double a = p->at[0] + 2 * M_PI * i / WEDGES;
            CGPathMoveToPoint(w, NULL, p->at[1], p->at[2]);
            CGPathAddArc(w, NULL, p->at[1], p->at[2], far, a, a + 2 * M_PI / WEDGES, false);
            CGPathCloseSubpath(w);
            CGContextAddPath(c, w);
            CGPathRelease(w);
            set_fill(c, color_at(p, (i + 0.5f) / WEDGES));
            CGContextFillPath(c);
        }
        return;
    }
    CGFloat *parts = malloc(sizeof(CGFloat) * 5 * p->n), *at = parts + 4 * p->n;
    for (int i = 0; i < p->n; i++) {
        for (int k = 0; k < 4; k++) parts[i * 4 + k] = ((p->stops[i].color >> (24 - 8 * k)) & 0xff) / 255.0;
        at[i] = fmin(1, fmax(i ? at[i - 1] : 0, p->stops[i].at)); /* in order, from 0 to 1 */
    }
    CGColorSpaceRef space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGGradientRef g = CGGradientCreateWithColorComponents(space, parts, at, p->n);
    CGGradientDrawingOptions on = kCGGradientDrawsBeforeStartLocation | kCGGradientDrawsAfterEndLocation;
    if (p->kind == 1) CGContextDrawLinearGradient(c, g, CGPointMake(p->at[0], p->at[1]), CGPointMake(p->at[2], p->at[3]), on);
    else CGContextDrawRadialGradient(c, g, CGPointMake(p->at[0], p->at[1]), p->at[2], CGPointMake(p->at[3], p->at[4]), p->at[5], on);
    CGGradientRelease(g);
    CGColorSpaceRelease(space);
    free(parts);
}

/* ---- the state ---- */

typedef struct {
    CGAffineTransform m;
    BnIn fill, stroke; /* where their paints are in the drawing, or nowhere */
    double alpha, line, miter, dash_from;
    CGLineCap cap;
    CGLineJoin join;
    CGBlendMode blend;
    uint16_t dashes;
    BnIn dash;
    float shadow_x, shadow_y, shadow_blur;
    uint32_t shadow;
    BnTextStyle font;
    uint8_t align, base;
} State;

typedef struct {
    CGContextRef c;
    double down; /* 1, or -1 where the context counts upwards */
    CGMutablePathRef path;
    State now;
    uint32_t ink;
} Canvas;

static Paint paint_of(const Canvas *v, BOOL stroke) {
    BnIn at = stroke ? v->now.stroke : v->now.fill;
    return at.p ? read_paint(&at) : (Paint){.color = v->ink};
}

static BOOL shadowed(const State *s) { return s->shadow & 0xff && (s->shadow_blur > 0 || s->shadow_x != 0 || s->shadow_y != 0); }

/* Whether a transform leaves nothing to be seen: it makes everything flat, or far too large. */
static BOOL flat(const State *s) {
    const CGAffineTransform *m = &s->m;
    double most = fmax(hypot(m->a, m->b), hypot(m->c, m->d));
    return !(fabs(m->a * m->d - m->b * m->c) >= 1e-12 && most <= 1e6 && fabs(m->tx) <= 1e12 && fabs(m->ty) <= 1e12);
}

static void composite(const Canvas *v) {
    const State *s = &v->now;
    CGContextSetAlpha(v->c, s->alpha);
    CGContextSetBlendMode(v->c, s->blend);
    if (!shadowed(s)) return;
    /* No transform reaches a shadow: its offset is in the space the layer's context began with. */
    CGColorRef k = bn_color(s->shadow);
    CGContextSetShadowWithColor(v->c, CGSizeMake(s->shadow_x, s->shadow_y * v->down), s->shadow_blur, k);
    CGColorRelease(k);
}

static void add_length(void *to, const CGPathElement *e) {
    static const int counts[] = {[kCGPathElementMoveToPoint] = 1, [kCGPathElementAddLineToPoint] = 1, [kCGPathElementAddQuadCurveToPoint] = 2, [kCGPathElementAddCurveToPoint] = 3, [kCGPathElementCloseSubpath] = 0};
    CGFloat *l = to; /* the length so far, and the last point */
    for (int i = 0; i < counts[e->type]; i++) {
        CGPoint p = e->points[i];
        if (e->type != kCGPathElementMoveToPoint) l[0] += hypot(p.x - l[1], p.y - l[2]);
        l[1] = p.x;
        l[2] = p.y;
    }
}

static double length_of(CGPathRef path) {
    CGFloat l[3] = {0, 0, 0};
    CGPathApply(path, l, add_length);
    return l[0];
}

static void set_line(const Canvas *v, double length) {
    const State *s = &v->now;
    CGContextSetLineWidth(v->c, s->line);
    CGContextSetLineCap(v->c, s->cap);
    CGContextSetLineJoin(v->c, s->join);
    CGContextSetMiterLimit(v->c, s->miter);
    if (!s->dashes) return;
    BnIn in = s->dash;
    CGFloat *d = malloc(sizeof(CGFloat) * s->dashes), sum = 0;
    for (int i = 0; i < s->dashes; i++) { d[i] = fmax(bn_f32(&in), 0); sum += d[i]; }
    /* More dashes than anybody can see would only take time and memory. */
    if (sum > 0 && length / sum * s->dashes < 1e5) CGContextSetLineDash(v->c, s->dash_from, d, s->dashes);
    free(d);
}

/* Fills or strokes `path`, which is in the space of the view. */
static void draw_path(const Canvas *v, CGPathRef path, BOOL stroke, BOOL even_odd) {
    CGContextRef c = v->c;
    if (flat(&v->now) || CGPathIsEmpty(path) || (stroke && v->now.line <= 0)) return;
    Paint p = paint_of(v, stroke);
    CGContextSaveGState(c);
    composite(v);
    /* A gradient is drawn through a clip, which would cut its shadow off. */
    BOOL layered = p.kind && shadowed(&v->now);
    if (layered) CGContextBeginTransparencyLayer(c, NULL);
    if (stroke) {
        CGAffineTransform back = CGAffineTransformInvert(v->now.m);
        CGPathRef own = CGPathCreateCopyByTransformingPath(path, &back);
        CGContextConcatCTM(c, v->now.m);
        CGContextAddPath(c, own);
        set_line(v, length_of(own));
        CGPathRelease(own);
        if (p.kind) {
            CGContextReplacePathWithStrokedPath(c);
            CGContextClip(c);
            draw_gradient(c, &p);
        } else {
            CGColorRef k = bn_color(p.color);
            CGContextSetStrokeColorWithColor(c, k);
            CGColorRelease(k);
            CGContextStrokePath(c);
        }
    } else {
        CGContextAddPath(c, path);
        if (p.kind) {
            if (even_odd) CGContextEOClip(c); else CGContextClip(c);
            CGContextConcatCTM(c, v->now.m);
            draw_gradient(c, &p);
        } else {
            set_fill(c, p.color);
            if (even_odd) CGContextEOFillPath(c); else CGContextFillPath(c);
        }
    }
    if (layered) CGContextEndTransparencyLayer(c);
    CGContextRestoreGState(c);
    free(p.stops);
}

static CGRect read_rect(BnIn *in) {
    float x = bn_f32(in), y = bn_f32(in), w = bn_f32(in), h = bn_f32(in);
    return CGRectMake(x, y, w, h);
}

/* ---- text and images ---- */

static void draw_text(const Canvas *v, BnIn *in) {
    const State *s = &v->now;
    float x = bn_f32(in), y = bn_f32(in), most = bn_f32(in);
    BOOL stroke = bn_u8(in) != 0, inside = NO;
    NSString *t = bn_cased(bn_string(bn_str(in)), s->font.text_case, &inside);
    /* Letters of this size cover any screen, if they can be drawn at all. */
    if (!t.length || flat(s) || s->font.size * fmax(hypot(s->m.a, s->m.b), hypot(s->m.c, s->m.d)) > 5000) return;
    NSDictionary *a = @{(id)kCTFontAttributeName: bn_font(s->font), (id)kCTKernAttributeName: @(s->font.spacing), (id)kCTForegroundColorFromContextAttributeName: @(YES)};
    NSAttributedString *styled = [[NSAttributedString alloc] initWithString:t attributes:a];
    CTLineRef line = CTLineCreateWithAttributedString((__bridge CFAttributedStringRef)styled);
    CGFloat up = 0, down = 0;
    double w = CTLineGetTypographicBounds(line, &up, &down, NULL);
    double squeeze = most > 0 && w > most ? most / w : 1;
    double dx = s->align == 1 ? -w / 2 : s->align == 2 ? -w : 0;
    double dy = s->base == 1 ? up : s->base == 2 ? (up - down) / 2 : s->base == 3 ? -down : 0;
    CGContextRef c = v->c;
    Paint p = paint_of(v, stroke);
    CGContextSaveGState(c);
    composite(v);
    BOOL layered = p.kind && shadowed(s);
    if (layered) CGContextBeginTransparencyLayer(c, NULL);
    CGContextConcatCTM(c, s->m);
    CGContextTranslateCTM(c, x, y + dy);
    CGContextScaleCTM(c, squeeze, -1); /* Core Text draws upwards */
    CGContextSetTextMatrix(c, CGAffineTransformIdentity);
    CGContextSetTextPosition(c, dx, 0);
    if (stroke) set_line(v, w);
    if (p.kind) {
        /* The letters become the clip, then the gradient fills it in its own space. */
        CGContextSetTextDrawingMode(c, stroke ? kCGTextStrokeClip : kCGTextClip);
        CTLineDraw(line, c);
        CGContextScaleCTM(c, 1 / squeeze, -1);
        CGContextTranslateCTM(c, -x, -(y + dy));
        draw_gradient(c, &p);
    } else {
        CGColorRef k = bn_color(p.color);
        CGContextSetTextDrawingMode(c, stroke ? kCGTextStroke : kCGTextFill);
        if (stroke) CGContextSetStrokeColorWithColor(c, k); else CGContextSetFillColorWithColor(c, k);
        CTLineDraw(line, c);
        CGColorRelease(k);
    }
    if (layered) CGContextEndTransparencyLayer(c);
    CGContextRestoreGState(c);
    CFRelease(line);
    free(p.stops);
}

static void draw_image(const Canvas *v, BnIn *in) {
    CGRect src = read_rect(in), dst = read_rect(in);
    CGImageRef i = bn_load_image(bn_string(bn_str(in)));
    if (!i || flat(&v->now)) return;
    double w = (double)CGImageGetWidth(i), h = (double)CGImageGetHeight(i);
    if (src.size.width <= 0 || src.size.height <= 0) src = CGRectMake(0, 0, w, h);
    double sx = dst.size.width / src.size.width, sy = dst.size.height / src.size.height;
    CGContextRef c = v->c;
    CGContextSaveGState(c);
    composite(v);
    CGContextConcatCTM(c, v->now.m);
    CGContextClipToRect(c, dst);
    /* Images are drawn upwards, too. */
    CGContextTranslateCTM(c, dst.origin.x - src.origin.x * sx, dst.origin.y + (h - src.origin.y) * sy);
    CGContextScaleCTM(c, 1, -1);
    CGContextDrawImage(c, CGRectMake(0, 0, w * sx, h * sy), i);
    CGContextRestoreGState(c);
}

/* ---- paths ---- */

/* A line or curve needs a point to start from. */
static void start_at(Canvas *v, double x, double y) {
    if (CGPathIsEmpty(v->path)) CGPathMoveToPoint(v->path, &v->now.m, x, y);
}

static double sweep_of(double from, double to, BOOL back) {
    double full = 2 * M_PI, d = to - from;
    if (back) d = -d;
    d = d >= full ? full : fmod(d, full);
    if (d < 0) d += full;
    return back ? -d : d;
}

static void add_path_op(Canvas *v, uint8_t op, BnIn *in) {
    const CGAffineTransform *m = &v->now.m;
    CGMutablePathRef p = v->path;
    float a[9] = {0};
    static const uint8_t counts[] = {2, 2, 4, 6, 5, 5, 7, 4, 8, 0};
    for (int i = 0; i < counts[op - 40]; i++) a[i] = bn_f32(in);
    BOOL back = (op == 44 || op == 46) && bn_u8(in) != 0;
    if (flat(&v->now)) return;
    switch (op) {
    case 40: CGPathMoveToPoint(p, m, a[0], a[1]); break;
    case 41: if (CGPathIsEmpty(p)) CGPathMoveToPoint(p, m, a[0], a[1]); else CGPathAddLineToPoint(p, m, a[0], a[1]); break;
    case 42: start_at(v, a[0], a[1]); CGPathAddQuadCurveToPoint(p, m, a[0], a[1], a[2], a[3]); break;
    case 43: start_at(v, a[0], a[1]); CGPathAddCurveToPoint(p, m, a[0], a[1], a[2], a[3], a[4], a[5]); break;
    case 44: {
        /* What is clockwise in a view that counts downwards is not for Core Graphics. */
        double d = sweep_of(a[3], a[4], back);
        CGPathAddArc(p, m, a[0], a[1], MAX(a[2], 0), a[3], a[3] + d, d < 0);
        break;
    }
    case 45: start_at(v, a[0], a[1]); CGPathAddArcToPoint(p, m, a[0], a[1], a[2], a[3], MAX(a[4], 0)); break;
    case 46: {
        double d = sweep_of(a[5], a[6], back);
        if (a[2] <= 0 || a[3] <= 0) break;
        CGAffineTransform t = CGAffineTransformScale(CGAffineTransformRotate(CGAffineTransformTranslate(*m, a[0], a[1]), a[4]), a[2], a[3]);
        CGPathAddArc(p, &t, 0, 0, 1, a[5], a[5] + d, d < 0);
        break;
    }
    case 47: CGPathAddRect(p, m, CGRectMake(a[0], a[1], a[2], a[3])); break;
    case 48: {
        /* As a canvas does: all radii are scaled by one factor, and only if two on one side overlap. A
         * negative size is a box drawn the other way. */
        double x = a[0], y = a[1], w = a[2], h = a[3], r[4], scale = 1;
        for (int i = 0; i < 4; i++) r[i] = MAX(a[4 + i], 0);
        double sides[] = {r[0] + r[1], r[2] + r[3], r[0] + r[3], r[1] + r[2]}, limits[] = {fabs(w), fabs(w), fabs(h), fabs(h)};
        for (int i = 0; i < 4; i++) if (sides[i] > 0) scale = MIN(scale, limits[i] / sides[i]);
        for (int i = 0; i < 4; i++) r[i] *= scale;
        CGPathMoveToPoint(p, m, x + copysign(r[0], w), y);
        CGPathAddArcToPoint(p, m, x + w, y, x + w, y + h, r[1]);
        CGPathAddArcToPoint(p, m, x + w, y + h, x, y + h, r[2]);
        CGPathAddArcToPoint(p, m, x, y + h, x, y, r[3]);
        CGPathAddArcToPoint(p, m, x, y, x + w, y, r[0]);
        CGPathCloseSubpath(p);
        break;
    }
    default: if (!CGPathIsEmpty(p)) CGPathCloseSubpath(p);
    }
}

/* ---- replay ---- */

static const CGBlendMode blends[] = {
    kCGBlendModeNormal, kCGBlendModeSourceIn, kCGBlendModeSourceOut, kCGBlendModeSourceAtop, kCGBlendModeDestinationOver,
    kCGBlendModeDestinationIn, kCGBlendModeDestinationOut, kCGBlendModeDestinationAtop, kCGBlendModePlusLighter, kCGBlendModeCopy,
    kCGBlendModeXOR, kCGBlendModeMultiply, kCGBlendModeScreen, kCGBlendModeOverlay, kCGBlendModeDarken, kCGBlendModeLighten,
    kCGBlendModeColorDodge, kCGBlendModeColorBurn, kCGBlendModeHardLight, kCGBlendModeSoftLight, kCGBlendModeDifference,
    kCGBlendModeExclusion, kCGBlendModeHue, kCGBlendModeSaturation, kCGBlendModeColor, kCGBlendModeLuminosity};

static uint32_t plain_color(NSColor *c) {
    NSColor *k = [c colorUsingColorSpace:NSColorSpace.sRGBColorSpace];
    if (!k) return 0xff;
    return (uint32_t)lround(k.redComponent * 255) << 24 | (uint32_t)lround(k.greenComponent * 255) << 16 | (uint32_t)lround(k.blueComponent * 255) << 8 | (uint32_t)lround(k.alphaComponent * 255);
}

void bn_canvas_paint(CGContextRef c, BnIn *in, NSColor *ink, BOOL up) {
    Canvas v = {.c = c, .down = up ? -1 : 1, .path = CGPathCreateMutable(), .ink = plain_color(ink)};
    v.now = (State){.m = CGAffineTransformIdentity, .alpha = 1, .line = 1, .miter = 10, .cap = kCGLineCapButt, .join = kCGLineJoinMiter};
    State *saved = NULL;
    uint32_t n = bn_u32(in), depth = 0;
    for (uint32_t i = 0; i < n && !in->bad; i++) {
        uint8_t op = bn_u8(in);
        State *s = &v.now;
        switch (op) {
        case 1:
            saved = realloc(saved, sizeof *saved * (depth + 1));
            saved[depth++] = v.now;
            CGContextSaveGState(c);
            break;
        case 2:
            if (!depth) break;
            v.now = saved[--depth];
            CGContextRestoreGState(c);
            break;
        case 3: { float x = bn_f32(in), y = bn_f32(in); s->m = CGAffineTransformTranslate(s->m, x, y); break; }
        case 4: { float x = bn_f32(in), y = bn_f32(in); s->m = CGAffineTransformScale(s->m, x, y); break; }
        case 5: s->m = CGAffineTransformRotate(s->m, bn_f32(in)); break;
        case 6: {
            float k[6];
            for (int j = 0; j < 6; j++) k[j] = bn_f32(in);
            s->m = CGAffineTransformConcat(CGAffineTransformMake(k[0], k[1], k[2], k[3], k[4], k[5]), s->m);
            break;
        }
        case 7: CGPathRelease(v.path); v.path = CGPathCreateMutable(); break;
        case 8: { BOOL eo = bn_u8(in) != 0; draw_path(&v, v.path, NO, eo); break; }
        case 9: draw_path(&v, v.path, YES, NO); break;
        case 10: {
            BOOL eo = bn_u8(in) != 0;
            if (CGPathIsEmpty(v.path)) { CGContextClipToRect(c, CGRectMake(0, 0, 0, 0)); break; }
            CGContextAddPath(c, v.path);
            if (eo) CGContextEOClip(c); else CGContextClip(c);
            break;
        }
        case 11: case 12: case 13: {
            /* These leave the current path as it is. */
            CGMutablePathRef p = CGPathCreateMutable();
            CGPathAddRect(p, &s->m, read_rect(in));
            if (op != 13) {
                draw_path(&v, p, op == 12, NO);
            } else {
                CGContextSaveGState(c);
                CGContextSetBlendMode(c, kCGBlendModeClear);
                CGContextAddPath(c, p);
                CGContextFillPath(c);
                CGContextRestoreGState(c);
            }
            CGPathRelease(p);
            break;
        }
        case 14: case 15: {
            BnIn at = *in;
            Paint p = read_paint(in);
            free(p.stops);
            if (op == 14) s->fill = at; else s->stroke = at;
            break;
        }
        /* A value that a canvas does not take is ignored: the last one holds. */
        case 16: { float w = bn_f32(in); if (w > 0) s->line = fmin(w, 1e4); break; }
        case 17: { uint8_t k = bn_u8(in); s->cap = k == 1 ? kCGLineCapRound : k == 2 ? kCGLineCapSquare : kCGLineCapButt; break; }
        case 18: { uint8_t k = bn_u8(in); s->join = k == 1 ? kCGLineJoinRound : k == 2 ? kCGLineJoinBevel : kCGLineJoinMiter; break; }
        case 19: s->miter = fmax(1, fmin(bn_f32(in), 100)); break;
        case 20:
            s->dash_from = bn_f32(in);
            s->dashes = bn_u16(in);
            s->dash = *in;
            for (int k = 0; k < s->dashes && !in->bad; k++) bn_f32(in);
            break;
        case 21: { float alpha = bn_f32(in); if (alpha >= 0 && alpha <= 1) s->alpha = alpha; break; }
        case 22: { uint8_t b = bn_u8(in); if (b < sizeof blends / sizeof *blends) s->blend = blends[b]; break; }
        case 23: s->shadow_x = bn_f32(in); s->shadow_y = bn_f32(in); s->shadow_blur = (float)fmax(0, fmin(bn_f32(in), 2000)); s->shadow = bn_u32(in); break;
        case 24: s->font = bn_text_style(in); break;
        case 25: s->align = bn_u8(in); s->base = bn_u8(in); break;
        case 26: draw_text(&v, in); break;
        case 27: draw_image(&v, in); break;
        default: if (op >= 40 && op <= 49) add_path_op(&v, op, in); else in->bad = 1;
        }
    }
    while (depth--) CGContextRestoreGState(c);
    free(saved);
    CGPathRelease(v.path);
}
