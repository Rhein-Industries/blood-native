/* What few boxes and letters have, for checks/host.c: random ones, and what they do to the picture and the
 * pointer. Included there once. */

/* ---- random ones ---- */

static void filters(void) {
    uint32_t n = roll(4);
    u16((uint16_t)n);
    while (n--) {
        uint8_t kind = (uint8_t)(quick ? 1 : roll(4));
        u8(kind);
        for (int i = 0; i < (kind == 1 ? 20 : kind == 2 ? 3 : 1); i++) f32(kind == 1 ? (float)g_rand_double_range(dice, -1, 1) : one_in(20) ? number() : (float)roll(6));
        if (kind == 2) u32(g_rand_int(dice));
    }
}
static void easing(void) { f32(0.4f); f32(0); f32(0.2f); f32(1); }
static void gradient(void) { u8((uint8_t)roll(4)); f32(number()); f32(0.5f); f32(number()); u8((uint8_t)roll(2)); stops(); }

/* The groups of a look from 0x4000 on, for the bits of `f`. */
static void rare(uint32_t f) {
    if (f & 0x4000) filters();
    if (f & 0x8000) filters();
    if (f & 0x10000) u8((uint8_t)roll(30));
    if (f & 0x20000) {
        uint8_t kind = (uint8_t)roll(4);
        u8(kind);
        if (!kind) for (int i = 0; i < 12; i++) f32(i < 8 && i % 2 ? (float)roll(2) / 2 : one_in(10) ? number() : (float)roll(20));
        else { uint32_t n = roll(6); u16((uint16_t)n); for (uint32_t i = 0; i < 4 * n; i++) f32(i % 2 ? (float)roll(3) / 2 : one_in(10) ? number() : 0); }
    }
    if (f & 0x40000) gradient();
    if (f & 0x80000) { uint32_t n = roll(5); u16((uint16_t)n); while (n--) { u8((uint8_t)roll(12)); f32(one_in(9) ? number() : (float)roll(90)); } }
    if (f & 0x100000) f32(one_in(9) ? number() : 400);
    if (f & 0x200000) { u8((uint8_t)roll(5)); f32(one_in(9) ? number() : 300); f32((float)roll(20)); easing(); u32(roll(3)); f32((float)roll(3) * 20); }
    if (f & 0x400000) {
        uint32_t n = roll(3);
        u16((uint16_t)n);
        while (n--) { f32(one_in(9) ? number() : 40); f32((float)roll(9)); u32(g_rand_int(dice) & 0x2ff); easing(); f32(one_in(2) ? 0 : one_in(9) ? number() : 200); f32(one_in(9) ? number() : 20); f32(one_in(9) ? number() : 1); }
    }
    if (f & 0x800000) u32(g_rand_int(dice));
}

static void rare_letters(void) {
    uint32_t f = g_rand_int(dice) & 0x1fff;
    static const char *const tags[] = {"tnum", "ss01", "x", "a\"b;", "wght"};
    u32(f);
    if (f & 1) { u32(g_rand_int(dice)); u8((uint8_t)roll(6)); f32(one_in(9) ? number() : (float)roll(4)); u8((uint8_t)roll(2)); f32(one_in(9) ? number() : 3); }
    if (f & 2) { uint32_t n = roll(3); u16((uint16_t)n); while (n--) { f32(2); f32(one_in(9) ? number() : 1); f32((float)roll(4)); u32(g_rand_int(dice)); } }
    if (f & 4) { u8((uint8_t)roll(9)); f32(one_in(9) ? number() : 3); }
    if (f & 8) f32(one_in(9) ? number() : 20);
    if (f & 16) { uint32_t n = roll(3); u16((uint16_t)n); while (n--) { str(tags[roll(5)]); u32(roll(3)); } }
    if (f & 32) { uint32_t n = roll(3); u16((uint16_t)n); while (n--) { str(tags[roll(5)]); f32(one_in(9) ? number() : 400); } }
    if (f & 64) u32(g_rand_int(dice));
    if (f & 128) u32(g_rand_int(dice));
}

