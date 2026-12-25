/* Checks how the window of the GTK host behaves on a desktop, with a real mouse and keyboard on an X
 * server. Every part is a run of its own:
 *   asked    this program stands in for the window manager and looks at what it is asked for
 *   managed  Openbox manages the window: what comes of it, and whether the content keeps up with its size
 *   own      what lies inside of the window: fields, selections, fonts, looks
 *   drop     another program drags files, links and texts onto it
 *   start    what is put right before GTK starts
 * checks/host.sh builds this with the sanitizers and runs all of them. */
#include "drive.h"
#include <X11/XF86keysym.h>

static BnView *view(uint64_t id) { return bn_find(id); }

/* Lets GTK work without taking the events that come. */
static void spin(double ms) { double from = bn_now(); while (bn_now() - from < ms) if (!g_main_context_iteration(NULL, FALSE)) g_usleep(1000); }

/* ---- what the window manager is asked for ---- */

static Display *manager;

static Atom atom(const char *name) { return XInternAtom(manager, name, False); }

/* Says on the root window, as window managers do, that there is one and what it can do. */
static gboolean stand_in(void) {
    static const char *const able[] = {"_NET_SUPPORTING_WM_CHECK", "_NET_WM_MOVERESIZE", "_GTK_SHOW_WINDOW_MENU", "_NET_WM_STATE", "_NET_WM_STATE_MAXIMIZED_VERT", "_NET_WM_STATE_MAXIMIZED_HORZ", "_NET_WM_STATE_FULLSCREEN"};
    manager = XOpenDisplay(NULL);
    if (!manager) return FALSE;
    Window root = DefaultRootWindow(manager), own = XCreateSimpleWindow(manager, root, -9, -9, 1, 1, 0, 0, 0);
    Atom all[G_N_ELEMENTS(able)];
    for (size_t i = 0; i < G_N_ELEMENTS(able); i++) all[i] = atom(able[i]);
    XChangeProperty(manager, root, all[0], XA_WINDOW, 32, PropModeReplace, (unsigned char *)&own, 1);
    XChangeProperty(manager, own, all[0], XA_WINDOW, 32, PropModeReplace, (unsigned char *)&own, 1);
    XChangeProperty(manager, root, atom("_NET_SUPPORTED"), XA_ATOM, 32, PropModeReplace, (unsigned char *)all, G_N_ELEMENTS(able));
    XSelectInput(manager, root, SubstructureNotifyMask);
    XSync(manager, False);
    return TRUE;
}

/* What it was asked since, in words. */
static const char *asked(void) {
    static GString *all;
    if (!all) all = g_string_new(NULL);
    g_string_truncate(all, 0);
    drain(150);
    XSync(manager, False);
    while (XPending(manager)) {
        XEvent e;
        XNextEvent(manager, &e);
        if (e.type == ConfigureNotify && all->len == 0) continue;
        if (e.type != ClientMessage) continue;
        const char *sep = all->len ? ", " : "";
        long *l = e.xclient.data.l;
        if (e.xclient.message_type == atom("_NET_WM_MOVERESIZE")) g_string_append_printf(all, "%s%s %ld", sep, l[2] == 8 ? "move" : l[2] < 8 ? "size" : "stop", l[2]);
        if (e.xclient.message_type == atom("_GTK_SHOW_WINDOW_MENU")) g_string_append_printf(all, "%smenu %ld %ld", sep, l[1], l[2]);
        /* GDK begins every change of this kind by saying that the window is not hidden. */
        if (e.xclient.message_type == atom("_NET_WM_STATE") && (Atom)l[1] != atom("_NET_WM_STATE_HIDDEN")) g_string_append_printf(all, "%s%s %s", sep, l[0] ? "set" : "unset", (Atom)l[1] == atom("_NET_WM_STATE_MAXIMIZED_VERT") || (Atom)l[1] == atom("_NET_WM_STATE_MAXIMIZED_HORZ") ? "maximized" : XGetAtomName(manager, (Atom)l[1]));
        if (e.xclient.message_type == atom("WM_CHANGE_STATE")) g_string_append_printf(all, "%sput away", sep);
    }
    return all->str;
}

static void asks(const char *what, const char *name) {
    const char *got = asked();
    gboolean ok = strcmp(got, what) == 0;
    if (!ok) fprintf(stderr, "      asked \"%s\"\n      not   \"%s\"\n", got, what);
    check(ok, name);
}

static void set(const char *setting, const char *to) { g_object_set(gtk_settings_get_default(), setting, to, NULL); }

/* Where a point of a view is on the screen. */
static void on_screen(uint64_t id, float x, float y, int *sx, int *sy) {
    Window root, child;
    int wx, wy;
    unsigned mask;
    point_at(id, x, y);
    XQueryPointer(screen, DefaultRootWindow(screen), &root, &child, sx, sy, &wx, &wy, &mask);
}

static void bars(void) {
    begin();
    create(1, 0, 0, BN_KIND_VIEW, 0); place(1, 0, 0, 400, 40); wants(1, BN_WINDOW_DRAG);
    create(2, 1, 0, BN_KIND_VIEW, 0); place(2, 300, 5, 50, 30); wants(2, BN_WANTS_PRESS);
    create(3, 1, 2, BN_KIND_TEXT, 0); place(3, 10, 10, 100, 20);
    end();
    rest();
    asked();
    point_at(3, 20, 10); button(1, TRUE); drain(50);
    asks("", "a press on a title bar does not move the window yet");
    point_at(3, 24, 10);
    asks("", "nor does a hand that trembles");
    point_at(3, 60, 20);
    asks("move 8", "a drag does, also one that begins on a text in it");
    button(1, FALSE); asked();
    point_at(3, 20, 10); button(1, TRUE); drain(50); point_at(3, 60, 20); drain(50); button(1, FALSE); asked();
    point_at(3, 20, 10); button(1, TRUE); drain(20);
    asks("", "whoever takes it up again at once has not clicked twice");
    button(1, FALSE); rest(); asked();
    point_at(2, 10, 10); button(1, TRUE); point_at(2, 40, 20); button(1, FALSE);
    expect("2 press 1", "what can be pressed in it is pressed");
    asks("", "and does not move the window");
    rest();
    set("gtk-titlebar-double-click", "toggle-maximize");
    point_at(1, 200, 20); click(1); drain(50); click(1);
    asks("set maximized", "two clicks make it large");
    rest();
    set("gtk-titlebar-double-click", "minimize"); click(1); drain(50); click(1);
    asks("put away", "or put it away, if the desktop says so");
    rest();
    set("gtk-titlebar-double-click", "none"); click(1); drain(50); click(1);
    asks("", "or do nothing");
    rest();
    set("gtk-titlebar-double-click", "menu"); click(1); drain(50); click(1);
    int x, y;
    on_screen(1, 200, 20, &x, &y);
    char *menu = g_strdup_printf("menu %d %d", x, y);
    asks(menu, "or open the menu of the window");
    rest();
    set("gtk-titlebar-right-click", "menu"); click(3);
    asks(menu, "which the secondary button does by itself");
    g_free(menu);
    begin(); wants(1, BN_WINDOW_DRAG | BN_WANTS_CONTEXT); end();
    click(3);
    expect("1 context 200 20", "unless the app has a menu of its own there");
    asks("", "and then only that");
    gtk_settings_reset_property(gtk_settings_get_default(), "gtk-titlebar-double-click");
    gtk_settings_reset_property(gtk_settings_get_default(), "gtk-titlebar-right-click");
    begin(); remove_it(1); end();
}

