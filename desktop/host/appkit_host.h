/* What the files of the AppKit host share. */
#ifndef BLOOD_NATIVE_APPKIT_HOST_H
#define BLOOD_NATIVE_APPKIT_HOST_H

#include "native_host.h"
#import <AppKit/AppKit.h>
#import <objc/runtime.h>
#ifdef GNUSTEP
#import "appkit_gnustep.h"
#else
#import <CoreText/CoreText.h>
#import <QuartzCore/QuartzCore.h>
#define BN_LAYERED_VIEW NSView
#endif

@class BNView, BNLook;

/* Holds the children of a view that scrolls or clips: flipped, with nothing of its own. */
@interface BNHolder : BN_LAYERED_VIEW
@end

/* The text of one node, laid out once and drawn as it was measured. */
@interface BNText : NSObject {
@public
    BnText head;
    NSString *plain;  /* as the app gave it */
    double w, h, baseline;
}
- (instancetype)initWithText:(BnIn *)in;
- (instancetype)initWithString:(NSString *)s style:(BnTextStyle)t align:(uint8_t)align;
/* Breaks the lines; a width below 0 leaves them as long as they are. Sizes are rounded to pixels
 * after measuring: with a little `slack` the lines break as they did then. */
- (void)layOut:(double)width slack:(double)slack;
- (NSUInteger)lines;
/* How far ink may reach beyond the box of the lines. */
- (double)overhang;
- (void)drawAt:(NSPoint)p selected:(NSRange)range;
- (NSUInteger)indexAt:(NSPoint)p;
- (NSRange)wordAt:(NSUInteger)i clicks:(NSInteger)clicks;
- (NSString *)shown;
@end

/* The view behind every node. Layers of its own draw its look, below and above those of its
 * children; `inner` is AppKit's own view where the node is one. */
@interface BNView : BN_LAYERED_VIEW <NSTextFieldDelegate, NSTextViewDelegate, CALayerDelegate> {
@public
    uint64_t nid, parent_id;
    uint32_t kind, layer_no, wants;
    BnRect box;
    BnSides pad;
    BnLook look;

    /* While something changes over time: where it started and when, in ms. */
    BnLook from;
    BnRect from_box;
    BnShadow *mixed;  /* room for the shadows in between */
    BOOL easing, shown;
    double since;
    float progress;

    NSData *content;
    BNText *text, *hint;
    NSRange selected; /* of `text`, while it has the focus */
    CGImageRef image;
    NSString *uri;

    NSView *inner;
    NSView *edit;       /* the text field or text view inside `inner` */
    uint8_t control;    /* BN_BUTTON and so on */
    BOOL silent;        /* the app itself is changing `inner` */
    NSRange caret;      /* of a field that is not being edited */
    BOOL chosen;        /* the app chose it, so it holds when the focus comes */
    NSDictionary *extras; /* attributes that a field does not have of its own */
    uint32_t max_len;

    BNHolder *wrap;     /* clips what is inside it */
    BNHolder *holder;   /* what a scrolling view scrolls */
    float extent_w, extent_h;
    BOOL scroll_x, scroll_y, bars;
    double glide_since;
    NSPoint glide_from, glide_to, reported;

    BNLook *paint;
    CALayer *ink;       /* text, image and drawing */
    id ink_pen;         /* draws it */
    BOOL redraw, bent;  /* out of date; has a transform that a frame cannot express */
    BnAccess access;    /* its strings are not kept: see the three below */
    NSString *access_label, *access_hint, *access_value;
    BOOL hovered, active, focused;
    NSString *marked;   /* what an input method has not ended yet */
}
@end

@interface BNView (Input)
- (NSComparisonResult)compareInTree:(BNView *)other;
@end
@interface BNView (Field)
- (void)slid:(id)sender;
@end

typedef struct {
    uint8_t kind;
    uint64_t id;
    double a, b, c, d;
    uint32_t mods, code;
    const char *text;
} BnEvent;

/* appkit.m */
void bn_push(BnEvent ev);
extern NSWindow *bn_window;
extern BNView *bn_stage; /* holds the page and the overlays */
BNView *bn_find(uint64_t id);
void bn_push_env(void);
void bn_surroundings_changed(void);
void bn_move(BNView *v); /* steps its easing and gliding with every frame until both are over */
NSString *bn_string(BnStr s);
double bn_scale(void);
BOOL bn_may_move(void);  /* unless the user asked for less motion */

