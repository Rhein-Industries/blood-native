/* What the app may count on, whatever it shows: who gets a press, a key or the focus, what overlays
 * do, and which events come and which no longer do. */
#include "replay.h"
#include <imm.h>

static uint32_t probe(uint32_t what, uint64_t id, double a, const char *t) { return bn_probe(what, id, a, 0, (const uint8_t *)t, strlen(t)); }

/* How the host itself describes its views. */
static const char *views(void) {
    static char text[4096];
    size_t n = bn_probe_dump((uint8_t *)text, sizeof text - 1);
    text[min(n, sizeof text - 1)] = 0;
    return text;
}

/* A box with everything around it that a box can have. */
static void rich_box(double x, double y, double w, double h) {
    begin();
    create(1, 0, 0, BN_KIND_VIEW, 0); frame(1, 0, 0, 540, 640); ground(1, 0xffffffff);
    create(2, 1, 0, BN_KIND_VIEW, 0); frame(2, x, y, w, h);
    op(BN_OP_LOOK, 2);
    put32(1 | 4 | 8 | 16 | 32);
    put32(0x3366ccff);
    for (int i = 0; i < 4; i++) putf(30);
    put8(0); for (int i = 0; i < 4; i++) putf(5);
    for (int i = 0; i < 4; i++) put32(0xcc3300ff);
    put16(2);
    putf(4); putf(6); putf(10); putf(3); put32(0x00000080); put8(0);
    putf(-3); putf(-3); putf(8); putf(0); put32(0xffff00ff); put8(1);
    put8(0); putf(3); putf(4); put32(0x008800ff);
    end();
}

/* Of a box that is far larger than the window only what is near is drawn, and nobody sees that. */
static void huge_boxes(void) {
    rich_box(40, 40, 80, 80);
    BnPixmap small = shot(80, 80, 80, 80);
    rich_box(-49880, -49880, 50000, 50000);
    BnPixmap huge = shot(80, 80, 80, 80);
    int most = 0, inked = 0;
    for (int i = 0; i < small.w * small.h; i++) for (int k = 0; k < 24; k += 8) {
        int d = abs((int)(small.bits[i] >> k & 255) - (int)(huge.bits[i] >> k & 255));
        most = max(most, d);
        inked += (small.bits[i] >> k & 255) != 255;
    }
    check("the corner of a huge box looks like that of a small one", most <= 4 && inked > 5000, "%d apart, %d with ink", most, inked);
    free(small.bits);
    free(huge.bits);
    remove_all();
}

/* How much of the window the letters of a scaled text cover. */
static int ink_at(float zoom) {
    begin();
    create(1, 0, 0, BN_KIND_VIEW, 0); frame(1, 0, 0, 540, 640); ground(1, 0xffffffff);
    create(2, 1, 0, BN_KIND_TEXT, 0); frame(2, 0, 0, 60, 30); label(2, "Rb", NULL);
    op(BN_OP_LOOK, 2);
    put32(256);
    putf(0); putf(0); putf(zoom); putf(zoom); putf(0); putf(0); putf(0); putf(0); putf(0);
    end();
    BnPixmap p = shot(0, 0, 540, 640);
    int n = 0;
    for (int i = 0; i < p.w * p.h; i++) n += (p.bits[i] & 255) < 128;
    free(p.bits);
    remove_all();
    return (int)(n / (bn_host.scale * bn_host.scale));
}

/* Letters of more than 300 pixels are drawn another way than smaller ones. */
static void huge_letters(void) {
    float limit = 300 / (14 * bn_host.scale);
    int below = ink_at(limit * 0.995f), above = ink_at(limit * 1.005f);
    check("huge letters are as black as large ones", below > 10000 && abs(above - below) < below / 25, "%d points and %d", below, above);
}

static void events_of_the_gone(void) {
    const uint32_t all = BN_WANTS_PRESS | BN_WANTS_FOCUS | BN_FOCUSABLE | BN_WANTS_HOVER | BN_WANTS_ACTIVE;
    begin(); create(1, 0, 0, BN_KIND_VIEW, 0); wants(1, all); end();
    probe(BN_EV_PRESS, 1, 0, "");
    same("a press by a test arrives", said(MAIN), "press #1=1");
    probe(BN_EV_PRESS, 1, 0, "");
    probe(BN_EV_FOCUS, 1, 0, "");
    begin(); op(BN_OP_REMOVE, 1); end();
    same("an event of a view that is gone does not", said(ANY), "");
    begin(); create(1, 0, 0, BN_KIND_VIEW, 0); wants(1, all); end();
    probe(BN_EV_PRESS, 1, 0, "");
    begin(); op(BN_OP_REMOVE, 1); create(1, 0, 0, BN_KIND_VIEW, 0); wants(1, BN_WANTS_PRESS); end();
    same("nor does it reach a new view with the same number", said(ANY), "");
    begin(); wants(1, BN_WANTS_PRESS | BN_DISABLED); end();
    check("a disabled view cannot be pressed", !probe(BN_EV_PRESS, 1, 0, "") && !*said(ANY), "%s", said_text);
    remove_all();
}

/* What is disabled is still in the way of what lies behind and around it. */
static void disabled(void) {
    begin();
    create(1, 0, 0, BN_KIND_VIEW, 0); wants(1, BN_WANTS_PRESS | BN_WANTS_HOVER);
    create(2, 1, 0, BN_KIND_VIEW, 0); wants(2, BN_WANTS_PRESS | BN_WANTS_HOVER | BN_DISABLED);
    frame(2, 10, 10, 50, 50);
    end();
    click_at(40, 40);
    same("a press on a disabled view is not one on what is around it", said(MAIN), "");
    click_at(150, 100);
    same("beside it, it is", said(MAIN), "press #1=1");
    /* While it is held down. */
    begin(); wants(2, BN_WANTS_PRESS | BN_WANTS_ACTIVE); end();
    hand_to(40, 40);
    said(0);
    send(MOUSEEVENTF_LEFTDOWN, 0, 0, 0);
    same("held down", said(ANY & ~ONLY(BN_EV_HOVER)), "active #2=1");
    begin(); wants(2, BN_WANTS_PRESS | BN_WANTS_ACTIVE | BN_DISABLED); end();
    send(MOUSEEVENTF_LEFTUP, 0, 0, 0);
    same("a view that is disabled while it is held is not pressed", said(ANY & ~ONLY(BN_EV_HOVER)), "");
    begin(); op(BN_OP_REMOVE, 2); end();
    hand_to(150, 100);
    said(0);
    send(MOUSEEVENTF_LEFTDOWN, 0, 0, 0);
    said(0);
    begin(); op(BN_OP_REMOVE, 1); end();
    send(MOUSEEVENTF_LEFTUP, 0, 0, 0);
    check("a view may go away while it is held", !*said(ANY) && !*views(), "%s %s", said_text, views());
}

