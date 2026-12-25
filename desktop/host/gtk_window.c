// Ported from nsh crates/nsh-platform-linux/src/{app,chrome,window,surface}.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
/* The window as the desktop knows it: what has to be put right before GTK starts, title bars and edges
 * that the app draws, and how the window lies on the screen. */
#define _GNU_SOURCE
#include "gtk_host.h"
#include <dlfcn.h>
#include <math.h>

/* ---- before GTK starts ---- */

const char *bn_nvidia = "/proc/driver/nvidia/version";

/* The folders where GIO looks for programs that open links and files. A session sets them; one that is
 * started without it (a service, `env -i`) lacks them, and then browsers from Flatpak and Snap are not
 * found. NULL if there is nothing to put right. */
static char *missing_folders(void) {
    const char *now = g_getenv("XDG_DATA_DIRS");
    if (now && *now) return NULL;
    char *own = g_build_filename(g_get_user_data_dir(), "flatpak", "exports", "share", NULL);
    const struct { const char *path; gboolean always; } all[] = {{own, FALSE}, {"/var/lib/flatpak/exports/share", FALSE}, {"/usr/local/share", TRUE}, {"/usr/share", TRUE}, {"/var/lib/snapd/desktop", FALSE}};
    GString *dirs = g_string_new(NULL);
    for (size_t i = 0; i < G_N_ELEMENTS(all); i++) {
        if (all[i].always || g_file_test(all[i].path, G_FILE_TEST_IS_DIR)) g_string_append_printf(dirs, "%s%s", dirs->len ? ":" : "", all[i].path);
    }
    g_free(own);
    return g_string_free(dirs, FALSE);
}

/* GTK asks the desktop portal while it starts and waits for it. If none runs yet the bus has to start one
 * first, which takes as long as it takes. Then GTK does without, from GTK 4.18 on. The host itself asks
 * for light or dark later, without waiting. */
static void skip_idle_portal(void) {
    void (*disable)(void);
    *(void **)&disable = dlsym(RTLD_DEFAULT, "gtk_disable_portals");
    const char *debug = g_getenv("GDK_DEBUG");
    if (!disable || g_file_test("/.flatpak-info", G_FILE_TEST_EXISTS) || (debug && strstr(debug, "portals"))) return;
    GDBusConnection *c = g_bus_get_sync(G_BUS_TYPE_SESSION, NULL, NULL);
    if (!c) return;
    GVariant *r = g_dbus_connection_call_sync(c, "org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus", "NameHasOwner", g_variant_new("(s)", "org.freedesktop.portal.Desktop"), G_VARIANT_TYPE("(b)"), G_DBUS_CALL_FLAGS_NONE, 1000, NULL, NULL);
    gboolean runs = TRUE;
    if (r) { g_variant_get(r, "(b)", &runs); g_variant_unref(r); }
    g_object_unref(c);
    if (!runs) disable();
}

void bn_before_start(void) {
    /* With NVIDIA's driver GTK's Vulkan renderer needs many times the work of its OpenGL one. */
    if (!g_getenv("GSK_RENDERER") && g_file_test(bn_nvidia, G_FILE_TEST_EXISTS)) g_setenv("GSK_RENDERER", "ngl", TRUE);
    char *dirs = missing_folders();
    if (dirs) g_setenv("XDG_DATA_DIRS", dirs, TRUE);
    g_free(dirs);
    skip_idle_portal();
}

/* ---- title bars and edges ---- */

static GdkToplevel *toplevel(void) {
    GdkSurface *s = gtk_native_get_surface(GTK_NATIVE(bn_window));
    return GDK_IS_TOPLEVEL(s) ? GDK_TOPLEVEL(s) : NULL;
}

/* A point of `v` as the surface counts, which has the window's shadow around it. */
static graphene_point_t on_surface(BnView *v, double x, double y) {
    graphene_point_t p = GRAPHENE_POINT_INIT((float)x, (float)y), q = p;
    double left = 0, top = 0;
    if (!gtk_widget_compute_point(GTK_WIDGET(v), bn_window, &p, &q)) q = p;
    gtk_native_get_surface_transform(GTK_NATIVE(bn_window), &left, &top);
    return GRAPHENE_POINT_INIT(q.x + (float)left, q.y + (float)top);
}

/* Hyprland marks every window as maximized when it shows and never takes it back, so there the flag says nothing. */
static gboolean is_maximized(GtkWindow *w) { return !g_getenv("HYPRLAND_INSTANCE_SIGNATURE") && gtk_window_is_maximized(w); }

static void toggle_maximized(void) {
    GtkWindow *w = GTK_WINDOW(bn_window);
    if (!gtk_window_get_resizable(w) || gtk_window_is_fullscreen(w)) return;
    if (gtk_window_is_maximized(w)) gtk_window_unmaximize(w); else gtk_window_maximize(w);
}

