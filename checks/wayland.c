/* Checks the window of the GTK host on Wayland, under a compositor that takes a made-up mouse from any program
 * (wlroots' virtual pointer): the size of the content below the title bar that GTK draws there, moving and sizing
 * by views of the app, what the app asks of its window, and the last selection.
 * checks/wayland.sh builds this and runs it under labwc. */
#include "drive.h"
#include <gdk/wayland/gdkwayland.h>
#include <linux/input-event-codes.h>
#include <wayland-client.h>

/* ---- the mouse ---- */

/* The two interfaces of wlr-virtual-pointer-unstable-v1, as far as they are used here. */
static const struct wl_interface pointer_interface;
static const struct wl_interface *new_pointer[] = {&wl_seat_interface, &pointer_interface}, *none[5];
static const struct wl_message manager_requests[] = {{"create_virtual_pointer", "?on", new_pointer}, {"destroy", "", none}};
static const struct wl_interface manager_interface = {"zwlr_virtual_pointer_manager_v1", 1, 2, manager_requests, 0, NULL};
static const struct wl_message pointer_requests[] = {{"motion", "uff", none}, {"motion_absolute", "uuuuu", none}, {"button", "uuu", none}, {"axis", "uuf", none}, {"frame", "", none}};
static const struct wl_interface pointer_interface = {"zwlr_virtual_pointer_v1", 1, 5, pointer_requests, 0, NULL};

static struct wl_proxy *mouse;
enum { WIDE = 1280, HIGH = 720 }; /* the screen of a compositor without one */

static void on_global(void *data, struct wl_registry *r, uint32_t name, const char *what, uint32_t version) {
    (void)version;
    if (!strcmp(what, manager_interface.name)) *(struct wl_proxy **)data = wl_registry_bind(r, name, &manager_interface, 1);
}
static void on_gone(void *data, struct wl_registry *r, uint32_t name) { (void)data, (void)r, (void)name; }

static struct wl_display *line(void) {
G_GNUC_BEGIN_IGNORE_DEPRECATIONS
    return gdk_wayland_display_get_wl_display(gdk_display_get_default());
G_GNUC_END_IGNORE_DEPRECATIONS
}

static gboolean has_mouse(void) {
    static const struct wl_registry_listener listener = {on_global, on_gone};
    struct wl_proxy *manager = NULL;
    if (!GDK_IS_WAYLAND_DISPLAY(gdk_display_get_default())) return FALSE;
    struct wl_registry *r = wl_display_get_registry(line());
    wl_registry_add_listener(r, &listener, &manager);
    wl_display_roundtrip(line());
    if (manager) mouse = wl_proxy_marshal_flags(manager, 0, &pointer_interface, 1, 0, NULL, NULL);
    return mouse != NULL;
}

static uint32_t ms(void) { return (uint32_t)(g_get_monotonic_time() / 1000); }
static void moved(void) { wl_proxy_marshal_flags(mouse, 4, NULL, 1, 0); wl_display_flush(line()); }
static void to(int x, int y) { wl_proxy_marshal_flags(mouse, 1, NULL, 1, 0, ms(), (uint32_t)x, (uint32_t)y, (uint32_t)WIDE, (uint32_t)HIGH); moved(); }
static void hold(uint32_t which, gboolean on) { wl_proxy_marshal_flags(mouse, 2, NULL, 1, 0, ms(), which, (uint32_t)on); moved(); }

/* ---- the app ---- */

typedef struct { double w, h; uint32_t state; } Told;
static Told told;
static int updates, frames, late;

/* An app whose only view fills the window. */
static uint32_t answer(size_t n) {
    Got g = got(n);
    if (g.kind == BN_EV_ENV) {
        told = (Told){g.a, g.b, g.mods & (BN_ENV_MAXIMIZED | BN_ENV_FULLSCREEN | BN_ENV_MINIMIZED)};
        begin(); place(1, 0, 0, (float)g.a, (float)g.b); end();
        updates++;
    }
    return g.kind;
}
static uint32_t answer_all(void *app) { (void)app; while (answer(bn_next(0))) {} return 0; }
static void live(double time) { double from = bn_now(); while (bn_now() - from < time) answer(bn_wait(20, answer_all, NULL)); }

