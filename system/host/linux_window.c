/* Ported from nsh crates/nsh-platform-linux/src/window.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
 * The app's window and the displays: what they are like, and what the app wants of them.
 *
 * GTK knows no places. X11 has them, and Wayland keeps them from apps. */
#include "linux.h"
#include <math.h>
#ifdef GDK_WINDOWING_X11
#include <X11/Xatom.h>
#include <gdk/x11/gdkx.h>
#endif

enum { NORMAL, MAXIMIZED, FULL_SCREEN };

/* The package `desktop` has this one, in desktop/host/gtk_window.c: the height of the title bar that GTK puts into
 * the window. GTK counts it in the window's size, and an app does not. */
int bn_bar_height(void);

/* What BN_TELL_WINDOW says. */
typedef struct {
    double width, height, x, y; /* in the normal mode; x and y NaN if unknown */
    uint8_t mode;
    gboolean minimized, visible, focused;
    double at_x, at_y, at_width, at_height; /* on the screen now, or NaN */
    const char *display;                    /* interned */
    double scale;
} State;

static GtkWindow *window;
static State told = {.x = NAN, .y = NAN, .display = ""};
static guint resting, telling; /* the timer for a window that moves, and the one for the displays */
/* What the app wants of the window in its normal mode, while it has another one or is on its way out of it. A
 * window manager gives a window its old size and place as it leaves the other mode, and that comes a little
 * later than the mode, so `put` waits for both. */
static State put;
static enum { PUT_DONE, PUT_WAITS, PUT_SETTLES } putting;
static gboolean put_mode; /* `put` has a mode to end in: it is a placement */
static guint put_soon;
static double wanted_x = NAN, wanted_y; /* where it goes as it shows */
static double normal_x = NAN, normal_y = NAN; /* its place in the normal mode, as far as known */
static gint64 covers_from; /* until when a mode that covers the screen is on its way */

GtkWindow *app_window(void) { return window; }

GdkSurface *x11_surface(void) {
#ifdef GDK_WINDOWING_X11
    GdkSurface *surface = window ? gtk_native_get_surface(GTK_NATIVE(window)) : NULL;
    G_GNUC_BEGIN_IGNORE_DEPRECATIONS
    if (surface && GDK_IS_X11_SURFACE(surface)) return surface;
    G_GNUC_END_IGNORE_DEPRECATIONS
#endif
    return NULL;
}

double x11_scale(void) {
    GdkSurface *surface = x11_surface();
    return surface ? gdk_surface_get_scale_factor(surface) : 0;
}

/* --- Displays --- */

/* The same name the next time, while it stays in the same socket. */
static const char *monitor_id(GdkMonitor *m) {
    const char *name = m ? gdk_monitor_get_connector(m) : NULL;
    if (m && !name) name = gdk_monitor_get_model(m);
    return g_intern_string(name ? name : "");
}

static double monitor_scale(GdkMonitor *m) {
#if GTK_CHECK_VERSION(4, 14, 0)
    return gdk_monitor_get_scale(m);
#else
    return gdk_monitor_get_scale_factor(m);
#endif
}

#ifdef GDK_WINDOWING_X11
G_GNUC_BEGIN_IGNORE_DEPRECATIONS
/* A property of an X11 window that is a list of numbers. The caller frees it with XFree. */
static long *numbers_of(GdkDisplay *display, Window of, const char *name, unsigned long *count) {
    Display *x = gdk_x11_display_get_xdisplay(display);
    Atom type;
    int format;
    unsigned long left;
    unsigned char *data = NULL;
    *count = 0;
    gdk_x11_display_error_trap_push(display);
    int got = XGetWindowProperty(x, of, gdk_x11_get_xatom_by_name_for_display(display, name), 0,
                                 4096, False, XA_CARDINAL, &type, &format, count, &left, &data);
    if (gdk_x11_display_error_trap_pop(display) || got != Success || type != XA_CARDINAL || format != 32) *count = 0;
    return (long *)data;
}

