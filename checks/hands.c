/* Checks what the GTK host makes of fingers, pens, the buttons at the side and touchpads, how views scroll and zoom, what
 * fields tell and are told, keys that the app gets first, and what is pasted and dropped. The mouse and the
 * keyboard are real ones. The X server here makes up neither fingers nor touchpads, so those come in where the host
 * has read them from GTK's events. checks/host.sh builds and runs it. */
#include "drive.h"
#include <X11/XF86keysym.h>

static double clock_ms;
/* A finger at a point of the window. */
static void touch(int which, int phase, double x, double y) { bn_finger(GINT_TO_POINTER(which), phase, x, y, clock_ms += 10); }
/* Lets time pass and keeps what is told meanwhile. */
static void spin(double ms) { double from = bn_now(); while (bn_now() - from < ms) if (!g_main_context_iteration(NULL, FALSE)) g_usleep(2000); }
static void touching(uint64_t id, float slop, uint8_t ways, uint8_t leaves, gboolean for_good, float long_ms, uint8_t finds) {
    tell(BN_OP_TOUCH); u64(id); for (int i = 0; i < 4; i++) f32(slop); u8((uint8_t)(ways | leaves << 4)); u8((uint8_t)for_good); f32(long_ms); u8(finds);
}
static void give(uint32_t finger, uint64_t to) { begin(); tell(BN_OP_FINGER); u32(finger); u64(to); end(); }
typedef struct { uint8_t by_user, bounce, smooth; float wheel, fling, inset, zoom_min, zoom_max; } How;
static void scrolls(uint64_t id, uint8_t x, uint8_t y, float w, float h, How s) {
    tell(BN_OP_CONTENT); u64(id); u32(6 + 8 + 16 + 8 + 2);
    u8(x); u8(y); u8(1); u8(s.by_user); u8(s.bounce); u8(s.smooth); f32(s.wheel); f32(s.fling); for (int i = 0; i < 4; i++) f32(s.inset); f32(s.zoom_min); f32(s.zoom_max); u8(0); u8(0);
    tell(BN_OP_EXTENT); u64(id); f32(w); f32(h);
}
static const How usual = {1, 0, 0, 0, 0, 0, 1, 1};
typedef struct { uint8_t keyboard, capitals, spelling, on_return, flags; uint32_t caret, selection, tells; double most; } Ways;
static void typing(uint64_t id, Ways t) {
    tell(BN_OP_TYPING); u64(id); u8(t.keyboard); u8(t.capitals); u8(0); u8(t.spelling); u8(0); u8(0); u8(0); u8(t.on_return); u32(t.caret); u32(t.selection); u8(t.flags); u32(t.tells); f64(t.most);
}
static void clear(void) { begin(); for (uint64_t id = 1; id < 20; id++) remove_it(id); end(); drain(20); }
static gboolean about(double a, double b, double far) { if (fabs(a - b) <= far) return TRUE; fprintf(stderr, "      %g, not %g\n", a, b); return FALSE; }

/* ---- fingers ---- */

static void taps(void) {
    begin();
    create(1, 0, 0, BN_KIND_VIEW, 0); place(1, 10, 10, 100, 50); wants(1, BN_WANTS_PRESS | BN_WANTS_ACTIVE | BN_FOCUSABLE | BN_WANTS_FOCUS);
    create(2, 0, 1, BN_KIND_VIEW, 0); place(2, 10, 100, 200, 100); wants(2, BN_WANTS_CONTEXT);
    create(3, 2, 0, BN_KIND_VIEW, 0); place(3, 20, 20, 50, 50); wants(3, BN_WANTS_PRESS | BN_WANTS_ACTIVE);
    create(4, 2, 3, BN_KIND_INPUT, 0); place(4, 100, 20, 80, 30); field(4, FALSE, "text");
    end();
    drain(50);
    touch(1, 0, 30, 30); touch(1, 2, 32, 30);
    expect("1 active, 1 idle, 1 focus, 1 press 1", "a tap presses, and gives the focus");
    touch(1, 0, 30, 30); touch(1, 1, 200, 30); touch(1, 2, 200, 30);
    expect("1 active, 1 idle", "lifted elsewhere it does not");
    touch(1, 0, 40, 130); spin(700); touch(1, 2, 40, 130);
    expect("3 active, 3 idle, 2 context 30 30", "a finger that rests asks for the menu of what is around, and presses nothing then");
    touch(1, 0, 120, 130); spin(700); touch(1, 2, 120, 130);
    expect("", "but not on a field, which has GTK's own");
    begin(); touching(3, 0, 0, 0, FALSE, 400, 0); end();
    touch(1, 0, 40, 130); spin(700); touch(1, 2, 40, 130);
    expect("3 active, 3 idle, 3 press 1", "nor where the core waits for a long press");
    clear();
}

static void shared(void) {
    begin();
    create(1, 0, 0, BN_KIND_SCROLL, 0); place(1, 0, 0, 300, 300); scrolls(1, 0, 1, 300, 2000, usual); wants(1, BN_WANTS_SCROLL_STATE);
    create(2, 1, 0, BN_KIND_VIEW, 0); place(2, 0, 0, 300, 100); wants(2, BN_WANTS_POINTER | BN_WANTS_PRESS | BN_WANTS_ACTIVE); touching(2, 0, BN_WAY_LEFT | BN_WAY_UP, 0, FALSE, 0, 0);
    end();
    drain(50);
    touch(1, 0, 50, 50); touch(1, 2, 50, 50);
    expect("2 finger 0 1, 2 active, 2 up, 2 idle, 2 press 1", "a view that shares its fingers hears of each and is pressed as well");
    touch(1, 0, 50, 50); spin(200);
    expect("2 finger 0 1, 2 active", "in a list a finger looks pressed after a moment");
    touch(1, 1, 50, 70);
    expect("2 move, 2 idle, 1 scrolls 1", "and no longer when it scrolls");
    touch(1, 2, 50, 70); heard(NULL);
    touch(1, 0, 50, 90); touch(1, 1, 50, 60); touch(1, 1, 50, 50);
    expect("2 finger 0 1, 2 move", "a finger that goes a way the core waits for does not scroll");
    check(scrolled(1, TRUE) == 0, "not at all");
    give(1, 0);
    touch(1, 1, 50, 30);
    heard(NULL);
    check(about(scrolled(1, TRUE), 20, 0.5), "until it may, from where it is then");
    touch(1, 3, 0, 0);
    heard(NULL);
    begin(); tell(BN_OP_SCROLL_TO); u64(1); f32(0); f32(0); u8(0); end(); heard(NULL);
    touch(1, 0, 50, 50); spin(200); give(1, 2); touch(1, 1, 20, 50); touch(1, 2, 20, 50);
    expect("2 finger 0 1, 2 active, 2 idle, 2 move, 2 up", "one that the core gives to a view presses nothing, and goes on being told of");
    touch(1, 0, 50, 50); touch(2, 0, 90, 50); touch(2, 1, 95, 50); touch(1, 1, 45, 50); 
    Got a = next_of(2), b = next_of(2), c = next_of(2), d = next_of(2);
    check(a.d == 1 && b.d == 2 && c.d == 2 && d.d == 1 && (d.code >> 16 & 0xff) == BN_POINTS_TOUCH, "each finger has its number");
    touch(1, 3, 0, 0); touch(2, 2, 95, 50); heard(NULL);
    clear();
}

