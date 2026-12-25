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
@interface BNHolder : BN_LAYERED_VIEW {
@public
    double zoom; /* what is in it shows so many times its size */
    BOOL enlarged;
}
- (void)enlarge; /* shows `zoom` */
@end

/* How a scrolling view moves by itself: to where the app wants it, a step of the wheel further, or on after a fling. */
enum { BN_GLIDE_NONE, BN_GLIDE_TO, BN_GLIDE_WHEEL, BN_GLIDE_FLING };
typedef struct {
    uint8_t kind;
    double since;            /* in ms */
    NSPoint from, to;        /* with BN_GLIDE_FLING `to` is the speed in points a millisecond */
    double zoom_from, zoom_to;
    double began, ends, lift; /* of the wheel: see appkit_scroll.m */
} BnGlide;

#define BN_FONT NSFont
#define BN_COLOR NSColor
#include "appkit_shared.h"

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
    BOOL prose;         /* it holds words, and no address or number */

    BNHolder *wrap;     /* clips what is inside it */
    BNHolder *holder;   /* what a scrolling view scrolls */
    float extent_w, extent_h;
    BOOL scroll_x, scroll_y;
    BnScroll scroll;    /* what the app says of it */
    double zoom;        /* how many times its size it shows its content */
    BnGlide glide;
    NSPoint reported, looked;
    uint8_t moved_by, told_by;  /* BN_SCROLL_*: what the user does, and what the app was told of it */
    NSPoint told_past;
    NSPoint went, went_from;    /* how fast it goes in points a second, and from where that was measured */
    double went_at;
    BnStick stick;      /* what holds it in sight, for a view with `sides` in it */

    BnTouch touch;      /* where and how it can be pointed at */
    BOOL shares;        /* what the pointer does on it is for others as well */
    BnTyping typing;
    NSRect told_caret;  /* of a field that tells */
    NSString *told_composing;
    NSArray<NSArray<NSString *> *> *menu; /* names and labels of its own items in the menu of its text */
    NSArray<NSString *> *carried;         /* files that go along when it is dragged, or nil if nothing does */
    NSString *carried_text;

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
    double ago; /* so many milliseconds before now */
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
void bn_copy(NSString *s, NSString *html); /* to the clipboard; `html` is the same text with its look, or nil */
double bn_scale(void);
BOOL bn_is_rtl(void);    /* the system's language is written from the right */
BOOL bn_may_move(void);  /* unless the user asked for less motion */

void bn_fonts_changed(void);
void bn_wake_appkit(void); /* any loop of AppKit's gets an event that means nothing */
void bn_after_changes(void (^what)(void)); /* once bn_apply is through with its buffer */
BOOL bn_is_shown(void);  /* the app has drawn for the first time; the window may be hidden all the same */

/* appkit_app.m. The package `system` uses the first six, but not how long a logout waits. */
extern double bn_logout_seconds; /* how long a logout waits for the app */
extern id<NSApplicationDelegate> bn_companion; /* what AppKit asks an app and this host does not answer goes to it */
enum { BN_MODE_NORMAL, BN_MODE_ZOOMED, BN_MODE_FULL };
void bn_set_mode(uint8_t mode);
BOOL bn_is_turning(void); /* it is on its way into the full screen or out of it */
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
void bn_view_set_box(BNView *v, BnRect box, BnSides pad, BnStick stick);
void bn_view_set_touch(BNView *v, BnTouch touch);
BOOL bn_hold_in_sight(BNView *scroll); /* moves what sticks in it. NO if nothing does */
void bn_zoomed(BNView *scroll);       /* it has another zoom now, and letters in it get sharp */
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

/* Commands that the user's doing follows from, which the app has to hear of. */
void bn_insert(BNView *v, NSString *s); /* over what is selected, one step to undo */
void bn_end_composing(BNView *v);
void bn_dress(BNView *v);             /* what `typing` says of it is others */
void bn_say_typing(BNView *v, NSString *what);

/* appkit_scroll.m */
void bn_make_scroll(BNView *v);
void bn_set_scroll(BNView *v, BnIn *in);
void bn_place_scroll(BNView *v);
void bn_scroll_to(BNView *v, double x, double y, BOOL smooth);
void bn_zoom_to(BNView *v, double zoom, double x, double y, BOOL smooth);
void bn_zoom_by(BNView *v, double factor, NSPoint at); /* the user does; what is at `at`, in the view, stays there */
BOOL bn_glide_step(BNView *v, double now);
BOOL bn_glides(BNView *v);
void bn_stand_still(BNView *v);       /* it does not go on by itself */
NSPoint bn_scrolled(BNView *v);
BOOL bn_scrolls(BNView *v, double dx, double dy); /* whether it has a way to go so far, by the user */
void bn_scroll_by(BNView *v, double dx, double dy);
void bn_wheel_by(BNView *v, double dx, double dy); /* steps of a wheel that the app has its own way with */
void bn_fling(BNView *v);             /* goes on by itself at the speed that it has */
void bn_moved_by(BNView *v, uint8_t what); /* BN_SCROLL_*: what the user does with it now */
void bn_say_scrolling(BNView *v);     /* if there is something new to say */
void bn_reveal(BNView *v);
double bn_zoom_of(BNView *v);         /* how many times its size it shows, for all the views that scroll around it */

