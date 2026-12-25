// Part of the iOS host, ported from nsh crates/nsh-platform-ios (Apache-2.0, Copyright 2026 Longbridge), changed.
// nsh draws these controls itself, so none of its files is the source of this one.
/* UIKit's own controls. It has no check box, so a button with one of the system's symbols is one. */
#import "uikit_host.h"
#include <math.h>

static NSString *mark(BOOL on) { return on ? @"checkmark.square.fill" : @"square"; }

static void set_title(UIButton *b, NSString *s, BOOL box) {
    UIButtonConfiguration *c = box ? UIButtonConfiguration.plainButtonConfiguration : UIButtonConfiguration.borderedButtonConfiguration;
    c.title = s;
    c.titleLineBreakMode = NSLineBreakByTruncatingTail;
    if (box) {
        c.image = [UIImage systemImageNamed:mark(b.isSelected)];
        c.imagePadding = 8;
        c.contentInsets = NSDirectionalEdgeInsetsMake(0, 0, 0, 0);
        c.baseForegroundColor = UIColor.labelColor;
        c.background.backgroundColor = UIColor.clearColor;
        UIColor *tint = b.isSelected ? nil : UIColor.secondaryLabelColor;
        c.imageColorTransformer = ^UIColor *(UIColor *given) { (void)given; return tint ?: bn_stage.tintColor ?: UIColor.systemBlueColor; };
    }
    b.configuration = c;
}

/* A bar that does not know how far it is turns as a wheel does. */
static UIView *make_control(uint8_t kind, BOOL unknown) {
    CGRect some = CGRectMake(0, 0, 120, 30);
    switch (kind) {
    case BN_CHECKBOX: {
        UIButton *b = [UIButton buttonWithType:UIButtonTypeCustom];
        b.contentHorizontalAlignment = UIControlContentHorizontalAlignmentLeading;
        return b;
    }
    case BN_SWITCH: return [[UISwitch alloc] initWithFrame:some];
    case BN_SLIDER: return [[UISlider alloc] initWithFrame:some];
    case BN_PROGRESS:
        if (!unknown) return [[UIProgressView alloc] initWithProgressViewStyle:UIProgressViewStyleDefault];
        /* fall through */
    case BN_SPINNER: {
        UIActivityIndicatorView *a = [[UIActivityIndicatorView alloc] initWithActivityIndicatorStyle:UIActivityIndicatorViewStyleMedium];
        [a startAnimating];
        return a;
    }
    default: return [UIButton buttonWithType:UIButtonTypeSystem];
    }
}

/* As large as UIKit wants it. What has no width of its own says so with a number below 0. */
static CGSize natural_size(UIView *v) {
    CGSize s = v.intrinsicContentSize, now = [v sizeThatFits:CGSizeZero];
    return CGSizeMake(s.width > 0 ? s.width : now.width, s.height > 0 ? s.height : now.height);
}

static UIView *samples[6];
void bn_forget_controls(void) { for (size_t i = 0; i < sizeof samples / sizeof *samples; i++) samples[i] = nil; }

void bn_measure_control(BnControl c, double *w, double *h, double *baseline) {
    if (c.kind >= sizeof samples / sizeof *samples) return;
    if (!samples[c.kind]) samples[c.kind] = make_control(c.kind, NO);
    UIView *s = samples[c.kind];
    BOOL worded = c.kind == BN_BUTTON || c.kind == BN_CHECKBOX;
    if (worded) set_title((UIButton *)s, bn_string(c.label), c.kind == BN_CHECKBOX);
    CGSize size = natural_size(s);
    *w = ceil(c.kind == BN_SLIDER || c.kind == BN_PROGRESS ? MAX(size.width, 120) : size.width);
    *h = ceil(size.height);
    *baseline = *h;
    if (!worded) return;
    s.frame = [s frameForAlignmentRect:CGRectMake(0, 0, *w, *h)];
    [s layoutIfNeeded];
    UILabel *words = ((UIButton *)s).titleLabel;
    double base = words.font ? CGRectGetMinY([words convertRect:words.bounds toView:s]) + words.font.ascender : 0;
    if (base > 0 && base <= *h) *baseline = base;
}

@implementation BNView (Control)
- (void)pressed:(id)sender { (void)sender; bn_say(self, (BnEvent){.kind = BN_EV_PRESS, .a = 1}); }
- (void)checked:(UIButton *)b {
    b.selected = !b.isSelected;
    set_title(b, b.configuration.title, YES);
    bn_speak(self);
    bn_say(self, (BnEvent){.kind = BN_EV_TOGGLE, .a = b.isSelected});
}
- (void)switched:(UISwitch *)s { bn_say(self, (BnEvent){.kind = BN_EV_TOGGLE, .a = s.isOn}); }
- (void)slid:(UISlider *)s { bn_say(self, (BnEvent){.kind = BN_EV_NUMBER, .a = s.value}); }
@end