static void for_itself(void) {
    begin();
    create(1, 0, 0, BN_KIND_SCROLL, 0); place(1, 0, 0, 300, 300); scrolls(1, 0, 1, 300, 2000, usual);
    create(2, 1, 0, BN_KIND_VIEW, 0); place(2, 0, 0, 300, 100); wants(2, BN_WANTS_POINTER);
    end();
    drain(50);
    touch(1, 0, 50, 50); touch(1, 1, 50, 10); touch(1, 2, 50, 10);
    expect("2 finger 0 1, 2 move, 2 up", "a view that has its fingers for itself is not scrolled");
    check(scrolled(1, TRUE) == 0, "whichever way they go");
    begin(); touching(2, 0, 0, BN_WAY_UP | BN_WAY_DOWN, TRUE, 0, 0); end();
    touch(1, 0, 50, 90); touch(1, 1, 50, 60); touch(1, 1, 50, 40);
    expect("2 finger 0 1, 2 move, 2 cancel", "unless it leaves those that go this way");
    check(about(scrolled(1, TRUE), 20, 0.5), "which scroll then");
    touch(1, 3, 0, 0); heard(NULL);
    begin(); tell(BN_OP_SCROLL_TO); u64(1); f32(0); f32(0); u8(0); end(); heard(NULL);
    touch(1, 0, 50, 50); touch(1, 1, 90, 50); touch(1, 1, 90, 10); touch(1, 2, 90, 10);
    expect("2 finger 0 1, 2 move, 2 up", "one that went another way first stays");
    clear();
}

static void found(void) {
    begin();
    create(1, 0, 0, BN_KIND_VIEW, 0); place(1, 0, 0, 400, 300); wants(1, BN_WANTS_PRESS);
    create(2, 1, 0, BN_KIND_VIEW, 0); place(2, 100, 100, 20, 20); wants(2, BN_WANTS_PRESS); touching(2, 15, 0, 0, FALSE, 0, 0);
    create(3, 1, 2, BN_KIND_VIEW, 0); place(3, 200, 0, 100, 100); touching(3, 0, 0, 0, FALSE, 0, BN_FINDS_INSIDE); wants(3, BN_WANTS_PRESS);
    create(4, 3, 0, BN_KIND_VIEW, 0); place(4, 10, 10, 20, 20); wants(4, BN_WANTS_PRESS);
    create(5, 1, 3, BN_KIND_VIEW, 0); place(5, 200, 150, 100, 100); touching(5, 0, 0, 0, FALSE, 0, BN_FINDS_ITSELF); wants(5, BN_WANTS_PRESS);
    create(6, 5, 0, BN_KIND_VIEW, 0); place(6, 10, 10, 20, 20); wants(6, BN_WANTS_PRESS);
    end();
    drain(100);
    point_at(1, 90, 90); click(1);
    expect("2 press 1", "a press beside a small button that has room around it is one on it");
    point_at(1, 80, 80); click(1);
    expect("1 press 1", "but not farther away");
    rest();
    point_at(4, 5, 5); click(1); point_at(3, 60, 60); click(1);
    expect("4 press 1, 1 press 1", "a layer lets presses through and keeps those on what is in it");
    rest();
    point_at(6, 5, 5); click(1);
    expect("5 press 1", "and another one keeps them from what is in it");
    begin(); wants(5, BN_NO_POINTER); touching(6, 0, 0, 0, FALSE, 0, BN_FINDS_ALL); end();
    rest();
    point_at(6, 5, 5); click(1); point_at(5, 60, 60); click(1);
    expect("6 press 1, 1 press 1", "something can be pressed inside of what cannot");
    begin(); touching(6, 0, 0, 0, FALSE, 0, 0); end();
    rest();
    point_at(6, 5, 5); click(1);
    expect("1 press 1", "until it no longer says so");
    clear();
}

/* ---- the mouse ---- */

static void buttons(void) {
    begin();
    create(1, 0, 0, BN_KIND_VIEW, 0); place(1, 0, 0, 400, 300); wants(1, BN_WANTS_PRESS | BN_WANTS_ACTIVE | BN_WANTS_CONTEXT);
    create(2, 1, 0, BN_KIND_VIEW, 0); place(2, 0, 0, 100, 100); wants(2, BN_WANTS_POINTER | BN_WANTS_PRESS | BN_WANTS_ACTIVE); touching(2, 0, BN_WAY_LEFT, 0, FALSE, 0, 0);
    end();
    drain(100);
    point_at(2, 50, 50); click(8); click(9);
    expect("2 down 3 1, 2 up, 2 down 4 1, 2 up", "the buttons at the side go to a view that hears of buttons");
    point_at(1, 200, 200); click(8);
    expect("1 down 3 1, 1 up", "or else to the page");
    click(2);
    expect("", "which hears nothing of the middle one");
    point_at(2, 50, 50); button(1, TRUE); spin(50); give(0, 2); point_at(2, 20, 50); button(1, FALSE);
    expect("2 down 0 1, 2 active, 2 idle, 2 move, 2 up", "a mouse that the core gives to a view presses nothing");
    point_at(2, 50, 50); button(1, TRUE); button(3, TRUE); button(1, FALSE); button(3, FALSE);
    heard(NULL);
    point_at(2, 50, 50); button(1, TRUE); spin(100);
    Got g = {0}, down = {0};
    while ((g = next(20)).kind) if (g.kind == BN_EV_POINTER && !(g.code & 0xff)) down = g;
    button(1, FALSE); heard(NULL);
    check(down.code >> 24 == 1 && (down.code >> 16 & 0xff) == BN_POINTS_MOUSE && down.d == 0 && strstr(down.text, "50\x1f" "50") != NULL, "a mouse says so, which buttons are down and where in the window it is");
    begin(); create(3, 1, 2, BN_KIND_INPUT, 0); place(3, 150, 100, 100, 30); field(3, FALSE, "words"); end(); drain(50);
    point_at(3, 20, 15); click(3); spin(400); type(GDK_KEY_Escape, 0); spin(400);
    heard(NULL);
    point_at(2, 50, 50); drain(50); point_at(2, 52, 50);
    while ((g = next(100)).kind) if (g.kind == BN_EV_POINTER) down = g;
    check((down.code & 0xff) == BN_POINTER_HOVER, "a menu of GTK's that took a button leaves none down");
    click(1);
    expect("2 down 0 1, 2 active, 2 up, 2 idle, 2 press 1", "and the next press is one");
    begin(); wants(2, BN_WANTS_WHEEL); end();
    point_at(2, 40, 30); turn(1);
    while ((g = next(100)).kind && g.kind != BN_EV_WHEEL) {}
    check(!strcmp(g.text, "40\x1f" "30\x1f" "40\x1f" "30"), "and so does the wheel");
    clear();
}

/* ---- scrolling ---- */