/* The part of `at` that the window manager leaves to windows. It knows one box for all monitors together, which
 * says too little where a panel is not at the outer edge. */
static void work_area(GdkDisplay *display, double scale, GdkRectangle *at) {
    unsigned long desktops, areas;
    Window root = gdk_x11_display_get_xrootwindow(display);
    long *current = numbers_of(display, root, "_NET_CURRENT_DESKTOP", &desktops), *area = numbers_of(display, root, "_NET_WORKAREA", &areas);
    unsigned long from = desktops > 0 && current[0] >= 0 ? (unsigned long)current[0] * 4 : 0;
    if (from + 4 > areas) from = 0;
    if (areas >= 4) {
        GdkRectangle all = {(int)ceil(area[from] / scale), (int)ceil(area[from + 1] / scale), (int)(area[from + 2] / scale),
                            (int)(area[from + 3] / scale)},
                     both;
        if (gdk_rectangle_intersect(at, &all, &both)) *at = both;
    }
    if (current) XFree(current);
    if (area) XFree(area);
}
G_GNUC_END_IGNORE_DEPRECATIONS
#endif

/* Where it is and where windows go in it. */
static void monitor_areas(GdkMonitor *m, GdkRectangle *whole, GdkRectangle *work) {
    gdk_monitor_get_geometry(m, whole);
    *work = *whole;
#ifdef GDK_WINDOWING_X11
    G_GNUC_BEGIN_IGNORE_DEPRECATIONS
    GdkDisplay *display = gdk_monitor_get_display(m);
    if (GDK_IS_X11_DISPLAY(display)) work_area(display, gdk_monitor_get_scale_factor(m), work);
    G_GNUC_END_IGNORE_DEPRECATIONS
#endif
}

static void out_area(Out *o, const GdkRectangle *at) {
    out_f64(o, at->x), out_f64(o, at->y), out_f64(o, at->width), out_f64(o, at->height);
}

static void out_displays(Out *o) {
    GdkDisplay *display = gdk_display_get_default();
    GListModel *monitors = display ? gdk_display_get_monitors(display) : NULL;
    guint count = monitors ? g_list_model_get_n_items(monitors) : 0;
    /* GTK knows no main one, so the first is. */
    GdkMonitor *first = NULL;
#ifdef GDK_WINDOWING_X11
    G_GNUC_BEGIN_IGNORE_DEPRECATIONS
    if (count > 0 && GDK_IS_X11_DISPLAY(display)) first = gdk_x11_display_get_primary_monitor(display);
    G_GNUC_END_IGNORE_DEPRECATIONS
#endif
    g_autoptr(GPtrArray) all = g_ptr_array_new_with_free_func(g_object_unref);
    for (guint i = 0; i < count; i++) {
        GdkMonitor *m = g_list_model_get_item(monitors, i);
        g_ptr_array_insert(all, m == first ? 0 : -1, m);
    }
    out_u32(o, all->len);
    for (guint i = 0; i < all->len; i++) {
        GdkMonitor *m = all->pdata[i];
        const char *name = gdk_monitor_get_description(m);
        if (!name) name = gdk_monitor_get_model(m);
        GdkRectangle whole, work;
        monitor_areas(m, &whole, &work);
        out_text(o, monitor_id(m));
        out_text(o, name ? name : monitor_id(m));
        out_area(o, &whole);
        out_area(o, &work);
        out_u8(o, i == 0);
        out_f64(o, monitor_scale(m));
        out_f64(o, gdk_monitor_get_refresh_rate(m) / 1000.0);
        out_u32(o, 0);
    }
}

size_t bn_sys_displays(uint8_t *out, size_t cap) {
    g_autoptr(GByteArray) o = g_byte_array_new();
    out_displays(o);
    if (out && cap) memcpy(out, o->data, MIN(cap, o->len));
    return o->len;
}

