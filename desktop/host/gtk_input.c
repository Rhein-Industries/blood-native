// Ported in part from nsh crates/nsh-platform-linux/src/{file_drop,input}.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
/* What the user does to the views of the GTK host: the pointer, the keyboard and its focus, and
 * presses beside an overlay. */
#include "gtk_host.h"
#include <gdk/gdkkeysyms.h>
#include <math.h>

/* ---- the focus ---- */

static uint64_t focused;     /* the node the app was last told has the focus */
static guint64 focused_born;
/* Whether the last thing the user did was on the keyboard, and whether it was Tab. */
static gboolean by_key, by_tab;
static gboolean told_ring;   /* whether it was told that its focus shows */
static uint64_t space_on;    /* the node that the space bar holds down */

/* The next view outwards, also from an overlay to nothing. */
static BnView *around(BnView *v) { return v->parent_id ? bn_find(v->parent_id) : NULL; }

/* GTK's own widgets get keys first: they edit, select and slide. */
static gboolean is_native(BnView *v) { return v && v->inner && !v->holder; }

/* ---- typed text ---- */

/* The input method of the node that has the focus, when text is typed into it (BN_WANTS_TEXT). */
static GtkIMContext *typing;
static BnView *typed_into;
static char *composed;   /* what it composes there, NULL for nothing */
static guint handed;     /* how often it handed over a text */

static gboolean awaits_letters(const char *text);
static void composes_nowhere(void);
static void leave_nowhere(void);

static void on_typed(GtkIMContext *im, const char *text, gpointer data) {
    (void)im, (void)data;
    handed++;
    if (!typed_into && awaits_letters(text)) return;
    if (typed_into) bn_push((BnEvent){.kind = BN_EV_KEY_TEXT, .id = typed_into->id, .text = text});
}

static void on_composing(GtkIMContext *im, gpointer data) {
    (void)data;
    char *text;
    int caret;
    PangoAttrList *attrs;
    gtk_im_context_get_preedit_string(im, &text, &attrs, &caret);
    if (!typed_into) {
        if (*text) composes_nowhere();
        pango_attr_list_unref(attrs);
        g_free(text);
        return;
    }
    g_free(composed);
    composed = *text ? g_strdup(text) : NULL;
    double at = (double)(g_utf8_offset_to_pointer(text, caret) - text), from = at, to = at;
    /* The part worked on is drawn the other way round. */
    PangoAttrIterator *i = pango_attr_list_get_iterator(attrs);
    do {
        int a, b;
        pango_attr_iterator_range(i, &a, &b);
        if (pango_attr_iterator_get(i, PANGO_ATTR_BACKGROUND) && b > a) { from = a; to = (double)MIN((size_t)b, strlen(text)); }
    } while (pango_attr_iterator_next(i));
    pango_attr_iterator_destroy(i);
    bn_push((BnEvent){.kind = BN_EV_COMPOSE, .id = typed_into->id, .a = from, .b = to, .text = text});
    pango_attr_list_unref(attrs);
    g_free(text);
}

static void need_typing(void) {
    if (typing) return;
    typing = gtk_im_multicontext_new();
    g_signal_connect(typing, "commit", G_CALLBACK(on_typed), NULL);
    g_signal_connect(typing, "preedit-changed", G_CALLBACK(on_composing), NULL);
}

static void type_into(BnView *v) {
    if (v == typed_into) return;
    leave_nowhere();
    if (typed_into) {
        gtk_im_context_focus_out(typing);
        gtk_im_context_reset(typing);
        gtk_im_context_set_client_widget(typing, NULL);
    }
    typed_into = v;
    g_clear_pointer(&composed, g_free);
    if (!v) return;
    need_typing();
    gtk_im_context_set_client_widget(typing, GTK_WIDGET(v));
    gtk_im_context_focus_in(typing);
}

void bn_end_composing(BnView *v) {
    if (v != typed_into || !composed) return;
    char *text = g_steal_pointer(&composed);
    guint before = handed;
    gtk_im_context_reset(typing);
    /* Some take it back instead of handing it over. */
    if (handed == before) {
        bn_push((BnEvent){.kind = BN_EV_COMPOSE, .id = v->id});
        bn_push((BnEvent){.kind = BN_EV_KEY_TEXT, .id = v->id, .text = text});
    }
    g_free(text);
}

/* Whether the input method has a use for the key at hand. */
static gboolean types_with(GtkEventControllerKey *k) {
    GdkEvent *e = gtk_event_controller_get_current_event(GTK_EVENT_CONTROLLER(k));
    return typed_into && e && gtk_im_context_filter_keypress(typing, e);
}

void bn_type_at(BnView *v, BnRect at) {
    if (v == typed_into) gtk_im_context_set_cursor_location(typing, &(GdkRectangle){(int)at.x, (int)at.y, (int)ceilf(at.w), (int)ceilf(at.h)});
}

/* The node that has the focus. In a window that is not in front it keeps it, as elsewhere. */
static BnView *focus_view(void) {
    GtkWidget *f = bn_window ? gtk_window_get_focus(GTK_WINDOW(bn_window)) : NULL;
    return f ? bn_owner(f) : NULL;
}

typedef struct { uint64_t id; guint64 born; } Asked;

/* The field that a press has brought the focus to, and that selects all then. That waits until the press is over, as
 * one that goes on selects by itself. */
static Asked fills;
static guint lifting;
static void end_through(void);

static gboolean on_lifted(gpointer data) {
    (void)data;
    lifting = 0;
    /* The text that heard the press may be gone. */
    end_through();
    BnView *v = fills.id ? bn_find(fills.id) : NULL;
    if (v && v->born == fills.born && v == focus_view() && !bn_field_has_selection(v)) bn_field_select_all(v);
    fills.id = 0;
    return G_SOURCE_REMOVE;
}

/* GTK's widget sees the release after this, and may get the focus only then. */
void bn_pointer_lifted(void) { if (!lifting) lifting = g_idle_add(on_lifted, NULL); }

void bn_focus_moved(void) {
    if (bn_applying || !bn_window) return;
    BnView *v = focus_view(), *old = focused ? bn_find(focused) : NULL;
    if (old && old->born != focused_born) old = NULL;
    type_into(v && v->wants & BN_WANTS_TEXT ? v : NULL);
    if (v == old) return;
    bn_reader_leaves();
    fills.id = 0;
    focused = v ? v->id : 0;
    focused_born = v ? v->born : 0;
    if (space_on && old && old->id == space_on) bn_set_active(old, FALSE);
    space_on = 0;
    if (old && old->wants & BN_WANTS_FOCUS) bn_push((BnEvent){.kind = BN_EV_FOCUS, .id = old->id});
    /* A field always shows where one types. */
    told_ring = by_key || (v && v->edit);
    if (v && v->wants & BN_WANTS_FOCUS) bn_push((BnEvent){.kind = BN_EV_FOCUS, .id = v->id, .a = 1, .b = told_ring});
    if (!v || !v->edit) return;
    bn_field_caret_anew(v);
    if (v->typing.select_on_focus && bn_is_pressing()) fills = (Asked){v->id, v->born};
}

/* A ring goes with a click and comes with a key, also while the focus stays where it is. */
static void tell_ring(void) {
    BnView *v = focus_view();
    if (!v || v->id != focused || v->born != focused_born || v->edit || told_ring == by_key) return;
    told_ring = by_key;
    if (v->wants & BN_WANTS_FOCUS) bn_push((BnEvent){.kind = BN_EV_FOCUS, .id = v->id, .a = 1, .b = by_key});
}

static void on_focus_widget(GObject *o, GParamSpec *p, gpointer data) { (void)o, (void)p, (void)data; bn_focus_moved(); }

void bn_drop_focus(GtkWidget *w) {
    if (typed_into && (GTK_WIDGET(typed_into) == w || gtk_widget_is_ancestor(GTK_WIDGET(typed_into), w))) type_into(NULL);
    GtkWidget *f = bn_window ? gtk_window_get_focus(GTK_WINDOW(bn_window)) : NULL;
    if (f && (f == w || gtk_widget_is_ancestor(f, w))) gtk_window_set_focus(GTK_WINDOW(bn_window), NULL);
}

/* Puts the focus into what is in the view: at its first or its last widget that takes it, or where it says itself. */
gboolean bn_focus_element(BnView *v, int how) {
    GtkWidget *f = gtk_window_get_focus(GTK_WINDOW(bn_window));
    if (!v->element) return FALSE;
    if (how == BN_FOCUS_HERE && f && v->inner && (f == v->inner || gtk_widget_is_ancestor(f, v->inner))) return TRUE;
    if (bn_element_focus(v->element, how)) return TRUE;
    if (!v->inner) return FALSE;
    /* From the outside, or GTK would go on from the widget that has it. */
    if (f && gtk_widget_is_ancestor(f, GTK_WIDGET(v))) gtk_window_set_focus(GTK_WINDOW(bn_window), NULL);
    return gtk_widget_child_focus(v->inner, how == BN_FOCUS_BACK ? GTK_DIR_TAB_BACKWARD : GTK_DIR_TAB_FORWARD);
}

gboolean bn_grab(BnView *v, gboolean select) {
    if (v->edit && GTK_IS_TEXT(v->edit) && !select) return gtk_text_grab_focus_without_selecting(GTK_TEXT(v->edit));
    gboolean done = gtk_widget_grab_focus(GTK_WIDGET(v));
    /* GTK does so in a line alone. */
    if (done && select && GTK_IS_TEXT_VIEW(v->edit) && v->typing.select_on_focus) bn_field_select_all(v);
    return done;
}