static void pulled(void) {
    begin();
    create(1, 0, 0, BN_KIND_SCROLL, 0); place(1, 0, 0, 300, 300); scrolls(1, 0, 1, 300, 2000, usual); wants(1, BN_WANTS_SCROLL_STATE | BN_WANTS_SCROLL);
    create(2, 1, 0, BN_KIND_VIEW, 0); place(2, 0, 0, 300, 50);
    end();
    drain(50);
    touch(1, 0, 50, 50); touch(1, 1, 50, 70); touch(1, 1, 50, 170);
    drain(50);
    graphene_point_t p;
    BnView *v = bn_find(1);
    check(v->past_y < -30 && v->past_y > -100 && scrolled(1, TRUE) == 0, "a finger pulls a list past its top, slower than it goes itself");
    check(gtk_widget_compute_point(GTK_WIDGET(bn_find(2)), GTK_WIDGET(bn_stage), &GRAPHENE_POINT_INIT(0, 0), &p) && about((double)p.y, -v->past_y, 1), "and what is in it goes along");
    Got g, last = {0};
    touch(1, 2, 50, 170);
    while ((g = next(100)).kind) if (g.kind == BN_EV_SCROLLING) last = g;
    check(v->past_y == 0 && last.code == BN_SCROLL_REST && last.b == 0, "let go it comes back, and tells when it rests");
    for (int i = 0; i <= 10; i++) touch(1, i ? 1 : 0, 50, 250 - i * 15);
    touch(1, 2, 50, 100);
    double at = scrolled(1, TRUE);
    check(about(at, 135, 0.5), "a list goes along with a finger");
    spin(300);
    check(scrolled(1, TRUE) > at + 100, "and on when that was fast");
    touch(1, 0, 50, 100); at = scrolled(1, TRUE); spin(100);
    check(scrolled(1, TRUE) == at, "until a finger stops it");
    touch(1, 2, 50, 100); heard(NULL);
    begin(); scrolls(1, 0, 1, 300, 2000, (How){1, 2, 0, 0, 0.9f, 0, 1, 1}); tell(BN_OP_SCROLL_TO); u64(1); f32(0); f32(0); u8(0); end();
    touch(1, 0, 50, 50); touch(1, 1, 50, 170); touch(1, 1, 50, 200); 
    check(v->past_y == 0, "one that never bounces stays at its edge");
    touch(1, 3, 0, 0); spin(100);
    for (int i = 0; i <= 10; i++) touch(1, i ? 1 : 0, 50, 250 - i * 15);
    touch(1, 2, 50, 100); at = scrolled(1, TRUE); spin(400);
    check(scrolled(1, TRUE) - at < 25, "and a fling is as short as the app says");
    begin(); scrolls(1, 0, 1, 300, 2000, (How){0, 0, 0, 0, 0, 0, 1, 1}); tell(BN_OP_SCROLL_TO); u64(1); f32(0); f32(100); u8(0); end();
    touch(1, 0, 50, 250); touch(1, 1, 50, 200); touch(1, 1, 50, 100); touch(1, 2, 50, 100);
    point_at(1, 50, 50); turn(1); spin(100);
    check(scrolled(1, TRUE) == 100, "a list that only the app scrolls stays where it is");
    begin(); scrolls(1, 0, 1, 300, 2000, (How){1, 0, 0, 40, 0, 0, 1, 1}); end();
    rest(); turn(2); spin(100);
    check(about(scrolled(1, TRUE), 180, 0.5), "a step of the wheel goes as far as the app says");
    begin(); scrolls(1, 0, 1, 300, 2000, (How){1, 0, 1, 40, 0, 7, 1, 1}); end();
    turn(3); drain(20); at = scrolled(1, TRUE); spin(400);
    check(at < 290 && about(scrolled(1, TRUE), 300, 0.5), "and glides there if it is to");
    check(gtk_widget_get_margin_top(gtk_scrolled_window_get_vscrollbar(GTK_SCROLLED_WINDOW(v->inner))) == 7, "its bars keep away from the edge as far as the app says");
    clear();
}

static void zooms(void) {
    begin();
    create(1, 0, 0, BN_KIND_SCROLL, 0); place(1, 0, 0, 300, 300); scrolls(1, 1, 1, 300, 300, (How){1, 0, 0, 0, 0, 0, 1, 4}); wants(1, BN_WANTS_SCROLL);
    create(2, 1, 0, BN_KIND_VIEW, 0); place(2, 100, 100, 100, 100); wants(2, BN_WANTS_PRESS);
    create(3, 0, 1, BN_KIND_VIEW, 0); place(3, 320, 0, 100, 100); wants(3, BN_WANTS_PINCH);
    end();
    drain(50);
    graphene_rect_t r;
    touch(1, 0, 100, 150); touch(2, 0, 200, 150); touch(1, 1, 50, 150); touch(2, 1, 250, 150);
    drain(100);
    check(about((double)bn_find(1)->zoom, 2, 0.01), "two fingers that go apart make the content larger");
    check(gtk_widget_compute_bounds(GTK_WIDGET(bn_find(2)), GTK_WIDGET(bn_stage), &r) && about((double)r.size.width, 200, 0.5) && about((double)r.origin.x, 50, 1), "around the place between them");
    touch(1, 2, 50, 150); touch(2, 2, 250, 150); heard(NULL);
    point_at(2, 50, 50); click(1);
    expect("2 press 1", "what is in it is pressed where it shows");
    begin(); tell(BN_OP_ZOOM_TO); u64(1); f32(3); f32(10); f32(20); u8(0); end();
    drain(50);
    check(about((double)bn_find(1)->zoom, 3, 0) && about(scrolled(1, FALSE), 10, 0) && about(scrolled(1, TRUE), 20, 0), "the app zooms it, too");
    check(bn_wheel_zooms(150, 150, 0, 1, FALSE) && about((double)bn_find(1)->zoom, 3 / 1.1, 0.01), "and so does the wheel with Ctrl");
    heard(NULL);
    x_key(screen, XKeysymToKeycode(screen, GDK_KEY_Control_L), 1, 0); point_at(3, 50, 50); turn(-1); x_key(screen, XKeysymToKeycode(screen, GDK_KEY_Control_L), 0, 0); XSync(screen, False);
    Got w = {0};
    while (w.kind != BN_EV_WHEEL && (w = next(300)).kind) {}
    check(w.kind == BN_EV_WHEEL && w.id == 3 && w.b == -1 && !strcmp(w.text, "50\x1f" "50\x1f" "370\x1f" "50"), "which goes to a view that asks for pinches, with its place");
    begin(); wants(2, BN_WANTS_WHEEL); tell(BN_OP_ZOOM_TO); u64(1); f32(1); f32(0); f32(0); u8(0); end(); heard(NULL);
    x_key(screen, XKeysymToKeycode(screen, GDK_KEY_Control_L), 1, 0); point_at(2, 50, 50); turn(-1); x_key(screen, XKeysymToKeycode(screen, GDK_KEY_Control_L), 0, 0); XSync(screen, False);
    for (w.kind = 0; w.kind != BN_EV_WHEEL && (w = next(300)).kind;) {}
    check(w.kind == BN_EV_WHEEL && w.id == 2 && w.mods == BN_CTRL && bn_find(1)->zoom == 1, "or to one further in that asks for the wheel, and what is around it does not zoom");
    heard(NULL);
    bn_pad_pinch(BN_PINCH_START, 340, 50, 1, 0); bn_pad_pinch(BN_PINCH_MOVE, 340, 50, 1.5, 10); bn_pad_pinch(BN_PINCH_MOVE, 340, 50, 2, 5); bn_pad_pinch(BN_PINCH_END, 340, 50, 1, 0);
    expect("3 pinch 0 1.00 0, 3 pinch 1 2.00 15, 3 pinch 2 2.00 15", "a pinch on a touchpad comes with how far it turned");
    bn_pad_pinch(BN_PINCH_START, 150, 150, 1, 0); bn_pad_pinch(BN_PINCH_MOVE, 150, 150, 0.01, 0); bn_pad_pinch(BN_PINCH_END, 150, 150, 1, 0);
    check(bn_find(1)->zoom == 1, "and zooms no further than the app allows");
    begin(); tell(BN_OP_ZOOM_TO); u64(1); f32(2); f32(0); f32(0); u8(1); end();
    drain(30); float some = bn_find(1)->zoom; spin(500);
    check(some < 2 && bn_find(1)->zoom == 2, "a zoom can take a moment");
    clear();
}