static void focus_and_keys(void) {
    const uint32_t both = BN_WANTS_FOCUS | BN_FOCUSABLE;
    begin();
    create(1, 0, 0, BN_KIND_VIEW, 0);
    create(2, 1, 0, BN_KIND_INPUT, 0); field(2, FALSE, "first"); wants(2, both);
    create(3, 1, 2, BN_KIND_INPUT, 0); field(3, TRUE, "second"); wants(3, both);
    create(4, 1, 3, BN_KIND_VIEW, 0); wants(4, both | BN_WANTS_PRESS | BN_WANTS_ACTIVE);
    create(5, 1, 4, BN_KIND_VIEW, 0); wants(5, both | BN_WANTS_PRESS | BN_WANTS_KEYS);
    frame(2, 0, 0, 200, 30); frame(3, 0, 40, 200, 30); frame(4, 0, 80, 90, 30); frame(5, 100, 80, 90, 30);
    op(BN_OP_FOCUS, 2);
    end();
    same("a field that is given the focus says so, and that it shows", said(ANY), "focus #2=1!");
    begin(); op(BN_OP_FOCUS, 3); op(BN_OP_FOCUS, 2); end();
    same("a way there and back in one change is none", said(ANY), "");
    begin(); op(BN_OP_REMOVE, 2); end();
    same("a field that goes away with the focus says nothing and passes it to nobody", said(ANY), "");
    check("nothing has the focus then", !strstr(views(), "[focus]"), "%s", views());
    begin(); op(BN_OP_FOCUS, 3); end();
    said(ANY);
    begin(); wants(3, both | BN_DISABLED); end();
    check("a disabled field does not keep the focus", !strstr(views(), "[focus]"), "%s", views());
    said(ANY);

    begin(); op(BN_OP_FOCUS, 4); end();
    said(ANY);
    key(VK_SPACE, FALSE);
    same("the space bar holds a view down", said(ONLY(BN_EV_PRESS) | ONLY(BN_EV_ACTIVE)), "active #4=1");
    key(VK_SPACE, TRUE);
    same("and presses it when it comes up", said(ONLY(BN_EV_PRESS) | ONLY(BN_EV_ACTIVE)), "active #4=0; press #4=1");
    key(VK_SPACE, FALSE);
    said(ANY);
    begin(); op(BN_OP_FOCUS, 5); end();
    key(VK_SPACE, TRUE);
    same("not when the focus has moved on meanwhile", said(ONLY(BN_EV_PRESS) | ONLY(BN_EV_ACTIVE)), "active #4=0");
    type(VK_RETURN);
    same("a view that asked for keys gets Enter as one", said(MAIN), "key #5=Enter|; key #5=Enter| up");
    type(VK_SPACE);
    same("and the space bar", said(MAIN), "key #5= | ; key #5= |  up");

    /* Another window comes to the front: the app's focus stays where it is. */
    HWND other = CreateWindowExW(0, L"STATIC", L"Other", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 700, 100, 200, 100, NULL, NULL, NULL, NULL);
    SetForegroundWindow(other);
    SetFocus(other);
    const char *went = said(ONLY(BN_EV_FOCUS));
    check("a window that loses the keyboard keeps its focus", !*went && bn_host.focus && bn_host.focus->id == 5 && !bn_host.has_keys, "%s", went);
    DestroyWindow(other);
    SetForegroundWindow(bn_host.window);
    SetFocus(bn_host.window);
    said(ANY);
    type('A');
    same("and goes on with it", said(MAIN), "key #5=a|a; key #5=a|a up");
    remove_all();
}

static void composing(BOOL many) {
    begin(); create(1, 0, 0, BN_KIND_INPUT, 0); field(1, many, "ni"); wants(1, BN_WANTS_FOCUS | BN_FOCUSABLE); op(BN_OP_FOCUS, 1); end();
    said(0);
    probe(BN_PROBE_COMPOSE, 1, 0, "hao");
    begin(); field(1, many, "other"); end();
    said(0);
    check("while an input method is at work the text stays", strstr(views(), " ni|") != NULL, "%s", views());
    probe(BN_PROBE_COMPOSE, 1, 0, "");
    said(0);
    check("and takes what the app wants once that is over", strstr(views(), " other|") != NULL, "%s", views());
    probe(BN_PROBE_COMPOSE, 1, 0, "x");
    begin(); field(1, many, "stale"); end();
    probe(BN_EV_TEXT, 1, 0, "Y");
    probe(BN_PROBE_COMPOSE, 1, 0, "");
    said(0);
    check("unless the user has typed more by then", strstr(views(), "Y") && !strstr(views(), "stale"), "%s", views());
    probe(BN_PROBE_COMPOSE, 1, 0, "x");
    begin(); field(1, many, "late"); end();
    probe(BN_PROBE_COMPOSE, 1, 0, "");
    begin(); op(BN_OP_REMOVE, 1); end();
    said(0);
    check("a field may go away in between", !*views(), "%s", views());
}

