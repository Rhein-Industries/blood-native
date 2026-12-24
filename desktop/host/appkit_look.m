// Ported from nsh crates/nsh-platform-macos/src/{decor,visual}.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
/* The look of a view as Core Animation layers: shadows, background, gradients, border, outline.
 * All of them lie below the layers of the children, but for the outline. A layer's own content
 * would be covered by any layer inside it, so nothing is drawn into the view's layer itself. */
#import "appkit_host.h"
#include <math.h>

enum { Z_SHADOW = -2048, Z_FILL = -1024, Z_GRADIENT = -1023, Z_INSET = -1022, Z_BORDER = -1021, Z_OUTLINE = 1024 };

CGColorRef bn_color(uint32_t c) {
    return CGColorCreateSRGB((c >> 24) / 255.0, ((c >> 16) & 0xff) / 255.0, ((c >> 8) & 0xff) / 255.0, (c & 0xff) / 255.0);
}

NSColor *bn_ns_color(uint32_t c) {
    return [NSColor colorWithSRGBRed:(c >> 24) / 255.0 green:((c >> 16) & 0xff) / 255.0 blue:((c >> 8) & 0xff) / 255.0 alpha:(c & 0xff) / 255.0];
}

/* ---- shapes ---- */

/* Radii that do not fit are all scaled down alike, as in CSS. */
static void fit_radii(const BnLook *l, double w, double h, double out[4]) {
    const float *q = l->radius;
    double k = 1;
    if (q[0] + q[1] > w && q[0] + q[1] > 0) k = MIN(k, w / (q[0] + q[1]));
    if (q[2] + q[3] > w && q[2] + q[3] > 0) k = MIN(k, w / (q[2] + q[3]));
    if (q[0] + q[3] > h && q[0] + q[3] > 0) k = MIN(k, h / (q[0] + q[3]));
    if (q[1] + q[2] > h && q[1] + q[2] > 0) k = MIN(k, h / (q[1] + q[2]));
    for (int i = 0; i < 4; i++) out[i] = MAX(q[i] * k, 0);
}

static BOOL alike(const double r[4]) { return fabs(r[0] - r[1]) < 0.01 && fabs(r[0] - r[2]) < 0.01 && fabs(r[0] - r[3]) < 0.01; }

/* Corners may be ellipses, as inside a border of different widths. `back` runs against the clock,
 * which cuts a hole. */