/* The words "read this" of view 1, where "this" is a link. */
static void linked(gboolean selectable) {
    begin(); create(1, 0, 0, BN_KIND_TEXT, 0); place(1, 10, 10, 200, 30); wants(1, BN_WANTS_PRESS | BN_WANTS_CONTEXT);
    tell(BN_OP_CONTENT); u64(1); u32(11 + 8 + 5 + 29 + 8 + 4 + 3 + 29);
    u8(0); u32(0); u8((uint8_t)selectable); u8(0); u32(2);
    for (int i = 0; i < 2; i++) { str(i ? "this" : "read "); str(i ? "a:b" : ""); u32(0xff); f32(14); u16(0); u8(0); f32(0); f32(0); u8(0); u8(0); u32(0); str(""); }
    end(); drain(50); rest();
    double x = 0;
    for (double at = 0; at < 200; at += 2) if (bn_link_at(bn_find(1), at, 10)) { x = at + 4; break; }
    check(x > 20, "a text knows where its link is");
    point_at(1, 10, 10); click(1);
    expect("1 press 1", selectable ? "also where it can be selected a press beside a link is one on the text" : "a press beside a link is one on the text");
    rest(); point_at(1, (float)x, 10); click(1);
    Got g; int links = 0, presses = 0;
    while ((g = next(150)).kind) { links += g.kind == BN_EV_LINK && !strcmp(g.text, "a:b"); presses += g.kind == BN_EV_PRESS; }
    if (links != 1 || presses) fprintf(stderr, "      %d links, %d presses\n", links, presses);
    check(links == 1 && !presses, "one on the link opens only that");
    rest(); point_at(1, 10, 10); click(3);
    check(strstr(heard(NULL), "1 context") != NULL, "and the other button asks for the menu of the text");
    clear();
}

static int dots_of(uint32_t color) { int n = 0; for (int i = 0; i < shot_w * shot_h; i++) n += (shot[i] & 0xffffff) == color; return n; }

/* A row that is pressed, with words in it that can be selected. */
static void words_in_row(void) {
    begin();
    create(1, 0, 0, BN_KIND_VIEW, 0); place(1, 10, 10, 300, 60); wants(1, BN_WANTS_PRESS | BN_WANTS_ACTIVE);
    create(2, 1, 0, BN_KIND_TEXT, 0); place(2, 20, 10, 200, 30); letters(2, 0, TRUE, "some words to read");
    end();
    drain(50);
    GtkLabel *l = GTK_LABEL(bn_find(2)->inner);
    rest(); point_at(2, 20, 8); shoot(); int black = dots_of(0); click(1);
    expect("1 active, 1 idle, 1 press 1", "a click on words that can be selected presses the row around them");
    shoot(); int then = dots_of(0);
    if (then != black) fprintf(stderr, "      %d dots, %d before\n", then, black);
    check(black > 0 && then == black && gtk_widget_has_focus(GTK_WIDGET(l)), "and shows no caret there, as nobody can write");
    rest(); point_at(2, 20, 8); button(1, TRUE); point_at(2, 23, 9); button(1, FALSE);
    expect("1 active, 1 idle, 1 press 1", "also from a hand that trembles");
    check(!gtk_label_get_selection_bounds(l, NULL, NULL), "which selects nothing");
    rest(); point_at(2, 5, 8); button(1, TRUE); point_at(2, 40, 8); point_at(2, 80, 8); button(1, FALSE);
    expect("1 active, 1 idle", "but not one that selects");
    check(gtk_label_get_selection_bounds(l, NULL, NULL), "as that is what it does");
    rest(); point_at(2, 40, 8); button(1, TRUE); drain(50);
    begin(); letters(2, 0, TRUE, "x"); end();
    point_at(2, 80, 8); drain(50); point_at(2, 120, 20); drain(50); button(1, FALSE); drain(100);
    check(!bn_find(1)->active && !gtk_label_get_selection_bounds(l, NULL, NULL), "selected words that go away while they are dragged do no harm");
    rest(); point_at(2, 20, 8); button(1, TRUE); drain(50);
    begin(); remove_it(2); end(); button(1, FALSE); drain(100);
    check(!bn_find(1)->active, "a row is let go when the words are gone meanwhile");
    rest(); point_at(1, 40, 20); click(1);
    expect("1 active, 1 idle, 1 press 1", "and can be pressed after that");
    begin(); create(2, 1, 0, BN_KIND_TEXT, 0); place(2, 20, 10, 200, 30); letters(2, 0, TRUE, "some words to read"); end(); drain(50);
    touch(1, 0, 60, 30); touch(1, 2, 60, 30);
    expect("1 active, 1 idle, 1 press 1", "a finger presses it as well");
    clear();
}

/* ---- fields ---- */

static void one_field(gboolean many, const char *text, Ways ways) {
    begin(); create(1, 0, 0, BN_KIND_INPUT, 0); place(1, 10, 10, 200, 60); field(1, many, text); wants(1, BN_FOCUSABLE | BN_WANTS_FOCUS); typing(1, ways); tell(BN_OP_FOCUS); u64(1); end();
    heard(NULL);
}
static void insert(const char *t) { begin(); tell(BN_OP_INSERT); u64(1); str(t); end(); }
static void edit(uint8_t what) { begin(); tell(BN_OP_EDIT); u8(what); u64(1); end(); }
static void choose(uint64_t from, uint64_t to) { begin(); tell(BN_OP_SELECT); u64(1); u64(from); u64(to); end(); }
static gboolean shows(const char *t) { if (strstr(views(), t)) return TRUE; fprintf(stderr, "      %s", views()); return FALSE; }

static void inserts(gboolean many) {
    one_field(many, "ab", (Ways){0});
    choose(1, 1);
    insert("\xf0\x9f\x98\x80");
    expect("1 text a\xf0\x9f\x98\x80" "b", "a text is put in at the caret, as if it had been typed");
    choose(1, 5); insert("cd");
    drain(50);
    check(shows(" acdb|3"), "or over what is selected");
    edit(BN_EDIT_UNDO); if (!many) edit(BN_EDIT_UNDO);
    drain(50);
    check(shows(" a\xf0\x9f\x98\x80" "b|"), "and can be taken back");
    edit(BN_EDIT_REDO); if (!many) edit(BN_EDIT_REDO);
    drain(50);
    check(shows(" acdb|"), "and brought again");
    edit(BN_EDIT_SELECT_ALL); edit(BN_EDIT_CUT);
    drain(50);
    check(shows(" |0"), "all of it can be selected and cut");
    edit(BN_EDIT_PASTE); drain(100); edit(BN_EDIT_PASTE);
    drain(100);
    check(shows(" acdbacdb|8"), "and pasted");
    if (!many) { insert("one\ntwo\n"); drain(20); check(shows(" acdbacdbone two|"), "a line takes no breaks"); }
    begin(); tell(BN_OP_FOCUS); u64(1); field(1, many, ""); end(); insert("x"); drain(20);
    check(shows(" x|1"), "with the app's own text in the same update that comes first");
    clear();
}

