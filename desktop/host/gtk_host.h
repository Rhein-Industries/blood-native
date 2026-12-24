/* What the files of the GTK host share. */
#ifndef BLOOD_NATIVE_GTK_HOST_H
#define BLOOD_NATIVE_GTK_HOST_H

#include "native_host.h"
#include <gtk/gtk.h>

#define BN_TYPE_VIEW (bn_view_get_type())
G_DECLARE_FINAL_TYPE(BnView, bn_view, BN, VIEW, GtkWidget)

/* The part of a text, in bytes, that leads to an address. */
typedef struct { guint from, to; char *url; } BnLink;
typedef struct BnRule BnRule;

/* The widget behind every node. It draws its own look, places its children at the frames the core
 * worked out, and holds a real GTK widget in `inner` for editing, scrolling and controls. */
struct _BnView {
    GtkWidget base;
    uint64_t id, parent_id;
    guint64 born;       /* tells it from an earlier view with the same id */
    uint32_t kind, layer, wants, depth;
    uint8_t role;
    uint32_t tells;     /* BN_TELLS_* */
    double paste_most;  /* bytes of a pasted picture, 0 for any number */
    GtkWidget *awaits;  /* what it goes into, while it is not in there yet */
    BnRect frame;
    BnSides pad;
    BnLook look;

    /* While something changes over time: where it started and when, 0 if at rest. */
    BnLook from;
    BnRect from_frame;
    BnShadow *mixed;    /* the shadows on the way */
    gint64 since;
    float progress;
    guint tick;

    uint8_t *content;
    size_t content_len;
    PangoLayout *layout, *hint;
    GArray *links;      /* of BnLink; NULL if there are none */
    char *uri;
    GdkPaintable *image;

    GtkWidget *inner;
    GtkWidget *edit;    /* the text widget inside `inner` */
    BnRule *rule;       /* the style sheet's rule for `edit` */
    uint32_t max_len;
    gboolean composing; /* an input method is at work in `edit` */
    char *held;         /* the text the app wants in `edit` once it is done */
    guint settling;
    guint pulse;        /* moves a progress bar without an end */

    BnView *holder;     /* takes the children of a scrolling view */
    float extent_w, extent_h;
    gboolean scroll_x, scroll_y, bars;
    gboolean is_holder;
    gboolean leaves_out; /* it or a view inside did not draw something that was too far away */
    guint glide;        /* the scrolling under way */

    gboolean hovered, active, dragging, over; /* `over`: something is dragged over it */
    GtkEventController *click, *drag, *motion, *wheel, *drop;
    GSimpleAction *press; /* for screen readers */

    /* What screen readers are told. */
    BnAccess said;
    char *label, *help, *value;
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
void bn_scroll_to(BnView *v, double x, double y, gboolean smooth);

/* gtk_input.c */
void bn_view_wants(BnView *v, uint32_t wants);
/* `v` is about to go: nothing that GTK has still under way reaches it from here on. */
void bn_view_goes(BnView *v);
void bn_input_open(void);
void bn_input_close(void);
/* Works out who has the focus and tells the app if that changed. */
void bn_focus_moved(void);
/* Takes the focus away if it is on `w` or inside it. */
void bn_drop_focus(GtkWidget *w);
gboolean bn_grab(BnView *v, gboolean select);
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
/* Gives the content this size, without the title bar. The window has to be realized. */
void bn_set_size(double w, double h);
void bn_maximize(void);
void bn_restore(void);

/* gtk_view.c */
BnView *bn_view_make(uint64_t id, uint32_t kind, uint8_t role);
void bn_view_set_look(BnView *v, BnLook look);
void bn_view_set_frame(BnView *v, BnRect frame, BnSides pad);
void bn_view_look_again(BnView *v);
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
void bn_update_bars(BnView *v);
void bn_measure_control(BnControl c, double *w, double *h, double *baseline);
const char *bn_link_at(BnView *v, double x, double y);
/* The core takes a size up to this much over whole pixels for whole pixels. Lines must still break as
 * they were measured. */
#define BN_HAIR 0.02
/* How far a text whose lines are as long as they are starts from the left edge of `room`. */
float bn_text_shift(PangoLayout *l, float room);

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

/* gtk_text.c */
GdkRGBA bn_rgba(uint32_t color);
/* A copy that ends in 0 and is valid UTF-8 whatever came in. */
char *bn_dup(BnStr s);
/* Points as Pango counts them. */
int bn_units(double points);
PangoAttrList *bn_text_attrs(BnTextStyle t, guint from, guint to, PangoAttrList *into);
/* Reads the content of a text node. `width` below 0 leaves the lines as long as they are. The
 * links go to `links` if there are any. */
PangoLayout *bn_text_layout(PangoContext *cx, BnIn *in, BnText *head, double width, GArray **links);
PangoContext *bn_pango(void);
void bn_pango_reset(void);
/* The style sheet's rule for a text widget with this style. */
BnRule *bn_rule(BnTextStyle t, uint32_t hint);
void bn_rule_apply(BnRule *rule, GtkWidget *to);
void bn_rule_drop(BnRule *rule, GtkWidget *from);
/* The picture in a file or a `data:` address, or NULL. End it with g_object_unref. */
GdkTexture *bn_texture(const char *uri);

/* gtk_clipboard.c */
/* `html` is the same text as HTML, or NULL. */
void bn_copy(GdkClipboard *to, const char *text, const char *html);
/* Sends all that is on the clipboard as BN_EV_PASTED. */
void bn_paste_all(BnView *v, GdkClipboard *from);

/* gtk_canvas.c */
void bn_canvas_paint(cairo_t *cr, BnIn *in, PangoContext *text, GdkRGBA ink);

#endif