/* ---- what they do ---- */

/* A view of 40 by 40 points in one color, and the groups that `f` names, which the caller writes behind it. */
static void tile(uint64_t id, uint64_t parent, uint64_t after, float x, float y, uint32_t color, uint32_t f) {
    create(id, parent, after, BN_KIND_VIEW, 0);
    place(id, x, y, 40, 40);
    tell(BN_OP_LOOK); u64(id); u32(1 | f); u32(color);
}

/* As dot_at, but for the shades that a renderer rounds to. */
static gboolean near_to(uint32_t a, uint32_t b) {
    for (int s = 0; s < 24; s += 8) if (abs((int)((a >> s) & 0xff) - (int)((b >> s) & 0xff)) > 3) return FALSE;
    return TRUE;
}

static void rare_words(uint64_t id, float x, float y, uint8_t cut, float at, uint32_t f) {
    create(id, 1, 0, BN_KIND_TEXT, 0);
    place(id, x, y, 60, 40);
    letters(id, 0, FALSE, "HHHHHHHHHHHHHHHH");
    /* The length of the content grows by what follows. */
    guint head = started + 4 + 8;
    u8(cut); f32(at); u16(f ? 1 : 0);
    if (f) { u32(0); u32(f); }
    if (f & 2) { u16(1); f32(0); f32(20); f32(0); u32(0xff0000ff); }
    uint32_t len = out->len - head - 4;
    memcpy(out->data + head, &len, 4);
}
static void seal(void) { guint head = started + 4 + 8; uint32_t len = out->len - head - 4; memcpy(out->data + head, &len, 4); }

static int count_of(uint32_t color, int x, int y, int w, int h) {
    int n = 0;
    for (int i = x; i < x + w; i++) for (int k = y; k < y + h; k++) n += near_to(dot_at(i, k), color);
    return n;
}