static gboolean tell_displays(gpointer data) {
    (void)data;
    telling = 0;
    Out *o = event(BN_TELL_DISPLAYS, "");
    out_displays(o);
    tell(o);
    return G_SOURCE_REMOVE;
}

/* A new arrangement comes as many changes. */
static void displays_changed(void) {
    if (!telling) telling = g_timeout_add(50, tell_displays, NULL);
}

static void on_monitor(GObject *m, GParamSpec *what, gpointer data) {
    (void)m, (void)what, (void)data;
    displays_changed();
}

static void on_monitors(GListModel *monitors, guint at, guint removed, guint added, gpointer data) {
    (void)removed, (void)data;
    for (guint i = at; i < at + added; i++) {
        g_autoptr(GdkMonitor) m = g_list_model_get_item(monitors, i);
        g_signal_connect(m, "notify::geometry", G_CALLBACK(on_monitor), NULL);
        g_signal_connect(m, "notify::scale-factor", G_CALLBACK(on_monitor), NULL);
    }
    if (data) displays_changed();
}

/* --- Where the window is --- */

/* How far the frame that a window manager put around the window goes beyond it: left, right, top, bottom, in
 * points. Nothing where GTK draws the title bar, which is a part of the window then. */
static void frame_edges(double edges[4]) {
    for (int i = 0; i < 4; i++) edges[i] = 0;
#ifdef GDK_WINDOWING_X11
    G_GNUC_BEGIN_IGNORE_DEPRECATIONS
    GdkSurface *surface = x11_surface();
    if (!surface) return;
    unsigned long count;
    long *all = numbers_of(gdk_surface_get_display(surface), gdk_x11_surface_get_xid(surface), "_NET_FRAME_EXTENTS", &count);
    for (int i = 0; count == 4 && i < 4; i++) edges[i] = all[i] / x11_scale();
    if (all) XFree(all);
    G_GNUC_END_IGNORE_DEPRECATIONS
#endif
}

/* The place of the window's top left corner on the screen, with its title bar and without its shadow. */
static gboolean place_now(double *x, double *y) {
#ifdef GDK_WINDOWING_X11
    G_GNUC_BEGIN_IGNORE_DEPRECATIONS
    GdkSurface *surface = x11_surface();
    if (surface && gdk_surface_get_mapped(surface)) {
        GdkDisplay *display = gdk_surface_get_display(surface);
        int at_x = 0, at_y = 0;
        double shadow_x, shadow_y, scale = x11_scale();
        Window child;
        gdk_x11_display_error_trap_push(display);
        Bool same = XTranslateCoordinates(gdk_x11_display_get_xdisplay(display), gdk_x11_surface_get_xid(surface),
                                          gdk_x11_display_get_xrootwindow(display), 0, 0, &at_x, &at_y, &child);
        if (gdk_x11_display_error_trap_pop(display) || !same) return FALSE;
        gtk_native_get_surface_transform(GTK_NATIVE(window), &shadow_x, &shadow_y);
        double edges[4];
        frame_edges(edges);
        *x = at_x / scale + shadow_x - edges[0];
        *y = at_y / scale + shadow_y - edges[2];
        return TRUE;
    }
    G_GNUC_END_IGNORE_DEPRECATIONS
#endif
    return FALSE;
}

/* Whether the desktop lets the app say where its window is. */
static gboolean move_to(double x, double y) {
#ifdef GDK_WINDOWING_X11
    G_GNUC_BEGIN_IGNORE_DEPRECATIONS
    GdkSurface *surface = x11_surface();
    if (!surface) return FALSE;
    GdkDisplay *display = gdk_surface_get_display(surface);
    double shadow_x, shadow_y, scale = x11_scale();
    gtk_native_get_surface_transform(GTK_NATIVE(window), &shadow_x, &shadow_y);
    gdk_x11_display_error_trap_push(display);
    XMoveWindow(gdk_x11_display_get_xdisplay(display), gdk_x11_surface_get_xid(surface), (int)round((x - shadow_x) * scale),
                (int)round((y - shadow_y) * scale));
    gdk_x11_display_error_trap_pop_ignored(display);
    /* A window manager chooses a place for a window that shows, whatever it was told before. */
    if (!gdk_surface_get_mapped(surface)) wanted_x = x, wanted_y = y;
    G_GNUC_END_IGNORE_DEPRECATIONS
    return TRUE;
#else
    return (void)x, (void)y, FALSE;
#endif
}