void bn_command_focus(BnView *v) {
    gtk_window_set_focus_visible(GTK_WINDOW(bn_window), by_key);
    /* Tab into a field selects what is in it, as on every desktop. */
    if (gtk_widget_get_visible(GTK_WIDGET(v))) bn_grab(v, by_tab || v->typing.select_on_focus);
}

/* ---- the pointer ---- */

uint32_t bn_mods_from(GdkModifierType s) {
    return (s & GDK_SHIFT_MASK ? BN_SHIFT : 0) | (s & GDK_CONTROL_MASK ? BN_CTRL : 0) | (s & GDK_ALT_MASK ? BN_ALT : 0) | (s & (GDK_SUPER_MASK | GDK_META_MASK) ? BN_SUPER : 0);
}
static uint32_t mods_of(GtkEventController *c) { return bn_mods_from(gtk_event_controller_get_current_event_state(c)); }

void bn_set_active(BnView *v, gboolean on) {
    if (v->active == on) return;
    v->active = on;
    if (v->wants & BN_WANTS_ACTIVE) bn_push((BnEvent){.kind = BN_EV_ACTIVE, .id = v->id, .a = on});
}

void bn_set_hovered(BnView *v, gboolean on) {
    if (v->hovered == on || !(v->wants & BN_WANTS_HOVER)) return;
    v->hovered = on;
    bn_push((BnEvent){.kind = BN_EV_HOVER, .id = v->id, .a = on});
}

/* The view that the pointer went down on, NULL if it is up. */
static GtkWidget *pressed_on;

static void set_pressed(GtkWidget *w) { g_set_weak_pointer(&pressed_on, w); }

/* When one gesture takes a press from others, GTK ends those and then still reads the last event they had, which
 * may be gone with them (mimic_event in _gtk_widget_set_sequence_state_internal, seen in 4.14). One that did not
 * hear of a release can have had it for a long time. So those of all gestures that this may reach are held here
 * until GTK is through with the event at hand: not until the next one, as it may make up a press on the way. */
static GPtrArray *held_events;
static guint dropping;

static void drop_events(void) {
    if (dropping) g_source_remove(dropping);
    dropping = 0;
    g_clear_pointer(&held_events, g_ptr_array_unref);
}
static gboolean on_through(gpointer data) { (void)data; dropping = 0; drop_events(); return G_SOURCE_REMOVE; }

/* Holds the last events of the gestures on `w` and all around it. */
static void keep_events(GtkWidget *w, GdkEventSequence *of) {
    if (!held_events) held_events = g_ptr_array_new_with_free_func((GDestroyNotify)gdk_event_unref);
    if (!dropping) dropping = g_idle_add_full(G_PRIORITY_HIGH, on_through, NULL, NULL);
    for (; w; w = gtk_widget_get_parent(w)) {
        GListModel *all = gtk_widget_observe_controllers(w);
        GObject *c;
        for (guint i = 0; (c = g_list_model_get_item(all, i)); i++) {
            GdkEvent *e = GTK_IS_GESTURE(c) ? gtk_gesture_get_last_event(GTK_GESTURE(c), of) : NULL;
            if (e) g_ptr_array_add(held_events, gdk_event_ref(e));
            g_object_unref(c);
        }
        g_object_unref(all);
    }
}

void bn_claim(GtkGesture *g) {
    GList *all = gtk_gesture_get_sequences(g);
    for (GList *of = all; of; of = of->next) {
        keep_events(gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(g)), of->data);
        /* The core may say so between two events, when nothing of those further in is held. */
        if (pressed_on) keep_events(pressed_on, of->data);
    }
    g_list_free(all);
    gtk_gesture_set_state(g, GTK_EVENT_SEQUENCE_CLAIMED);
}

/* GTK looks past widgets that are disabled, but a press on one is not meant for what is around it. */
static gboolean hits_disabled(BnView *v, double x, double y) {
    GtkWidget *hit = gtk_widget_pick(GTK_WIDGET(v), x, y, GTK_PICK_INSENSITIVE);
    return hit && !gtk_widget_is_sensitive(hit);
}

gboolean bn_is_shielded(BnView *v) {
    BnView *raw = bn_mouse_raw();
    for (BnView *o = raw; o; o = around(o)) if (o == v) return raw != v;
    return FALSE;
}

/* Fingers are followed in gtk_touch.c, as nobody waits here for what the app makes of them. */
static gboolean is_finger(GtkGestureClick *g) {
    GdkEvent *e = gtk_event_controller_get_current_event(GTK_EVENT_CONTROLLER(g));
    return e && gdk_event_get_event_type(e) >= GDK_TOUCH_BEGIN && gdk_event_get_event_type(e) <= GDK_TOUCH_CANCEL;
}

/* The view that is pressed through a text that can be selected. */
static struct { uint64_t id; guint64 born; double x, y; } through;
enum { THROUGH = 10 }; /* how far the mouse goes there before it only selects */

static void on_pressed(GtkGestureClick *g, int n, double x, double y, gpointer data) {
    (void)n;
    BnView *v = data;
    guint button = gtk_gesture_single_get_current_button(GTK_GESTURE_SINGLE(g));
    if (is_finger(g)) return;
    if (hits_disabled(v, x, y)) { bn_claim(GTK_GESTURE(g)); return; }
    if (button == GDK_BUTTON_SECONDARY) {
        if (!(v->wants & BN_WANTS_CONTEXT)) return;
        bn_claim(GTK_GESTURE(g));
        bn_push((BnEvent){.kind = BN_EV_CONTEXT, .id = v->id, .a = x, .b = y});
        return;
    }
    if (button != GDK_BUTTON_PRIMARY || v->kind == BN_KIND_CONTROL || bn_is_shielded(v)) return;
    if (through.id == v->id && through.born == v->born) return;
    /* A press between a field and its border is meant for the field. */
    if (v->edit) {
        if (focus_view() != v) bn_grab(v, FALSE);
        bn_field_press(v, x, y, (mods_of(GTK_EVENT_CONTROLLER(g)) & BN_SHIFT) != 0);
        return;
    }
    if (v->wants & BN_FOCUSABLE) bn_grab(v, FALSE);
    if (!(v->wants & BN_WANTS_PRESS)) return;
    bn_set_active(v, TRUE);
    bn_claim(GTK_GESTURE(g));
}

/* Where a point of a view is in the window, for the text of an event. What turns, moves or scrolls the view on
 * the screen is in it, which the app cannot know. */
enum { PLACE_LEN = 2 * G_ASCII_DTOSTR_BUF_SIZE };
static const char *window_place(BnView *v, double x, double y, char out[PLACE_LEN]) {
    char right[G_ASCII_DTOSTR_BUF_SIZE];
    graphene_point_t p = GRAPHENE_POINT_INIT((float)x, (float)y), at;
    if (!bn_stage || !gtk_widget_compute_point(GTK_WIDGET(v), GTK_WIDGET(bn_stage), &p, &at)) return NULL;
    g_ascii_dtostr(out, G_ASCII_DTOSTR_BUF_SIZE, at.x);
    g_strlcat(out, "\x1f", PLACE_LEN);
    g_strlcat(out, g_ascii_dtostr(right, sizeof right, at.y), PLACE_LEN);
    return out;
}

static void presses(GtkGestureClick *g, BnView *v, int n, double x, double y) {
    if (!gtk_widget_contains(GTK_WIDGET(v), x, y)) return;
    char at[PLACE_LEN];
    bn_push((BnEvent){.kind = BN_EV_PRESS, .id = v->id, .a = n, .b = x, .c = y, .d = 1, .mods = mods_of(GTK_EVENT_CONTROLLER(g)), .text = window_place(v, x, y, at)});
}

static void on_released(GtkGestureClick *g, int n, double x, double y, gpointer data) {
    BnView *v = data;
    if (!v->active) return;
    bn_set_active(v, FALSE);
    presses(g, v, n, x, y);
}

static void on_click_cancel(GtkGesture *g, GdkEventSequence *s, gpointer data) {
    (void)g, (void)s;
    bn_set_active(data, FALSE);
}

/* GTK's label keeps each press on a text that can be selected. A click presses what is around it all the same, and
 * a drag selects. */
static BnView *through_view(void) {
    BnView *v = through.id ? bn_find(through.id) : NULL;
    return v && v->born == through.born ? v : NULL;
}

static void end_through(void) {
    BnView *v = through_view();
    through.id = 0;
    if (v) bn_set_active(v, FALSE);
}

static void on_text_pressed(GtkGestureClick *g, int n, double x, double y, gpointer data) {
    (void)n;
    BnView *v = data;
    guint button = gtk_gesture_single_get_current_button(GTK_GESTURE_SINGLE(g));
    if (is_finger(g)) return;
    end_through();
    if (button == GDK_BUTTON_SECONDARY) { if (v->wants & BN_WANTS_CONTEXT) on_pressed(g, n, x, y, v); return; }
    if (button != GDK_BUTTON_PRIMARY || mods_of(GTK_EVENT_CONTROLLER(g)) & BN_SHIFT || bn_link_at(v, x, y)) return;
    BnView *on = v;
    while (on && !(on->wants & BN_WANTS_PRESS)) on = around(on);
    if (!on || !gtk_widget_is_sensitive(GTK_WIDGET(on)) || bn_is_shielded(on)) return;
    through.id = on->id;
    through.born = on->born;
    through.x = x;
    through.y = y;
    bn_set_active(on, TRUE);
}