/* A search field in a title bar is as common as a button there. */
static void inside_a_bar(void) {
    static const char *const what[] = {"a field", "a field of several lines", "a switch", "the bar of a list", "a text that can be selected"};
    begin();
    create(1, 0, 0, BN_KIND_VIEW, 0); place(1, 0, 0, 500, 160); wants(1, BN_WINDOW_DRAG);
    create(2, 1, 0, BN_KIND_INPUT, 0); place(2, 10, 5, 80, 50); field(2, FALSE, "some words"); wants(2, BN_FOCUSABLE);
    create(3, 1, 2, BN_KIND_INPUT, 0); place(3, 100, 5, 80, 50); field(3, TRUE, "some words"); wants(3, BN_FOCUSABLE);
    create(4, 1, 3, BN_KIND_CONTROL, 0); place(4, 190, 5, 80, 50); tell(BN_OP_CONTENT); u64(4); u32(29); u8(BN_SWITCH); f64(0); f64(0); f64(1); str("");
    create(5, 1, 4, BN_KIND_SCROLL, 0); place(5, 280, 5, 80, 150); scroller(5, 0, 1, 1, 80, 900);
    create(6, 1, 5, BN_KIND_TEXT, 0); place(6, 370, 5, 80, 50); letters(6, 0, TRUE, "some words");
    end();
    gtk_scrolled_window_set_overlay_scrolling(GTK_SCROLLED_WINDOW(view(5)->inner), FALSE);
    rest();
    asked();
    for (uint64_t id = 2; id < 7; id++) {
        float x = id == 5 ? 77 : 20;
        point_at(id, x, 12); click(1); drain(50); click(1);
        rest();
        button(1, TRUE); drain(50); point_at(id, x - 15, 30); drain(50); button(1, FALSE);
        rest();
        char *name = g_strdup_printf("%s in a title bar has its presses for itself", what[id - 2]);
        asks("", name);
        g_free(name);
    }
    point_at(5, 20, 12); button(1, TRUE); drain(50); point_at(5, 40, 30);
    asks("move 8", "and what scrolls there is part of the bar");
    button(1, FALSE); rest();
    asked();
    /* The app may take the bar away or make something else of it while it is held. */
    point_at(1, 450, 20); button(1, TRUE); drain(50);
    begin(); wants(1, 0); end();
    point_at(1, 480, 40); drain(50); button(1, FALSE); rest();
    begin(); wants(1, BN_WINDOW_DRAG); end();
    point_at(1, 450, 20); button(1, TRUE); drain(50);
    begin(); remove_it(1); end();
    x_move(screen, -1, 300, 300, 0); XSync(screen, False); drain(50);
    button(1, FALSE);
    asks("", "a bar that goes while it is held takes nothing along");
}

static void edges(void) {
    static const struct { uint32_t edges; const char *way, *cursor; } all[] = {
        {BN_RESIZE_TOP | BN_RESIZE_LEFT, "size 0", "nw-resize"}, {BN_RESIZE_TOP, "size 1", "n-resize"}, {BN_RESIZE_TOP | BN_RESIZE_RIGHT, "size 2", "ne-resize"},
        {BN_RESIZE_RIGHT, "size 3", "e-resize"}, {BN_RESIZE_BOTTOM | BN_RESIZE_RIGHT, "size 4", "se-resize"}, {BN_RESIZE_BOTTOM, "size 5", "s-resize"},
        {BN_RESIZE_BOTTOM | BN_RESIZE_LEFT, "size 6", "sw-resize"}, {BN_RESIZE_LEFT, "size 7", "w-resize"}};
    begin();
    for (uint64_t i = 0; i < 8; i++) { create(1 + i, 0, i, BN_KIND_VIEW, 0); place(1 + i, 10, 10 + (float)i * 30, 20, 20); wants(1 + i, all[i].edges); }
    end();
    rest();
    asked();
    gboolean fine = TRUE;
    for (uint64_t i = 0; i < 8; i++) {
        point_at(1 + i, 10, 10); button(1, TRUE);
        const char *got = asked();
        GdkCursor *c = gtk_widget_get_cursor(GTK_WIDGET(view(1 + i)));
        gboolean ok = !strcmp(got, all[i].way) && c && !strcmp(gdk_cursor_get_name(c), all[i].cursor);
        if (!ok) fprintf(stderr, "      asked \"%s\" not \"%s\", shows %s\n", got, all[i].way, c ? gdk_cursor_get_name(c) : "nothing");
        fine = fine && ok;
        button(1, FALSE); rest(); asked();
    }
    check(fine, "each edge and corner sizes the window its way and shows its cursor");
    begin(); wants(1, 0); tell(BN_OP_LOOK); u64(2); u32(1024); u8(BN_CURSOR_GRAB); end();
    check(!gtk_widget_get_cursor(GTK_WIDGET(view(1))) && !strcmp(gdk_cursor_get_name(gtk_widget_get_cursor(GTK_WIDGET(view(2)))), "grab"), "one that is none any more has no cursor, and the app's own comes first");
    point_at(1, 10, 10); button(1, TRUE);
    asks("", "nor does it size anything");
    button(1, FALSE);
    gtk_window_set_resizable(GTK_WINDOW(bn_window), FALSE);
    rest(); asked();
    point_at(3, 10, 10); button(1, TRUE); button(1, FALSE);
    asks("", "a window of a fixed size stays as it is");
    gtk_window_set_resizable(GTK_WINDOW(bn_window), TRUE);
    begin(); for (uint64_t i = 0; i < 8; i++) remove_it(1 + i); end();
}

/* ---- with a window manager ---- */

typedef struct { double w, h; uint32_t state; } Told;
static Told told;
static gboolean unseen; /* what it was told of the background */
static int updates;

/* An app whose only view fills the window. */
static uint32_t answer(size_t n) {
    Got g = got(n);
    if (g.kind == BN_EV_ENV) {
        told = (Told){g.a, g.b, g.mods & (BN_ENV_MAXIMIZED | BN_ENV_FULLSCREEN | BN_ENV_MINIMIZED | BN_ENV_BARE)};
        begin(); place(1, 0, 0, (float)g.a, (float)g.b); end();
        updates++;
    }
    if (g.kind == BN_EV_FACTS && strstr(g.text, "background\x1f")) unseen = strstr(g.text, "background\x1f" "1") != NULL;
    return g.kind;
}
static uint32_t answer_all(void *app) { (void)app; while (answer(bn_next(0))) {} return 0; }
static void live(double ms) { double from = bn_now(); while (bn_now() - from < ms) answer(bn_wait(20, answer_all, NULL)); }
static uint32_t answer_and_end(void *app) { answer_all(app); return 1; }

static int frames, late;

static void on_painted(GdkFrameClock *c, gpointer data) {
    (void)c, (void)data;
    BnView *v = view(1);
    if (!v) return;
    frames++;
    if ((int)v->frame.w != gtk_widget_get_width(GTK_WIDGET(bn_stage)) || (int)v->frame.h != gtk_widget_get_height(GTK_WIDGET(bn_stage))) late++;
}

static gboolean manage(GSubprocess **wm) {
    Display *d = XOpenDisplay(NULL);
    *wm = g_subprocess_new(G_SUBPROCESS_FLAGS_STDERR_SILENCE | G_SUBPROCESS_FLAGS_STDOUT_SILENCE, NULL, "openbox", "--sm-disable", NULL);
    gboolean there = FALSE;
    for (int i = 0; d && *wm && i < 200 && !there; i++) {
        Atom type;
        int format;
        unsigned long n = 0, left;
        unsigned char *data = NULL;
        XGetWindowProperty(d, DefaultRootWindow(d), XInternAtom(d, "_NET_SUPPORTING_WM_CHECK", False), 0, 1, False, XA_WINDOW, &type, &format, &n, &left, &data);
        if (data) XFree(data);
        there = n == 1;
        g_usleep(50000);
    }
    if (d) XCloseDisplay(d);
    return there;
}

static void place_of_window(int *x, int *y) {
    Window child;
    XTranslateCoordinates(screen, x_window, DefaultRootWindow(screen), 0, 0, x, y, &child);
}

static void command(uint8_t op) { begin(); tell(op); end(); live(500); }
static void state_is(gboolean ok, const char *name) {
    if (!ok) fprintf(stderr, "      told %g by %g, state %x\n", told.w, told.h, told.state);
    check(ok, name);
}

static void states(void) {
    state_is(told.w == 500 && told.h == 400 && !told.state, "a window opens at the size it was given");
    begin(); tell(BN_OP_RESIZE); f32(620); f32(440); end(); live(500);
    state_is(told.w == 620 && told.h == 440, "the app asks for another one and is told that it has it");
    command(BN_OP_MAXIMIZE);
    double large = told.w;
    state_is(told.state == BN_ENV_MAXIMIZED && large > 900, "it is made as large as the screen and says so");
    command(BN_OP_RESTORE);
    state_is(!told.state && told.w == 620 && told.h == 440, "and gets back the size it had");
    command(BN_OP_MAXIMIZE); command(BN_OP_MAXIMIZE);
    state_is(!told.state && told.w == 620, "asked twice it is as before");
    begin(); tell(BN_OP_FULLSCREEN); u8(1); end(); live(500);
    state_is(told.state == BN_ENV_FULLSCREEN && told.w >= large && told.h > 700, "it fills the screen");
    begin(); tell(BN_OP_FULLSCREEN); u8(0); end(); live(500);
    state_is(!told.state && told.w == 620 && told.h == 440, "until it is told not to");
    command(BN_OP_MAXIMIZE);
    begin(); tell(BN_OP_FULLSCREEN); u8(1); end(); live(500);
    command(BN_OP_RESTORE);
    state_is(!told.state && told.w == 620 && told.h == 440, "one step takes it back from both");
    command(BN_OP_MINIMIZE);
    state_is(told.state == BN_ENV_MINIMIZED, "it is put away and says so");
    check(unseen, "and that it is in the background");
    command(BN_OP_RESTORE);
    state_is(!told.state && told.w == 620, "and comes back");
    check(!unseen, "to where it is seen");
    begin(); tell(BN_OP_RESIZE); f32(1); f32(1); end(); live(500);
    state_is(told.w >= 1 && told.h >= 1 && told.w < 200, "too small a size gives the smallest there is");
    begin(); tell(BN_OP_RESIZE); f32(500); f32(400); end(); live(500);
}

