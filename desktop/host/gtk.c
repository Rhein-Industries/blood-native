/* GTK 4 host: the window, the event queue and the tree of views. See native_host.h for the
 * interface, gtk_view.c for what a view is. */
#include "gtk_host.h"
#include <gdk/gdkkeysyms.h>
#include <math.h>

static GtkWidget *window;
static BnView *stage;       /* holds the page and the overlays */
static GHashTable *views;   /* id -> BnView */
static GQueue events = G_QUEUE_INIT;
static GByteArray *current; /* the event bn_next returned */
static gint woken;
static gint64 started;

gboolean bn_is_stage(BnView *v) { return v == stage; }
BnView *bn_find(uint64_t id) { return views ? g_hash_table_lookup(views, &id) : NULL; }

BnView *bn_owner(GtkWidget *w) {
    for (; w; w = gtk_widget_get_parent(w)) {
        if (BN_IS_VIEW(w) && !BN_VIEW(w)->is_holder && BN_VIEW(w) != stage) return BN_VIEW(w);
    }
    return NULL;
}

double bn_now(void) {
    if (!started) started = g_get_monotonic_time();
    return (double)(g_get_monotonic_time() - started) / 1000;
}

/* ---- the queue ---- */

typedef struct { BnEvent ev; char *text; double time; } Queued;

/* Only the last of these matters while the app has not looked yet. */
static gboolean replaces(const BnEvent *a, const BnEvent *b) {
    if (a->kind != b->kind || a->id != b->id) return FALSE;
    if (a->kind == BN_EV_POINTER) return a->code == b->code && (a->code & 0xff) != 0 && (a->code & 0xff) != 2 && (a->code & 0xff) != 3;
    return a->kind == BN_EV_SCROLL || a->kind == BN_EV_ENV || a->kind == BN_EV_FRAME || a->kind == BN_EV_TEXT || a->kind == BN_EV_NUMBER;
}

void bn_push(BnEvent ev) {
    Queued *last = g_queue_peek_tail(&events), *q;
    if (last && replaces(&last->ev, &ev)) {
        q = last;
        g_free(q->text);
    } else {
        q = g_new0(Queued, 1);
        g_queue_push_tail(&events, q);
    }
    q->ev = ev;
    q->text = g_strdup(ev.text);
    q->time = bn_now();
}

static void put(const void *p, guint n) { g_byte_array_append(current, p, n); }

static gboolean take(void) {
    Queued *q = g_queue_pop_head(&events);
    if (!current) current = g_byte_array_new();
    g_byte_array_set_size(current, 0);
    if (!q) return FALSE;
    uint32_t len = q->text ? (uint32_t)strlen(q->text) : 0;
    put(&q->ev.kind, 1); put(&q->ev.id, 8); put(&q->time, 8);
    put(&q->ev.a, 8); put(&q->ev.b, 8); put(&q->ev.c, 8); put(&q->ev.d, 8);
    put(&q->ev.mods, 4); put(&q->ev.code, 4); put(&len, 4);
    if (len) put(q->text, len);
    g_free(q->text);
    g_free(q);
    return TRUE;
}

static void set_flag(gpointer flag) { *(gboolean *)flag = TRUE; }

size_t bn_next(double ms) {
    gboolean late = FALSE;
    guint timer = ms > 0 ? g_timeout_add_once((guint)ceil(ms), set_flag, &late) : 0;
    while (g_queue_is_empty(&events) && !late && !g_atomic_int_compare_and_exchange(&woken, 1, 0)) {
        if (!g_main_context_iteration(NULL, ms != 0) && ms == 0) break;
    }
    if (timer && !late) g_source_remove(timer);
    return take() ? current->len : 0;
}

void bn_read(uint8_t *out, size_t cap) {
    if (current) memcpy(out, current->data, MIN(cap, current->len));
}

void bn_wake(void) {
    g_atomic_int_set(&woken, 1);
    g_main_context_wakeup(NULL);
}

static gboolean on_frame(GtkWidget *w, GdkFrameClock *clock, gpointer data) {
    (void)w, (void)clock, (void)data;
    bn_push((BnEvent){.kind = BN_EV_FRAME});
    return G_SOURCE_REMOVE;
}

void bn_want_frame(void) {
    if (stage) gtk_widget_add_tick_callback(GTK_WIDGET(stage), on_frame, NULL, NULL);
}

/* ---- surroundings ---- */

/* "de_AT.UTF-8" is written "de-AT". */
static void push_locale(void) {
    const char *name = g_get_language_names()[0];
    char *tag = g_strdup(strcmp(name, "C") == 0 || strcmp(name, "POSIX") == 0 ? "en" : name);
    tag[strcspn(tag, ".@")] = 0;
    g_strdelimit(tag, "_", '-');
    bn_push((BnEvent){.kind = BN_EV_LOCALE, .text = tag});
    g_free(tag);
}

static void push_env(void) {
    if (!stage) return;
    GtkSettings *s = gtk_widget_get_settings(GTK_WIDGET(stage));
    gboolean dark = FALSE, moves = TRUE;
    char *theme = NULL;
    g_object_get(s, "gtk-application-prefer-dark-theme", &dark, "gtk-enable-animations", &moves, "gtk-theme-name", &theme, NULL);
    char *lower = theme ? g_ascii_strdown(theme, -1) : NULL;
    uint32_t flags = 0;
    if (dark || (lower && strstr(lower, "dark"))) flags |= BN_ENV_DARK;
    if (!moves) flags |= BN_ENV_LESS_MOTION;
    if (lower && strstr(lower, "contrast")) flags |= BN_ENV_CONTRAST;
    if (gtk_widget_get_default_direction() == GTK_TEXT_DIR_RTL) flags |= BN_ENV_RTL;
    if (gtk_window_is_active(GTK_WINDOW(window))) flags |= BN_ENV_ACTIVE;
    g_free(theme);
    g_free(lower);
    GdkSurface *surface = gtk_native_get_surface(GTK_NATIVE(window));
    bn_push((BnEvent){.kind = BN_EV_ENV, .a = gtk_widget_get_width(GTK_WIDGET(stage)), .b = gtk_widget_get_height(GTK_WIDGET(stage)), .c = surface ? gdk_surface_get_scale(surface) : 1, .mods = flags});
}