static void on_text_moved(GtkGesture *g, GdkEventSequence *s, gpointer data) {
    (void)data;
    double x, y;
    if (through.id && gtk_gesture_get_point(g, s, &x, &y) && hypot(x - through.x, y - through.y) >= THROUGH) end_through();
}

static void on_text_released(GtkGestureClick *g, int n, double x, double y, gpointer data) {
    BnView *v = data, *on = is_finger(g) ? NULL : through_view();
    if (!on) return;
    gboolean pressed = on->active;
    end_through();
    graphene_point_t p;
    if (!pressed || !gtk_widget_compute_point(GTK_WIDGET(v), GTK_WIDGET(on), &GRAPHENE_POINT_INIT((float)x, (float)y), &p)) return;
    /* What a trembling hand selected. */
    if (n == 1 && GTK_IS_LABEL(v->inner)) gtk_label_select_region(GTK_LABEL(v->inner), 0, 0);
    presses(g, on, n, (double)p.x, (double)p.y);
}

static void on_text_cancel(GtkGesture *g, GdkEventSequence *s, gpointer data) { (void)g, (void)s, (void)data; end_through(); }

/* A link opens where the pointer is let go, if that is still on it. */
static void on_link_pressed(GtkGestureClick *g, int n, double x, double y, gpointer data) {
    (void)n;
    if (is_finger(g)) return;
    const char *url = bn_link_at(data, x, y);
    g_object_set_data_full(G_OBJECT(g), "bn-link", g_strdup(url), g_free);
    if (url) bn_claim(GTK_GESTURE(g));
}

static void on_link_released(GtkGestureClick *g, int n, double x, double y, gpointer data) {
    (void)n;
    const char *url = bn_link_at(data, x, y), *was = is_finger(g) ? NULL : g_object_get_data(G_OBJECT(g), "bn-link");
    if (url && was && strcmp(url, was) == 0) bn_push((BnEvent){.kind = BN_EV_LINK, .id = ((BnView *)data)->id, .text = url});
}

static guint64 last_on; /* the view of the press before this one */

void bn_forget_clicks(void) { last_on = 0; }

/* GTK's drag gesture does not count clicks. */
int bn_count_clicks(BnView *v, uint32_t button, double x, double y) {
    static double last_x, last_y, last;
    static uint32_t last_button;
    static int n;
    int wait = 400, far = 5;
    double now = bn_now();
    g_object_get(gtk_widget_get_settings(GTK_WIDGET(v)), "gtk-double-click-time", &wait, "gtk-double-click-distance", &far, NULL);
    gboolean again = v->born == last_on && button == last_button && now - last < wait && fabs(x - last_x) <= far && fabs(y - last_y) <= far;
    n = again ? n + 1 : 1;
    last = now;
    last_x = x;
    last_y = y;
    last_on = v->born;
    last_button = button;
    return n;
}

/* A press on a title bar or an edge of the window that the app draws. What can be pressed or dragged there is not
 * meant for that. */
static gboolean is_for_others(BnView *v, double x, double y) {
    GtkWidget *hit = gtk_widget_pick(GTK_WIDGET(v), x, y, GTK_PICK_DEFAULT);
    if (hit && (GTK_IS_SCROLLBAR(hit) || gtk_widget_get_ancestor(hit, GTK_TYPE_SCROLLBAR))) return TRUE;
    for (BnView *on = bn_owner(hit); on && on != v; on = around(on)) if (is_native(on)) return TRUE;
    return v->wants & (BN_WANTS_PRESS | BN_WANTS_POINTER) || bn_is_shielded(v);
}

static gboolean on_bar; /* the drag under way began on a title bar */

static void on_bar_begin(GtkGestureDrag *g, double x, double y, gpointer data) {
    guint button = gtk_gesture_single_get_current_button(GTK_GESTURE_SINGLE(g));
    on_bar = FALSE;
    if (button > GDK_BUTTON_SECONDARY) return;
    if (hits_disabled(data, x, y)) { bn_claim(GTK_GESTURE(g)); return; }
    on_bar = !is_for_others(data, x, y) && bn_bar_pressed(data, GTK_GESTURE(g), button ? button : GDK_BUTTON_PRIMARY, x, y);
}

static void on_bar_move(GtkGestureDrag *g, double dx, double dy, gpointer data) { if (on_bar) bn_bar_dragged(data, g, dx, dy); }

static void on_enter(GtkEventControllerMotion *m, double x, double y, gpointer data) { (void)m, (void)x, (void)y; bn_set_hovered(data, TRUE); }
static void on_leave(GtkEventControllerMotion *m, gpointer data) { (void)m; bn_set_hovered(data, FALSE); }
static void on_motion(GtkEventControllerMotion *m, double x, double y, gpointer data) {
    (void)m;
    BnView *v = data;
    /* If the view came to want this under the pointer, nothing entered it. */
    bn_set_hovered(v, TRUE);
    if (v->links) bn_view_cursor(v, bn_link_at(v, x, y) ? "pointer" : v->inner ? "text" : NULL);
}

/* ---- the wheel ---- */

/* Where the pointer is while the wheel turns. */
static void push_wheel(BnView *v, double dx, double dy, gboolean precise) {
    graphene_point_t p = bn_pointer_place();
    bn_push_wheel(v, (double)p.x, (double)p.y, dx, dy, precise);
}

static gboolean on_wheel(GtkEventControllerScroll *s, double dx, double dy, gpointer data) {
    push_wheel(data, dx, dy, gtk_event_controller_scroll_get_unit(s) == GDK_SCROLL_UNIT_SURFACE);
    return TRUE;
}

/* The two fingers on a touchpad that scroll: which view, since when it was heard of, and how fast. */
static struct { gboolean on; uint64_t id; guint64 born; double at, vx, vy; } pad;

static BnView *pad_view(void) {
    BnView *v = pad.id ? bn_find(pad.id) : NULL;
    return v && v->born == pad.born ? v : NULL;
}

static void on_pad_begin(GtkEventControllerScroll *s, gpointer data) {
    (void)s;
    pad.on = TRUE;
    pad.id = 0;
    for (BnView *v = data; v; v = around(v)) if (v->holder) bn_scroll_catch(v);
}

static void on_pad_end(GtkEventControllerScroll *s, gpointer data) {
    (void)s, (void)data;
    BnView *v = pad_view();
    /* Fingers that rested before they were lifted let it stand. */
    gboolean rests = bn_now() - pad.at > 60;
    if (v) bn_scroll_let_go(v, rests ? 0 : pad.vx, rests ? 0 : pad.vy);
    pad.on = FALSE;
    pad.id = 0;
}

static void pull_with_pad(BnView *v, double dx, double dy) {
    double now = bn_now(), dt = MAX(now - pad.at, 1), k = MIN(dt / 40, 1);
    if (pad_view() != v) { pad.id = v->id; pad.born = v->born; pad.vx = pad.vy = 0; dt = 16; k = 1; }
    pad.vx += (dx / dt - pad.vx) * k;
    pad.vy += (dy / dt - pad.vy) * k;
    pad.at = now;
    bn_scroll_pull(v, dx, dy, pad.vx, pad.vy);
}

/* As far as GtkScrolledWindow goes with a move on the touchpad. */
#define PAD_SPEED 2.5

/* GtkScrolledWindow keeps every turn of the wheel to itself, also one that it has no way to go with,
 * so a row that scrolls sideways would hold up the page it lies in. This hears of a turn first. What
 * is scrolled is the nearest view that can, and that one keeps the turns that follow at once. */
static gboolean on_scroller_wheel(GtkEventControllerScroll *s, double dx, double dy, gpointer data) {
    static guint64 last;
    static double last_at;
    BnView *v = data, *to = NULL;
    double now = bn_now(), sx = dx, sy = dy;
    gboolean precise = gtk_event_controller_scroll_get_unit(s) == GDK_SCROLL_UNIT_SURFACE;
    if (mods_of(GTK_EVENT_CONTROLLER(s)) & BN_SHIFT) { sx = dy; sy = dx; }
    if (dx == 0 && dy == 0) return TRUE;
    for (BnView *o = v; o && !to && (now - last_at < 300 || (pad.on && pad_view())); o = around(o)) if (o->born == last) to = o;
    for (BnView *o = v; o && !to; o = around(o)) {
        if (o->wants & BN_WANTS_WHEEL) { push_wheel(o, dx, dy, precise); return TRUE; }
        if (o->edit ? bn_field_way(o, sy) : bn_scroll_way(o, sx, sy)) to = o;
    }
    /* At its end it gives a little to fingers. */
    for (BnView *o = v; o && !to && pad.on; o = around(o)) if (bn_scroll_gives(o, sx, sy)) to = o;
    if (!to) return TRUE;
    last = to->born;
    last_at = now;
    /* A field of several lines scrolls by itself. */
    if (to->edit) return to != v;
    if (precise && pad.on) pull_with_pad(to, sx * PAD_SPEED, sy * PAD_SPEED);
    else if (precise) bn_scroll_to(to, bn_scroll_at(to, TRUE) + sx * PAD_SPEED, bn_scroll_at(to, FALSE) + sy * PAD_SPEED, 0);
    else bn_scroll_wheel(to, sx, sy);
    return TRUE;
}

/* ---- what a view listens to ---- */

/* GTK keeps a controller for as long as it waits for something, such as another program that still has to say
 * what was dropped. Nothing of that reaches `v` any more, not even the end of what is under way. */
static void let_go(BnView *v, GtkEventController *c) {
    g_signal_handlers_disconnect_by_data(c, v);
}

