// Ported from nsh crates/nsh-platform-ios/src/{view,surface,transition,image,blur}.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
/* The view behind every node: its place and transform, its layers, what it draws itself, and how
 * it eases from one look to the next. desktop/host/appkit_view.m does the same with AppKit. */
#import "uikit_host.h"
#include <math.h>

@implementation BNHolder
- (instancetype)initWithFrame:(CGRect)f {
    if ((self = [super initWithFrame:f])) self.clipsToBounds = YES;
    return self;
}
@end

/* Draws the content layer of a view, and keeps Core Animation from fading it. */
@interface BNPen : NSObject <CALayerDelegate> {
@public
    __weak BNView *view;
}
@end

static void draw_ink(BNView *v, CGContextRef c, CGRect part);
static NSMutableSet<BNView *> *inked; /* all views with an ink layer */

@implementation BNPen
- (void)drawLayer:(CALayer *)layer inContext:(CGContextRef)c {
    BNView *v = view;
    if (!v) return;
    CGPoint at = layer.frame.origin;
    CGContextTranslateCTM(c, -at.x, -at.y);
    /* The system's own colors are those of the view's surroundings. */
    [v.traitCollection performAsCurrentTraitCollection:^{ draw_ink(v, c, layer.frame); }];
}
- (id<CAAction>)actionForLayer:(CALayer *)layer forKey:(NSString *)key {
    (void)layer, (void)key;
    return (id<CAAction>)[NSNull null];
}
@end

@implementation BNView
- (instancetype)initWithFrame:(CGRect)f {
    if ((self = [super initWithFrame:f])) {
        /* The layer keeps its position, so with another anchor it would stand elsewhere. */
        self.layer.anchorPoint = CGPointMake(0, 0);
        self.frame = f;
        self.clipsToBounds = NO;
        self.multipleTouchEnabled = YES;
        bn_look_plain(&look);
        bn_look_plain(&from);
        paint = [[BNLook alloc] initOn:self.layer];
        reported = CGPointMake(-1, -1);
        /* As long as the app says nothing else of it, one that wants fingers has them alone. */
        touch.for_good = 1;
        sharp = 1;
        told_caret = CGRectNull;
    }
    return self;
}
- (void)dealloc {
    bn_look_free(&look);
    bn_look_free(&from);
    free(mixed);
    CGImageRelease(image);
}
- (BOOL)canBecomeFirstResponder { return bn_may_take_focus(self); }
BN_TELLS_FOCUS
@end

void bn_quietly(void (^change)(void)) {
    [CATransaction begin];
    [CATransaction setDisableActions:YES];
    change();
    [CATransaction commit];
}

/* ---- the tree ---- */

UIView *bn_nest(BNView *v) { return v->holder ?: v->wrap ?: v; }
BNView *bn_parent(BNView *v) { return v->up; }

NSArray<BNView *> *bn_children(BNView *v) {
    NSMutableArray *out = [NSMutableArray array];
    for (UIView *c in bn_nest(v).subviews) if ([c isKindOfClass:[BNView class]]) [out addObject:c];
    return out;
}

BOOL bn_enabled(BNView *v) {
    for (; v; v = bn_parent(v)) if (v->wants & BN_DISABLED) return NO;
    return YES;
}

CGRect bn_inside(BNView *v) {
    const BnSides *b = &v->look.border, *p = &v->pad;
    CGSize s = v.bounds.size;
    return CGRectMake(b->left + p->left, b->top + p->top, MAX(s.width - b->left - b->right - p->left - p->right, 0), MAX(s.height - b->top - b->bottom - p->top - p->bottom, 0));
}

CGRect bn_on_stage(BNView *v) { return [bn_stage convertRect:v.bounds fromView:v]; }

BOOL bn_hidden(BNView *v) {
    for (; v; v = bn_parent(v)) if (v.isHidden) return YES;
    return NO;
}

/* ---- easing ---- */