void bn_root_resized(int w, int h) {
    static int was_w, was_h;
    if (w == was_w && h == was_h) return;
    was_w = w;
    was_h = h;
    push_env();
}

/* ---- pointer ---- */

static uint32_t mods_of(GtkEventController *c) {
    GdkModifierType s = gtk_event_controller_get_current_event_state(c);
    return (s & GDK_SHIFT_MASK ? BN_SHIFT : 0) | (s & GDK_CONTROL_MASK ? BN_CTRL : 0) | (s & GDK_ALT_MASK ? BN_ALT : 0) | (s & GDK_SUPER_MASK ? BN_SUPER : 0);
}

static void set_active(BnView *v, gboolean on) {
    if (v->active == on) return;
    v->active = on;
    if (v->wants & BN_WANTS_ACTIVE) bn_push((BnEvent){.kind = BN_EV_ACTIVE, .id = v->id, .a = on});
}

static void on_pressed(GtkGestureClick *g, int n, double x, double y, gpointer data) {
    (void)n;
    BnView *v = data;
    guint button = gtk_gesture_single_get_current_button(GTK_GESTURE_SINGLE(g));
    if (button == GDK_BUTTON_SECONDARY) {
        if (!(v->wants & BN_WANTS_CONTEXT)) return;
        gtk_gesture_set_state(GTK_GESTURE(g), GTK_EVENT_SEQUENCE_CLAIMED);
        bn_push((BnEvent){.kind = BN_EV_CONTEXT, .id = v->id, .a = x, .b = y});
        return;
    }
    if (button != GDK_BUTTON_PRIMARY) return;
    if (v->wants & BN_FOCUSABLE && !v->edit) gtk_widget_grab_focus(GTK_WIDGET(v));
    if (!(v->wants & BN_WANTS_PRESS)) return;
    gtk_gesture_set_state(GTK_GESTURE(g), GTK_EVENT_SEQUENCE_CLAIMED);
    set_active(v, TRUE);
}

static void on_released(GtkGestureClick *g, int n, double x, double y, gpointer data) {
    BnView *v = data;
    if (!v->active) return;
    set_active(v, FALSE);
    if (gtk_widget_contains(GTK_WIDGET(v), x, y)) bn_push((BnEvent){.kind = BN_EV_PRESS, .id = v->id, .a = n, .mods = mods_of(GTK_EVENT_CONTROLLER(g))});
}

static void on_click_cancel(GtkGesture *g, GdkEventSequence *s, gpointer data) {
    (void)g, (void)s;
    set_active(data, FALSE);
}

/* code: the phase in the low byte (0 down, 1 move, 2 up, 3 cancel, 4 hover), then the button. */
static void push_pointer(BnView *v, uint32_t phase, uint32_t button, double x, double y, uint32_t mods, int clicks) {
    bn_push((BnEvent){.kind = BN_EV_POINTER, .id = v->id, .a = x, .b = y, .c = clicks, .mods = mods, .code = phase | button << 8});
}

/* GTK's drag gesture does not count clicks. */
static int count_clicks(double x, double y) {
    static double last_x, last_y, last;
    static int n;
    double now = bn_now();
    n = now - last < 400 && fabs(x - last_x) < 5 && fabs(y - last_y) < 5 ? n + 1 : 1;
    last = now;
    last_x = x;
    last_y = y;
    return n;
}

static uint32_t button_of(GtkGestureDrag *g) {
    guint b = gtk_gesture_single_get_current_button(GTK_GESTURE_SINGLE(g));
    return b ? b - 1 : 0;
}

static void on_drag_begin(GtkGestureDrag *g, double x, double y, gpointer data) {
    BnView *v = data;
    if (v->wants & BN_WINDOW_DRAG) {
        GdkSurface *s = gtk_native_get_surface(gtk_widget_get_native(GTK_WIDGET(v)));
        double wx = x, wy = y;
        graphene_point_t p = GRAPHENE_POINT_INIT((float)x, (float)y), q;
        if (gtk_widget_compute_point(GTK_WIDGET(v), window, &p, &q)) { wx = q.x; wy = q.y; }
        if (GDK_IS_TOPLEVEL(s)) gdk_toplevel_begin_move(GDK_TOPLEVEL(s), gtk_gesture_get_device(GTK_GESTURE(g)), 1, wx, wy, gtk_event_controller_get_current_event_time(GTK_EVENT_CONTROLLER(g)));
        return;
    }
    gtk_gesture_set_state(GTK_GESTURE(g), GTK_EVENT_SEQUENCE_CLAIMED);
    push_pointer(v, 0, button_of(g), x, y, mods_of(GTK_EVENT_CONTROLLER(g)), count_clicks(x, y));
}

static void on_drag_move(GtkGestureDrag *g, double dx, double dy, gpointer data) {
    double x, y;
    if (((BnView *)data)->wants & BN_WINDOW_DRAG || !gtk_gesture_drag_get_start_point(g, &x, &y)) return;
    push_pointer(data, 1, button_of(g), x + dx, y + dy, mods_of(GTK_EVENT_CONTROLLER(g)), 1);
}

static void on_drag_end(GtkGestureDrag *g, double dx, double dy, gpointer data) {
    double x = 0, y = 0;
    if (((BnView *)data)->wants & BN_WINDOW_DRAG) return;
    gtk_gesture_drag_get_start_point(g, &x, &y);
    push_pointer(data, 2, button_of(g), x + dx, y + dy, mods_of(GTK_EVENT_CONTROLLER(g)), 1);
}

static void set_hovered(BnView *v, gboolean on) {
    if (v->hovered == on) return;
    v->hovered = on;
    if (v->wants & BN_WANTS_HOVER) bn_push((BnEvent){.kind = BN_EV_HOVER, .id = v->id, .a = on});
}