static void rare_pictures(void) {
    begin();
    create(1, 0, 0, BN_KIND_VIEW, 0); place(1, 0, 0, 400, 400); box(1, 0xffffffff, 0, 0, FALSE);
    /* A matrix that swaps red and blue. */
    static const float swap[20] = {0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 1, 0};
    tile(2, 1, 0, 0, 0, 0xff0000ff, 0x4000); u16(1); u8(1); for (int i = 0; i < 20; i++) f32(swap[i]);
    /* A shadow of what is drawn, a copy of the box to its right. */
    tile(3, 1, 2, 50, 0, 0xff0000ff, 0x4000); u16(1); u8(2); f32(45); f32(0); f32(0); u32(0x00ff00ff);
    /* The lower left half, and the middle. */
    tile(4, 1, 3, 150, 0, 0xff0000ff, 0x20000); u8(1); u16(3); f32(0); f32(0); f32(0); f32(0); f32(0); f32(0); f32(0); f32(1); f32(0); f32(1); f32(0); f32(1);
    tile(5, 1, 4, 200, 0, 0xff0000ff, 0x20000); u8(0); for (int i = 0; i < 4; i++) { f32(0); f32(0.25f); } for (int i = 0; i < 4; i++) f32(0);
    /* Opaque at the left, clear at the right. */
    tile(6, 1, 5, 250, 0, 0xff0000ff, 0x40000); u8(0); f32(90); f32(0); f32(0); u8(0); u16(4); u32(0xff); f32(0); u32(0xff); f32(0.5f); u32(0); f32(0.5f); u32(0); f32(1);
    /* What is behind two views further out, with the colors swapped. */
    tile(7, 1, 6, 0, 50, 0xff0000ff, 0);
    create(8, 1, 7, BN_KIND_VIEW, 0); place(8, 0, 50, 100, 100);
    create(9, 8, 0, BN_KIND_VIEW, 0); place(9, 0, 0, 100, 100);
    create(10, 9, 0, BN_KIND_VIEW, 0); place(10, 20, 0, 40, 40);
    tell(BN_OP_LOOK); u64(10); u32(0x8000); u16(1); u8(1); for (int i = 0; i < 20; i++) f32(swap[i]);
    /* Yellow over cyan leaves green. */
    tile(11, 1, 8, 100, 50, 0x00ffffff, 0);
    tile(12, 1, 11, 120, 50, 0xffff00ff, 0x10000); u8(BN_BLEND_MULTIPLY);
    /* Turned to its back, and with a back that does not show. */
    tile(13, 1, 12, 200, 50, 0xff0000ff, 0x80000); u16(1); u8(BN_STEP_ROTATE_Y); f32(180);
    tile(14, 1, 13, 250, 50, 0xff0000ff, 0x80000 | 0x4000000); u16(1); u8(BN_STEP_ROTATE_Y); f32(180);
    /* Corners that bend gradually leave less of the box where they begin, more in the middle of the bend. */
    create(15, 1, 14, BN_KIND_VIEW, 0); place(15, 0, 160, 100, 100);
    tell(BN_OP_LOOK); u64(15); u32(1 | 4 | 0x2000000); u32(0xff0000ff); for (int i = 0; i < 4; i++) f32(30);
    end();
    shoot();
    check(near_to(dot_at(20, 20), 0x0000ff), "a filter changes colors");
    check(near_to(dot_at(70, 20), 0xff0000) && near_to(dot_at(115, 20), 0x00ff00), "a drop shadow falls beside what is drawn");
    check(near_to(dot_at(155, 35), 0xff0000) && near_to(dot_at(185, 5), 0xffffff), "a box is cut to a polygon");
    check(near_to(dot_at(220, 20), 0xff0000) && near_to(dot_at(205, 20), 0xffffff) && near_to(dot_at(220, 35), 0xffffff), "and to a part of itself");
    check(near_to(dot_at(260, 20), 0xff0000) && near_to(dot_at(280, 20), 0xffffff), "a mask lets through what it covers");
    check(near_to(dot_at(10, 70), 0xff0000) && near_to(dot_at(30, 70), 0x0000ff) && near_to(dot_at(50, 70), 0xffffff), "a backdrop filters what is behind the views around it");
    check(near_to(dot_at(110, 70), 0x00ffff) && near_to(dot_at(130, 70), 0x00ff00) && near_to(dot_at(150, 70), 0xffff00), "a box mixes with what is behind it");
    check(near_to(dot_at(220, 70), 0xff0000) && near_to(dot_at(270, 70), 0xffffff), "a box that is turned away shows its back, or nothing");
    int smooth = 0;
    for (int i = 0; i < 40; i++) smooth += near_to(dot_at(i, 161), 0xff0000);
    begin(); tell(BN_OP_LOOK); u64(15); u32(1 | 4); u32(0xff0000ff); for (int i = 0; i < 4; i++) f32(30); end();
    shoot();
    int round = 0;
    for (int i = 0; i < 40; i++) round += near_to(dot_at(i, 161), 0xff0000);
    if (!(smooth > 0 && smooth < round)) fprintf(stderr, "      %d and %d points of the edge\n", smooth, round);
    check(smooth > 0 && smooth < round, "corners can begin to bend earlier");
    /* What was behind changes, and what is in front of it follows. */
    begin(); tell(BN_OP_LOOK); u64(7); u32(1); u32(0x00ff00ff); end();
    shoot();
    gboolean follows = near_to(dot_at(30, 70), 0x00ff00);
    begin(); tell(BN_OP_LOOK); u64(7); u32(1); u32(0x0000ffff); end();
    shoot();
    check(follows && near_to(dot_at(30, 70), 0xff0000), "a backdrop follows what is behind it");
    begin(); remove_it(10); remove_it(12); end();
    shoot();
    check(near_to(dot_at(30, 70), 0x0000ff) && near_to(dot_at(130, 70), 0x00ffff) && bn_stage->behind == 0, "and leaves nothing when it goes");
    begin(); remove_it(1); end();
    drain(0);
}