/* Hyprland says of every window that it is maximized, whatever it does with it, so there that means nothing. */
static gboolean is_maximized(void) {
    static int lies = -1;
    if (lies < 0) lies = g_getenv("HYPRLAND_INSTANCE_SIGNATURE") != NULL;
    return !lies && gtk_window_is_maximized(window);
}

static gboolean covers_now(void) { return is_maximized() || gtk_window_is_fullscreen(window); }
/* Also while the window manager is still at it. */
static gboolean covers_screen(void) { return covers_now() || g_get_monotonic_time() < covers_from; }

/* The frame it had in its last normal mode. Many window managers take it off in the others. */
static double normal_edges[4];

static gboolean same_number(double a, double b) { return a == b || (isnan(a) && isnan(b)); }

static State state_now(void) {
    State s = told;
    if (!window) {
        s.visible = s.focused = FALSE;
        return s;
    }
    GdkSurface *surface = gtk_native_get_surface(GTK_NATIVE(window));
    int width, height;
    /* The size it goes back to, not the one it has while it fills the screen. */
    gtk_window_get_default_size(window, &width, &height);
    height -= bn_bar_height();
    if (width > 0 && height > 0) s.width = width, s.height = height;
    s.mode = gtk_window_is_fullscreen(window) ? FULL_SCREEN : is_maximized() ? MAXIMIZED : NORMAL;
    GdkToplevelState state = surface && GDK_IS_TOPLEVEL(surface) ? gdk_toplevel_get_state(GDK_TOPLEVEL(surface)) : 0;
    s.minimized = (state & GDK_TOPLEVEL_STATE_MINIMIZED) != 0;
    /* Wayland suspends a window on another workspace, or one that nothing can be seen of. */
    s.x = normal_x, s.y = normal_y;
    s.visible = gtk_widget_get_mapped(GTK_WIDGET(window)) && !(state & (GDK_TOPLEVEL_STATE_MINIMIZED | GDK_TOPLEVEL_STATE_SUSPENDED));
    /* GTK says it of a window that hides, too. */
    s.focused = s.visible && gtk_window_is_active(window);
    s.scale = surface ? gdk_surface_get_scale(surface) : 1;
    s.at_x = s.at_y = s.at_width = s.at_height = NAN;
    /* A window that just came has no size yet. */
    width = gtk_widget_get_width(GTK_WIDGET(window)), height = gtk_widget_get_height(GTK_WIDGET(window));
    if (s.visible && width > 0 && height > 0 && place_now(&s.at_x, &s.at_y)) {
        double edges[4];
        frame_edges(edges);
        s.at_width = width + edges[0] + edges[1];
        s.at_height = height + edges[2] + edges[3];
        if (s.mode == NORMAL) s.x = s.at_x, s.y = s.at_y;
    }
    if (surface && s.visible) s.display = monitor_id(gdk_display_get_monitor_at_surface(gdk_surface_get_display(surface), surface));
    return s;
}

static void out_place(Out *o, double x) {
    out_u8(o, !isnan(x));
    if (!isnan(x)) out_f64(o, x);
}

