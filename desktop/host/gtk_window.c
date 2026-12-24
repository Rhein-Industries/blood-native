// Ported from nsh crates/nsh-platform-linux/src/{app,chrome,window,surface}.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
/* The window as the desktop knows it: what has to be put right before GTK starts, title bars and edges
 * that the app draws, how the window lies on the screen, and new sizes that the app answers in the same
 * frame. */
#define _GNU_SOURCE
#include "gtk_host.h"
#include <dlfcn.h>
#include <sys/mman.h>
#include <unistd.h>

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

/* ---- a size that is answered in the same frame ---- */

/* GTK tells of a new size while it lays out the frame, in the middle of bn_next, and paints when that is
 * done. The app would answer one frame late, seen as a wobble at the edges while the window is resized. So
 * GTK's loop runs on a stack of its own. Once it knows the new size it stops there and bn_next returns
 * with that event. The app applies its changes as ever, and its next call of bn_next lets GTK go on, which
 * then lays out and paints what the app made of the new size. */
#if defined __GLIBC__ && !defined __SANITIZE_THREAD__
#include <ucontext.h>
#ifndef __has_feature
#define __has_feature(x) 0
#endif
#if __has_feature(address_sanitizer) || defined __SANITIZE_ADDRESS__
#include <sanitizer/common_interface_defs.h>
#define LEAVE(keep, to, size) __sanitizer_start_switch_fiber(keep, to, size)
#define ARRIVE(keep, from, size) __sanitizer_finish_switch_fiber(keep, from, size)
#else
#define LEAVE(keep, to, size) ((void)(keep), (void)(to), (void)(size))
#define ARRIVE(keep, from, size) ((void)(keep), (void)(from), (void)(size))
#endif

/* As large as the main one mostly is. Only what is used takes memory. */
#define STACK ((size_t)16 << 20)

static ucontext_t app, loop;
static char *stack;             /* the loop's */
static const void *app_stack;
static size_t app_stack_size;
static gboolean turning, paused, may_block, happened;

static void run_loop(void) {
    ARRIVE(NULL, &app_stack, &app_stack_size);
    for (;;) {
        happened = g_main_context_iteration(NULL, may_block);
        turning = FALSE;
        void *keep;
        LEAVE(&keep, app_stack, app_stack_size);
        swapcontext(&loop, &app);
        ARRIVE(keep, &app_stack, &app_stack_size);
    }
}

static gboolean make_stack(void) {
    if (stack) return TRUE;
    size_t page = (size_t)sysconf(_SC_PAGESIZE);
    void *p = mmap(NULL, STACK + page, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE | MAP_STACK, -1, 0);
    if (p == MAP_FAILED || getcontext(&loop)) return FALSE;
    /* Whoever goes past its end stops there instead of writing over something else. */
    mprotect(p, page, PROT_NONE);
    stack = (char *)p + page;
    loop.uc_stack.ss_sp = stack;
    loop.uc_stack.ss_size = STACK;
    makecontext(&loop, run_loop, 0);
    return TRUE;
}

gboolean bn_turn(gboolean block) {
    /* Something inside of a turn that runs the loop itself, or no memory. */
    if ((turning && !paused) || !make_stack()) return g_main_context_iteration(NULL, block);
    may_block = block;
    turning = TRUE;
    paused = FALSE;
    void *keep;
    LEAVE(&keep, stack, STACK);
    swapcontext(&app, &loop);
    ARRIVE(keep, NULL, NULL);
    return paused || happened;
}

void bn_let_app_answer(void) {
    if (!turning || paused || bn_applying) return;
    paused = TRUE;
    void *keep;
    LEAVE(&keep, app_stack, app_stack_size);
    swapcontext(&loop, &app);
    ARRIVE(keep, &app_stack, &app_stack_size);
}

void bn_finish_turn(void) { while (paused) bn_turn(FALSE); }
#else
/* Without two stacks the app answers one frame late. */
gboolean bn_turn(gboolean block) { return g_main_context_iteration(NULL, block); }
void bn_let_app_answer(void) {}
void bn_finish_turn(void) {}
#endif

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

void bn_bar_pressed(BnView *v, GtkGesture *g, guint button, double x, double y) {
    int i = edge_of(v->wants);
    GtkWindow *w = GTK_WINDOW(bn_window);
    if (i >= 0 && button == GDK_BUTTON_PRIMARY) {
        bn_claim(g);
        if (!toplevel() || !gtk_window_get_resizable(w) || gtk_window_is_maximized(w) || gtk_window_is_fullscreen(w)) return;
        graphene_point_t at = on_surface(v, x, y);
        gdk_toplevel_begin_resize(toplevel(), edges[i].edge, gtk_gesture_get_device(g), (int)button, (double)at.x, (double)at.y, gtk_event_controller_get_current_event_time(GTK_EVENT_CONTROLLER(g)));
        /* The window manager has the pointer from here on, and GTK does not hear of its release. */
        bn_pointer_taken();
        gtk_event_controller_reset(GTK_EVENT_CONTROLLER(g));
        return;
    }
    if (!(v->wants & BN_WINDOW_DRAG)) return;
    if (button == GDK_BUTTON_SECONDARY && v->wants & BN_WANTS_CONTEXT) return;
    bn_claim(g);
    if (button == GDK_BUTTON_SECONDARY) do_as_set(g, "gtk-titlebar-right-click");
    if (button == GDK_BUTTON_MIDDLE) do_as_set(g, "gtk-titlebar-middle-click");
    if (button == GDK_BUTTON_PRIMARY && bn_count_clicks(v, 0, x, y) % 2 == 0) do_as_set(g, "gtk-titlebar-double-click");
}

/* The window moves only once the pointer does, so that a click is left to be one. */
void bn_bar_dragged(BnView *v, GtkGestureDrag *g, double dx, double dy) {
    double x, y;
    if (!(v->wants & BN_WINDOW_DRAG) || gtk_gesture_single_get_current_button(GTK_GESTURE_SINGLE(g)) != GDK_BUTTON_PRIMARY || !toplevel()) return;
    if (!gtk_drag_check_threshold(GTK_WIDGET(v), 0, 0, (int)dx, (int)dy) || !gtk_gesture_drag_get_start_point(g, &x, &y)) return;
    graphene_point_t at = on_surface(v, x, y);
    gdk_toplevel_begin_move(toplevel(), gtk_gesture_get_device(GTK_GESTURE(g)), GDK_BUTTON_PRIMARY, (double)at.x, (double)at.y, gtk_event_controller_get_current_event_time(GTK_EVENT_CONTROLLER(g)));
    bn_pointer_taken();
    gtk_event_controller_reset(GTK_EVENT_CONTROLLER(g));
}

/* ---- how it lies on the screen ---- */

uint32_t bn_window_state(void) {
    GtkWindow *w = GTK_WINDOW(bn_window);
    GdkToplevel *t = toplevel();
    return (gtk_window_is_maximized(w) ? BN_ENV_MAXIMIZED : 0u) | (gtk_window_is_fullscreen(w) ? BN_ENV_FULLSCREEN : 0u) | (t && gdk_toplevel_get_state(t) & GDK_TOPLEVEL_STATE_MINIMIZED ? BN_ENV_MINIMIZED : 0u);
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