static void options(uint8_t flags, float w, float h) { begin(); tell(BN_OP_WINDOW); u8(flags); f32(w); f32(h); end(); live(500); }
static void ask_for(float w, float h) { begin(); tell(BN_OP_RESIZE); f32(w); f32(h); end(); live(500); }

/* What the window has around it, and how small it gets. */
static void around(void) {
    options(BN_WINDOW_RESIZABLE, 300, 250);
    state_is(told.state == BN_ENV_BARE && told.w == 500 && told.h == 400, "a window without a frame says so and keeps its size");
    ask_for(100, 100);
    state_is(told.w == 300 && told.h == 250, "it gets no smaller than the app wants");
    options(BN_WINDOW_FRAMED | BN_WINDOW_RESIZABLE, 0, 0);
    state_is(!told.state, "the frame comes back");
    ask_for(200, 150);
    state_is(told.w == 200 && told.h == 150, "and it may be small again");
    options(BN_WINDOW_FRAMED, 0, 0);
    gboolean kept = told.w == 200 && told.h == 150 && !gtk_window_get_resizable(GTK_WINDOW(bn_window));
    ask_for(500, 400);
    state_is(kept && told.w == 500 && told.h == 400, "one that the user cannot size keeps its size, but the app can change it");
    options(BN_WINDOW_FRAMED | BN_WINDOW_RESIZABLE | BN_WINDOW_TRANSPARENT, 0, 0);
    /* The window alone, without what is in it. */
    begin(); tell(BN_OP_LOOK); u64(1); u32(0); end(); live(100);
    GdkPaintable *all = gtk_widget_paintable_new(bn_window);
    GtkSnapshot *snap = gtk_snapshot_new();
    gdk_paintable_snapshot(all, snap, 500, 400);
    GskRenderNode *node = gtk_snapshot_free_to_node(snap);
    uint32_t dot = 0;
    if (node) {
        GdkTexture *t = gsk_renderer_render_texture(gtk_native_get_renderer(GTK_NATIVE(bn_window)), node, &GRAPHENE_RECT_INIT(250, 200, 1, 1));
        gdk_texture_download(t, (guchar *)&dot, 4);
        g_object_unref(t);
        gsk_render_node_unref(node);
    }
    g_object_unref(all);
    check(dot >> 24 == 0, "a transparent window paints nothing where the app does not");
    options(BN_WINDOW_FRAMED | BN_WINDOW_RESIZABLE, 0, 0);
}

static void by_hand(void) {
    int x, y, to_x, to_y;
    begin();
    create(2, 1, 0, BN_KIND_VIEW, 0); place(2, 0, 0, 300, 40); wants(2, BN_WINDOW_DRAG);
    create(3, 1, 2, BN_KIND_VIEW, 0); place(3, 470, 370, 20, 20); wants(3, BN_RESIZE_RIGHT | BN_RESIZE_BOTTOM);
    end();
    live(500);
    point_at(2, 100, 20); click(1); live(50); click(1); live(600);
    check(told.state == BN_ENV_MAXIMIZED, "two clicks on the app's title bar make the window large");
    point_at(2, 100, 20); click(1); live(50); click(1); live(600);
    check(!told.state && told.w == 500, "and two more small again");
    live(500);
    place_of_window(&x, &y);
    int sx, sy;
    on_screen(2, 100, 20, &sx, &sy);
    button(1, TRUE); live(50);
    for (int i = 1; i <= 10; i++) { x_move(screen, -1, sx + i * 6, sy + i * 4, 0); XSync(screen, False); live(20); }
    button(1, FALSE); live(300);
    place_of_window(&to_x, &to_y);
    if (to_x - x != 60 || to_y - y != 40) fprintf(stderr, "      went %d %d\n", to_x - x, to_y - y);
    check(to_x - x == 60 && to_y - y == 40, "a drag there takes the window along");
    /* The end of that drag is not heard here, and the next press counts all the same. */
    begin(); wants(2, BN_WANTS_PRESS); end();
    point_at(2, 50, 20); click(1);
    expect("2 press 1", "after which presses arrive as before");
    /* The corner stays where it is in the window, so the point of the screen is taken first. */
    on_screen(3, 10, 10, &sx, &sy);
    frames = late = updates = 0;
    button(1, TRUE); live(50);
    for (int i = 1; i <= 30; i++) { x_move(screen, -1, sx + i * 5, sy + i * 3, 0); XSync(screen, False); live(20); }
    button(1, FALSE); live(300);
    if (told.w != 650 || told.h != 490) fprintf(stderr, "      told %g %g\n", told.w, told.h);
    check(told.w == 650 && told.h == 490, "a drag at a corner that the app draws sizes the window");
    fprintf(stderr, "      %d sizes, %d frames, %d of them behind\n", updates, frames, late);
    check(updates > 5 && frames >= updates && late == 0, "each frame on the way shows the content at the size the window has");
}

static int managed(void) {
    GSubprocess *wm = NULL;
    if (!manage(&wm)) { fprintf(stderr, "Openbox is needed\n"); return 2; }
    if (!bn_open((const uint8_t *)"Window", 6, 500, 400)) return 2;
    begin(); create(1, 0, 0, BN_KIND_VIEW, 0); end();
    g_signal_connect(gtk_widget_get_frame_clock(bn_window), "after-paint", G_CALLBACK(on_painted), NULL);
    live(500);
    if (!has_input()) return 2;
    states();
    around();
    by_hand();
    /* A window that closes while it is being laid out. */
    begin(); tell(BN_OP_RESIZE); f32(700); f32(500); end();
    double from = bn_now();
    while (told.w != 700 && bn_now() - from < 3000) bn_wait(1000, answer_and_end, NULL);
    bn_close();
    check(told.w == 700 && !bn_next(0), "an app may end while it answers a new size");
    g_subprocess_force_exit(wm);
    g_object_unref(wm);
    return 0;
}

/* ---- inside of the window ---- */

static gboolean in_field(uint64_t id) { GtkWidget *f = gtk_window_get_focus(GTK_WINDOW(bn_window)); return f && bn_owner(f) == view(id); }

static void beside_a_field(void) {
    begin();
    create(1, 0, 0, BN_KIND_VIEW, 0); place(1, 0, 0, 500, 400);
    create(2, 1, 0, BN_KIND_INPUT, 0); place(2, 10, 10, 200, 30); field(2, FALSE, "some words"); wants(2, BN_FOCUSABLE | BN_WANTS_FOCUS);
    create(3, 1, 2, BN_KIND_VIEW, 0); place(3, 10, 50, 100, 30); wants(3, BN_WANTS_PRESS);
    create(4, 1, 3, BN_KIND_VIEW, 0); place(4, 10, 90, 100, 30); wants(4, BN_WANTS_PRESS | BN_FOCUSABLE);
    create(5, 1, 4, BN_KIND_SCROLL, 0); place(5, 300, 10, 100, 100); scroller(5, 0, 1, 1, 100, 900);
    create(6, 1, 5, BN_KIND_VIEW, 0); place(6, 10, 130, 100, 30); wants(6, BN_DISABLED);
    create(7, 0, 1, BN_KIND_VIEW, 1); place(7, 200, 200, 100, 100); wants(7, BN_PASSIVE);
    end();
    drain(100);
    point_at(2, 20, 15); click(1);
    expect("2 ring", "a press in a field begins its editing");
    point_at(3, 20, 15); click(1);
    expect("3 press 1", "a button that does not take the focus leaves it there");
    point_at(6, 20, 15); click(1);
    point_at(7, 20, 15); click(1);
    point_at(1, 400, 300); click(3);
    drain(50);
    check(in_field(2), "so do something disabled, a notice and the secondary button");
    GtkScrolledWindow *s = GTK_SCROLLED_WINDOW(view(5)->inner);
    gtk_scrolled_window_set_overlay_scrolling(s, FALSE);
    drain(100);
    point_at(5, 97, 80); click(1);
    drain(100);
    check(in_field(2) && scrolled(5, TRUE) > 0, "and a press on a scroll bar");
    point_at(1, 400, 300); click(1);
    expect("2 blur", "a press on an empty place ends it");
    type(GDK_KEY_a, 0);
    expect("1 key a", "after which keys go to the page");
    point_at(2, 20, 15); click(1); point_at(5, 50, 50); click(1);
    expect("2 ring, 2 blur", "a list is an empty place as well");
    point_at(2, 20, 15); click(1); point_at(4, 20, 15); click(1);
    expect("2 ring, 2 blur, 4 press 1", "and a button that takes the focus has it");
    type(XF86XK_Back, 0);
    expect("4 key BrowserBack", "the key that goes back is one for the app");
    begin(); remove_it(1); remove_it(7); end();
    drain(0);
}