static void tell_window(State s) {
    told = s;
    Out *o = event(BN_TELL_WINDOW, "");
    out_u8(o, s.mode);
    out_f64(o, s.width), out_f64(o, s.height);
    out_place(o, s.x), out_place(o, s.y);
    out_u8(o, s.minimized), out_u8(o, s.visible), out_u8(o, s.focused);
    out_u8(o, !isnan(s.at_x));
    if (!isnan(s.at_x)) out_f64(o, s.at_x), out_f64(o, s.at_y), out_f64(o, s.at_width), out_f64(o, s.at_height);
    out_text(o, s.display);
    out_f64(o, s.scale);
    tell(o);
}

static gboolean same_place(const State *a, const State *b) {
    return a->width == b->width && a->height == b->height && same_number(a->x, b->x) && same_number(a->y, b->y) &&
           same_number(a->at_x, b->at_x) && same_number(a->at_y, b->at_y) && same_number(a->at_width, b->at_width) &&
           same_number(a->at_height, b->at_height);
}

static gboolean on_rest(gpointer data) {
    (void)data;
    resting = 0;
    State s = state_now();
    /* Not at every look: on its way into another mode or out of it the window has the place and the frame of the
     * one with the mode of the other. */
    if (!covers_screen() && !isnan(s.at_x)) {
        normal_x = s.at_x, normal_y = s.at_y;
        frame_edges(normal_edges);
    }
    if (!same_place(&s, &told)) tell_window(s);
    return G_SOURCE_REMOVE;
}

/* Dragging an edge changes the size many times a second. */
static void tell_later(void) {
    g_clear_handle_id(&resting, g_source_remove);
    resting = g_timeout_add(300, on_rest, NULL);
}

static void put_now(void);

static void look_again(void) {
    State s = state_now();
    if (covers_now()) covers_from = 0;
    if (putting == PUT_WAITS && !covers_screen()) put_now();
    if (s.mode != told.mode || s.minimized != told.minimized || s.visible != told.visible || s.focused != told.focused ||
        s.display != told.display || s.scale != told.scale) {
        gboolean rests = same_place(&s, &told);
        tell_window(s);
        /* A new mode or a window that comes gets its size and its place in several steps. */
        if (!rests) tell_later();
    } else if (!same_place(&s, &told)) {
        tell_later();
    }
}

static void on_change(GObject *of, GParamSpec *what, gpointer data) {
    (void)of, (void)what, (void)data;
    look_again();
}
static void on_size(GdkSurface *surface, int width, int height, gpointer data) {
    (void)surface, (void)width, (void)height, (void)data;
    look_again();
}
static void on_monitor_change(GdkSurface *surface, GdkMonitor *monitor, gpointer data) {
    (void)surface, (void)monitor, (void)data;
    look_again();
}

#ifdef GDK_WINDOWING_X11
G_GNUC_BEGIN_IGNORE_DEPRECATIONS
/* GTK does not say that a window moved, or that a panel took a part of the screen. */
static gboolean on_x11_event(GdkDisplay *display, gpointer data, gpointer unused) {
    (void)unused;
    const XEvent *e = data;
    GdkSurface *surface = x11_surface();
    if (e->type == ConfigureNotify && surface && e->xconfigure.window == gdk_x11_surface_get_xid(surface)) look_again();
    if (e->type == PropertyNotify && e->xproperty.window == gdk_x11_display_get_xrootwindow(display) &&
        e->xproperty.atom == gdk_x11_get_xatom_by_name_for_display(display, "_NET_WORKAREA"))
        displays_changed();
    return FALSE;
}
G_GNUC_END_IGNORE_DEPRECATIONS
#endif

static gboolean on_mapped(gpointer data) {
    (void)data;
    if (!isnan(wanted_x)) {
        double x = wanted_x;
        wanted_x = NAN;
        move_to(x, wanted_y);
    }
    look_again();
    tell_later();
    return G_SOURCE_REMOVE;
}
static void on_map(GtkWidget *widget, gpointer data) {
    (void)widget, (void)data;
    /* Its surface is not mapped before all who listen are through. */
    g_idle_add_full(G_PRIORITY_HIGH, on_mapped, NULL, NULL);
}