/* The look at this moment, on the way from `from` to `look`. Arrays belong to the view. */
static BnLook look_now(BNView *v) {
    BnLook l = v->look;
    if (!v->easing) return l;
    float t = v->progress;
    const BnLook *a = &v->from;
    if (l.animate & BN_ANIMATE_COLORS) {
        l.bg = bn_mix_color(a->bg, l.bg, t);
        for (int i = 0; i < 4; i++) l.border_color[i] = bn_mix_color(a->border_color[i], l.border_color[i], t);
        l.outline_color = bn_mix_color(a->outline_color, l.outline_color, t);
    }
    if (l.animate & BN_ANIMATE_OPACITY) l.opacity = a->opacity + (l.opacity - a->opacity) * t;
    if (l.animate & BN_ANIMATE_TRANSFORM) {
        const float *x = (const float *)&a->transform;
        float *y = (float *)&l.transform;
        for (size_t i = 0; i < sizeof l.transform / sizeof(float); i++) y[i] = x[i] + (y[i] - x[i]) * t;
        l.transformed = a->transformed || l.transformed;
    }
    if (l.animate & BN_ANIMATE_SHADOW && v->mixed) {
        /* A shadow that has no partner comes from or goes to nothing. */
        int n = MAX(a->n_shadows, l.n_shadows);
        for (int i = 0; i < n; i++) {
            BnShadow p = i < a->n_shadows ? a->shadows[i] : (BnShadow){0}, q = i < l.n_shadows ? l.shadows[i] : (BnShadow){0};
            if (i >= a->n_shadows) p.inset = q.inset; else if (i >= l.n_shadows) q.inset = p.inset;
            BnShadow *m = &v->mixed[i];
            *m = (BnShadow){p.x + (q.x - p.x) * t, p.y + (q.y - p.y) * t, p.blur + (q.blur - p.blur) * t, p.spread + (q.spread - p.spread) * t, bn_mix_color(p.color, q.color, t), q.inset};
            if (p.inset != q.inset) *m = q;
        }
        l.shadows = v->mixed;
        l.n_shadows = (uint16_t)n;
    }
    return l;
}

static BnRect box_now(BNView *v) {
    BnRect f = v->box, a = v->from_box;
    if (!v->easing || !(v->look.animate & BN_ANIMATE_FRAME)) return f;
    float t = v->progress;
    return (BnRect){a.x + (f.x - a.x) * t, a.y + (f.y - a.y) * t, a.w + (f.w - a.w) * t, a.h + (f.h - a.h) * t};
}

static void rest(BNView *v) {
    v->easing = NO;
    bn_look_free(&v->from);
    free(v->mixed);
    v->mixed = NULL;
}

/* What was not on screen yet has nothing to start from. */
static BOOL can_ease(BNView *v) { return bn_may_move() && v->shown && v.window && !bn_hidden(v) && v->box.w > 0; }

/* Starts from what is on screen, so an interrupted change turns around where it is. The arrays of
 * `at` belong to the view, so its shadows are copied. */
static void ease_from(BNView *v, BnLook at, BnRect box) {
    BnShadow *own = NULL;
    if (at.n_shadows) {
        own = malloc(sizeof *own * at.n_shadows);
        memcpy(own, at.shadows, sizeof *own * at.n_shadows);
    }
    rest(v);
    v->from = at;
    v->from.gradients = NULL;
    v->from.n_gradients = 0;
    v->from.shadows = own;
    v->from_box = box;
    v->mixed = calloc((size_t)MAX(at.n_shadows, v->look.n_shadows) + 1, sizeof *v->mixed);
    v->progress = 0;
    v->since = bn_now();
    v->easing = YES;
    bn_move(v);
}

BOOL bn_view_step(BNView *v, double now) {
    if (!v->easing) return NO;
    float t = v->look.ms > 0 ? (float)((now - v->since - v->look.delay) / v->look.ms) : 1;
    v->progress = bn_ease(v->look.easing, t);
    if (t >= 1) rest(v);
    bn_view_change(v, NO);
    return v->easing;
}