static void attach(BnView *v, GtkEventController **slot, gboolean want, GtkEventController *(*make)(BnView *)) {
    if (want == (*slot != NULL)) return;
    if (want) {
        *slot = make(v);
        gtk_widget_add_controller(GTK_WIDGET(v), *slot);
    } else {
        if (GTK_IS_GESTURE(*slot)) gtk_gesture_ungroup(GTK_GESTURE(*slot));
        let_go(v, *slot);
        gtk_widget_remove_controller(GTK_WIDGET(v), *slot);
        *slot = NULL;
    }
}

static GtkEventController *make_click(BnView *v) {
    GtkGesture *g = gtk_gesture_click_new();
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(g), 0);
    g_signal_connect(g, "pressed", G_CALLBACK(on_pressed), v);
    g_signal_connect(g, "released", G_CALLBACK(on_released), v);
    g_signal_connect(g, "cancel", G_CALLBACK(on_click_cancel), v);
    return GTK_EVENT_CONTROLLER(g);
}
static GtkEventController *make_link_click(BnView *v) {
    GtkGesture *g = gtk_gesture_click_new();
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(g), GDK_BUTTON_PRIMARY);
    /* Before the label inside starts to select. */
    gtk_event_controller_set_propagation_phase(GTK_EVENT_CONTROLLER(g), GTK_PHASE_CAPTURE);
    g_signal_connect(g, "pressed", G_CALLBACK(on_link_pressed), v);
    g_signal_connect(g, "released", G_CALLBACK(on_link_released), v);
    return GTK_EVENT_CONTROLLER(g);
}
static GtkEventController *make_text_click(BnView *v) {
    GtkGesture *g = gtk_gesture_click_new();
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(g), 0);
    gtk_event_controller_set_propagation_phase(GTK_EVENT_CONTROLLER(g), GTK_PHASE_CAPTURE);
    g_signal_connect(g, "pressed", G_CALLBACK(on_text_pressed), v);
    g_signal_connect(g, "update", G_CALLBACK(on_text_moved), v);
    g_signal_connect(g, "released", G_CALLBACK(on_text_released), v);
    g_signal_connect(g, "cancel", G_CALLBACK(on_text_cancel), v);
    return GTK_EVENT_CONTROLLER(g);
}
static GtkEventController *make_bar(BnView *v) {
    GtkGesture *g = gtk_gesture_drag_new();
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(g), 0);
    g_signal_connect(g, "drag-begin", G_CALLBACK(on_bar_begin), v);
    g_signal_connect(g, "drag-update", G_CALLBACK(on_bar_move), v);
    return GTK_EVENT_CONTROLLER(g);
}
static GtkEventController *make_motion(BnView *v) {
    GtkEventController *m = gtk_event_controller_motion_new();
    g_signal_connect(m, "enter", G_CALLBACK(on_enter), v);
    g_signal_connect(m, "leave", G_CALLBACK(on_leave), v);
    g_signal_connect(m, "motion", G_CALLBACK(on_motion), v);
    return m;
}
static GtkEventController *make_wheel(BnView *v) {
    GtkEventController *s = gtk_event_controller_scroll_new(GTK_EVENT_CONTROLLER_SCROLL_BOTH_AXES);
    g_signal_connect(s, "scroll", G_CALLBACK(on_wheel), v);
    return s;
}
/* A press that turns into a drag is no press. The gesture that came last hears of the pointer first, so this one is
 * made anew when the other was. */
static void attach_carrier(BnView *v) {
    if (v->carried && v->carrier && v->click && gtk_gesture_is_grouped_with(GTK_GESTURE(v->click), GTK_GESTURE(v->carrier))) return;
    if (v->click) attach(v, &v->carrier, FALSE, NULL);
    attach(v, &v->carrier, v->carried != NULL, bn_make_carrier);
    if (v->click && v->carrier) gtk_gesture_group(GTK_GESTURE(v->click), GTK_GESTURE(v->carrier));
}

void bn_view_carry(BnView *v, GdkContentProvider *what) {
    g_clear_object(&v->carried);
    v->carried = what;
    attach_carrier(v);
}

static void on_press_action(GSimpleAction *a, GVariant *p, gpointer data) {
    (void)a, (void)p;
    BnView *v = data;
    if (v->kind != BN_KIND_CONTROL) bn_press(v);
    else if (v->inner && bn_is_reached(v)) gtk_widget_activate(v->inner);
}

/* A screen reader presses a view through an action of its widget. GTK's buttons and switches have
 * one, but not its checkboxes. */
void bn_offer_press(BnView *v) {
    gboolean box = v->kind == BN_KIND_CONTROL && GTK_IS_CHECK_BUTTON(v->inner);
    gboolean on = !(v->wants & BN_DISABLED) && (box || (v->kind != BN_KIND_CONTROL && v->wants & BN_WANTS_PRESS));
    if (on && !v->press) {
        GSimpleActionGroup *group = g_simple_action_group_new();
        v->press = g_simple_action_new("press", NULL);
        g_signal_connect_object(v->press, "activate", G_CALLBACK(on_press_action), v, 0);
        g_action_map_add_action(G_ACTION_MAP(group), G_ACTION(v->press));
        gtk_widget_insert_action_group(box ? v->inner : GTK_WIDGET(v), "view", G_ACTION_GROUP(group));
        g_object_unref(v->press);
        g_object_unref(group);
    }
    if (v->press) g_simple_action_set_enabled(v->press, on);
}

void bn_view_goes(BnView *v) {
    GtkEventController **all[] = {&v->click, &v->links_click, &v->text_click, &v->bar, &v->motion, &v->wheel, &v->carrier};
    for (size_t i = 0; i < G_N_ELEMENTS(all); i++) {
        if (*all[i]) let_go(v, *all[i]);
        *all[i] = NULL;
    }
}

void bn_view_wants(BnView *v, uint32_t wants) {
    gboolean own = v->kind == BN_KIND_CONTROL, off = (wants & BN_DISABLED) != 0, linked = v->links != NULL;
    uint32_t told = off ? 0 : wants;
    gboolean asks = wants & ~v->wants & BN_WANTS_LOAD && v->uri;
    gboolean edge = ((v->wants ^ wants) & BN_RESIZE_ANY) != 0;
    v->wants = wants;
    if (asks) bn_tell_picture(v);
    if (edge) bn_view_cursor(v, NULL);
    /* The core forgets these as well, so nobody waits for their end. */
    if (!(told & BN_WANTS_HOVER)) v->hovered = FALSE;
    /* A press needs it too, and may be under way: the focus that comes with it often changes what is wanted. */
    if (!(told & (BN_WANTS_ACTIVE | BN_WANTS_PRESS))) v->active = FALSE;
    /* GTK would pass the focus on by itself. What is inside loses it only when all of this is off. */
    if (off || (gtk_widget_is_focus(GTK_WIDGET(v)) && !(wants & BN_FOCUSABLE))) bn_drop_focus(GTK_WIDGET(v));
    gtk_widget_set_focusable(GTK_WIDGET(v), (told & BN_FOCUSABLE) && !v->edit && !own);
    gtk_widget_set_sensitive(GTK_WIDGET(v), !off);
    attach(v, &v->links_click, linked, make_link_click);
    attach(v, &v->text_click, v->layout && v->inner, make_text_click);
    gboolean clicks = wants & BN_WANTS_CONTEXT || (!own && !v->element && (v->edit || wants & (BN_WANTS_PRESS | BN_FOCUSABLE)));
    attach(v, &v->click, clicks, make_click);
    /* The one that came last hears of the pointer first. */
    if (v->click && v->bar && !gtk_gesture_is_grouped_with(GTK_GESTURE(v->click), GTK_GESTURE(v->bar))) attach(v, &v->bar, FALSE, NULL);
    attach(v, &v->bar, (wants & (BN_WINDOW_DRAG | BN_RESIZE_ANY)) != 0, make_bar);
    /* Otherwise each would take the pointer from the other. */
    if (v->click && v->bar) gtk_gesture_group(GTK_GESTURE(v->click), GTK_GESTURE(v->bar));
    attach(v, &v->motion, linked || wants & BN_WANTS_HOVER, make_motion);
    attach(v, &v->wheel, (wants & BN_WANTS_WHEEL) != 0 && !v->holder, make_wheel);
    attach_carrier(v);
    bn_offer_press(v);
    bn_view_aim(v);
}

gboolean bn_press(BnView *v) {
    if (!(v->wants & BN_WANTS_PRESS) || !gtk_widget_is_sensitive(GTK_WIDGET(v)) || !bn_is_reached(v)) return FALSE;
    bn_push((BnEvent){.kind = BN_EV_PRESS, .id = v->id, .a = 1});
    return TRUE;
}

gboolean bn_press_link(BnView *v, const char *url) {
    for (guint i = 0; v->links && i < v->links->len; i++) {
        if (strcmp(g_array_index(v->links, BnLink, i).url, url) != 0) continue;
        bn_push((BnEvent){.kind = BN_EV_LINK, .id = v->id, .text = url});
        return TRUE;
    }
    return FALSE;
}

/* ---- overlays ---- */

/* The child of the stage that `v` is in: the page or an overlay. */
static BnView *root_of(BnView *v) {
    GtkWidget *w = GTK_WIDGET(v);
    while (w && gtk_widget_get_parent(w) != GTK_WIDGET(bn_stage)) w = gtk_widget_get_parent(w);
    return w ? BN_VIEW(w) : NULL;
}

static BnView *last_child(void) { GtkWidget *w = gtk_widget_get_last_child(GTK_WIDGET(bn_stage)); return w ? BN_VIEW(w) : NULL; }
static BnView *before(BnView *v) { GtkWidget *w = gtk_widget_get_prev_sibling(GTK_WIDGET(v)); return w ? BN_VIEW(w) : NULL; }

