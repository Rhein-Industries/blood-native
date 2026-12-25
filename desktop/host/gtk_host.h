/* What the files of the GTK host share. */
#ifndef BLOOD_NATIVE_GTK_HOST_H
#define BLOOD_NATIVE_GTK_HOST_H

#define BN_KNOWS_RARE
#include "native_host.h"
#include "bn_element.h"
#include <gtk/gtk.h>

#define BN_TYPE_VIEW (bn_view_get_type())
G_DECLARE_FINAL_TYPE(BnView, bn_view, BN, VIEW, GtkWidget)

/* The part of a text, in bytes, that leads to an address. */
typedef struct { guint from, to; char *url; } BnLink;
typedef struct BnRule BnRule;

/* On the way to where the app wants a view scrolled, or from one step of the wheel to the next. */
typedef struct { double from_x, from_y, x, y, since, ms; float from_zoom, zoom; } BnGlide;
/* How a view that scrolls is moved: what goes on by itself, across [0] and down [1], and what the app was told. */
typedef struct {
    gboolean gliding, flinging, back[2]; /* `back`: from past an edge */
    BnGlide glide;
    double vx, vy, back_from[2], back_v[2], back_since[2]; /* points per millisecond */
    double last, rests_at;               /* when it was moved last, and when a wheel counts as over, or 0 */
    double speed_x, speed_y;             /* points per second */
    uint8_t told;
    double told_x, told_y;
} BnMotion;
/* What points at the window, how hard from 0 to 1, or below 0 if it does not say, and how far a pen leans to the
 * right and towards the user in degrees. */
typedef struct { uint8_t points; float pressure, right, down; } BnHow;

/* The widget behind every node. It draws its own look, places its children at the frames the core
 * worked out, and holds a real GTK widget in `inner` for editing, scrolling and controls. */
struct _BnView {
    GtkWidget base;
    uint64_t id, parent_id;
    guint64 born;       /* tells it from an earlier view with the same id */
    uint32_t kind, layer, wants, depth;
    uint8_t role;
    GtkWidget *awaits;  /* what it goes into, while it is not in there yet */
    BnRect frame;
    BnSides pad;
    BnStick stick;      /* what holds it in sight, for a view with `sides` in it */
    BnLook look;

    /* While something changes over time: where it started and when, 0 if at rest, and for how many
     * milliseconds it does by now. */
    BnLook from;
    BnRect from_frame;
    BnShadow *mixed;    /* the shadows on the way */
    BnRare *mixed_rare; /* and the rest of what is not in the look itself */
    gint64 since;
    double ms;
    guint tick;
    gint64 played;      /* when what goes on by itself began, 0 if nothing does */
    double played_ms;
    guint play;
    GskTransform *placed; /* where it was put in the view around it */
    float scaled;       /* by how much that makes it larger */
    gboolean tilted;    /* whether it is not upright there */
    gboolean cuts_alone; /* it cuts off what is in it without GTK's help, which would cut its shadow, too */

    /* How many views, from this one on inwards, need what is drawn behind them, and are held in sight. */
    guint behind, stuck;

    uint8_t *content;
    size_t content_len;
    PangoLayout *layout, *hint;
    float letters;      /* the size of the largest in a text, a field or a control */
    gboolean drawn_over; /* the view draws the letters itself over a widget that lets them be selected */
    GArray *links;      /* of BnLink; NULL if there are none */
    char *uri, *why_not; /* and why it cannot be shown */
    GdkPaintable *image;

    BnElement *element; /* of a view that the app or a library made, which is `inner` */
    GtkWidget *inner;
    GtkWidget *edit;    /* the text widget inside `inner` */
    BnRule *rule;       /* the style sheet's rule for `edit`, or for `inner` if there is none */
    BnTyping typing;
    GMenuModel *items;  /* the app's own in the menu of what is selected */
    uint32_t max_len;
    guint edits;        /* how often its text changed */
    gboolean composing; /* an input method is at work in `edit` */
    char *preedit;      /* on this, which is no part of the text yet */
    guint caret_due;
    graphene_rect_t told_caret; /* an app that makes room for it must not hear of the same place again */
    char *held;         /* the text the app wants in `edit` once it is done */
    guint settling;
    guint pulse;        /* moves a progress bar without an end */

