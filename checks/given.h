/* What the app hands over to the GTK host, for checks/host.c: views of the platform's own, pictures and fonts
 * from memory, and the picture of a view that it gets back. Included there once. */
#include <fontconfig/fontconfig.h>

/* ---- a view of the platform's own ---- */

/* A field and a button, which count what happens to them. */
typedef struct { GtkWidget *field, *button; } Parts;
static int made, gone;
static GString *said; /* what the element heard, in words */
static BnPlace last_place;

static void on_part(GtkWidget *b, gpointer e) {
    (void)b;
    Parts *p = bn_element_kept(e);
    BnTell t = bn_tell("found");
    bn_tell_string(&t, "text", gtk_editable_get_text(GTK_EDITABLE(p->field)));
    bn_tell_number(&t, "half", 0.5);
    bn_element_tell(e, t);
}
static void *make_parts(BnElement *e) {
    Parts *p = g_new0(Parts, 1);
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    p->field = gtk_entry_new();
    p->button = gtk_button_new_with_label("Find");
    gtk_box_append(GTK_BOX(box), p->field);
    gtk_box_append(GTK_BOX(box), p->button);
    g_signal_connect(p->button, "clicked", G_CALLBACK(on_part), e);
    bn_element_keep(e, p);
    made++;
    return box;
}
static void set_parts(BnElement *e, const char *name, BnValue v) {
    Parts *p = bn_element_kept(e);
    char *text = bn_element_string(v);
    if (!strcmp(name, "hint")) gtk_entry_set_placeholder_text(GTK_ENTRY(p->field), text);
    if (!strcmp(name, "high")) bn_element_size(e, 50, v.kind == BN_VALUE_NUMBER ? v.number : 0);
    if (said) g_string_append_printf(said, "%s=%u:%s:%g ", name, v.kind, text, v.number);
    free(text);
}
static void command_parts(BnElement *e, const char *name, BnValue args) {
    char *text = bn_element_string(bn_named(args, "text"));
    if (!strcmp(name, "fill")) gtk_editable_set_text(GTK_EDITABLE(((Parts *)bn_element_kept(e))->field), text);
    if (said) g_string_append_printf(said, "%s(%s) ", name, text);
    free(text);
}
static void placed_parts(BnElement *e, const BnPlace *at) { (void)e; last_place = *at; }
static void end_parts(BnElement *e) { g_free(bn_element_kept(e)); gone++; }
static const BnElementClass parts_class = {.name = "check/parts", .make = make_parts, .set = set_parts, .command = command_parts, .placed = placed_parts, .end = end_parts};

/* ---- random ones ---- */

static void value(int deep) {
    uint8_t kind = (uint8_t)roll(deep > 3 ? 6 : 8);
    u8(kind);
    if (kind == BN_VALUE_FLAG) u8((uint8_t)roll(2));
    if (kind == BN_VALUE_NUMBER) f64((double)number());
    if (kind == BN_VALUE_COLOR) u32(g_rand_int(dice));
    if (kind == BN_VALUE_TEXT || kind == BN_VALUE_BYTES) str(words());
    if (kind < BN_VALUE_LIST) return;
    uint32_t n = roll(4);
    u32(n);
    while (n--) { if (kind == BN_VALUE_FIELDS) str(words()); value(deep + 1); }
}
static void given_name(void) { str(one_in(3) ? "check/none" : "check/parts"); }

/* What is handed over, in a random operation for the view `id`. */
static void hand_over(uint64_t id) {
    static const char *const names[] = {"hint", "high", "fill", "text", "other"};
    uint32_t n;
    switch (roll(8)) {
    case 0: case 1: tell(BN_OP_ATTRS); u64(id); n = roll(4); u16((uint16_t)n); while (n--) { str(names[roll(5)]); value(0); } break;
    case 2: tell(BN_OP_TELL); u64(id); str(names[roll(5)]); n = roll(3); u32(n); while (n--) { str(names[roll(5)]); value(1); } break;
    case 3: tell(BN_OP_FOCUS); u64(id); tell(BN_OP_FOCUS_INTO); u64(id); u8((uint8_t)roll(2)); break;
    case 4: tell(BN_OP_KEEP_PICTURE); str("p"); u8((uint8_t)roll(2)); u32(one_in(9) ? g_rand_int(dice) : 2); u32(2); str(one_in(3) ? words() : "0123456789abcdef"); break;
    case 5: tell(BN_OP_DROP_PICTURE); str("p"); break;
    /* A font that nobody can read, as each that can stays for the program's life. */
    case 6: tell(BN_OP_KEEP_FONT); str("Mine"); u16((uint16_t)roll(1200)); u8((uint8_t)roll(4)); u8(1); str(words()); break;
    default: if (!quick) { tell(BN_OP_SNAPSHOT); u64(id); f32(one_in(9) ? number() : 1); } break;
    }
}