/* A card that can be dragged with a field in it. */
static void inside_a_card(void) {
    begin();
    create(1, 0, 0, BN_KIND_VIEW, 0); place(1, 0, 0, 500, 200); wants(1, BN_WANTS_POINTER);
    create(2, 1, 0, BN_KIND_INPUT, 0); place(2, 10, 10, 200, 60); field(2, TRUE, "some words"); wants(2, BN_FOCUSABLE | BN_WANTS_SELECT);
    end();
    rest();
    point_at(2, 4, 12); button(1, TRUE); drain(50); point_at(2, 60, 14); drain(50); point_at(2, 150, 14); button(1, FALSE);
    drain(200);
    GtkTextBuffer *b = gtk_text_view_get_buffer(GTK_TEXT_VIEW(view(2)->edit));
    GtkTextIter from, to;
    check(gtk_text_buffer_get_selection_bounds(b, &from, &to) && gtk_text_iter_get_offset(&to) == 10, "a drag in a field of several lines selects there");
    point_at(1, 300, 100); button(1, TRUE); spin(50); point_at(1, 340, 100); spin(50); button(1, FALSE);
    expect("1 down 0 1, 1 move, 1 up", "and beside it drags what is around the field");
    begin(); remove_it(1); end();
    drain(0);
}

/* The last selection, beside the clipboard. */
static void selections(void) {
    begin();
    create(1, 0, 0, BN_KIND_VIEW, 0); wants(1, BN_WANTS_POINTER | BN_WANTS_TEXT | BN_FOCUSABLE);
    create(2, 0, 1, BN_KIND_INPUT, 0); place(2, 10, 200, 200, 30); field(2, FALSE, "field"); wants(2, BN_FOCUSABLE);
    tell(BN_OP_COPY); str("copied"); tell(BN_OP_COPY_SELECTED); str("Gr\xc3\xbc\xc3\x9f\x65");
    tell(BN_OP_PASTE_SELECTED); u64(1);
    end();
    expect("1 pasted Gr\xc3\xbc\xc3\x9f\x65", "what is selected in a drawn text can be pasted in another");
    begin(); tell(BN_OP_PASTE); u64(1); end();
    expect("1 pasted copied", "and the clipboard is what it was");
    begin(); tell(BN_OP_FOCUS); u64(2); end();
    rest();
    point_at(2, 190, 15); click(2);
    expect("2 text fieldGr\xc3\xbc\xc3\x9f\x65", "the middle button pastes it in a field of GTK's");
    rest();
    begin(); field(2, FALSE, "elsewhere"); end();
    point_at(2, 20, 15); click(1); click(1);
    drain(100);
    point_at(1, 20, 20); click(2);
    expect("1 down 1 1, 1 up", "a drawn text hears of the middle button");
    begin(); tell(BN_OP_PASTE_SELECTED); u64(1); end();
    expect("1 pasted elsewhere", "and gets what was selected in a field");
    g_object_set(gtk_settings_get_default(), "gtk-enable-primary-paste", FALSE, NULL);
    begin(); tell(BN_OP_PASTE_SELECTED); u64(1); end();
    expect("1 pasted ", "but not on a desktop where the middle button pastes nothing");
    gtk_settings_reset_property(gtk_settings_get_default(), "gtk-enable-primary-paste");
    gdk_clipboard_set_content(gtk_widget_get_primary_clipboard(bn_window), NULL);
    begin(); tell(BN_OP_PASTE_SELECTED); u64(1); end();
    expect("1 pasted ", "or nothing, but always an answer");
    begin(); remove_it(1); remove_it(2); end();
    drain(0);
}

/* What a node is told of when it is typed into. */
static void tells(uint64_t id, uint32_t what, double most) {
    tell(BN_OP_TYPING); u64(id);
    for (int i = 0; i < 8; i++) u8(0);
    u32(0); u32(0); u8(0); u32(what); f64(most);
}

static void put(const char *kind, const char *bytes) {
    GBytes *b = g_bytes_new(bytes, strlen(bytes));
    GdkContentProvider *p = gdk_content_provider_new_for_bytes(kind, b);
    gdk_clipboard_set_content(gtk_widget_get_clipboard(bn_window), p);
    g_object_unref(p);
    g_bytes_unref(b);
}

static void paste_in(uint64_t id) { begin(); tell(BN_OP_PASTE); u64(id); end(); }

/* A text that looks like something, files and pictures, for a drawn text that wants all of it. */
static void looks_and_files(void) {
    begin();
    create(1, 0, 0, BN_KIND_VIEW, 0); wants(1, BN_WANTS_TEXT | BN_FOCUSABLE); tells(1, BN_TELLS_PASTE | BN_HOLDS_PASTE, 3);
    create(2, 0, 1, BN_KIND_VIEW, 0); wants(2, BN_WANTS_TEXT | BN_FOCUSABLE);
    tell(BN_OP_COPY); str("Hi"); str("<b>Hi</b>");
    tell(BN_OP_PASTE); u64(1);
    end();
    expect("1 all h<meta http-equiv=\"content-type\" content=\"text/html; charset=utf-8\"><b>Hi</b>;tHi", "a text is copied with its look, and pasted with it");
    paste_in(2);
    expect("2 pasted Hi", "or without, where only text is asked for");
    begin(); tell(BN_OP_COPY); str("plain"); end();
    paste_in(1);
    expect("1 all tplain", "the next copy has none of it");
    begin(); tells(2, BN_TELLS_PASTE, 0); end();
    paste_in(2);
    expect("2 all tplain, 2 pasted plain", "and one that is told and does not hold it back gets the text as well");
    put("image/png", "four");
    paste_in(1);
    expect("1 all fpicture.png||image/png|4||b", "a picture that is too large is only named");
    begin(); tells(1, BN_TELLS_PASTE | BN_HOLDS_PASTE, 0); end();
    paste_in(1);
    char *got = g_strdup(heard(NULL)), **said = g_strsplit(got, "|", -1), *all = NULL;
    gboolean ok = g_strv_length(said) == 6 && !strcmp(said[0], "1 all fpicture.png") && !strcmp(said[2], "image/png") && !strcmp(said[3], "4") && !strcmp(said[5], "t");
    check(ok && g_file_get_contents(said[1], &all, NULL, NULL) && !strcmp(all, "four"), "another comes as a file for the app");
    if (ok) g_unlink(said[1]);
    char *path = ok ? g_strdup(said[1]) : NULL;
    g_free(all); g_strfreev(said); g_free(got);
    if (path) {
        char *uri = g_strconcat("file://", path, "\r\nhttps://example.com/\r\n", NULL), *want = g_strdup_printf("1 all f%s|%s|image/png|||;lhttps://example.com/", strrchr(path, '/') + 1, path);
        put("text/uri-list", uri);
        paste_in(1);
        expect(want, "files come with their paths, and links as such, also where nothing is any more");
        g_free(want); g_free(uri);
    }
    g_free(path);
    /* Two bytes a letter, with a mark before them, as some programs write it. */
    GBytes *wide = g_bytes_new_static("\xff\xfe<\0i\0>\0\xfc\0", 10);
    GdkContentProvider *p = gdk_content_provider_new_for_bytes("text/html", wide);
    gdk_clipboard_set_content(gtk_widget_get_clipboard(bn_window), p);
    paste_in(1);
    expect("1 all h<i>\xc3\xbc", "HTML in two bytes a letter is read");
    g_object_unref(p);
    g_bytes_unref(wide);
    gdk_clipboard_set_content(gtk_widget_get_clipboard(bn_window), NULL);
    paste_in(1);
    expect("1 all ", "there is an answer also where there is nothing");
    put("text/html", "<i>late</i>");
    begin(); tell(BN_OP_PASTE); u64(1); remove_it(1); remove_it(2); end();
    expect("", "and none for a node that is gone");
}

/* The letters on the keys, as `setxkbmap` names them. */
static void layout(const char *name) {
    GSubprocess *p = g_subprocess_new(G_SUBPROCESS_FLAGS_STDERR_SILENCE, NULL, "setxkbmap", name, NULL);
    if (p) g_subprocess_wait(p, NULL, NULL);
    g_clear_object(&p);
    drain(200);
}