void bn_view_set_look(BNView *v, BnLook look) {
    BnLook at = look_now(v), old = v->look;
    BnRect box = box_now(v);
    v->look = look;
    if (look.animated && look.ms > 0 && can_ease(v)) ease_from(v, at, box); else rest(v);
    bn_look_free(&old);
    BOOL hidden = look.hidden != 0;
    if (v.isHidden != hidden) v.hidden = hidden;
    bn_view_change(v, YES);
}

/* ---- views that are held in sight ---- */

static NSHashTable<BNView *> *sticky;

/* How far a view moves along one way so that it stays in sight: it is `size` long at `from`, its parent has room from
 * `room_from` to `room_to`, and what shows starts at `start` and is `page` long. native/stick.blood has the same. */
static double held_along(double from, double size, double room_from, double room_to, double start, double page, const float *near, const float *far) {
    if (near) return MIN(MAX(start + *near - from, 0), MAX(room_to - size - from, 0));
    if (far) return MAX(MIN(start + page - *far - size - from, 0), MIN(room_from - from, 0));
    return 0;
}

static CGPoint held_by(BNView *v, BnRect f) {
    BNView *p = bn_parent(v), *s = p;
    if (!v->stick.sides || !p) return CGPointZero;
    /* The corner of its parent in the content of what scrolls. */
    double x = 0, y = 0;
    for (; s && !s->holder; s = bn_parent(s)) { x += s->box.x; y += s->box.y; }
    if (!s) return CGPointZero;
    const BnSides *b = &p->look.border, *e = &s->look.border;
    double w = p == s ? MAX(s->extent_w, s->box.w - e->right) : p->box.w - b->right, h = p == s ? MAX(s->extent_h, s->box.h - e->bottom) : p->box.h - b->bottom;
    CGPoint now = bn_scrolled(s);
    const float *at = v->stick.at;
    uint8_t on = v->stick.sides;
    double zoom = bn_zoomed(s);
    return CGPointMake(
        !s->scroll_x ? 0 : held_along(x + f.x, f.w, x + b->left + p->pad.left, x + w - p->pad.right, now.x / zoom + e->left, (s->box.w - e->left - e->right) / zoom, on & 8 ? &at[3] : NULL, on & 2 ? &at[1] : NULL),
        !s->scroll_y ? 0 : held_along(y + f.y, f.h, y + b->top + p->pad.top, y + h - p->pad.bottom, now.y / zoom + e->top, (s->box.h - e->top - e->bottom) / zoom, on & 1 ? &at[0] : NULL, on & 4 ? &at[2] : NULL));
}

void bn_hold_in_sight(BNView *scroll) {
    for (BNView *v in sticky) {
        BNView *s = bn_parent(v);
        while (s && !s->holder) s = bn_parent(s);
        if (s == scroll) bn_view_change(v, NO);
    }
}

/* What is drawn in a view that shows its content larger is drawn anew once it rests. UIKit's own fields and controls look
 * after themselves. */
void bn_sharpen(BNView *scroll) {
    double sharp = MAX(bn_zoomed(scroll), 1);
    if (fabs(sharp - scroll->sharp) < 0.01) return;
    scroll->sharp = sharp;
    for (BNView *v in inked) for (BNView *s = bn_parent(v); s; s = bn_parent(s)) if (s == scroll) { bn_view_change(v, YES); break; }
}

void bn_view_set_box(BNView *v, BnRect box, BnSides pad, BnStick stick) {
    BnRect at = box_now(v);
    BnLook l = look_now(v);
    BOOL moved = memcmp(&box, &v->box, sizeof box) != 0;
    BOOL ease = moved && v->look.animated && v->look.animate & BN_ANIMATE_FRAME && v->look.ms > 0 && can_ease(v);
    v->box = box;
    v->pad = pad;
    if (stick.sides != v->stick.sides) {
        if (!sticky) sticky = [NSHashTable weakObjectsHashTable];
        if (stick.sides) [sticky addObject:v]; else [sticky removeObject:v];
    }
    v->stick = stick;
    /* What sticks in it has other room now. */
    if (moved) for (BNView *s in sticky) if (bn_parent(s) == v) bn_view_change(s, NO);
    if (ease) ease_from(v, l, at);
    bn_view_change(v, YES);
}