static void on_enter(GtkEventControllerMotion *m, double x, double y, gpointer data) { (void)m, (void)x, (void)y; set_hovered(data, TRUE); }
static void on_leave(GtkEventControllerMotion *m, gpointer data) { (void)m; set_hovered(data, FALSE); }
static void on_motion(GtkEventControllerMotion *m, double x, double y, gpointer data) {
    BnView *v = data;
    if (!(v->wants & BN_WANTS_POINTER)) return;
    if (v->drag && gtk_gesture_is_active(GTK_GESTURE(v->drag))) return;
    push_pointer(v, 4, 0, x, y, mods_of(GTK_EVENT_CONTROLLER(m)), 1);
}

static gboolean on_wheel(GtkEventControllerScroll *s, double dx, double dy, gpointer data) {
    gboolean precise = gtk_event_controller_scroll_get_unit(s) == GDK_SCROLL_UNIT_SURFACE;
    bn_push((BnEvent){.kind = BN_EV_WHEEL, .id = ((BnView *)data)->id, .a = dx, .b = dy, .c = precise, .mods = mods_of(GTK_EVENT_CONTROLLER(s))});
    return TRUE;
}

static GdkDragAction on_drop_enter(GtkDropTarget *t, double x, double y, gpointer data) {
    (void)t, (void)x, (void)y;
    bn_push((BnEvent){.kind = BN_EV_DRAG_OVER, .id = ((BnView *)data)->id, .a = 1});
    return GDK_ACTION_COPY;
}
static void on_drop_leave(GtkDropTarget *t, gpointer data) {
    (void)t;
    bn_push((BnEvent){.kind = BN_EV_DRAG_OVER, .id = ((BnView *)data)->id, .a = 0});
}
static gboolean on_drop(GtkDropTarget *t, const GValue *value, double x, double y, gpointer data) {
    (void)t, (void)x, (void)y;
    uint64_t id = ((BnView *)data)->id;
    if (G_VALUE_HOLDS(value, GDK_TYPE_FILE_LIST)) {
        GString *paths = g_string_new(NULL);
        GSList *files = gdk_file_list_get_files(g_value_get_boxed(value));
        for (GSList *f = files; f; f = f->next) {
            char *path = g_file_get_path(f->data);
            /* A name may hold a line break but never this. */
            if (path) g_string_append_printf(paths, "%s%s", paths->len ? "\x1f" : "", path);
            g_free(path);
        }
        g_slist_free(files);
        bn_push((BnEvent){.kind = BN_EV_DROP_FILES, .id = id, .text = paths->str});
        g_string_free(paths, TRUE);
        return TRUE;
    }
    if (G_VALUE_HOLDS_STRING(value)) {
        bn_push((BnEvent){.kind = BN_EV_DROP_TEXT, .id = id, .text = g_value_get_string(value)});
        return TRUE;
    }
    return FALSE;
}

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
        if (pango_attr_iterator_get(i, PANGO_ATTR_BACKGROUND) && b > a) { from = a; to = MIN((size_t)b, strlen(text)); }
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

/* Whether the input method took the key. */
static gboolean types(GtkEventControllerKey *k) {
    GdkEvent *e = gtk_event_controller_get_current_event(GTK_EVENT_CONTROLLER(k));
    return typed_into && e && gtk_im_context_filter_keypress(typing, e);
}

static void on_pasted(GObject *clipboard, GAsyncResult *result, gpointer data) {
    char *text = gdk_clipboard_read_text_finish(GDK_CLIPBOARD(clipboard), result, NULL);
    uint64_t id = *(uint64_t *)data;
    g_free(data);
    if (bn_find(id)) bn_push((BnEvent){.kind = BN_EV_PASTE, .id = id, .text = text ? text : ""});
    g_free(text);
}

static void on_focus(GObject *o, GParamSpec *p, gpointer data) {
    (void)p, (void)data;
    BnView *v = BN_VIEW(o);
    gboolean on = gtk_widget_has_focus(GTK_WIDGET(v));
    if (v->edit || v->kind == BN_KIND_CONTROL || on == v->focused) return;
    v->focused = on;
    if (on && v->wants & BN_WANTS_TEXT) type_into(v); else if (v == typed_into) type_into(NULL);
    if (v->wants & BN_WANTS_FOCUS) bn_push((BnEvent){.kind = BN_EV_FOCUS, .id = v->id, .a = on, .b = gtk_window_get_focus_visible(GTK_WINDOW(window))});
}

