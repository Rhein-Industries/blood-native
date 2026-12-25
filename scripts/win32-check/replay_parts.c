/* Only what changed is painted, and nobody can tell: a window that was painted bit by bit shows the
 * same as one that was painted at once. */
#include "replay.h"

static uint32_t seed = 1;
static uint32_t any(uint32_t n) {
    seed ^= seed << 13;
    seed ^= seed >> 17;
    seed ^= seed << 5;
    return seed % n;
}
static double some(double from, double to) { return from + (to - from) * any(1001) / 1000; }

/* What the page says comes first, and once it is quiet it is painted. */
static void paint(void) { Event e; while (take_event(0, &e)) {} }

static uint32_t color(void) { return any(1u << 24) << 8 | (any(3) ? 0xff : 0x80); }

enum { MOST = 40, W = 540, H = 640 };

/* Under Wine there is no blur on the graphics card. The host does it itself then, for which it reads
 * back what it has drawn, and now and then Wine gives it nothing. */
static BOOL wine;

/* Everything a view can be drawn with that reaches beyond it or changes what is in it. */
static void random_look(uint64_t id) {
    uint32_t f = 1 | (any(2) ? 4u : 0) | (any(3) ? 0 : 8u) | (any(3) ? 0 : 16u) | (any(4) ? 0 : 32u) | (any(4) ? 0 : 64u) | (any(3) ? 0 : 128u) | (any(5) ? 0 : 256u) | (!wine && any(8) == 0 ? 512u : 0) | (any(8) ? 0 : 2048u);
    op(BN_OP_LOOK, id);
    put32(f);
    put32(color());
    if (f & 4) for (int i = 0; i < 4; i++) putf(some(0, 20));
    if (f & 8) { put8(any(3)); for (int i = 0; i < 4; i++) putf(some(0, 5)); for (int i = 0; i < 4; i++) put32(color()); }
    if (f & 16) { put16(1); putf(some(-9, 9)); putf(some(-9, 9)); putf(some(0, 16)); putf(some(-2, 4)); put32(color()); put8(any(4) == 0); }
    if (f & 32) { put8(any(3)); putf(some(1, 4)); putf(some(0, 5)); put32(color()); }
    if (f & 64) putf(some(0, 1));
    if (f & 256) { putf(some(-20, 20)); putf(some(-20, 20)); putf(some(0.6, 1.3)); putf(some(0.6, 1.3)); putf(some(-40, 40)); putf(0); putf(0); putf(0.5); putf(0.5); }
    if (f & 512) putf(some(1, 5));
}

static void random_frame(uint64_t id) { frame(id, round(some(-20, 330)), round(some(-20, 420)), round(some(5, 260)), round(some(5, 200))); }

static void random_content(BnView *v, uint64_t id, uint32_t kind) {
    static const char *const words[] = {"One", "Two words", "A longer text that goes on over more than one line", "\xd7\xa9\xd7\x9c\xd7\x95\xd7\x9d", "g"};
    (void)v;
    if (kind == BN_KIND_TEXT) label(id, words[any(5)], any(3) ? NULL : "https://example.org");
    if (kind == BN_KIND_INPUT) field(id, any(2) == 0, words[any(5)]);
    if (kind == BN_KIND_CONTROL) control(id, BN_SWITCH, any(2), "");
    if (kind == BN_KIND_SCROLL) { op(BN_OP_CONTENT, id); put32(3); put8(1); put8(1); put8(1); op(BN_OP_EXTENT, id); putf(some(0, 600)); putf(some(0, 900)); }
}

static void random_change(void) {
    static const uint32_t kinds[] = {BN_KIND_VIEW, BN_KIND_VIEW, BN_KIND_VIEW, BN_KIND_TEXT, BN_KIND_TEXT, BN_KIND_SCROLL, BN_KIND_INPUT, BN_KIND_CONTROL};
    uint64_t id = 2 + any(MOST);
    BnView *v = bn_find(id);
    if (!v) {
        uint32_t kind = kinds[any(ARRAYSIZE(kinds))];
        uint64_t parent = 1;
        for (int i = 0; i < 4; i++) { BnView *p = bn_find(2 + any(MOST)); if (p && p->depth < 5 && (p->kind == BN_KIND_VIEW || p->kind == BN_KIND_SCROLL)) { parent = p->id; break; } }
        create(id, parent, 0, kind, 0);
        random_frame(id);
        random_look(id);
        random_content(v, id, kind);
        return;
    }
    switch (any(8)) {
    case 0: op(BN_OP_REMOVE, id); break;
    case 1: case 2: random_frame(id); break;
    case 3: case 4: random_look(id); break;
    case 5: random_content(v, id, v->kind); break;
    case 6: op(BN_OP_MOVE, id); put64(v->prev && v->prev->prev ? v->prev->prev->id : 0); break;
    default: if (v->kind == BN_KIND_SCROLL) { op(BN_OP_SCROLL_TO, id); putf(some(0, 300)); putf(some(0, 500)); put8(0); } else random_frame(id);
    }
}