/* ---- place ---- */

/* UIKit ends the app over a place or a size that is no number. */
static double sane(double x) { return isfinite(x) ? MAX(-1e7, MIN(x, 1e7)) : 0; }

/* Around the origin that the look names, in the space of a view whose anchor is its upper left corner. */
static CGAffineTransform own_transform(const BnTransform *t, double w, double h) {
    double ox = w * t->origin_x, oy = h * t->origin_y;
    CGAffineTransform m = CGAffineTransformMakeTranslation(ox + t->x, oy + t->y);
    m = CGAffineTransformRotate(m, t->rotate * M_PI / 180);
    m = CGAffineTransformConcat(CGAffineTransformMake(1, tan(t->skew_y * M_PI / 180), tan(t->skew_x * M_PI / 180), 1, 0, 0), m);
    /* A scale of zero has no inverse, which finding what is under a finger needs. */
    m = CGAffineTransformScale(m, t->scale_x == 0 ? 0.0001 : t->scale_x, t->scale_y == 0 ? 0.0001 : t->scale_y);
    m = CGAffineTransformTranslate(m, -ox, -oy);
    BOOL whole = isfinite(m.a) && isfinite(m.b) && isfinite(m.c) && isfinite(m.d) && isfinite(m.tx) && isfinite(m.ty);
    return whole ? m : CGAffineTransformIdentity;
}

BOOL bn_following;

/* Never the frame, which means nothing once there is a transform. Returns whether the size is new. */
static BOOL set_place(BNView *v, CGRect f, CGAffineTransform m) {
    BOOL sized = !CGSizeEqualToSize(f.size, v.bounds.size), moved = !CGPointEqualToPoint(f.origin, v.center), bent = !CGAffineTransformEqualToTransform(m, v.transform);
    if (!sized && !moved && !bent) return NO;
    void (^set)(void) = ^{
        if (sized) v.bounds = CGRectMake(0, 0, f.size.width, f.size.height);
        if (moved) v.center = f.origin;
        if (bent) v.transform = m;
    };
    if (!bn_following) { set(); return sized; }
    /* Inside of an animation of UIKit's the changes become a part of it, if they may. */
    [CATransaction begin];
    [CATransaction setDisableActions:NO];
    set();
    [CATransaction commit];
    return sized;
}

/* What a view clips lies in a view of its own, so that its shadow and outline stay outside. */
static void set_clip(BNView *v, const BnLook *l) {
    BOOL want = v->look.clip || v->kind == BN_KIND_SCROLL;
    CGRect all = v.bounds;
    if (want && !v->wrap) {
        BNHolder *w = [[BNHolder alloc] initWithFrame:all];
        NSArray *held = bn_children(v);
        [v addSubview:w];
        for (UIView *c in held) [w addSubview:c];
        v->wrap = w;
    } else if (!want && v->wrap) {
        NSArray *held = bn_children(v);
        BNHolder *w = v->wrap;
        v->wrap = nil;
        for (UIView *c in held) [v addSubview:c];
        [w removeFromSuperview];
    }
    if (!v->wrap) return;
    if (!CGRectEqualToRect(v->wrap.frame, all)) v->wrap.frame = all;
    bn_clip(v->wrap.layer, l, all.size.width, all.size.height, (BnSides){0});
}

static BOOL has_ink(BNView *v) { return v->text || v->image || v->hint || (v->kind == BN_KIND_CANVAS && v->content.length); }

/* A layer needs memory for all of its pixels. So only what can be seen is drawn, and a margin around
 * it for scrolling: whole layers up to a size, and parts of larger ones. */