    BnView *holder;     /* takes the children of a scrolling view */
    float extent_w, extent_h;
    BnScroll how;
    float zoom;         /* how many times its size the content is shown */
    double past_x, past_y; /* how far it is pulled past its edges */
    BnMotion move;
    gboolean is_holder;
    gboolean leaves_out; /* it or a view inside did not draw something that was too far away */
    guint glide;        /* the scrolling under way */

    BnTouch touch;
    gboolean shares;    /* it hears of fingers and leaves them to others all the same */
    guint reach;        /* how many views, from this one on inwards, can be pointed at whatever is around them */
    gboolean hovered, active;
    GtkEventController *click, *links_click, *text_click, *bar, *motion, *wheel, *carrier;
    GdkContentProvider *carried; /* what goes along when it is dragged */
    GSimpleAction *press; /* for screen readers */

    /* What screen readers are told. */
    BnAccess said;
    char *label, *help, *value, *more;
    GArray *acts;       /* what a screen reader offers to do with it, of BnAct */
    /* A text that the app draws itself, in characters, and the lines of it as BnLine. */
    char *told;
    guint told_from, told_to;
    GArray *told_lines;
};

typedef struct {
    uint8_t kind;
    uint64_t id;
    double a, b, c, d;
    uint32_t mods, code;
    const char *text;
} BnEvent;

/* gtk.c */
extern GtkWidget *bn_window;
extern BnView *bn_stage;    /* holds the page and the overlays; its id is 0 */
extern int bn_applying;     /* above 0 while the app changes the views, which is not an event */
extern guint bn_changes;    /* how many views came, went or moved so far in the update being applied */
void bn_push(BnEvent ev);
/* Whether the app has yet to hear of a newer change that the user made to `v`. */
gboolean bn_is_waiting(BnView *v, uint8_t kind);
BnView *bn_find(uint64_t id);
BnView *bn_owner(GtkWidget *w);
/* Whether it was made in this very update, so that nobody has seen it yet. */
gboolean bn_is_new(BnView *v);
void bn_root_resized(int w, int h);
/* Tells the app how the window is and looks. */
void bn_push_env(void);
gboolean bn_is_shown(void); /* whether it had its first content */
/* The user started the app again. The package `system` calls it. */
void bn_reopen(void);
/* The user wants to quit by other means than the window. The package `system` calls it. */
void bn_ask_to_quit(void);

/* gtk_facts.c */
/* Between the two of them the app hears of what surrounds the window. */
void bn_facts_open(void);
void bn_facts_close(void);
gboolean bn_system_dark(void);
gboolean bn_system_contrast(void);
gboolean bn_system_less_motion(void);
/* Has GTK draw its own in light (1) or dark (2), or as the desktop does (0). */
void bn_force_look(uint8_t look);
/* How many times their size GTK draws texts of its own: what the user set for the desktop. The core does so with the
 * others, whose size is given. */
double bn_text_scale(void);
void bn_tell_text_scale(void);
/* What the user reads, the best first: de-AT,en. The caller frees it. */
char *bn_languages(void);
/* Looks whether anybody can see the window. */
void bn_life_changed(void);
void bn_session_ends(gboolean on);

/* gtk_session.c */
void bn_session_signals(void);
void bn_session_open(GDBusConnection *to);
/* The app is over, which answers whoever asked. */
void bn_session_close(void);
/* The app gets this event. */
void bn_session_taken(const BnEvent *e);
/* It is done with the last one. */
void bn_session_waits(void);
void bn_session_answer(uint8_t what);
/* The window has the keyboard again. */
void bn_session_active(void);

/* Whether things may move, by all that the user can set. */
gboolean bn_moves(void);

/* gtk_language.c */
gboolean bn_system_rtl(void); /* the system's language is written from the right; GTK's direction is that of the app's */
PangoLanguage *bn_language_of(const char *tag);
PangoLanguage *bn_language(void); /* the app's, for the forms of letters */
/* Whether that changes anything. An empty tag is for the system's. */
gboolean bn_set_language(const char *tag, gboolean rtl);
/* Sends the texts in the file that BLOOD_NATIVE_TEXTS names, now and whenever they change. */
void bn_watch_texts(void);
void bn_forget_texts(void);