/* A look with a color and a border of `line` points in blue, and what the caller writes behind it. */
static void lined(uint64_t id, uint32_t color, uint32_t f, uint8_t style, float line) {
    tell(BN_OP_LOOK); u64(id); u32(9 | f); u32(color);
    u8(style); for (int i = 0; i < 4; i++) f32(line); for (int i = 0; i < 4; i++) u32(0x0000ffff);
}
static void shadow(float x, float y, float blur, float spread, uint32_t color, uint8_t inset) { u16(1); f32(x); f32(y); f32(blur); f32(spread); u32(color); u8(inset); }

/* Shadows and borders where they are easily wrong. */
static void rare_edges(void) {
    begin();
    create(1, 0, 0, BN_KIND_VIEW, 0); place(1, 0, 0, 400, 400); box(1, 0xffffffff, 0, 0, FALSE);
    create(2, 1, 0, BN_KIND_VIEW, 0); place(2, 0, 0, 40, 40); lined(2, 0xffffffff, 16, BN_LINE_SOLID, 5); shadow(0, 0, 0, 5, 0xff0000ff, 1);
    /* Its shadow turns with it: it is 10 wider, so that its corner comes 14 further out than that of the box. */
    create(3, 1, 2, BN_KIND_VIEW, 0); place(3, 100, 40, 40, 40);
    tell(BN_OP_LOOK); u64(3); u32(1 | 16 | 256); u32(0xffffffff); shadow(0, 0, 0, 10, 0xff0000ff, 0);
    f32(0); f32(0); f32(1); f32(1); f32(45); f32(0); f32(0); f32(0.5f); f32(0.5f);
    /* One in a view that is turned. */
    create(4, 1, 3, BN_KIND_VIEW, 0); place(4, 200, 40, 40, 40);
    create(5, 4, 0, BN_KIND_VIEW, 0); place(5, 0, 0, 40, 40); tell(BN_OP_LOOK); u64(5); u32(1 | 16); u32(0xffffffff); shadow(0, 0, 0, 10, 0xff0000ff, 0);
    create(6, 1, 4, BN_KIND_VIEW, 0); place(6, 300, 0, 60, 60); lined(6, 0xffffffff, 0, BN_LINE_DASHED, 4);
    /* A picture so wide that nobody can have meant it, and one far beside its box. */
    create(7, 1, 6, BN_KIND_IMAGE, 0); place(7, 0, 100, 20, 20);
    tell(BN_OP_CONTENT); u64(7); u32(13 + (uint32_t)strlen(DOT) + 17); u8(BN_FIT_NONE); u32(0); f32(1); str(DOT); f32(1e7f); f32(0); f32(0); f32(0); u8(0);
    tile(8, 1, 7, 0, 150, 0xff0000ff, 0);
    end();
    shoot();
    check(near_to(dot_at(2, 20), 0x0000ff) && near_to(dot_at(7, 20), 0xff0000) && near_to(dot_at(13, 20), 0xffffff), "a shadow inside a box begins where its border ends");
    /* The corner of the box is 28 points from its middle at 120, 60, that of the shadow 42. */
    check(near_to(dot_at(120, 60 - 38), 0xff0000) && near_to(dot_at(100, 40), 0xff0000) == near_to(dot_at(140, 40), 0xff0000) && near_to(dot_at(96, 36), 0xffffff), "the shadow of a box that is turned is turned, too");
    begin(); tell(BN_OP_LOOK); u64(4); u32(256); f32(0); f32(0); f32(1); f32(1); f32(45); f32(0); f32(0); f32(0.5f); f32(0.5f); end();
    shoot();
    check(near_to(dot_at(220, 60 - 38), 0xff0000) && near_to(dot_at(196, 36), 0xffffff), "also when a view around it turns");
    int line = 0, gaps = 0;
    for (int i = 0; i < 60; i++) { line += near_to(dot_at(300 + i, 1), 0x0000ff); gaps += near_to(dot_at(300 + i, 1), 0xffffff); }
    check(line > 15 && gaps > 15 && near_to(dot_at(302, 1), 0x0000ff), "a border can be dashed, from the corner on");
    check(near_to(dot_at(20, 170), 0xff0000), "a picture far beside its box does not stop what comes after it");
    begin(); remove_it(1); end();
    drain(0);
}