enum { MARGIN = 1024, LARGE = 4096 };
enum { SAME, MOVED, SCROLLED };
static int sight; /* what happened to the places of views since the last look */

static CGRect seen(BNView *v) { return [v convertRect:bn_stage.bounds fromView:bn_stage]; }
static CGRect in_sight(BNView *v) { return CGRectInset(seen(v), -MARGIN, -MARGIN); }

/* What of `all`, where there is something to draw, is worth a layer. */
static CGRect worth(BNView *v, CGRect all) {
    CGRect near = CGRectIntersection(all, in_sight(v));
    if (CGRectIsEmpty(near)) return CGRectMake(all.origin.x, all.origin.y, 0, 0);
    if (all.size.width <= LARGE && all.size.height <= LARGE) return all;
    /* In a view that is made tiny much is in sight, but nothing of it can be read. */
    near.size.width = MIN(near.size.width, 2 * LARGE);
    near.size.height = MIN(near.size.height, 2 * LARGE);
    return CGRectIntegral(near);
}

static void set_ink(BNView *v, CGRect all, BOOL redraw) {
    CGRect at = worth(v, all);
    v->ink_all = all;
    v->partly = !CGRectEqualToRect(at, all);
    if (!CGSizeEqualToSize(at.size, v->ink.bounds.size) || (v->partly && !CGRectEqualToRect(at, v->ink.frame))) redraw = YES;
    double scale = bn_scale(), sharp = 1;
    for (BNView *s = bn_parent(v); s; s = bn_parent(s)) if (s->holder) sharp *= s->sharp;
    /* No side gets more pixels than a large view has anyway. */
    if (sharp > 1) scale = MAX(scale, MIN(scale * sharp, LARGE / MAX(MAX(at.size.width, at.size.height), 1)));
    v->ink.contentsScale = scale;
    v->ink.frame = at;
    if (CGRectIsEmpty(at)) v->ink.contents = nil; else if (redraw) [v->ink setNeedsDisplay];
}

/* Draws what came near and drops what is far away by now. */
static void look_around(void) {
    int how = sight;
    sight = SAME;
    if (how == SAME) return;
    for (BNView *v in inked) {
        if (v->partly) {
            CGRect need = CGRectIntersection(v->ink_all, seen(v));
            if (!CGRectIsEmpty(need) && !CGRectContainsRect(v->ink.frame, need)) set_ink(v, v->ink_all, NO);
        } else if (how == SCROLLED && !CGRectIntersectsRect(v->ink_all, CGRectInset(in_sight(v), -MARGIN, -MARGIN))) {
            set_ink(v, v->ink_all, NO);
        }
    }
}

void bn_look_again(BNView *scroll) {
    if (scroll) {
        CGPoint p = bn_scrolled(scroll);
        if (fabs(p.x - scroll->looked.x) < MARGIN / 2 && fabs(p.y - scroll->looked.y) < MARGIN / 2) return;
        scroll->looked = p;
    }
    sight = SCROLLED;
}

static void place_ink(BNView *v, const BnLook *l, BOOL redraw) {
    if (!has_ink(v)) {
        [v->ink removeFromSuperlayer];
        v->ink = nil;
        [inked removeObject:v];
        return;
    }
    if (!v->ink) {
        BNPen *pen = [BNPen new];
        pen->view = v;
        v->ink_pen = pen;
        v->ink = [CALayer layer];
        v->ink.zPosition = -1;
        v->ink.anchorPoint = CGPointMake(0, 0);
        v->ink.delegate = pen;
        [v.layer addSublayer:v->ink];
        if (!inked) inked = [NSMutableSet set];
        [inked addObject:v];
        redraw = YES;
    }
    CGRect in = bn_inside(v), at = in;
    if (v->look.clip) {
        at = v.bounds;
        /* The corners of a large view are not worth the size of its layer. */
        if (at.size.width <= LARGE && at.size.height <= LARGE) bn_clip(v->ink, l, at.size.width, at.size.height, (BnSides){0});
        else { v->ink.mask = nil; v->ink.cornerRadius = 0; }
    } else {
        v->ink.mask = nil;
        v->ink.masksToBounds = NO;
        v->ink.cornerRadius = 0;
        if (v->text) {
            /* Letters may reach out of their lines, and lines out of the view. */
            double o = v->text.overhang;
            at = CGRectUnion(in, CGRectMake(in.origin.x + v->text->left, in.origin.y, v->text->w, v->text->h));
            at = CGRectIntegral(CGRectInset(at, -o, -o));
        }
    }
    set_ink(v, at, redraw);
}