static void on_painted(GdkFrameClock *c, gpointer data) {
    (void)c, (void)data;
    BnView *v = bn_find(1);
    frames++;
    if (v && ((int)v->frame.w != gtk_widget_get_width(GTK_WIDGET(bn_stage)) || (int)v->frame.h != gtk_widget_get_height(GTK_WIDGET(bn_stage)))) late++;
}

static void command(uint8_t op, int with) { begin(); tell(op); if (with >= 0) u8((uint8_t)with); end(); live(500); }
static void ask_size(float w, float h) { begin(); tell(BN_OP_RESIZE); f32(w); f32(h); end(); live(500); }
static void state_is(double w, double h, uint32_t state, const char *name) {
    gboolean ok = told.w == w && told.h == h && told.state == state;
    if (!ok) fprintf(stderr, "      told %g by %g, state %x\n", told.w, told.h, told.state);
    check(ok, name);
}

/* Where the content begins on the screen. Nobody tells on Wayland, but the pointer knows where it is in the window. */
static gboolean corner(int *x, int *y) {
    GdkSurface *s = gtk_native_get_surface(GTK_NATIVE(bn_window));
    GdkDevice *d = gdk_seat_get_pointer(gdk_display_get_default_seat(gdk_display_get_default()));
    double sx = 0, sy = 0, left, top;
    graphene_point_t p;
    to(WIDE / 2, HIGH / 2 + 7); live(100);
    to(WIDE / 2, HIGH / 2); live(200);
    if (!gdk_surface_get_device_position(s, d, &sx, &sy, NULL)) return FALSE;
    gtk_native_get_surface_transform(GTK_NATIVE(bn_window), &left, &top);
    if (!gtk_widget_compute_point(GTK_WIDGET(bn_stage), bn_window, &GRAPHENE_POINT_INIT(0, 0), &p)) return FALSE;
    *x = WIDE / 2 - (int)lround(sx - left - (double)p.x);
    *y = HIGH / 2 - (int)lround(sy - top - (double)p.y);
    return TRUE;
}

static void sizes(void) {
    int bar = gtk_widget_get_height(bn_window) - gtk_widget_get_height(GTK_WIDGET(bn_stage));
    fprintf(stderr, "      GTK's title bar is %d high\n", bar);
    state_is(500, 400, 0, "the content has the size that the app asked for, whoever draws the title bar");
    ask_size(620, 440);
    state_is(620, 440, 0, "and so it has when the app asks for another one");
    command(BN_OP_MAXIMIZE, -1);
    check(told.state == BN_ENV_MAXIMIZED && told.w > 1200, "it is made large and says so");
    command(BN_OP_RESTORE, -1);
    state_is(620, 440, 0, "and gets back the size it had");
    command(BN_OP_FULLSCREEN, 1);
    state_is(WIDE, HIGH, BN_ENV_FULLSCREEN, "it fills the screen, title bar and all");
    command(BN_OP_FULLSCREEN, 0);
    state_is(620, 440, 0, "until it is told not to");
    command(BN_OP_MAXIMIZE, -1);
    command(BN_OP_FULLSCREEN, 1);
    command(BN_OP_RESTORE, -1);
    state_is(620, 440, 0, "one step takes it back from both");
}

static void twice(void) { for (int i = 0; i < 2; i++) { hold(BTN_LEFT, TRUE); live(40); hold(BTN_LEFT, FALSE); live(40); } live(600); }