/* The user is a letter ahead of the app. */
static void typing_ahead(BOOL many) {
    Event e;
    begin(); create(1, 0, 0, BN_KIND_INPUT, 0); field(1, many, ""); end();
    said(0);
    probe(BN_EV_TEXT, 1, 0, "a");
    while (take_event(0, &e) && e.kind != BN_EV_TEXT) {}
    probe(BN_EV_TEXT, 1, 0, "b");
    begin(); field(1, many, e.text); end();
    check("an answer to an older text does not take away a newer letter", strcmp(e.text, "a") == 0 && strstr(views(), " ab|"), "%s, %s", e.text, views());
    same("the app hears of it", said(MAIN), "text #1=ab");
    begin(); field(1, many, "AB"); end();
    check("the app's own change is no event", !*said(ANY) && strstr(views(), " AB|"), "%s, %s", said_text, views());
    remove_all();

    /* The same for what is on or off, and for a number. */
    begin();
    create(1, 0, 0, BN_KIND_CONTROL, 0); control(1, BN_CHECKBOX, 0, "Tick");
    create(2, 0, 1, BN_KIND_CONTROL, 0); control(2, BN_SLIDER, 0.2, "Level");
    end();
    said(ANY);
    probe(BN_EV_PRESS, 1, 0, "");
    probe(BN_EV_NUMBER, 2, 0.8, "");
    begin(); control(1, BN_CHECKBOX, 0, "Tick"); control(2, BN_SLIDER, 0.2, "Level"); end();
    check("nor does it take back what was just set", bn_find(1)->control->value == 1 && bn_find(2)->control->value == 0.8, "%g and %g", bn_find(1)->control->value, bn_find(2)->control->value);
    same("which the app hears of too", said(MAIN), "toggle #1=1; number #2=0.8");
    begin(); control(1, BN_CHECKBOX, 0, "Tick"); control(2, BN_SLIDER, 0.2, "Level"); end();
    check("after that the app decides", bn_find(1)->control->value == 0 && bn_find(2)->control->value == 0.2 && !*said(ANY), "%g and %g %s", bn_find(1)->control->value, bn_find(2)->control->value, said_text);
    remove_all();
}

static void selecting(void) {
    begin(); create(1, 0, 0, BN_KIND_INPUT, 0); field(1, FALSE, "h\xc3\xa4llo"); wants(1, BN_WANTS_FOCUS | BN_FOCUSABLE | BN_WANTS_SELECT); op(BN_OP_FOCUS, 1); end();
    said(ANY);
    begin(); op(BN_OP_SELECT, 1); put64(1); put64(3); end();
    same("a selection that the app makes is no event", said(ONLY(BN_EV_SELECT)), "");
    int from, to;
    bn_edit_selection(bn_find(1), &from, &to);
    check("it counts bytes, not letters", from == 1 && to == 2, "%d to %d", from, to);
    type(VK_END);
    same("the user moves the cursor", said(ONLY(BN_EV_SELECT)), "select #1=6,6");
    with(VK_SHIFT, VK_LEFT);
    same("and selects", said(ONLY(BN_EV_SELECT)), "select #1=5,6");
    type('X');
    same("typing tells the text first, then where the cursor is", said(ONLY(BN_EV_SELECT) | ONLY(BN_EV_TEXT)), "text #1=h\xc3\xa4llx; select #1=6,6");
    remove_all();
}

/* Scroll bars are where lines end. */
static void bars(void) {
    BnBox track[2][2];
    BOOL was = bn_host.rtl;
    begin();
    create(1, 0, 0, BN_KIND_SCROLL, 0); frame(1, 0, 0, 200, 100);
    op(BN_OP_CONTENT, 1); put32(3); put8(1); put8(1); put8(1);
    op(BN_OP_EXTENT, 1); putf(400); putf(400);
    end();
    for (int k = 0; k < 2; k++) for (int across = 0; across < 2; across++) { bn_host.rtl = k; bn_bar(bn_find(1), across, &track[k][across]); }
    bn_host.rtl = was;
    check("a scroll bar stands on the right", track[0][0].left == 188 && track[0][0].right == 200 && track[0][1].left == 0 && track[0][1].right == 188, "from %g to %g", track[0][0].left, track[0][0].right);
    check("and on the left where lines start on the right", track[1][0].left == 0 && track[1][0].right == 12 && track[1][1].left == 12 && track[1][1].right == 200, "from %g to %g", track[1][0].left, track[1][0].right);
    remove_all();
}

static void links(void) {
    begin(); create(1, 0, 0, BN_KIND_TEXT, 0); label(1, "the manual", "https://example.org/a?b"); wants(1, BN_WANTS_PRESS); end();
    said(ANY);
    double x = 0;
    for (double at = 0; at < 200 && x == 0; at += 1) if (bn_para_link(bn_find(1)->para, (float)at, 8)) x = at + 4;
    check("a text knows where its link is", x > 20 && x < 80, "at %g", x);
    click_at(10 + x, 18);
    same("a press on a link tells its address", said(MAIN), "link #1=https://example.org/a?b");
    click_at(14, 18);
    same("beside it nothing happens", said(MAIN), "");
    hand_to(10 + x, 18);
    send(MOUSEEVENTF_LEFTDOWN, 0, 0, 0);
    hand_to(14, 18);
    said(0);
    send(MOUSEEVENTF_LEFTUP, 0, 0, 0);
    same("nor when the pointer is let go beside it", said(MAIN), "");
    check("a test presses it by its address", probe(BN_EV_LINK, 1, 0, "https://example.org/a?b") && !probe(BN_EV_LINK, 1, 0, "https://example.org/"), "it does not");
    same("and that arrives", said(MAIN), "link #1=https://example.org/a?b");
    remove_all();
}