/* ---- what they do ---- */

/* Pictures are here as soon as something is heard of them, but on the screen with the next frame. */
static void shoot_later(void) { double from = bn_now(); while (bn_now() - from < 120) drain(20); shoot_now(); }

static void element(uint64_t id, uint64_t parent, uint64_t after, const char *name) {
    create(id, parent, after, BN_KIND_NATIVE, 0);
    tell(BN_OP_CONTENT); u64(id); u32(4 + (uint32_t)strlen(name)); str(name);
}

static void given_elements(void) {
    drain(0);
    made = gone = 0;
    said = g_string_new(NULL);
    begin();
    create(1, 0, 0, BN_KIND_VIEW, 0); place(1, 0, 0, 400, 400); box(1, 0xffffffff, 0, 0, FALSE);
    create(2, 1, 0, BN_KIND_VIEW, 0); place(2, 0, 0, 20, 20); wants(2, BN_FOCUSABLE | BN_TAB_STOP | BN_WANTS_FOCUS);
    element(3, 1, 2, "check/parts"); place(3, 0, 40, 300, 60); wants(3, BN_FOCUSABLE | BN_TAB_STOP | BN_WANTS_FOCUS); box(3, 0x00ff00ff, 0, 10, TRUE);
    tell(BN_OP_ATTRS); u64(3); u16(2); str("hint"); u8(BN_VALUE_TEXT); str("Type here"); str("high"); u8(BN_VALUE_NUMBER); f64(34.5);
    element(4, 1, 3, "check/none"); place(4, 0, 120, 50, 50); box(4, 0x0000ffff, 0, 0, FALSE);
    end();
    Got g = next_of(3);
    check(g.kind == BN_EV_OWN_SIZE && g.a == 50 && g.b == 34.5, "an element says how large it is by itself");
    shoot();
    check(made == 1 && !strcmp(said->str, "hint=3:Type here:0 high=2::34.5 "), "it is made once and hears what is set");
    GtkWidget *w = bn_find(3)->inner;
    graphene_rect_t at;
    gboolean known = w && gtk_widget_compute_bounds(w, GTK_WIDGET(bn_stage), &at);
    check(known && at.origin.x == 10 && at.origin.y == 50 && at.size.width == 280 && at.size.height == 40, "it is inside the border of its box");
    check(last_place.x == 10 && last_place.y == 50 && last_place.w == 280 && last_place.seen_h == 40, "and hears where that is");
    check(dot_at(5, 45) == 0xff0000 && !bn_find(4)->element && dot_at(20, 140) == 0x0000ff, "one that nobody knows is an empty box");
    g_string_truncate(said, 0);
    begin();
    tell(BN_OP_ATTRS); u64(3); u16(1); str("hint"); u8(BN_VALUE_NONE);
    tell(BN_OP_TELL); u64(3); str("fill"); u32(1); str("text"); u8(BN_VALUE_TEXT); str("sea");
    tell(BN_OP_TELL); u64(3); str("other"); u32(0);
    place(3, 0, 60, 300, 60);
    end();
    check(!strcmp(said->str, "hint=0::0 fill(sea) other() "), "it hears what is taken back, and commands in their order");
    shoot();
    check(last_place.y == 70, "it hears that it moved");
    drain(0);
    Parts *p = bn_element_kept(bn_find(3)->element);
    gtk_widget_activate(p->button);
    g_signal_emit_by_name(p->button, "clicked");
    do g = next_of(3); while (g.kind && g.kind != BN_EV_TOLD);
    check(g.kind == BN_EV_TOLD && !strcmp(g.text, "found\x1ftext\x1ftsea\x1fhalf\x1f#0.5"), "what it tells has names and values");
    if (has_input()) {
        begin(); tell(BN_OP_FOCUS); u64(3); tell(BN_OP_FOCUS_INTO); u64(3); u8(0); end();
        drain(50);
        GtkWidget *has = gtk_window_get_focus(GTK_WINDOW(bn_window));
        check(has && gtk_widget_is_ancestor(has, p->field), "Tab comes to its first part");
        type(GDK_KEY_Tab, 0);
        drain(80);
        check(gtk_window_get_focus(GTK_WINDOW(bn_window)) == p->button, "goes through it");
        /* The core knows what is behind it. */
        drain(0);
        type(GDK_KEY_Tab, 0);
        expect("3 key Tab", "and past its last goes to the core");
    }
    begin(); remove_it(1); end();
    check(made == 1 && gone == 1, "it is ended once");
    g_string_free(said, TRUE);
    said = NULL;
    drain(0);
}