static BnView *top_overlay(void) {
    BnView *v = last_child();
    while (v && v->layer > 0 && v->wants & BN_PASSIVE) v = before(v);
    return v && v->layer > 0 ? v : NULL;
}

void bn_update_reach(void) {
    gboolean below = FALSE;
    for (BnView *v = bn_stage ? last_child() : NULL; v; v = before(v)) {
        if (below) gtk_widget_set_can_target(GTK_WIDGET(v), FALSE); else bn_view_aim(v);
        if (v->layer > 0 && v->wants & BN_MODAL) below = TRUE;
    }
}

gboolean bn_is_reached(BnView *v) {
    BnView *in = root_of(v);
    for (BnView *o = last_child(); o && o != in; o = before(o)) if (o->layer > 0 && o->wants & BN_MODAL) return FALSE;
    return in != NULL;
}

/* A press on an empty place beside a field ends its editing, so that a list hears its keys again. What can be
 * pressed or dragged but does not take the focus leaves it on purpose, such as the choices below the
 * field, a button that acts on its text or a bar that scrolls. */
void bn_leave_field(GtkWidget *hit, BnView *on) {
    BnView *in = on ? root_of(on) : NULL;
    BnView *f = focus_view(), *own = f && f->edit ? root_of(f) : NULL;
    if (!own || (in ? in != own : own->layer > 0)) return;
    if (hit && (!gtk_widget_is_sensitive(hit) || GTK_IS_SCROLLBAR(hit) || gtk_widget_get_ancestor(hit, GTK_TYPE_SCROLLBAR))) return;
    const uint32_t uses = BN_WANTS_PRESS | BN_WANTS_POINTER | BN_FOCUSABLE | BN_WINDOW_DRAG | BN_RESIZE_ANY;
    for (BnView *v = on; v; v = around(v)) if (v->wants & uses || is_native(v)) return;
    gtk_window_set_focus(GTK_WINDOW(bn_window), NULL);
}

/* A press closes the overlays in front of what it lands on, and does nothing else then. Those are
 * told what was pressed: the core knows which overlays belong together. */
gboolean bn_press_beside(GtkWidget *hit, BnView *on, gboolean leaves) {
    by_key = by_tab = FALSE;
    gtk_window_set_focus_visible(GTK_WINDOW(bn_window), FALSE);
    tell_ring();
    BnView *in = on ? root_of(on) : NULL;
    /* A press on a notice is not one beside what is open. */
    if (in && in->layer > 0 && in->wants & BN_PASSIVE) return FALSE;
    gboolean any = FALSE;
    char id[24];
    g_snprintf(id, sizeof id, "%" G_GUINT64_FORMAT, on ? on->id : (guint64)0);
    for (BnView *v = last_child(); v && v != in && v->layer > 0; v = before(v)) {
        if (v->wants & BN_PASSIVE) continue;
        bn_push((BnEvent){.kind = BN_EV_DISMISS, .id = v->id, .a = 1, .text = id});
        if (!(v->wants & BN_PRESS_THROUGH)) any = TRUE;
    }
    if (!any && leaves) bn_leave_field(hit, on);
    return any;
}

/* ---- keys ---- */

/* The names are those of KeyboardEvent.key on the web. Alt with Shift is Meta on most keyboards of X11. */
static const char *key_name(guint key, char buf[8]) {
    static const struct { guint key; const char *name; } names[] = {
        {GDK_KEY_Return, "Enter"}, {GDK_KEY_KP_Enter, "Enter"}, {GDK_KEY_ISO_Enter, "Enter"}, {GDK_KEY_Tab, "Tab"}, {GDK_KEY_KP_Tab, "Tab"}, {GDK_KEY_ISO_Left_Tab, "Tab"},
        {GDK_KEY_Escape, "Escape"}, {GDK_KEY_BackSpace, "Backspace"}, {GDK_KEY_Delete, "Delete"}, {GDK_KEY_KP_Delete, "Delete"}, {GDK_KEY_Insert, "Insert"}, {GDK_KEY_KP_Insert, "Insert"},
        {GDK_KEY_Up, "ArrowUp"}, {GDK_KEY_Down, "ArrowDown"}, {GDK_KEY_Left, "ArrowLeft"}, {GDK_KEY_Right, "ArrowRight"},
        {GDK_KEY_KP_Up, "ArrowUp"}, {GDK_KEY_KP_Down, "ArrowDown"}, {GDK_KEY_KP_Left, "ArrowLeft"}, {GDK_KEY_KP_Right, "ArrowRight"},
        {GDK_KEY_Home, "Home"}, {GDK_KEY_End, "End"}, {GDK_KEY_Page_Up, "PageUp"}, {GDK_KEY_Page_Down, "PageDown"},
        {GDK_KEY_KP_Home, "Home"}, {GDK_KEY_KP_End, "End"}, {GDK_KEY_KP_Page_Up, "PageUp"}, {GDK_KEY_KP_Page_Down, "PageDown"},
        {GDK_KEY_Shift_L, "Shift"}, {GDK_KEY_Shift_R, "Shift"}, {GDK_KEY_Control_L, "Control"}, {GDK_KEY_Control_R, "Control"},
        {GDK_KEY_Alt_L, "Alt"}, {GDK_KEY_Alt_R, "Alt"}, {GDK_KEY_Meta_L, "Alt"}, {GDK_KEY_Meta_R, "Alt"}, {GDK_KEY_ISO_Level3_Shift, "AltGraph"}, {GDK_KEY_Multi_key, "Compose"}, {GDK_KEY_Super_L, "Meta"}, {GDK_KEY_Super_R, "Meta"}, {GDK_KEY_Menu, "ContextMenu"},
        {GDK_KEY_Caps_Lock, "CapsLock"}, {GDK_KEY_Num_Lock, "NumLock"}, {GDK_KEY_Scroll_Lock, "ScrollLock"}, {GDK_KEY_Print, "PrintScreen"}, {GDK_KEY_Pause, "Pause"}, {GDK_KEY_Help, "Help"},
        {GDK_KEY_Clear, "Clear"}, {GDK_KEY_Undo, "Undo"}, {GDK_KEY_Redo, "Redo"}, {GDK_KEY_Cut, "Cut"}, {GDK_KEY_Copy, "Copy"}, {GDK_KEY_Paste, "Paste"},
        {GDK_KEY_ZoomIn, "ZoomIn"}, {GDK_KEY_ZoomOut, "ZoomOut"}, {GDK_KEY_Eject, "Eject"}, {GDK_KEY_MonBrightnessUp, "BrightnessUp"}, {GDK_KEY_MonBrightnessDown, "BrightnessDown"},
        {GDK_KEY_AudioPlay, "MediaPlayPause"}, {GDK_KEY_AudioPause, "MediaPause"}, {GDK_KEY_AudioStop, "MediaStop"}, {GDK_KEY_AudioNext, "MediaTrackNext"}, {GDK_KEY_AudioPrev, "MediaTrackPrevious"},
        {GDK_KEY_AudioRecord, "MediaRecord"}, {GDK_KEY_AudioRewind, "MediaRewind"}, {GDK_KEY_AudioForward, "MediaFastForward"},
        {GDK_KEY_AudioMute, "AudioVolumeMute"}, {GDK_KEY_AudioLowerVolume, "AudioVolumeDown"}, {GDK_KEY_AudioRaiseVolume, "AudioVolumeUp"}, {GDK_KEY_AudioMicMute, "MicrophoneVolumeMute"},
        {GDK_KEY_Back, "BrowserBack"}, {GDK_KEY_Forward, "BrowserForward"}, {GDK_KEY_Refresh, "BrowserRefresh"}, {GDK_KEY_Reload, "BrowserRefresh"}, {GDK_KEY_Stop, "BrowserStop"},
        {GDK_KEY_Search, "BrowserSearch"}, {GDK_KEY_Favorites, "BrowserFavorites"}, {GDK_KEY_HomePage, "BrowserHome"}, {GDK_KEY_Mail, "LaunchMail"}, {GDK_KEY_Calculator, "LaunchApplication2"}};
    for (size_t i = 0; i < G_N_ELEMENTS(names); i++) if (names[i].key == key) return names[i].name;
    if (key >= GDK_KEY_F1 && key <= GDK_KEY_F24) { g_snprintf(buf, 8, "F%u", key - GDK_KEY_F1 + 1); return buf; }
    gunichar c = gdk_keyval_to_unicode(key);
    const char *own = gdk_keyval_name(key);
    /* The app may still know it by its place. */
    if (own && g_str_has_prefix(own, "dead_")) return "Dead";
    if (!c || g_unichar_iscntrl(c)) return "Unidentified";
    buf[g_unichar_to_utf8(c, buf)] = 0;
    return buf;
}

/* A key that says nothing by itself: an input method may make something of it. */
static gboolean is_nameless(const char *name) { return !strcmp(name, "Dead") || !strcmp(name, "Compose") || !strcmp(name, "Unidentified"); }

