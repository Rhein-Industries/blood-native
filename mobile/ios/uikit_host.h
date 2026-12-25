/* What the files of the UIKit host share. Compile them with -fobjc-arc. */
#ifndef BLOOD_NATIVE_UIKIT_HOST_H
#define BLOOD_NATIVE_UIKIT_HOST_H

#include "../../desktop/host/bn_wire.h"
#include "../host/mobile_host.h"
#import <CoreImage/CoreImage.h>
#import <CoreText/CoreText.h>
#import <QuartzCore/QuartzCore.h>
#import <UIKit/UIKit.h>

#if !__has_feature(objc_arc)
#error "compile the UIKit host with -fobjc-arc"
#endif

@class BNView, BNLook;

/* Holds the children of a view that scrolls or clips, with nothing of its own. */
@interface BNHolder : UIView
@end

#define BN_FONT UIFont
#define BN_COLOR UIColor
/* The code behind this is that of the host for macOS: see uikit_names.h. */
#include "../../desktop/host/appkit_shared.h"

/* The view behind every node. Its anchor is its upper left corner, so its center is where it is.
 * Layers of its own draw its look, below and above those of its children; `inner` is UIKit's own
 * view where the node is one. */
@interface BNView : UIView <UITextFieldDelegate, UITextViewDelegate> {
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
    NSRange selected; /* of `text` */
    CGImageRef image;
    float softened;   /* how far `image` is blurred */

    UIView *inner;
    UIView *edit;       /* the text field or text view, which is `inner` as well */
    uint8_t control;    /* BN_BUTTON and so on */
    BOOL silent;        /* the app itself is changing `inner`, or the view is gone */
    NSRange caret;      /* what the app chose in a field that is not being edited */
    BOOL chosen;
    NSString *known;    /* the text that the app has or was told of */
    NSString *held;     /* what the app wants while an input method is at work */
    NSDictionary *extras; /* the attributes of a text view */
    uint32_t max_len;
    BOOL read_only, one_line;
    UIView *typer;      /* hears the keyboard for a node that draws its own text */
    CGRect type_at;     /* where the app draws its caret */
    BnTyping typing;    /* what typing here is like: see uikit_typing.m */
    BOOL typed;         /* the app has said so */
    uint8_t purpose;    /* of a field, for one whose app has not */
    uint32_t caret_color, selection_color; /* of its text, 0 for none */
    BOOL inserting;     /* the change on its way is none that a key makes */
    BOOL dress_late;    /* the keyboard is another one once an input method is done */
    NSString *told_composing;
    CGRect told_caret;
    NSArray<NSArray<NSString *> *> *menu; /* own items for selected text: the name of each and what the user reads */

    BNHolder *wrap;     /* clips what is inside it */
    BNHolder *holder;   /* what a scrolling view scrolls */
    float extent_w, extent_h;
    BOOL scroll_x, scroll_y, bars, by_user;
    BnScroll scroll;    /* as the app wants it */
    uint8_t moved_by;   /* BN_SCROLL_*, as the app was told */
    CGPoint past, speed; /* how far it is pulled past an edge, and how fast it goes, in points a second */
    double sharp;       /* what is drawn in it is as sharp as it needs at so many times its size */
    UIEdgeInsets bar_inset;
    double glide_since;
    CGPoint glide_from, glide_to, reported, looked;
    double zoom_from, zoom_to; /* of a glide, 0 if it does not zoom */
    BnStick stick;      /* holds it in sight */

    BnTouch touch;      /* what fingers do on it */
    BOOL shares;        /* it hears of fingers and leaves them to others as well */
    NSArray<NSString *> *carried; /* files and a text that go along when it is dragged out, or nil */
    NSString *carried_text;

    BNLook *paint;
    CALayer *ink;       /* text, image and drawing */
    id ink_pen;         /* draws it */
    BOOL redraw;        /* out of date */
    CGRect ink_all;     /* where there is something to draw */
    BOOL partly;        /* `ink` does not cover all of it */
    BnAccess access;    /* its strings and actions are not kept: see below */
    NSString *access_label, *access_hint, *access_value, *access_more;
    NSArray<NSArray<NSString *> *> *access_actions; /* the name of each and what the user hears */
    id spoken;          /* stands for the node where VoiceOver sees others inside it */
    BOOL told;          /* `inner` speaks the value that the app gave */
    BOOL hovered, active, focused;
}
@end

typedef struct {
    uint8_t kind;
    uint64_t id;
    double a, b, c, d;
    uint32_t mods, code;
    const char *text;
    BOOL apart; /* a later one like it does not take its place */
} BnEvent;

