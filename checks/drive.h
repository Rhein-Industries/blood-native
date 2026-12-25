/* What the checks of the GTK host have in common: buffers made by hand, the events that come of them, a
 * real mouse and keyboard, and what is on the screen. */
#ifndef BLOOD_NATIVE_DRIVE_H
#define BLOOD_NATIVE_DRIVE_H

#include "../desktop/host/gtk_host.h"
#include <dlfcn.h>
#include <X11/Xatom.h>
#include <gdk/x11/gdkx.h>
#include <glib/gstdio.h>
#include <math.h>
#include <stdio.h>
#pragma GCC diagnostic ignored "-Wunused-function"

static int failed, passed;

static void check(gboolean ok, const char *name) {
    if (ok) passed++; else failed++;
    fprintf(stderr, "%s  %s (%.0f ms)\n", ok ? "ok  " : "FAIL", name, bn_now());
}

/* Complaints of GTK count as failures. GSK complains about views that are too large to draw, which
 * the numbers here ask for. But if one of them fails, nothing that comes after it is drawn either. */
static int complaints;

static GLogWriterOutput on_log(GLogLevelFlags level, const GLogField *fields, gsize n, gpointer data) {
    (void)data;
    const char *domain = NULL, *text = "";
    for (gsize i = 0; i < n; i++) {
        if (strcmp(fields[i].key, "GLIB_DOMAIN") == 0) domain = fields[i].value;
        if (strcmp(fields[i].key, "MESSAGE") == 0) text = fields[i].value;
    }
    if (!(level & (G_LOG_LEVEL_WARNING | G_LOG_LEVEL_CRITICAL | G_LOG_LEVEL_ERROR)) || !domain || (strcmp(domain, "Gsk") == 0 && !strstr(text, "drawing failure"))) return G_LOG_WRITER_HANDLED;
    /* Lines far lower than their letters, which GTK mentions and then shows as asked. */
    if (strstr(text, "reported baselines")) return G_LOG_WRITER_HANDLED;
    /* GTK counts for itself which widgets a button holds down, for the look of its own. It miscounts when the
     * pointer leaves the window or the widget goes away while a button is held, and mends that here. */
    if (strstr(text, "accounting of active state")) return G_LOG_WRITER_HANDLED;
    /* When a text is dropped on a field of one line GTK 4.14 tells screen readers of one that is -1 letters long. */
    if (strstr(text, "gtk_accessible_text_get_contents: assertion 'end >= start'")) return G_LOG_WRITER_HANDLED;
    /* What is typed in a field of several lines can move its scroll bar after the layout of a frame, which then lacks
     * the bar. */
    if (strstr(text, "Trying to snapshot GtkGizmo")) return G_LOG_WRITER_HANDLED;
    if (complaints++ < 200) fprintf(stderr, "      %s: %s\n", domain, text);
    if (g_getenv("BN_TRAP")) G_BREAKPOINT();
    return G_LOG_WRITER_HANDLED;
}

static GByteArray *out;
static void raw(const void *p, guint n) { g_byte_array_append(out, p, n); }
static void u8(uint8_t x) { raw(&x, 1); }
static void u16(uint16_t x) { raw(&x, 2); }
static void u32(uint32_t x) { raw(&x, 4); }
static void u64(uint64_t x) { raw(&x, 8); }
static void f32(float x) { raw(&x, 4); }
static void f64(double x) { raw(&x, 8); }
static void str(const char *s) { u32((uint32_t)strlen(s)); raw(s, (guint)strlen(s)); }

static guint started; /* where the length of the last operation stands, 0 if it is filled in */