static void by_hand(void) {
    int x = 0, y = 0, to_x = 0, to_y = 0;
    ask_size(500, 400);
    begin();
    create(2, 1, 0, BN_KIND_VIEW, 0); place(2, 0, 0, 300, 40); wants(2, BN_WINDOW_DRAG);
    create(3, 1, 2, BN_KIND_VIEW, 0); place(3, 470, 370, 20, 20); wants(3, BN_RESIZE_RIGHT | BN_RESIZE_BOTTOM);
    create(4, 1, 3, BN_KIND_VIEW, 0); place(4, 100, 100, 50, 50); wants(4, BN_WANTS_PRESS);
    end();
    live(300);
    check(corner(&x, &y), "the pointer is over the window");
    to(x + 100, y + 20); live(100);
    twice();
    check(told.state == BN_ENV_MAXIMIZED, "two clicks on the app's title bar make the window large");
    corner(&to_x, &to_y);
    to(to_x + 100, to_y + 20); live(100);
    twice();
    state_is(500, 400, 0, "and two more small again");
    corner(&x, &y);
    to(x + 100, y + 20); live(100);
    hold(BTN_LEFT, TRUE); live(50);
    for (int i = 1; i <= 10; i++) { to(x + 100 + i * 6, y + 20 + i * 4); live(20); }
    hold(BTN_LEFT, FALSE); live(300);
    corner(&to_x, &to_y);
    /* The way up to where a drag begins may be lost. */
    if (abs(to_x - x - 60) > 12 || abs(to_y - y - 40) > 12) fprintf(stderr, "      went %d %d\n", to_x - x, to_y - y);
    check(abs(to_x - x - 60) <= 12 && abs(to_y - y - 40) <= 12, "a drag there takes the window along");
    to(to_x + 120, to_y + 120); live(100);
    hold(BTN_LEFT, TRUE); hold(BTN_LEFT, FALSE);
    expect("4 press 1", "after which presses arrive as before");
    to(to_x + 480, to_y + 380); live(100);
    frames = late = updates = 0;
    hold(BTN_LEFT, TRUE); live(50);
    for (int i = 1; i <= 20; i++) { to(to_x + 480 + i * 5, to_y + 380 + i * 3); live(20); }
    hold(BTN_LEFT, FALSE); live(300);
    check(fabs(told.w - 600) <= 2 && fabs(told.h - 460) <= 2, "a drag at a corner that the app draws sizes the window");
    fprintf(stderr, "      told %g by %g, %d sizes, %d frames, %d of them behind\n", told.w, told.h, updates, frames, late);
    check(updates > 5 && late == 0, "each frame on the way shows the content at the size the window has");
}

/* What another program finds as the last selection. */
static void selection(void) {
    int x, y;
    corner(&x, &y);
    begin(); wants(4, BN_WANTS_POINTER | BN_WANTS_TEXT | BN_FOCUSABLE); end();
    to(x + 120, y + 120); live(100);
    hold(BTN_LEFT, TRUE); live(50); hold(BTN_LEFT, FALSE); live(50);
    begin(); tell(BN_OP_COPY_SELECTED); str("Gr\xc3\xbc\xc3\x9f\x65"); end();
    live(200);
    GSubprocess *p = g_subprocess_new(G_SUBPROCESS_FLAGS_STDOUT_PIPE, NULL, "timeout", "5", "wl-paste", "--primary", "--no-newline", NULL);
    double from = bn_now();
    char text[64] = "";
    GInputStream *s = p ? g_subprocess_get_stdout_pipe(p) : NULL;
    while (s && bn_now() - from < 5000 && !g_pollable_input_stream_is_readable(G_POLLABLE_INPUT_STREAM(s))) live(20);
    if (s) g_input_stream_read(s, text, sizeof text - 1, NULL, NULL);
    check(!strcmp(text, "Gr\xc3\xbc\xc3\x9f\x65"), "what is selected in a drawn text is there for other programs");
    if (p) { g_subprocess_wait(p, NULL, NULL); g_object_unref(p); }
    begin(); tell(BN_OP_PASTE_SELECTED); u64(4); end();
    expect("4 pasted Gr\xc3\xbc\xc3\x9f\x65", "and for the app itself");
}

int main(void) {
    out = g_byte_array_new();
    g_log_set_writer_func(on_log, NULL, NULL);
    if (!bn_open((const uint8_t *)"Window", 6, 500, 400)) { fprintf(stderr, "no display\n"); return 2; }
    begin(); create(1, 0, 0, BN_KIND_VIEW, 0); end();
    g_signal_connect(gtk_widget_get_frame_clock(bn_window), "after-paint", G_CALLBACK(on_painted), NULL);
    live(500);
    if (!has_mouse()) { fprintf(stderr, "the compositor takes no made-up mouse\n"); return 2; }
    sizes();
    by_hand();
    selection();
    bn_close();
    check(complaints == 0, "GTK had nothing to complain about");
    fprintf(stderr, "%d passed, %d failed\n", passed, failed);
    return failed ? 1 : 0;
}