/* appkit_gesture.m: the wheel, two fingers on a trackpad, and pens. The numbers come out of AppKit's events, and the
 * checks make them up. */
typedef struct {
    NSPoint at;              /* in the window */
    double dx, dy;           /* as AppKit has them: above 0 shows what is further up */
    BOOL precise;
    NSEventPhase phase, momentum;
    NSEventModifierFlags mods;
    NSEvent *event;          /* or nil for a check */
} BnTurn;
void bn_wheel(BnTurn t);
void bn_pinch(NSPoint at, double grows, double turns, NSEventPhase phase, BOOL turning);
void bn_smart_zoom(NSPoint at);
void bn_gesture_forget(BNView *v);
typedef struct { uint8_t what; double pressure, tilt_x, tilt_y; } BnPen; /* BN_POINTS_* */
BnPen bn_pen(NSEvent *e);

/* appkit_keys.m: keys that the app has first. */
void bn_take_keys(NSArray<NSArray *> *keys); /* each its modifiers and its name */
void bn_type_goes_to(uint64_t id);
BOOL bn_key_first(NSEvent *e);        /* it waits for the app now, or for those that do */
BOOL bn_is_composing(BNView *v);      /* an input method is at work in it */
void bn_key_passed(BOOL on);          /* the app's answer to the first that waits */
BOOL bn_is_passed(NSEvent *e);        /* the app has seen it and has no use for it */
BOOL bn_types_elsewhere(NSEvent *e);  /* an input method began with it, in the field that typing goes to */
NSEvent *bn_event(void);              /* the one being handled */
void bn_keys_end(void);

/* appkit_goods.m: what is dragged in, pasted and dragged out. */
NSString *bn_goods_in(NSPasteboard *board, double most); /* as BN_EV_PASTED has it, or nil if there is nothing */
NSArray *bn_drag_types(void);
NSDragOperation bn_drag(id<NSDraggingInfo> info, BOOL over);
BOOL bn_drop(id<NSDraggingInfo> info);
void bn_take_drop(BOOL yes);
void bn_goods_forget(BNView *v);
BOOL bn_carry(BNView *v, NSEvent *e); /* begins to drag what `v` carries out of the window */

/* appkit_menu.m: the menu of a text. */
NSMenu *bn_text_menu(BNView *v);      /* of one that can be selected, or that the app draws and types into */
void bn_add_own_items(NSMenu *m, BNView *v);
void bn_open_text_menu(BNView *v, NSEvent *e);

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
NSString *bn_key_name(NSEvent *e);    /* as on the web, or nil if it has none */
uint32_t bn_mods(NSEventModifierFlags f);
void bn_send_waiting_key(NSEvent *e); /* to the app, which has to answer */
BNView *bn_focused(void);
BNView *bn_focused_before(void);      /* when the last press began */
BOOL bn_types(BNView *v);             /* an editor that the app draws */
void bn_take_finger(uint32_t finger, BNView *node); /* what else the pointer did is over */
void bn_let_go(NSPoint in_window);    /* the release went elsewhere */
NSString *bn_place(NSPoint in_window); /* there, for the text of an event */
BNView *bn_usable(BNView *v);         /* the nearest outwards that is not disabled */
void bn_edit_by_key(BNView *v, NSString *name, uint32_t mods); /* what a menu asks of an editor that the app draws */
NSString *bn_place_name(unsigned short code); /* of a key, as KeyboardEvent.code has it, or @"" */
void bn_apply_focus(BNView *v);       /* the app gives it */
BOOL bn_has_focus(BNView *v);         /* itself or something inside it */
void bn_drop_focus(BNView *v);        /* AppKit would pass it on to a view of its own choice */
void bn_focus_changed(void);
BOOL bn_focus(BNView *v);
BOOL bn_move_focus(BOOL back);
void bn_show_cursor(void);
void bn_stop_composing(BNView *v);    /* what an input method composes in it is dropped */
void bn_type_at(BNView *v, NSRect caret);
void bn_ask_for_key(BNView *v, NSString *name); /* assistive tools ask for more or for less */

/* appkit_hint.m */
void bn_hint_for(BNView *v);          /* the pointer is on it now, or on nothing with nil */
void bn_hint_gone(BNView *v);         /* it is gone or shows something else; with nil whatever it is */

/* appkit_table.m */
int bn_table_allows(BNView *v, SEL s); /* whether that is asked of it, or -1 if it is not about tables */

/* appkit_access.m */
void bn_view_set_access(BNView *v, BnAccess a);
void bn_view_flush_access(BNView *v); /* onto a new `inner` */
Class bn_field_cell(BOOL secret);     /* of a field, for what assistive tools are told of it */
void bn_text_changed(BNView *v);      /* a status or an alert around it is read out ... */
BOOL bn_act(BNView *v, NSString *name); /* has the app do one of its own actions, if there is this one */
BOOL bn_ask_for_more(BNView *v, BOOL more); /* an assistive tool does, of a number */
void bn_read_out(uint64_t since);     /* ... by this; one born later than `since` is not news */
void bn_reader_goes_to(BNView *v);    /* VoiceOver goes on from there */

#endif
