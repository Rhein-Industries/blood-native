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
- (void)drawAt:(NSPoint)p selected:(NSRange)range in:(NSRect)part;
- (NSUInteger)indexAt:(NSPoint)p;
- (NSString *)linkAt:(NSPoint)p;      /* nil where there is none */
- (void)eachLink:(void (^)(NSString *link, NSString *words))use;
/* The links and what is between them, in order. `range` is of what is shown, and empty for what was
 * cut away; `link` is nil between them. */
- (void)eachPart:(void (^)(NSString *link, NSString *words, NSRange range))use;
- (NSRect)boxOf:(NSRange)range;       /* around all of it, over several lines too */
- (NSRange)wordAt:(NSUInteger)i clicks:(NSInteger)clicks;
/* Where the end of a selection goes from `at`. `x` is how far across a movement from line to line
 * began, or below 0. */
- (NSUInteger)from:(NSUInteger)at by:(BnStep)step back:(BOOL)back across:(double *)x;
- (BOOL)rightToLeft:(NSUInteger)at;   /* the paragraph there */
- (NSString *)shown;
- (BOOL)hides;                       /* more than line breaks was cut away */
@end

/* The view behind every node. Layers of its own draw its look, below and above those of its
 * children; `inner` is AppKit's own view where the node is one. */
@interface BNView : BN_LAYERED_VIEW <NSTextFieldDelegate, NSTextViewDelegate, CALayerDelegate> {
@public
    uint64_t nid, parent_id, born; /* `born` tells it from an earlier view with the same id */
    uint32_t kind, layer_no, wants, depth;
    __unsafe_unretained BNView *up; /* the parent, which is never gone before its children are */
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
    NSUInteger fixed, moving; /* its ends: the one where it began, and the one that keys and the pointer move */
    double across;    /* see [BNText from:by:back:across:] */
    CGImageRef image;
    NSString *uri;

    NSView *inner;
    NSView *edit;       /* the text field or text view inside `inner` */
    uint8_t control;    /* BN_BUTTON and so on */
    BOOL silent;        /* the app itself is changing `inner`, or the view is gone */
    NSRange caret;      /* of a field that is not being edited */
    BOOL chosen;        /* the app chose it, so it holds when the focus comes */
    NSString *known;    /* the text that the app has or was told of */
    NSString *held;     /* what the app wants while an input method is at work */
    BOOL composing;     /* a check plays the input method */
    NSDictionary *extras; /* attributes that a field does not have of its own */
    uint32_t max_len;
    BOOL read_only;

    BNHolder *wrap;     /* clips what is inside it */
    BNHolder *holder;   /* what a scrolling view scrolls */
    float extent_w, extent_h;
    BOOL scroll_x, scroll_y, bars;
    double glide_since;
    NSPoint glide_from, glide_to, reported, looked;

    BNLook *paint;
    CALayer *ink;       /* text, image and drawing */
    id ink_pen;         /* draws it */
    BOOL redraw, bent;  /* out of date; has a transform that a frame cannot express */
    NSRect ink_all;     /* where there is something to draw */
    BOOL partly;        /* `ink` does not cover all of it */
    BnAccess access;    /* its strings are not kept: see the three below */
    NSString *access_label, *access_hint, *access_value, *access_more, *access_id;
    uint8_t told;       /* which of these three `inner` has */
    NSArray<NSArray<NSString *> *> *actions; /* names and labels of what else can be done with it */
    NSMutableArray *columns; /* of a table, for VoiceOver */
    NSString *told_text;     /* what the app draws as a text, or nil, and what is selected in it */
    NSRange told_selected;
    NSUInteger told_before;  /* the characters before that part */
    NSArray *told_lines;     /* for each a range and its box */
    BOOL hovered, active, focused;
    NSString *marked;   /* what an input method has not ended yet */
    NSRange marked_part; /* what of it is worked on */
    NSRect type_at;     /* the app's caret, for the window of the input method */
    BOOL types_at;      /* the app has said where that is */
    BNText *spans_of;   /* the text that `spans` are parts of */
    NSArray *spans;     /* its links and what is between them, for VoiceOver */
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
    NSString *text;
} BnEvent;