/* iOS has no filters for layers: only a picture can be blurred, as it is drawn. */
static void soften(BNView *v, float blur) {
    if (v->kind != BN_KIND_IMAGE || v->softened == blur) return;
    v->softened = blur;
    bn_view_set_content(v, v->content);
}

static CGImageRef blurred(CGImageRef image, double radius) CF_RETURNS_RETAINED;
static CGImageRef blurred(CGImageRef image, double radius) {
    static CIContext *context;
    if (!context) context = [CIContext context];
    CIImage *whole = [CIImage imageWithCGImage:image];
    CIImage *soft = [[whole imageByClampingToExtent] imageByApplyingGaussianBlurWithSigma:radius];
    return [context createCGImage:soft fromRect:whole.extent];
}

static void place(BNView *v, BOOL redraw) {
    BnRect b = box_now(v);
    BnLook l = look_now(v);
    BNView *p = bn_parent(v);
    CGRect f = CGRectMake(sane(b.x), sane(b.y), MAX(sane(b.w), 0), MAX(sane(b.h), 0));
    if (p && p->holder) { f.origin.x -= p->look.border.left; f.origin.y -= p->look.border.top; }
    if (v->stick.sides) { CGPoint by = held_by(v, b); f.origin.x += by.x; f.origin.y += by.y; }
    if (v != bn_stage) {
        CGPoint was = v.center;
        if (set_place(v, f, l.transformed ? own_transform(&l.transform, f.size.width, f.size.height) : CGAffineTransformIdentity)) redraw = YES;
        if (sight == SAME && (redraw || !CGPointEqualToPoint(was, v.center))) sight = MOVED;
        [v->paint show:&l width:f.size.width height:f.size.height];
        if (v.alpha != l.opacity) v.alpha = MAX(0, MIN(l.opacity, 1));
    }
    soften(v, MIN(l.blur, 200));
    set_clip(v, &l);
    if (v->holder) bn_place_scroll(v);
    if (v->inner && !v->holder) bn_place_inner(v);
    if (redraw && v->text) [v->text layOut:bn_inside(v).size.width slack:0.6];
    place_ink(v, &l, redraw);
}

static NSMutableOrderedSet<BNView *> *changed;

void bn_view_change(BNView *v, BOOL redraw) {
    if (!changed) changed = [NSMutableOrderedSet orderedSet];
    v->redraw = v->redraw || redraw;
    [changed addObject:v];
}

void bn_view_forget(BNView *v) {
    [changed removeObject:v];
    [inked removeObject:v];
}

void bn_view_flush(void) {
    if (!changed.count && sight == SAME) return;
    NSArray<BNView *> *now = changed.array.copy;
    [changed removeAllObjects];
    bn_quietly(^{
        for (BNView *v in now) {
            BOOL redraw = v->redraw;
            v->redraw = NO;
            if (!v.superview) continue;
            place(v, redraw);
            v->shown = YES;
        }
        look_around();
    });
}

/* ---- content ---- */