static void attach(BnView *v, GtkEventController **slot, gboolean want, GtkEventController *(*make)(BnView *)) {
    if (want == (*slot != NULL)) return;
    if (want) {
        *slot = make(v);
        gtk_widget_add_controller(GTK_WIDGET(v), *slot);
    } else {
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
static GtkEventController *make_drag(BnView *v) {
    GtkGesture *g = gtk_gesture_drag_new();
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(g), GDK_BUTTON_PRIMARY);
    g_signal_connect(g, "drag-begin", G_CALLBACK(on_drag_begin), v);
    g_signal_connect(g, "drag-update", G_CALLBACK(on_drag_move), v);
    g_signal_connect(g, "drag-end", G_CALLBACK(on_drag_end), v);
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
    GtkDropTarget *t = gtk_drop_target_new(G_TYPE_INVALID, GDK_ACTION_COPY);
    gtk_drop_target_set_gtypes(t, (GType[]){GDK_TYPE_FILE_LIST, G_TYPE_STRING}, 2);
    g_signal_connect(t, "enter", G_CALLBACK(on_drop_enter), v);
    g_signal_connect(t, "leave", G_CALLBACK(on_drop_leave), v);
    g_signal_connect(t, "drop", G_CALLBACK(on_drop), v);
    return GTK_EVENT_CONTROLLER(t);
}

void bn_view_wants(BnView *v, uint32_t wants) {
    gboolean own = v->kind == BN_KIND_CONTROL;
    v->wants = wants;
    gtk_widget_set_focusable(GTK_WIDGET(v), (wants & BN_FOCUSABLE) && !v->edit && !own);
    gtk_widget_set_sensitive(GTK_WIDGET(v), !(wants & BN_DISABLED));
    attach(v, &v->click, !own && wants & (BN_WANTS_PRESS | BN_WANTS_CONTEXT | BN_FOCUSABLE) && !v->edit ? TRUE : (wants & BN_WANTS_CONTEXT) != 0, make_click);
    attach(v, &v->drag, (wants & (BN_WANTS_POINTER | BN_WINDOW_DRAG)) != 0, make_drag);
    attach(v, &v->motion, (wants & (BN_WANTS_HOVER | BN_WANTS_POINTER)) != 0, make_motion);
    attach(v, &v->wheel, (wants & BN_WANTS_WHEEL) != 0, make_wheel);
    attach(v, &v->drop, (wants & BN_WANTS_DROP) != 0, make_drop);
}

/* ---- overlays ---- */

static BnView *overlay_of(BnView *v) {
    for (GtkWidget *w = GTK_WIDGET(v); w; w = gtk_widget_get_parent(w)) {
        if (BN_IS_VIEW(w) && BN_VIEW(w)->layer > 0 && gtk_widget_get_parent(w) == GTK_WIDGET(stage)) return BN_VIEW(w);
    }
    return NULL;
}

static BnView *top_overlay(void) {
    GtkWidget *last = gtk_widget_get_last_child(GTK_WIDGET(stage));
    while (last && BN_VIEW(last)->layer > 0 && BN_VIEW(last)->wants & BN_PASSIVE) last = gtk_widget_get_prev_sibling(last);
    return last && BN_VIEW(last)->layer > 0 ? BN_VIEW(last) : NULL;
}

/* Whether the page is out of reach. Then the app moves the focus on Tab. */
static gboolean modal_open(void) {
    for (GtkWidget *c = gtk_widget_get_last_child(GTK_WIDGET(stage)); c && BN_VIEW(c)->layer > 0; c = gtk_widget_get_prev_sibling(c))
        if (BN_VIEW(c)->wants & BN_MODAL) return TRUE;
    return FALSE;
}

/* A press beside the open overlays closes those above what was pressed and does nothing else. */
static void on_stage_pressed(GtkGestureClick *g, int n, double x, double y, gpointer data) {
    (void)n, (void)data;
    GtkWidget *hit = gtk_widget_pick(GTK_WIDGET(stage), x, y, GTK_PICK_DEFAULT);
    BnView *in = hit ? overlay_of(bn_owner(hit)) : NULL;
    uint32_t layer = in ? in->layer : 0;
    gboolean any = FALSE;
    char on[24];
    g_snprintf(on, sizeof on, "%" G_GUINT64_FORMAT, hit && bn_owner(hit) ? bn_owner(hit)->id : (guint64)0);
    for (GtkWidget *c = gtk_widget_get_last_child(GTK_WIDGET(stage)); c; c = gtk_widget_get_prev_sibling(c)) {
        BnView *v = BN_VIEW(c);
        if (v == in || v->layer <= layer || v->wants & BN_PASSIVE) continue;
        bn_push((BnEvent){.kind = BN_EV_DISMISS, .id = v->id, .a = 1, .text = on});
        if (!(v->wants & BN_PRESS_THROUGH)) any = TRUE;
    }
    if (any) gtk_gesture_set_state(GTK_GESTURE(g), GTK_EVENT_SEQUENCE_CLAIMED);
}

/* ---- keys ---- */

static const char *key_name(guint key, char buf[8]) {
    static const struct { guint key; const char *name; } names[] = {
        {GDK_KEY_Return, "Enter"}, {GDK_KEY_KP_Enter, "Enter"}, {GDK_KEY_ISO_Enter, "Enter"}, {GDK_KEY_Tab, "Tab"}, {GDK_KEY_ISO_Left_Tab, "Tab"},
        {GDK_KEY_Escape, "Escape"}, {GDK_KEY_BackSpace, "Backspace"}, {GDK_KEY_Delete, "Delete"}, {GDK_KEY_KP_Delete, "Delete"}, {GDK_KEY_Insert, "Insert"},
        {GDK_KEY_Up, "ArrowUp"}, {GDK_KEY_Down, "ArrowDown"}, {GDK_KEY_Left, "ArrowLeft"}, {GDK_KEY_Right, "ArrowRight"},
        {GDK_KEY_KP_Up, "ArrowUp"}, {GDK_KEY_KP_Down, "ArrowDown"}, {GDK_KEY_KP_Left, "ArrowLeft"}, {GDK_KEY_KP_Right, "ArrowRight"},
        {GDK_KEY_Home, "Home"}, {GDK_KEY_End, "End"}, {GDK_KEY_Page_Up, "PageUp"}, {GDK_KEY_Page_Down, "PageDown"},
        {GDK_KEY_KP_Home, "Home"}, {GDK_KEY_KP_End, "End"}, {GDK_KEY_KP_Page_Up, "PageUp"}, {GDK_KEY_KP_Page_Down, "PageDown"},
        {GDK_KEY_Shift_L, "Shift"}, {GDK_KEY_Shift_R, "Shift"}, {GDK_KEY_Control_L, "Control"}, {GDK_KEY_Control_R, "Control"},
        {GDK_KEY_Alt_L, "Alt"}, {GDK_KEY_Alt_R, "Alt"}, {GDK_KEY_Super_L, "Meta"}, {GDK_KEY_Super_R, "Meta"}, {GDK_KEY_Menu, "ContextMenu"},
        {GDK_KEY_Caps_Lock, "CapsLock"}, {GDK_KEY_Print, "PrintScreen"}, {GDK_KEY_Pause, "Pause"}};
    for (size_t i = 0; i < G_N_ELEMENTS(names); i++) if (names[i].key == key) return names[i].name;
    if (key >= GDK_KEY_F1 && key <= GDK_KEY_F24) { g_snprintf(buf, 8, "F%u", key - GDK_KEY_F1 + 1); return buf; }
    gunichar c = gdk_keyval_to_unicode(key);
    if (!c || g_unichar_iscntrl(c)) return NULL;
    buf[g_unichar_to_utf8(c, buf)] = 0;
    return buf;
}

/* Where keys go: the focused node, or the window's own when nothing has the focus. */
static BnView *key_target(void) {
    GtkWidget *f = window ? gtk_window_get_focus(GTK_WINDOW(window)) : NULL;
    return f ? bn_owner(f) : NULL;
}

/* Returns whether the key was used here or is the app's to handle. */
static gboolean send_key(const char *name, uint32_t mods, gboolean down, gboolean repeat) {
    BnView *v = key_target();
    if (down && !mods && strcmp(name, "Escape") == 0 && top_overlay()) {
        bn_push((BnEvent){.kind = BN_EV_DISMISS, .id = top_overlay()->id});
        return TRUE;
    }
    if (v && !v->edit && v->wants & BN_WANTS_PRESS && !(v->wants & (BN_DISABLED | BN_WANTS_KEYS)) && !mods && (strcmp(name, "Enter") == 0 || strcmp(name, " ") == 0)) {
        if (down && !repeat) bn_push((BnEvent){.kind = BN_EV_PRESS, .id = v->id, .a = 1});
        return TRUE;
    }
    if (down && v && v->wants & BN_WANTS_CONTEXT && (strcmp(name, "ContextMenu") == 0 || (strcmp(name, "F10") == 0 && mods == BN_SHIFT))) {
        bn_push((BnEvent){.kind = BN_EV_CONTEXT, .id = v->id, .a = v->frame.w / 2, .b = v->frame.h / 2});
        return TRUE;
    }
    gboolean types = !(mods & ~(uint32_t)BN_SHIFT) && g_utf8_strlen(name, -1) == 1;
    char *text = g_strdup_printf("%s\x1f%s", name, types ? name : "");
    bn_push((BnEvent){.kind = BN_EV_KEY, .id = v ? v->id : 1, .a = down, .b = repeat, .mods = mods, .text = text});
    g_free(text);
    return FALSE;
}

static guint held_key;

/* The stage hears the keys of what it holds. The window hears the rest, when nothing has the focus. */
static gboolean not_mine(gpointer data) { return data == window && gtk_window_get_focus(GTK_WINDOW(window)) != NULL; }

/* On the way in, while a node takes typed text: the scrollers around it would take Home, End and the page keys. */
static gboolean on_typed_key(GtkEventControllerKey *k, guint key, guint code, GdkModifierType state, gpointer data) {
    (void)code, (void)state, (void)data;
    char buf[8];
    if (!typed_into) return FALSE;
    if (types(k)) return TRUE;
    const char *name = key_name(key, buf);
    if (!name) return FALSE;
    gboolean repeat = held_key == key;
    held_key = key;
    send_key(name, mods_of(GTK_EVENT_CONTROLLER(k)), TRUE, repeat);
    return TRUE;
}

/* What takes a press here takes its release too, which the input method has to see. */
static void on_typed_key_up(GtkEventControllerKey *k, guint key, guint code, GdkModifierType state, gpointer data) {
    (void)code, (void)state, (void)data;
    char buf[8];
    if (!typed_into) return;
    held_key = 0;
    const char *name = types(k) ? NULL : key_name(key, buf);
    if (name) send_key(name, mods_of(GTK_EVENT_CONTROLLER(k)), FALSE, FALSE);
}

static gboolean on_key(GtkEventControllerKey *k, guint key, guint code, GdkModifierType state, gpointer data) {
    (void)code, (void)state;
    char buf[8];
    const char *name = key_name(key, buf);
    if (not_mine(data) || !name || typed_into) return FALSE;
    gboolean repeat = held_key == key;
    held_key = key;
    if (send_key(name, mods_of(GTK_EVENT_CONTROLLER(k)), TRUE, repeat)) return TRUE;
    /* GTK would move the focus with the arrow keys, which here belong to the app. */
    return strncmp(name, "Arrow", 5) == 0 || (strcmp(name, "Tab") == 0 && modal_open());
}

static void on_key_up(GtkEventControllerKey *k, guint key, guint code, GdkModifierType state, gpointer data) {
    (void)code, (void)state;
    char buf[8];
    const char *name = key_name(key, buf);
    if (not_mine(data) || typed_into) return;
    held_key = 0;
    if (name) send_key(name, mods_of(GTK_EVENT_CONTROLLER(k)), FALSE, FALSE);
}

/* ---- window ---- */

static gboolean on_close(GtkWindow *w, gpointer data) {
    (void)w, (void)data;
    bn_push((BnEvent){.kind = BN_EV_CLOSE});
    return TRUE; /* the app closes the window with bn_close */
}

static void on_surroundings(GObject *o, GParamSpec *p, gpointer data) { (void)o, (void)p, (void)data; push_env(); }

uint32_t bn_open(const uint8_t *title, size_t title_len, double width, double height) {
    if (window || !gtk_init_check()) return 0;
    bn_now();
    views = g_hash_table_new(g_int64_hash, g_int64_equal);
    window = gtk_window_new();
    char *t = g_strndup((const char *)title, title_len);
    gtk_window_set_title(GTK_WINDOW(window), t);
    g_free(t);
    gtk_window_set_default_size(GTK_WINDOW(window), (int)width, (int)height);
    stage = bn_view_make(0, BN_KIND_VIEW, 0);
    gtk_window_set_child(GTK_WINDOW(window), GTK_WIDGET(stage));
    g_signal_connect(window, "close-request", G_CALLBACK(on_close), NULL);
    g_signal_connect(window, "notify::is-active", G_CALLBACK(on_surroundings), NULL);
    GtkSettings *s = gtk_widget_get_settings(window);
    g_signal_connect(s, "notify::gtk-application-prefer-dark-theme", G_CALLBACK(on_surroundings), NULL);
    g_signal_connect(s, "notify::gtk-theme-name", G_CALLBACK(on_surroundings), NULL);
    g_signal_connect(s, "notify::gtk-enable-animations", G_CALLBACK(on_surroundings), NULL);
    GtkEventController *k = gtk_event_controller_key_new();
    g_signal_connect(k, "key-pressed", G_CALLBACK(on_key), NULL);
    g_signal_connect(k, "key-released", G_CALLBACK(on_key_up), NULL);
    gtk_widget_add_controller(GTK_WIDGET(stage), k);
    k = gtk_event_controller_key_new();
    gtk_event_controller_set_propagation_phase(k, GTK_PHASE_CAPTURE);
    g_signal_connect(k, "key-pressed", G_CALLBACK(on_typed_key), NULL);
    g_signal_connect(k, "key-released", G_CALLBACK(on_typed_key_up), NULL);
    gtk_widget_add_controller(GTK_WIDGET(stage), k);
    k = gtk_event_controller_key_new();
    g_signal_connect(k, "key-pressed", G_CALLBACK(on_key), window);
    g_signal_connect(k, "key-released", G_CALLBACK(on_key_up), window);
    GtkGesture *g = gtk_gesture_click_new();
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(g), 0);
    gtk_event_controller_set_propagation_phase(GTK_EVENT_CONTROLLER(g), GTK_PHASE_CAPTURE);
    g_signal_connect(g, "pressed", G_CALLBACK(on_stage_pressed), NULL);
    gtk_widget_add_controller(GTK_WIDGET(stage), GTK_EVENT_CONTROLLER(g));
    gtk_widget_add_controller(window, k);
    gtk_window_present(GTK_WINDOW(window));
    push_locale();
    push_env();
    return 1;
}