static void other_letters(void) {
    begin(); create(1, 0, 0, BN_KIND_INPUT, 0); field(1, FALSE, ""); wants(1, BN_FOCUSABLE); tell(BN_OP_FOCUS); u64(1); end();
    drain(100);
    unsigned w = XKeysymToKeycode(screen, GDK_KEY_w), ctrl = XKeysymToKeycode(screen, GDK_KEY_Control_L);
    static const char *const layouts[] = {"ru", "ru,us", "gr"};
    for (size_t i = 0; i < G_N_ELEMENTS(layouts); i++) {
        layout(layouts[i]);
        x_key(screen, ctrl, 1, 0); x_key(screen, w, 1, 0); x_key(screen, w, 0, 0); x_key(screen, ctrl, 0, 0);
        XSync(screen, False);
        expect("1 key ctrl-Control, 1 key ctrl-w", "the key with W on it closes the window whatever letters are on it");
    }
    layout("us");
    begin(); remove_it(1); end();
    drain(0);
}

static void plain_text(uint64_t id, const char *t) {
    tell(BN_OP_CONTENT); u64(id); u32(11 + 8 + (uint32_t)strlen(t) + 29);
    u8(0); u32(0); u8(0); u8(0); u32(1);
    str(t); str(""); u32(0xff); f32(0); u16(0); u8(0); f32(0); f32(0); u8(0); u8(0); u32(0); str("");
}
static double told_fonts(void) { double n = -1; for (Got g = next(200); g.kind; g = next(50)) if (g.kind == BN_EV_ENV) n = g.d; return n; }
/* How wide and high the letters are on the screen, and how wide the core is told they are. */
static void letters_now(int *w, int *h, double *measured) {
    shoot();
    int l, r;
    ink(0, 400, 0, 60, &l, &r);
    *w = r - l;
    int top = 60, end = 0;
    for (int y = 0; y < 60; y++) for (int x = 0; x < 400; x++) if (dot_at(x, y) != 0xffffff) { top = MIN(top, y); end = MAX(end, y + 1); }
    *h = end - top;
    double got[3];
    bn_measure(BN_KIND_TEXT, view(2)->content, view(2)->content_len, -1, -1, 1000, got, 3);
    *measured = got[0];
}

/* A font with one letter, a box for an x that is three times as wide as it is high. */
#define WIDE_BOX "AAEAAAAKAIAAAwAgT1MvMkVXSYAAAAEoAAAAYGNtYXAADADLAAABkAAAADRnbHlmTRZ1sAAAAcwAAAAwaGVhZDkQZqwAAACsAAAANmhoZWEOdgtXAAAA5AAAACRobXR4DUgAAAAAAYgAAAAIbG9jYQAYAAwAAAHEAAAABm1heHAABAAGAAABCAAAACBuYW1ldt7AvQAAAfwAAABscG9zdAADAAAAAAJoAAAAIAABAAAAAQAA6Qy27V8PPPUAAwPoAAAAAOdTEYgAAAAA51MRiAAAAAALVAK8AAAAAwACAAAAAAAAAAEAAAMg/zgAAAu4AAAAZAtUAAEAAAAAAAAAAAAAAAAAAAACAAEAAAACAAQAAQAAAAAAAgAAAAAAAAAAAAAAAAAAAAAAAwakAZAABQAEAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAABAAAAAAAAAAAAAAAAPz8/PwAAAHgAeAMgAAAAAAMgAMgAAAAAAAAAAAAAAAAAAAAgAAABkAAAC7gAAAAAAAIAAAADAAAAFAADAAEAAAAUAAQAIAAAAAQABAABAAAAeP//AAAAeP///4kAAQAAAAAAAAAMABgAAAABAAAAAAEsArwAAwAAMREhEQEsArz9RAABAAAAAAtUArwAAwAAMREhEQtUArz9RAAAAAQANgABAAAAAAABAAsAAAABAAAAAAACAAcACwADAAEECQABABYAEgADAAEECQACAA4AKEJuIFdpZGUgQm94UmVndWxhcgBCAG4AIABXAGkAZABlACAAQgBvAHgAUgBlAGcAdQBsAGEAcgADAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"

static void own_font(void) {
    char *path = g_build_filename(g_get_tmp_dir(), "bn-wide-box.ttf", NULL);
    gsize n;
    guchar *data = g_base64_decode(WIDE_BOX, &n);
    g_file_set_contents(path, (const char *)data, (gssize)n, NULL);
    g_free(data);
    begin();
    create(1, 0, 0, BN_KIND_VIEW, 0); place(1, 0, 0, 500, 400); box(1, 0xffffffff, 0, 0, FALSE);
    create(2, 1, 0, BN_KIND_TEXT, 0); place(2, 0, 0, 400, 60);
    tell(BN_OP_CONTENT); u64(2); u32(11 + 8 + 2 + 29 + 11);
    u8(0); u32(0); u8(0); u8(0); u32(1);
    str("xx"); str(""); u32(0xff); f32(20); u16(0); u8(0); f32(0); f32(0); u8(0); u8(0); u32(0); str("Bn Wide Box");
    end();
    double before = told_fonts(), was, now;
    int w, h, w2;
    letters_now(&w, &h, &was);
    begin(); tell(BN_OP_FONT); str(path); end();
    double after = told_fonts();
    letters_now(&w2, &h, &now);
    if (w2 < 110) fprintf(stderr, "      %d points wide, then %d; measured %g, then %g\n", w, w2, was, now);
    check(w < 40 && w2 > 110 && w2 < 125 && now == 120 && h >= 13 && h <= 15, "a text has a font from a file of the app, also one that was there before");
    check(after > MAX(before, 0), "and the app is told to measure again");
    /* What the user typed meanwhile is not lost, nor is the cursor's place. */
    begin(); create(3, 1, 2, BN_KIND_INPUT, 0); place(3, 0, 100, 400, 30); field(3, FALSE, "app"); create(4, 1, 3, BN_KIND_INPUT, 0); place(4, 0, 140, 400, 60); field(4, TRUE, "app"); end();
    probe(BN_EV_TEXT, 3, 0, "typed "); probe(BN_EV_TEXT, 4, 0, "typed ");
    drain(50);
    g_object_set(gtk_settings_get_default(), "gtk-font-name", "Sans 11", NULL);
    char said[2000];
    said[MIN(bn_probe_dump((uint8_t *)said, sizeof said - 1), sizeof said - 1)] = 0;
    if (!strstr(said, "typed app|6") || !strstr(strstr(said, "typed app|6") + 1, "typed app|6")) fprintf(stderr, "%s", said);
    check(strstr(said, "typed app|6") && strstr(strstr(said, "typed app|6") + 1, "typed app|6"), "what was typed stays when a font changes");
    begin(); remove_it(3); remove_it(4); end();
    drain(100);
    begin(); tell(BN_OP_FONT); str("/nowhere.ttf"); tell(BN_OP_FONT); str(g_get_tmp_dir()); tell(BN_OP_FONT); str("/etc/passwd"); tell(BN_OP_FONT); str(path); end();
    check(told_fonts() < 0, "a file without a font changes nothing, nor does one that is there already");
    /* The user installs a font, upon which GTK reads those of the system again. */
    char *dir = g_build_filename(g_get_user_data_dir(), "fonts", NULL), *new = g_build_filename(dir, "bn-another.ttf", NULL);
    g_mkdir_with_parents(dir, 0700);
    g_file_get_contents(path, (char **)&data, &n, NULL);
    /* Fontconfig looks at the time of the folder, in seconds. */
    g_usleep(1100000);
    g_file_set_contents(new, (const char *)data, (gssize)n, NULL);
    g_free(data);
    g_object_set(gtk_settings_get_default(), "gtk-fontconfig-timestamp", 4711u, NULL);
    double again = told_fonts();
    letters_now(&w2, &h, &now);
    check(again > after && w2 > 110 && now == 120, "and it stays when a font is installed on the system");
    g_remove(new);
    g_free(new);
    g_free(dir);
    begin(); remove_it(1); end();
    drain(50);
    g_remove(path);
    g_free(path);
}