static void hear(BNView *v) {
    if (![v->inner isKindOfClass:[UIControl class]]) return;
    UIControl *c = (UIControl *)v->inner;
    switch (v->control) {
    case BN_BUTTON: [c addTarget:v action:@selector(pressed:) forControlEvents:UIControlEventPrimaryActionTriggered]; break;
    case BN_CHECKBOX: [c addTarget:v action:@selector(checked:) forControlEvents:UIControlEventPrimaryActionTriggered]; break;
    case BN_SWITCH: [c addTarget:v action:@selector(switched:) forControlEvents:UIControlEventValueChanged]; break;
    case BN_SLIDER: [c addTarget:v action:@selector(slid:) forControlEvents:UIControlEventValueChanged]; break;
    default: break;
    }
}

void bn_set_control(BNView *v, BnIn *in) {
    BnControl c = bn_control(in);
    if (in->bad) return;
    BOOL unknown = c.kind == BN_PROGRESS && c.value < 0, turns = [v->inner isKindOfClass:[UIActivityIndicatorView class]];
    if (!v->inner || v->control != c.kind || (c.kind == BN_PROGRESS && unknown != turns)) {
        bn_set_inner(v, make_control(c.kind, unknown));
        v->control = c.kind;
        hear(v);
        bn_enable_inner(v, bn_enabled(v));
    }
    v->silent = YES;
    /* If the user moved on, the app answers that next. */
    BOOL ahead = bn_is_waiting(v, c.kind == BN_SLIDER ? BN_EV_NUMBER : BN_EV_TOGGLE);
    switch (c.kind) {
    case BN_BUTTON: set_title((UIButton *)v->inner, bn_string(c.label), NO); break;
    case BN_CHECKBOX:
        if (!ahead) ((UIButton *)v->inner).selected = c.value != 0;
        set_title((UIButton *)v->inner, bn_string(c.label), YES);
        break;
    case BN_SWITCH: {
        UISwitch *s = (UISwitch *)v->inner;
        if (!ahead && s.isOn != (c.value != 0)) [s setOn:c.value != 0 animated:v->shown && bn_may_move()];
        break;
    }
    case BN_SLIDER: {
        UISlider *s = (UISlider *)v->inner;
        s.minimumValue = (float)c.lo;
        s.maximumValue = (float)MAX(c.hi, c.lo);
        if (!ahead && !s.isTracking && s.value != (float)c.value) s.value = (float)c.value;
        break;
    }
    case BN_PROGRESS: if (!unknown) ((UIProgressView *)v->inner).progress = (float)MIN(c.value, 1); break;
    default: break;
    }
    v->silent = NO;
    bn_speak(v);
}

void bn_place_control(BNView *v) {
    CGRect in = bn_inside(v);
    if ([v->inner isKindOfClass:[UIActivityIndicatorView class]]) {
        UIActivityIndicatorView *a = (UIActivityIndicatorView *)v->inner;
        UIActivityIndicatorViewStyle style = MIN(in.size.width, in.size.height) >= 36 ? UIActivityIndicatorViewStyleLarge : UIActivityIndicatorViewStyleMedium;
        if (a.activityIndicatorViewStyle != style) a.activityIndicatorViewStyle = style;
        a.bounds = (CGRect){CGPointZero, [a sizeThatFits:CGSizeZero]};
        a.center = CGPointMake(CGRectGetMidX(in), CGRectGetMidY(in));
        return;
    }
    /* One that needs more height than it gets stays centered. */
    CGSize own = natural_size(v->inner);
    double w = v->control == BN_SWITCH ? own.width : in.size.width;
    double x = v->control == BN_SWITCH && bn_is_rtl() ? CGRectGetMaxX(in) - w : in.origin.x;
    CGRect f = [v->inner frameForAlignmentRect:CGRectMake(x, in.origin.y + (in.size.height - own.height) / 2, w, own.height)];
    if (!CGRectEqualToRect(f, v->inner.frame)) v->inner.frame = f;
}

BOOL bn_press_control(BNView *v) {
    if (!v->inner || v->control > BN_SWITCH || !bn_enabled(v) || !bn_reached(v)) return NO;
    if (v->control == BN_SWITCH) {
        UISwitch *s = (UISwitch *)v->inner;
        [s setOn:!s.isOn animated:bn_may_move()];
        [v switched:s];
    } else {
        [(UIControl *)v->inner sendActionsForControlEvents:UIControlEventPrimaryActionTriggered];
    }
    return YES;
}

/* A twentieth of the way with every press of an arrow key. */
BOOL bn_step_control(BNView *v, BOOL up) {
    if (v->control != BN_SLIDER || !v->inner || !bn_enabled(v)) return NO;
    UISlider *s = (UISlider *)v->inner;
    float was = s.value;
    s.value = was + (s.maximumValue - s.minimumValue) / (up ? 20 : -20);
    if (s.value != was) [v slid:s];
    return YES;
}