/* Four points, red and blue in one line and the other way round in the next. */
static void four(const char *name, uint32_t a, uint32_t b) {
    tell(BN_OP_KEEP_PICTURE); str(name); u8(1); u32(2); u32(2);
    u32(16);
    for (int i = 0; i < 4; i++) u32(GUINT32_TO_BE(i == 0 || i == 3 ? a : b));
}
static void shows(uint64_t id, const char *address) {
    tell(BN_OP_CONTENT); u64(id); u32(1 + 4 + 4 + 4 + (uint32_t)strlen(address) + 17); u8(BN_FIT_FILL); u32(0); f32(1); str(address);
    f32(0); f32(0.5f); f32(0); f32(0.5f); u8(1);
}

static void given_pictures(void) {
    begin();
    four("sky", 0xff0000ff, 0x0000ffff);
    create(1, 0, 0, BN_KIND_VIEW, 0); place(1, 0, 0, 400, 400); box(1, 0xffffffff, 0, 0, FALSE);
    create(2, 1, 0, BN_KIND_IMAGE, 0); place(2, 0, 0, 40, 40); wants(2, BN_WANTS_LOAD); shows(2, "kept:sky#1");
    create(3, 1, 2, BN_KIND_IMAGE, 0); place(3, 50, 0, 40, 40); wants(3, BN_WANTS_LOAD); shows(3, "kept:sea#1");
    create(4, 1, 3, BN_KIND_IMAGE, 0); place(4, 100, 0, 40, 40); wants(4, BN_WANTS_LOAD); shows(4, "/nowhere.png");
    end();
    Got a = next_of(2), b = {0}, c = {0};
    drain(0);
    begin(); wants(3, 0); wants(4, 0); end();
    begin(); wants(3, BN_WANTS_LOAD); end();
    b = next_of(3);
    begin(); wants(4, BN_WANTS_LOAD); end();
    c = next_of(4);
    check(a.kind == BN_EV_PICTURE && a.a == 1 && a.b == 2 && a.c == 2, "the size of a picture is told");
    check(b.kind == BN_EV_PICTURE && b.a == 2 && strstr(b.text, "kept") && c.kind == BN_EV_PICTURE && c.a == 2 && *c.text, "and why there is none");
    shoot_later();
    check(dot_at(5, 5) == 0xff0000 && dot_at(35, 5) == 0x0000ff && dot_at(18, 5) == 0xff0000 && dot_at(35, 35) == 0xff0000, "a picture from memory shows, with hard points");
    begin(); four("sky", 0x00ff00ff, 0x000000ff); shows(2, "kept:sky#2"); end();
    shoot_later();
    check(dot_at(5, 5) == 0x00ff00 && dot_at(35, 5) == 0, "another one of its name takes its place");
    begin(); tell(BN_OP_DROP_PICTURE); str("sky"); shows(2, "kept:sky#3"); end();
    shoot_later();
    check(dot_at(5, 5) == 0xffffff, "and one that is dropped is gone");
    begin(); remove_it(1); end();
    drain(0);
}

static void given_snapshot(void) {
    begin();
    create(1, 0, 0, BN_KIND_VIEW, 0); place(1, 0, 0, 400, 400); box(1, 0xffffffff, 0, 0, FALSE);
    create(2, 1, 0, BN_KIND_VIEW, 0); place(2, 30, 30, 50, 20);
    create(3, 2, 0, BN_KIND_VIEW, 0); place(3, 0, 0, 25, 20); box(3, 0xff0000ff, 0, 0, FALSE);
    create(4, 1, 2, BN_KIND_VIEW, 0); place(4, 0, 0, 0, 0);
    tell(BN_OP_SNAPSHOT); u64(2); f32(2);
    tell(BN_OP_SNAPSHOT); u64(4); f32(1);
    end();
    Got ok = {0}, no = {0};
    double from = bn_now();
    while (!(ok.kind && no.kind) && bn_now() - from < 5000) {
        Got g = next(100);
        if (g.kind != BN_EV_SNAPSHOT) continue;
        if (g.id == 2) ok = g;
        if (g.id == 4) no = g;
    }
    const char *start = "data:image/png;base64,";
    uint32_t dots[100 * 40] = {0};
    int w = 0, h = 0;
    if (g_str_has_prefix(ok.text, start)) {
        gsize n;
        guchar *raw = g_base64_decode(ok.text + strlen(start), &n);
        GBytes *b = g_bytes_new_take(raw, n);
        GdkTexture *t = gdk_texture_new_from_bytes(b, NULL);
        g_bytes_unref(b);
        if (t) { w = gdk_texture_get_width(t); h = gdk_texture_get_height(t); }
        if (w == 100 && h == 40) gdk_texture_download(t, (guchar *)dots, 100 * 4);
        g_clear_object(&t);
    }
    check(ok.a == 1 && w == 100 && h == 40, "a view gives a picture with as many points as were asked for");
    check(dots[20 * 100 + 20] == 0xffff0000 && dots[20 * 100 + 80] == 0, "with what is in it, and nothing behind it");
    check(no.kind && no.a == 0 && *no.text, "one without a size says so");
    begin(); remove_it(1); end();
    drain(0);
}