/* gtk_input.c */
void bn_view_wants(BnView *v, uint32_t wants);
/* `v` is about to go: nothing that GTK has still under way reaches it from here on. */
void bn_view_goes(BnView *v);
void bn_input_open(void);
void bn_input_close(void);
void bn_view_touch(BnView *v, BnTouch t);
uint32_t bn_mods_from(GdkModifierType s);
void bn_set_active(BnView *v, gboolean on);
/* A press on `hit`, which is in `on`, closes the overlays in front of it. TRUE if it does nothing else then. The main
 * button takes the focus out of a field beside it. */
gboolean bn_press_beside(GtkWidget *hit, BnView *on, gboolean leaves);
void bn_leave_field(GtkWidget *hit, BnView *on);
/* Whether a view inside of it has the press under way for itself. */
gboolean bn_is_shielded(BnView *v);
/* Keys that the app gets first, the answer to the one that waits, and the field that gets what is typed without a focus. */
void bn_take_keys(BnIn *in);
void bn_pass_key(gboolean on);
void bn_type_into(uint64_t id);
/* Ends what is composed in a node that text is typed into. */
void bn_end_composing(BnView *v);
/* Lets the view be dragged with this, or no more if it is NULL. Takes `what`. */
void bn_view_carry(BnView *v, GdkContentProvider *what);
/* Works out who has the focus and tells the app if that changed. */
void bn_focus_moved(void);
/* Takes the focus away if it is on `w` or inside it. */
void bn_drop_focus(GtkWidget *w);
gboolean bn_grab(BnView *v, gboolean select);
/* `how` is BN_FOCUS_*. Returns whether what is in the element took the focus. */
gboolean bn_focus_element(BnView *v, int how);
void bn_command_focus(BnView *v);
/* While a modal overlay is open, nothing below it can be reached. */
void bn_update_reach(void);
gboolean bn_is_reached(BnView *v);
gboolean bn_press(BnView *v);
void bn_offer_press(BnView *v);
gboolean bn_press_link(BnView *v, const char *url);
void bn_key(const char *name, uint32_t mods);
void bn_set_hovered(BnView *v, gboolean on);
/* Lets the wheel and the keys that nobody used go on from `scroller`, which is inside `v`. */
void bn_watch_scroller(BnView *v, GtkWidget *scroller);
/* Where the caret stands in the node that text is typed into. */
void bn_type_at(BnView *v, BnRect at);

/* What counts as a double click, a triple one and so on. */
int bn_count_clicks(BnView *v, uint32_t button, double x, double y);
/* The next press is the first of its kind again. */
void bn_forget_clicks(void);

/* gtk_touch.c */
/* Looks at an event before anybody else. TRUE if nobody else is to hear of it. */
gboolean bn_pointer_event(GdkEvent *e);
/* What it does with them, with places in the stage. The mouse has the buttons 0 main, 1 middle, 2 secondary, 3 back
 * and 4 forward. `key` tells fingers apart, `phase` is 0 down, 1 move, 2 up or 3 cancelled, and `time` is in
 * milliseconds. TRUE if the press is used up. */
gboolean bn_mouse_down(uint32_t button, double x, double y);
void bn_mouse_move(double x, double y);
void bn_mouse_up(uint32_t button, double x, double y);
gboolean bn_finger(gpointer key, int phase, double x, double y, double time);
/* A step of a pinch on a touchpad: how large since it began, and how many degrees it turned since the last one. */
gboolean bn_pad_pinch(uint32_t phase, double x, double y, double scale, double turn);
gboolean bn_wheel_zooms(double x, double y, double dx, double dy, gboolean precise);
void bn_push_wheel(BnView *v, double x, double y, double dx, double dy, gboolean precise);
/* The core says whose a finger is, or with 0 that it may scroll. */
void bn_finger_given(uint32_t id, uint64_t to);
gboolean bn_mouse_is_down(void);
gboolean bn_is_pressing(void);     /* the main button or a finger is down, and Shift is not */
void bn_pointer_lifted(void);
graphene_point_t bn_pointer_place(void);
/* The view that has the press of the main button for itself, or NULL. */
BnView *bn_mouse_raw(void);
/* Another window or the desktop has them now. */
void bn_pointers_lost(void);
void bn_touch_close(void);