/* A page with a button and over it an overlay, which has a button too. */
static void overlay(uint32_t flags) {
    remove_all();
    begin();
    create(1, 0, 0, BN_KIND_VIEW, 0); frame(1, 0, 0, 540, 640);
    create(2, 1, 0, BN_KIND_VIEW, 0); wants(2, BN_WANTS_PRESS | BN_FOCUSABLE | BN_TAB_STOP | BN_WANTS_HOVER); frame(2, 10, 10, 100, 40);
    create(3, 0, 1, BN_KIND_VIEW, 1); wants(3, flags); frame(3, 60, 20, 200, 100);
    create(4, 3, 0, BN_KIND_VIEW, 0); wants(4, BN_WANTS_PRESS | BN_FOCUSABLE | BN_TAB_STOP); frame(4, 100, 50, 80, 30);
    end();
    hand_to(400, 400);
    said(ANY);
}

static void overlays(void) {
    overlay(0);
    click_at(20, 30);
    same("a press beside an overlay asks to close it and says on what", said(MAIN), "dismiss #3=#2");
    click_at(400, 500);
    same("also on the page itself", said(MAIN), "dismiss #3=#1");
    click_at(70, 30);
    same("a press on it does not", said(MAIN), "");
    click_at(180, 80);
    same("nor one on its button", said(MAIN), "press #4=1");
    type(VK_ESCAPE);
    same("Escape does", said(ONLY(BN_EV_DISMISS)), "dismiss #3");
    check("without a flag the page can be reached", probe(BN_EV_PRESS, 2, 0, "") != 0, "it cannot");
    said(ANY);

    overlay(BN_PRESS_THROUGH);
    click_at(20, 30);
    same("a press goes through where that is asked for", said(MAIN), "dismiss #3=#2; press #2=1");

    overlay(BN_PASSIVE);
    click_at(20, 30);
    same("a notice is not closed by a press beside it", said(MAIN), "press #2=1");
    type(VK_ESCAPE);
    check("nor by Escape, which is a key", strncmp(said(MAIN), "key ", 4) == 0, "%s", said_text);

    overlay(BN_PASSIVE | BN_NO_POINTER);
    click_at(70, 30);
    same("what lets the pointer through is not in the way", said(MAIN), "press #2=1");

    overlay(BN_MODAL);
    check("nothing below a dialog can be pressed", !probe(BN_EV_PRESS, 2, 0, "") && probe(BN_EV_PRESS, 4, 0, ""), "%s", said(ANY));
    said(ANY);
    hand_to(20, 30);
    same("nor does it feel the pointer", said(ONLY(BN_EV_HOVER)), "");
    click_at(20, 30);
    check("a press beside it only asks", strncmp(said(MAIN), "dismiss #3=", 11) == 0 && !strstr(said_text, "press"), "%s", said_text);
    begin(); op(BN_OP_FOCUS, 4); end();
    said(ANY);
    type(VK_TAB);
    said(ANY);
    check("the host leaves the focus where it is on Tab", bn_host.focus && bn_host.focus->id == 4, "%llu", bn_host.focus ? (unsigned long long)bn_host.focus->id : 0);
    begin(); wants(3, 0); end();
    check("once it is not modal the page can be pressed again", probe(BN_EV_PRESS, 2, 0, "") != 0, "it cannot");
    remove_all();
}