/* What the desktop's settings say for a button on a title bar, in the words that GTK has for it. */
static void do_as_set(GtkGesture *g, const char *setting) {
    char *what = NULL;
    GdkToplevel *t = toplevel();
    GdkEvent *e = gtk_event_controller_get_current_event(GTK_EVENT_CONTROLLER(g));
    g_object_get(gtk_widget_get_settings(bn_window), setting, &what, NULL);
    if (!what || !strcmp(what, "none")) {}
    else if (g_str_has_prefix(what, "toggle-maximize")) toggle_maximized(); /* also -horizontally and -vertically, which GTK does not tell apart either */
    else if (!strcmp(what, "minimize")) gtk_window_minimize(GTK_WINDOW(bn_window));
    else if (!strcmp(what, "lower") && t) gdk_toplevel_lower(t);
    else if (!strcmp(what, "menu") && t && e) gdk_toplevel_show_window_menu(t, e);
    g_free(what);
}

static const struct { uint32_t edges; GdkSurfaceEdge edge; const char *cursor; } edges[] = {
    {BN_RESIZE_TOP, GDK_SURFACE_EDGE_NORTH, "n-resize"}, {BN_RESIZE_BOTTOM, GDK_SURFACE_EDGE_SOUTH, "s-resize"},
    {BN_RESIZE_LEFT, GDK_SURFACE_EDGE_WEST, "w-resize"}, {BN_RESIZE_RIGHT, GDK_SURFACE_EDGE_EAST, "e-resize"},
    {BN_RESIZE_TOP | BN_RESIZE_LEFT, GDK_SURFACE_EDGE_NORTH_WEST, "nw-resize"}, {BN_RESIZE_TOP | BN_RESIZE_RIGHT, GDK_SURFACE_EDGE_NORTH_EAST, "ne-resize"},
    {BN_RESIZE_BOTTOM | BN_RESIZE_LEFT, GDK_SURFACE_EDGE_SOUTH_WEST, "sw-resize"}, {BN_RESIZE_BOTTOM | BN_RESIZE_RIGHT, GDK_SURFACE_EDGE_SOUTH_EAST, "se-resize"}};

static int edge_of(uint32_t wants) {
    for (size_t i = 0; i < G_N_ELEMENTS(edges); i++) if ((wants & BN_RESIZE_ANY) == edges[i].edges) return (int)i;
    return -1;
}

const char *bn_edge_cursor(uint32_t wants) { int i = edge_of(wants); return i < 0 ? NULL : edges[i].cursor; }

gboolean bn_bar_pressed(BnView *v, GtkGesture *g, guint button, double x, double y) {
    int i = edge_of(v->wants);
    GtkWindow *w = GTK_WINDOW(bn_window);
    if (i >= 0 && button == GDK_BUTTON_PRIMARY) {
        bn_claim(g);
        if (!toplevel() || !gtk_window_get_resizable(w) || is_maximized(w) || gtk_window_is_fullscreen(w)) return FALSE;
        graphene_point_t at = on_surface(v, x, y);
        gdk_toplevel_begin_resize(toplevel(), edges[i].edge, gtk_gesture_get_device(g), (int)button, (double)at.x, (double)at.y, gtk_event_controller_get_current_event_time(GTK_EVENT_CONTROLLER(g)));
        /* The window manager has the pointer from here on, and GTK does not hear of its release. */
        bn_pointer_taken();
        gtk_event_controller_reset(GTK_EVENT_CONTROLLER(g));
        return FALSE;
    }
    if (!(v->wants & BN_WINDOW_DRAG) || (button == GDK_BUTTON_SECONDARY && v->wants & BN_WANTS_CONTEXT)) return FALSE;
    bn_claim(g);
    if (button == GDK_BUTTON_SECONDARY) do_as_set(g, "gtk-titlebar-right-click");
    if (button == GDK_BUTTON_MIDDLE) do_as_set(g, "gtk-titlebar-middle-click");
    if (button != GDK_BUTTON_PRIMARY) return FALSE;
    if (bn_count_clicks(v, 0, x, y) % 2) return TRUE;
    /* The window may get another size under the pointer, which is no drag. */
    do_as_set(g, "gtk-titlebar-double-click");
    return FALSE;
}

/* The window moves only once the pointer does, so that a click is left to be one. */
void bn_bar_dragged(BnView *v, GtkGestureDrag *g, double dx, double dy) {
    double x, y;
    if (!(v->wants & BN_WINDOW_DRAG) || gtk_gesture_single_get_current_button(GTK_GESTURE_SINGLE(g)) != GDK_BUTTON_PRIMARY || !toplevel()) return;
    if (!gtk_drag_check_threshold(GTK_WIDGET(v), 0, 0, (int)dx, (int)dy) || !gtk_gesture_drag_get_start_point(g, &x, &y)) return;
    graphene_point_t at = on_surface(v, x, y);
    /* Whoever grabs the bar again at once wants to move on. */
    bn_forget_clicks();
    gdk_toplevel_begin_move(toplevel(), gtk_gesture_get_device(GTK_GESTURE(g)), GDK_BUTTON_PRIMARY, (double)at.x, (double)at.y, gtk_event_controller_get_current_event_time(GTK_EVENT_CONTROLLER(g)));
    bn_pointer_taken();
    gtk_event_controller_reset(GTK_EVENT_CONTROLLER(g));
}