/* uikit.m: the queue, the clock, the surroundings, and the changes the app makes */
extern BNView *bn_stage;    /* holds the page and the overlays; nil without a scene */
extern BOOL bn_applying;    /* the app's changes are being made */
extern BOOL bn_as_user;     /* it has something done as if the user did it, which it hears of */
void bn_begin(UIView *in, NSData *saved); /* builds the stage and makes the app if there is none yet */
void bn_close_stage(void);          /* the stage goes; the app stays */
NSData *bn_saved(void);     /* what the app wants to have when it comes back */
void bn_push(BnEvent ev);
void bn_say(BNView *v, BnEvent ev);  /* about `v`, unless it is gone */
BOOL bn_is_waiting(BNView *v, uint8_t kind); /* whether the app has yet to hear of a newer change */
void bn_run(void);          /* lets the app work off what is queued, now */
double bn_now(void);
BNView *bn_find(uint64_t id);
void bn_push_env(void);
void bn_set_active(BOOL on); /* the app is in front */
/* How much of the stage it covers, how many milliseconds it takes to get there, and the curve of UIKit's that it does it on. */
void bn_set_keyboard(double height, double ms, NSInteger curve);
double bn_keyboard(void);
void bn_surroundings_changed(void);
void bn_fonts_changed(void);
void bn_push_language(void);
void bn_move(BNView *v);    /* steps its easing and gliding with every frame until both are over */
void bn_rest(BOOL on);      /* nobody looks: the clock stands still */
NSString *bn_string(BnStr s);
void bn_copy(NSString *s);  /* to the clipboard */
double bn_scale(void);
BOOL bn_may_move(void);     /* unless the user asked for less motion */
BOOL bn_is_rtl(void);

void bn_leave_asked(uint32_t code); /* the system ends the app: tells it so at once */

/* uikit_controller.m */
/* The language that the app is in, for VoiceOver's words; nil for the one of the app's (CFBundleLocalizations) that iOS
 * picks for the user. */
void bn_set_language(NSString *tag);
NSString *bn_language(void);
void bn_words_changed(void);
void bn_nothing_asked(void); /* the app is another one: all is as if it had asked for nothing */
void bn_note_asked(void);    /* remembers what it has asked for so far, back among it ... */
void bn_asked_as_noted(void); /* ... and goes back to that */
void bn_set_title(NSString *s);
void bn_set_fullscreen(BOOL on);
void bn_set_appearance(uint8_t look);        /* 0 the system's, 1 light, 2 dark */
UIUserInterfaceStyle bn_appearance(void);
void bn_set_status_bar(uint8_t text, BOOL hidden, BOOL animated);
void bn_set_orientations(uint32_t which);    /* BN_PORTRAIT and so on, 0 for all that the app allows */

/* uikit_system.m: what surrounds the app besides its window, and what it asks of the system */
void bn_push_facts(void);    /* those that are news to the app */
void bn_push_clock(void);
void bn_watch_fold(UIView *stage);
UIEdgeInsets bn_safe_area(void); /* of the stage */
void bn_push_woke(void);
void bn_forget_facts(void);  /* the app is another one, which knows none of them */
void bn_set_background(BOOL on);
void bn_haptic(uint8_t tap); /* BN_TAP_* */
void bn_haptics_ready(void); /* the user touches the screen, so one may be due soon */
void bn_open_settings(void);

/* uikit_view.m */
void bn_view_set_look(BNView *v, BnLook look);
void bn_view_set_box(BNView *v, BnRect box, BnSides pad, BnStick stick);
void bn_hold_in_sight(BNView *scroll); /* moves what sticks in it to where it is now */
void bn_sharpen(BNView *scroll);      /* draws what is in it as sharp as its zoom asks */
void bn_view_set_content(BNView *v, NSData *bytes);
void bn_view_change(BNView *v, BOOL redraw); /* its look or content is out of date */
void bn_view_flush(void);             /* brings all of these up to date */
BOOL bn_view_step(BNView *v, double now); /* NO once at rest */
UIView *bn_nest(BNView *v);           /* takes the children */
BNView *bn_parent(BNView *v);         /* nil at the top */
NSArray<BNView *> *bn_children(BNView *v);
BOOL bn_enabled(BNView *v);
BOOL bn_hidden(BNView *v);            /* itself or something around it */
void bn_look_again(BNView *scroll);   /* this one, or all with nil, shows other parts now */
void bn_view_forget(BNView *v);       /* it is gone */
CGRect bn_inside(BNView *v);          /* within border and padding */
void bn_quietly(void (^change)(void)); /* without Core Animation's own animations */
CGRect bn_on_stage(BNView *v);
extern BOOL bn_following;             /* views move along with the keyboard */