/* appkit_view.m */
void bn_view_set_look(BNView *v, BnLook look);
void bn_view_set_box(BNView *v, BnRect box, BnSides pad);
void bn_view_set_content(BNView *v, NSData *bytes);
void bn_view_change(BNView *v, BOOL redraw); /* its look or content is out of date */
void bn_view_flush(void);             /* brings all of these up to date */
BOOL bn_view_step(BNView *v, double now); /* NO once at rest */
NSView *bn_nest(BNView *v);           /* takes the children */
BNView *bn_parent(BNView *v);         /* nil at the top */
NSArray<BNView *> *bn_children(BNView *v);
CGAffineTransform bn_to_parent(BNView *v); /* where the view is on screen, from its space to its parent's */
BOOL bn_enabled(BNView *v);
NSRect bn_inside(BNView *v);          /* within border and padding */
void bn_quietly(void (^change)(void)); /* without Core Animation's own animations */

/* appkit_look.m */
@interface BNLook : NSObject
- (instancetype)initOn:(CALayer *)host;
- (void)show:(const BnLook *)l width:(double)w height:(double)h;
@end
CGColorRef bn_color(uint32_t c) CF_RETURNS_RETAINED;
NSColor *bn_ns_color(uint32_t c);
/* The outline of a view, `grow` larger on every side. */
CGMutablePathRef bn_outline(const BnLook *l, double w, double h, double grow) CF_RETURNS_RETAINED;
/* Rounds and clips `layer`, which has the size of the view less `inset` on every side. */
void bn_clip(CALayer *layer, const BnLook *l, double w, double h, BnSides inset);
BnStop *bn_unroll(const BnGradient *g, double reach, int *n);

/* appkit_text.m */
NSFont *bn_font(BnTextStyle t);
double bn_line_height(NSFont *f);
NSString *bn_cased(NSString *s, uint8_t text_case, BOOL *inside_word);
void bn_with_appkit(CGContextRef c, void (^draw)(void));

/* appkit_field.m */
void bn_set_field(BNView *v, BnIn *in);
void bn_set_control(BNView *v, BnIn *in);
void bn_measure_control(BnControl c, double *w, double *h, double *baseline);
void bn_place_inner(BNView *v);
BOOL bn_type(BNView *v, NSString *s); /* as the user would */
void bn_select(BNView *v, NSUInteger from, NSUInteger to);
void bn_edit_begins(BNView *v, BOOL tabbed); /* it was given the focus, by the Tab key or by the app */
NSString *bn_field_text(BNView *v);
NSRange bn_field_caret(BNView *v);
void bn_enable_inner(BNView *v, BOOL on);
void bn_press_control(BNView *v);
void bn_set_number(BNView *v, double value);

/* appkit_scroll.m */
void bn_make_scroll(BNView *v);
void bn_set_scroll(BNView *v, BnIn *in);
void bn_place_scroll(BNView *v);
void bn_scroll_to(BNView *v, double x, double y, BOOL smooth);
BOOL bn_glide_step(BNView *v, double now);
NSPoint bn_scrolled(BNView *v);
BOOL bn_scrolls(BNView *v, NSEvent *e);
void bn_reveal(BNView *v);

/* appkit_input.m */
@interface BNWindow : NSWindow <NSWindowDelegate>
@end
/* Holds the page and the overlays, and hands on what the pointer does. */
@interface BNStage : BNView
@end
BNView *bn_owner(NSResponder *r);
BNView *bn_hit(NSPoint in_window);    /* nil outside of every node */
NSPoint bn_local(BNView *v, NSPoint in_window);
NSRect bn_on_stage(BNView *v);
void bn_hover_again(void);            /* views moved under a resting pointer */
void bn_settle(void);                 /* does what bn_hover_again asked for */
void bn_set_hovered(BNView *v, BOOL on);
void bn_forget(BNView *v);            /* it is gone */
BOOL bn_send_key(NSString *name, uint32_t mods, BOOL down, BOOL repeat);
void bn_key(NSEvent *e);
BOOL bn_command_key(void);            /* the key being handled is none that a field uses */
void bn_focus_changed(void);
BOOL bn_focus(BNView *v);
BOOL bn_move_focus(BOOL back);
BNView *bn_top_overlay(void);
NSDragOperation bn_drag(id<NSDraggingInfo> info, BOOL over);
BOOL bn_drop(id<NSDraggingInfo> info);
void bn_show_cursor(void);

/* appkit_canvas.m */
/* `up`: the context itself counts upwards, below the transform that turns it. */
void bn_canvas_paint(CGContextRef c, BnIn *in, NSColor *ink, BOOL up);
CGImageRef bn_load_image(NSString *path) CF_RETURNS_NOT_RETAINED;

/* appkit_access.m */
void bn_view_set_access(BNView *v, BnAccess a);
void bn_view_flush_access(BNView *v); /* onto a new `inner` */
void bn_text_changed(BNView *v);      /* a status or an alert around it is read out ... */
void bn_read_out(void);               /* ... by this */

#endif