/* gtk_scroll.c */
void bn_scroll_make(BnView *v);
void bn_scroll_set(BnView *v, BnIn *in);
void bn_scroll_goes(BnView *v);
/* How far it is scrolled now, in points as they are shown. */
double bn_scroll_at(BnView *v, gboolean across);
gboolean bn_scrolls(const BnView *v, gboolean across);
/* Whether the user can scroll it this way, and whether it can be pulled past that edge. */
gboolean bn_scroll_way(BnView *v, double dx, double dy);
gboolean bn_scroll_gives(BnView *v, double dx, double dy);
/* A finger or a touchpad moves it, with its speed in points per millisecond, and lets go. */
void bn_scroll_pull(BnView *v, double dx, double dy, double vx, double vy);
void bn_scroll_let_go(BnView *v, double vx, double vy);
/* A finger stops what goes on by itself. TRUE if it ran. */
gboolean bn_scroll_catch(BnView *v);
/* By so many steps of a wheel. */
void bn_scroll_wheel(BnView *v, double dx, double dy);
void bn_scroll_to(BnView *v, double x, double y, double ms);
/* Moves it to where it is at that time, if it moves by itself. */
void bn_scroll_step(BnView *v, double now);
gboolean bn_zooms(const BnView *v);
/* The point of the content that shows at a point of the view, and a zoom that keeps it there. */
graphene_point_t bn_content_at(BnView *v, double x, double y);
void bn_zoom(BnView *v, double zoom, graphene_point_t of, double x, double y);
void bn_zoom_to(BnView *v, float zoom, double x, double y, gboolean smooth);
void bn_reveal(BnView *v);

/* gtk_field.c */
void bn_field_set(BnView *v, BnIn *in);
void bn_field_restyle(BnView *v);
void bn_field_release(BnView *v);
gboolean bn_field_has_selection(BnView *v);
gboolean bn_field_writes(BnView *v);
gboolean bn_field_at_start(BnView *v);
gboolean bn_field_way(BnView *v, double dy); /* whether it can scroll that way itself */
void bn_field_scroll_to(BnView *v, double y);
gboolean bn_field_sends(BnView *v, uint32_t mods);
void bn_field_submit(BnView *v);
void bn_field_typed(BnView *v, const char *key);
void bn_field_press(BnView *v, double x, double y, gboolean on); /* beside its text, inside of its border; `on`: the selection goes on to there */
void bn_field_caret(BnView *v); /* it may have moved */
void bn_field_caret_anew(BnView *v); /* and is told in any case */
void bn_field_select(BnView *v, uint64_t from, uint64_t to);
void bn_field_select_all(BnView *v);
void bn_field_insert(BnView *v, const char *text);
void bn_field_end_composing(BnView *v);
void bn_field_edit(BnView *v, uint8_t what);
/* The app's items in the menu of a field or a text that can be selected, and the same for a new widget of GTK's. */
void bn_view_set_items(BnView *v, BnIn *in);
void bn_view_items(BnView *v);

/* gtk_goods.c */
/* `html` is the same text as HTML, or NULL. */
void bn_copy(GdkClipboard *to, const char *text, const char *html);
/* Called once with all that there was, as in BN_EV_DROP. `data` is freed behind it. */
typedef void (*BnGoodsDone)(const char *goods, gpointer data);
/* Reads what a GdkClipboard or a GdkDrop holds. Files with more bytes than `most` are only named, unless it is 0. */
void bn_read_goods(GObject *from, double most, BnGoodsDone done, gpointer data);
/* The files and links of a GdkDrop alone. */
void bn_read_files(GObject *from, BnGoodsDone done, gpointer data);
/* The text among them, or NULL. The caller frees it. */
char *bn_text_in(const char *goods);
void bn_goods_open(void);
void bn_goods_close(void);
void bn_take_drop(gboolean yes);
GtkEventController *bn_make_carrier(BnView *v);