static void fonts(void) {
    GtkSettings *s = gtk_settings_get_default();
    g_object_set(s, "gtk-font-name", "Sans 10", NULL);
    begin();
    create(1, 0, 0, BN_KIND_VIEW, 0); place(1, 0, 0, 500, 400); box(1, 0xffffffff, 0, 0, FALSE);
    create(2, 1, 0, BN_KIND_TEXT, 0); place(2, 0, 0, 400, 60); plain_text(2, "The desktop's letters");
    create(3, 1, 2, BN_KIND_INPUT, 0); place(3, 0, 100, 400, 60); field(3, FALSE, "The desktop's letters");
    end();
    double before = told_fonts(), was, now;
    int w, h, w2, h2, l, r, r2;
    letters_now(&w, &h, &was);
    ink(0, 400, 100, 60, &l, &r);
    g_object_set(s, "gtk-font-name", "Sans 20", NULL);
    double after = told_fonts();
    letters_now(&w2, &h2, &now);
    ink(0, 400, 100, 60, &l, &r2);
    if (!(after == before + 1 || before < 0)) fprintf(stderr, "      told %g then %g\n", before, after);
    check(after > 0 && after > before, "the app is told that the desktop's font changed");
    check(w2 > w * 3 / 2 && h2 > h * 3 / 2, "its texts are drawn with the new one at once");
    check(now > was * 1.5 && fabs(now - (double)w2) < 12, "and measured with it");
    if (r2 <= r * 3 / 2) fprintf(stderr, "      field to %d, then %d\n", r, r2);
    check(r2 > r * 3 / 2, "and so is what is in a field");
    static const char *const smooth[] = {"gtk-xft-antialias", "gtk-xft-hinting", "gtk-xft-hintstyle", "gtk-xft-rgba", "gtk-xft-dpi", "gtk-hint-font-metrics"};
    gboolean fine = TRUE;
    for (size_t i = 0; i < G_N_ELEMENTS(smooth); i++) {
        double last = after;
        if (!g_object_class_find_property(G_OBJECT_GET_CLASS(s), smooth[i])) continue;
        if (!strcmp(smooth[i], "gtk-xft-hintstyle")) g_object_set(s, smooth[i], "hintfull", NULL);
        else if (!strcmp(smooth[i], "gtk-xft-rgba")) g_object_set(s, smooth[i], "none", NULL);
        else if (!strcmp(smooth[i], "gtk-xft-dpi")) g_object_set(s, smooth[i], 120 * 1024, NULL);
        else if (!strcmp(smooth[i], "gtk-hint-font-metrics")) g_object_set(s, smooth[i], TRUE, NULL);
        else g_object_set(s, smooth[i], 0, NULL);
        after = told_fonts();
        if (after <= last) { fine = FALSE; fprintf(stderr, "      nothing said of %s\n", smooth[i]); }
        if (!strcmp(smooth[i], "gtk-xft-antialias")) {
            shoot();
            int gray = 0;
            for (int y = 0; y < 60; y++) for (int x = 0; x < 400; x++) gray += dot_at(x, y) != 0xffffff && dot_at(x, y) != 0;
            check(gray == 0, "without smoothing its letters have no gray");
        }
        gtk_settings_reset_property(s, smooth[i]);
        after = MAX(after, told_fonts());
    }
    check(fine, "how letters are smoothed and fitted to the screen is followed as well");
    gtk_settings_reset_property(s, "gtk-font-name");
    begin(); remove_it(1); end();
    drain(50);
}

static void moving(uint64_t id, uint32_t color, int shadow) {
    tell(BN_OP_LOOK); u64(id);
    u32(1u | (shadow ? 16u : 0u) | 64u | 8192u);
    u32(color);
    if (shadow) { u16((uint16_t)shadow); for (int i = 0; i < shadow; i++) { f32(0); f32(0); f32(0); f32(20); u32(0x000000ff); u8(0); } }
    f32(1);
    f32(1000); f32(0); u32(BN_ANIMATE_COLORS | BN_ANIMATE_OPACITY | BN_ANIMATE_SHADOW | BN_ANIMATE_FRAME); f32(0); f32(0); f32(1); f32(1);
}
/* Waits for the next frame and looks at it. */
static uint32_t soon(int x, int y) {
    bn_want_frame();
    while (next(2000).kind != BN_EV_FRAME) {}
    shoot_now();
    return dot_at(x, y);
}
static gboolean is_gray(uint32_t c) { return (c & 0xff) > 0x18 && (c & 0xff) < 0xe8; }

static void looks(void) {
    begin(); create(1, 0, 0, BN_KIND_VIEW, 0); place(1, 0, 0, 500, 400); box(1, 0xffffffff, 0, 0, FALSE); end();
    drain(100);
    begin(); create(2, 1, 0, BN_KIND_VIEW, 0); place(2, 100, 100, 100, 100); moving(2, 0xff0000ff, 0); end();
    check(soon(150, 150) == 0xff0000 && dot_at(101, 101) == 0xff0000, "a view with a transition begins as it is meant to be");
    begin(); place(2, 100, 100, 100, 100); moving(2, 0x0000ffff, 0); end();
    drain(300);
    uint32_t c = soon(150, 150);
    check(c != 0xff0000 && c != 0x0000ff, "and changes over time from then on");
    drain(1100);
    check(soon(150, 150) == 0x0000ff && dot_at(90, 150) == 0xffffff, "until it is there");
    begin(); moving(2, 0x0000ffff, 1); end();
    drain(400);
    c = soon(90, 150);
    if (!is_gray(c)) fprintf(stderr, "      %06x\n", c);
    check(is_gray(c), "a shadow where there was none comes slowly");
    drain(1100);
    check(soon(90, 150) == 0x000000, "until it is all there");
    begin(); moving(2, 0x0000ffff, 0); end();
    drain(400);
    check(is_gray(soon(90, 150)), "and goes slowly");
    drain(1100);
    check(soon(90, 150) == 0xffffff, "until there is none");
    /* One that was hidden has no look on the screen to start from either. */
    begin(); create(3, 1, 2, BN_KIND_VIEW, 0); place(3, 300, 100, 100, 100); tell(BN_OP_LOOK); u64(3); u32(1 | 2048); u32(0x00ff00ff); end();
    drain(100);
    begin(); moving(3, 0xff0000ff, 1); end();
    check(soon(350, 150) == 0xff0000 && dot_at(290, 150) == 0, "one that was hidden shows as it is meant to be, with its shadow");
    begin(); remove_it(1); end();
    drain(0);
}

/* ---- dragged from another program ---- */

/* A link as Firefox and Chromium pass it on. */
static GdkContentProvider *moz_of(const char *text, int times) {
    GString *all = g_string_new(NULL);
    while (times--) g_string_append(all, text);
    gsize n;
    char *wide = g_convert(all->str, (gssize)all->len, "UTF-16LE", "UTF-8", NULL, &n, NULL);
    g_string_free(all, TRUE);
    return gdk_content_provider_new_for_bytes("text/x-moz-url", g_bytes_new_take(wide, n));
}

/* A program that is busy when it is asked for what was dropped. */
static gboolean write_now(gpointer data) {
    g_output_stream_write_all(gdk_content_serializer_get_output_stream(data), "late", 4, NULL, NULL, NULL);
    gdk_content_serializer_return_success(data);
    return G_SOURCE_REMOVE;
}
static void write_late(GdkContentSerializer *s) { g_timeout_add(700, write_now, s); }

/* The other program: a window at the right that lets one drag `kind` out of it. */
static GdkContentProvider *goods(const char *kind) {
    static const char files[] = "file:///tmp/a%20b.txt\r\nfile:///tmp/Gr%C3%BC%C3%9Fe\r\n", link[] = "https://example.org/a?b=1\r\n", site[] = "https://example.org/a?b=1";
    static const char mixed[] = "file:///tmp/one\r\nsftp://host/two\r\n";
    GBytes *moz = NULL;
    gsize n;
    char *wide = g_convert("https://example.org/a?b=1\nTitle", -1, "UTF-16LE", "UTF-8", NULL, &n, NULL);
    moz = g_bytes_new_take(wide, n);
#define OF(mime, text) gdk_content_provider_new_for_bytes(mime, g_bytes_new_static(text, sizeof text - 1))
    if (!strcmp(kind, "files")) return OF("text/uri-list", files);
    if (!strcmp(kind, "mixed")) return OF("text/uri-list", mixed);
    if (!strcmp(kind, "moz")) return gdk_content_provider_new_for_bytes("text/x-moz-url", moz);
    if (!strcmp(kind, "text")) return OF("text/plain;charset=utf-8", "some words");
    if (!strcmp(kind, "firefox")) return gdk_content_provider_new_union((GdkContentProvider *[]){gdk_content_provider_new_for_bytes("text/x-moz-url", moz), OF("text/html", "<a>"), OF("text/plain;charset=utf-8", site)}, 3);
    if (!strcmp(kind, "odd")) return OF("text/uri-list", "file:///tmp/%FF.txt\r\nfile:///tmp/fine\r\nfile:///tmp/a%1Fb\r\n");
    if (!strcmp(kind, "local")) return moz_of("file:///tmp/a%20b.txt\nTitle", 1);
    if (!strcmp(kind, "letters")) return moz_of("https://example.org/\xf0\x9f\x98\x80\xd7\xa9", 1);
    if (!strcmp(kind, "long")) return moz_of("https://example.org/aaaaaaaaaa", 500);
    if (!strcmp(kind, "endless")) return moz_of("https://example.org/aaaaaaaaaa", 3000);
    if (!strcmp(kind, "empty")) return OF("text/plain;charset=utf-8", "");
    if (!strcmp(kind, "slow")) {
        gdk_content_register_serializer(GTK_TYPE_ADJUSTMENT, "text/plain;charset=utf-8", write_late, NULL, NULL);
        return gdk_content_provider_new_typed(GTK_TYPE_ADJUSTMENT, gtk_adjustment_new(0, 0, 0, 0, 0, 0));
    }
    if (!strcmp(kind, "manager")) {
        GFile *f = g_file_new_for_path("/tmp/a b.txt");
        GSList *l = g_slist_prepend(NULL, f);
        return gdk_content_provider_new_typed(GDK_TYPE_FILE_LIST, gdk_file_list_new_from_list(l));
    }
    return gdk_content_provider_new_union((GdkContentProvider *[]){OF("text/uri-list", link), gdk_content_provider_new_for_bytes("text/x-moz-url", moz), OF("text/plain;charset=utf-8", site)}, 3);
}