/* appkit.m */
void bn_push(BnEvent ev);
void bn_say(BNView *v, BnEvent ev);  /* about `v`, unless it is gone */
BOOL bn_is_waiting(BNView *v, uint8_t kind); /* whether the app has yet to hear of a newer change */
extern NSWindow *bn_window;
extern BNView *bn_stage; /* holds the page and the overlays */
extern BOOL bn_applying; /* the app's changes are being made */
BNView *bn_find(uint64_t id);
void bn_push_env(void);
void bn_sized(void);     /* the window has another size */
void bn_surroundings_changed(void);
void bn_move(BNView *v); /* steps its easing and gliding with every frame until both are over */
NSString *bn_string(BnStr s);
void bn_copy(NSString *s); /* to the clipboard */
double bn_scale(void);
BOOL bn_is_rtl(void);    /* the system's language is written from the right */
BOOL bn_may_move(void);  /* unless the user asked for less motion */

void bn_fonts_changed(void);
void bn_wake_appkit(void); /* any loop of AppKit's gets an event that means nothing */
void bn_after_changes(void (^what)(void)); /* once bn_apply is through with its buffer */
BOOL bn_is_shown(void);  /* the app has drawn for the first time; the window may be hidden all the same */

/* appkit_app.m. The package `system` uses the first five. */
extern double bn_logout_seconds; /* how long a logout waits for the app */
extern id<NSApplicationDelegate> bn_companion; /* what AppKit asks an app and this host does not answer goes to it */
enum { BN_MODE_NORMAL, BN_MODE_ZOOMED, BN_MODE_FULL };
void bn_set_mode(uint8_t mode);
void bn_show_window(BOOL on); /* to the front, or away while the app runs on */
void bn_set_menu_bar(NSMenu *bar, NSMenu *window); /* `window` lists the windows. With nil the standard menus */
void bn_app_begin(NSString *name); /* before the first window */
void bn_app_end(void);             /* the window closes */
void bn_tell_surroundings(void);   /* all there is to know, to an app that just opened its window */
void bn_tell_look(void);           /* the system's colors are others */
void bn_window_turns(BOOL now);    /* it begins to fill the screen or to leave it, or is done with that */
void bn_leave_loops(void);         /* the app wants to end */
BOOL bn_app_command(uint8_t op, BnIn *in); /* NO for an operation that is not about the app */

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
void bn_look_again(BNView *scroll);   /* this one, or all with nil, shows other parts now */
void bn_view_forget(BNView *v);       /* it is gone */
void bn_hold_still(BNView *v);        /* its control turns no longer */
NSRect bn_inside(BNView *v);          /* within border and padding */
BOOL bn_is_bent(BNView *v);           /* AppKit does not know where it is on screen: it is scaled or turned */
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
void bn_forget_fonts(void);           /* others may be there now */
NSString *bn_cased(NSString *s, uint8_t text_case, BOOL *inside_word);
void bn_with_appkit(CGContextRef c, void (^draw)(void));