/* gtk_input.c, again */
/* The window manager holds the pointer now: the release of its button is not heard here. */
void bn_pointer_taken(void);
/* Takes the press of `g` for itself: no other view hears of it any more. */
void bn_claim(GtkGesture *g);

/* gtk_window.c */
/* Puts right what GTK would stumble over. Call it before GTK starts. */
void bn_before_start(void);
extern const char *bn_nvidia; /* the file that is there with NVIDIA's driver */
/* A press on a view that is a title bar or an edge of the window. TRUE if a drag may follow. */
gboolean bn_bar_pressed(BnView *v, GtkGesture *g, guint button, double x, double y);
void bn_bar_dragged(BnView *v, GtkGestureDrag *g, double dx, double dy);
const char *bn_edge_cursor(uint32_t wants);
uint32_t bn_window_state(void); /* of BN_ENV_* */
void bn_window_options(uint8_t flags, float w, float h);
/* Gives the content this size, without the title bar. The window has to be realized. */
void bn_set_size(double w, double h);
int bn_bar_height(void);
void bn_maximize(void);
void bn_restore(void);

/* gtk_look.c */
/* GTK's first GL renderer, which is still there up to 4.16 for old graphics, turns everything along a path into a
 * picture and ends the program if that gets too large. While this is set a box is too large for that there: its
 * lines are solid, its corners plain, nothing cuts it, and it has neither shadows nor filters. */
extern gboolean bn_rough;
/* Set while Cairo draws something that is turned or slanted: it would draw the shadow of a box upright. */
extern gboolean bn_tilted;
gboolean bn_is_old_renderer(void);
/* Where something that goes on by itself is: a turn in degrees, a scale, an opacity, and a move by a share of
 * the height. */
typedef struct { float turn, scale, opacity, lift; } BnPlay;
/* The rounded box, `grow` points larger, and what the border and `pad` leave of one, with the corners that go
 * with it. */
GskRoundedRect bn_outline(const BnLook *l, float w, float h, float grow);
GskRoundedRect bn_inner_outline(const BnLook *l, GskRoundedRect shape, BnSides pad);
/* Cuts what follows to it, up to the next pop. */
void bn_push_outline(GtkSnapshot *snap, const BnLook *l, const GskRoundedRect *r);
gboolean bn_is_in_shape(const BnLook *l, float w, float h, double x, double y);
void bn_add_gradient(GtkSnapshot *snap, const BnGradient *g, const graphene_rect_t *box);
void bn_add_shadows(GtkSnapshot *snap, const BnLook *l, float w, float h, gboolean inset);
/* The background and its gradients, without corners. */
void bn_add_fill(GtkSnapshot *snap, const BnLook *l, const graphene_rect_t *box);
void bn_add_border(GtkSnapshot *snap, const BnLook *l, float w, float h);
/* The outline, which takes no room. */
void bn_add_ring(GtkSnapshot *snap, const BnLook *l, float w, float h);
/* Both return how many pops they need. The second has the mask and the cut besides the filters. */
int bn_push_filters(GtkSnapshot *snap, const BnFilter *f, int n, float w, float h);
int bn_push_effects(GtkSnapshot *snap, const BnLook *l, float w, float h);
/* Cairo counts in 1/256 points with 32 bits. Over what does not fit it crashes, or takes a curve
 * apart without end. So nothing goes further than this. */
#define BN_FAR 2e6f
/* `t`, and then the moves, turns and scales of a box of this size. */
GskTransform *bn_transform(GskTransform *t, const BnLook *l, const BnPlay *play, float w, float h);
/* `t`, and then what a box of this size with this look does to all that is in it. */
GskTransform *bn_perspective(GskTransform *t, const BnLook *l, float w, float h);
gboolean bn_is_turned_away(const BnLook *l);
/* Whether a change of the properties in `group` (BN_ANIMATE_*) takes time, and how far it is after so many
 * milliseconds: mostly from 0 to 1. Sets `moves` if it is not over. */
