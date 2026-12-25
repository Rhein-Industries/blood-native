/* Views for checks/reader.py, which looks at them the way a screen reader does. */

enum { SAID_HIDDEN = 2, SAID_SKIPPED = 0x1000, SAID_ONE = 0x2000, SAID_LIVE = 0x4000, SAID_CURRENT = 0x8000, SAID_POPUP = 0x10000, SAID_MORE = 0x20000, SAID_ACTS = 0x40000, SAID_ID = 0x80000, SAID_TEXT = 0x100000 };

/* A view with a role, which is said when it is made. */
static void shown(uint64_t id, uint64_t parent, uint64_t after, uint32_t kind, uint8_t role) {
    tell(BN_OP_CREATE); u64(id); u64(parent); u64(after); u8((uint8_t)kind); u32(0); u8(role);
    place(id, 0, (float)id * 12, 200, 12);
}
static void said(uint64_t id, uint8_t role, uint32_t flags, const char *label, const char *hint, const char *worth) {
    tell(BN_OP_ACCESS); u64(id); u8(role); u32(flags); u32(0); str(label); str(hint); str(worth);
}
/* A drawn field with two lines; bytes `from` to `to` are selected. */
static void drawn_text(uint64_t id, const char *text, uint64_t from, uint64_t to) {
    said(id, BN_ROLE_TEXT_FIELD, SAID_TEXT, "Drawn", "", "");
    str(text); u64(0); u64(from); u64(to);
    for (int i = 0; i < 4; i++) f32(0);
    /* A line of the app's own, not one of the text: "One " and the rest. */
    u32(2);
    u64(0); u64(4); for (int i = 0; i < 4; i++) f32(0);
    u64(4); u64(strlen(text)); for (int i = 0; i < 4; i++) f32(0);
}

static void later(uint8_t what) {
    begin();
    switch (what) {
    case 0: letters(21, 0, FALSE, "Second message"); letters(17, 0, FALSE, "4 letters"); break;
    case 1: letters(23, 0, FALSE, "Third message"); break;
    case 2: tell(BN_OP_ANNOUNCE); u8(1); str("Said at once"); break;
    case 3: tell(BN_OP_ANNOUNCE); u8(0); str("Said politely"); break;
    case 4: tell(BN_OP_READER_FOCUS); u64(12); break;
    case 5: tell(BN_OP_READER_FOCUS); u64(4); break;
    case 6: drawn_text(4, "One more word\nand more", 4, 8); break;
    case 7: shown(27, 20, 21, BN_KIND_TEXT, 0); letters(27, 0, FALSE, "New here"); break;
    case 8:
        shown(40, 0, 39, BN_KIND_VIEW, BN_ROLE_ALERT); said(40, BN_ROLE_ALERT, 0, "", "", "");
        shown(41, 40, 0, BN_KIND_TEXT, 0); letters(41, 0, FALSE, "*"); said(41, 0, SAID_HIDDEN, "", "", "");
        shown(42, 40, 41, BN_KIND_TEXT, 0); letters(42, 0, FALSE, "Disk full");
        break;
    default: break;
    }
    end();
}