static BOOL is_like(uint32_t a, uint32_t b) {
    for (int k = 0; k < 24; k += 8) if (abs((int)(a >> k & 255) - (int)(b >> k & 255)) > 24) return FALSE;
    return TRUE;
}

/* How many dots are wrong, and where the first one is. The edge of a round shape that is painted in
 * parts may be cut into other triangles and come to lie a dot or two aside, so a color counts as right
 * if it is that close. */
static int apart(BnPixmap a, BnPixmap b, int *x, int *y) {
    int n = 0;
    for (int i = 0; i < a.w * a.h; i++) {
        BOOL found = FALSE;
        for (int k = 0; k < 25 && !found; k++) {
            int at_x = i % a.w + (k + 2) % 5 - 2, at_y = i / a.w + (k / 5 + 2) % 5 - 2;
            found = at_x >= 0 && at_y >= 0 && at_x < a.w && at_y < a.h && is_like(a.bits[i], b.bits[at_y * a.w + at_x]);
        }
        if (!found && !n++) { *x = i % a.w; *y = i / a.w; }
    }
    return n;
}

static int different(BnPixmap a, BnPixmap b) {
    int n = 0;
    for (int i = 0; i < a.w * a.h; i++) n += !is_like(a.bits[i], b.bits[i]);
    return n;
}

/* A view paints nowhere but in the area it is known to cover, or what it leaves there would stay. */
static void inside_areas(void) {
    int beyond = 0;
    char first[200] = "";
    seed = 7;
    for (uint32_t i = 0; i < 8 * rounds; i++) {
        begin();
        create(1, 0, 0, BN_KIND_VIEW, 0); frame(1, 0, 0, W, H); ground(1, 0xffffffff);
        create(2, 1, 0, BN_KIND_VIEW, 0); frame(2, round(some(100, 300)), round(some(100, 400)), round(some(2, 90)), round(some(2, 20))); random_look(2);
        end();
        paint();
        BnPixmap p = on_window(0, 0, W, H);
        BnView *v = bn_find(2);
        int off = 0, x = 0, y = 0;
        for (int k = 0; k < p.w * p.h; k++) {
            float at_x = ((float)(k % p.w) + 0.5f) / bn_host.scale, at_y = ((float)(k / p.w) + 0.5f) / bn_host.scale;
            BOOL in = at_x > v->area.left - 1 && at_y > v->area.top - 1 && at_x < v->area.right + 1 && at_y < v->area.bottom + 1;
            if (!in && (p.bits[k] & 0xffffff) != 0xffffff && !off++) { x = k % p.w; y = k / p.w; }
        }
        free(p.bits);
        const BnLook *l = &v->look;
        if (off && !beyond++) snprintf(first, sizeof first, "%d dots from %d,%d on, of %g x %g at %g,%g, border %d %g %g %g %g, round %g %g %g %g, outline %d %g %g", off, x, y, v->frame.w, v->frame.h, v->frame.x, v->frame.y,
            l->border_style, l->border.top, l->border.right, l->border.bottom, l->border.left, l->radius[0], l->radius[1], l->radius[2], l->radius[3], l->outline_style, l->outline_width, l->outline_offset);
        remove_all();
    }
    check("a view paints nothing outside of its area", !beyond, "%d of %u do: %s", beyond, 8 * rounds, first);
}

static void random_pictures(void) {
    seed = 1;
    int wrong = 0, aside = 0, partly = 0, all = 0, x = 0, y = 0;
    uint32_t bad_seed = 0;
    double much = 0;
    begin(); create(1, 0, 0, BN_KIND_VIEW, 0); frame(1, 0, 0, W, H); ground(1, 0xffffffff); end();
    for (uint32_t round = 0; round < 20 * rounds && wrong < 40; round++) {
        uint32_t from = seed;
        for (int k = 0; k < 4; k++) {
            begin();
            for (uint32_t n = 1 + any(3); n; n--) random_change();
            end();
            paint();
            if (k < 2) continue; /* after a whole picture the next one is whole, too */
            all++;
            partly += bn_painted < 1;
            much += bn_painted;
        }
        BnPixmap bits = on_window(0, 0, W, H), whole = shot(0, 0, W, H);
        /* What is left are a few dots at the corners of borders, which Wine puts together from triangles. */
        wrong = apart(bits, whole, &x, &y);
        aside = max(aside, different(bits, whole));
        if (wrong) bad_seed = from;
        free(bits.bits);
        free(whole.bits);
    }
    check("a window painted bit by bit looks like one painted at once", wrong < 40, "%d dots differ, the first at %d,%d, after seed %u", wrong, x, y, bad_seed);
    check("but for the edges of a few round shapes", aside < 300 * bn_host.scale, "%d dots differ", aside);
    check("and it is much less to paint", partly > all / 2, "%d of %d", partly, all);
    printf("      %d of %d pictures were painted in part, %.0f %% of the window on average; at most %d dots lay aside\n", partly, all, 100 * much / all, aside);
    remove_all();
}

