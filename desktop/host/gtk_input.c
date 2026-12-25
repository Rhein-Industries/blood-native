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

static void set_active(BnView *v, gboolean on);

/* The next view outwards, also from an overlay to nothing. */
static BnView *around(BnView *v) { return v->parent_id ? bn_find(v->parent_id) : NULL; }

/* GTK's own widgets get keys first: they edit, select and slide. */
static gboolean is_native(BnView *v) { return v && v->inner && v->kind != BN_KIND_SCROLL; }

/* ---- typed text ---- */

/* The input method of the node that has the focus, when text is typed into it (BN_WANTS_TEXT). */
static GtkIMContext *typing;
static BnView *typed_into;

static void on_typed(GtkIMContext *im, const char *text, gpointer data) {
    (void)im, (void)data;
    if (typed_into) bn_push((BnEvent){.kind = BN_EV_KEY_TEXT, .id = typed_into->id, .text = text});
}

static void on_composing(GtkIMContext *im, gpointer data) {
    (void)data;
    if (!typed_into) return;
    char *text;
    int caret;
    PangoAttrList *attrs;
    gtk_im_context_get_preedit_string(im, &text, &attrs, &caret);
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

static void type_into(BnView *v) {
    if (v == typed_into) return;
    if (typed_into) {
        gtk_im_context_focus_out(typing);
        gtk_im_context_reset(typing);
        gtk_im_context_set_client_widget(typing, NULL);
    }
    typed_into = v;
    if (!v) return;
    if (!typing) {
        typing = gtk_im_multicontext_new();
        g_signal_connect(typing, "commit", G_CALLBACK(on_typed), NULL);
        g_signal_connect(typing, "preedit-changed", G_CALLBACK(on_composing), NULL);
    }
    gtk_im_context_set_client_widget(typing, GTK_WIDGET(v));
    gtk_im_context_focus_in(typing);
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

void bn_focus_moved(void) {
    if (bn_applying || !bn_window) return;
    BnView *v = focus_view(), *old = focused ? bn_find(focused) : NULL;
    if (old && old->born != focused_born) old = NULL;
    type_into(v && v->wants & BN_WANTS_TEXT ? v : NULL);
    if (v == old) return;
    bn_reader_leaves();
    focused = v ? v->id : 0;
    focused_born = v ? v->born : 0;
    if (space_on && old && old->id == space_on) set_active(old, FALSE);
    space_on = 0;
    if (old && old->wants & BN_WANTS_FOCUS) bn_push((BnEvent){.kind = BN_EV_FOCUS, .id = old->id});
    /* A field always shows where one types. */
    told_ring = by_key || (v && v->edit);
    if (v && v->wants & BN_WANTS_FOCUS) bn_push((BnEvent){.kind = BN_EV_FOCUS, .id = v->id, .a = 1, .b = told_ring});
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
    return gtk_widget_grab_focus(GTK_WIDGET(v));
}

void bn_command_focus(BnView *v) {
    gtk_window_set_focus_visible(GTK_WINDOW(bn_window), by_key);
    /* Tab into a field selects what is in it, as on every desktop. */
    if (gtk_widget_get_visible(GTK_WIDGET(v))) bn_grab(v, by_tab);
}

/* ---- the pointer ---- */

static uint32_t mods_from(GdkModifierType s) {
    return (s & GDK_SHIFT_MASK ? BN_SHIFT : 0) | (s & GDK_CONTROL_MASK ? BN_CTRL : 0) | (s & GDK_ALT_MASK ? BN_ALT : 0) | (s & (GDK_SUPER_MASK | GDK_META_MASK) ? BN_SUPER : 0);
}
static uint32_t mods_of(GtkEventController *c) { return mods_from(gtk_event_controller_get_current_event_state(c)); }

static void set_active(BnView *v, gboolean on) {
    if (v->active == on) return;
    v->active = on;
    if (v->wants & BN_WANTS_ACTIVE) bn_push((BnEvent){.kind = BN_EV_ACTIVE, .id = v->id, .a = on});
}

void bn_set_hovered(BnView *v, gboolean on) {
    if (v->hovered == on || !(v->wants & BN_WANTS_HOVER)) return;
    v->hovered = on;
    bn_push((BnEvent){.kind = BN_EV_HOVER, .id = v->id, .a = on});
}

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
    keep_events(gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(g)), gtk_gesture_single_get_current_sequence(GTK_GESTURE_SINGLE(g)));
    gtk_gesture_set_state(g, GTK_EVENT_SEQUENCE_CLAIMED);
}

/* GTK looks past widgets that are disabled, but a press on one is not meant for what is around it. */
static gboolean hits_disabled(BnView *v, double x, double y) {
    GtkWidget *hit = gtk_widget_pick(GTK_WIDGET(v), x, y, GTK_PICK_INSENSITIVE);
    return hit && !gtk_widget_is_sensitive(hit);
}