void bn_close(void) {
    if (!window) return;
    GtkSettings *s = gtk_widget_get_settings(window);
    g_signal_handlers_disconnect_by_func(s, on_surroundings, NULL);
    g_signal_handlers_disconnect_by_func(window, on_surroundings, NULL);
    GtkWidget *w = window;
    window = NULL;
    stage = NULL;
    gtk_window_destroy(GTK_WINDOW(w));
    g_clear_pointer(&views, g_hash_table_destroy);
    while (take()) {}
    while (g_main_context_iteration(NULL, FALSE)) {}
    while (take()) {}
}

/* ---- changes ---- */

static void create(BnIn *in) {
    uint64_t id = bn_u64(in), parent = bn_u64(in), after = bn_u64(in);
    uint8_t kind = bn_u8(in);
    uint32_t layer = bn_u32(in);
    uint8_t role = bn_u8(in);
    BnView *p = parent ? bn_find(parent) : stage, *s = after ? bn_find(after) : NULL;
    if (in->bad || !p || bn_find(id)) return;
    BnView *v = bn_view_make(id, kind, role);
    v->parent_id = parent;
    v->layer = layer;
    g_hash_table_insert(views, &v->id, v);
    gtk_widget_insert_after(GTK_WIDGET(v), GTK_WIDGET(bn_holder(p)), s ? GTK_WIDGET(s) : NULL);
    g_signal_connect(v, "notify::has-focus", G_CALLBACK(on_focus), NULL);
}