/* ---- what is around the content ---- */

/* How high the title bar is that GTK puts into the window, as it does on Wayland. Where the window manager has one
 * around the window it is 0. GTK hides it in full screen; then this is the one that comes back. The package
 * `system` asks for it, too. */
int bn_bar_height(void) {
    static int last;
    if (!bn_window || gtk_window_is_fullscreen(GTK_WINDOW(bn_window))) return last;
    int high = 0;
    for (GtkWidget *w = gtk_widget_get_first_child(bn_window); w; w = gtk_widget_get_next_sibling(w)) {
        if (gtk_widget_has_css_class(w, "default-decoration")) gtk_widget_measure(w, GTK_ORIENTATION_VERTICAL, -1, NULL, &high, NULL, NULL);
    }
    return last = high;
}

static gboolean bare, fixed;
static int least_w, least_h;

/* GTK gives a window that cannot be sized the size that its content asks for. */
static void ask_size(int w, int h) { gtk_widget_set_size_request(GTK_WIDGET(bn_stage), fixed ? MAX(w, least_w) : least_w ? least_w : -1, fixed ? MAX(h, least_h) : least_h ? least_h : -1); }

void bn_window_options(uint8_t flags, float w, float h) {
    GtkWindow *win = GTK_WINDOW(bn_window);
    int now_w = gtk_widget_get_width(GTK_WIDGET(bn_stage)), now_h = gtk_widget_get_height(GTK_WIDGET(bn_stage));
    /* Before it is shown it has the size that it is going to have. */
    if (now_w <= 0) { gtk_window_get_default_size(win, &now_w, &now_h); now_h -= bn_bar_height(); }
    bare = !(flags & BN_WINDOW_FRAMED);
    fixed = !(flags & BN_WINDOW_RESIZABLE);
    least_w = w > 0 ? (int)MIN(ceilf(w), 30000) : 0; /* also if it is no number */
    least_h = h > 0 ? (int)MIN(ceilf(h), 30000) : 0;
    gtk_window_set_decorated(win, !bare);
    gtk_window_set_resizable(win, !fixed);
    if (flags & BN_WINDOW_TRANSPARENT) bn_need_sheet();
    if (flags & BN_WINDOW_TRANSPARENT) gtk_widget_add_css_class(bn_window, "bn-clear"); else gtk_widget_remove_css_class(bn_window, "bn-clear");
    ask_size(now_w, now_h);
}

/* ---- how it lies on the screen ---- */

/* A window that just came, or left another mode, still hears of its size from before, and GTK takes that for the wish
 * of the user. So the size that the app wants is wanted again, a few times. A window manager that does not give it has
 * its way after that. */
static int asked_w, asked_h, looks;
static guint looking;
static gboolean on_look(gpointer data) {
    (void)data;
    int w, h;
    if (!bn_window || looks-- == 0) { looking = 0; return G_SOURCE_REMOVE; }
    gtk_window_get_default_size(GTK_WINDOW(bn_window), &w, &h);
    if (w != asked_w || h != asked_h) gtk_window_set_default_size(GTK_WINDOW(bn_window), asked_w, asked_h);
    return G_SOURCE_CONTINUE;
}

void bn_set_size(double w, double h) {
    if (!(w >= 1 && h >= 1)) return;
    int new_w = (int)MIN(w, 30000), new_h = (int)MIN(h, 30000);
    asked_w = new_w, asked_h = new_h + bn_bar_height();
    gtk_window_set_default_size(GTK_WINDOW(bn_window), asked_w, asked_h);
    looks = 4;
    if (!looking && gtk_widget_get_mapped(bn_window)) looking = g_timeout_add(100, on_look, NULL);
    if (fixed) ask_size(new_w, new_h);
}

uint32_t bn_window_state(void) {
    GtkWindow *w = GTK_WINDOW(bn_window);
    GdkToplevel *t = toplevel();
    return (bare ? BN_ENV_BARE : 0u) | (is_maximized(w) ? BN_ENV_MAXIMIZED : 0u) | (gtk_window_is_fullscreen(w) ? BN_ENV_FULLSCREEN : 0u) | (t && gdk_toplevel_get_state(t) & GDK_TOPLEVEL_STATE_MINIMIZED ? BN_ENV_MINIMIZED : 0u);
}

void bn_maximize(void) { toggle_maximized(); }

void bn_restore(void) {
    GtkWindow *w = GTK_WINDOW(bn_window);
    /* One that fills the screen does not say that it is maximized under that. */
    gtk_window_unfullscreen(w);
    gtk_window_unmaximize(w);
    /* What was put away comes back only if it is asked to show. */
    if (bn_window_state() & BN_ENV_MINIMIZED) { gtk_window_unminimize(w); gtk_window_present(w); }
}