/* uikit_field.m */
void bn_set_field(BNView *v, BnIn *in);
void bn_dress_again(BNView *v);       /* the system's ways have changed, and the text in it stays */
void bn_place_inner(BNView *v);
void bn_set_inner(BNView *v, UIView *inner);
void bn_select(BNView *v, NSUInteger from, NSUInteger to);
void bn_edit_begins(BNView *v, BOOL tabbed); /* it was given the focus, by the Tab key or by the app */
BOOL bn_shows_hint(BNView *v);
void bn_edits_settle(void);           /* texts that waited for an input method */
CGRect bn_caret_on_stage(BNView *v);  /* or the whole field, where that is not known */
void bn_enable_inner(BNView *v, BOOL on);
void bn_type(BNView *v, NSString *s); /* over what is selected, as if the user had */
NSString *bn_selected_text(BNView *v);
void bn_caret_moved(BNView *v);       /* tells the app where it is, if that is news to it */
BOOL bn_composes(BNView *v);          /* an input method is at work in it */

/* uikit_typing.m */
void bn_set_typing(BNView *v, BnIn *in);
void bn_dress(BNView *v);             /* the keyboard, what the system fills in, and the colors */
void bn_say_typing(BNView *v, NSString *what);
void bn_say_composing(BNView *v, NSString *s);
void bn_select_if_asked(BNView *v);   /* it just got the focus */
BOOL bn_sends_by_return(BNView *v);
void bn_set_menu(BNView *v, BnIn *in);
UIMenu *bn_menu_with_own(BNView *v, NSArray<UIMenuElement *> *s, NSString *selected);
void bn_edit(uint8_t what, BNView *v);
void bn_end_composing(BNView *v);
/* Tells the app what is on the clipboard, if it asked for that. NO if the text of it is still to be pasted. */
BOOL bn_paste(BNView *v);
BOOL bn_can_paste(BNView *v);

/* uikit_goods.m: what is dropped, pasted and dragged out */
NSString *bn_goods_on(UIPasteboard *board, double most); /* as BN_EV_PASTED has it, or nil if there is nothing */
void bn_set_carry(BNView *v, BnIn *in);
void bn_take_drop(BOOL yes);
void bn_goods_forget(BNView *v);

/* uikit_control.m */
void bn_set_control(BNView *v, BnIn *in);
BOOL bn_press_control(BNView *v);     /* a button or something that is on or off */
BOOL bn_step_control(BNView *v, BOOL up); /* a slider */
void bn_forget_controls(void);        /* their sizes are out of date */
void bn_measure_control(BnControl c, double *w, double *h, double *baseline);
void bn_place_control(BNView *v);

/* uikit_scroll.m */
@interface BNScroll : UIScrollView <UIScrollViewDelegate> {
@public
    __weak BNView *owner;
    NSTimeInterval caught; /* when a touch stopped it */
    BOOL stopped;          /* the finger on it is somebody else's for now, so it stays at `stop_at` */
    CGPoint stop_at;
    double heard;          /* when it moved last, and where it was, for its speed */
    CGPoint was;
}
@end
void bn_make_scroll(BNView *v);
void bn_set_scroll(BNView *v, BnIn *in);
void bn_place_scroll(BNView *v);
void bn_scroll_to(BNView *v, double x, double y, BOOL smooth);
BOOL bn_glide_step(BNView *v, double now);
CGPoint bn_scrolled(BNView *v);
double bn_zoomed(BNView *v);          /* how many times its size it shows its content */
void bn_zoom_to(BNView *v, double zoom, double x, double y, BOOL smooth);
BOOL bn_scrolls(BNView *v, uint8_t way); /* a finger that goes that way moves it */
/* `from` is where the finger is that belongs to `by` now. What scrolls in that stands still, but keeps the finger, for the app
 * may give it back: then this says YES. What scrolls around it lets go. */
BOOL bn_stop_scrolls(BNView *from, BNView *by, BOOL across);
void bn_free_scrolls(BNView *from);
void bn_reveal(BNView *v);
void bn_keyboard_covers(double height); /* scrolls and shifts until the caret shows */
void bn_keyboard_follows(void);       /* the same after the focus, the caret or the page has moved */
void bn_keyboard_dragged(double height); /* a finger takes it along */
void bn_soften_edges(void);           /* where something lies over what scrolls */