static GdkContentProvider *on_prepare(GtkDragSource *s, double x, double y, gpointer kind) {
    (void)s, (void)x, (void)y;
    return goods(kind);
}

static int source(char *kind) {
    if (!gtk_init_check()) return 2;
    GtkWidget *w = gtk_window_new(), *l = gtk_label_new("Drag me");
    gtk_window_set_decorated(GTK_WINDOW(w), FALSE);
    gtk_window_set_default_size(GTK_WINDOW(w), 200, 200);
    gtk_window_set_child(GTK_WINDOW(w), l);
    GtkDragSource *s = gtk_drag_source_new();
    gtk_drag_source_set_actions(s, strcmp(kind, "mixed") ? GDK_ACTION_COPY | GDK_ACTION_MOVE : GDK_ACTION_MOVE);
    g_signal_connect(s, "prepare", G_CALLBACK(on_prepare), kind);
    gtk_widget_add_controller(l, GTK_EVENT_CONTROLLER(s));
    gtk_window_present(GTK_WINDOW(w));
G_GNUC_BEGIN_IGNORE_DEPRECATIONS
    Display *d = gdk_x11_display_get_xdisplay(gdk_display_get_default());
    XMoveWindow(d, gdk_x11_surface_get_xid(gtk_native_get_surface(GTK_NATIVE(w))), 700, 100);
G_GNUC_END_IGNORE_DEPRECATIONS
    XSync(d, False);
    for (int i = 0; i < 20; i++) { g_main_context_iteration(NULL, FALSE); g_usleep(10000); }
    puts("ready");
    fflush(stdout);
    for (;;) g_main_context_iteration(NULL, TRUE);
}

static void before_answer(void) {
    spin(200);
    begin(); remove_it(1); create(1, 0, 0, BN_KIND_VIEW, 0); wants(1, BN_WANTS_DROP); end();
}

static void drags(const char *program, const char *kind, const char *what, const char *name) {
    GSubprocess *p = g_subprocess_new(G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_SILENCE, NULL, program, "source", kind, NULL);
    char line[8] = "";
    if (p) g_input_stream_read(g_subprocess_get_stdout_pipe(p), line, 6, NULL, NULL);
    check(!strncmp(line, "ready", 5), "another program runs");
    rest();
    x_move(screen, -1, 800, 200, 0); XSync(screen, False); drain(100);
    button(1, TRUE); drain(50);
    for (int i = 1; i <= 8; i++) { x_move(screen, -1, 800 - i * 10, 200 - i * 2, 0); XSync(screen, False); spin(30); }
    for (int i = 0; i < 6; i++) { point_at(1, 60 + (float)i, 40); spin(40); }
    expect("1 over", "what is dragged over a view is told");
    if (!strcmp(kind, "text")) {
        x_move(screen, -1, 650, 600, 0); XSync(screen, False);
        expect("1 out", "and when it leaves");
        for (int i = 0; i < 6; i++) { point_at(1, 60 + (float)i, 40); spin(40); }
        drain(0);
    }
    button(1, FALSE);
    if (!strcmp(kind, "slow")) { before_answer(); spin(900); }
    expect(what, name);
    if (p) { g_subprocess_force_exit(p); g_subprocess_wait(p, NULL, NULL); g_object_unref(p); }
}

static void drops(const char *program) {
    /* Drags go to windows that a window manager has marked like this. */
    Atom state = XInternAtom(screen, "WM_STATE", False);
    long normal[2] = {NormalState, None};
    XChangeProperty(screen, x_window, state, state, 32, PropModeReplace, (unsigned char *)normal, 2);
    begin(); create(1, 0, 0, BN_KIND_VIEW, 0); wants(1, BN_WANTS_DROP); end();
    drain(100);
    drags(program, "manager", "1 drops fa b.txt|/tmp/a b.txt|text/plain|||", "a file from a program made with GTK arrives as its path");
    drags(program, "files", "1 drops fa b.txt|/tmp/a b.txt|text/plain|||;fGr\xc3\xbc\xc3\x9f\x65|/tmp/Gr\xc3\xbc\xc3\x9f\x65||||", "and so do several from any other file manager");
    drags(program, "mixed", "1 drops fone|/tmp/one||||;lsftp://host/two", "what is on another computer keeps its address, also if it could only be moved");
    drags(program, "link", "1 drops lhttps://example.org/a?b=1", "a link from a browser is its address");
    drags(program, "firefox", "1 drops lhttps://example.org/a?b=1;h<a>", "also from one that offers no list of addresses");
    drags(program, "moz", "1 drops lhttps://example.org/a?b=1", "or nothing but its own kind of link");
    drags(program, "text", "1 drops tsome words", "and a text stays a text");
    drags(program, "odd", "1 drops ffine|/tmp/fine||||;lfile:///tmp/%FF.txt;lfile:///tmp/a%1Fb", "a file whose name is no text keeps its address");
    drags(program, "local", "1 drops fa b.txt|/tmp/a b.txt|text/plain|||", "a browser's link to a file is the file");
    drags(program, "letters", "1 drops lhttps://example.org/\xf0\x9f\x98\x80\xd7\xa9", "an address may hold any letter");
    GString *url = g_string_new("1 drops l");
    for (int i = 0; i < 500; i++) g_string_append(url, "https://example.org/aaaaaaaaaa");
    drags(program, "long", url->str, "and be long");
    g_string_free(url, TRUE);
    drags(program, "endless", "1 out", "one that cannot be read whole is none, and nothing is over the view any more");
    drags(program, "empty", "1 out", "nor is it after a drop of nothing");
    drags(program, "slow", "", "a view that is gone before the other program answers hears nothing");
}

/* Waits for what was offered last. */
static Got last_offer(void) {
    Got g, last = {0};
    double from = bn_now();
    while (bn_now() - from < 5000 && ((g = next(300)).kind || !last.kind)) if (g.kind == BN_EV_OFFER) last = g;
    return last;
}

/* While something is over a view that says what it is, and may be let go if the app agrees. */
static void hovers(const char *program) {
    begin(); place(1, 10, 10, 200, 120); create(2, 0, 1, BN_KIND_INPUT, 0); place(2, 10, 150, 200, 40); field(2, FALSE, ""); wants(2, BN_FOCUSABLE); end();
    GSubprocess *p = g_subprocess_new(G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_SILENCE, NULL, program, "source", "files", NULL);
    char line[8] = "";
    if (p) g_input_stream_read(g_subprocess_get_stdout_pipe(p), line, 6, NULL, NULL);
    rest();
    x_move(screen, -1, 800, 200, 0); XSync(screen, False); drain(100);
    button(1, TRUE); drain(50);
    for (int i = 1; i <= 8; i++) { x_move(screen, -1, 800 - i * 10, 200 - i * 2, 0); XSync(screen, False); spin(30); }
    for (int i = 0; i < 6; i++) { point_at(1, 60 + (float)i, 40); spin(40); }
    Got g = last_offer();
    check(g_str_has_prefix(g.text, "fa b.txt\x1f/tmp/a b.txt\x1ftext/plain\x1f") && fabs(g.a - 65) < 1 && fabs(g.b - 40) < 1, "files are known by name while they are dragged, and where they are");
    begin(); tell(BN_OP_TAKE_DROP); u8(0); end();
    spin(200); button(1, FALSE);
    expect("1 out", "what the app does not take cannot be let go there");
    if (p) { g_subprocess_force_exit(p); g_subprocess_wait(p, NULL, NULL); g_object_unref(p); }
    p = g_subprocess_new(G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_SILENCE, NULL, program, "source", "text", NULL);
    if (p) g_input_stream_read(g_subprocess_get_stdout_pipe(p), line, 6, NULL, NULL);
    rest();
    x_move(screen, -1, 800, 200, 0); XSync(screen, False); drain(100);
    button(1, TRUE); drain(50);
    for (int i = 1; i <= 8; i++) { x_move(screen, -1, 800 - i * 10, 200 - i * 2, 0); XSync(screen, False); spin(30); }
    for (int i = 0; i < 6; i++) { point_at(1, 60 + (float)i, 40); spin(40); }
    g = last_offer();
    check(strstr(g.text, "ktext/plain;charset=utf-8") != NULL, "of a text only its kind is");
    for (int i = 0; i < 6; i++) { point_at(2, 60 + (float)i, 20); spin(40); }
    button(1, FALSE);
    expect("1 out, 2 text some words", "which goes into a field by itself");
    if (p) { g_subprocess_force_exit(p); g_subprocess_wait(p, NULL, NULL); g_object_unref(p); }
    begin(); remove_it(2); end();
}