static void on_window_gone(gpointer data, GObject *was) {
    (void)data, (void)was;
    window = NULL;
}

static void set_mode(uint8_t mode) {
    if (mode != FULL_SCREEN) gtk_window_unfullscreen(window);
    if (mode == NORMAL) gtk_window_unmaximize(window);
    if (mode == MAXIMIZED) gtk_window_maximize(window);
    if (mode == FULL_SCREEN) gtk_window_fullscreen(window);
    covers_from = mode == NORMAL ? 0 : g_get_monotonic_time() + 2 * G_TIME_SPAN_SECOND;
}

void bn_sys_opened(const double *place, size_t len) {
    GListModel *all = gtk_window_get_toplevels();
    g_autoptr(GtkWindow) opened = g_list_model_get_item(all, 0);
    if (!opened) return;
    window = opened;
    g_object_weak_ref(G_OBJECT(window), on_window_gone, NULL);
    GdkDisplay *display = gtk_widget_get_display(GTK_WIDGET(window));
    uint8_t mode = len > 0 ? (uint8_t)place[0] : NORMAL;
    /* Kept before that was known of Hyprland. */
    set_mode(mode == MAXIMIZED && g_getenv("HYPRLAND_INSTANCE_SIGNATURE") ? NORMAL : mode);
    if (len > 2 && !isnan(place[1]) && !isnan(place[2]) && move_to(place[1], place[2])) normal_x = place[1], normal_y = place[2];
    static const char *const changes[] = {"default-width", "default-height", "maximized", "fullscreened", "is-active", "visible"};
    for (size_t i = 0; i < G_N_ELEMENTS(changes); i++) {
        g_autofree char *name = g_strconcat("notify::", changes[i], NULL);
        g_signal_connect(window, name, G_CALLBACK(on_change), NULL);
    }
    g_signal_connect(window, "map", G_CALLBACK(on_map), NULL);
    GdkSurface *surface = gtk_native_get_surface(GTK_NATIVE(window));
    if (surface) {
        g_signal_connect(surface, "notify::state", G_CALLBACK(on_change), NULL);
        g_signal_connect(surface, "notify::scale", G_CALLBACK(on_change), NULL);
        /* After GTK, which gives the window its size there. */
        g_signal_connect_after(surface, "layout", G_CALLBACK(on_size), NULL);
        g_signal_connect(surface, "enter-monitor", G_CALLBACK(on_monitor_change), NULL);
        g_signal_connect(surface, "leave-monitor", G_CALLBACK(on_monitor_change), NULL);
    }
#ifdef GDK_WINDOWING_X11
    G_GNUC_BEGIN_IGNORE_DEPRECATIONS
    if (GDK_IS_X11_DISPLAY(display)) {
        /* Changes of the root window's properties, besides what GDK hears of it already. */
        XWindowAttributes root;
        Display *x = gdk_x11_display_get_xdisplay(display);
        Window of = gdk_x11_display_get_xrootwindow(display);
        if (XGetWindowAttributes(x, of, &root)) XSelectInput(x, of, root.your_event_mask | PropertyChangeMask);
        g_signal_connect(display, "xevent", G_CALLBACK(on_x11_event), NULL);
    }
    G_GNUC_END_IGNORE_DEPRECATIONS
#endif
    GListModel *monitors = gdk_display_get_monitors(display);
    on_monitors(monitors, 0, 0, g_list_model_get_n_items(monitors), NULL);
    g_signal_connect(monitors, "items-changed", G_CALLBACK(on_monitors), monitors);
    tell_displays(NULL);
    tell_window(state_now());
}

void bn_sys_window(double *place, size_t len) {
    State s = state_now();
    double all[5] = {s.width, s.height, s.mode, s.x, s.y};
    for (size_t i = 0; i < len; i++) place[i] = i < G_N_ELEMENTS(all) ? all[i] : 0;
}