/* The key's place, as the web names it. X11 and Wayland number keys as the kernel does, from 8. */
static const char *place_name(guint code) {
    static const char *const names[] = {
        [1] = "Escape", "Digit1", "Digit2", "Digit3", "Digit4", "Digit5", "Digit6", "Digit7", "Digit8", "Digit9", "Digit0", "Minus", "Equal",
        "Backspace", "Tab", "KeyQ", "KeyW", "KeyE", "KeyR", "KeyT", "KeyY", "KeyU", "KeyI", "KeyO", "KeyP", "BracketLeft", "BracketRight", "Enter",
        "ControlLeft", "KeyA", "KeyS", "KeyD", "KeyF", "KeyG", "KeyH", "KeyJ", "KeyK", "KeyL", "Semicolon", "Quote", "Backquote", "ShiftLeft",
        "Backslash", "KeyZ", "KeyX", "KeyC", "KeyV", "KeyB", "KeyN", "KeyM", "Comma", "Period", "Slash", "ShiftRight", "NumpadMultiply", "AltLeft",
        "Space", "CapsLock", "F1", "F2", "F3", "F4", "F5", "F6", "F7", "F8", "F9", "F10", "NumLock", "ScrollLock", "Numpad7", "Numpad8", "Numpad9",
        "NumpadSubtract", "Numpad4", "Numpad5", "Numpad6", "NumpadAdd", "Numpad1", "Numpad2", "Numpad3", "Numpad0", "NumpadDecimal", [85] = "Lang5",
        "IntlBackslash", "F11", "F12", "IntlRo", "Lang3", "Lang4", "Convert", "KanaMode", "NonConvert", [96] = "NumpadEnter", "ControlRight",
        "NumpadDivide", "PrintScreen", "AltRight", [102] = "Home", "ArrowUp", "PageUp", "ArrowLeft", "ArrowRight", "End", "ArrowDown", "PageDown",
        "Insert", "Delete", [113] = "AudioVolumeMute", "AudioVolumeDown", "AudioVolumeUp", "Power", "NumpadEqual", [119] = "Pause", "ShowAllWindows",
        "NumpadComma", "Lang1", "Lang2", "IntlYen", "MetaLeft", "MetaRight", "ContextMenu", "BrowserStop", "Again", [131] = "Undo", "Select", "Copy",
        "Open", "Paste", "Find", "Cut", "Help", [140] = "LaunchApp2", [142] = "Sleep", "WakeUp", "LaunchApp1", [155] = "LaunchMail", "BrowserFavorites",
        [158] = "BrowserBack", "BrowserForward", [161] = "Eject", [163] = "MediaTrackNext", "MediaPlayPause", "MediaTrackPrevious", "MediaStop",
        "MediaRecord", "MediaRewind", [171] = "MediaSelect", "BrowserHome", "BrowserRefresh", [179] = "NumpadParenLeft", "NumpadParenRight",
        [183] = "F13", "F14", "F15", "F16", "F17", "F18", "F19", "F20", "F21", "F22", "F23", "F24", [201] = "MediaPause", [207] = "MediaPlay",
        "MediaFastForward", [217] = "BrowserSearch", [224] = "BrightnessDown", "BrightnessUp", [227] = "DisplayToggleIntExt", [231] = "MailSend",
        "MailReply", "MailForward"};
    const char *name = code >= 8 && code - 8 < G_N_ELEMENTS(names) ? names[code - 8] : NULL;
    return name ? name : "";
}

/* On a Greek or Russian keyboard, Ctrl and the key with C on it is still Ctrl+C. If no layout
 * with these letters is there to ask, the key's place says which one it is. */
static guint latin(guint key, guint code, GdkModifierType state) {
    if (gdk_keyval_to_unicode(key) < 128 || !(state & (GDK_CONTROL_MASK | GDK_ALT_MASK | GDK_SUPER_MASK))) return key;
    GdkKeymapKey *keys = NULL;
    guint *values = NULL, found = key;
    int n = 0;
    if (!gdk_display_map_keycode(gdk_display_get_default(), code, &keys, &values, &n)) return key;
    for (int i = 0; i < n && found == key; i++) {
        gunichar c = gdk_keyval_to_unicode(values[i]);
        if (keys[i].level == 0 && c > ' ' && c < 127) found = values[i];
    }
    g_free(keys);
    g_free(values);
    const char *place = place_name(code);
    if (found == key && g_str_has_prefix(place, "Key")) found = (guint)g_ascii_tolower(place[3]);
    return found;
}

/* What the key types without modifiers, in the layout at work. */
static void base_text(GtkEventControllerKey *k, guint code, char buf[8]) {
    buf[0] = 0;
    GdkEvent *e = k ? gtk_event_controller_get_current_event(GTK_EVENT_CONTROLLER(k)) : NULL;
    int layout = e && (gdk_event_get_event_type(e) == GDK_KEY_PRESS || gdk_event_get_event_type(e) == GDK_KEY_RELEASE) ? (int)gdk_key_event_get_layout(e) : 0, n = 0;
    GdkKeymapKey *keys = NULL;
    guint *values = NULL;
    if (!code || !gdk_display_map_keycode(gdk_display_get_default(), code, &keys, &values, &n)) return;
    for (int i = 0; i < n; i++) {
        gunichar c = gdk_keyval_to_unicode(values[i]);
        if (keys[i].level != 0 || keys[i].group != layout || !c || g_unichar_iscntrl(c)) continue;
        buf[g_unichar_to_utf8(c, buf)] = 0;
        break;
    }
    g_free(keys);
    g_free(values);
}

static gboolean is_modifier(const char *name) {
    return !strcmp(name, "Shift") || !strcmp(name, "Control") || !strcmp(name, "Alt") || !strcmp(name, "Meta") || !strcmp(name, "AltGraph") || !strcmp(name, "CapsLock");
}

static uint32_t own_mod(const char *name) { return !strcmp(name, "Shift") ? BN_SHIFT : !strcmp(name, "Control") ? BN_CTRL : !strcmp(name, "Alt") ? BN_ALT : !strcmp(name, "Meta") ? BN_SUPER : 0; }

/* The keys that are down, by their place, and what the app was told of each: nothing if it had no use for it. */
typedef struct { guint code; uint32_t own; gboolean told; uint64_t id; uint32_t mods; char text[64]; } Down;
static GArray *down_keys;

static Down *down_key(guint code) {
    for (guint i = 0; down_keys && i < down_keys->len; i++) if (g_array_index(down_keys, Down, i).code == code) return &g_array_index(down_keys, Down, i);
    return NULL;
}

/* Returns whether it was down already, as it is while it repeats. */
static gboolean goes_down(guint code, uint32_t own) {
    if (down_key(code)) return TRUE;
    if (!down_keys) down_keys = g_array_new(FALSE, FALSE, sizeof(Down));
    Down d = {.code = code, .own = own};
    g_array_append_val(down_keys, d);
    return FALSE;
}

/* What is held once a key went down or up. GTK tells what was held before. */
static uint32_t mods_after(const char *name, GdkModifierType state, gboolean down) {
    uint32_t own = own_mod(name);
    if (down) return bn_mods_from(state) | own;
    /* One of two that do the same may still be down. */
    for (guint i = 0; own && down_keys && i < down_keys->len; i++) if (g_array_index(down_keys, Down, i).own == own) own = 0;
    return bn_mods_from(state) & ~own;
}

static gboolean is_plain_tab(const char *name, uint32_t mods) { return !strcmp(name, "Tab") && !(mods & ~(uint32_t)BN_SHIFT); }

/* Enter with Ctrl, Alt or Super in a field of several lines, which sends a comment: the app's, as in a
 * browser. GTK would break the line and say nothing. Where Enter alone sends, it does that with Alt. */
static gboolean sends_field(BnView *v, const char *name, uint32_t mods) {
    if (!GTK_IS_TEXT_VIEW(v->edit) || strcmp(name, "Enter")) return FALSE;
    return mods & (BN_CTRL | BN_ALT | BN_SUPER) && !(mods == BN_ALT && bn_field_sends(v, 0));
}

/* The menu key opens the menu of the nearest view that has one, at its lower corner. */
static gboolean open_context(BnView *v) {
    while (v && !(v->wants & BN_WANTS_CONTEXT)) v = around(v);
    if (!v) return FALSE;
    gboolean rtl = gtk_widget_get_default_direction() == GTK_TEXT_DIR_RTL;
    bn_push((BnEvent){.kind = BN_EV_CONTEXT, .id = v->id, .a = rtl ? v->frame.w : 0, .b = v->frame.h});
    return TRUE;
}

/* `how`: c of BN_EV_KEY. */
static void tell_key(guint code, uint64_t id, const char *text, uint32_t mods, gboolean down, gboolean repeat, int how) {
    Down *d = code ? down_key(code) : NULL;
    if (d && down) { d->told = TRUE; d->id = id; d->mods = mods; g_strlcpy(d->text, text, sizeof d->text); }
    bn_push((BnEvent){.kind = BN_EV_KEY, .id = id, .a = down, .b = repeat, .c = how, .mods = mods, .text = text});
}

static char *key_text(GtkEventControllerKey *k, guint code, const char *name, uint32_t mods) {
    char base[8];
    gboolean types = !(mods & ~(uint32_t)BN_SHIFT) && g_utf8_strlen(name, -1) == 1;
    base_text(k, code, base);
    return g_strdup_printf("%s\x1f%s\x1f%s\x1f%s", name, types ? name : "", place_name(code), base);
}

/* Sends a key to the app, or what it stands for. `k` and `code` are of the event it came with, if there
 * is one. */