static void forget(GtkWidget *w) {
    if (typed_into && GTK_WIDGET(typed_into) == w) type_into(NULL);
    for (GtkWidget *c = gtk_widget_get_first_child(w); c; c = gtk_widget_get_next_sibling(c)) forget(c);
    if (BN_IS_VIEW(w)) {
        g_signal_handlers_disconnect_by_func(w, on_focus, NULL);
        if (BN_VIEW(w)->id) g_hash_table_remove(views, &BN_VIEW(w)->id);
    }
}

static void remove_view(BnView *v) {
    if (!v) return;
    forget(GTK_WIDGET(v));
    gtk_widget_unparent(GTK_WIDGET(v));
}

static void move_view(BnView *v, uint64_t after) {
    if (!v) return;
    BnView *s = after ? bn_find(after) : NULL;
    gtk_widget_insert_after(GTK_WIDGET(v), gtk_widget_get_parent(GTK_WIDGET(v)), s ? GTK_WIDGET(s) : NULL);
}

static void set_extent(BnView *v, float w, float h) {
    if (!v || !v->holder) return;
    v->holder->extent_w = w - v->look.border.left;
    v->holder->extent_h = h - v->look.border.top;
    gtk_widget_queue_resize(GTK_WIDGET(v->holder));
}

typedef struct { double from_x, from_y, x, y; gint64 since; } Glide;

/* The adjustments learn sizes only at the next layout, so they are given here. */
static void place_scroll(BnView *v, double x, double y) {
    GtkScrolledWindow *s = GTK_SCROLLED_WINDOW(v->inner);
    GtkAdjustment *h = gtk_scrolled_window_get_hadjustment(s), *w = gtk_scrolled_window_get_vadjustment(s);
    double page_w = v->frame.w - v->look.border.left - v->look.border.right, page_h = v->frame.h - v->look.border.top - v->look.border.bottom;
    x = CLAMP(x, 0, MAX(v->holder->extent_w - page_w, 0));
    y = CLAMP(y, 0, MAX(v->holder->extent_h - page_h, 0));
    gtk_adjustment_configure(h, x, 0, MAX(v->holder->extent_w, page_w), page_w * 0.1, page_w * 0.9, page_w);
    gtk_adjustment_configure(w, y, 0, MAX(v->holder->extent_h, page_h), page_h * 0.1, page_h * 0.9, page_h);
}

static gboolean glide(GtkWidget *w, GdkFrameClock *clock, gpointer data) {
    Glide *g = data;
    double t = CLAMP((double)(gdk_frame_clock_get_frame_time(clock) - g->since) / 250000, 0, 1), e = 1 - pow(1 - t, 3);
    place_scroll(BN_VIEW(w), g->from_x + (g->x - g->from_x) * e, g->from_y + (g->y - g->from_y) * e);
    return t < 1;
}

static void scroll_to(BnView *v, double x, double y, gboolean smooth) {
    if (!v || !v->holder) return;
    guint old = GPOINTER_TO_UINT(g_object_get_data(G_OBJECT(v), "bn-glide"));
    if (old) gtk_widget_remove_tick_callback(GTK_WIDGET(v), old);
    g_object_set_data(G_OBJECT(v), "bn-glide", NULL);
    GdkFrameClock *clock = gtk_widget_get_frame_clock(GTK_WIDGET(v));
    if (!smooth || !clock) { place_scroll(v, x, y); return; }
    GtkScrolledWindow *s = GTK_SCROLLED_WINDOW(v->inner);
    Glide *g = g_new0(Glide, 1);
    *g = (Glide){gtk_adjustment_get_value(gtk_scrolled_window_get_hadjustment(s)), gtk_adjustment_get_value(gtk_scrolled_window_get_vadjustment(s)), x, y, gdk_frame_clock_get_frame_time(clock)};
    guint tick = gtk_widget_add_tick_callback(GTK_WIDGET(v), glide, g, g_free);
    g_object_set_data(G_OBJECT(v), "bn-glide", GUINT_TO_POINTER(tick));
}