static void take(uint64_t from, uint64_t to, float to_x, const char *what, const char *name) {
    rest();
    point_at(from, 20, 20); drain(50);
    button(1, TRUE); drain(50);
    for (int i = 1; i <= 8; i++) { point_at(from, 20 + (float)i * 5, 20); spin(30); }
    for (int i = 0; i < 6; i++) { point_at(to, to_x + (float)i, 20); spin(40); }
    button(1, FALSE);
    expect(what, name);
}

/* What the app lets go out of its window can also come back in. */
static void carries(void) {
    begin();
    create(2, 0, 1, BN_KIND_VIEW, 0); place(2, 10, 200, 100, 40);
    tell(BN_OP_CARRY); u64(2); u16(2); str("/tmp/a b.txt"); str("/tmp/c"); str("both");
    create(3, 0, 2, BN_KIND_VIEW, 0); place(3, 150, 200, 100, 40); wants(3, BN_WANTS_PRESS);
    tell(BN_OP_CARRY); u64(3); u16(0); str("https://example.org/");
    create(4, 0, 3, BN_KIND_VIEW, 0); place(4, 300, 200, 100, 40);
    end();
    drain(100);
    take(2, 1, 60, "1 over, 1 drops fa b.txt|/tmp/a b.txt|text/plain|||;fc|/tmp/c||||;tboth, 2 carried", "a view is dragged with its files");
    take(3, 1, 60, "1 over, 1 drops thttps://example.org/, 3 carried", "or with a text, also if it can be pressed");
    take(3, 4, 20, "3 kept", "and hears that nobody took it");
    rest();
    point_at(3, 20, 20); click(1);
    expect("3 press 1", "a press is still a press");
    begin(); tell(BN_OP_CARRY); u64(2); u16(0); str(""); end();
    take(2, 1, 60, "", "until it carries nothing any more");
    /* One so large that no screen has room for its picture. */
    begin(); place(2, 10, 200, 40000, 40000); tell(BN_OP_CARRY); u64(2); u16(0); str("large"); end();
    drain(50);
    take(2, 1, 60, "1 over, 1 drops tlarge, 2 carried", "a view of any size can be dragged");
    /* It goes away on the way. */
    begin(); place(2, 10, 200, 100, 40); end();
    drain(50);
    rest();
    point_at(2, 20, 20); drain(50);
    button(1, TRUE); drain(50);
    for (int i = 1; i <= 8; i++) { point_at(2, 20 + (float)i * 5, 20); spin(30); }
    begin(); remove_it(2); end();
    for (int i = 0; i < 6; i++) { point_at(1, 60 + (float)i, 20); spin(40); }
    button(1, FALSE);
    expect("1 over, 1 drops tlarge", "what was dragged arrives, also when its view is gone by then");
}

/* ---- before GTK starts ---- */

/* GTK has this from 4.18 on. The host looks for it by name, and so finds this one as well. */
static int without_portals;
__attribute__((visibility("default"))) void gtk_disable_portals(void);
void gtk_disable_portals(void) { without_portals++; }

static void portals(void) {
    GTestDBus *own = g_test_dbus_new(G_TEST_DBUS_NONE);
    char *display = g_strdup(g_getenv("DISPLAY")); /* which GLib takes away with the bus */
    g_test_dbus_up(own);
    if (display) g_setenv("DISPLAY", display, TRUE);
    without_portals = 0;
    bn_before_start();
    check(without_portals == 1, "where no portal runs GTK is told not to wait for one");
    GDBusConnection *c = g_bus_get_sync(G_BUS_TYPE_SESSION, NULL, NULL);
    if (c) g_dbus_connection_set_exit_on_close(c, FALSE);
    GVariant *r = c ? g_dbus_connection_call_sync(c, "org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus", "RequestName", g_variant_new("(su)", "org.freedesktop.portal.Desktop", 0), NULL, G_DBUS_CALL_FLAGS_NONE, 1000, NULL, NULL) : NULL;
    bn_before_start();
    check(r && without_portals == 1, "and where one runs GTK asks it");
    g_clear_pointer(&r, g_variant_unref);
    g_clear_object(&c);
    /* Libraries keep the connection, so nobody waits for its end. */
    g_test_dbus_stop(own);
    g_object_unref(own);
    if (display) g_setenv("DISPLAY", display, TRUE);
    g_free(display);
}

static int start(void) {
    g_unsetenv("DBUS_SESSION_BUS_ADDRESS");
    portals();
    char *home = g_dir_make_tmp("bn-start-XXXXXX", NULL), *apps = g_build_filename(home, "flatpak/exports/share/applications", NULL);
    char *entry = g_build_filename(apps, "org.example.Browser.desktop", NULL), *cache = g_build_filename(apps, "mimeinfo.cache", NULL);
    g_mkdir_with_parents(apps, 0700);
    g_file_set_contents(entry, "[Desktop Entry]\nType=Application\nName=Browser\nExec=true %u\nMimeType=x-scheme-handler/bn-check;\n", -1, NULL);
    g_file_set_contents(cache, "[MIME Cache]\nx-scheme-handler/bn-check=org.example.Browser.desktop;\n", -1, NULL);
    g_setenv("XDG_DATA_HOME", home, TRUE);
    g_setenv("XDG_DATA_DIRS", "", TRUE);
    g_unsetenv("GSK_RENDERER");
    bn_nvidia = home;
    gboolean opens = bn_open((const uint8_t *)"Start", 5, 300, 200) != 0;
    if (!opens) return 2;
    begin(); create(1, 0, 0, BN_KIND_VIEW, 0); end();
    drain(200);
    const char *dirs = g_getenv("XDG_DATA_DIRS");
    check(g_str_has_prefix(dirs, home) && g_str_has_suffix(dirs, "/usr/local/share:/usr/share"), "without the folders of a session the usual ones are set");
    GAppInfo *a = g_app_info_get_default_for_uri_scheme("bn-check");
    check(a && !strcmp(g_app_info_get_name(a), "Browser"), "so that a program from Flatpak is found for a link");
    g_clear_object(&a);
    check(!g_strcmp0(g_getenv("GSK_RENDERER"), "ngl"), "with NVIDIA's driver GTK is told to draw with OpenGL");
    fprintf(stderr, "      it draws with %s\n", G_OBJECT_TYPE_NAME(gtk_native_get_renderer(GTK_NATIVE(bn_window))));
    bn_close();
    g_setenv("XDG_DATA_DIRS", "/own", TRUE);
    g_setenv("GSK_RENDERER", "cairo", TRUE);
    bn_before_start();
    check(!strcmp(g_getenv("XDG_DATA_DIRS"), "/own") && !strcmp(g_getenv("GSK_RENDERER"), "cairo"), "what somebody has set stays");
    g_unsetenv("GSK_RENDERER");
    bn_nvidia = "/nowhere";
    bn_before_start();
    check(!g_getenv("GSK_RENDERER"), "and without that driver the choice is GTK's");
    const char *all[] = {entry, cache, apps, "exports/share", "exports", ""};
    for (size_t i = 0; i < G_N_ELEMENTS(all); i++) { char *p = i < 3 ? g_strdup(all[i]) : g_build_filename(home, "flatpak", all[i], NULL); g_remove(p); g_free(p); }
    g_rmdir(home);
    return 0;
}

int main(int argc, char **argv) {
    const char *mode = argc > 1 ? argv[1] : "own";
    out = g_byte_array_new();
    if (!strcmp(mode, "source")) return source(argv[2]);
    g_log_set_writer_func(on_log, NULL, NULL);
    int r = 0;
    if (!strcmp(mode, "managed")) r = managed();
    else if (!strcmp(mode, "start")) r = start();
    else {
        if (!strcmp(mode, "asked") && !stand_in()) return 2;
        if (!bn_open((const uint8_t *)"Window", 6, 500, 400)) { fprintf(stderr, "no display\n"); return 2; }
        begin(); end();
        drain(100);
        if (!has_input()) return 2;
        if (!strcmp(mode, "asked")) { bars(); inside_a_bar(); edges(); }
        else if (!strcmp(mode, "drop")) { drops(argv[0]); hovers(argv[0]); carries(); }
        else { beside_a_field(); inside_a_card(); selections(); looks_and_files(); other_letters(); own_font(); fonts(); looks(); }
        bn_close();
    }
    if (r) return r;
    check(complaints == 0, "GTK had nothing to complain about");
    fprintf(stderr, "%d passed, %d failed\n", passed, failed);
    return failed ? 1 : 0;
}