static void send_key(GtkEventControllerKey *k, guint code, const char *name, uint32_t mods, gboolean down, gboolean repeat) {
    BnView *v = focus_view();
    gboolean enter = strcmp(name, "Enter") == 0, space = strcmp(name, " ") == 0;
    if (!down && space && space_on) {
        BnView *held = bn_find(space_on);
        space_on = 0;
        if (held && held->active) { bn_set_active(held, FALSE); bn_press(held); }
        return;
    }
    if (down && !mods && strcmp(name, "Escape") == 0 && top_overlay()) {
        bn_push((BnEvent){.kind = BN_EV_DISMISS, .id = top_overlay()->id});
        return;
    }
    if ((enter || space) && !(mods & ~(uint32_t)BN_SHIFT) && v && !v->inner && v->wants & BN_WANTS_PRESS && !(v->wants & BN_WANTS_KEYS)) {
        if (!down || repeat) return;
        if (enter) { bn_press(v); return; }
        /* The space bar holds it down, like the pointer. */
        space_on = v->id;
        bn_set_active(v, TRUE);
        return;
    }
    if (down && (strcmp(name, "ContextMenu") == 0 || (strcmp(name, "F10") == 0 && mods == BN_SHIFT)) && open_context(v)) return;
    char *text = key_text(k, code, name, mods);
    tell_key(code, v ? v->id : 1, text, mods, down, repeat, 0);
    g_free(text);
}

/* A shortcut such as Ctrl+C says nothing about how the user gets around. */
static void note_key(const char *name, uint32_t mods) {
    if (is_modifier(name)) return;
    by_tab = is_plain_tab(name, mods);
    if (mods & ~(uint32_t)BN_SHIFT) return;
    by_key = TRUE;
    gtk_window_set_focus_visible(GTK_WINDOW(bn_window), TRUE);
    /* Tab mostly takes the focus elsewhere. If not, its end tells. */
    if (!by_tab) tell_ring();
}

void bn_key(const char *name, uint32_t mods) {
    note_key(name, mods);
    send_key(NULL, 0, name, mods, TRUE, FALSE);
    send_key(NULL, 0, name, mods, FALSE, FALSE);
}

/* ---- keys that wait ---- */

/* The core may want a key before the field that has the focus. Then the event is kept until the answer comes, with
 * all keys behind it, and goes through GTK once more: first the one that the app had no use for, straight to its
 * field, and then the others as if they came now. */
typedef struct { uint32_t mods; char key[32]; } Taken;
static GArray *taken;
static GdkEvent *waiting;      /* the one that the app was asked about */
static GQueue held = G_QUEUE_INIT; /* those that came after it */
typedef struct { GdkEvent *event; gboolean answered; } Again;
static GQueue again = G_QUEUE_INIT; /* those on their way through GTK */
static gboolean answered;      /* the key at hand was answered: the field has it, and the app hears no more of it */
static gboolean repeats;

void bn_take_keys(BnIn *in) {
    uint16_t n = bn_u16(in);
    if (!taken) taken = g_array_new(FALSE, FALSE, sizeof(Taken));
    g_array_set_size(taken, 0);
    for (; n && !in->bad; n--) {
        Taken t = {bn_u32(in), ""};
        BnStr s = bn_str(in);
        if (in->bad || !s.len || s.len >= sizeof t.key) continue;
        memcpy(t.key, s.p, s.len);
        g_array_append_val(taken, t);
    }
}

static gboolean is_taken(GtkEventControllerKey *k, guint code, const char *name, uint32_t mods) {
    if (!taken || !taken->len) return FALSE;
    char base[8];
    base_text(k, code, base);
    for (guint i = 0; i < taken->len; i++) {
        Taken *t = &g_array_index(taken, Taken, i);
        if (!strcmp(t->key, "*")) return TRUE;
        /* With Shift a key has another name, but it is the same key. */
        if (t->mods == mods && (!strcmp(t->key, name) || (*base && !strcmp(t->key, base)) || (g_utf8_strlen(name, -1) == 1 && !g_ascii_strcasecmp(t->key, name)))) return TRUE;
    }
    return FALSE;
}

static void once_more(GdkEvent *e, gboolean was_answered) {
    Again *a = g_new0(Again, 1);
    *a = (Again){e, was_answered};
    g_queue_push_tail(&again, a);
G_GNUC_BEGIN_IGNORE_DEPRECATIONS
    gdk_display_put_event(gdk_event_get_display(e), e);
G_GNUC_END_IGNORE_DEPRECATIONS
}

void bn_pass_key(gboolean on) {
    GdkEvent *e = g_steal_pointer(&waiting);
    if (!e) return;
    if (on) once_more(e, TRUE); else gdk_event_unref(e);
    while ((e = g_queue_pop_head(&held))) once_more(e, FALSE);
}

/* Whether a key has to stay behind others. */
static gboolean stays_behind(GtkEventControllerKey *k) {
    GdkEvent *e = gtk_event_controller_get_current_event(GTK_EVENT_CONTROLLER(k));
    Again *a = g_queue_peek_head(&again);
    answered = FALSE;
    if (!e) return FALSE;
    if (a && a->event == e) {
        answered = a->answered;
        g_queue_pop_head(&again);
        g_free(a);
        gdk_event_unref(e);
        return FALSE;
    }
    if (waiting) { g_queue_push_tail(&held, gdk_event_ref(e)); return TRUE; }
    if (a) { once_more(gdk_event_ref(e), FALSE); return TRUE; }
    return FALSE;
}

static void forget_waiting(void) {
    GdkEvent *e;
    Again *a;
    g_clear_pointer(&waiting, gdk_event_unref);
    while ((e = g_queue_pop_head(&held))) gdk_event_unref(e);
    while ((a = g_queue_pop_head(&again))) { gdk_event_unref(a->event); g_free(a); }
}

/* ---- typing without a focus ---- */

/* The field that gets what is typed while none has the focus. The core sends it the letters. An input method cannot
 * compose there, so as soon as one begins to the field gets the focus and the key again. */
static uint64_t typing_goal;
static gboolean nowhere, filtering, began, came;
static struct { GdkEvent *event; char *name; guint code; uint32_t mods; gboolean repeat; } unsure; /* the input method has yet to say what it is */

void bn_type_into(uint64_t id) {
    typing_goal = id;
    if (!id) leave_nowhere();
}

static void drop_unsure(void) {
    g_clear_pointer(&unsure.event, gdk_event_unref);
    g_clear_pointer(&unsure.name, g_free);
}

static void leave_nowhere(void) {
    drop_unsure();
    if (!nowhere) return;
    nowhere = FALSE;
    gtk_im_context_focus_out(typing);
    gtk_im_context_reset(typing);
    gtk_im_context_set_client_widget(typing, NULL);
}

static void go_to_goal(void) {
    BnView *v = bn_find(typing_goal);
    GdkEvent *e = g_steal_pointer(&unsure.event);
    leave_nowhere();
    if (v) bn_grab(v, FALSE);
    if (v && e) once_more(e, TRUE); else if (e) gdk_event_unref(e);
}

static void composes_nowhere(void) {
    if (!nowhere) return;
    if (filtering) began = TRUE; else go_to_goal();
}

/* A letter that the input method had no use for is a key like any other. */
static gboolean awaits_letters(const char *text) {
    (void)text;
    if (!nowhere) return FALSE;
    came = TRUE;
    if (filtering || !unsure.name) return TRUE;
    char *name = g_steal_pointer(&unsure.name);
    send_key(NULL, unsure.code, name, unsure.mods, TRUE, unsure.repeat);
    g_free(name);
    drop_unsure();
    return TRUE;
}

/* Asks the input method about a key that no field gets. TRUE if it goes no further. */
static gboolean asks_nowhere(GtkEventControllerKey *k, guint code, const char *name, uint32_t mods) {
    BnView *f = focus_view();
    GdkEvent *e = gtk_event_controller_get_current_event(GTK_EVENT_CONTROLLER(k));
    if (!typing_goal || !e || typed_into || (f && f->edit) || mods & (BN_CTRL | BN_ALT | BN_SUPER)) return FALSE;
    if (!nowhere) {
        need_typing();
        nowhere = TRUE;
        gtk_im_context_set_client_widget(typing, GTK_WIDGET(bn_stage));
        gtk_im_context_focus_in(typing);
    }
    drop_unsure();
    unsure.event = gdk_event_ref(e);
    began = came = FALSE;
    filtering = TRUE;
    gboolean used = gtk_im_context_filter_keypress(typing, e);
    filtering = FALSE;
    if (began) { go_to_goal(); return TRUE; }
    if (!used || came) { drop_unsure(); return FALSE; }
    unsure.name = g_strdup(name);
    unsure.code = code;
    unsure.mods = mods;
    unsure.repeat = repeats;
    return TRUE;
}

static gboolean is_in_window(BnView *v) {
    graphene_rect_t at, all = GRAPHENE_RECT_INIT(0, 0, (float)gtk_widget_get_width(bn_window), (float)gtk_widget_get_height(bn_window));
    return gtk_widget_compute_bounds(GTK_WIDGET(v), bn_window, &at) && graphene_rect_intersection(&at, &all, NULL);
}

/* On the way in: Tab, every key while no widget of GTK's has the focus, and Backspace where a field
 * has nothing to take away. */