static void sends(void) {
    one_field(TRUE, "", (Ways){.on_return = BN_DOES_SEND});
    type(GDK_KEY_a, 0); type(GDK_KEY_Return, 0);
    expect("1 text a, 1 submit", "return sends a field of several lines that is to send");
    type(GDK_KEY_Return, GDK_KEY_Shift_L);
    expect("1 key shift-Shift, 1 text a\n", "with Shift it breaks the line");
    type(GDK_KEY_Return, GDK_KEY_Alt_L); heard(NULL);
    check(shows("a\n\n|3"), "and so it does with Alt");
    type(GDK_KEY_Return, GDK_KEY_Control_L);
    expect("1 key ctrl-Control, 1 key ctrl-Enter", "with Ctrl it is a key for the app");
    begin(); typing(1, (Ways){.on_return = BN_DOES_BREAK}); end();
    type(GDK_KEY_Return, 0);
    expect("1 text a\n\n\n", "one that is to break breaks");
    clear();
}


static void settings(void) {
    one_field(FALSE, "words", (Ways){BN_KEYS_DIGITS, BN_CAPS_WORDS, 2, 0, 0, 0x00ff00ff, 0xff0000ff, 0, 0});
    GtkText *t = GTK_TEXT(bn_find(1)->edit);
    GtkInputHints h = gtk_text_get_input_hints(t);
    check(gtk_text_get_input_purpose(t) == GTK_INPUT_PURPOSE_DIGITS && h & GTK_INPUT_HINT_UPPERCASE_WORDS && h & GTK_INPUT_HINT_SPELLCHECK, "a field says what is typed into it, which letters are large and that mistakes are marked");
    begin(); tell(BN_OP_FOCUS); u64(1); end();
    choose(0, 5); shoot();
    check(dots_of(0xff0000) > 100, "what is selected has the app's color");
    choose(2, 2); shoot();
    check(dots_of(0x00ff00) > 5, "and so has the caret");
    begin(); typing(1, (Ways){.flags = 1 | 4, .caret = 0x00ff00ff}); end(); shoot();
    check(dots_of(0x00ff00) == 0, "which can be hidden");
    check(gtk_text_get_input_hints(t) & GTK_INPUT_HINT_PRIVATE, "nothing learns from a secret");
    begin(); create(2, 0, 1, BN_KIND_INPUT, 0); place(2, 10, 100, 200, 60); field(2, TRUE, "more words"); wants(2, BN_FOCUSABLE); typing(2, (Ways){.flags = 2}); tell(BN_OP_FOCUS); u64(2); end();
    GtkTextIter a, z;
    GtkTextBuffer *b = gtk_text_view_get_buffer(GTK_TEXT_VIEW(bn_find(2)->edit));
    check(gtk_text_buffer_get_selection_bounds(b, &a, &z) && gtk_text_iter_get_offset(&z) == 10, "a field can select all when it gets the focus");
    begin(); typing(1, (Ways){.flags = 2}); end();
    drain(50); point_at(1, 20, 20); click(1); spin(100);
    check(gtk_editable_get_selection_bounds(GTK_EDITABLE(t), NULL, NULL), "also from a press");
    int from = 0, to = 0;
    for (int with_shift = 0; with_shift < 2; with_shift++) {
        begin(); tell(BN_OP_BLUR); end();
        gtk_editable_select_region(GTK_EDITABLE(t), 0, 0); rest();
        if (with_shift) { x_key(screen, XKeysymToKeycode(screen, GDK_KEY_Shift_L), 1, 0); XSync(screen, False); }
        point_at(1, 20, 20); button(1, TRUE); spin(100);
        if (!with_shift) { point_at(1, 35, 20); spin(50); }
        button(1, FALSE); spin(100);
        if (with_shift) { x_key(screen, XKeysymToKeycode(screen, GDK_KEY_Shift_L), 0, 0); XSync(screen, False); }
        gtk_editable_get_selection_bounds(GTK_EDITABLE(t), &from, &to);
        if (with_shift) check(from == 0 && to > 0 && to < 5, "or with Shift goes on from where the caret was");
        else check(from > 0 && to > from, "but one that selects by itself keeps what it took");
    }
    clear();
}

static void tells(gboolean many) {
    one_field(many, "ab", (Ways){.tells = BN_TELLS_CARET | BN_TELLS_COMPOSING | BN_TELLS_TYPING});
    choose(2, 2); Got g, at = {0}, then = {0};
    while ((g = next(80)).kind) if (g.kind == BN_EV_CARET) at = g;
    choose(0, 0);
    while ((g = next(80)).kind) if (g.kind == BN_EV_CARET) then = g;
    check(at.a > then.a + 5 && at.d > 8 && at.b >= 0 && then.a >= 0 && then.a < 5, "a field tells where its caret stands");
    Got now = {0};
    int again = 0;
    begin(); place(1, 10, 10, 260, 90); end();
    while ((g = next(150)).kind) if (g.kind == BN_EV_CARET) { again++; now = g; }
    check(many ? !again : again == 1 && about(now.b, then.b + 15, 1), many ? "and not again while it stands there, so that an app can make room for it" : "and once more where it is in a field that has grown");
    again = 0;
    begin(); place(1, 30, 30, 260, 90); end();
    while ((g = next(150)).kind) again += g.kind == BN_EV_CARET;
    check(!again, "a field that only moves takes it along");
    type(GDK_KEY_x, 0);
    expect("1 types x, 1 text xab", "each key that goes to it, before its text");
    type(GDK_KEY_BackSpace, 0); type(GDK_KEY_BackSpace, 0);
    expect("1 types Backspace, 1 text ab, 1 types Backspace, 1 key Backspace", "also one that it has no use for, which the views around it get then");
    g_signal_emit_by_name(bn_find(1)->edit, "preedit-changed", "ni");
    expect("1 composes ni", "what an input method composes");
    begin(); tell(BN_OP_END_COMPOSING); u64(1); end();
    expect("1 composes , 1 text niab", "and lets the app end that, which keeps it");
    g_signal_emit_by_name(bn_find(1)->edit, "preedit-changed", "hao"); heard(NULL);
    insert("!"); drain(20);
    check(shows(" nihao!ab|6"), "a text that is put in then comes behind it");
    clear();
}

static void places(void) {
    char *long_one = g_strnfill(4000, 'a');
    for (int i = 9; i < 4000; i += 10) long_one[i] = '\n';
    begin(); create(1, 0, 0, BN_KIND_INPUT, 0); place(1, 10, 10, 200, 100); wants(1, BN_WANTS_SCROLL); field(1, TRUE, long_one); end();
    spin(200); heard(NULL);
    begin(); tell(BN_OP_SCROLL_TO); u64(1); f32(0); f32(300); u8(0); end();
    Got g = next_of(1);
    check(g.kind == BN_EV_SCROLL && about(g.b, 300, 1), "a field of several lines is scrolled by the app, and tells how far");
    g_free(long_one);
    clear();
}

/* What is around the text of a field, inside of its border, belongs to it. */
static void beside(gboolean many) {
    begin(); create(1, 0, 0, BN_KIND_INPUT, 0); tell(BN_OP_FRAME); u64(1); f32(10); f32(10); f32(200); f32(70); for (int i = 0; i < 4; i++) f32(20); field(1, many, "first words"); wants(1, BN_FOCUSABLE); end();
    drain(80);
    int at[3];
    float xs[] = {5, 195, 50};
    for (int i = 0; i < 3; i++) {
        rest(); point_at(1, xs[i], 8); if (i < 2) click(1); else { touch(1, 0, 60, 18); touch(1, 2, 60, 18); }
        drain(50);
        at[i] = atoi(strrchr(views(), '|') + 1);
    }
    check(at[0] == 0 && at[1] == 11 && at[2] > 1 && at[2] < 9, "a press beside the text of a field sets the caret next to it");
    x_key(screen, XKeysymToKeycode(screen, GDK_KEY_Shift_L), 1, 0); point_at(1, 195, 8); click(1); x_key(screen, XKeysymToKeycode(screen, GDK_KEY_Shift_L), 0, 0); XSync(screen, False); drain(50);
    edit(BN_EDIT_CUT); drain(50);
    char left[32]; g_snprintf(left, sizeof left, " %.*s|", at[2], "first words");
    check(shows(left), "or selects up to there with Shift");
    clear();
}