void window_stop(void) {
    g_clear_handle_id(&resting, g_source_remove);
    g_clear_handle_id(&telling, g_source_remove);
    g_clear_handle_id(&put_soon, g_source_remove);
    putting = PUT_DONE;
}

/* --- What the app wants of it --- */

/* It stands for what the person just did, so it does not last. */
#define TOKEN_LASTS (30 * G_USEC_PER_SEC)
static char *token;
static gint64 token_came;

void keep_token(const char *next) {
    if (!next || !*next) return;
    g_free(token);
    token = g_strdup(next);
    token_came = g_get_monotonic_time();
}

void present(void) {
    if (!window) return;
    if (token && g_get_monotonic_time() - token_came <= TOKEN_LASTS) gtk_window_set_startup_id(window, token);
    g_clear_pointer(&token, g_free);
    gtk_window_present(window);
}

static void set_size(double width, double height) {
    int old_width, old_height;
    gtk_window_get_default_size(window, &old_width, &old_height);
    gtk_window_set_default_size(window, isnan(width) ? old_width : (int)CLAMP(round(width), 1, 30000),
                                isnan(height) ? old_height : (int)CLAMP(round(height), 1, 30000) + bn_bar_height());
}

/* Size and place, then the mode that covers them. */
static gboolean do_put(gpointer data) {
    (void)data;
    put_soon = 0;
    putting = PUT_DONE;
    if (!window) return G_SOURCE_REMOVE;
    set_size(put.width, put.height);
    /* Known now, for a mode that covers it at once. */
    if (!isnan(put.x) && !isnan(put.y) && move_to(put.x, put.y)) normal_x = put.x, normal_y = put.y;
    if (put_mode && put.mode != NORMAL) set_mode(put.mode);
    return G_SOURCE_REMOVE;
}

/* What the window waits for has not come. */
static gboolean on_late(gpointer data) {
    put_soon = 0;
    if (window && !put_mode && covers_now()) return G_SOURCE_REMOVE; /* and need not: it stays as it is */
    return do_put(data);
}

static void put_in(guint ms, GSourceFunc then) {
    g_clear_handle_id(&put_soon, g_source_remove);
    put_soon = g_timeout_add(ms, then, NULL);
}

static void put_now(void) {
    putting = PUT_SETTLES;
    put_in(60, do_put);
}

/* Gives the window what is not NaN of these in its normal mode, now or once it has that. Returns whether the
 * desktop lets it say a place. */
static gboolean put_bounds(double width, double height, double x, double y) {
    if (!putting && !(covers_screen() && gtk_widget_get_mapped(GTK_WIDGET(window)))) {
        if (!isnan(width) || !isnan(height)) set_size(width, height);
        if (isnan(x) && isnan(y)) return TRUE;
        double at_x = 0, at_y = 0;
        if (!place_now(&at_x, &at_y) && !isnan(normal_x)) at_x = normal_x, at_y = normal_y;
        if (!move_to(isnan(x) ? at_x : x, isnan(y) ? at_y : y)) return FALSE;
        normal_x = isnan(x) ? at_x : x, normal_y = isnan(y) ? at_y : y;
        /* Nothing else says so of a window that does not show. */
        look_again();
        return TRUE;
    }
    if (!putting) {
        put = state_now();
        put_mode = FALSE;
        putting = PUT_WAITS;
        put_in(1000, on_late);
    }
    if (!isnan(width)) put.width = width;
    if (!isnan(height)) put.height = height;
    /* It is what the window goes back to from now on, which the app hears and the next start finds. */
    if (!put_mode) set_size(width, height);
    if (isnan(x) && isnan(y)) return TRUE;
    if (!x11_surface()) return FALSE;
    put.x = isnan(x) ? isnan(put.x) ? 0 : put.x : x;
    put.y = isnan(y) ? isnan(put.y) ? 0 : put.y : y;
    normal_x = put.x, normal_y = put.y;
    look_again();
    return TRUE;
}