static void reveal(BnView *v) {
    if (!v) return;
    double x = 0, y = 0;
    float w = v->frame.w, h = v->frame.h;
    for (BnView *at = v; at; at = at->parent_id ? bn_find(at->parent_id) : NULL) {
        if (at->holder && at != v) {
            GtkScrolledWindow *s = GTK_SCROLLED_WINDOW(at->inner);
            double sx = gtk_adjustment_get_value(gtk_scrolled_window_get_hadjustment(s)), sy = gtk_adjustment_get_value(gtk_scrolled_window_get_vadjustment(s));
            double nx = sx, ny = sy;
            if (x < sx) nx = x; else if (x + w > sx + at->frame.w) nx = x + w - at->frame.w;
            if (y < sy) ny = y; else if (y + h > sy + at->frame.h) ny = y + h - at->frame.h;
            scroll_to(at, nx, ny, FALSE);
            x -= nx;
            y -= ny;
        }
        x += at->frame.x;
        y += at->frame.y;
    }
}

static void select_text(BnView *v, uint64_t from, uint64_t to) {
    if (!v || !v->edit) return;
    if (GTK_IS_EDITABLE(v->edit)) {
        const char *t = gtk_editable_get_text(GTK_EDITABLE(v->edit));
        size_t len = strlen(t);
        gtk_editable_select_region(GTK_EDITABLE(v->edit), (int)g_utf8_strlen(t, (gssize)MIN(from, len)), (int)g_utf8_strlen(t, (gssize)MIN(to, len)));
    } else {
        GtkTextBuffer *b = gtk_text_view_get_buffer(GTK_TEXT_VIEW(v->edit));
        GtkTextIter a, z;
        gtk_text_buffer_get_bounds(b, &a, &z);
        char *t = gtk_text_buffer_get_text(b, &a, &z, TRUE);
        size_t len = strlen(t);
        gtk_text_buffer_get_iter_at_offset(b, &a, (int)g_utf8_strlen(t, (gssize)MIN(from, len)));
        gtk_text_buffer_get_iter_at_offset(b, &z, (int)g_utf8_strlen(t, (gssize)MIN(to, len)));
        gtk_text_buffer_select_range(b, &z, &a);
        g_free(t);
    }
}

static void open_url(BnStr url) {
    char *u = bn_dup(url);
    GtkUriLauncher *l = gtk_uri_launcher_new(u);
    gtk_uri_launcher_launch(l, GTK_WINDOW(window), NULL, NULL, NULL);
    g_object_unref(l);
    g_free(u);
}

uint32_t bn_apply(const uint8_t *bytes, size_t len) {
    BnIn in = {bytes, bytes + len, 0};
    if (!window || bn_u32(&in) != BN_WIRE_VERSION) return 0;
    while (!in.bad) {
        uint8_t op = bn_u8(&in);
        if (op == BN_OP_END) return !in.bad;
        switch (op) {
        case BN_OP_CREATE: create(&in); break;
        case BN_OP_REMOVE: remove_view(bn_find(bn_u64(&in))); break;
        case BN_OP_MOVE: { BnView *v = bn_find(bn_u64(&in)); move_view(v, bn_u64(&in)); break; }
        case BN_OP_FRAME: {
            BnView *v = bn_find(bn_u64(&in));
            BnRect r; BnSides s;
            r.x = bn_f32(&in); r.y = bn_f32(&in); r.w = bn_f32(&in); r.h = bn_f32(&in);
            s.top = bn_f32(&in); s.right = bn_f32(&in); s.bottom = bn_f32(&in); s.left = bn_f32(&in);
            if (v) bn_view_set_frame(v, r, s);
            break;
        }
        case BN_OP_LOOK: {
            BnView *v = bn_find(bn_u64(&in));
            BnLook l = bn_look(&in);
            if (v) bn_view_set_look(v, l); else bn_look_free(&l);
            break;
        }
        case BN_OP_CONTENT: {
            BnView *v = bn_find(bn_u64(&in));
            uint32_t n = bn_u32(&in);
            const uint8_t *p = n ? bn_take(&in, n) : bytes;
            if (v && !in.bad) bn_view_set_content(v, p, n);
            break;
        }
        case BN_OP_WANTS: { BnView *v = bn_find(bn_u64(&in)); uint32_t w = bn_u32(&in); if (v) bn_view_wants(v, w); break; }
        case BN_OP_ACCESS: { BnView *v = bn_find(bn_u64(&in)); BnAccess a = bn_access(&in); if (v) bn_view_set_access(v, a); break; }
        case BN_OP_EXTENT: { BnView *v = bn_find(bn_u64(&in)); float w = bn_f32(&in), h = bn_f32(&in); set_extent(v, w, h); break; }
        case BN_OP_FOCUS: { BnView *v = bn_find(bn_u64(&in)); if (v) gtk_widget_grab_focus(GTK_WIDGET(v)); break; }
        case BN_OP_BLUR: gtk_window_set_focus(GTK_WINDOW(window), NULL); break;
        case BN_OP_REVEAL: reveal(bn_find(bn_u64(&in))); break;
        case BN_OP_SCROLL_TO: { BnView *v = bn_find(bn_u64(&in)); float x = bn_f32(&in), y = bn_f32(&in); scroll_to(v, x, y, bn_u8(&in)); break; }
        case BN_OP_SELECT: { BnView *v = bn_find(bn_u64(&in)); uint64_t a = bn_u64(&in), b = bn_u64(&in); select_text(v, a, b); break; }
        case BN_OP_TITLE: { char *t = bn_dup(bn_str(&in)); gtk_window_set_title(GTK_WINDOW(window), t); g_free(t); break; }
        case BN_OP_COPY: { char *t = bn_dup(bn_str(&in)); gdk_clipboard_set_text(gtk_widget_get_clipboard(window), t); g_free(t); break; }
        case BN_OP_OPEN_URL: open_url(bn_str(&in)); break;
        case BN_OP_RESIZE: { float w = bn_f32(&in), h = bn_f32(&in); gtk_window_set_default_size(GTK_WINDOW(window), (int)w, (int)h); break; }
        case BN_OP_MINIMIZE: gtk_window_minimize(GTK_WINDOW(window)); break;
        case BN_OP_MAXIMIZE: gtk_window_maximize(GTK_WINDOW(window)); break;
        case BN_OP_FULLSCREEN: if (bn_u8(&in)) gtk_window_fullscreen(GTK_WINDOW(window)); else gtk_window_unfullscreen(GTK_WINDOW(window)); break;
        case BN_OP_PASTE: {
            BnView *v = bn_find(bn_u64(&in));
            if (v) gdk_clipboard_read_text_async(gtk_widget_get_clipboard(window), NULL, on_pasted, g_memdup2(&v->id, sizeof v->id));
            break;
        }
        case BN_OP_TYPE_AT: {
            BnView *v = bn_find(bn_u64(&in));
            float x = bn_f32(&in), y = bn_f32(&in), w = bn_f32(&in), h = bn_f32(&in);
            if (v && v == typed_into) gtk_im_context_set_cursor_location(typing, &(GdkRectangle){(int)x, (int)y, (int)ceilf(w), (int)ceilf(h)});
            break;
        }
        default: in.bad = 1;
        }
    }
    return 0;
}