static void add_round(CGMutablePathRef p, CGRect r, const double rx[4], const double ry[4], BOOL back) {
    double x = r.origin.x, y = r.origin.y, w = r.size.width, h = r.size.height;
    static const double corner[4][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    if (w <= 0 || h <= 0) return;
    for (int i = 0; i < 4; i++) {
        int k = back ? 3 - i : i;
        double cx = x + corner[k][0] * w, cy = y + corner[k][1] * h, a = rx[k], b = ry[k];
        double sx = corner[k][0] ? -1 : 1, sy = corner[k][1] ? -1 : 1;
        /* Clockwise, the top left and bottom right corners are entered along the side. */
        BOOL upright = (k % 2 == 0) != back;
        CGPoint in = upright ? CGPointMake(cx, cy + sy * b) : CGPointMake(cx + sx * a, cy);
        CGPoint out = upright ? CGPointMake(cx + sx * a, cy) : CGPointMake(cx, cy + sy * b);
        if (i == 0) CGPathMoveToPoint(p, NULL, in.x, in.y); else CGPathAddLineToPoint(p, NULL, in.x, in.y);
        if (a > 0 && b > 0) {
            const double t = 0.5522847498;
            CGPathAddCurveToPoint(p, NULL, in.x + (cx - in.x) * t, in.y + (cy - in.y) * t, out.x + (cx - out.x) * t, out.y + (cy - out.y) * t, out.x, out.y);
        }
    }
    CGPathCloseSubpath(p);
}

static void add_grown(CGMutablePathRef p, const double r[4], CGRect box, double grow, BOOL back) {
    double k[4];
    for (int i = 0; i < 4; i++) k[i] = r[i] > 0 ? MAX(r[i] + grow, 0) : 0;
    add_round(p, CGRectInset(box, -grow, -grow), k, k, back);
}

CGMutablePathRef bn_outline(const BnLook *l, double w, double h, double grow) {
    CGMutablePathRef p = CGPathCreateMutable();
    double r[4];
    fit_radii(l, w, h, r);
    add_grown(p, r, CGRectMake(0, 0, w, h), grow, NO);
    return p;
}

static void inner_corners(const double r[4], BnSides s, double rx[4], double ry[4]) {
    const double left[4] = {s.left, s.right, s.right, s.left}, top[4] = {s.top, s.top, s.bottom, s.bottom};
    for (int i = 0; i < 4; i++) {
        rx[i] = MAX(r[i] - left[i], 0);
        ry[i] = MAX(r[i] - top[i], 0);
        if (rx[i] <= 0 || ry[i] <= 0) rx[i] = ry[i] = 0;
    }
}

static CGRect inner_box(double w, double h, BnSides s) { return CGRectMake(s.left, s.top, MAX(w - s.left - s.right, 0), MAX(h - s.top - s.bottom, 0)); }

static void set_mask(CALayer *l, CGPathRef path, CGRect frame) {
    CAShapeLayer *m = [CAShapeLayer layer];
    m.contentsScale = bn_scale();
    m.fillRule = kCAFillRuleEvenOdd;
    /* The mask's own space is that of the layer, wherever that begins. */
    m.anchorPoint = CGPointMake(0, 0);
    m.bounds = frame;
    m.position = frame.origin;
    m.path = path;
    l.mask = m;
}

void bn_clip(CALayer *layer, const BnLook *l, double w, double h, BnSides inset) {
    double r[4], rx[4], ry[4];
    fit_radii(l, w, h, r);
    inner_corners(r, inset, rx, ry);
    CGRect in = inner_box(w, h, inset);
    if (alike(rx) && alike(ry) && fabs(rx[0] - ry[0]) < 0.01) {
        layer.mask = nil;
        layer.cornerRadius = rx[0];
        layer.masksToBounds = YES;
        return;
    }
    layer.cornerRadius = 0;
    layer.masksToBounds = YES;
    CGMutablePathRef p = CGPathCreateMutable();
    CGRect at = CGRectMake(0, 0, in.size.width, in.size.height);
    add_round(p, at, rx, ry, NO);
    set_mask(layer, p, at);
    CGPathRelease(p);
}

/* ---- gradients ---- */

static uint32_t stop_at(const BnStop *s, int n, float t) {
    if (t <= s[0].at) return s[0].color;
    for (int i = 1; i < n; i++) {
        if (t <= s[i].at) return bn_mix_color(s[i - 1].color, s[i].color, s[i].at > s[i - 1].at ? (t - s[i - 1].at) / (s[i].at - s[i - 1].at) : 1);
    }
    return s[n - 1].color;
}

/* The stops from 0 to 1, where 1 is `reach` times as far as the gradient's own end. */
BnStop *bn_unroll(const BnGradient *g, double reach, int *n) {
    enum { MOST = 512 };
    BnStop *own = calloc(g->n + 1u, sizeof *own), *out = calloc(MOST + 2, sizeof *out);
    float last = 0;
    for (int i = 0; i < g->n; i++) {
        last = MAX(last, g->repeating ? g->stops[i].at : MIN(g->stops[i].at, 1));
        own[i] = (BnStop){g->stops[i].color, last};
    }
    int count = 0;
    double from = g->n ? own[0].at : 0, span = g->n ? own[g->n - 1].at - from : 0;
    if (!g->repeating || span < 1e-4) {
        for (int i = 0; i < g->n && count < MOST; i++) out[count++] = (BnStop){own[i].color, (float)(own[i].at / reach)};
    } else {
        double first = floor(-from / span), end = ceil((reach - from) / span);
        BnStop before = {0, 0};
        BOOL any = NO;
        for (double k = first; k < end && count < MOST; k++) {
            for (int i = 0; i < g->n && count < MOST; i++) {
                BnStop s = {own[i].color, (float)((own[i].at + k * span) / reach)};
                if (s.at < 0) { before = s; any = YES; continue; }
                if (count == 0 && s.at > 0) {
                    BnStop pair[2] = {any ? before : s, s};
                    out[count++] = (BnStop){stop_at(pair, 2, 0), 0};
                }
                if (s.at > 1) {
                    BnStop pair[2] = {out[count - 1], s};
                    out[count++] = (BnStop){stop_at(pair, 2, 1), 1};
                    k = end;
                    break;
                }
                out[count++] = s;
            }
        }
    }
    if (count == 1) { out[1] = out[0]; out[1].at = 1; count = 2; }
    /* A clear stop takes the hue beside it, so that a fade does not turn dark. */
    for (int i = 0; i < count; i++) {
        if (out[i].color & 0xff) continue;
        for (int d = 1; d < count; d++) {
            int j = i + d < count && out[i + d].color & 0xff ? i + d : i - d;
            if (j >= 0 && j < count && out[j].color & 0xff) { out[i].color = out[j].color & 0xffffff00; break; }
        }
    }
    free(own);
    *n = count;
    return out;
}

static void shape_gradient(CAGradientLayer *layer, const BnGradient *g, double w, double h) {
    double reach = 1;
    w = MAX(w, 1);
    h = MAX(h, 1);
    if (g->kind == 0) {
        /* The line through the center is long enough for the corners to get the end colors. */
        double a = g->angle * M_PI / 180, dx = sin(a), dy = -cos(a), half = (fabs(w * dx) + fabs(h * dy)) / 2;
        layer.type = kCAGradientLayerAxial;
        layer.startPoint = CGPointMake(0.5 - dx * half / w, 0.5 - dy * half / h);
        layer.endPoint = CGPointMake(0.5 + dx * half / w, 0.5 + dy * half / h);
    } else if (g->kind == 1) {
        double cx = g->x * w, cy = g->y * h, rx = MAX(cx, w - cx), ry = MAX(cy, h - cy), far_x = rx, far_y = ry;
        if (g->angle != 0) rx = ry = hypot(rx, ry); else { rx *= M_SQRT2; ry *= M_SQRT2; }
        rx = MAX(rx, 0.001);
        ry = MAX(ry, 0.001);
        /* Core Animation repeats nothing: rings past the end are stops of their own. */
        if (g->repeating) reach = MAX(hypot(far_x / rx, far_y / ry), 1);
        layer.type = kCAGradientLayerRadial;
        layer.startPoint = CGPointMake(g->x, g->y);
        layer.endPoint = CGPointMake(g->x + rx * reach / w, g->y + ry * reach / h);
    } else {
        /* Core Animation starts towards the end point, CSS starts upwards. The layer is a square,
         * see below, so that angles are the same in its own unit space. */
        double a = g->angle * M_PI / 180 - M_PI / 2, side = MAX(w, h);
        layer.type = kCAGradientLayerConic;
        layer.startPoint = CGPointMake(g->x * w / side, g->y * h / side);
        layer.endPoint = CGPointMake(g->x * w / side + cos(a) / 2, g->y * h / side + sin(a) / 2);
    }
    int n;
    BnStop *s = bn_unroll(g, reach, &n);
    NSMutableArray *colors = [NSMutableArray array], *at = [NSMutableArray array];
    for (int i = 0; i < n; i++) {
        [colors addObject:(__bridge_transfer id)bn_color(s[i].color)];
        [at addObject:@(s[i].at)];
    }
    free(s);
    layer.colors = colors;
    layer.locations = at;
}

/* ---- the layers ---- */

@implementation BNLook {
    CALayer *_host;
    CAShapeLayer *_fill, *_outline;
    CALayer *_line, *_outer, *_insets;
    NSMutableArray<CAGradientLayer *> *_gradients;
    NSMutableArray<CAShapeLayer *> *_sides, *_casters, *_inset_casters;
}

- (instancetype)initOn:(CALayer *)host {
    if ((self = [super init])) {
        _host = host;
        _gradients = [NSMutableArray array];
        _sides = [NSMutableArray array];
        _casters = [NSMutableArray array];
        _inset_casters = [NSMutableArray array];
    }
    return self;
}

- (id)ready:(CALayer *)l of:(Class)kind z:(CGFloat)z {
    if (!l) {
        l = [kind layer];
        l.zPosition = z;
        [_host addSublayer:l];
    }
    l.contentsScale = bn_scale();
    return l;
}

static void count_to(NSMutableArray *list, NSUInteger n, Class kind, CALayer *in, CGFloat z) {
    while (list.count > n) {
        [(CALayer *)list.lastObject removeFromSuperlayer];
        [list removeLastObject];
    }
    while (list.count < n) {
        CALayer *l = [kind layer];
        l.zPosition = z;
        [in addSublayer:l];
        [list addObject:l];
    }
    for (CALayer *l in list) l.contentsScale = bn_scale();
}

static void drop(CALayer *__strong *l) {
    [*l removeFromSuperlayer];
    *l = nil;
}

static void set_color(CALayer *l, void (^set)(CGColorRef), uint32_t c) {
    (void)l;
    CGColorRef k = bn_color(c);
    set(k);
    CGColorRelease(k);
}

/* A blur wider than any screen would only take time. */
static double blur_of(const BnShadow *s) { return MAX(0, MIN(s->blur, 1000)); }

/* Core Animation blurs with a radius close to the deviation, which in CSS is half the blur. */
static void cast(CAShapeLayer *l, CGPathRef shape, CGPathRef hidden, const BnShadow *s, double x, double y) {
    l.path = hidden;
    l.fillRule = kCAFillRuleEvenOdd;
    set_color(l, ^(CGColorRef k) { l.fillColor = k; l.shadowColor = k; }, s->color | 0xff);
    l.shadowPath = shape;
    l.shadowOpacity = (s->color & 0xff) / 255.0f;
    l.shadowOffset = CGSizeMake(x, y);
    l.shadowRadius = blur_of(s) / 2;
}

static double reach_of(const BnShadow *s) { return MAX(fabsf(s->x), fabsf(s->y)) + fabsf(s->spread) + blur_of(s) * 2 + 4; }

- (void)showShadows:(const BnLook *)l radii:(const double *)r box:(CGRect)box {
    int outer = 0, inset = 0;
    double far = 0;
    for (int i = 0; i < l->n_shadows; i++) {
        if (l->shadows[i].inset) { inset++; continue; }
        outer++;
        far = MAX(far, reach_of(&l->shadows[i]));
    }
    if (outer) {
        _outer = [self ready:_outer of:[CALayer class] z:Z_SHADOW];
        _outer.frame = box;
        /* A shadow falls outside the box only: seen through a clear background it would darken it. */
        CGRect around = CGRectInset(box, -far, -far);
        CGMutablePathRef p = CGPathCreateMutable();
        CGPathAddRect(p, NULL, around);
        add_grown(p, r, box, 0, NO);
        set_mask(_outer, p, around);
        CGPathRelease(p);
    } else if (_outer) {
        drop(&_outer);
        [_casters removeAllObjects];
    }
    if (inset) {
        _insets = [self ready:_insets of:[CALayer class] z:Z_INSET];
        _insets.frame = box;
        CGMutablePathRef p = CGPathCreateMutable();
        double rx[4], ry[4];
        inner_corners(r, l->border, rx, ry);
        add_round(p, inner_box(box.size.width, box.size.height, l->border), rx, ry, NO);
        set_mask(_insets, p, box);
        CGPathRelease(p);
    } else if (_insets) {
        drop(&_insets);
        [_inset_casters removeAllObjects];
    }
    if (outer) count_to(_casters, (NSUInteger)outer, [CAShapeLayer class], _outer, 0);
    if (inset) count_to(_inset_casters, (NSUInteger)inset, [CAShapeLayer class], _insets, 0);
    /* The first shadow of the list lies on top, so the last one goes first. */
    for (int i = l->n_shadows - 1, a = 0, b = 0; i >= 0; i--) {
        const BnShadow *s = &l->shadows[i];
        CGMutablePathRef shape = CGPathCreateMutable(), hidden = CGPathCreateMutable();
        CAShapeLayer *c = s->inset ? _inset_casters[(NSUInteger)b++] : _casters[(NSUInteger)a++];
        c.frame = box;
        if (s->inset) {
            /* A frame around the hole casts its shadow inwards. */
            CGRect in = inner_box(box.size.width, box.size.height, l->border), hole = CGRectInset(in, s->spread, s->spread);
            double rx[4], ry[4];
            inner_corners(r, l->border, rx, ry);
            for (int k = 0; k < 4; k++) { rx[k] = MAX(rx[k] - s->spread, 0); ry[k] = MAX(ry[k] - s->spread, 0); }
            hole.origin.x += s->x;
            hole.origin.y += s->y;
            CGPathAddRect(shape, NULL, CGRectInset(box, -reach_of(s), -reach_of(s)));
            add_round(shape, hole, rx, ry, YES);
            CGPathAddRect(hidden, NULL, CGRectInset(box, -8, -8));
            CGPathAddRect(hidden, NULL, box);
            cast(c, shape, hidden, s, 0, 0);
        } else {
            add_grown(shape, r, box, s->spread, NO);
            add_grown(hidden, r, box, -1, NO);
            cast(c, shape, hidden, s, s->x, s->y);
        }
        CGPathRelease(shape);
        CGPathRelease(hidden);
    }
}

/* Dots or dashes for a line of the width `t`, unless they are too many and too small to be seen. */
static NSArray<NSNumber *> *dashes(BOOL dots, double t, double length) {
    if (length / t > 1e5) return nil;
    return dots ? @[@0, @(t * 2)] : @[@(t * 3), @(t * 3)];
}

/* The part of the box that belongs to one side: corners are cut from the outer to the inner one. */
static CGMutablePathRef side_area(int side, double w, double h, BnSides s, const double r[4]) {
    CGMutablePathRef p = CGPathCreateMutable();
    const double corner[4][2] = {{0, 0}, {w, 0}, {w, h}, {0, h}}, way[4][2] = {{s.left, s.top}, {-s.right, s.top}, {-s.right, -s.bottom}, {s.left, -s.bottom}};
    int a = side, b = (side + 1) % 4;
    CGPoint in[2];
    for (int i = 0; i < 2; i++) {
        int k = i ? b : a;
        double dx = fabs(way[k][0]), dy = fabs(way[k][1]), far = 1;
        /* Far enough to pass a round corner, not past the middle. */
        if (dx > 0) far = MAX(far, r[k] / dx);
        if (dy > 0) far = MAX(far, r[k] / dy);
        if (dx > 0) far = MIN(far, MAX(w / 2 / dx, 1));
        if (dy > 0) far = MIN(far, MAX(h / 2 / dy, 1));
        in[i] = CGPointMake(corner[k][0] + way[k][0] * far, corner[k][1] + way[k][1] * far);
    }
    CGPathMoveToPoint(p, NULL, corner[a][0], corner[a][1]);
    CGPathAddLineToPoint(p, NULL, corner[b][0], corner[b][1]);
    CGPathAddLineToPoint(p, NULL, in[1].x, in[1].y);
    CGPathAddLineToPoint(p, NULL, in[0].x, in[0].y);
    CGPathCloseSubpath(p);
    return p;
}

/* A dashed side runs from the middle of one corner to the middle of the next. */
static CGMutablePathRef side_line(int side, double w, double h, double t, const double r[4]) {
    CGMutablePathRef p = CGPathCreateMutable();
    const double corner[4][2] = {{0, 0}, {w, 0}, {w, h}, {0, h}};
    for (int i = 0; i < 2; i++) {
        int k = i ? (side + 1) % 4 : side;
        double d = r[k] > 0 ? r[k] : t / 2, turn = r[k] > 0 ? MAX(r[k] - t / 2, 0) : 0;
        double x = corner[k][0] + (corner[k][0] > 0 ? -d : d), y = corner[k][1] + (corner[k][1] > 0 ? -d : d);
        double from = M_PI + k * M_PI / 2 + (i ? 0 : M_PI / 4);
        if (turn > 0) CGPathAddArc(p, NULL, x, y, turn, from, from + M_PI / 4, false);
        else if (i) CGPathAddLineToPoint(p, NULL, x, y);
        else CGPathMoveToPoint(p, NULL, x, y);
    }
    return p;
}

- (void)showBorder:(const BnLook *)l radii:(const double *)r width:(double)w height:(double)h {
    const double t[4] = {l->border.top, l->border.right, l->border.bottom, l->border.left};
    double most = 0;
    BOOL any = NO, one_color = YES, even = YES;
    uint32_t color = 0;
    for (int i = 0; i < 4; i++) {
        even = even && t[i] == t[0];
        if (t[i] <= 0) continue;
        if (any && l->border_color[i] != color) one_color = NO;
        color = l->border_color[i];
        any = YES;
        most = MAX(most, t[i]);
    }
    any = any && l->border_style != BN_LINE_NONE;
    /* There is no room for a pattern in a border that covers the whole box. */
    BOOL solid = l->border_style == BN_LINE_SOLID || most * 2 > MAX(w, h), plain = any && solid && even && one_color && alike(r);
    if (plain) {
        _line = [self ready:_line of:[CALayer class] z:Z_BORDER];
        _line.frame = CGRectMake(0, 0, w, h);
        _line.cornerRadius = r[0];
        _line.borderWidth = t[0];
        CALayer *line = _line;
        set_color(line, ^(CGColorRef k) { line.borderColor = k; }, color);
    } else {
        drop(&_line);
    }
    count_to(_sides, !any || plain ? 0 : solid && one_color ? 1 : 4, [CAShapeLayer class], _host, Z_BORDER);
    for (NSUInteger i = 0; i < _sides.count; i++) {
        CAShapeLayer *side = _sides[i];
        CGMutablePathRef p;
        side.frame = CGRectMake(0, 0, w, h);
        if (solid) {
            double rx[4], ry[4];
            inner_corners(r, l->border, rx, ry);
            p = CGPathCreateMutable();
            add_round(p, CGRectMake(0, 0, w, h), r, r, NO);
            add_round(p, inner_box(w, h, l->border), rx, ry, NO);
            side.fillRule = kCAFillRuleEvenOdd;
            side.strokeColor = NULL;
            set_color(side, ^(CGColorRef k) { side.fillColor = k; }, _sides.count == 1 ? color : l->border_color[i]);
            side.mask = nil;
            if (_sides.count > 1) {
                CGMutablePathRef area = side_area((int)i, w, h, l->border, r);
                set_mask(side, area, CGRectMake(0, 0, w, h));
                CGPathRelease(area);
            }
        } else {
            BOOL dots = l->border_style == BN_LINE_DOTTED;
            p = side_line((int)i, w, h, t[i], r);
            side.mask = nil;
            side.fillColor = NULL;
            side.lineWidth = t[i];
            side.lineCap = dots ? kCALineCapRound : kCALineCapButt;
            side.lineDashPattern = dashes(dots, t[i], MAX(w, h));
            set_color(side, ^(CGColorRef k) { side.strokeColor = k; }, t[i] > 0 ? l->border_color[i] : 0);
        }
        side.path = p;
        CGPathRelease(p);
    }
}

- (void)show:(const BnLook *)l width:(double)w height:(double)h {
    CGRect box = CGRectMake(0, 0, w, h);
    double r[4];
    fit_radii(l, w, h, r);
    [self showShadows:l radii:r box:box];
    if (l->bg & 0xff) {
        _fill = [self ready:_fill of:[CAShapeLayer class] z:Z_FILL];
        CAShapeLayer *fill = _fill;
        fill.frame = box;
        /* A layer's own background costs less than a path, but its corners are all alike. */
        BOOL plain = alike(r);
        CGMutablePathRef p = plain ? NULL : bn_outline(l, w, h, 0);
        fill.cornerRadius = plain ? r[0] : 0;
        set_color(fill, ^(CGColorRef k) { fill.backgroundColor = plain ? k : NULL; fill.fillColor = plain ? NULL : k; }, l->bg);
        fill.path = p;
        if (p) CGPathRelease(p);
    } else {
        drop(&_fill);
    }
    count_to(_gradients, l->n_gradients, [CAGradientLayer class], _host, Z_GRADIENT);
    for (NSUInteger i = 0; i < _gradients.count; i++) {
        const BnGradient *g = &l->gradients[l->n_gradients - 1 - (int)i];
        _gradients[i].frame = box;
        _gradients[i].hidden = g->n == 0;
        if (g->n == 0) continue;
        if (g->kind == 2) {
            CGRect square = CGRectMake(0, 0, MAX(w, h), MAX(w, h));
            CGMutablePathRef p = bn_outline(l, w, h, 0);
            _gradients[i].frame = square;
            _gradients[i].cornerRadius = 0;
            set_mask(_gradients[i], p, square);
            CGPathRelease(p);
        } else {
            bn_clip(_gradients[i], l, w, h, (BnSides){0});
        }
        shape_gradient(_gradients[i], g, w, h);
    }
    [self showBorder:l radii:r width:w height:h];
    if (l->outline_width > 0 && l->outline_style != BN_LINE_NONE) {
        _outline = [self ready:_outline of:[CAShapeLayer class] z:Z_OUTLINE];
        CAShapeLayer *line = _outline;
        double t = l->outline_width;
        line.frame = box;
        line.fillColor = NULL;
        line.lineWidth = t;
        line.lineCap = l->outline_style == BN_LINE_DOTTED ? kCALineCapRound : kCALineCapButt;
        line.lineDashPattern = l->outline_style == BN_LINE_SOLID ? nil : dashes(l->outline_style == BN_LINE_DOTTED, t, 2 * (w + h));
        set_color(line, ^(CGColorRef k) { line.strokeColor = k; }, l->outline_color);
        CGMutablePathRef p = bn_outline(l, w, h, l->outline_offset + t / 2);
        line.path = p;
        CGPathRelease(p);
    } else {
        drop(&_outline);
    }
}
@end
