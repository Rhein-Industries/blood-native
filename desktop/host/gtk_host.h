/* What the files of the GTK host share. */
#ifndef BLOOD_NATIVE_GTK_HOST_H
#define BLOOD_NATIVE_GTK_HOST_H

#include "native_host.h"
#include <gtk/gtk.h>

#define BN_TYPE_VIEW (bn_view_get_type())
G_DECLARE_FINAL_TYPE(BnView, bn_view, BN, VIEW, GtkWidget)

/* The widget behind every node. It draws its own look, places its children at the frames the core
 * worked out, and holds a real GTK widget in `inner` for editing, scrolling and controls. */
struct _BnView {
    GtkWidget base;
    uint64_t id, parent_id;
    uint32_t kind, layer, wants;
    BnRect frame;
    BnSides pad;
    BnLook look;

    /* While something changes over time: where it started and when, 0 if at rest. */
    BnLook from;
    BnRect from_frame;
    gint64 since;
    float progress;
    guint tick;

    uint8_t *content;
    size_t content_len;
    PangoLayout *layout, *hint;
    char *uri;
    GdkPaintable *image;

    GtkWidget *inner;
    GtkWidget *edit;    /* the text widget inside `inner` */
    const char *ink;    /* the CSS class with the colors of `edit` */
    BnView *holder;     /* takes the children of a scrolling view */
    float extent_w, extent_h;
    gboolean scroll_x, scroll_y, bars;
    gboolean is_holder;
    gulong changed;     /* handler to silence while the app itself changes the widget */
    GObject *source;    /* what `changed` is connected to */
    gboolean hovered, active, focused;
    GtkEventController *click, *drag, *motion, *wheel, *drop;
};

typedef struct {
    uint8_t kind;
    uint64_t id;
    double a, b, c, d;
    uint32_t mods, code;
    const char *text;
} BnEvent;

/* gtk.c */
void bn_push(BnEvent ev);
BnView *bn_find(uint64_t id);
BnView *bn_owner(GtkWidget *w);
gboolean bn_is_stage(BnView *v);
void bn_root_resized(int w, int h);
void bn_view_wants(BnView *v, uint32_t wants);

/* gtk_view.c */
BnView *bn_view_make(uint64_t id, uint32_t kind, uint8_t role);
void bn_view_set_look(BnView *v, BnLook look);
void bn_view_set_frame(BnView *v, BnRect frame, BnSides pad);
void bn_view_set_content(BnView *v, const uint8_t *bytes, size_t len);
void bn_view_set_access(BnView *v, BnAccess a);
void bn_silence(BnView *v, gboolean on);
BnView *bn_holder(BnView *v);
void bn_measure_control(BnControl c, double *w, double *h, double *baseline);

/* gtk_text.c */
GdkRGBA bn_rgba(uint32_t color);
char *bn_dup(BnStr s);
PangoAttrList *bn_text_attrs(BnTextStyle t, guint from, guint to, PangoAttrList *into);
void bn_font(BnTextStyle t, PangoFontDescription *into);
/* Reads the content of a text node. `width` below 0 leaves the lines as long as they are. */
PangoLayout *bn_text_layout(PangoContext *cx, BnIn *in, BnText *head, double width);
PangoContext *bn_pango(void);

/* gtk_canvas.c */
void bn_canvas_paint(cairo_t *cr, BnIn *in, PangoContext *text, GdkRGBA ink);

#endif