/* ---- tests ---- */

uint32_t bn_probe(uint32_t what, uint64_t id, double a, double b, const uint8_t *text, size_t len) {
    BnView *v = bn_find(id);
    char *t = g_strndup((const char *)text, len);
    uint32_t done = 1;
    if (what == BN_EV_KEY) {
        send_key(t, (uint32_t)a, TRUE, FALSE);
    } else if (!v || !gtk_widget_is_sensitive(GTK_WIDGET(v))) {
        done = 0;
    } else if (what == BN_EV_PRESS && v->kind == BN_KIND_CONTROL) {
        if (GTK_IS_BUTTON(v->inner)) g_signal_emit_by_name(v->inner, "clicked"); else gtk_widget_activate(v->inner);
    } else if (what == BN_EV_PRESS) {
        if (v->wants & BN_WANTS_PRESS) bn_push((BnEvent){.kind = BN_EV_PRESS, .id = id, .a = 1}); else done = 0;
    } else if (what == BN_EV_TEXT && v->edit && GTK_IS_EDITABLE(v->edit)) {
        int at = gtk_editable_get_position(GTK_EDITABLE(v->edit));
        gtk_editable_insert_text(GTK_EDITABLE(v->edit), t, (int)len, &at);
        gtk_editable_set_position(GTK_EDITABLE(v->edit), at);
    } else if (what == BN_EV_TEXT && v->edit) {
        gtk_text_buffer_insert_at_cursor(gtk_text_view_get_buffer(GTK_TEXT_VIEW(v->edit)), t, (int)len);
    } else if ((what == BN_EV_KEY_TEXT || what == BN_EV_COMPOSE || what == BN_EV_PASTE) && v->wants & BN_WANTS_TEXT) {
        bn_push((BnEvent){.kind = (uint8_t)what, .id = id, .a = a, .b = b, .text = t});
    } else if (what == BN_EV_NUMBER && v->inner && GTK_IS_RANGE(v->inner)) {
        gtk_range_set_value(GTK_RANGE(v->inner), a);
    } else if (what == BN_EV_FOCUS) {
        done = (uint32_t)gtk_widget_grab_focus(GTK_WIDGET(v));
    } else if (what == BN_EV_SCROLL && v->holder) {
        scroll_to(v, a, b, FALSE);
    } else if (what == BN_EV_HOVER) {
        set_hovered(v, a != 0);
    } else {
        done = 0;
    }
    g_free(t);
    return done;
}

/* One line for each view: depth, id, kind, its place in the window as GTK has it, and its text. */
static void dump(GtkWidget *w, int depth, GString *out) {
    if (BN_IS_VIEW(w) && BN_VIEW(w)->id) {
        BnView *v = BN_VIEW(w);
        graphene_rect_t r = GRAPHENE_RECT_INIT(0, 0, 0, 0);
        if (!gtk_widget_compute_bounds(w, GTK_WIDGET(stage), &r)) r = GRAPHENE_RECT_INIT(0, 0, 0, 0);
        g_string_append_printf(out, "%d %" G_GUINT64_FORMAT " %u %g %g %g %g", depth, v->id, v->kind, r.origin.x, r.origin.y, r.size.width, r.size.height);
        if (v->layout) g_string_append_printf(out, " %s", pango_layout_get_text(v->layout));
        if (v->edit && GTK_IS_EDITABLE(v->edit)) g_string_append_printf(out, " %s|%d", gtk_editable_get_text(GTK_EDITABLE(v->edit)), gtk_editable_get_position(GTK_EDITABLE(v->edit)));
        if (v->inner && GTK_IS_BUTTON(v->inner)) g_string_append_printf(out, " %s", gtk_button_get_label(GTK_BUTTON(v->inner)));
        if (v->inner && GTK_IS_CHECK_BUTTON(v->inner)) g_string_append_printf(out, " %s|%d", gtk_check_button_get_label(GTK_CHECK_BUTTON(v->inner)), gtk_check_button_get_active(GTK_CHECK_BUTTON(v->inner)));
        if (v->inner && GTK_IS_RANGE(v->inner)) g_string_append_printf(out, " %.2f", gtk_range_get_value(GTK_RANGE(v->inner)));
        if (v->holder) {
            GtkAdjustment *a = gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(v->inner));
            g_string_append_printf(out, " scrolled %g of %g, page %g", gtk_adjustment_get_value(a), gtk_adjustment_get_upper(a), gtk_adjustment_get_page_size(a));
        }
        if (v->focused) g_string_append(out, " [focus]");
        g_string_append_c(out, '\n');
        depth++;
    }
    for (GtkWidget *c = gtk_widget_get_first_child(w); c; c = gtk_widget_get_next_sibling(c)) dump(c, depth, out);
}

size_t bn_probe_dump(uint8_t *out, size_t cap) {
    GString *s = g_string_new(NULL);
    if (stage) dump(GTK_WIDGET(stage), 0, s);
    size_t len = s->len;
    if (len) memcpy(out, s->str, MIN(len, cap));
    g_string_free(s, TRUE);
    return len;
}