/* The file of a font that is on this computer, or NULL. */
static char *font_file(const char *family, int weight) {
    FcPattern *p = FcPatternBuild(NULL, FC_FAMILY, FcTypeString, family, FC_WEIGHT, FcTypeInteger, weight, FC_SLANT, FcTypeInteger, FC_SLANT_ROMAN, NULL);
    FcConfigSubstitute(NULL, p, FcMatchPattern);
    FcDefaultSubstitute(p);
    FcResult r;
    FcPattern *m = FcFontMatch(NULL, p, &r);
    FcChar8 *file = NULL;
    char *path = m && FcPatternGetString(m, FC_FILE, 0, &file) == FcResultMatch ? g_strdup((const char *)file) : NULL;
    if (m) FcPatternDestroy(m);
    FcPatternDestroy(p);
    return path;
}

static void brand(uint64_t id, float y, uint16_t weight, const char *family) {
    create(id, 1, 0, BN_KIND_TEXT, 0); place(id, 0, y, 300, 40);
    const char *t = "HHHHHHHH";
    tell(BN_OP_CONTENT); u64(id); u32(11 + 8 + (uint32_t)strlen(t) + 29 + (uint32_t)strlen(family));
    u8(0); u32(0); u8(0); u8(0); u32(1);
    str(t); str(""); u32(0xff); f32(24); u16(weight); u8(0); f32(0); f32(0); u8(0); u8(0); u32(0); str(family);
}
static int dark_in(int y) { int n = 0; for (int x = 0; x < 300; x++) for (int k = y; k < y + 40; k++) n += (dot_at(x, k) & 0xff) < 0x80; return n; }

static void given_fonts(void) {
    char *thin = font_file("DejaVu Sans", FC_WEIGHT_REGULAR), *bold = font_file("DejaVu Sans", FC_WEIGHT_BOLD), *bytes = NULL;
    gsize n = 0;
    if (!thin || !bold || !strcmp(thin, bold) || !g_file_get_contents(bold, &bytes, &n, NULL)) { fprintf(stderr, "      fonts: left out, there is none in two weights\n"); g_free(thin); g_free(bold); return; }
    begin();
    tell(BN_OP_KEEP_FONT); str("Brand"); u16(400); u8(0); u8(0); str(thin);
    tell(BN_OP_KEEP_FONT); str("Brand"); u16(700); u8(0); u8(1); u32((uint32_t)n); raw(bytes, (guint)n);
    tell(BN_OP_KEEP_FONT); str("Brand"); u16(900); u8(0); u8(1); str("no font");
    create(1, 0, 0, BN_KIND_VIEW, 0); place(1, 0, 0, 400, 400); box(1, 0xffffffff, 0, 0, FALSE);
    brand(2, 0, 400, "Brand"); brand(3, 50, 700, "Brand");
    brand(4, 100, 400, "DejaVu Sans"); brand(5, 150, 700, "DejaVu Sans");
    end();
    gboolean ok[3] = {0};
    for (int i = 0; i < 3; i++) { Got g; do g = next(0); while (g.kind && g.kind != BN_EV_FONT); ok[i] = g.a == 1 && !strcmp(g.text, "Brand\x1f"); }
    check(ok[0] && ok[1] && !ok[2], "it is told whether a font can be used");
    shoot_later();
    int dark[4];
    for (int i = 0; i < 4; i++) dark[i] = dark_in(i * 50);
    if (!(dark[0] == dark[2] && dark[1] == dark[3] && dark[1] > dark[0])) fprintf(stderr, "      %d %d %d %d dark\n", dark[0], dark[1], dark[2], dark[3]);
    check(dark[0] == dark[2] && dark[1] == dark[3] && dark[1] > dark[0], "fonts of one name are the weights of a family");
    begin(); remove_it(1); end();
    drain(0);
    g_free(bytes);
    g_free(thin);
    g_free(bold);
}

static void given_all(void) {
    given_elements();
    given_pictures();
    given_snapshot();
    given_fonts();
}