static void font(const char *name) { g_object_set(gtk_settings_get_default(), "gtk-font-name", name, NULL); drain(50); }

/* The first and the last selected letter of field 1, or where its caret is, twice. */
static gboolean selects(gboolean many, int from, int to) {
    int a = -1, z = -1;
    if (many) {
        GtkTextIter i, k;
        gtk_text_buffer_get_selection_bounds(gtk_text_view_get_buffer(GTK_TEXT_VIEW(bn_find(1)->edit)), &i, &k);
        a = gtk_text_iter_get_offset(&i);
        z = gtk_text_iter_get_offset(&k);
    } else gtk_editable_get_selection_bounds(GTK_EDITABLE(bn_find(1)->edit), &a, &z);
    if (a != from || z != to) fprintf(stderr, "      selected %d to %d\n", a, z);
    return a == from && z == to;
}

/* What was typed, the caret and what is selected outlive a change of fonts. */
static void refont(gboolean many) {
    one_field(many, "ab", (Ways){0});
    choose(2, 2);
    type(GDK_KEY_c, 0); type(GDK_KEY_d, 0); type(GDK_KEY_Left, 0); type(GDK_KEY_Left, 0); heard(NULL);
    char *was;
    g_object_get(gtk_settings_get_default(), "gtk-font-name", &was, NULL);
    font("Serif 15");
    check(shows(" abcd|2") && selects(many, 2, 2), many ? "a field of several lines keeps its text and caret when the system's font changes" : "a line keeps its text and caret when the system's font changes");
    type(GDK_KEY_Right, GDK_KEY_Shift_L); heard(NULL);
    font("Sans 9");
    check(selects(many, 2, 3) && gtk_widget_is_focus(bn_find(1)->edit), "and what is selected, and the keys");
    type(GDK_KEY_x, 0); drain(50);
    check(shows(" abxd|3"), "so that typing goes on there");
    font(was);
    g_free(was);
    clear();
}

/* GTK gives up when a line that is about to drag what is selected in it has nothing selected any more. */
static void taken_away(void) {
    one_field(FALSE, "some words", (Ways){0});
    for (int by_key = 0; by_key < 2; by_key++) {
        begin(); field(1, FALSE, by_key ? "other words" : "some words"); end();
        choose(0, 10); drain(20);
        point_at(1, 20, 30); button(1, TRUE); drain(20);
        if (by_key) type(GDK_KEY_x, 0); else { begin(); field(1, FALSE, "none"); end(); }
        drain(20);
        point_at(1, 90, 30); drain(50);
        check(gtk_widget_is_focus(bn_find(1)->edit), by_key ? "and so may a key" : "the app may take the selected text away while the pointer holds it");
        button(1, FALSE); drain(20);
    }
    point_at(1, 5, 30); button(1, TRUE); drain(20); point_at(1, 150, 30); drain(20); button(1, FALSE); drain(20);
    check(gtk_editable_get_selection_bounds(GTK_EDITABLE(bn_find(1)->edit), NULL, NULL), "after which the pointer selects as before");
    begin(); remove_it(1); end(); drain(0);
}

static void menus(void) {
    one_field(FALSE, "some words", (Ways){0});
    begin();
    tell(BN_OP_MENU); u64(1); u16(2); str("quote"); str("Quote"); str("find"); str("Find");
    create(2, 0, 1, BN_KIND_TEXT, 0); place(2, 10, 100, 200, 20); letters(2, 0, TRUE, "read this");
    tell(BN_OP_MENU); u64(2); u16(1); str("say"); str("Say");
    end();
    choose(5, 10);
    GMenuModel *m = gtk_text_get_extra_menu(GTK_TEXT(bn_find(1)->edit));
    check(m && g_menu_model_get_n_items(m) == 2, "the menu of a field has the app's items");
    gtk_widget_activate_action(bn_find(1)->edit, "items.item", "s", "quote");
    expect("1 item quote|words", "which tell what is selected");
    gtk_label_select_region(GTK_LABEL(bn_find(2)->inner), 0, 4);
    gtk_widget_activate_action(bn_find(2)->inner, "items.item", "s", "say");
    expect("2 item say|read", "also in a text that is only read");
    begin(); tell(BN_OP_EDIT); u8(BN_EDIT_COPY); u64(0); tell(BN_OP_PASTE); u64(1); end();
    drain(200);
    GdkClipboard *c = gtk_widget_get_clipboard(bn_window);
    GdkContentProvider *p = gdk_clipboard_get_content(c);
    GValue v = G_VALUE_INIT;
    g_value_init(&v, G_TYPE_STRING);
    check(p && gdk_content_provider_get_value(p, &v, NULL) && !g_strcmp0(g_value_get_string(&v), "read"), "a copy without a field takes what is selected on the page");
    g_value_unset(&v);
    begin(); tell(BN_OP_MENU); u64(1); u16(1); str("snake_case"); str("Find snake_case"); end();
    m = gtk_text_get_extra_menu(GTK_TEXT(bn_find(1)->edit));
    char *shown = NULL;
    check(g_menu_model_get_item_attribute(m, 0, "label", "s", &shown) && !strcmp(shown, "Find snake__case"), "an underscore in the name of one is shown, and is no sign of a key");
    g_free(shown);
    begin(); tell(BN_OP_MENU); u64(1); u16(0); end();
    check(!gtk_text_get_extra_menu(GTK_TEXT(bn_find(1)->edit)), "items can be taken back");
    clear();
}

/* ---- keys ---- */

static void take(const char *key, uint32_t mods) { begin(); tell(BN_OP_TAKE_KEYS); u16(1); u32(mods); str(key); end(); }
static void pass(gboolean on) { begin(); tell(BN_OP_PASS_KEY); u8((uint8_t)on); end(); }

static void first(void) {
    one_field(FALSE, "ab", (Ways){0});
    type(GDK_KEY_End, 0);
    take("ArrowLeft", 0);
    type(GDK_KEY_Left, 0); type(GDK_KEY_x, 0);
    expect("1 asks ArrowLeft", "a key that the app wants first waits, and those behind it");
    pass(TRUE);
    expect("1 text axb", "then the field has it, and the others in their order");
    type(GDK_KEY_Left, 0); expect("1 asks ArrowLeft", "the next one"); pass(FALSE);
    type(GDK_KEY_y, 0);
    expect("1 text axyb", "can also be the app's alone");
    take("c", BN_CTRL);
    type(GDK_KEY_c, GDK_KEY_Control_L);
    expect("1 key ctrl-Control, 1 asks ctrl-c", "so can a shortcut"); pass(TRUE); heard(NULL);
    take("*", 0);
    type(GDK_KEY_z, 0);
    expect("1 asks z", "or every key"); pass(TRUE);
    expect("1 text axyzb", "without a loss");
    begin(); typing(1, (Ways){.flags = 4}); end();
    type(GDK_KEY_q, 0);
    expect("1 text axyzqb", "but nothing that is typed into a secret");
    begin(); tell(BN_OP_TAKE_KEYS); u16(0); end();
    clear();
}