/* Puts it into the middle of the display `id`, or of the one it is on. */
static gboolean center(const char *id) {
    GdkSurface *surface = x11_surface();
    if (!surface) return FALSE;
    GdkDisplay *display = gdk_surface_get_display(surface);
    GListModel *monitors = gdk_display_get_monitors(display);
    g_autoptr(GdkMonitor) on = NULL;
    for (guint i = 0; *id && !on && i < g_list_model_get_n_items(monitors); i++) {
        g_autoptr(GdkMonitor) m = g_list_model_get_item(monitors, i);
        if (!strcmp(monitor_id(m), id)) on = g_steal_pointer(&m);
    }
    if (!on && (on = gdk_display_get_monitor_at_surface(display, surface))) g_object_ref(on);
    if (!on) on = g_list_model_get_item(monitors, 0);
    if (!on) return FALSE;
    GdkRectangle whole, work;
    monitor_areas(on, &whole, &work);
    State s = state_now();
    double width = s.at_width, height = s.at_height;
    if (putting || isnan(width) || covers_screen()) {
        /* Not the size it has now, but the one it goes back to. */
        width = (putting ? put.width : s.width) + normal_edges[0] + normal_edges[1];
        height = (putting ? put.height : s.height) + bn_bar_height() + normal_edges[2] + normal_edges[3];
    }
    return put_bounds(NAN, NAN, round(work.x + (work.width - width) / 2), round(work.y + MAX((work.height - height) / 2, 0)));
}

static double in_place(In *in) { return in_u8(in) ? in_f64(in) : NAN; }

#define PLACES "this desktop puts windows where it wants"

static void change_window(const char *tag, In *in) {
    enum { MODE, MINIMIZE, RESTORE, BOUNDS, PLACEMENT, CENTER };
    gboolean placed = TRUE;
    switch (in_u8(in)) {
    case MODE: {
        uint8_t mode = in_u8(in);
        /* A placement is on its way: it ends in this mode instead. */
        if (putting && put_mode) put.mode = mode;
        else set_mode(mode);
        break;
    }
    case MINIMIZE: gtk_window_minimize(window); break;
    case RESTORE:
        gtk_window_unminimize(window);
        present();
        break;
    case BOUNDS: {
        double x = in_place(in), y = in_place(in), width = in_place(in), height = in_place(in);
        placed = put_bounds(width, height, x, y);
        break;
    }
    case PLACEMENT: {
        put.mode = in_u8(in);
        put.width = in_f64(in), put.height = in_f64(in), put.x = in_place(in), put.y = in_place(in);
        /* A size counts for the normal mode, so that comes first. A window that does not show has none yet. */
        gboolean covers = covers_screen() && gtk_widget_get_mapped(GTK_WIDGET(window));
        put_mode = TRUE;
        if (putting == PUT_SETTLES) break;
        set_mode(NORMAL);
        if (covers) {
            putting = PUT_WAITS;
            /* Some window managers never let it have the normal mode. */
            put_in(1000, on_late);
        } else {
            g_clear_handle_id(&put_soon, g_source_remove);
            do_put(NULL);
        }
        break;
    }
    case CENTER: {
        g_autofree char *id = in_text(in);
        placed = center(id);
        break;
    }
    default: failed(tag, BN_NO_UNAVAILABLE, "this version of the package cannot do that with a window"); return;
    }
    if (placed) done(tag);
    else failed(tag, BN_NO_UNAVAILABLE, PLACES);
}

void window_ask(uint8_t kind, const char *tag, In *in) {
    if (!window) {
        failed(tag, BN_NO_MISSING, "there is no window");
        return;
    }
    if (kind == BN_ASK_WINDOW_CHANGE) {
        change_window(tag, in);
        return;
    }
    if (in_u8(in)) present();
    else gtk_widget_set_visible(GTK_WIDGET(window), FALSE);
    done(tag);
}