/* Two pictures, after which only what changes is painted. */
static void settle(void) {
    for (int i = 0; i < 3; i++) { bn_redraw(bn_find(1)); paint(); }
    bn_dirty();
    paint();
    begin(); ground(2, 0xffffffff); end(); paint();
    begin(); ground(2, 0xfffffeff); end(); paint();
}

static void small_changes(void) {
    begin();
    create(1, 0, 0, BN_KIND_VIEW, 0); frame(1, 0, 0, W, H); ground(1, 0xf0f0f0ff);
    create(2, 1, 0, BN_KIND_VIEW, 0); frame(2, 10, 10, 50, 50);
    create(3, 1, 2, BN_KIND_VIEW, 0); frame(3, 470, 570, 50, 50); ground(3, 0x3366ccff);
    create(4, 1, 3, BN_KIND_INPUT, 0); frame(4, 200, 200, 120, 30); field(4, FALSE, "text");
    create(5, 1, 4, BN_KIND_CONTROL, 0); frame(5, 300, 10, 20, 20); control(5, BN_SPINNER, 0, "");
    create(6, 1, 5, BN_KIND_CONTROL, 0); frame(6, 200, 400, 100, 30); control(6, BN_BUTTON, 0, "Real");
    end();
    said(0);
    settle();
    begin(); ground(2, 0xff0000ff); end(); paint();
    begin(); ground(2, 0x00ff00ff); end(); paint();
    check("a small view that changes is all that is painted", bn_painted < 0.02, "%.3f of the window", bn_painted);
    begin(); ground(2, 0xff0000ff); ground(3, 0xff0000ff); end(); paint();
    begin(); ground(2, 0x00ff00ff); ground(3, 0x00ff00ff); end(); paint();
    check("two in far corners do not take what is between them", bn_painted < 0.04, "%.3f of the window", bn_painted);
    for (int i = 0; i < 6; i++) said_for(20, 0);
    check("a spinner that turns costs little", bn_painted < 0.02, "%.3f of the window", bn_painted);
    BnPixmap button = on_window(200, 400, 100, 30), page = on_window(100, 500, 1, 1);
    int ink = 0;
    for (int i = 0; i < button.w * button.h; i++) ink += (button.bits[i] & 0xffffff) != (page.bits[0] & 0xffffff);
    check("a control of Windows stays where it is meanwhile", ink > button.w * button.h / 2, "%d dots", ink);
    free(button.bits);
    free(page.bits);
    begin(); frame(2, 180, 380, 60, 60); end(); said_for(60, 0);
    check("one that comes to lie behind something is drawn", bn_find(6)->control->shown, "it is not");
    remove_all();
}

/* Something comes to cover a part of a control, which is drawn from then on, and in all of its place. Windows
 * has to hear of that place, and not only of what covers it. */
static void half_covered(void) {
    begin();
    create(1, 0, 0, BN_KIND_VIEW, 0); frame(1, 0, 0, W, H); ground(1, 0xf0f0f0ff);
    create(2, 1, 0, BN_KIND_VIEW, 0); frame(2, 10, 10, 50, 50);
    create(6, 1, 2, BN_KIND_CONTROL, 0); frame(6, 200, 400, 100, 30); control(6, BN_BUTTON, 0, "Real");
    create(7, 1, 6, BN_KIND_VIEW, 0); frame(7, 400, 400, 60, 60); ground(7, 0x3366ccff);
    end();
    said(0);
    settle();
    begin(); ground(2, 0xff0000ff); end(); paint();
    int before = bn_told_parts;
    begin(); frame(7, 250, 390, 100, 60); end(); paint();
    int covered = bn_told_parts;
    BnPixmap half = on_window(205, 405, 40, 20);
    int ink = 0;
    for (int i = 0; i < half.w * half.h; i++) ink += (half.bits[i] & 0xffffff) != 0xf0f0f0;
    check("a control that is covered in part shows where it is not", bn_find(6)->control->own && covered == 0 && ink > half.w * half.h / 2, "%d parts, %d dots", covered, ink);
    free(half.bits);
    settle();
    begin(); frame(7, 400, 400, 60, 60); end(); paint();
    check("and is a window again when nothing covers it", !bn_find(6)->control->own && bn_told_parts == 0, "%d parts", bn_told_parts);
    check("where Windows hears of the changed parts alone", before == 1, "%d parts", before);
    remove_all();
}