void bn_view_set_content(BNView *v, NSData *bytes) {
    v->content = bytes;
    const uint8_t *p = bytes.length ? bytes.bytes : (const uint8_t *)"";
    BnIn in = {p, p + bytes.length, 0};
    switch (v->kind) {
    case BN_KIND_TEXT:
        v->text = [[BNText alloc] initWithText:&in];
        if (NSMaxRange(v->selected) > v->text.shown.length) v->selected = NSMakeRange(0, 0);
        bn_text_changed(v);
        break;
    case BN_KIND_IMAGE: {
        BnImage i = bn_image(&in);
        CGImageRef found = CGImageRetain(bn_load_image(bn_string(i.uri)));
        if (found && v->softened > 0) {
            CGImageRef soft = blurred(found, v->softened * (i.density > 0 ? i.density : 1));
            if (soft) { CGImageRelease(found); found = soft; }
        }
        CGImageRelease(v->image);
        v->image = found;
        break;
    }
    case BN_KIND_INPUT: bn_set_field(v, &in); break;
    case BN_KIND_CONTROL: bn_set_control(v, &in); break;
    case BN_KIND_SCROLL: bn_set_scroll(v, &in); break;
    default: break;
    }
    bn_view_change(v, YES);
}

static void draw_image(BNView *v, CGContextRef c, CGRect box) {
    BnIn in = {v->content.bytes, (const uint8_t *)v->content.bytes + v->content.length, 0};
    BnImage i = bn_image(&in);
    double density = i.density > 0 ? i.density : 1, w = (double)CGImageGetWidth(v->image) / density, h = (double)CGImageGetHeight(v->image) / density;
    if (w <= 0 || h <= 0 || box.size.width <= 0 || box.size.height <= 0) return;
    double sx = box.size.width / w, sy = box.size.height / h, k = 1;
    if (i.fit == BN_FIT_FILL) {
        w = box.size.width;
        h = box.size.height;
    } else {
        if (i.fit == BN_FIT_CONTAIN) k = MIN(sx, sy);
        else if (i.fit == BN_FIT_COVER) k = MAX(sx, sy);
        else if (i.fit == BN_FIT_SCALE_DOWN) k = MIN(1, MIN(sx, sy));
        w *= k;
        h *= k;
    }
    CGRect at = CGRectMake(box.origin.x + (box.size.width - w) / 2, box.origin.y + (box.size.height - h) / 2, w, h);
    CGContextSaveGState(c);
    CGContextClipToRect(c, box);
    CGContextSetInterpolationQuality(c, kCGInterpolationHigh);
    if (i.tint) CGContextBeginTransparencyLayer(c, NULL);
    CGContextSaveGState(c);
    /* Core Graphics draws images upwards. */
    CGContextTranslateCTM(c, at.origin.x, at.origin.y + h);
    CGContextScaleCTM(c, 1, -1);
    CGContextDrawImage(c, CGRectMake(0, 0, w, h), v->image);
    CGContextRestoreGState(c);
    if (i.tint) {
        CGColorRef k2 = bn_color(i.tint);
        CGContextSetBlendMode(c, kCGBlendModeSourceIn);
        CGContextSetFillColorWithColor(c, k2);
        CGContextFillRect(c, box);
        CGColorRelease(k2);
        CGContextEndTransparencyLayer(c);
    }
    CGContextRestoreGState(c);
}

static void draw_ink(BNView *v, CGContextRef c, CGRect part) {
    CGRect in = bn_inside(v);
    if (v->image) draw_image(v, c, in);
    if (v->kind == BN_KIND_CANVAS && v->content && in.size.width > 0 && in.size.height > 0) {
        BnIn d = {v->content.bytes, (const uint8_t *)v->content.bytes + v->content.length, 0};
        CGContextSaveGState(c);
        CGContextClipToRect(c, in);
        CGContextTranslateCTM(c, in.origin.x, in.origin.y);
        bn_canvas_paint(c, &d, UIColor.labelColor, NO);
        CGContextRestoreGState(c);
    }
    if (v->text) bn_with_appkit(c, ^{ [v->text drawAt:in.origin selected:v->selected in:part]; });
    if (bn_shows_hint(v)) {
        [v->hint layOut:in.size.width slack:0.6];
        bn_with_appkit(c, ^{ [v->hint drawAt:in.origin selected:NSMakeRange(0, 0) in:part]; });
    }
}