/* A view that takes text without being a field. */
static void typing(void) {
    const uint32_t keys = BN_FOCUSABLE | BN_WANTS_KEYS;
    begin();
    create(11, 0, 0, BN_KIND_VIEW, 0); frame(11, 10, 10, 200, 100); wants(11, keys | BN_WANTS_TEXT);
    create(12, 0, 11, BN_KIND_VIEW, 0); frame(12, 10, 120, 200, 100); wants(12, keys);
    op(BN_OP_FOCUS, 11);
    op(BN_OP_TYPE_AT, 11); putf(30); putf(20); putf(1); putf(18);
    end();
    said(ANY);
    type('A');
    same("what is typed into a view that takes text comes as text", said(MAIN), "typed #11=a");
    with(VK_SHIFT, 'A');
    check("also with Shift", strstr(said(MAIN), "typed #11=A") && !strstr(said_text, "|A;"), "%s", said_text);
    type_text(L"\x00e9\xd83d\xde00");
    check("an accent and a character in two halves", strstr(said(ONLY(BN_EV_KEY_TEXT)), "typed #11=\xc3\xa9; typed #11=\xf0\x9f\x98\x80") != NULL, "%s", said_text);
    type(VK_RETURN);
    same("Enter stays a key", said(MAIN), "key #11=Enter|; key #11=Enter| up");
    type(VK_TAB);
    same("and so does Tab", said(MAIN), "key #11=Tab|; key #11=Tab| up");
    with(VK_CONTROL, 'B');
    check("and a shortcut", strstr(said(MAIN), "key #11=b| +2") && !strstr(said_text, "typed"), "%s", said_text);

    /* The keyboard's own driver, with German keys. */
    if (xdotool(L"key dead_acute e keydown 108 key q keyup 108 key y")) {
        /* Wine goes on with AltGr until another key says that it is up. */
        const char *s = said_for(1500, ONLY(BN_EV_KEY_TEXT));
        check("a dead key and AltGr", strcmp(s, "typed #11=\xc3\xa9; typed #11=@; typed #11=y") == 0, "%s", s);
    } else {
        puts("      without xdotool for a dead key and AltGr");
    }

    HIMC ime = ImmGetContext(bn_host.window);
    check("input methods work in it", ime != NULL, "they do not");
    COMPOSITIONFORM at;
    memset(&at, 0, sizeof at);
    ImmGetCompositionWindow(ime, &at);
    POINT want = {(LONG)floorf(40 * bn_host.scale), (LONG)floorf(30 * bn_host.scale)};
    check("their window is at the caret", at.dwStyle == CFS_POINT && at.ptCurrentPos.x == want.x && at.ptCurrentPos.y == want.y, "%lx at %ld,%ld", at.dwStyle, at.ptCurrentPos.x, at.ptCurrentPos.y);
    ImmSetCompositionStringW(ime, SCS_SETSTR, L"\x306b\x307b", 4, NULL, 0);
    check("what is composed is told", strncmp(said(MAIN), "compose #11=\xe3\x81\xab\xe3\x81\xbb[", 18) == 0, "%s", said_text);
    ImmNotifyIME(ime, NI_COMPOSITIONSTR, CPS_COMPLETE, 0);
    same("once it is done it is text", said(MAIN), "compose #11=[0,0]; typed #11=\xe3\x81\xab\xe3\x81\xbb");
    ImmSetCompositionStringW(ime, SCS_SETSTR, L"\x306b", 2, NULL, 0);
    said(ANY);
    begin(); op(BN_OP_FOCUS, 12); end();
    same("what is left when the focus goes is written down first", said(MAIN), "compose #11=[0,0]; typed #11=\xe3\x81\xab");
    begin(); wants(11, keys | BN_WANTS_TEXT | BN_WANTS_POINTER); op(BN_OP_FOCUS, 11); end();
    ImmReleaseContext(bn_host.window, ime);
    ime = ImmGetContext(bn_host.window);
    ImmSetCompositionStringW(ime, SCS_SETSTR, L"\x306b", 2, NULL, 0);
    said(ANY);
    click_at(110, 60);
    check("a press writes it down before it moves the caret", strstr(said(MAIN), "compose #11=[0,0]; typed #11=\xe3\x81\xab; pointer #11=0:") != NULL, "%s", said_text);
    begin(); wants(11, keys | BN_WANTS_TEXT); op(BN_OP_FOCUS, 12); end();
    said(ANY);
    ImmReleaseContext(bn_host.window, ime);
    ime = ImmGetContext(bn_host.window);
    /* In a field, too. */
    begin(); create(13, 0, 12, BN_KIND_INPUT, 0); frame(13, 10, 240, 200, 30); field(13, FALSE, "abc"); wants(13, BN_FOCUSABLE); op(BN_OP_FOCUS, 13); op(BN_OP_SELECT, 13); put64(0); put64(0); end();
    ImmReleaseContext(bn_host.window, ime);
    ime = ImmGetContext(bn_host.window);
    SendMessageW(bn_host.window, WM_IME_STARTCOMPOSITION, 0, 0); /* Wine leaves it out */
    ImmSetCompositionStringW(ime, SCS_SETSTR, L"\x306b", 2, NULL, 0);
    said(ANY);
    click_at(200, 255);
    check("a press in a field does so, too", strstr(said(MAIN), "text #13=\xe3\x81\xab" "abc") != NULL, "%s", said_text);
    type('X');
    check("and one goes on where it was", strstr(said(MAIN), "text #13=\xe3\x81\xab" "abcx") != NULL, "%s", said_text);
    begin(); op(BN_OP_FOCUS, 12); end();
    said(ANY);
    ImmReleaseContext(bn_host.window, ime);
    ime = ImmGetContext(bn_host.window);
    check("they do not work in a view that wants only keys", ime == NULL, "they do");
    type('A');
    same("which hears of keys", said(MAIN), "key #12=a|a; key #12=a|a up");
    begin(); wants(12, keys | BN_WANTS_TEXT); end();
    type('A');
    same("until it wants text", said(MAIN), "typed #12=a");
    ime = ImmGetContext(bn_host.window);
    ImmSetCompositionStringW(ime, SCS_SETSTR, L"\x306b", 2, NULL, 0);
    said(ANY);
    begin(); op(BN_OP_REMOVE, 12); end();
    same("a view that goes away while something is composed says nothing", said(MAIN), "");
    ImmReleaseContext(bn_host.window, ime);

    probe(BN_EV_KEY_TEXT, 11, 0, "x");
    probe(BN_EV_PASTE, 11, 0, "y");
    bn_probe(BN_EV_COMPOSE, 11, 1, 2, (const uint8_t *)"zz", 2);
    same("a test can do all this", said(MAIN), "typed #11=x; paste #11=y; compose #11=zz[1,2]");
    remove_all();
}

static void copy_text(const char *t) {
    begin();
    command(BN_OP_COPY); puts_(t);
    end();
}

static void pasting(void) {
    begin(); create(1, 0, 0, BN_KIND_VIEW, 0); wants(1, BN_FOCUSABLE | BN_WANTS_TEXT | BN_WANTS_KEYS); end();
    copy_text("one\r\ntwo\xf0\x9f\x98\x80");
    begin(); op(BN_OP_PASTE, 1); end();
    same("the clipboard's text comes when it is asked for", said(MAIN), "paste #1=one/two\xf0\x9f\x98\x80");
    if (OpenClipboard(bn_host.window)) { EmptyClipboard(); CloseClipboard(); }
    begin(); op(BN_OP_PASTE, 1); end();
    same("an answer comes also if it holds none", said(MAIN), "paste #1=");
    begin(); op(BN_OP_PASTE, 7); end();
    same("not for a view that is not there", said(MAIN), "");
    remove_all();
}

static void picture(uint64_t id, const char *path) {
    op(BN_OP_CONTENT, id);
    size_t at = open_part();
    put8(0); put32(0); putf(1); puts_(path);
    close_part(at);
}