static void rare_texts(void) {
    begin();
    create(1, 0, 0, BN_KIND_VIEW, 0); place(1, 0, 0, 400, 400); box(1, 0xffffffff, 0, 0, FALSE);
    rare_words(2, 0, 0, BN_CUT_CLIP, 0, 0);
    rare_words(3, 100, 0, BN_CUT_END, 1, 0);
    rare_words(4, 200, 0, BN_CUT_CLIP, 0, 2);
    create(9, 1, 0, BN_KIND_TEXT, 0); place(9, 300, 0, 60, 40); letters(9, 0, FALSE, "HH HHHHHHHHHHHH"); u8(BN_CUT_CLIP); f32(0); u16(0); seal();
    rare_words(5, 0, 60, BN_CUT_CLIP, 0, 256);
    /* Red and blue behind letters that are clear, through which they show. */
    create(6, 1, 0, BN_KIND_TEXT, 0); place(6, 100, 60, 60, 40); letters(6, 0, FALSE, "HHHH");
    u8(0); f32(0); u16(1); u32(0); u32(256); seal();
    tell(BN_OP_LOOK); u64(6); u32(1 | 0x1000000); u32(0xff0000ff);
    /* A line of its own, 4 points thick and 6 below the letters. */
    create(7, 1, 0, BN_KIND_TEXT, 0); place(7, 200, 60, 60, 40); letters(7, 0, FALSE, "HHHH");
    out->data[started + 4 + 8 + 4 + 7 + 4 + 4 + 4 + 4 + 4 + 4 + 2 + 1 + 4 + 4] = 1; /* underlined */
    u8(0); f32(0); u16(1); u32(0); u32(1); u32(0x0000ffff); u8(BN_FORM_SOLID); f32(4); u8(1); f32(6); seal();
    /* All of it is selected, on yellow. */
    create(8, 1, 0, BN_KIND_TEXT, 0); place(8, 0, 120, 60, 40); letters(8, 0, TRUE, "HHHH");
    u8(0); f32(0); u16(1); u32(0); u32(64); u32(0xffff00ff); seal();
    end();
    drain(0);
    gboolean mouse = has_input();
    if (mouse) { point_at(8, 10, 10); for (int i = 0; i < 3; i++) click(1); }
    shoot();
    int l, r;
    ink(0, 100, 0, 40, &l, &r);
    check(r > 57 && r <= 60, "a text can be cut without a sign");
    ink(300, 360, 0, 40, &l, &r);
    check(r > 357 && r <= 360, "in the middle of a word that comes after others, too");
    check(count_of(0xffffff, 100, 0, 60, 20) == 60 * 20 && count_of(0xffffff, 100, 20, 60, 20) < 60 * 20, "a text can stand at the bottom of its box");
    check(count_of(0xff0000, 200, 18, 60, 22) == 0 && count_of(0xff0000, 200, 0, 60, 40) == 0, "what is cut off has no shadow either");
    check(count_of(0xffffff, 0, 60, 60, 40) == 60 * 40, "letters can be clear");
    /* Every dot is red or on the way there from white. */
    int red = 0, other = 0;
    for (int x = 100; x < 160; x++) for (int y = 60; y < 100; y++) { uint32_t c = dot_at(x, y); red += (c & 0xffff) < 0x8000; other += c >> 16 < 0xf0; }
    if (!(red > 40 && red < 60 * 20 && !other)) fprintf(stderr, "      %d red and %d others\n", red, other);
    check(red > 40 && red < 60 * 20 && !other, "a background can show through the letters alone");
    int blue = count_of(0x0000ff, 200, 60, 60, 40);
    check(blue > 30 * 4 - 40 && blue < 60 * 5, "a line under a text can have its own color, place and thickness");
    int yellow = count_of(0xffff00, 0, 120, 60, 40), dark = 0;
    for (int x = 0; x < 60; x++) for (int y = 120; y < 160; y++) dark += dot_at(x, y) >> 16 < 0x40;
    if (!(yellow > 200 && dark > 40)) fprintf(stderr, "      %d yellow and %d dark\n", yellow, dark);
    check(mouse && yellow > 200 && dark > 40, "what is selected can have its own color behind the letters");
    begin(); remove_it(1); end();
    drain(0);
}