/* Fills in how long the last operation is. */
static void ended(void) {
    if (!started) return;
    uint32_t n = out->len - started - 4;
    memcpy(out->data + started, &n, 4);
    started = 0;
}
static void tell(uint8_t code) { ended(); u8(code); started = out->len; u32(0); }
static void begin(void) { g_byte_array_set_size(out, 0); started = 0; u32(BN_WIRE_VERSION); }
/* Applies a copy of exactly `len` bytes, so that the sanitizer sees any read past them. */
static uint32_t send(guint len) {
    uint8_t *p = malloc(len ? len : 1);
    if (len) memcpy(p, out->data, len);
    uint32_t r = bn_apply(p, len);
    free(p);
    return r;
}
static uint32_t end(void) { ended(); u8(BN_OP_END); return send(out->len); }

static int drain(double ms) {
    int n = 0;
    uint8_t head[BN_EVENT_HEAD];
    while (bn_next(n ? 0 : ms)) { bn_read(head, sizeof head); n++; }
    return n;
}

static void create(uint64_t id, uint64_t parent, uint64_t after, uint32_t kind, uint32_t layer) {
    tell(BN_OP_CREATE); u64(id); u64(parent); u64(after); u8((uint8_t)kind); u32(layer); u8(0);
    tell(BN_OP_FRAME); u64(id); f32(10); f32(10); f32(200); f32(120); f32(0); f32(0); f32(0); f32(0);
}
static void wants(uint64_t id, uint32_t w) { tell(BN_OP_WANTS); u64(id); u32(w); }
static void remove_it(uint64_t id) { tell(BN_OP_REMOVE); u64(id); }
static void field_of(uint64_t id, gboolean many, const char *text, float size) {
    tell(BN_OP_CONTENT); u64(id);
    GByteArray *whole = out;
    out = g_byte_array_new();
    u8(0); u8(0); u8((uint8_t)many); u8(0); u32(0); u32(0x888888ff);
    u32(0); f32(size); u16(0); u8(0); f32(0); f32(0); u8(0); u8(0); u32(0); str("");
    str("hint"); str(text);
    GByteArray *part = out;
    out = whole;
    u32(part->len);
    raw(part->data, part->len);
    g_byte_array_unref(part);
}
static void field(uint64_t id, gboolean many, const char *text) { field_of(id, many, text, 0); }

typedef struct { uint8_t kind; uint64_t id; double a, b, c, d; uint32_t mods, code; char text[24000]; } Got;
/* The event of `n` bytes that the host returned last, or one of kind 0. */
static Got got(size_t n) {
    Got g = {0};
    if (!n) return g;
    uint8_t *p = malloc(n);
    bn_read(p, n);
    memcpy(&g.kind, p, 1);
    memcpy(&g.id, p + 1, 8);
    memcpy(&g.a, p + 17, 8);
    memcpy(&g.b, p + 25, 8);
    memcpy(&g.c, p + 33, 8);
    memcpy(&g.d, p + 41, 8);
    memcpy(&g.mods, p + 49, 4);
    memcpy(&g.code, p + 53, 4);
    memcpy(g.text, p + BN_EVENT_HEAD, MIN(n - BN_EVENT_HEAD, sizeof g.text - 1));
    free(p);
    return g;
}
static Got next(double ms) { return got(bn_next(ms)); }
/* The next event of a view. */
static Got next_of(uint64_t id) {
    Got g;
    while ((g = next(0)).kind) if (g.id == id) return g;
    return g;
}
static uint32_t probe(uint32_t what, uint64_t id, double a, const char *t) { return bn_probe(what, id, a, 0, (const uint8_t *)t, strlen(t)); }
static char *views(void) {
    static char text[4096];
    size_t n = bn_probe_dump((uint8_t *)text, sizeof text - 1);
    text[MIN(n, sizeof text - 1)] = 0;
    return text;
}

/* ---- a real mouse and keyboard ---- */

/* The X server makes these up, so GTK takes them for real. The library has no header here. */
static int (*x_move)(Display *, int, int, int, unsigned long);
static int (*x_button)(Display *, unsigned, int, unsigned long);
static int (*x_key)(Display *, unsigned, int, unsigned long);
static Display *screen;
static Window x_window;