gboolean bn_eases(const BnLook *l, uint32_t group);
float bn_progress(const BnLook *l, uint32_t group, double ms, gboolean *moves);
/* The effects on the way between two looks. End it with bn_rare_free. */
BnRare *bn_mix_rare(const BnLook *from, const BnLook *to, double ms);
BnRare *bn_copy_rare(const BnRare *from);
/* What goes on by itself, after so many milliseconds. FALSE once it is over. */
gboolean bn_play(const BnRare *r, double ms, BnPlay *out);

/* gtk_view.c */
/* How many times larger what is drawn right now comes out on the screen, by the scales of the views around it. */
extern float bn_zoomed;
BnView *bn_view_make(uint64_t id, uint32_t kind, uint8_t role);
void bn_view_set_look(BnView *v, BnLook look);
void bn_view_set_frame(BnView *v, BnRect frame, BnSides pad, BnStick stick);
void bn_view_look_again(BnView *v);
/* Begins again with what goes on by itself, or ends it, after bn_moves changed. */
void bn_view_replay(BnView *v);
/* Whether the pointer finds the view, by its look, by what it wants and by what is around it. */
void bn_view_aim(BnView *v);
/* Tells the views around one that is about to go what they need not count any more. */
void bn_view_uncount(BnView *v);
/* The opposite for one that was just put into them. */
void bn_view_count(BnView *v);
/* Moves the views in a scrolling one that are held in sight, after it was scrolled. */
void bn_view_hold(BnView *v);
/* Shows the cursor named `over`, or if that is NULL the one of the look. */
void bn_view_cursor(BnView *v, const char *over);
BnView *bn_holder(BnView *v);
/* Where the text or the picture goes inside a view of this size. */
graphene_rect_t bn_inside(BnView *v, const BnLook *l, float w, float h);

/* gtk_content.c */
void bn_view_set_content(BnView *v, const uint8_t *bytes, size_t len);
void bn_view_set_inner(BnView *v, GtkWidget *inner);
/* Builds texts anew after the system's fonts changed. */
void bn_view_refont(BnView *v);
void bn_view_drop_content(BnView *v);
/* Ends the element of a view that goes, once. */
void bn_view_end_element(BnView *v);
/* Tells how the picture of an image stands, if the app wants to know. */
void bn_tell_picture(BnView *v);
/* Has elements hear where they are while there are any. */
void bn_watch_elements(void);
void bn_update_bars(BnView *v);
void bn_measure_control(BnControl c, double *w, double *h, double *baseline);
const char *bn_link_at(BnView *v, double x, double y);
void bn_view_accent(BnView *v);
void bn_view_rule(BnView *v, BnRule *rule);
/* The core takes a size up to this much over whole pixels for whole pixels. Lines must still break as
 * they were measured. */
#define BN_HAIR 0.02

/* gtk_access.c */
GtkAccessibleRole bn_role_of(uint8_t role, uint32_t kind);
void bn_view_set_access(BnView *v, BnAccess a);
/* Hands on what is known, to the widget that has it now. */
void bn_view_speak(BnView *v);
/* Joins views to others that they name, once all of an update is there. */
void bn_link_views(void);
/* A text that changed in a status or an alert is read out at the end of the update. */
void bn_text_changed(BnView *v);
void bn_read_out(guint64 since);
/* Has a screen reader say something, at once or when it is done with the rest. */
void bn_announce(const char *text, gboolean at_once);
/* Has it go on from here, also from a view that takes no keyboard focus. */
void bn_reader_focus(BnView *v);
/* The keyboard moved, which it follows. */
void bn_reader_leaves(void);
/* A view that tells screen readers more than others has a type of its own. */
GType bn_type_for(uint8_t role, uint32_t kind);
/* What GTK asks for each view: whether it has the focus of a screen reader alone. */
gboolean bn_is_read(BnView *v, GtkAccessiblePlatformState state);