/* GTK's label, which lets a text be selected, and the text that is drawn elsewhere have to agree on where a letter is. */
static void rare_labels(void) {
    int left[2][2], right[2][2];
    begin();
    create(1, 0, 0, BN_KIND_VIEW, 0); place(1, 0, 0, 400, 400); box(1, 0xffffffff, 0, 0, FALSE);
    for (uint64_t i = 0; i < 4; i++) {
        create(2 + i, 1, i ? 1 + i : 0, BN_KIND_TEXT, 0); place(2 + i, i % 2 ? 200 : 0, i < 2 ? 0 : 200, 120, 150);
        letters(2 + i, i < 2 ? BN_ALIGN_JUSTIFY : 0, i % 2, "one two three fourteen five six seven eight nine ten");
        out->data[started + 4 + 8 + 4 + 6] = 1; /* it breaks lines */
        if (i > 1) { u8(0); f32(0); u16(1); u32(0); u32(8); f32(30); seal(); }
    }
    end();
    shoot();
    for (int row = 0; row < 2; row++) for (int k = 0; k < 2; k++) ink(k * 200, k * 200 + 130, row * 200, 18, &left[row][k], &right[row][k]);
    if (g_getenv("BN_SHOW")) fprintf(stderr, "      %d-%d %d-%d, %d-%d %d-%d\n", left[0][0], right[0][0], left[0][1], right[0][1], left[1][0], right[1][0], left[1][1], right[1][1]);
    check(right[0][0] > 116 && abs(right[0][1] - 200 - right[0][0]) < 3, "a text that can be selected has both edges straight, too");
    check(left[1][0] >= 30 && abs(left[1][1] - 200 - left[1][0]) < 3 && abs(right[1][1] - 200 - right[1][0]) < 3, "and starts as far in");
    begin(); remove_it(1); end();
    drain(0);
}

/* A link in lines of which only the first two show, in a box that is higher than those. */
static void rare_links(void) {
    static const char words[] = "one two three four five six seven eight nine ten", url[] = "https://example.org/";
    begin();
    create(1, 0, 0, BN_KIND_TEXT, 0); place(1, 0, 0, 60, 200);
    tell(BN_OP_CONTENT); u64(1); u32(0);
    u8(0); u32(2); u8(0); u8(1); u32(1); str(words); str(url);
    u32(0xff); f32(14); u16(0); u8(0); f32(0); f32(0); u8(0); u8(0); u32(0); str("");
    u8(BN_CUT_CLIP); f32(0); u16(0); seal();
    end();
    drain(50);
    BnView *v = bn_find(1);
    check(bn_link_at(v, 5, 25) && !strcmp(bn_link_at(v, 5, 25), url) && !bn_link_at(v, 5, 50), "a link on a line that is cut off is not there for the pointer");
    begin(); remove_it(1); end();
    drain(0);
}