static gboolean has_input(void) {
    void *lib = dlopen("libXtst.so.6", RTLD_NOW);
    if (!lib || !GDK_IS_X11_DISPLAY(gdk_display_get_default())) return FALSE;
G_GNUC_BEGIN_IGNORE_DEPRECATIONS
    screen = gdk_x11_display_get_xdisplay(gdk_display_get_default());
    x_window = gdk_x11_surface_get_xid(gtk_native_get_surface(GTK_NATIVE(bn_window)));
G_GNUC_END_IGNORE_DEPRECATIONS
    *(void **)&x_move = dlsym(lib, "XTestFakeMotionEvent");
    *(void **)&x_button = dlsym(lib, "XTestFakeButtonEvent");
    *(void **)&x_key = dlsym(lib, "XTestFakeKeyEvent");
    /* There may be no window manager to do it. */
    XSetInputFocus(screen, x_window, RevertToPointerRoot, CurrentTime);
    drain(100);
    return x_move && x_button && x_key;
}

/* What the views heard since, in words. Waits for `last` or, without one, until all is quiet. The
 * pointer passing over views and the scrolling itself are left out unless `last` names them. */
static const char *heard(const char *last) {
    static GString *all;
    if (!all) all = g_string_new(NULL);
    g_string_truncate(all, 0);
    double from = bn_now();
    char *before = NULL;
    gboolean seen = FALSE;
    while (bn_now() - from < (last ? 5000 : 10000)) {
        Got g = next(seen || !last ? 120 : 200);
        if (!g.kind) { if (seen || !last) break; continue; }
        char *w = NULL, *cut = strchr(g.text, 0x1f);
        uint32_t phase = g.code & 0xff;
        /* The parts of what is dropped or pasted, and of a file what is known. */
        if (g.kind == BN_EV_DROP_FILES || g.kind == BN_EV_DROP || g.kind == BN_EV_PASTED || g.kind == BN_EV_MENU_ITEM) { g_strdelimit(g.text, "\x1f", '|'); g_strdelimit(g.text, "\x1e", ';'); }
        else if (cut) *cut = 0;
        if (g.kind == BN_EV_PRESS) w = g_strdup_printf("press %g", g.a);
        else if (g.kind == BN_EV_POINTER && phase == 0) w = g_strdup_printf("%s %u %g", g.d ? "finger" : "down", g.code >> 8 & 0xff, g.c);
        else if (g.kind == BN_EV_POINTER && phase < 4) w = g_strdup(phase == 1 ? "move" : phase == 2 ? "up" : "cancel");
        else if (g.kind == BN_EV_ACTIVE) w = g_strdup(g.a ? "active" : "idle");
        else if (g.kind == BN_EV_FOCUS) w = g_strdup(!g.a ? "blur" : g.b ? "ring" : "focus");
        else if (g.kind == BN_EV_KEY && g.a) w = g_strdup_printf("%s %s%s", g.c == 4 ? "asks" : "key", g.mods & BN_CTRL ? "ctrl-" : g.mods & BN_SHIFT ? "shift-" : "", g.text);
        else if (g.kind == BN_EV_TEXT) w = g_strdup_printf("text %s", g.text);
        else if (g.kind == BN_EV_KEY_TEXT) w = g_strdup_printf("typed %s", g.text);
        else if (g.kind == BN_EV_WHEEL) w = g_strdup_printf("wheel %g", g.b);
        else if (g.kind == BN_EV_CONTEXT) w = g_strdup_printf("context %g %g", g.a, g.b);
        else if (g.kind == BN_EV_SCROLL && last && strstr(last, "scroll")) w = g_strdup("scroll");
        else if (g.kind == BN_EV_DRAG_OVER) w = g_strdup(g.a ? "over" : "out");
        else if (g.kind == BN_EV_DROP_FILES) w = g_strdup_printf("files %s", g.text);
        else if (g.kind == BN_EV_DROP_TEXT) w = g_strdup_printf("dropped %s", g.text);
        else if (g.kind == BN_EV_CARRIED) w = g_strdup(g.a ? "carried" : "kept");
        else if (g.kind == BN_EV_DROP) w = g_strdup_printf("drops %s", g.text);
        else if (g.kind == BN_EV_PASTED) w = g_strdup_printf("all %s", g.text);
        else if (g.kind == BN_EV_MENU_ITEM) w = g_strdup_printf("item %s", g.text);
        else if (g.kind == BN_EV_COMPOSING) w = g_strdup_printf("composes %s", g.text);
        else if (g.kind == BN_EV_COMPOSE) w = g_strdup_printf("draws %s", g.text);
        else if (g.kind == BN_EV_TYPING) w = g_strdup_printf("types %s", g.text);
        else if (g.kind == BN_EV_SUBMIT) w = g_strdup("submit");
        else if (g.kind == BN_EV_PINCH) w = g_strdup_printf("pinch %u %.2f %.0f", g.code, g.a, g.b);
        else if (g.kind == BN_EV_SCROLLING) w = g_strdup_printf("scrolls %u", g.code);
        else if (g.kind == BN_EV_ZOOMED) w = g_strdup_printf("zoomed %.2f", g.a);
        else if (g.kind == BN_EV_DISMISS) w = g_strdup("dismiss");
        else if (g.kind == BN_EV_PASTE) w = g_strdup_printf("pasted %s", g.text);
        if (!w) continue;
        char *one = g_strdup_printf("%" G_GUINT64_FORMAT " %s", g.id, w);
        if (g_strcmp0(one, before) != 0) g_string_append_printf(all, "%s%s", all->len ? ", " : "", one);
        if (last && !strcmp(one, last)) seen = TRUE;
        g_free(before);
        g_free(w);
        before = one;
    }
    g_free(before);
    return all->str;
}