static int reader_views(void) {
    if (!open_it()) return 2;
    begin();
    shown(4, 0, 0, BN_KIND_VIEW, BN_ROLE_TEXT_FIELD); wants(4, BN_FOCUSABLE | BN_WANTS_TEXT); drawn_text(4, "One word\nand more", 4, 4);
    shown(5, 0, 4, BN_KIND_VIEW, BN_ROLE_CODE); said(5, BN_ROLE_CODE, 0, "Rust", "", "");
    shown(6, 0, 5, BN_KIND_VIEW, BN_ROLE_FIGURE); said(6, BN_ROLE_FIGURE, 0, "x + 1", "", "");
    shown(7, 0, 6, BN_KIND_VIEW, BN_ROLE_LINK); wants(7, BN_WANTS_PRESS); said(7, BN_ROLE_LINK, SAID_CURRENT, "Page 2", "", ""); u8(2);
    shown(8, 0, 7, BN_KIND_VIEW, BN_ROLE_BUTTON); wants(8, BN_WANTS_PRESS); said(8, BN_ROLE_BUTTON, SAID_POPUP | SAID_MORE | SAID_ID, "File", "Opens the menu", ""); u8(1); str("Has six entries"); str("file-menu");
    shown(9, 0, 8, BN_KIND_VIEW, BN_ROLE_LIST_ITEM); said(9, BN_ROLE_LIST_ITEM, SAID_ACTS, "A letter", "", ""); u16(2); str("archive"); str("Put it away"); str("delete"); str("");
    /* A card that is read as one. */
    shown(10, 0, 9, BN_KIND_VIEW, 0); said(10, 0, SAID_ONE, "The whole card", "", "");
    shown(11, 10, 0, BN_KIND_TEXT, 0); letters(11, 0, FALSE, "Inside");
    shown(12, 0, 10, BN_KIND_TEXT, BN_ROLE_HEADING); letters(12, 0, FALSE, "Results");
    shown(13, 0, 12, BN_KIND_VIEW, BN_ROLE_SLIDER); wants(13, BN_FOCUSABLE | BN_WANTS_KEYS); said(13, BN_ROLE_SLIDER, 1024, "Volume", "", ""); f64(30); f64(0); f64(100);
    shown(14, 0, 13, BN_KIND_VIEW, BN_ROLE_ROW_GROUP); said(14, BN_ROLE_ROW_GROUP, 0, "Rows", "", "");
    /* One without a name is read by its texts. */
    shown(15, 0, 14, BN_KIND_VIEW, BN_ROLE_LIST_ITEM); said(15, BN_ROLE_LIST_ITEM, SAID_ONE, "", "", "");
    shown(16, 15, 0, BN_KIND_TEXT, 0); letters(16, 0, FALSE, "Anna");
    shown(17, 15, 16, BN_KIND_TEXT, 0); letters(17, 0, FALSE, "3 letters");
    /* What changes in the first is read politely, in the other at once. */
    shown(20, 0, 15, BN_KIND_VIEW, 0); said(20, 0, SAID_LIVE, "", "", ""); u8(1);
    shown(24, 20, 0, BN_KIND_TEXT, 0); letters(24, 0, FALSE, "First message");
    shown(21, 20, 24, BN_KIND_TEXT, 0); letters(21, 0, FALSE, "");
    shown(22, 0, 20, BN_KIND_VIEW, 0); said(22, 0, SAID_LIVE, "", "", ""); u8(2);
    shown(23, 22, 0, BN_KIND_TEXT, 0); letters(23, 0, FALSE, "");
    /* One with actions of its own for more and less, whose lines leave out the breaks. */
    shown(25, 0, 22, BN_KIND_VIEW, BN_ROLE_SPIN_BUTTON); said(25, BN_ROLE_SPIN_BUTTON, 1024 | SAID_ACTS, "Guests", "", ""); f64(2); f64(0); f64(INFINITY); u16(2); str("increment"); str("One more"); str("decrement"); str("One less");
    shown(26, 0, 25, BN_KIND_VIEW, BN_ROLE_TEXT_FIELD); said(26, BN_ROLE_TEXT_FIELD, SAID_TEXT, "Poem", "", "");
    str("Zwölf\nשלום"); u64(0); u64(6); u64(6);
    for (int i = 0; i < 4; i++) f32(0);
    u32(2); u64(0); u64(6); for (int i = 0; i < 4; i++) f32(0);
    u64(7); u64(15); for (int i = 0; i < 4; i++) f32(0);
    /* A field for a number. */
    shown(28, 0, 26, BN_KIND_INPUT, BN_ROLE_SPIN_BUTTON); field(28, FALSE, "7"); said(28, BN_ROLE_SPIN_BUTTON, 1024, "Seats", "", ""); f64(7); f64(1); f64(9);
    /* Each does something that the script wants to hear of. */
    static const char *const steps[] = {"polite", "urgent", "announce at once", "announce", "read heading", "read field", "type", "add", "alarm"};
    shown(30, 0, 28, BN_KIND_VIEW, BN_ROLE_GROUP);
    said(30, BN_ROLE_GROUP, SAID_ACTS, "Steps", "", "");
    u16(G_N_ELEMENTS(steps));
    for (size_t i = 0; i < G_N_ELEMENTS(steps); i++) { char n[2] = {(char)('0' + i), 0}; str(n); str(steps[i]); }
    /* And tells what the app heard. */
    shown(31, 0, 30, BN_KIND_TEXT, 0); letters(31, 0, FALSE, "nothing");
    /* A field with a list that is open. */
    shown(32, 0, 31, BN_KIND_INPUT, BN_ROLE_COMBOBOX); field(32, FALSE, "Blue"); wants(32, BN_FOCUSABLE);
    tell(BN_OP_ACCESS); u64(32); u8(BN_ROLE_COMBOBOX); u32(0); u8(0); u8(0); u8(2); u8(0); str("Color"); str(""); str("");
    /* A chart: a picture with a number for each of its points, which a reader goes through. */
    shown(33, 0, 32, BN_KIND_VIEW, BN_ROLE_IMAGE); wants(33, BN_FOCUSABLE | BN_WANTS_KEYS); said(33, BN_ROLE_IMAGE, SAID_ACTS, "Sales", "", "May 4"); u16(2); str("increment"); str(""); str("decrement"); str("");
    shown(34, 0, 33, BN_KIND_VIEW, BN_ROLE_IMAGE_BUTTON); wants(34, BN_WANTS_PRESS); said(34, BN_ROLE_IMAGE_BUTTON, 0, "Delete", "", "");
    shown(35, 0, 34, BN_KIND_VIEW, BN_ROLE_SCROLL_BAR); said(35, BN_ROLE_SCROLL_BAR, 1024, "Position", "", ""); f64(5); f64(0); f64(10);
    /* Left out itself, while what is inside is read. */
    shown(36, 0, 35, BN_KIND_VIEW, 0); said(36, 0, SAID_SKIPPED | SAID_MORE, "Wrapper", "", ""); str("Not to be heard");
    shown(37, 36, 0, BN_KIND_TEXT, 0); letters(37, 0, FALSE, "Still read");
    /* What is said after the name, one sentence after the other. */
    shown(38, 0, 36, BN_KIND_VIEW, BN_ROLE_BUTTON); wants(38, BN_WANTS_PRESS); said(38, BN_ROLE_BUTTON, SAID_MORE, "Password", "Required", ""); str("At least 8 characters.");
    shown(39, 0, 38, BN_KIND_VIEW, BN_ROLE_BUTTON); wants(39, BN_WANTS_PRESS); said(39, BN_ROLE_BUTTON, SAID_MORE, "Kennwort", "Required", ""); str("\xe3\x80\x82");
    end();
    for (Got g = next(-1); g.kind != BN_EV_CLOSE; g = next(-1)) {
        char *heard_it = NULL;
        if (g.kind == BN_EV_ACTION && g.id == 30) later((uint8_t)(*g.text - '0'));
        else if (g.kind == BN_EV_ACTION || (g.kind == BN_EV_KEY && g.a)) heard_it = g_strdup_printf("%" G_GUINT64_FORMAT " %s", g.id, g.text);
        else if (g.kind == BN_EV_SELECT) heard_it = g_strdup_printf("%" G_GUINT64_FORMAT " selects %g %g", g.id, g.a, g.b);
        else if (g.kind == BN_EV_FOCUS && g.a) heard_it = g_strdup_printf("%" G_GUINT64_FORMAT " focus", g.id);
        if (!heard_it) continue;
        begin(); letters(31, 0, FALSE, heard_it); end();
        g_free(heard_it);
    }
    bn_close();
    return 0;
}