/* A part of what is blurred cannot be painted alone: it needs what is around that part. */
static void blurred(void) {
    int wrong = 1, x = 0, y = 0;
    float much = 0;
    begin();
    create(1, 0, 0, BN_KIND_VIEW, 0); frame(1, 0, 0, W, H); ground(1, 0xf0f0f0ff);
    create(2, 1, 0, BN_KIND_VIEW, 0); frame(2, 100, 100, 120, 120);
    op(BN_OP_LOOK, 2); put32(1 | 512); put32(0x3366ccff); putf(6);
    create(3, 2, 0, BN_KIND_VIEW, 0); frame(3, 10, 10, 20, 20); ground(3, 0xffffffff);
    create(4, 1, 2, BN_KIND_VIEW, 0); frame(4, 200, 200, 60, 60); ground(4, 0x00000080);
    end();
    for (int i = 0; i < (wine ? 12 : 1) && wrong; i++) {
        begin(); frame(4, 200, 200, 60, 60); ground(3, 0xffffffff); end(); paint();
        begin(); frame(4, 210, 210, 60, 60); end(); paint();
        begin(); frame(4, 215, 215, 50, 50); ground(3, 0xff0000ff); end(); paint();
        much = bn_painted;
        BnPixmap bits = on_window(0, 0, W, H), whole = shot(0, 0, W, H);
        wrong = apart(bits, whole, &x, &y);
        free(bits.bits);
        free(whole.bits);
    }
    check("something blurred is painted as a whole when a part of it changes", !wrong, "%d dots differ, the first at %d,%d", wrong, x, y);
    if (!wine) check("and nothing else", much < 0.3, "%.2f of the window", much);
    remove_all();
}

/* At 144 dots an inch, a clip can end in the middle of a row. Which side gets the row must not depend
 * on where the part that is painted begins, not even in something that is drawn apart to be faded. */
static void cut_between_dots(void) {
    begin();
    create(1, 0, 0, BN_KIND_VIEW, 0); frame(1, 0, 0, W, H); ground(1, 0xffffffff);
    create(2, 1, 0, BN_KIND_VIEW, 0); frame(2, 21, 21, 101, 101);
    /* The shadow reaches far above it, so that what is drawn apart begins where the part does. */
    op(BN_OP_LOOK, 2); put32(1 | 16 | 64 | 128); put32(0x3366ccff); put16(1); putf(0); putf(0); putf(12); putf(0); put32(0x00000040); put8(0); putf(0.5);
    create(3, 2, 0, BN_KIND_VIEW, 0); frame(3, -10, -10, 121, 121); ground(3, 0x000000ff);
    create(4, 1, 2, BN_KIND_VIEW, 0); frame(4, 60, 0, 10, 10);
    end();
    int wrong = 0, partly = 0, at = 0, x = 0, y = 0;
    for (int i = 0; i < 30 && !wrong; i++) {
        /* The first picture after a whole one is whole, too. */
        for (int k = 0; k < 2; k++) {
            begin(); frame(4, 60, i, 10, 10); ground(4, k ? 0x00ff0001 : 0xff000001); /* hardly to be seen */ end(); paint();
        }
        partly += bn_painted < 1;
        BnPixmap bits = on_window(0, 0, W, H), whole = shot(0, 0, W, H);
        for (int k = bits.w * bits.h - 1; k >= 0; k--) if (!is_like(bits.bits[k], whole.bits[k])) { wrong++; x = k % bits.w; y = k / bits.w; at = i; }
        free(bits.bits);
        free(whole.bits);
    }
    check("where a clip ends does not depend on what is painted", !wrong && partly > 20, "%d dots differ, the first at %d,%d, in picture %d; %d painted in part", wrong, x, y, at, partly);
    remove_all();
}

void page_parts(void) {
    wine = GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "wine_get_version") != NULL;
    SetForegroundWindow(bn_host.window);
    hand_to(538, 638);
    said(ANY);
    small_changes();
    half_covered();
    inside_areas();
    cut_between_dots();
    random_pictures();
    blurred();
}