static void expect(const char *what, const char *name) {
    const char *last = strrchr(what, ',');
    const char *got = heard(*what ? last ? last + 2 : what : NULL);
    if (strcmp(got, what) != 0) fprintf(stderr, "      heard \"%.300s\"\n      not   \"%.300s\"\n", got, what);
    check(strcmp(got, what) == 0, name);
}

/* Moves the pointer to a point of a view. */
static void point_at(uint64_t id, float x, float y) {
    BnView *v = bn_find(id);
    graphene_point_t p;
    double left, top;
    int wx, wy;
    Window child;
    if (!v || !gtk_widget_compute_point(GTK_WIDGET(v), bn_window, &GRAPHENE_POINT_INIT(x, y), &p)) return;
    gtk_native_get_surface_transform(GTK_NATIVE(bn_window), &left, &top);
    XTranslateCoordinates(screen, x_window, DefaultRootWindow(screen), 0, 0, &wx, &wy, &child);
    x_move(screen, -1, wx + (int)lround(left + (double)p.x), wy + (int)lround(top + (double)p.y), 0);
    XSync(screen, False);
}
static void button(unsigned n, gboolean on) { x_button(screen, n, on, 0); XSync(screen, False); }
static void click(unsigned n) { button(n, TRUE); button(n, FALSE); }
static void turn(int by) { for (int i = 0; i < abs(by); i++) click(by > 0 ? 5 : 4); }
static void type(guint key, guint with) {
    unsigned code = XKeysymToKeycode(screen, key), held = with ? XKeysymToKeycode(screen, with) : 0;
    if (held) x_key(screen, held, 1, 0);
    x_key(screen, code, 1, 0);
    x_key(screen, code, 0, 0);
    if (held) x_key(screen, held, 0, 0);
    XSync(screen, False);
}
static void place(uint64_t id, float x, float y, float w, float h) {
    tell(BN_OP_FRAME); u64(id); f32(x); f32(y); f32(w); f32(h); for (int i = 0; i < 4; i++) f32(0);
}