/* appkit_field.m */
void bn_set_field(BNView *v, BnIn *in);
void bn_set_control(BNView *v, BnIn *in);
void bn_measure_control(BnControl c, double *w, double *h, double *baseline);
void bn_place_inner(BNView *v);
NSText *bn_line_editor(NSText *made, id field); /* what edits `field`: `made`, a new one, or nil for AppKit's */
BOOL bn_type(BNView *v, NSString *s); /* as the user would */
void bn_select(BNView *v, NSUInteger from, NSUInteger to);
/* The mouse in a field or a control that is scaled or turned, which AppKit looks for elsewhere. */
void bn_bent_down(BNView *v, NSEvent *e);
void bn_bent_moved(BNView *v, NSEvent *e);
void bn_bent_up(BNView *v, NSEvent *e); /* or it was taken away, with nil */
void bn_bent_menu(BNView *v, NSEvent *e);
void bn_edit_begins(BNView *v, BOOL tabbed); /* it was given the focus, by the Tab key or by the app */
void bn_edited(BNView *v);            /* tells the app of a new text in it */
BOOL bn_shows_hint(BNView *v);
void bn_edits_settle(void);           /* texts that waited for an input method */
void bn_compose(BNView *v, NSString *s); /* for checks: an input method shows `s` */
NSString *bn_field_text(BNView *v);
NSRange bn_field_caret(BNView *v);
void bn_enable_inner(BNView *v, BOOL on);
BOOL bn_press_control(BNView *v);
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
NSRect bn_on_screen(BNView *v, NSRect r); /* `r` in the space of the view */
NSRect bn_in_sight(BNView *v);        /* the whole window, in the space of the view */
void bn_hover_again(void);            /* views moved under a resting pointer */
void bn_settle(void);                 /* does what bn_hover_again asked for */
void bn_set_hovered(BNView *v, BOOL on);
void bn_forget(BNView *v);            /* it is gone */
void bn_unwanted(BNView *v);          /* what it wants to hear of has changed */
void bn_type_key(NSString *name, uint32_t mods); /* down and up again, as the user would */
BOOL bn_reached(BNView *v);           /* not behind a modal overlay */
BOOL bn_press(BNView *v);
BOOL bn_open_context(BNView *v);      /* not with the pointer: at the lower corner */
BOOL bn_press_link(BNView *v, NSString *link);
void bn_key(NSEvent *e);
BOOL bn_command_key(void);            /* the key being handled is none that a field uses */
NSString *bn_place_name(unsigned short code); /* of a key, as KeyboardEvent.code has it, or @"" */
void bn_apply_focus(BNView *v);       /* the app gives it */
BOOL bn_has_focus(BNView *v);         /* itself or something inside it */
void bn_drop_focus(BNView *v);        /* AppKit would pass it on to a view of its own choice */
void bn_focus_changed(void);
BOOL bn_focus(BNView *v);
BOOL bn_move_focus(BOOL back);
NSDragOperation bn_drag(id<NSDraggingInfo> info, BOOL over);
BOOL bn_drop(id<NSDraggingInfo> info);
void bn_show_cursor(void);
void bn_stop_composing(BNView *v);    /* what an input method composes in it is dropped */
void bn_type_at(BNView *v, NSRect caret);
void bn_ask_for_key(BNView *v, NSString *name); /* assistive tools ask for more or for less */

/* appkit_hint.m */
void bn_hint_for(BNView *v);          /* the pointer is on it now, or on nothing with nil */
void bn_hint_gone(BNView *v);         /* it is gone or shows something else; with nil whatever it is */

/* appkit_canvas.m */
/* `up`: the context itself counts upwards, below the transform that turns it. */
void bn_canvas_paint(CGContextRef c, BnIn *in, NSColor *ink, BOOL up);
CGImageRef bn_load_image(NSString *uri) CF_RETURNS_NOT_RETAINED; /* a file or a data: address */
void bn_forget_images(void);          /* those that nothing shows */

/* appkit_table.m */
int bn_table_allows(BNView *v, SEL s); /* whether that is asked of it, or -1 if it is not about tables */

/* appkit_access.m */
void bn_view_set_access(BNView *v, BnAccess a);
void bn_view_flush_access(BNView *v); /* onto a new `inner` */
void bn_text_changed(BNView *v);      /* a status or an alert around it is read out ... */
BOOL bn_act(BNView *v, NSString *name); /* has the app do one of its own actions, if there is this one */
BOOL bn_ask_for_more(BNView *v, BOOL more); /* an assistive tool does, of a number */
void bn_read_out(uint64_t since);     /* ... by this; one born later than `since` is not news */
void bn_reader_goes_to(BNView *v);    /* VoiceOver goes on from there */

#endif