static void loading(const char *good) {
    begin();
    create(1, 0, 0, BN_KIND_IMAGE, 0); frame(1, 0, 0, 50, 50); wants(1, BN_WANTS_LOAD); picture(1, good);
    end();
    same("a picture that can be shown says so", said(ONLY(BN_EV_LOADED)), "loaded #1=1");
    begin(); picture(1, good); end();
    same("only once", said(ONLY(BN_EV_LOADED)), "");
    begin(); picture(1, "Z:\\no\\such\\file.png"); end();
    same("one that is not there, too", said(ONLY(BN_EV_LOADED)), "loaded #1=0");
    begin(); create(2, 0, 1, BN_KIND_IMAGE, 0); frame(2, 0, 50, 50, 50); picture(2, good); end();
    same("a view that did not ask hears nothing", said(ONLY(BN_EV_LOADED)), "");
    begin(); wants(2, BN_WANTS_LOAD); end();
    same("until it does", said(ONLY(BN_EV_LOADED)), "loaded #2=1");
    WCHAR own[MAX_PATH], from[MAX_PATH];
    char path[MAX_PATH * 3];
    GetTempPathW(MAX_PATH - 20, own);
    wcscat(own, L"half.png");
    MultiByteToWideChar(CP_UTF8, 0, good, -1, from, MAX_PATH);
    WideCharToMultiByte(CP_UTF8, 0, own, -1, path, sizeof path, NULL, NULL);
    HANDLE f = CreateFileW(own, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    DWORD wrote;
    WriteFile(f, "\x89PNG\r\n\x1a\n", 8, &wrote, NULL);
    CloseHandle(f);
    begin(); picture(1, path); end();
    same("a file that is not whole cannot be shown", said(ONLY(BN_EV_LOADED)), "loaded #1=0");
    CopyFileW(from, own, FALSE);
    begin(); picture(1, path); end();
    same("once it is, it can", said(ONLY(BN_EV_LOADED)), "loaded #1=1");
    DeleteFileW(own);
    int w = 0, h = 0;
    char address[MAX_PATH * 3 + 8];
    snprintf(address, sizeof address, "file:///%s", good);
    for (char *c = address; *c; c++) if (*c == '\\') *c = '/';
    BnStr s = {address, (uint32_t)strlen(address)};
    check("the address of a file is as good as its path", bn_picture_size(s, &w, &h) && w == 40 && h == 30, "%d x %d", w, h);
    begin();
    picture(1, "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR42mP8z8DwHwAFBQIAX8jx0gAAAABJRU5ErkJggg==");
    create(3, 0, 1, BN_KIND_VIEW, 0); frame(3, 0, 0, 540, 640); ground(3, 0xffffffff);
    op(BN_OP_MOVE, 1); put64(3);
    end();
    same("a picture inside of its address", said(ONLY(BN_EV_LOADED)), "loaded #1=1");
    BnPixmap p = shot(20, 20, 4, 4);
    check("which shows", p.bits && (p.bits[0] & 0xffffff) == 0xff0000, "%08x", p.bits ? p.bits[0] : 0);
    free(p.bits);
    begin(); picture(1, "data:image/png,%89PNG%0D%0A%1A%0A"); end();
    same("and one that holds only a piece of it", said(ONLY(BN_EV_LOADED)), "loaded #1=0");
    remove_all();
}

/* The place of a key and what it types alone, which `said` does not split from the rest. */
static void places(void) {
    begin(); create(11, 0, 0, BN_KIND_VIEW, 0); wants(11, BN_FOCUSABLE | BN_WANTS_KEYS); op(BN_OP_FOCUS, 11); end();
    said(ANY);
    type(VK_NUMLOCK);
    said(ANY);
    whole_keys = TRUE;
    static const struct { WORD vk; const char *want; } all[] = {
        {'A', "a|a|KeyA|a"}, {VK_HOME, "Home||Home|"}, {VK_OEM_COMMA, ",|,|Comma|,"}, {VK_NUMPAD4, "4|4|Numpad4|4"}, {VK_F9, "F9||F9|"}, {VK_RETURN, "Enter||Enter|"}, {VK_RIGHT, "ArrowRight||ArrowRight|"}};
    for (size_t i = 0; i < ARRAYSIZE(all); i++) {
        char want[80], title[80];
        snprintf(want, sizeof want, "key #11=%s; key #11=%s up", all[i].want, all[i].want);
        snprintf(title, sizeof title, "the place of %s", all[i].want);
        type(all[i].vk);
        same(title, said(MAIN), want);
    }
    with(VK_SHIFT, '1');
    check("a key with Shift says what it types without", strstr(said(MAIN), "key #11=!|!|Digit1|1 +1") != NULL, "%s", said_text);
    whole_keys = FALSE;
    type(VK_NUMLOCK);
    said(ANY);
    remove_all();
}

/* One line for everything a screen reader comes to. */
static void readers(void) {
    overlay(0);
    begin(); name(2, "Page"); name(4, "Inside"); end();
    const char *all = read_names();
    check("a screen reader finds the page and what is over it", strstr(all, "Page") && strstr(all, "Inside"), "%s", all);
    begin(); wants(3, BN_MODAL); end();
    all = read_names();
    check("only the dialog once there is one", !strstr(all, "Page") && strstr(all, "Inside"), "%s", all);
    remove_all();
}

static double width_in(const char *families, const char *text) {
    double size[3] = {0, 0, 0};
    restart_at(0);
    put8(0); put32(0); put8(0); put8(1); put32(1);
    puts_(text); puts_("");
    put32(0x202020ff); putf(20); put16(0); put8(0); putf(0); putf(0); put8(0); put8(0); put32(0); puts_(families);
    bn_measure(BN_KIND_TEXT, made_bytes(), made(), -1, -1, 1000, size, 3);
    return size[0];
}

static int CALLBACK is_there(const LOGFONTW *f, const TEXTMETRICW *m, DWORD type, LPARAM to) { (void)f; (void)m; (void)type; *(BOOL *)to = TRUE; return 0; }

/* A letter that the first font of a list does not have comes from the next one that has it. */
static void fallbacks(void) {
    static const WCHAR *const need[] = {L"Caladea", L"DejaVu Serif", L"DejaVu Sans Mono"};
    HDC dc = GetDC(NULL);
    BOOL all = TRUE;
    for (int i = 0; i < 3; i++) { BOOL one = FALSE; EnumFontFamiliesW(dc, need[i], is_there, (LPARAM)&one); all &= one; }
    ReleaseDC(NULL, dc);
    if (!all) { puts("skip  Caladea and DejaVu are not here for the order of fonts"); return; }
    static const char word[] = "\xd0\x96\xd1\x83\xd0\xba"; /* Cyrillic, which Caladea lacks */
    double serif = width_in("DejaVu Serif", word), mono = width_in("DejaVu Sans Mono", word), first = width_in("Caladea, DejaVu Serif", word), second = width_in("Caladea, Nowhere, 'DejaVu Sans Mono', DejaVu Serif", word);
    check("a letter that a font lacks comes from the next one of the list", serif != mono && first == serif && second == mono, "%g and %g, not %g and %g", first, second, serif, mono);
    /* Sizes are rounded up to whole points. */
    double around = width_in("Caladea", "Mix  Mix"), mixed = width_in("Caladea, DejaVu Sans Mono", "Mix \xd0\x96\xd1\x83\xd0\xba Mix");
    check("and only that", fabs(mixed - around - mono) <= 2, "%g, not %g and %g", mixed, around, mono);
}

/* A program that makes no sense is refused, and what is there stays. */
static void refused(void) {
    begin(); create(1, 0, 0, BN_KIND_VIEW, 0); create(2, 1, 0, BN_KIND_TEXT, 0); end();
    char was[4096];
    strcpy(was, views());
    begin(); create(3, 2, 0, BN_KIND_VIEW, 0); end();
    begin(); create(3, 77, 0, BN_KIND_VIEW, 0); end();
    begin(); op(BN_OP_MOVE, 1); put64(77); end();
    begin(); op(BN_OP_REMOVE, 77); op(BN_OP_FOCUS, 77); op(BN_OP_REVEAL, 77); wants(77, 0); ground(77, 0xff); end();
    check("changes to what is not there change nothing", strcmp(was, views()) == 0, "%s", views());
    begin(); command(200); put32(7); puts_("news"); wants(1, BN_WANTS_PRESS); end();
    check("an operation of a later core is passed over, and what follows is done", bn_find(1)->wants == BN_WANTS_PRESS, "%x", bn_find(1)->wants);
    begin(); op(BN_OP_WANTS, 1); put32(BN_WANTS_HOVER); put32(9); ground(1, 0x123456ff); end();
    check("so is what it adds to one", bn_find(1)->wants == BN_WANTS_HOVER && bn_find(1)->look.bg == 0x123456ff, "%x %08x", bn_find(1)->wants, bn_find(1)->look.bg);
    restart_at(0);
    put32(BN_WIRE_VERSION + 1);
    check("another version is refused", !end(), "it is not");
    remove_all();
}

static void ends(void) {
    BOOL quiet = TRUE, again = TRUE;
    for (int i = 0; i < 5; i++) {
        begin();
        create(1, 0, 0, BN_KIND_SCROLL, 0);
        create(2, 1, 0, BN_KIND_INPUT, 0); field(2, i % 2, "text"); wants(2, BN_WANTS_FOCUS | BN_FOCUSABLE | BN_WANTS_SELECT);
        create(3, 1, 2, BN_KIND_VIEW, 0); wants(3, 0xfff);
        create(4, 1, 3, BN_KIND_CONTROL, 0); control(4, (uint32_t)i, 0.5, "Control");
        op(BN_OP_EXTENT, 1); putf(100); putf(5000);
        op(BN_OP_SCROLL_TO, 1); putf(0); putf(900); put8(1);
        op(BN_OP_FOCUS, 2);
        end();
        bn_want_frame();
        for (int k = 0; k < i; k++) bn_next(4);
        probe(BN_PROBE_COMPOSE, 2, 0, "x");
        begin(); field(2, i % 2, "held"); end();
        probe(BN_PROBE_COMPOSE, 2, 0, "");
        bn_close();
        /* None of these has anything to act on now. */
        begin(); create(1, 0, 0, BN_KIND_VIEW, 0);
        quiet &= !end() && !bn_next(0) && !bn_probe(BN_EV_KEY, 0, 0, 0, (const uint8_t *)"a", 1) && !bn_probe_dump(NULL, 0);
        bn_want_frame();
        bn_close();
        double size[3] = {-1, -1, -1};
        restart_at(0);
        label(1, "Some text", NULL);
        bn_measure(BN_KIND_TEXT, made_bytes() + 17, made() - 17, -1, -1, 100, size, 3);
        quiet &= size[0] > 10 && size[1] > 10;
        again &= bn_open((const uint8_t *)"Again", 5, 540, 640) != 0;
    }
    check("calls after the end do nothing", quiet, "they do");
    begin(); create(1, 0, 0, BN_KIND_VIEW, 0); end();
    check("a window can be closed and opened again", again && strncmp(views(), "0 1 ", 4) == 0, "%s", views());
    const char *s = said(ONLY(BN_EV_LOCALE) | ONLY(BN_EV_ENV));
    check("which starts with the language and the size", strncmp(s, "locale ", 7) == 0 && strstr(s, "; env window=540,640,") != NULL, "%s", s);
    remove_all();
}

/* What a canvas does with round corners and with values that are none. */
static void op_of(uint32_t code, int n, const float *x, int *ops) { put8(code); for (int i = 0; i < n; i++) putf(x[i]); (*ops)++; }
#define OP(code, ...) op_of(code, sizeof((float[]){__VA_ARGS__}) / 4, (float[]){__VA_ARGS__}, &ops)
static void color_of(uint32_t code, uint32_t color, int *ops) { put8(code); put8(0); put32(color); (*ops)++; }

static void canvas_rules(void) {
    begin(); create(1, 0, 0, BN_KIND_CANVAS, 0);
    op(BN_OP_CONTENT, 1);
    size_t at = open_part(), count = made();
    int ops = 0;
    put32(0);
    color_of(14, 0xffffffff, &ops); OP(11, 0, 0, 200, 120);
    color_of(14, 0xff0000ff, &ops);
    /* A low bar, one large corner, a box of a negative size. */
    put8(7); ops++; OP(48, 0, 0, 40, 10, 8, 8, 0, 0); put8(8); put8(0); ops++;
    put8(7); ops++; OP(48, 50, 0, 40, 40, 40, 0, 0, 0); put8(8); put8(0); ops++;
    put8(7); ops++; OP(48, 140, 40, -40, -40, 20, 0, 0, 0); put8(8); put8(0); ops++;
    color_of(15, 0xff0000ff, &ops); OP(16, 6); OP(16, 0); OP(16, -3); put8(7); ops++; OP(40, 8, 60); OP(41, 32, 60); put8(9); ops++;
    OP(21, 0.5f); OP(21, 1.5f); OP(21, -1); OP(11, 50, 60, 10, 10);
    memcpy(made_bytes() + count, &ops, 4);
    close_part(at);
    check("a canvas with such a drawing is read", end(), "not to its end");
    BnPixmap p = shot(10, 10, 200, 120);
#define DOT(x, y) (p.bits[(int)((y) * bn_host.scale) * p.w + (int)((x) * bn_host.scale)] & 0xffffff)
    check("round corners of a low bar keep their size", DOT(1, 2) > 0xff8000 && DOT(2, 8) == 0xff0000, "%06x %06x", DOT(1, 2), DOT(2, 8));
    check("one corner may be larger than half a side", DOT(58, 8) == 0xffffff && DOT(87, 2) == 0xff0000, "%06x %06x", DOT(58, 8), DOT(87, 2));
    check("a box of a negative size is mirrored", DOT(137, 37) == 0xffffff && DOT(102, 2) == 0xff0000 && DOT(137, 2) == 0xff0000, "%06x %06x %06x", DOT(137, 37), DOT(102, 2), DOT(137, 2));
    check("a width that is none leaves the one before", DOT(20, 58) == 0xff0000, "%06x", DOT(20, 58));
    check("an alpha that is none leaves the one before", (DOT(55, 65) >> 16) == 0xff && (DOT(55, 65) & 0xff) > 0x70 && (DOT(55, 65) & 0xff) < 0x90, "%06x", DOT(55, 65));
#undef DOT
    free(p.bits);
    remove_all();
}

/* A white square of 20 dots as a file, whose name may say how many of them make a point. */
static void white_square(const char *path) {
    uint8_t head[54] = {'B', 'M'}, row[60];
    const uint32_t numbers[][2] = {{2, 54 + 20 * sizeof row}, {10, 54}, {14, 40}, {18, 20}, {22, 20}};
    for (size_t i = 0; i < ARRAYSIZE(numbers); i++) memcpy(head + numbers[i][0], &numbers[i][1], 4);
    head[26] = 1;
    head[28] = 24;
    memset(row, 0xff, sizeof row);
    FILE *f = fopen(path, "wb");
    if (!f) return;
    fwrite(head, 1, sizeof head, f);
    for (int i = 0; i < 20; i++) fwrite(row, 1, sizeof row, f);
    fclose(f);
}

/* A picture with a width and a height of -1 has its own size. */
static void canvas_pictures(void) {
    static const struct { const char *name; int side; } named[] = {{"plain.bmp", 20}, {"two@2x.bmp", 10}, {"four@4x.bmp", 5}};
    char folder[MAX_PATH], path[3][MAX_PATH + 16];
    GetTempPathA(sizeof folder, folder);
    for (int i = 0; i < 3; i++) {
        snprintf(path[i], sizeof path[i], "%s%s", folder, named[i].name);
        white_square(path[i]);
    }
    begin(); create(1, 0, 0, BN_KIND_CANVAS, 0);
    op(BN_OP_CONTENT, 1);
    size_t at = open_part(), count = made();
    int ops = 0;
    put32(0);
    color_of(14, 0xff0000ff, &ops); OP(11, 0, 0, 200, 120);
    for (int i = 0; i < 3; i++) { OP(27, 0, 0, 0, 0, 5 + 40.0f * (float)i, 5, -1, -1); puts_(path[i]); }
    /* One of no size, and a part of one. */
    OP(27, 0, 0, 0, 0, 5, 40, 0, 0); puts_(path[0]);
    OP(27, 0, 0, 12, 6, 45, 40, -1, -1); puts_(path[1]);
    memcpy(made_bytes() + count, &ops, 4);
    close_part(at);
    check("a canvas with pictures without a size is read", end(), "not to its end");
    BnPixmap p = shot(10, 10, 200, 120);
#define DOT(x, y) (p.bits[(int)((y) * bn_host.scale) * p.w + (int)((x) * bn_host.scale)] & 0xffffff)
    for (int i = 0; i < 3; i++) {
        int x = 5 + 40 * i, side = named[i].side;
        char name[96];
        snprintf(name, sizeof name, "a picture without a size has its own: %s", named[i].name);
        check(name, DOT(x, 5) == 0xffffff && DOT(x + side - 1, 4 + side) == 0xffffff && DOT(x + side, 4 + side) == 0xff0000 && DOT(x + side - 1, 5 + side) == 0xff0000,
              "%06x %06x %06x %06x", DOT(x, 5), DOT(x + side - 1, 4 + side), DOT(x + side, 4 + side), DOT(x + side - 1, 5 + side));
    }
    check("one of no size is not there", DOT(5, 40) == 0xff0000, "%06x", DOT(5, 40));
    check("and a part of one has the size of the part", DOT(45, 40) == 0xffffff && DOT(50, 42) == 0xffffff && DOT(51, 42) == 0xff0000 && DOT(50, 43) == 0xff0000,
          "%06x %06x %06x %06x", DOT(45, 40), DOT(50, 42), DOT(51, 42), DOT(50, 43));
#undef DOT
    free(p.bits);
    remove_all();
    for (int i = 0; i < 3; i++) remove(path[i]);
}

void page_rules(void) {
    SetForegroundWindow(bn_host.window);
    hand_to(538, 638);
    said(ANY);
    huge_boxes();
    huge_letters();
    canvas_rules();
    canvas_pictures();
    events_of_the_gone();
    disabled();
    focus_and_keys();
    composing(FALSE);
    composing(TRUE);
    typing_ahead(FALSE);
    typing_ahead(TRUE);
    selecting();
    links();
    bars();
    overlays();
    typing();
    pasting();
    char picture_file[MAX_PATH * 3];
    if (GetEnvironmentVariableA("PAGES_PICTURE", picture_file, sizeof picture_file)) loading(picture_file);
    else puts("      without a picture to load");
    places();
    said_more();
    said_acts();
    said_links();
    readers();
    fallbacks();
    refused();
    ends();
}