static void on_pressed(GtkGestureClick *g, int n, double x, double y, gpointer data) {
    (void)n;
    BnView *v = data;
    guint button = gtk_gesture_single_get_current_button(GTK_GESTURE_SINGLE(g));
    if (hits_disabled(v, x, y)) { bn_claim(GTK_GESTURE(g)); return; }
    if (button == GDK_BUTTON_SECONDARY) {
        if (!(v->wants & BN_WANTS_CONTEXT)) return;
        bn_claim(GTK_GESTURE(g));
        bn_push((BnEvent){.kind = BN_EV_CONTEXT, .id = v->id, .a = x, .b = y});
        return;
    }
    if (button != GDK_BUTTON_PRIMARY || v->kind == BN_KIND_CONTROL) return;
    /* A press between a field and its border is meant for the field. */
    if (v->edit) { if (focus_view() != v) bn_grab(v, FALSE); return; }
    if (v->wants & BN_FOCUSABLE) bn_grab(v, FALSE);
    if (!(v->wants & BN_WANTS_PRESS)) return;
    set_active(v, TRUE);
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

static void on_released(GtkGestureClick *g, int n, double x, double y, gpointer data) {
    BnView *v = data;
    if (!v->active) return;
    set_active(v, FALSE);
    if (!gtk_widget_contains(GTK_WIDGET(v), x, y)) return;
    char at[PLACE_LEN];
    bn_push((BnEvent){.kind = BN_EV_PRESS, .id = v->id, .a = n, .b = x, .c = y, .mods = mods_of(GTK_EVENT_CONTROLLER(g)), .text = window_place(v, x, y, at)});
}

static void on_click_cancel(GtkGesture *g, GdkEventSequence *s, gpointer data) {
    (void)g, (void)s;
    set_active(data, FALSE);
}

/* A link opens where the pointer is let go, if that is still on it. */
/* code: the phase in the low byte (0 down, 1 move, 2 up, 3 cancel, 4 hover), then the button. */
static void push_pointer(BnView *v, uint32_t phase, uint32_t button, double x, double y, uint32_t mods, int clicks) {
    char at[PLACE_LEN];
    bn_push((BnEvent){.kind = BN_EV_POINTER, .id = v->id, .a = x, .b = y, .c = clicks, .mods = mods, .code = phase | button << 8, .text = window_place(v, x, y, at)});
}

/* The press is the link's own, so the gesture that tells of the pointer elsewhere does not get it. A link may look
 * different while it is held: that is why the pointer is told here. */
static void on_link_pressed(GtkGestureClick *g, int n, double x, double y, gpointer data) {
    BnView *v = data;
    const char *url = bn_link_at(v, x, y);
    g_object_set_data_full(G_OBJECT(g), "bn-link", g_strdup(url), g_free);
    if (!url) return;
    if (v->wants & BN_WANTS_POINTER) push_pointer(v, 0, 0, x, y, mods_of(GTK_EVENT_CONTROLLER(g)), n);
    bn_claim(GTK_GESTURE(g));
}

static void on_link_released(GtkGestureClick *g, int n, double x, double y, gpointer data) {
    BnView *v = data;
    char *was = g_object_steal_data(G_OBJECT(g), "bn-link");
    if (!was) return;
    const char *url = bn_link_at(v, x, y);
    if (v->wants & BN_WANTS_POINTER) push_pointer(v, 2, 0, x, y, mods_of(GTK_EVENT_CONTROLLER(g)), n);
    if (url && strcmp(url, was) == 0) bn_push((BnEvent){.kind = BN_EV_LINK, .id = v->id, .text = url});
    g_free(was);
}

static void on_link_cancel(GtkGesture *g, GdkEventSequence *s, gpointer data) {
    (void)s;
    BnView *v = data;
    char *was = g_object_steal_data(G_OBJECT(g), "bn-link");
    if (was && v->wants & BN_WANTS_POINTER) push_pointer(v, 3, 0, 0, 0, 0, 1);
    g_free(was);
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

static uint32_t button_of(GtkGestureDrag *g) {
    guint b = gtk_gesture_single_get_current_button(GTK_GESTURE_SINGLE(g));
    return b ? b - 1 : 0;
}

/* Whether a widget of GTK's between the pointer and `v` has its own use for a press: a field, a control, a text
 * that can be selected, the bar of a view that scrolls. Most take the press before `v` hears of it, but a field
 * of several lines or a switch does so only once the pointer moves. */
static gboolean is_for_native(BnView *v, double x, double y) {
    GtkWidget *hit = gtk_widget_pick(GTK_WIDGET(v), x, y, GTK_PICK_DEFAULT);
    if (hit && (GTK_IS_SCROLLBAR(hit) || gtk_widget_get_ancestor(hit, GTK_TYPE_SCROLLBAR))) return TRUE;
    for (BnView *on = bn_owner(hit); on && on != v; on = around(on)) if (is_native(on)) return TRUE;
    return FALSE;
}

static gboolean on_bar; /* the drag under way began on a title bar */

static void on_drag_begin(GtkGestureDrag *g, double x, double y, gpointer data) {
    BnView *v = data;
    uint32_t button = button_of(g);
    v->dragging = on_bar = FALSE;
    gboolean bar = (v->wants & (BN_WINDOW_DRAG | BN_RESIZE_ANY)) != 0;
    /* The secondary button asks for a menu, and what lies beyond has no meaning here. */
    if (button > (bar ? 2 : 1)) return;
    if (hits_disabled(v, x, y)) { bn_claim(GTK_GESTURE(g)); return; }
    if (is_for_native(v, x, y)) return;
    if (!(v->wants & BN_WANTS_POINTER)) {
        /* What can be pressed is a button in the title bar. */
        on_bar = !(v->wants & BN_WANTS_PRESS) && bn_bar_pressed(v, GTK_GESTURE(g), button + 1, x, y);
        return;
    }
    if (button > 1) return;
    v->dragging = TRUE;
    push_pointer(v, 0, button, x, y, mods_of(GTK_EVENT_CONTROLLER(g)), bn_count_clicks(v, button, x, y));
    /* Last, as this may already end it again. */
    bn_claim(GTK_GESTURE(g));
}

static void on_drag_move(GtkGestureDrag *g, double dx, double dy, gpointer data) {
    double x, y;
    if (!((BnView *)data)->dragging && on_bar && !(((BnView *)data)->wants & (BN_WANTS_POINTER | BN_WANTS_PRESS))) bn_bar_dragged(data, g, dx, dy);
    if (!((BnView *)data)->dragging || !gtk_gesture_drag_get_start_point(g, &x, &y)) return;
    push_pointer(data, 1, button_of(g), x + dx, y + dy, mods_of(GTK_EVENT_CONTROLLER(g)), 1);
}

static void end_drag(BnView *v, GtkGestureDrag *g, uint32_t phase, double dx, double dy) {
    double x = 0, y = 0;
    if (!v->dragging) return;
    v->dragging = FALSE;
    gtk_gesture_drag_get_start_point(g, &x, &y);
    push_pointer(v, phase, button_of(g), x + dx, y + dy, mods_of(GTK_EVENT_CONTROLLER(g)), 1);
}

static void on_drag_end(GtkGestureDrag *g, double dx, double dy, gpointer data) { end_drag(data, g, 2, dx, dy); }

/* GTK reports the end as well after this. */
static void on_drag_cancel(GtkGesture *g, GdkEventSequence *s, gpointer data) {
    (void)s;
    double dx = 0, dy = 0;
    gtk_gesture_drag_get_offset(GTK_GESTURE_DRAG(g), &dx, &dy);
    end_drag(data, GTK_GESTURE_DRAG(g), 3, dx, dy);
}

static void on_enter(GtkEventControllerMotion *m, double x, double y, gpointer data) { (void)m, (void)x, (void)y; bn_set_hovered(data, TRUE); }
static void on_leave(GtkEventControllerMotion *m, gpointer data) { (void)m; bn_set_hovered(data, FALSE); }
static void on_motion(GtkEventControllerMotion *m, double x, double y, gpointer data) {
    BnView *v = data;
    /* If the view came to want this under the pointer, nothing entered it. */
    bn_set_hovered(v, TRUE);
    if (v->links) bn_view_cursor(v, bn_link_at(v, x, y) ? "pointer" : v->inner ? "text" : NULL);
    if (!(v->wants & BN_WANTS_POINTER)) return;
    if (v->dragging) return;
    push_pointer(v, 4, 0, x, y, mods_of(GTK_EVENT_CONTROLLER(m)), 1);
}

/* ---- the wheel ---- */

static gboolean on_wheel(GtkEventControllerScroll *s, double dx, double dy, gpointer data) {
    gboolean precise = gtk_event_controller_scroll_get_unit(s) == GDK_SCROLL_UNIT_SURFACE;
    bn_push((BnEvent){.kind = BN_EV_WHEEL, .id = ((BnView *)data)->id, .a = dx, .b = dy, .c = precise, .mods = mods_of(GTK_EVENT_CONTROLLER(s))});
    return TRUE;
}

static GtkAdjustment *bar_of(BnView *v, gboolean down) {
    GtkScrolledWindow *s = GTK_SCROLLED_WINDOW(v->inner);
    return down ? gtk_scrolled_window_get_vadjustment(s) : gtk_scrolled_window_get_hadjustment(s);
}

static gboolean has_way(GtkAdjustment *a, double d) {
    double at = gtk_adjustment_get_value(a);
    return (d < 0 && at > gtk_adjustment_get_lower(a) + 0.5) || (d > 0 && at + gtk_adjustment_get_page_size(a) < gtk_adjustment_get_upper(a) - 0.5);
}

/* As far as GtkScrolledWindow goes for a step of the wheel or a move on the touchpad. */
static double way_of(GtkAdjustment *a, double d, gboolean precise) { return d * (precise ? 2.5 : pow(gtk_adjustment_get_page_size(a), 2.0 / 3)); }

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
    for (BnView *o = v; o && !to && now - last_at < 300; o = around(o)) if (o->born == last) to = o;
    for (BnView *o = v; o && !to; o = around(o)) {
        if (o->wants & BN_WANTS_WHEEL) return on_wheel(s, dx, dy, o);
        if (o == v || o->kind == BN_KIND_SCROLL) if (has_way(bar_of(o, FALSE), sx) || has_way(bar_of(o, TRUE), sy)) to = o;
    }
    if (!to) return TRUE;
    last = to->born;
    last_at = now;
    if (to == v) return FALSE;
    GtkAdjustment *x = bar_of(to, FALSE), *y = bar_of(to, TRUE);
    bn_scroll_to(to, gtk_adjustment_get_value(x) + way_of(x, sx, precise), gtk_adjustment_get_value(y) + way_of(y, sy, precise), FALSE);
    return TRUE;
}

/* ---- what is dropped ---- */

/* A link as browsers built on Firefox's code or Chromium pass it on: UTF-16, the address and then a line
 * with its title. Chromium offers a link as nothing else. */
#define LINK_MIME "text/x-moz-url"
enum { LONGEST_LINK = 2 * 16384 + 64 }; /* bytes: an address as long as one may be, and the end of its line */

static GType link_type(void) {
    static GType t;
    if (!t) t = g_boxed_type_register_static("BnDroppedLink", (GBoxedCopyFunc)(void (*)(void))g_strdup, g_free);
    return t;
}

/* The address, or NULL if this is not text or ends before the address does. */
static char *read_link(const guint8 *p, gsize n, gboolean whole) {
    gboolean big = n > 1 && p[0] == 0xfe && p[1] == 0xff, ends = whole;
    if (big || (n > 1 && p[0] == 0xff && p[1] == 0xfe)) { p += 2; n -= 2; }
    gunichar2 *line = g_new(gunichar2, n / 2 + 1);
    glong len = 0;
    for (gsize i = 0; i + 1 < n; i += 2) {
        gunichar2 c = big ? (gunichar2)(p[i] << 8 | p[i + 1]) : (gunichar2)(p[i + 1] << 8 | p[i]);
        if (!c || c == '\n' || c == '\r') { ends = TRUE; break; }
        line[len++] = c;
    }
    char *url = ends && len ? g_utf16_to_utf8(line, len, NULL, NULL, NULL) : NULL;
    g_free(line);
    return url;
}

static void on_link_bytes(GObject *stream, GAsyncResult *r, gpointer data) {
    GdkContentDeserializer *d = data;
    GError *e = NULL;
    gsize n = 0;
    g_input_stream_read_all_finish(G_INPUT_STREAM(stream), r, &n, &e);
    if (e) { gdk_content_deserializer_return_error(d, e); return; }
    char *url = read_link(gdk_content_deserializer_get_task_data(d), n, n < LONGEST_LINK);
    if (!url) { gdk_content_deserializer_return_error(d, g_error_new_literal(G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "not an address")); return; }
    g_value_take_boxed(gdk_content_deserializer_get_value(d), url);
    gdk_content_deserializer_return_success(d);
}

static void load_link(GdkContentDeserializer *d) {
    guint8 *bytes = g_malloc(LONGEST_LINK);
    gdk_content_deserializer_set_task_data(d, bytes, g_free);
    g_input_stream_read_all_async(gdk_content_deserializer_get_input_stream(d), bytes, LONGEST_LINK, gdk_content_deserializer_get_priority(d), gdk_content_deserializer_get_cancellable(d), on_link_bytes, d);
}

/* A desktop may have chosen to move what is dragged before anybody could answer. Nothing is taken away
 * from where it was if there is a choice. */
static GdkDragAction on_drop_enter(GtkDropTarget *t, double x, double y, gpointer data) {
    (void)x, (void)y;
    BnView *v = data;
    v->over = TRUE;
    bn_push((BnEvent){.kind = BN_EV_DRAG_OVER, .id = v->id, .a = 1});
    GdkDrop *d = gtk_drop_target_get_current_drop(t);
    return !d || gdk_drop_get_actions(d) & GDK_ACTION_COPY ? GDK_ACTION_COPY : GDK_ACTION_MOVE;
}
static GdkDragAction on_drop_motion(GtkDropTarget *t, double x, double y, gpointer data) {
    (void)x, (void)y, (void)data;
    GdkDrop *d = gtk_drop_target_get_current_drop(t);
    return !d || gdk_drop_get_actions(d) & GDK_ACTION_COPY ? GDK_ACTION_COPY : GDK_ACTION_MOVE;
}
static void on_drop_leave(GtkDropTarget *t, gpointer data) {
    (void)t;
    BnView *v = data;
    if (v->over) bn_push((BnEvent){.kind = BN_EV_DRAG_OVER, .id = v->id, .a = 0});
    v->over = FALSE;
}

/* What was over the view came to nothing: it was let go but could not be read, or held nothing. */
static void on_drop_over(GObject *t, GParamSpec *p, gpointer data) {
    (void)p;
    if (!gtk_drop_target_get_current_drop(GTK_DROP_TARGET(t))) on_drop_leave(GTK_DROP_TARGET(t), data);
}

/* Files of this computer come as their paths, and every other address as text. A file manager says it like
 * this for both, and so does a browser for a link. A file whose name is no text keeps its address too, as
 * a path that was put into letters would lead nowhere. */
static void add_dropped(GFile *f, GString *paths, GString *links) {
    gboolean web = g_file_has_uri_scheme(f, "http") || g_file_has_uri_scheme(f, "https");
    char *path = web ? NULL : g_file_get_path(f), *uri = NULL;
    if (path && g_utf8_validate(path, -1, NULL) && !strchr(path, 0x1f)) g_string_append_printf(paths, "%s%s", paths->len ? "\x1f" : "", path);
    else if ((uri = g_file_get_uri(f))) g_string_append_printf(links, "%s%s", links->len ? "\n" : "", uri);
    g_free(path);
    g_free(uri);
}

static gboolean on_drop(GtkDropTarget *t, const GValue *value, double x, double y, gpointer data) {
    (void)t;
    GString *paths = g_string_new(NULL), *links = g_string_new(G_VALUE_HOLDS_STRING(value) ? g_value_get_string(value) : "");
    if (G_VALUE_HOLDS(value, GDK_TYPE_FILE_LIST)) {
        GSList *files = gdk_file_list_get_files(g_value_get_boxed(value));
        for (GSList *f = files; f; f = f->next) add_dropped(f->data, paths, links);
        g_slist_free(files);
    } else if (G_VALUE_HOLDS(value, link_type())) {
        const char *url = g_value_get_boxed(value);
        GFile *f = g_ascii_strncasecmp(url, "file:", 5) ? NULL : g_file_new_for_uri(url);
        if (f) add_dropped(f, paths, links); else g_string_append(links, url);
        g_clear_object(&f);
    }
    BnEvent ev = {.id = ((BnView *)data)->id, .a = x, .b = y};
    gboolean any = paths->len || links->len;
    /* A drop says itself that nothing is over it any more. GTK does so only when the next drag begins. */
    if (any) ((BnView *)data)->over = FALSE;
    if (paths->len) { ev.kind = BN_EV_DROP_FILES; ev.text = paths->str; bn_push(ev); }
    if (links->len) { ev.kind = BN_EV_DROP_TEXT; ev.text = links->str; bn_push(ev); }
    g_string_free(paths, TRUE);
    g_string_free(links, TRUE);
    return any;
}

/* ---- what a view listens to ---- */

/* GTK keeps a controller for as long as it waits for something, such as another program that still has to say
 * what was dropped. Nothing of that reaches `v` any more, not even the end of what is under way. */
static void let_go(BnView *v, GtkEventController *c) {
    g_signal_handlers_disconnect_by_data(c, v);
    if (GTK_IS_DROP_TARGET(c)) gtk_drop_target_reject(GTK_DROP_TARGET(c));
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
    g_signal_connect(g, "cancel", G_CALLBACK(on_link_cancel), v);
    return GTK_EVENT_CONTROLLER(g);
}
static GtkEventController *make_drag(BnView *v) {
    GtkGesture *g = gtk_gesture_drag_new();
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(g), 0);
    g_signal_connect(g, "drag-begin", G_CALLBACK(on_drag_begin), v);
    g_signal_connect(g, "drag-update", G_CALLBACK(on_drag_move), v);
    g_signal_connect(g, "drag-end", G_CALLBACK(on_drag_end), v);
    g_signal_connect(g, "cancel", G_CALLBACK(on_drag_cancel), v);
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
static GtkEventController *make_drop(BnView *v) {
    static gboolean known;
    if (!known) gdk_content_register_deserializer(LINK_MIME, link_type(), load_link, NULL, NULL);
    known = TRUE;
    GtkDropTarget *t = gtk_drop_target_new(G_TYPE_INVALID, GDK_ACTION_COPY | GDK_ACTION_MOVE);
    /* The first one that is offered counts. */
    gtk_drop_target_set_gtypes(t, (GType[]){GDK_TYPE_FILE_LIST, link_type(), G_TYPE_STRING}, 3);
    g_signal_connect(t, "enter", G_CALLBACK(on_drop_enter), v);
    g_signal_connect(t, "motion", G_CALLBACK(on_drop_motion), v);
    g_signal_connect(t, "leave", G_CALLBACK(on_drop_leave), v);
    g_signal_connect(t, "drop", G_CALLBACK(on_drop), v);
    g_signal_connect(t, "notify::current-drop", G_CALLBACK(on_drop_over), v);
    return GTK_EVENT_CONTROLLER(t);
}

/* ---- a view that is dragged out ---- */

static GdkContentProvider *on_carry(GtkDragSource *s, double x, double y, gpointer data) {
    BnView *v = data;
    if (!v->carried || v->wants & BN_DISABLED) return NULL;
    /* Its picture as it looks now, held where the pointer took it. */
    GdkPaintable *live = gtk_widget_paintable_new(GTK_WIDGET(v)), *still = gdk_paintable_get_current_image(live);
    gtk_drag_source_set_icon(s, still, (int)x, (int)y);
    g_object_unref(still);
    g_object_unref(live);
    return g_object_ref(v->carried);
}
/* Also when nothing took it, after on_carry_failed. */
static void on_carried(GtkDragSource *s, GdkDrag *d, gboolean gone, gpointer data) {
    (void)d, (void)gone;
    gboolean failed = g_object_steal_data(G_OBJECT(s), "bn-failed") != NULL;
    bn_push((BnEvent){.kind = BN_EV_CARRIED, .id = ((BnView *)data)->id, .a = !failed});
}
static gboolean on_carry_failed(GtkDragSource *s, GdkDrag *d, GdkDragCancelReason why, gpointer data) {
    (void)d, (void)why, (void)data;
    g_object_set_data(G_OBJECT(s), "bn-failed", s);
    return FALSE;
}

static GtkEventController *make_carrier(BnView *v) {
    GtkDragSource *s = gtk_drag_source_new();
    gtk_drag_source_set_actions(s, GDK_ACTION_COPY);
    g_signal_connect(s, "prepare", G_CALLBACK(on_carry), v);
    g_signal_connect(s, "drag-end", G_CALLBACK(on_carried), v);
    g_signal_connect(s, "drag-cancel", G_CALLBACK(on_carry_failed), v);
    return GTK_EVENT_CONTROLLER(s);
}

/* A press that turns into a drag is no press. The gesture that came last hears of the pointer first, so this one is
 * made anew when the other was. */
static void attach_carrier(BnView *v) {
    if (v->carried && v->carrier && v->click && gtk_gesture_is_grouped_with(GTK_GESTURE(v->click), GTK_GESTURE(v->carrier))) return;
    if (v->click) attach(v, &v->carrier, FALSE, NULL);
    attach(v, &v->carrier, v->carried != NULL, make_carrier);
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
    gboolean on = !(v->wants & BN_DISABLED) && (box || (v->kind != BN_KIND_CONTROL && v->wants & BN_WANTS_PRESS && !v->links));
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
    GtkEventController **all[] = {&v->click, &v->drag, &v->motion, &v->wheel, &v->drop, &v->carrier};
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
    if (!(told & BN_WANTS_DROP)) v->over = FALSE;
    /* GTK would pass the focus on by itself. What is inside loses it only when all of this is off. */
    if (off || (gtk_widget_is_focus(GTK_WIDGET(v)) && !(wants & BN_FOCUSABLE))) bn_drop_focus(GTK_WIDGET(v));
    gtk_widget_set_focusable(GTK_WIDGET(v), (told & BN_FOCUSABLE) && !v->edit && !own);
    gtk_widget_set_sensitive(GTK_WIDGET(v), !off);
    if (v->click && linked != GPOINTER_TO_INT(g_object_get_data(G_OBJECT(v->click), "bn-links"))) attach(v, &v->click, FALSE, NULL);
    gboolean clicks = linked || wants & BN_WANTS_CONTEXT || (!own && !v->element && (v->edit || wants & (BN_WANTS_PRESS | BN_FOCUSABLE)));
    attach(v, &v->click, clicks, linked ? make_link_click : make_click);
    if (linked) g_object_set_data(G_OBJECT(v->click), "bn-links", GINT_TO_POINTER(TRUE));
    if (!(told & BN_WANTS_POINTER)) v->dragging = FALSE;
    gboolean drags = (wants & (BN_WANTS_POINTER | BN_WINDOW_DRAG | BN_RESIZE_ANY)) != 0;
    /* The one that came last hears of the pointer first. */
    if (v->click && v->drag && !linked && !v->dragging && !gtk_gesture_is_grouped_with(GTK_GESTURE(v->click), GTK_GESTURE(v->drag))) attach(v, &v->drag, FALSE, NULL);
    attach(v, &v->drag, drags, make_drag);
    /* Otherwise each would take the pointer from the other. */
    if (v->click && v->drag && !linked) gtk_gesture_group(GTK_GESTURE(v->click), GTK_GESTURE(v->drag));
    attach(v, &v->motion, linked || (wants & (BN_WANTS_HOVER | BN_WANTS_POINTER)) != 0, make_motion);
    attach(v, &v->wheel, (wants & BN_WANTS_WHEEL) != 0 && v->kind != BN_KIND_SCROLL, make_wheel);
    attach(v, &v->drop, (wants & BN_WANTS_DROP) != 0, make_drop);
    attach_carrier(v);
    bn_offer_press(v);
    bn_view_aim(v);
}

gboolean bn_press(BnView *v) {
    if (!(v->wants & BN_WANTS_PRESS) || v->links || !gtk_widget_is_sensitive(GTK_WIDGET(v)) || !bn_is_reached(v)) return FALSE;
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
static void leave_field(GtkWidget *hit, BnView *on, BnView *in) {
    BnView *f = focus_view(), *own = f && f->edit ? root_of(f) : NULL;
    if (!own || (in ? in != own : own->layer > 0)) return;
    if (hit && (!gtk_widget_is_sensitive(hit) || GTK_IS_SCROLLBAR(hit) || gtk_widget_get_ancestor(hit, GTK_TYPE_SCROLLBAR))) return;
    const uint32_t uses = BN_WANTS_PRESS | BN_WANTS_POINTER | BN_FOCUSABLE | BN_WINDOW_DRAG | BN_RESIZE_ANY;
    for (BnView *v = on; v; v = around(v)) if (v->wants & uses || is_native(v)) return;
    gtk_window_set_focus(GTK_WINDOW(bn_window), NULL);
}

/* A press closes the overlays in front of what it lands on, and does nothing else then. Those are
 * told what was pressed: the core knows which overlays belong together. */
static void on_stage_pressed(GtkGestureClick *g, int n, double x, double y, gpointer data) {
    (void)n, (void)data;
    by_key = by_tab = FALSE;
    gtk_window_set_focus_visible(GTK_WINDOW(bn_window), FALSE);
    tell_ring();
    GtkWidget *hit = gtk_widget_pick(GTK_WIDGET(bn_stage), x, y, GTK_PICK_INSENSITIVE);
    BnView *on = bn_owner(hit), *in = on ? root_of(on) : NULL;
    /* A press on a notice is not one beside what is open. */
    if (in && in->layer > 0 && in->wants & BN_PASSIVE) return;
    gboolean any = FALSE;
    char id[24];
    g_snprintf(id, sizeof id, "%" G_GUINT64_FORMAT, on ? on->id : (guint64)0);
    for (BnView *v = last_child(); v && v != in && v->layer > 0; v = before(v)) {
        if (v->wants & BN_PASSIVE) continue;
        bn_push((BnEvent){.kind = BN_EV_DISMISS, .id = v->id, .a = 1, .text = id});
        if (!(v->wants & BN_PRESS_THROUGH)) any = TRUE;
    }
    if (any) bn_claim(GTK_GESTURE(g));
    else if (gtk_gesture_single_get_current_button(GTK_GESTURE_SINGLE(g)) == GDK_BUTTON_PRIMARY) leave_field(hit, on, in);
}

/* A finger that rests on a view asks for its menu. Fields and texts have GTK's own there. */
static void on_stage_held(GtkGestureLongPress *g, double x, double y, gpointer data) {
    (void)data;
    GtkWidget *hit = gtk_widget_pick(GTK_WIDGET(bn_stage), x, y, GTK_PICK_INSENSITIVE);
    BnView *v = hit ? bn_owner(hit) : NULL;
    if (!v || !gtk_widget_is_sensitive(hit) || v->edit || (v->inner && v->kind == BN_KIND_TEXT)) return;
    while (v && !(v->wants & BN_WANTS_CONTEXT)) v = around(v);
    graphene_point_t p = GRAPHENE_POINT_INIT((float)x, (float)y), at;
    if (!v || !gtk_widget_compute_point(GTK_WIDGET(bn_stage), GTK_WIDGET(v), &p, &at)) return;
    /* Whatever was pressed or dragged under it comes to nothing. */
    bn_claim(GTK_GESTURE(g));
    bn_push((BnEvent){.kind = BN_EV_CONTEXT, .id = v->id, .a = at.x, .b = at.y});
}

/* ---- keys ---- */

static const char *key_name(guint key, char buf[8]) {
    static const struct { guint key; const char *name; } names[] = {
        {GDK_KEY_Return, "Enter"}, {GDK_KEY_KP_Enter, "Enter"}, {GDK_KEY_ISO_Enter, "Enter"}, {GDK_KEY_Tab, "Tab"}, {GDK_KEY_KP_Tab, "Tab"}, {GDK_KEY_ISO_Left_Tab, "Tab"},
        {GDK_KEY_Escape, "Escape"}, {GDK_KEY_BackSpace, "Backspace"}, {GDK_KEY_Delete, "Delete"}, {GDK_KEY_KP_Delete, "Delete"}, {GDK_KEY_Insert, "Insert"}, {GDK_KEY_KP_Insert, "Insert"},
        {GDK_KEY_Up, "ArrowUp"}, {GDK_KEY_Down, "ArrowDown"}, {GDK_KEY_Left, "ArrowLeft"}, {GDK_KEY_Right, "ArrowRight"},
        {GDK_KEY_KP_Up, "ArrowUp"}, {GDK_KEY_KP_Down, "ArrowDown"}, {GDK_KEY_KP_Left, "ArrowLeft"}, {GDK_KEY_KP_Right, "ArrowRight"},
        {GDK_KEY_Home, "Home"}, {GDK_KEY_End, "End"}, {GDK_KEY_Page_Up, "PageUp"}, {GDK_KEY_Page_Down, "PageDown"},
        {GDK_KEY_KP_Home, "Home"}, {GDK_KEY_KP_End, "End"}, {GDK_KEY_KP_Page_Up, "PageUp"}, {GDK_KEY_KP_Page_Down, "PageDown"},
        {GDK_KEY_Shift_L, "Shift"}, {GDK_KEY_Shift_R, "Shift"}, {GDK_KEY_Control_L, "Control"}, {GDK_KEY_Control_R, "Control"},
        {GDK_KEY_Alt_L, "Alt"}, {GDK_KEY_Alt_R, "Alt"}, {GDK_KEY_Super_L, "Meta"}, {GDK_KEY_Super_R, "Meta"}, {GDK_KEY_Menu, "ContextMenu"},
        {GDK_KEY_Back, "GoBack"}, {GDK_KEY_Caps_Lock, "CapsLock"}, {GDK_KEY_Print, "PrintScreen"}, {GDK_KEY_Pause, "Pause"}};
    for (size_t i = 0; i < G_N_ELEMENTS(names); i++) if (names[i].key == key) return names[i].name;
    if (key >= GDK_KEY_F1 && key <= GDK_KEY_F24) { g_snprintf(buf, 8, "F%u", key - GDK_KEY_F1 + 1); return buf; }
    gunichar c = gdk_keyval_to_unicode(key);
    if (!c || g_unichar_iscntrl(c)) return NULL;
    buf[g_unichar_to_utf8(c, buf)] = 0;
    return buf;
}

/* The key's place, as the web names it. X11 and Wayland number keys as the kernel does, from 8. */
static const char *place_name(guint code) {
    static const char *const names[] = {
        [1] = "Escape", "Digit1", "Digit2", "Digit3", "Digit4", "Digit5", "Digit6", "Digit7", "Digit8", "Digit9", "Digit0", "Minus", "Equal", "Backspace",
        "Tab", "KeyQ", "KeyW", "KeyE", "KeyR", "KeyT", "KeyY", "KeyU", "KeyI", "KeyO", "KeyP", "BracketLeft", "BracketRight", "Enter",
        "ControlLeft", "KeyA", "KeyS", "KeyD", "KeyF", "KeyG", "KeyH", "KeyJ", "KeyK", "KeyL", "Semicolon", "Quote", "Backquote",
        "ShiftLeft", "Backslash", "KeyZ", "KeyX", "KeyC", "KeyV", "KeyB", "KeyN", "KeyM", "Comma", "Period", "Slash", "ShiftRight",
        "NumpadMultiply", "AltLeft", "Space", "CapsLock", "F1", "F2", "F3", "F4", "F5", "F6", "F7", "F8", "F9", "F10", "NumLock", "ScrollLock",
        "Numpad7", "Numpad8", "Numpad9", "NumpadSubtract", "Numpad4", "Numpad5", "Numpad6", "NumpadAdd", "Numpad1", "Numpad2", "Numpad3", "Numpad0", "NumpadDecimal",
        [86] = "IntlBackslash", "F11", "F12", [96] = "NumpadEnter", "ControlRight", "NumpadDivide", "PrintScreen", "AltRight",
        [102] = "Home", "ArrowUp", "PageUp", "ArrowLeft", "ArrowRight", "End", "ArrowDown", "PageDown", "Insert", "Delete",
        [119] = "Pause", [125] = "MetaLeft", "MetaRight", "ContextMenu"};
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
    return !strcmp(name, "Shift") || !strcmp(name, "Control") || !strcmp(name, "Alt") || !strcmp(name, "Meta") || !strcmp(name, "CapsLock");
}

/* What is held once a key went down or up. GTK tells what was held before. */
static uint32_t mods_after(const char *name, GdkModifierType state, gboolean down) {
    uint32_t own = !strcmp(name, "Shift") ? BN_SHIFT : !strcmp(name, "Control") ? BN_CTRL : !strcmp(name, "Alt") ? BN_ALT : !strcmp(name, "Meta") ? BN_SUPER : 0;
    return down ? mods_from(state) | own : mods_from(state) & ~own;
}

static gboolean is_plain_tab(const char *name, uint32_t mods) { return !strcmp(name, "Tab") && !(mods & ~(uint32_t)BN_SHIFT); }

/* Enter with Ctrl, Alt or Super in a field of several lines, which sends a comment: the app's, as in a
 * browser. GTK would break the line and say nothing. */
static gboolean sends_field(BnView *v, const char *name, uint32_t mods) {
    return GTK_IS_TEXT_VIEW(v->edit) && !strcmp(name, "Enter") && mods & (BN_CTRL | BN_ALT | BN_SUPER);
}

/* The menu key opens the menu of the nearest view that has one, at its lower corner. */
static gboolean open_context(BnView *v) {
    while (v && !(v->wants & BN_WANTS_CONTEXT)) v = around(v);
    if (!v) return FALSE;
    gboolean rtl = gtk_widget_get_default_direction() == GTK_TEXT_DIR_RTL;
    bn_push((BnEvent){.kind = BN_EV_CONTEXT, .id = v->id, .a = rtl ? v->frame.w : 0, .b = v->frame.h});
    return TRUE;
}

/* Sends a key to the app, or what it stands for. `k` and `code` are of the event it came with, if there
 * is one. */
static void send_key(GtkEventControllerKey *k, guint code, const char *name, uint32_t mods, gboolean down, gboolean repeat) {
    BnView *v = focus_view();
    gboolean enter = strcmp(name, "Enter") == 0, space = strcmp(name, " ") == 0;
    if (!down && space && space_on) {
        BnView *held = bn_find(space_on);
        space_on = 0;
        if (held && held->active) { set_active(held, FALSE); bn_press(held); }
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
        set_active(v, TRUE);
        return;
    }
    if (down && (strcmp(name, "ContextMenu") == 0 || (strcmp(name, "F10") == 0 && mods == BN_SHIFT)) && open_context(v)) return;
    gboolean types = !(mods & ~(uint32_t)BN_SHIFT) && g_utf8_strlen(name, -1) == 1;
    char base[8];
    base_text(k, code, base);
    char *text = g_strdup_printf("%s\x1f%s\x1f%s\x1f%s", name, types ? name : "", place_name(code), base);
    bn_push((BnEvent){.kind = BN_EV_KEY, .id = v ? v->id : 1, .a = down, .b = repeat, .mods = mods, .text = text});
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

static guint held_key;
static gboolean repeats;

/* Whether the cursor of a field stands before all of its text. */
static gboolean is_at_start(BnView *v) {
    if (GTK_IS_EDITABLE(v->edit)) return gtk_editable_get_position(GTK_EDITABLE(v->edit)) == 0 && !gtk_editable_get_selection_bounds(GTK_EDITABLE(v->edit), NULL, NULL);
    if (!v->edit) return FALSE;
    GtkTextBuffer *b = gtk_text_view_get_buffer(GTK_TEXT_VIEW(v->edit));
    GtkTextIter at;
    gtk_text_buffer_get_iter_at_mark(b, &at, gtk_text_buffer_get_insert(b));
    return gtk_text_iter_is_start(&at) && !gtk_text_buffer_get_has_selection(b);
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
    BnView *v = focus_view();
    repeats = held_key == key;
    held_key = key;
    const char *name = key_name(latin(key, code, state), buf);
    if (types_with(k)) { by_key = TRUE; by_tab = FALSE; tell_ring(); return TRUE; }
    if (!name || (v && v->composing)) return FALSE;
    uint32_t mods = mods_after(name, state, TRUE);
    note_key(name, mods);
    /* GTK would put the menu of a field where nobody sees it. */
    if (is_native(v) && (!strcmp(name, "ContextMenu") || (!strcmp(name, "F10") && mods == BN_SHIFT)) && !is_in_window(v)) return TRUE;
    if (is_native(v) && !is_plain_tab(name, mods) && !(strcmp(name, "Backspace") == 0 && !mods && is_at_start(v)) && !sends_field(v, name, mods)) return FALSE;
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
    send_key(k, code, name, mods_after(name, state, TRUE), TRUE, repeats);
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
    gtk_widget_add_controller(scroller, c);
    if (v->kind != BN_KIND_SCROLL) return;
    c = gtk_event_controller_key_new();
    g_signal_connect(c, "key-pressed", G_CALLBACK(on_scroller_key), NULL);
    gtk_widget_add_controller(scroller, c);
}

static void on_key_up(GtkEventControllerKey *k, guint key, guint code, GdkModifierType state, gpointer data) {
    (void)data;
    char buf[8];
    const char *name = key_name(latin(key, code, state), buf);
    BnView *v = focus_view();
    held_key = 0;
    if (types_with(k)) return;
    if (name && !(v && v->composing)) send_key(k, code, name, mods_after(name, state, FALSE), FALSE, FALSE);
    if (name && !is_modifier(name)) tell_ring();
}

/* The window went to the back: the keys that are held are let go elsewhere. */
static void on_active(GObject *o, GParamSpec *p, gpointer data) {
    (void)o, (void)p, (void)data;
    held_key = 0;
    BnView *v = space_on ? bn_find(space_on) : NULL;
    if (v) set_active(v, FALSE);
    space_on = 0;
}

/* On X11 GTK makes up a motion after every redraw, with the buttons as they are at that time. After a
 * quick click they are up by then, though the release is still to be handled, and every gesture would
 * drop the press as one that came to nothing. Such a motion is held back while the release may still
 * be on its way. */
static guint button_down;
static double up_early;

/* The view that the pointer went down on, NULL if it is up. */
static GtkWidget *pressed_on;

static void set_pressed(GtkWidget *w) { g_set_weak_pointer(&pressed_on, w); }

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
    return GDK_EVENT_PROPAGATE;
}

void bn_pointer_taken(void) { button_down = 0; }

void bn_input_open(void) {
    button_down = 0;
    focused = focused_born = space_on = 0;
    told_ring = FALSE;
    held_key = 0;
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
    GtkGesture *g = gtk_gesture_click_new();
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(g), 0);
    gtk_event_controller_set_propagation_phase(GTK_EVENT_CONTROLLER(g), GTK_PHASE_CAPTURE);
    g_signal_connect(g, "pressed", G_CALLBACK(on_stage_pressed), NULL);
    gtk_widget_add_controller(GTK_WIDGET(bn_stage), GTK_EVENT_CONTROLLER(g));
    g = gtk_gesture_long_press_new();
    gtk_gesture_single_set_touch_only(GTK_GESTURE_SINGLE(g), TRUE);
    gtk_event_controller_set_propagation_phase(GTK_EVENT_CONTROLLER(g), GTK_PHASE_CAPTURE);
    g_signal_connect(g, "pressed", G_CALLBACK(on_stage_held), NULL);
    gtk_widget_add_controller(GTK_WIDGET(bn_stage), GTK_EVENT_CONTROLLER(g));
}

void bn_input_close(void) {
    drop_events();
    set_pressed(NULL);
    type_into(NULL);
    g_clear_object(&typing);
    g_signal_handlers_disconnect_by_func(bn_window, on_focus_widget, NULL);
    g_signal_handlers_disconnect_by_func(bn_window, on_active, NULL);
}