static void scroller(uint64_t id, uint8_t x, uint8_t y, uint8_t bars, float w, float h) {
    tell(BN_OP_CONTENT); u64(id); u32(3); u8(x); u8(y); u8(bars);
    tell(BN_OP_EXTENT); u64(id); f32(w); f32(h);
}
static double scrolled(uint64_t id, gboolean down) {
    GtkScrolledWindow *s = GTK_SCROLLED_WINDOW(bn_find(id)->inner);
    return gtk_adjustment_get_value(down ? gtk_scrolled_window_get_vadjustment(s) : gtk_scrolled_window_get_hadjustment(s));
}
/* Two double clicks in a row must not be taken for four. */
static void rest(void) { drain(0); double from = bn_now(); while (bn_now() - from < 450) drain(50); }

static uint32_t *shot; /* 0xffRRGGBB, line by line */
static int shot_w, shot_h;

/* With BN_PNG each one is written to a file whose name begins like that, to be looked at. */
static void shoot_now(void) {
    shot_w = gtk_widget_get_width(GTK_WIDGET(bn_stage));
    shot_h = gtk_widget_get_height(GTK_WIDGET(bn_stage));
    GdkPaintable *all = gtk_widget_paintable_new(GTK_WIDGET(bn_stage));
    GtkSnapshot *snap = gtk_snapshot_new();
    gdk_paintable_snapshot(all, snap, shot_w, shot_h);
    GskRenderNode *node = gtk_snapshot_free_to_node(snap);
    GdkTexture *t = gsk_renderer_render_texture(gtk_native_get_renderer(GTK_NATIVE(bn_window)), node, &GRAPHENE_RECT_INIT(0, 0, (float)shot_w, (float)shot_h));
    shot = g_renew(uint32_t, shot, (gsize)shot_w * (gsize)shot_h);
    gdk_texture_download(t, (guchar *)shot, (gsize)shot_w * 4);
    static int shots;
    char *path = g_getenv("BN_PNG") ? g_strdup_printf("%s-%d.png", g_getenv("BN_PNG"), ++shots) : NULL;
    if (path) gdk_texture_save_to_png(t, path);
    g_free(path);
    g_object_unref(t);
    gsk_render_node_unref(node);
    g_object_unref(all);
}
static void shoot(void) { drain(120); shoot_now(); }
static uint32_t dot_at(int x, int y) { return x < shot_w && y < shot_h ? shot[y * shot_w + x] & 0xffffff : 0; }
/* The columns between `from` and `to` that hold anything but white, in the lines `y` to `y + h`. */
static void ink(int from, int to, int y, int h, int *left, int *right) {
    *left = to; *right = from;
    for (int x = from; x < to; x++) for (int k = y; k < y + h; k++) if (dot_at(x, k) != 0xffffff) { *left = MIN(*left, x); *right = MAX(*right, x + 1); }
}
static void box(uint64_t id, uint32_t color, float radius, float border, gboolean clip) {
    tell(BN_OP_LOOK); u64(id);
    u32(1u | 4u | 8u | (clip ? 128u : 0u));
    u32(color);
    for (int i = 0; i < 4; i++) f32(radius);
    u8(0); for (int i = 0; i < 4; i++) f32(border); for (int i = 0; i < 4; i++) u32(0xff0000ff);
}
static void letters_of(uint64_t id, uint8_t align, gboolean selectable, const char *t, float size) {
    tell(BN_OP_CONTENT); u64(id);
    u32(11 + 8 + (uint32_t)strlen(t) + 29);
    u8(align); u32(0); u8((uint8_t)selectable); u8(0); u32(1);
    str(t); str(""); u32(0xff); f32(size); u16(0); u8(0); f32(0); f32(0); u8(0); u8(0); u32(0); str("");
}
static void letters(uint64_t id, uint8_t align, gboolean selectable, const char *t) { letters_of(id, align, selectable, t, 14); }

#endif