/* Which view the pointer finds. */
static uint64_t found_at(float x, float y) {
    BnView *v = bn_owner(gtk_widget_pick(GTK_WIDGET(bn_stage), (double)x, (double)y, GTK_PICK_DEFAULT));
    return v ? v->id : 0;
}

static void rare_aim(void) {
    begin();
    create(1, 0, 0, BN_KIND_VIEW, 0); place(1, 0, 0, 400, 400);
    tile(2, 1, 0, 0, 0, 0xff0000ff, 0x20000); u8(1); u16(3); f32(0); f32(0); f32(0); f32(0); f32(0); f32(0); f32(0); f32(1); f32(0); f32(1); f32(0); f32(1);
    tile(3, 1, 2, 50, 0, 0xff0000ff, 0x8000000);
    create(4, 3, 0, BN_KIND_VIEW, 0); place(4, 0, 0, 20, 40);
    tile(5, 1, 3, 100, 0, 0xff0000ff, 0x10000000);
    create(6, 5, 0, BN_KIND_VIEW, 0); place(6, 0, 0, 20, 40);
    create(7, 1, 5, BN_KIND_VIEW, 0); place(7, 0, 100, 100, 0);
    end();
    drain(50);
    check(found_at(5, 35) == 2 && found_at(35, 5) == 1, "a press beside the shape of a box goes past it");
    check(found_at(60, 20) == 4 && found_at(80, 20) == 1, "a box can leave the presses to what is in it");
    check(found_at(110, 20) == 5, "or take all of them");
    check(found_at(50, 100) == 1, "a view without a height is not in the way");
    begin(); tell(BN_OP_LOOK); u64(5); u32(0); end();
    drain(50);
    check(found_at(110, 20) == 6, "until it gives them back");
    check(found_at(39.5f, 0.5f) == 1 && found_at(89.5f, 20) == 1 && found_at(90, 20) == 1, "a box ends before the point after its last");
    /* A card with round corners and a shadow, and a row in it that is wider. */
    begin();
    create(8, 1, 7, BN_KIND_VIEW, 0); place(8, 200, 100, 100, 100);
    tell(BN_OP_LOOK); u64(8); u32(1 | 16 | 128); u32(0xffffffff); shadow(0, 2, 4, 0, 0x80, 0);
    create(9, 8, 0, BN_KIND_VIEW, 0); place(9, -50, 20, 200, 20);
    end();
    drain(50);
    check(found_at(250, 130) == 9 && found_at(320, 130) == 1 && found_at(180, 130) == 1, "what a card with a shadow cuts off is not pressed beside it");
    begin(); remove_it(1); end();
    drain(0);
    if (!has_input()) return;
    /* A link may look different while it is held, which the core sees by the pointer. */
    begin();
    create(1, 0, 0, BN_KIND_TEXT, 0); place(1, 0, 0, 200, 30); wants(1, BN_WANTS_PRESS | BN_WANTS_HOVER | BN_WANTS_POINTER);
    const char *t = "HHHHHH", *to = "app:/1";
    tell(BN_OP_CONTENT); u64(1); u32(11 + 8 + (uint32_t)strlen(t) + (uint32_t)strlen(to) + 29);
    u8(0); u32(0); u8(0); u8(0); u32(1); str(t); str(to); u32(0xff); f32(14); u16(0); u8(0); f32(0); f32(0); u8(0); u8(0); u32(0); str("");
    end();
    drain(100);
    point_at(1, 10, 10);
    rest();
    click(1);
    gboolean down = FALSE, up = FALSE, link = FALSE, more = FALSE;
    double from = bn_now();
    while (!link && bn_now() - from < 3000) {
        Got g = next(100);
        if (g.kind == BN_EV_LINK) link = !strcmp(g.text, to);
        if (g.kind != BN_EV_POINTER || (g.code & 0xff) > 3) continue;
        if ((g.code & 0xff) == 0) { more |= down; down = TRUE; }
        if ((g.code & 0xff) == 2) { more |= up || !down; up = TRUE; }
    }
    check(down && up && link && !more, "a link tells when it is held, and then that it was followed");
    begin(); remove_it(1); end();
    drain(0);
}