static void nowhere(void) {
    begin();
    create(1, 0, 0, BN_KIND_INPUT, 0); place(1, 10, 10, 200, 60); field(1, FALSE, ""); wants(1, BN_FOCUSABLE | BN_WANTS_FOCUS);
    create(2, 0, 1, BN_KIND_VIEW, 0); place(2, 10, 100, 100, 100); wants(2, BN_FOCUSABLE); tell(BN_OP_FOCUS); u64(2);
    tell(BN_OP_TYPE_INTO); u64(1);
    end();
    heard(NULL);
    type(GDK_KEY_a, 0);
    expect("2 key a", "a letter that is meant for a field without the focus is a key for the core");
    /* The way of a letter with an accent on most keyboards: a key without a letter of its own first. */
    unsigned code = XKeysymToKeycode(screen, GDK_KEY_F9);
    KeySym was = GDK_KEY_F9, dead = GDK_KEY_dead_acute;
    XChangeKeyboardMapping(screen, (int)code, 1, &dead, 1); XSync(screen, False); spin(300);
    x_key(screen, code, 1, 0); x_key(screen, code, 0, 0); XSync(screen, False);
    spin(200); type(GDK_KEY_e, 0);
    expect("1 ring, 1 text \xc3\xa9", "one that begins to be composed takes the focus there, and nothing of it is lost");
    XChangeKeyboardMapping(screen, (int)code, 1, &was, 1); XSync(screen, False); spin(300);
    begin(); tell(BN_OP_TYPE_INTO); u64(0); end();
    clear();
}

static void held_down(void) {
    begin(); create(1, 0, 0, BN_KIND_VIEW, 0); wants(1, BN_FOCUSABLE | BN_WANTS_KEYS); tell(BN_OP_FOCUS); u64(1); end();
    heard(NULL);
    unsigned a = XKeysymToKeycode(screen, GDK_KEY_a), s = XKeysymToKeycode(screen, GDK_KEY_Shift_L);
    x_key(screen, a, 1, 0); x_key(screen, s, 1, 0); XSync(screen, False); drain(50);
    GtkWidget *other = gtk_window_new();
    gtk_window_present(GTK_WINDOW(other)); 
    G_GNUC_BEGIN_IGNORE_DEPRECATIONS
    spin(100); XSetInputFocus(screen, gdk_x11_surface_get_xid(gtk_native_get_surface(GTK_NATIVE(other))), RevertToPointerRoot, CurrentTime); XSync(screen, False);
    G_GNUC_END_IGNORE_DEPRECATIONS
    int ups = 0;
    Got g;
    while ((g = next(200)).kind) ups += g.kind == BN_EV_KEY && !g.a && g.c == 2;
    check(ups == 2, "keys that are down when the window loses the keyboard come up");
    x_key(screen, a, 0, 0); x_key(screen, s, 0, 0);
    gtk_window_destroy(GTK_WINDOW(other));
    XSetInputFocus(screen, x_window, RevertToPointerRoot, CurrentTime); XSync(screen, False);
    heard(NULL);
    /* By their numbers in the kernel: a key of a Japanese keyboard, and some that all have. */
    static const struct { unsigned at; const char *name; } places[] = {{124, "IntlYen"}, {92, "Convert"}, {99, "PrintScreen"}, {30, "KeyA"}, {158, "BrowserBack"}};
    int named = 0;
    for (size_t i = 0; i < G_N_ELEMENTS(places); i++) {
        x_key(screen, places[i].at + 8, 1, 0); x_key(screen, places[i].at + 8, 0, 0); XSync(screen, False);
        gboolean is = FALSE;
        while ((g = next(150)).kind) if (g.kind == BN_EV_KEY && g.a) { char **parts = g_strsplit(g.text, "\x1f", -1); is = g_strv_length(parts) == 4 && !strcmp(parts[2], places[i].name); g_strfreev(parts); }
        if (is) named++; else fprintf(stderr, "      %s has no such place\n", places[i].name);
    }
    check(named == 5, "a key says its place, whatever it types");
    type(XF86XK_AudioPlay, 0); type(XF86XK_AudioRaiseVolume, 0); type(XF86XK_Forward, 0);
    expect("1 key MediaPlayPause, 1 key AudioVolumeUp, 1 key BrowserForward", "keys for music, the volume and the browser have their names");
    unsigned code = XKeysymToKeycode(screen, GDK_KEY_F9);
    KeySym was = GDK_KEY_F9, odd[] = {GDK_KEY_dead_acute, GDK_KEY_ISO_Level3_Shift, GDK_KEY_Multi_key, GDK_KEY_Meta_L, 0x1008ff45};
    const char *const say[] = {"1 key Dead", "1 key AltGraph", "1 key Compose", "1 key Alt", "1 key Unidentified"};
    gboolean all = TRUE;
    for (int i = 0; i < 5; i++) {
        XChangeKeyboardMapping(screen, (int)code, 1, &odd[i], 1); XSync(screen, False); spin(200);
        x_key(screen, code, 1, 0); x_key(screen, code, 0, 0); XSync(screen, False);
        const char *got = heard(NULL);
        if (strcmp(got, say[i])) { all = FALSE; fprintf(stderr, "      %s, not %s\n", got, say[i]); }
    }
    XChangeKeyboardMapping(screen, (int)code, 1, &was, 1); XSync(screen, False); spin(300);
    check(all, "one that types nothing by itself is a key as well");
    unsigned left = XKeysymToKeycode(screen, GDK_KEY_Shift_L), right = XKeysymToKeycode(screen, GDK_KEY_Shift_R);
    x_key(screen, left, 1, 0); x_key(screen, right, 1, 0); x_key(screen, left, 0, 0); x_key(screen, right, 0, 0); XSync(screen, False);
    uint32_t after[2] = {9, 9};
    for (int i = 0; (g = next(150)).kind;) if (g.kind == BN_EV_KEY && !g.a && i < 2) after[i++] = g.mods;
    check(after[0] == BN_SHIFT && after[1] == 0, "Shift is held until both of its keys are up");
    clear();
    one_field(FALSE, "", (Ways){0});
    type(GDK_KEY_a, 0);
    int keys = 0;
    while ((g = next(100)).kind) keys += g.kind == BN_EV_KEY;
    check(keys == 0, "a letter that a field took is no key that comes up");
    clear();
}

/* ---- the clipboard ---- */

#define OF(mime, text) gdk_content_provider_new_for_bytes(mime, g_bytes_new_static(text, sizeof text - 1))
static void copied(GdkContentProvider *p) { gdk_clipboard_set_content(gtk_widget_get_clipboard(bn_window), p); g_object_unref(p); }