/* uikit_touch.m */
/* Holds the page and the overlays, and hands on what fingers and pointers do. */
@interface BNStage : BNView
@end
@interface BNStage (Goods) <UIDropInteractionDelegate, UIDragInteractionDelegate>
@end
BNView *bn_hit(CGPoint on_stage);     /* nil outside of every node */
BNView *bn_usable(BNView *v);         /* the nearest one outwards that is not disabled */
NSString *bn_place(CGPoint on_stage);
uint32_t bn_mods(UIKeyModifierFlags f);
void bn_set_touch(BNView *v, BnTouch touch);
void bn_finger_to(uint32_t finger, uint64_t node); /* as BN_OP_FINGER says */
BNView *bn_picked(void);              /* the text in which words are selected, or nil */
void bn_attach_touch(BNStage *stage);
void bn_forget(BNView *v);            /* it is gone */
void bn_unwanted(BNView *v);          /* what it wants to hear of has changed */
void bn_scroll_takes(BNView *scroll); /* fingers inside it scroll now, and do nothing else */
BOOL bn_drags(BNView *scroll);        /* a finger inside it belongs to a node in it, or selects words */
void bn_hover_again(void);            /* views moved under a resting pointer */
void bn_settle(void);                 /* does what bn_hover_again asked for */
void bn_let_go(void);                 /* of everything that is held down */
void bn_want_back(BOOL on);           /* the app has something to go back to */
BOOL bn_wants_back(void);
BOOL bn_go_back(void);                /* without a gesture; NO if nobody wants it */
void bn_show_menu(CGPoint on_stage);  /* what can be done with the selected text */
void bn_set_pressed(BNView *v, BOOL on);
BOOL bn_reached(BNView *v);           /* not behind a modal overlay */
BOOL bn_press(BNView *v);
BOOL bn_open_context(BNView *v);      /* not with a finger: at the lower corner */
BOOL bn_press_link(BNView *v, NSString *link);
NSString *bn_word(NSString *s);       /* UIKit's own word for something, in the user's language */
BNView *bn_top_overlay(void);
BNView *bn_overlay_of(BNView *v);

/* uikit_keys.m */
/* For the classes that can take the focus, so that the app hears of it. */
#define BN_TELLS_FOCUS \
    - (BOOL)becomeFirstResponder { return bn_takes(self, ^{ return [super becomeFirstResponder]; }); } \
    - (BOOL)resignFirstResponder { return bn_leaves(self, ^{ return [super resignFirstResponder]; }); }
BOOL bn_takes(UIResponder *r, BOOL (^take)(void));
BOOL bn_leaves(UIResponder *r, BOOL (^leave)(void));
extern BOOL bn_by_keys;               /* the user is at a keyboard, so the focus should show */
BNView *bn_focused(void);
BNView *bn_owner(UIResponder *r);
void bn_take_keys(BnIn *in);          /* the app has these before a field does */
void bn_pass_key(BOOL on);            /* what it says about one that waits */
void bn_take_no_keys(void);           /* the app is another one */
void bn_apply_focus(BNView *v);       /* the app gives it */
BOOL bn_focus(BNView *v);
BOOL bn_has_focus(BNView *v);         /* itself or something inside it */
void bn_drop_focus(BNView *v);
void bn_blur(void);
BOOL bn_may_take_focus(BNView *v);
void bn_focus_changed(void);
void bn_focus_settle(void);           /* the stage hears the keys when nobody else does */
void bn_let_keys_go(void);
/* Returns whether the keys were for the app and not for `in`, which takes texts, or nil. */
BOOL bn_presses(NSSet<UIPress *> *presses, BOOL down, UIView *in);
void bn_retype(BNView *v);            /* it takes typing now, or no longer */
void bn_type_at(BNView *v, CGRect at);
void bn_paste_into(BNView *v);
void bn_choice_ends(void);            /* what was selected with the edit menu may not be by now */
NSArray<UIKeyCommand *> *bn_tab_commands(void);
void bn_tab(UIKeyCommand *k);

/* uikit_access.m */
void bn_view_set_access(BNView *v, BnAccess a);
void bn_speak(BNView *v);             /* hands on to UIKit's own view what the app says about the node */
void bn_text_changed(BNView *v);      /* a status or an alert around it is read out ... */
void bn_read_out(uint64_t since);     /* ... by this; one born later than `since` is not news */
void bn_announce(NSString *s, BOOL at_once);
void bn_read_from(BNView *v);         /* VoiceOver goes on from here */
void bn_tree_changed(BNView *opened); /* views came or went; `opened` is a new overlay or nil */

#endif