/* A change that goes on: each group in its own time, on a curve or a spring, and what never ends. */
static void rare_motion(void) {
    begin();
    create(1, 0, 0, BN_KIND_VIEW, 0); place(1, 0, 0, 400, 400); box(1, 0xffffffff, 0, 0, FALSE);
    tile(2, 1, 0, 0, 0, 0xff0000ff, 0);
    tile(3, 1, 2, 100, 0, 0xff0000ff, 0x200000); u8(BN_KEYFRAMES_SPIN); f32(400); f32(0); f32(0); f32(0); f32(1); f32(1); u32(0); f32(0);
    tile(4, 1, 3, 200, 0, 0xff0000ff, 0x200000); u8(BN_KEYFRAMES_PULSE); f32(100); f32(0); f32(0); f32(0); f32(1); f32(1); u32(2); f32(0);
    end();
    drain(100);
    begin();
    tell(BN_OP_LOOK); u64(2);
    u32(1 | 64 | 8192 | 0x400000); u32(0x0000ffff); f32(0.5f);
    f32(4000); f32(0); u32(0x2ff); f32(0); f32(0); f32(1); f32(1); /* all in four seconds */
    u16(1); f32(40); f32(0); u32(BN_ANIMATE_COLORS); f32(0); f32(0); f32(1); f32(1); f32(0); f32(0); f32(1); /* but colors in 40 ms */
    end();
    drain(200);
    shoot_now();
    uint32_t c = dot_at(20, 20);
    if (!((c & 0xff) > 200 && (c & 0xff0000) >> 16 < 60)) fprintf(stderr, "      %06x\n", c);
    check((c & 0xff) > 200 && (c >> 16) < 100, "colors can take another time than the rest");
    int turned = 0;
    for (int i = 0; i < 12; i++) { drain(35); shoot_now(); turned += near_to(dot_at(101, 1), 0xffffff); }
    check(turned > 3, "a box that spins goes on by itself");
    double from = bn_now();
    while (bn_find(4)->play && bn_now() - from < 3000) drain(20);
    check(!bn_find(4)->play && gtk_widget_get_opacity(GTK_WIDGET(bn_find(4))) == 1, "and one that pulses twice comes to rest");
    /* The user wants less motion, and then more again. */
    GtkSettings *s = gtk_settings_get_default();
    g_object_set(s, "gtk-enable-animations", FALSE, NULL);
    drain(60);
    shoot();
    gboolean still = !bn_find(3)->play && near_to(dot_at(101, 1), 0xff0000);
    g_object_set(s, "gtk-enable-animations", TRUE, NULL);
    drain(20);
    check(still && bn_find(3)->play && !bn_find(5), "what goes on by itself stops when the user wants less motion, and begins again");
    begin(); remove_it(1); end();
    drain(0);

    BnLook l;
    bn_look_plain(&l);
    BnRare more = {0};
    BnTiming spring = {.props = BN_ANIMATE_TRANSFORM, .stiffness = 200, .damping = 10, .mass = 1};
    more.timings = &spring;
    more.n_timings = 1;
    l.rare = &more;
    float most = 0;
    double ms = 0;
    for (gboolean moves = TRUE; moves && ms < 20000; ms += 10) { moves = FALSE; most = MAX(most, bn_progress(&l, BN_ANIMATE_TRANSFORM, ms, &moves)); }
    check(most > 1.2f && most < 1.6f && ms > 500 && ms < 2000 && bn_progress(&l, BN_ANIMATE_COLORS, 0, &(gboolean){FALSE}) == 1, "a spring goes past its end and settles");
}

static void rare_all(void) {
    rare_pictures();
    rare_edges();
    rare_texts();
    rare_labels();
    rare_links();
    rare_aim();
    rare_motion();
}