/* gtk_text.c */
GdkRGBA bn_rgba(uint32_t color);
/* A copy that ends in 0 and is valid UTF-8 whatever came in. */
char *bn_dup(BnStr s);
/* Points as Pango counts them. */
int bn_units(double points);
/* Larger letters, as they come out on the screen, are more than the font library can make, and Cairo then draws
 * nothing of the window from there on. */
#define BN_MOST_LETTERS 2000.f
/* Smaller ones make it fail, too. Nobody sees them, but an app that lets a text grow out of nothing asks for them. */
#define BN_LEAST_LETTERS 0.1f
/* So are letters this many times wider than high, or the other way. */
#define BN_MOST_FLAT 40.f
/* The size of the largest letters in the content of a text, a field or a control; 0 for others. */
float bn_largest_letters(const uint8_t *bytes, size_t len, uint32_t kind);
PangoAttrList *bn_text_attrs(BnTextStyle t, guint from, guint to, PangoAttrList *into);
/* Reads the content of a text node. `width` below 0 leaves the lines as long as they are. The
 * links go to `links` if there are any. */
PangoLayout *bn_text_layout(BnIn *in, BnText *head, double width, GArray **links);
/* Breaks the lines for a box and says where they start in it. Drawing and looking for a letter begin with this. */
graphene_point_t bn_text_fit(PangoLayout *l, graphene_rect_t inside);
/* Whether what is `y` points down in the text shows, and is not on a line that was cut off. */
gboolean bn_is_line_shown(PangoLayout *l, double y);
/* Draws a text with all that Pango has no idea of: shadows, lines of any form, lines that are cut off. */
void bn_add_text(GtkSnapshot *snap, PangoLayout *l, graphene_point_t at, graphene_rect_t inside, const GdkRGBA *ink);
/* The letters alone and all of them opaque, as a mask. */
void bn_add_letters(GtkSnapshot *snap, PangoLayout *l, graphene_point_t at);
/* Whether a label of GTK cannot show it, so that the view draws over a label whose letters are clear. */
gboolean bn_is_drawn_over(PangoLayout *l);
PangoAttrList *bn_clear_attrs(PangoLayout *l);
/* The color behind what is selected, 0 for the system's, and where the lines are in a higher box, from 0 to 1. */
uint32_t bn_selection_of(PangoLayout *l);
float bn_text_at(PangoLayout *l);
PangoContext *bn_pango(void);
void bn_pango_reset(void);
/* Whether there is a font in the file that was not added yet. It is there after bn_load_fonts, which is to be called
 * again when the system's fonts change. */
gboolean bn_add_font(const char *path);
gboolean bn_load_fonts(void);
/* The style sheet has something for the window, too, and is made for the first text field otherwise. */
void bn_need_sheet(void);
/* The style sheet's rules for a text widget with this style, for a label with this color behind what is
 * selected, and for a control in this color. */
BnRule *bn_rule(BnTextStyle t, const BnLetters *l, uint32_t hint);
BnRule *bn_selection_rule(uint32_t color);
BnRule *bn_accent_rule(uint32_t color);
void bn_rule_apply(BnRule *rule, GtkWidget *to);
void bn_rule_drop(BnRule *rule, GtkWidget *from);
/* The picture in a file, at a `data:` address or at that of a kept one, or NULL, and bn_picture_error says why. End it with
 * g_object_unref. */
GdkTexture *bn_texture(const char *uri);
/* Lets go of those that no view shows. */
void bn_forget_pictures(void);

/* gtk_keep.c */
void bn_keep_picture(BnStr name, BnPicture p);
void bn_drop_picture(BnStr name);
GdkTexture *bn_kept_picture(const char *address);
const char *bn_picture_error(void);
/* Takes `e`, or without one the words. */
void bn_picture_failed(GError *e, const char *otherwise);
/* Returns whether texts have to be laid out anew, and tells the app. */
gboolean bn_keep_font(BnFont f);
char *bn_real_families(const char *list, int *weight, gboolean *italic);
/* Tells the app when the picture is there. */
void bn_snapshot(BnView *v, float scale);
void bn_keep_end(void);

/* gtk_canvas.c */
void bn_canvas_paint(cairo_t *cr, BnIn *in, PangoContext *text, GdkRGBA ink);

#endif