static gboolean on_key_first(GtkEventControllerKey *k, guint key, guint code, GdkModifierType state, gpointer data) {
    (void)data;
    char buf[8];
    if (stays_behind(k)) return TRUE;
    BnView *v = focus_view();
    const char *name = key_name(latin(key, code, state), buf);
    uint32_t mods = name ? mods_after(name, state, TRUE) : bn_mods_from(state);
    if (!answered) repeats = goes_down(code, name ? own_mod(name) : 0);
    gboolean writes = v && (v->edit || v == typed_into), composes = v && (v->composing || (v == typed_into && composed));
    if (writes && name && !answered && !composes && !v->typing.secret && !is_modifier(name) && !is_nameless(name) && is_taken(k, code, name, mods)) {
        note_key(name, mods);
        waiting = gdk_event_ref(gtk_event_controller_get_current_event(GTK_EVENT_CONTROLLER(k)));
        char *text = key_text(k, code, name, mods);
        tell_key(code, v->id, text, mods, TRUE, repeats, 4);
        g_free(text);
        return TRUE;
    }
    if (types_with(k)) { by_key = TRUE; by_tab = FALSE; tell_ring(); return TRUE; }
    if (asks_nowhere(k, code, name, mods)) return TRUE;
    if (!name || (v && v->composing)) return FALSE;
    note_key(name, mods);
    if (is_native(v)) {
        /* GTK would put the menu of a field where nobody sees it. */
        if ((!strcmp(name, "ContextMenu") || (!strcmp(name, "F10") && mods == BN_SHIFT)) && !is_in_window(v)) return TRUE;
        if (!strcmp(name, "Enter") && bn_field_sends(v, mods)) {
            /* An input method may choose a word with it, also when it shows none in the field. */
            if (gtk_text_view_im_context_filter_keypress(GTK_TEXT_VIEW(v->edit), gtk_event_controller_get_current_event(GTK_EVENT_CONTROLLER(k)))) return TRUE;
            bn_field_typed(v, name);
            if (!repeats) bn_field_submit(v);
            return TRUE;
        }
        gboolean apps = is_plain_tab(name, mods) || (!strcmp(name, "Backspace") && !mods && bn_field_at_start(v)) || sends_field(v, name, mods);
        if (v->edit && !is_modifier(name) && !is_nameless(name) && !is_plain_tab(name, mods) && !(mods & (BN_CTRL | BN_ALT | BN_SUPER))) bn_field_typed(v, name);
        if (!apps || answered) return FALSE;
    } else if (answered) return TRUE;
    /* What an element has in it is GTK's to go through, up to its end. */
    if (v && v->element && v->inner && is_plain_tab(name, mods) && gtk_widget_child_focus(v->inner, mods ? GTK_DIR_TAB_BACKWARD : GTK_DIR_TAB_FORWARD)) return TRUE;
    send_key(k, code, name, mods, TRUE, repeats);
    /* Shortcuts may also be GTK's or the desktop's. */
    return !(mods & (BN_CTRL | BN_ALT | BN_SUPER)) || g_utf8_strlen(name, -1) > 1;
}

/* On the way out: what a widget of GTK's left over. */
static gboolean on_key_last(GtkEventControllerKey *k, guint key, guint code, GdkModifierType state, gpointer data) {
    (void)data;
    char buf[8];
    BnView *v = focus_view();
    const char *name = key_name(latin(key, code, state), buf);
    if (!name || !is_native(v) || v->composing) return FALSE;
    if (!answered) send_key(k, code, name, mods_after(name, state, TRUE), TRUE, repeats);
    /* GTK would move the focus with these. */
    return strncmp(name, "Arrow", 5) == 0;
}

/* GtkScrolledWindow would scroll with these. What scrolls, if nobody has another use for the key, is
 * for the core to say. */
static gboolean on_scroller_key(GtkEventControllerKey *k, guint key, guint code, GdkModifierType state, gpointer data) {
    char buf[8];
    const char *name = key_name(latin(key, code, state), buf);
    if (!name || !(g_str_has_prefix(name, "Arrow") || g_str_has_prefix(name, "Page") || !strcmp(name, "Home") || !strcmp(name, "End"))) return FALSE;
    BnView *v = focus_view();
    if (!is_native(v) || v->composing) return FALSE;
    on_key_last(k, key, code, state, data);
    return TRUE;
}

void bn_watch_scroller(BnView *v, GtkWidget *scroller) {
    /* The controllers that came last are asked first. */
    GtkEventController *c = gtk_event_controller_scroll_new(GTK_EVENT_CONTROLLER_SCROLL_BOTH_AXES);
    g_signal_connect(c, "scroll", G_CALLBACK(on_scroller_wheel), v);
    g_signal_connect(c, "scroll-begin", G_CALLBACK(on_pad_begin), v);
    g_signal_connect(c, "scroll-end", G_CALLBACK(on_pad_end), v);
    gtk_widget_add_controller(scroller, c);
    if (!v->holder) return;
    c = gtk_event_controller_key_new();
    g_signal_connect(c, "key-pressed", G_CALLBACK(on_scroller_key), NULL);
    gtk_widget_add_controller(scroller, c);
}

static void on_key_up(GtkEventControllerKey *k, guint key, guint code, GdkModifierType state, gpointer data) {
    (void)data;
    char buf[8];
    if (stays_behind(k)) return;
    const char *name = key_name(latin(key, code, state), buf);
    Down *d = down_key(code);
    gboolean told = d && d->told;
    if (d) g_array_remove_index(down_keys, (guint)(d - (Down *)(void *)down_keys->data));
    if (types_with(k) && !told) return;
    /* The space bar may hold down a view, of which nobody was told. */
    if (name && (told || (space_on && !strcmp(name, " ")))) send_key(k, code, name, mods_after(name, state, FALSE), FALSE, FALSE);
    if (name && !is_modifier(name)) tell_ring();
}

/* The window went to the back: the keys that are held are let go elsewhere. */
static void on_active(GObject *o, GParamSpec *p, gpointer data) {
    (void)p, (void)data;
    if (gtk_window_is_active(GTK_WINDOW(o))) return;
    for (guint i = 0; down_keys && i < down_keys->len; i++) {
        Down *d = &g_array_index(down_keys, Down, i);
        if (d->told) bn_push((BnEvent){.kind = BN_EV_KEY, .id = d->id, .c = 2, .mods = d->mods, .text = d->text});
    }
    if (down_keys) g_array_set_size(down_keys, 0);
    BnView *v = space_on ? bn_find(space_on) : NULL;
    if (v) bn_set_active(v, FALSE);
    space_on = 0;
}

/* On X11 GTK makes up a motion after every redraw, with the buttons as they are at that time. After a
 * quick click they are up by then, though the release is still to be handled, and every gesture would
 * drop the press as one that came to nothing. Such a motion is held back while the release may still
 * be on its way. */
static guint button_down;
static double up_early;

static gboolean on_pointer(GtkEventController *c, GdkEvent *e, gpointer data) {
    (void)data;
    GdkEventType type = gdk_event_get_event_type(e);
    double x, y;
    if ((type == GDK_BUTTON_PRESS || type == GDK_TOUCH_BEGIN) && gdk_event_get_position(e, &x, &y)) {
        double left, top;
        gtk_native_get_surface_transform(GTK_NATIVE(bn_window), &left, &top);
        if (!pressed_on || !button_down) set_pressed(gtk_widget_pick(gtk_event_controller_get_widget(c), x - left, y - top, GTK_PICK_DEFAULT));
    }
    if (pressed_on) keep_events(pressed_on, gdk_event_get_event_sequence(e));
    switch ((int)type) {
    case GDK_BUTTON_PRESS:
        button_down = gdk_button_event_get_button(e);
        up_early = 0;
        break;
    case GDK_BUTTON_RELEASE:
    case GDK_GRAB_BROKEN:
        button_down = 0;
        break;
    case GDK_MOTION_NOTIFY:
        if (!button_down || button_down > 5) break;
        if (gdk_event_get_modifier_state(e) & (GdkModifierType)(GDK_BUTTON1_MASK << (button_down - 1))) { up_early = 0; break; }
        if (up_early <= 0) up_early = bn_now();
        if (bn_now() - up_early < 500) return GDK_EVENT_STOP;
        button_down = 0;
        break;
    default: break;
    }
    return bn_pointer_event(e);
}

void bn_pointer_taken(void) {
    button_down = 0;
    bn_pointers_lost();
}

void bn_input_open(void) {
    button_down = 0;
    focused = focused_born = space_on = 0;
    told_ring = FALSE;
    by_key = by_tab = FALSE;
    g_signal_connect(bn_window, "notify::focus-widget", G_CALLBACK(on_focus_widget), NULL);
    g_signal_connect(bn_window, "notify::is-active", G_CALLBACK(on_active), NULL);
    GtkEventController *k = gtk_event_controller_key_new();
    gtk_event_controller_set_propagation_phase(k, GTK_PHASE_CAPTURE);
    g_signal_connect(k, "key-pressed", G_CALLBACK(on_key_first), NULL);
    g_signal_connect(k, "key-released", G_CALLBACK(on_key_up), NULL);
    gtk_widget_add_controller(bn_window, k);
    k = gtk_event_controller_key_new();
    g_signal_connect(k, "key-pressed", G_CALLBACK(on_key_last), NULL);
    gtk_widget_add_controller(bn_window, k);
    GtkEventController *p = gtk_event_controller_legacy_new();
    gtk_event_controller_set_propagation_phase(p, GTK_PHASE_CAPTURE);
    g_signal_connect(p, "event", G_CALLBACK(on_pointer), NULL);
    gtk_widget_add_controller(bn_window, p);
}

void bn_input_close(void) {
    drop_events();
    set_pressed(NULL);
    bn_touch_close();
    if (lifting) g_source_remove(lifting);
    lifting = 0;
    fills.id = 0;
    forget_waiting();
    typing_goal = 0;
    leave_nowhere();
    if (down_keys) g_array_set_size(down_keys, 0);
    if (taken) g_array_set_size(taken, 0);
    type_into(NULL);
    g_clear_object(&typing);
    g_signal_handlers_disconnect_by_func(bn_window, on_focus_widget, NULL);
    g_signal_handlers_disconnect_by_func(bn_window, on_active, NULL);
}