static void pastes(gboolean many) {
    static const uint8_t dot[] = {0x89, 'P', 'N', 'G', 0x0d, 0x0a, 0x1a, 0x0a, 0, 0, 0, 0x0d, 'I', 'H', 'D', 'R', 0, 0, 0, 1, 0, 0, 0, 1, 8, 6, 0, 0, 0, 0x1f, 0x15, 0xc4, 0x89, 0, 0, 0, 0x0d, 'I', 'D', 'A', 'T', 0x78, 0xda, 0x63, 0xfc, 0xcf, 0xc0, 0xf0, 0x1f, 0, 5, 5, 2, 0, 0x5f, 0xc8, 0xf1, 0xd2, 0, 0, 0, 0, 'I', 'E', 'N', 'D', 0xae, 0x42, 0x60, 0x82};
    one_field(many, "", (Ways){.tells = BN_TELLS_PASTE});
    copied(gdk_content_provider_new_union((GdkContentProvider *[]){OF("text/html", "<b>bold</b>"), OF("text/plain;charset=utf-8", "bold")}, 2));
    type(GDK_KEY_v, GDK_KEY_Control_L);
    expect("1 key ctrl-Control, 1 all h<b>bold</b>;tbold, 1 text bold", "the app hears of all that is pasted, and the field takes the text");
    begin(); typing(1, (Ways){.tells = BN_TELLS_PASTE | BN_HOLDS_PASTE, .most = 60}); end();
    edit(BN_EDIT_PASTE);
    expect("1 all h<b>bold</b>;tbold", "unless the app wants to look at it first");
    copied(gdk_content_provider_new_for_bytes("image/png", g_bytes_new_static(dot, sizeof dot)));
    edit(BN_EDIT_PASTE);
    char *want = g_strdup_printf("1 all fpicture.png||image/png|%zu||b", sizeof dot);
    expect(want, "a picture that is larger than the app wants is only named");
    g_free(want);
    begin(); typing(1, (Ways){.tells = BN_TELLS_PASTE}); end();
    edit(BN_EDIT_PASTE);
    Got g;
    while ((g = next(500)).kind && g.kind != BN_EV_PASTED) {}
    char **parts = g_strsplit(g.text, "\x1f", -1);
    gboolean there = g.kind && g_strv_length(parts) == 6 && g_file_test(parts[1], G_FILE_TEST_IS_REGULAR) && !strcmp(parts[5], "t");
    check(there, "another one is in a file for the app");
    GdkContentProvider *still = gdk_content_provider_new_for_bytes("image/png", g_bytes_new_static(dot, sizeof dot));
    copied(gdk_content_provider_new_union((GdkContentProvider *[]){g_object_ref(still), OF("text/plain;charset=utf-8", "https://a.example/b.png")}, 2));
    edit(BN_EDIT_PASTE);
    const char *both = heard(NULL);
    check(g_str_has_prefix(both, "1 all fpicture.png|") && strstr(both, ";thttps://a.example/b.png"), "so is one that was copied with a text, as browsers do with its address");
    copied(gdk_content_provider_new_union((GdkContentProvider *[]){g_object_ref(still), OF("text/uri-list", "file:///nowhere/gone.png\r\nfile:///usr\r\n")}, 2));
    edit(BN_EDIT_PASTE);
    both = heard(NULL);
    check(g_str_has_prefix(both, "1 all fusr|/usr|") && strstr(both, ";fpicture.png|") && !strstr(both, "gone"), "a picture stands for a file that cannot be read");
    copied(OF("text/uri-list", "file:///nowhere/gone.png\r\n"));
    edit(BN_EDIT_PASTE);
    expect("1 all fgone.png|/nowhere/gone.png|image/png|||", "which is named if there is none");
    copied(still);
    begin(); create(2, 0, 1, BN_KIND_VIEW, 0); wants(2, BN_FOCUSABLE | BN_WANTS_TEXT); typing(2, (Ways){.tells = BN_TELLS_PASTE}); tell(BN_OP_PASTE); u64(2); end();
    const char *all = heard("2 pasted ");
    check(g_str_has_prefix(all, "2 all fpicture.png|") && g_str_has_suffix(all, "2 pasted "), "what the app draws hears of it as well");
    clear();
    bn_close();
    check(there && !g_file_test(parts[1], G_FILE_TEST_EXISTS), "which is gone with the window");
    g_strfreev(parts);
    bn_open((const uint8_t *)"Hands", 5, 500, 400);
    begin(); end(); drain(50); has_input();
}

/* What was read for a view that is gone by then is not for the next one of its number. */
static void late(gboolean many) {
    copied(OF("text/plain;charset=utf-8", "late"));
    one_field(many, "", (Ways){.tells = BN_TELLS_PASTE});
    edit(BN_EDIT_PASTE);
    begin(); remove_it(1); end();
    one_field(many, "new", (Ways){.tells = BN_TELLS_PASTE});
    drain(200);
    check(shows(" new|"), "what comes late is not for another field of the same number");
    clear();
    begin(); create(1, 0, 0, BN_KIND_VIEW, 0); wants(1, BN_FOCUSABLE | BN_WANTS_TEXT); tell(BN_OP_PASTE); u64(1); end();
    begin(); remove_it(1); end();
    begin(); create(1, 0, 0, BN_KIND_VIEW, 0); wants(1, BN_FOCUSABLE | BN_WANTS_TEXT); end();
    expect("", "nor for another view that the app draws");
    clear();
}

/* Two megabytes, with letters of all lengths and both directions. */
static void large(gboolean many) {
    GString *all = g_string_new(NULL);
    while (all->len < 2000000) g_string_append(all, "abc \xd7\xa9\xd7\x9c\xd7\x95\xd7\x9d \xf0\x9f\x98\x80 e\xcc\x81\n");
    gsize len = all->len;
    copied(gdk_content_provider_new_for_bytes("text/plain;charset=utf-8", g_string_free_to_bytes(all)));
    one_field(many, "", (Ways){0});
    double from = bn_now();
    edit(BN_EDIT_PASTE);
    gsize told = 0, n;
    gboolean whole = TRUE;
    while ((n = bn_next(1500))) {
        uint8_t *p = malloc(n);
        bn_read(p, n);
        if (p[0] == BN_EV_TEXT) { told = n - BN_EVENT_HEAD; whole = g_utf8_validate((char *)p + BN_EVENT_HEAD, (gssize)told, NULL); }
        free(p);
    }
    fprintf(stderr, "      %zu of %zu bytes in %.0f ms\n", told, len, bn_now() - from - 1500);
    check(whole && (many ? told == len : told > 0 && told < len), many ? "a field of several lines takes a text of two megabytes" : "a line takes as much of one as it can hold, and no half letter");
    clear();
}

int main(int argc, char **argv) {
    const char *part = argc > 1 ? argv[1] : "all";
    gboolean all = !strcmp(part, "all");
    out = g_byte_array_new();
    g_log_set_writer_func(on_log, NULL, NULL);
    if (!bn_open((const uint8_t *)"Hands", 5, 500, 400)) { fprintf(stderr, "no display\n"); return 2; }
    begin(); end(); drain(50);
    if (!has_input()) { fprintf(stderr, "libXtst.so.6 and an X server are needed for a real mouse and keyboard\n"); return 2; }
    if (all || !strcmp(part, "fingers")) { taps(); shared(); for_itself(); found(); buttons(); }
    if (all || !strcmp(part, "scrolling")) { pulled(); zooms(); }
    if (all || !strcmp(part, "fields")) { linked(FALSE); linked(TRUE); words_in_row(); inserts(FALSE); inserts(TRUE); sends(); settings(); tells(FALSE); tells(TRUE); places(); beside(FALSE); beside(TRUE); refont(FALSE); refont(TRUE); taken_away(); menus(); }
    if (all || !strcmp(part, "keys")) { first(); nowhere(); held_down(); }
    if (all || !strcmp(part, "paste")) { pastes(FALSE); pastes(TRUE); late(FALSE); late(TRUE); large(FALSE); large(TRUE); }
    bn_close();
    check(complaints == 0, "GTK had nothing to complain about");
    fprintf(stderr, "%d passed, %d failed\n", passed, failed);
    return failed ? 1 : 0;
}
