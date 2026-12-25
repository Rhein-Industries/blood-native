/* What the user does with fingers, a pen, all buttons of a mouse and the keys, how views scroll and zoom under that,
 * and what comes into fields and views from other programs. */
#include "replay.h"
#include <ole2.h>
#include <richedit.h>
#include <shellapi.h>
#include <shlobj.h>

/* Everything that happened since, with all that is told of it. What is left out is checked elsewhere. */
static char text[8192];
static const char *heard(void) {
    size_t n = 0;
    Event e;
    text[0] = 0;
    for (double end = bn_now() + 3000; bn_now() < end && take_event(120, &e) && n < sizeof text - 1200;) {
        char d[1100] = "";
        for (char *c = e.text; *c; c++) if (*c == '\x1f') *c = '|'; else if (*c == '\x1e') *c = '&'; else if (*c == '\n') *c = '/';
        const char *name = NULL;
        switch (e.kind) {
        case BN_EV_PRESS: name = "press"; snprintf(d, sizeof d, "*%g by %g at %g,%g", e.a, e.d - 1, round(e.b), round(e.c)); break;
        case BN_EV_CONTEXT: name = "context"; snprintf(d, sizeof d, "=%g,%g", round(e.a), round(e.b)); break;
        case BN_EV_ACTIVE: name = "active"; snprintf(d, sizeof d, "=%g", e.a); break;
        case BN_EV_DISMISS: name = "dismiss"; break;
        case BN_EV_SUBMIT: name = "submit"; break;
        case BN_EV_POINTER: {
            static const char *const phases[] = {"down", "move", "up", "cancel", "hover"}, *const kinds[] = {"mouse", "touch", "pen", "eraser"};
            name = "";
            snprintf(d, sizeof d, "%s %s%g.%u=%g,%g", phases[e.code & 7], kinds[e.code >> 16 & 3], e.d, e.code >> 8 & 0xff, round(e.a), round(e.b));
            break;
        }
        case BN_EV_KEY: { char *end_of = strchr(e.text, '|'); if (end_of) *end_of = 0; name = e.a != 0 ? "key" : "key up"; snprintf(d, sizeof d, "=%s%s%s%s", e.text, (int)e.c & 4 ? " waits" : "", (int)e.c & 2 ? " lost" : "", e.b != 0 ? " again" : ""); break; }
        case BN_EV_WHEEL: name = "wheel"; snprintf(d, sizeof d, "=%g,%g%s in %s", e.a, e.b, e.c != 0 ? "~" : "", e.text); break;
        case BN_EV_SCROLLING: name = e.code == BN_SCROLL_DRAG ? "drag" : e.code == BN_SCROLL_GLIDE ? "glide" : "rest"; if (e.a != 0 || e.b != 0) snprintf(d, sizeof d, " past %.0f,%.0f", e.a, e.b); break;
        case BN_EV_ZOOMED: name = "zoom"; snprintf(d, sizeof d, "=%.2f", e.a); break;
        case BN_EV_SCROLL: name = "scroll"; snprintf(d, sizeof d, "=%.0f,%.0f", e.a, e.b); break;
        case BN_EV_TEXT: name = "text"; snprintf(d, sizeof d, "=%s", e.text); break;
        case BN_EV_KEY_TEXT: name = "typed"; snprintf(d, sizeof d, "=%s", e.text); break;
        case BN_EV_TYPING: name = "typing"; snprintf(d, sizeof d, "=%s", e.text); break;
        case BN_EV_PASTE: name = "paste"; snprintf(d, sizeof d, "=%s", e.text); break;
        case BN_EV_PASTED: name = "pasted"; snprintf(d, sizeof d, "=%s", e.text); break;
        case BN_EV_COMPOSING: name = "composing"; snprintf(d, sizeof d, "=%s", e.text); break;
        case BN_EV_MENU_ITEM: name = "item"; snprintf(d, sizeof d, "=%s", e.text); break;
        case BN_EV_CARET: name = "caret"; snprintf(d, sizeof d, "=%.0f high", e.d); break;
        case BN_EV_DRAG_OVER: name = "over"; snprintf(d, sizeof d, "=%g", e.a); break;
        case BN_EV_OFFER: name = "offer"; snprintf(d, sizeof d, "=%s", e.text); break;
        case BN_EV_DROP: name = "drop"; snprintf(d, sizeof d, "=%g,%g %s", round(e.a), round(e.b), e.text); break;
        case BN_EV_CARRIED: name = "carried"; snprintf(d, sizeof d, "=%g", e.a); break;
        case BN_EV_FACTS: if (strncmp(e.text, "last_input|", 11) != 0) continue; name = "hand"; snprintf(d, sizeof d, " %s", e.text + 11); e.id = 0; break;
        default: continue;
        }
        n += (size_t)snprintf(text + n, sizeof text - n, "%s%s%s%s", n ? "; " : "", name, *name && *d && *d != ' ' ? " " : "", d);
        if (e.id) n += (size_t)snprintf(text + n, sizeof text - n, " #%llu", (unsigned long long)e.id);
        if (e.mods) n += (size_t)snprintf(text + n, sizeof text - n, " +%u", e.mods);
    }
    return text;
}

/* The same for a stretch of time. */
static const char *heard_for(double ms) {
    static char all[8192];
    all[0] = 0;
    for (double end = bn_now() + ms; bn_now() < end; Sleep(5)) {
        const char *s = heard();
        size_t n = strlen(all);
        if (*s) snprintf(all + n, sizeof all - n, "%s%s", n ? "; " : "", s);
    }
    return all;
}

static void touch_of(uint64_t id, float slop, uint8_t ways, BOOL for_good, float long_ms, uint8_t finds) {
    op(BN_OP_TOUCH, id);
    for (int i = 0; i < 4; i++) putf(slop);
    put8(ways); put8(for_good); putf(long_ms); put8(finds);
}
static void finger_to(uint32_t finger, uint64_t to) { begin(); command(BN_OP_FINGER); put32(finger); put64(to); end(); }
static void scroller(uint64_t id, uint8_t bounce, float zoom_max, double w, double h) {
    op(BN_OP_CONTENT, id);
    size_t at = open_part();
    put8(1); put8(1); put8(1); put8(1); put8(bounce); put8(0);
    for (int i = 0; i < 6; i++) putf(0);
    putf(1); putf(zoom_max); put8(0); put8(0);
    close_part(at);
    op(BN_OP_EXTENT, id); putf(w); putf(h);
}
/* A finger goes from one place to another in some steps, and stays there for a moment. */
static void drag_by(uint32_t finger, float x, float y, float to_x, float to_y) {
    for (int i = 1; i <= 5; i++) bn_finger(finger, 1, x + (to_x - x) * (float)i / 5, y + (to_y - y) * (float)i / 5, NULL);
}

/* ---- the buttons ---- */

static void buttons(void) {
    begin();
    create(1, 0, 0, BN_KIND_VIEW, 0); frame(1, 0, 0, 540, 640);
    create(2, 1, 0, BN_KIND_VIEW, 0); frame(2, 10, 10, 200, 100); wants(2, BN_WANTS_POINTER); touch_of(2, 0, 0, FALSE, 0, 0);
    create(3, 2, 0, BN_KIND_VIEW, 0); frame(3, 0, 0, 100, 50); wants(3, BN_WANTS_PRESS);
    create(4, 1, 2, BN_KIND_VIEW, 0); frame(4, 10, 200, 100, 50); wants(4, BN_WANTS_PRESS | BN_WANTS_CONTEXT);
    end();
    bn_hand(BN_HAND_POINTER);
    hand_to(50, 30);
    heard();
    send(MOUSEEVENTF_MIDDLEDOWN, 0, 0, 0); send(MOUSEEVENTF_MIDDLEUP, 0, 0, 0);
    same("the wheel button goes down and up in a view that hears of the pointer", heard(), "down mouse0.1=40,20 #2; up mouse0.1=40,20 #2");
    Sleep(600);
    send(MOUSEEVENTF_LEFTDOWN, 0, 0, 0); send(MOUSEEVENTF_LEFTUP, 0, 0, 0);
    same("one that shares it hears of a press on what is in it, too", heard(), "down mouse0.0=40,20 #2; up mouse0.0=40,20 #2; press *1 by 0 at 40,20 #3");
    send(MOUSEEVENTF_RIGHTDOWN, 0, 0, 0); send(MOUSEEVENTF_RIGHTUP, 0, 0, 0);
    same("and of the second button", heard(), "down mouse0.2=40,20 #2; up mouse0.2=40,20 #2");
    hand_to(50, 220);
    heard();
    send(MOUSEEVENTF_XDOWN, 0, 0, XBUTTON1); send(MOUSEEVENTF_XUP, 0, 0, XBUTTON1);
    same("the button that goes back is the window's", heard(), "down mouse0.3=50,220 #1; up mouse0.3=50,220 #1");
    send(MOUSEEVENTF_XDOWN, 0, 0, XBUTTON2); send(MOUSEEVENTF_XUP, 0, 0, XBUTTON2);
    same("and so is the one that goes on", heard(), "down mouse0.4=50,220 #1; up mouse0.4=50,220 #1");
    send(MOUSEEVENTF_MIDDLEDOWN, 0, 0, 0); send(MOUSEEVENTF_MIDDLEUP, 0, 0, 0);
    same("nobody hears of the wheel button where nobody asks", heard(), "");
    /* A second button while the first is down. */
    hand_to(50, 30);
    heard();
    send(MOUSEEVENTF_LEFTDOWN, 0, 0, 0);
    heard();
    send(MOUSEEVENTF_MIDDLEDOWN, 0, 0, 0); send(MOUSEEVENTF_MIDDLEUP, 0, 0, 0);
    same("another button besides the main one", heard(), "down mouse0.1=40,20 #2; up mouse0.1=40,20 #2");
    finger_to(0, 2);
    hand_to(60, 30);
    send(MOUSEEVENTF_LEFTUP, 0, 0, 0);
    same("a drag that the core gave to a view presses nothing", heard(), "move mouse0.0=50,20 #2; up mouse0.0=50,20 #2");
    remove_all();
}

static void more_keys(void) {
    begin(); create(1, 0, 0, BN_KIND_VIEW, 0); wants(1, BN_WANTS_KEYS | BN_FOCUSABLE); op(BN_OP_FOCUS, 1); end();
    heard();
    type(VK_BROWSER_BACK);
    same("the key that goes back", heard(), "key =BrowserBack #1; key up =BrowserBack #1");
    type(VK_MEDIA_PLAY_PAUSE);
    same("a key for music", heard(), "key =MediaPlayPause #1; key up =MediaPlayPause #1");
    SendMessageW(bn_host.window, WM_APPCOMMAND, (WPARAM)bn_host.window, MAKELPARAM(0, APPCOMMAND_BROWSER_BACKWARD | FAPPCOMMAND_MOUSE));
    same("a mouse whose driver sends that as a command", heard(), "key =BrowserBack #1; key up =BrowserBack #1");
    key('A', FALSE);
    heard();
    HWND other = CreateWindowExW(0, L"STATIC", L"Other", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 700, 100, 200, 100, NULL, NULL, NULL, NULL);
    SetForegroundWindow(other);
    SetFocus(other);
    same("a key that is down as the window loses the keyboard comes up", heard(), "key up =a lost #1");
    key('A', TRUE);
    DestroyWindow(other);
    SetForegroundWindow(bn_host.window);
    SetFocus(bn_host.window);
    remove_all();
}

/* ---- what is found under the pointer ---- */

static uint64_t at(float x, float y) { BnView *v = bn_pick(x, y, FALSE); return v ? v->id : 0; }

static void finding(void) {
    begin();
    create(1, 0, 0, BN_KIND_VIEW, 0); frame(1, 0, 0, 300, 300);
    create(2, 1, 0, BN_KIND_VIEW, 0); frame(2, 50, 50, 200, 200);
    create(3, 2, 0, BN_KIND_VIEW, 0); frame(3, 20, 20, 20, 20); wants(3, BN_WANTS_PRESS);
    touch_of(2, 0, 0, FALSE, 0, BN_FINDS_INSIDE);
    touch_of(3, 12, 0, FALSE, 0, 0);
    end();
    check("a layer that lets the pointer through still has its buttons", at(80, 80) == 3 && at(200, 200) == 1, "%llu and %llu", at(80, 80), at(200, 200));
    check("a small button can be hit beside its edge", at(60, 80) == 3 && at(101, 80) == 3 && at(103, 80) == 1, "%llu %llu %llu", at(60, 80), at(101, 80), at(103, 80));
    begin(); touch_of(2, 0, 0, FALSE, 0, BN_FINDS_ITSELF); end();
    check("one that is found itself hides what is in it", at(80, 80) == 2, "%llu", at(80, 80));
    begin(); op(BN_OP_LOOK, 2); put32(4096); touch_of(2, 0, 0, FALSE, 0, 0); end();
    check("nothing is found in one that is not to be found", at(80, 80) == 1, "%llu", at(80, 80));
    begin(); touch_of(3, 0, 0, FALSE, 0, BN_FINDS_ALL); end();
    check("but for what wants to be all the same", at(80, 80) == 3 && at(100, 100) == 1, "%llu %llu", at(80, 80), at(100, 100));
    begin(); touch_of(3, 30, 0, FALSE, 0, 0); op(BN_OP_LOOK, 2); put32(128); end();
    click_at(100, 80);
    same("a press beside the edge is one", heard(), "hand pointer; press *1 by 0 at 30,10 #3");
    check("what clips it cuts that off", at(45, 80) == 1, "%llu", at(45, 80));
    remove_all();
    check("nothing is left of it", bn_reopeners == 0, "%d", bn_reopeners);
}

/* ---- fingers ---- */

static void swipes(void) {
    begin();
    create(1, 0, 0, BN_KIND_SCROLL, 0); frame(1, 0, 0, 300, 200); wants(1, BN_WANTS_SCROLL); scroller(1, 2, 1, 300, 900);
    create(2, 1, 0, BN_KIND_VIEW, 0); frame(2, 0, 0, 300, 150); wants(2, BN_WANTS_POINTER); touch_of(2, 0, BN_WAY_LEFT | BN_WAY_RIGHT, FALSE, 0, 0);
    create(3, 2, 0, BN_KIND_VIEW, 0); frame(3, 0, 0, 300, 60); wants(3, BN_WANTS_PRESS | BN_WANTS_ACTIVE);
    end();
    heard();
    bn_finger(7, 0, 100, 30, NULL);
    bn_finger(7, 2, 100, 30, NULL);
    same("a tap", heard(), "hand touch; down touch1.0=100,30 #2; active =1 #3; up touch1.0=100,30 #2; active =0 #3; press *1 by 1 at 100,30 #3");
    bn_finger(7, 0, 100, 30, NULL);
    same("on something that scrolls a finger that stays looks like a press after a moment", heard_for(200), "down touch1.0=100,30 #2; active =1 #3");
    bn_finger(7, 1, 80, 30, NULL);
    finger_to(1, 2);
    bn_finger(7, 1, 60, 30, NULL);
    bn_finger(7, 2, 60, 30, NULL);
    same("one that the core gives to a view presses nothing", heard(), "move touch1.0=80,30 #2; active =0 #3; move touch1.0=60,30 #2; up touch1.0=60,30 #2");
    /* Up and down nobody else waits for it. */
    bn_finger(7, 0, 100, 100, NULL);
    drag_by(7, 100, 100, 100, 60);
    Sleep(80);
    bn_finger(7, 2, 100, 60, NULL);
    heard();
    check("one that goes up scrolls at once", bn_find(1)->at_y > 25 && bn_find(1)->at_y <= 40, "at %g", bn_find(1)->at_y);
    begin(); op(BN_OP_SCROLL_TO, 1); putf(0); putf(0); put8(0); touch_of(2, 0, 15, FALSE, 0, 0); end();
    bn_finger(7, 0, 100, 100, NULL);
    drag_by(7, 100, 100, 100, 60);
    check("but not where the view may want it", bn_find(1)->at_y == 0, "at %g", bn_find(1)->at_y);
    finger_to(1, 0);
    drag_by(7, 100, 60, 100, 40);
    check("until the core says that it may, from where it is by then", bn_find(1)->at_y > 10 && bn_find(1)->at_y <= 20, "at %g", bn_find(1)->at_y);
    finger_to(1, 2);
    double was = bn_find(1)->at_y;
    drag_by(7, 100, 40, 100, 20);
    check("and no longer when it takes it away", bn_find(1)->at_y == was, "from %g to %g", was, bn_find(1)->at_y);
    bn_finger(7, 3, 0, 0, NULL);
    const char *s = heard();
    check("a finger that the system takes is cancelled where it was last", strstr(s, "cancel touch1.0=100,") != NULL && !strstr(s, "press"), "%s", s);
    begin(); op(BN_OP_SCROLL_TO, 1); putf(0); putf(0); put8(0); end();

    /* A view that has them for itself, but for those that go up and down. */
    begin(); touch_of(2, 0, (BN_WAY_UP | BN_WAY_DOWN) << 4, TRUE, 0, 0); end();
    heard();
    bn_finger(7, 0, 100, 100, NULL);
    drag_by(7, 100, 100, 100, 60);
    s = heard();
    check("a view can leave a finger to what scrolls around it", strncmp(s, "down touch1.0=100,100 #2; ", 26) == 0 && strstr(s, "cancel touch1.0=") && bn_find(1)->at_y > 20, "%s", s);
    Sleep(80);
    bn_finger(7, 2, 100, 60, NULL);
    begin(); op(BN_OP_SCROLL_TO, 1); putf(0); putf(0); put8(0); end();
    bn_finger(7, 0, 100, 100, NULL);
    drag_by(7, 100, 100, 50, 100);
    drag_by(7, 50, 100, 50, 40);
    s = heard();
    check("one that went elsewhere first stays with it", !strstr(s, "cancel") && bn_find(1)->at_y == 0, "%s", s);
    bn_finger(7, 2, 50, 40, NULL);
    begin(); touch_of(2, 0, BN_WAY_LEFT | BN_WAY_RIGHT, FALSE, 0, 0); end();
    heard();

    /* Two of them. */
    bn_finger(7, 0, 100, 30, NULL);
    bn_finger(9, 0, 200, 40, NULL);
    bn_finger(9, 1, 210, 40, NULL);
    bn_finger(7, 2, 100, 30, NULL);
    bn_finger(4, 0, 50, 40, NULL);
    bn_finger(9, 2, 210, 40, NULL);
    bn_finger(4, 3, 50, 40, NULL);
    s = heard();
    check("each finger has its number, and that is free again after it", strstr(s, "down touch1.0=100,30") && strstr(s, "down touch2.0=200,40") && strstr(s, "move touch2.0=210,40") && strstr(s, "down touch1.0=50,40") && strstr(s, "cancel touch1.0=50,40"), "%s", s);

    BnHow pen = {BN_POINTS_PEN, 0.25f, 10, -20};
    bn_finger(3, 0, 100, 100, &pen);
    bn_finger(3, 2, 100, 100, &pen);
    Event e;
    char got[200] = "";
    while (take_event(120, &e)) if (e.kind == BN_EV_POINTER && (e.code & 0xff) == 0) { snprintf(got, sizeof got, "%u %s", e.code >> 16 & 0xff, e.text); for (char *c = got; *c; c++) if (*c == '\x1f') *c = ' '; }
    same("a pen says how hard it is pressed and how it leans", got, "2 100 100 0.25 10 -20");

    begin(); wants(3, BN_WANTS_PRESS | BN_WANTS_CONTEXT); end();
    bn_finger(7, 0, 100, 30, NULL);
    Sleep(300);
    said_for(400, 0);
    bn_finger(7, 2, 100, 30, NULL);
    begin(); touch_of(3, 0, 0, FALSE, 400, 0); end();
    heard();
    bn_finger(7, 0, 100, 30, NULL);
    char all[600] = "";
    for (int i = 0; i < 6; i++) { strncat(all, heard(), 90); Sleep(20); }
    bn_finger(7, 2, 100, 30, NULL);
    check("holding a finger down opens no menu where it does something else", !strstr(all, "context"), "%s", all);
    remove_all();
}

/* Controls that show as pictures, as what is faded does: their windows get no finger. */
static void controls(void) {
    begin();
    create(1, 0, 0, BN_KIND_VIEW, 0); frame(1, 0, 0, 300, 300); op(BN_OP_LOOK, 1); put32(64); putf(0.5);
    create(2, 1, 0, BN_KIND_CONTROL, 0); frame(2, 20, 20, 100, 30); control(2, BN_BUTTON, 0, "Go");
    create(3, 1, 2, BN_KIND_CONTROL, 0); frame(3, 20, 60, 100, 30); control(3, BN_CHECKBOX, 0, "Tick");
    create(4, 1, 3, BN_KIND_CONTROL, 0); frame(4, 20, 100, 116, 30); control(4, BN_SLIDER, 0, "Level");
    create(5, 1, 4, BN_KIND_CONTROL, 0); frame(5, 20, 140, 60, 30); control(5, BN_SWITCH, 0, "On");
    end();
    said(0);
    static const float places[][2] = {{60, 35}, {30, 75}, {30, 155}};
    for (int i = 0; i < 3; i++) { bn_finger(1, 0, places[i][0], places[i][1], NULL); bn_finger(1, 2, places[i][0], places[i][1], NULL); }
    same("a tap presses a button and turns what is on or off", said(MAIN), "press #2=1; toggle #3=1; toggle #5=1");
    bn_finger(1, 0, 53, 115, NULL);
    bn_finger(1, 1, 78, 115, NULL);
    bn_finger(1, 2, 78, 115, NULL);
    same("a slider goes along with the finger", said(MAIN), "number #4=0.5");
    remove_all();
}

static void pulling(void) {
    begin();
    create(1, 0, 0, BN_KIND_SCROLL, 0); frame(1, 0, 0, 300, 200); wants(1, BN_WANTS_SCROLL_STATE); scroller(1, 0, 1, 300, 900);
    create(2, 1, 0, BN_KIND_VIEW, 0); frame(2, 0, 0, 300, 900);
    end();
    heard();
    bn_finger(1, 0, 100, 50, NULL);
    drag_by(1, 100, 50, 100, 150);
    BnView *v = bn_find(1);
    check("content is pulled past its edge, less than the finger goes", v->past_y < -20 && v->past_y > -60 && v->at_y == 0, "%g past", v->past_y);
    check("and is drawn there", bn_view_world(bn_find(2)).f > 20, "%g", bn_view_world(bn_find(2)).f);
    Sleep(80);
    double pulled = v->past_y;
    bn_finger(1, 2, 100, 150, NULL);
    const char *s = said_for(900, 0);
    (void)s;
    check("let go it comes back", v->past_y == 0 && !bn_scroll_moves(v), "%g", v->past_y);
    begin(); wants(1, BN_WANTS_SCROLL_STATE); end();
    bn_finger(1, 0, 100, 50, NULL);
    drag_by(1, 100, 50, 100, 150);
    s = heard();
    char want[60];
    snprintf(want, sizeof want, "drag past 0,%.0f", pulled);
    check("the app hears how far", strstr(s, want) != NULL, "%s in %s", want, s);
    Sleep(80);
    bn_finger(1, 2, 100, 150, NULL);
    s = heard_for(900);
    const char *glide = strstr(s, "glide past"), *rest = strstr(s, "rest #1");
    check("that it was let go there, and when it rests", glide == s && rest && !strstr(rest, "glide"), "%s", s);
    /* Thrown against the end it goes a little farther and comes back. */
    begin(); op(BN_OP_SCROLL_TO, 1); putf(0); putf(660); put8(0); end();
    bn_finger(1, 0, 100, 150, NULL);
    for (int i = 1; i <= 4; i++) { Sleep(8); bn_finger(1, 1, 100, 150 - 8 * (float)i, NULL); }
    bn_finger(1, 2, 100, 118, NULL);
    double most = 0;
    for (double end = bn_now() + 1200; bn_now() < end;) { bn_next(5); most = max(most, v->past_y); }
    check("what is thrown against its end goes past it for a moment", most > 1 && v->past_y == 0 && v->at_y == 700, "%g past, then %g at %g", most, v->past_y, v->at_y);
    begin(); scroller(1, 2, 1, 300, 900); end();
    bn_finger(1, 0, 100, 150, NULL);
    drag_by(1, 100, 150, 100, 50);
    check("not where the app forbids it", v->past_y == 0, "%g", v->past_y);
    bn_finger(1, 2, 100, 50, NULL);
    heard();
    /* The app moves it. */
    begin(); op(BN_OP_SCROLL_TO, 1); putf(0); putf(100); put8(1); end();
    same("a way that the app has it go is told, too", heard_for(400), "glide #1; rest #1");
    hand_to(100, 100);
    send(MOUSEEVENTF_WHEEL, 0, 0, (DWORD)-WHEEL_DELTA);
    same("and a turn of the wheel", heard_for(300), "hand pointer; glide #1; rest #1");
    send(MOUSEEVENTF_WHEEL, 0, 0, (DWORD)-40);
    same("on a touchpad it rests after a moment", heard_for(400), "drag #1; rest #1");
    remove_all();
}

static void zooming(void) {
    begin();
    create(1, 0, 0, BN_KIND_SCROLL, 0); frame(1, 0, 0, 300, 200); wants(1, BN_WANTS_SCROLL); scroller(1, 0, 4, 300, 200);
    create(2, 1, 0, BN_KIND_VIEW, 0); frame(2, 0, 0, 300, 200); ground(2, 0xffffffff);
    create(3, 2, 0, BN_KIND_VIEW, 0); frame(3, 140, 90, 20, 20); ground(3, 0xff0000ff); wants(3, BN_WANTS_PRESS);
    end();
    heard();
    bn_finger(1, 0, 100, 100, NULL);
    bn_finger(2, 0, 200, 100, NULL);
    for (int i = 1; i <= 5; i++) { bn_finger(1, 1, 100 - 10 * (float)i, 100, NULL); bn_finger(2, 1, 200 + 10 * (float)i, 100, NULL); }
    BnView *v = bn_find(1);
    BnMatrix m = bn_view_world(bn_find(3));
    check("two fingers make it larger", fabsf(v->zoom - 2) < 0.01f, "%g", v->zoom);
    check("around what is between them", fabs(m.e + 20 - 150) < 1 && fabs(m.f + 20 - 100) < 1, "at %g %g", m.e + 20, m.f + 20);
    bn_finger(1, 2, 50, 100, NULL);
    double was = v->at_x;
    drag_by(2, 250, 100, 230, 100);
    check("the one that is left moves it", v->at_x > was + 15, "from %g to %g", was, v->at_x);
    Sleep(80);
    bn_finger(2, 2, 230, 100, NULL);
    const char *s = heard();
    check("the app hears how large it is, and then where", strstr(s, "zoom =2.00 #1; scroll =1") != NULL, "%s", s);
    m = bn_view_world(bn_find(3));
    click_at((double)m.e + 30, (double)m.f + 30);
    same("a press counts in the content's own points", heard(), "hand pointer; press *1 by 0 at 15,15 #3");
    BnPixmap p = shot((double)m.e + 30, (double)m.f + 30, 2, 2);
    check("and it is drawn so large", p.bits && (p.bits[0] & 0xffffff) == 0xff0000, "%06x", p.bits ? p.bits[0] & 0xffffff : 0);
    free(p.bits);
    begin(); op(BN_OP_ZOOM_TO, 1); putf(9); putf(0); putf(0); put8(0); end();
    check("the app cannot make it larger than it said", v->zoom == 4 && v->at_x == 0, "%g at %g", v->zoom, v->at_x);
    begin(); op(BN_OP_ZOOM_TO, 1); putf(1); putf(0); putf(0); put8(1); end();
    said_for(500, 0);
    check("it goes there by itself", v->zoom == 1 && !bn_scroll_moves(v), "%g", v->zoom);
    hand_to(150, 100);
    heard();
    key(VK_CONTROL, FALSE);
    send(MOUSEEVENTF_WHEEL, 0, 0, WHEEL_DELTA);
    said(0);
    key(VK_CONTROL, TRUE);
    said(0);
    check("Ctrl and the wheel do so as well", fabsf(v->zoom - 1.1f) < 0.01f, "%g", v->zoom);
    begin(); wants(3, BN_WANTS_PINCH); end();
    m = bn_view_world(bn_find(3));
    hand_to((double)m.e + 11, (double)m.f + 11);
    heard();
    bn_wheel(m.e + 11, m.f + 11, 0, -0.5, TRUE, TRUE);
    s = heard();
    check("what asks for pinches gets them as a wheel with Ctrl", strncmp(s, "wheel =0,-24~ in 10|10|", 23) == 0 && strstr(s, " +2"), "%s", s);
    remove_all();
}

static void sticking(void) {
    begin();
    create(1, 0, 0, BN_KIND_SCROLL, 0); frame(1, 0, 0, 300, 200); scroller(1, 0, 1, 300, 900);
    create(2, 1, 0, BN_KIND_VIEW, 0); frame(2, 0, 50, 300, 400);
    create(3, 2, 0, BN_KIND_VIEW, 0); frame(3, 0, 0, 300, 30); ground(3, 0x00ff00ff); wants(3, BN_WANTS_PRESS);
    put8(1); /* never read: an operation says how long it is */
    op(BN_OP_FRAME, 3); putf(0); putf(0); putf(300); putf(30); for (int i = 0; i < 4; i++) putf(0); put8(1); for (int i = 0; i < 4; i++) putf(0);
    op(BN_OP_SCROLL_TO, 1); putf(0); putf(20); put8(0);
    end();
    float y[3];
    y[0] = bn_view_world(bn_find(3)).f;
    begin(); op(BN_OP_SCROLL_TO, 1); putf(0); putf(200); put8(0); end();
    y[1] = bn_view_world(bn_find(3)).f;
    said(0);
    BnPixmap p = shot(100, 10, 2, 2);
    click_at(100, 10);
    same("a header that is held in sight can be pressed there", heard(), "press *1 by 0 at 100,10 #3");
    begin(); op(BN_OP_SCROLL_TO, 1); putf(0); putf(440); put8(0); end();
    y[2] = bn_view_world(bn_find(3)).f;
    check("it goes along until it is at the edge, stays, and leaves with what it belongs to", y[0] == 30 && y[1] == 0 && y[2] == -20, "%g %g %g", y[0], y[1], y[2]);
    check("and is drawn there", p.bits && (p.bits[0] & 0xffffff) == 0x00ff00, "%06x", p.bits ? p.bits[0] & 0xffffff : 0);
    free(p.bits);
    remove_all();
}

/* ---- fields ---- */

typedef struct { uint8_t spelling, does, flags; uint32_t caret, tells; } Typing;
static void typing_of(uint64_t id, Typing t) {
    op(BN_OP_TYPING, id);
    put8(0); put8(0); put8(0); put8(t.spelling); put8(0); put8(0); put8(0); put8(t.does); put32(t.caret); put32(0);
    put8(t.flags); put32(t.tells); putd(0);
}
static void one_field(BOOL many, const char *words, Typing t) {
    remove_all();
    begin();
    create(1, 0, 0, BN_KIND_INPUT, 0); frame(1, 10, 10, 200, 80); field(1, many, words); wants(1, BN_FOCUSABLE); typing_of(1, t);
    op(BN_OP_FOCUS, 1);
    end();
    heard();
}

static void entering(void) {
    one_field(TRUE, "a", (Typing){.does = BN_DOES_SEND});
    type(VK_END);
    type(VK_RETURN);
    const char *s = heard();
    check("Enter sends in a field of several lines, where the app says so", strncmp(s, "submit #1", 9) == 0 && !strstr(s, "text"), "%s", s);
    with(VK_SHIFT, VK_RETURN);
    check("and Shift with it breaks the line", strstr(heard(), "text =a/") != NULL && !strstr(text, "submit"), "%s", text);
    with(VK_MENU, VK_RETURN);
    check("as Alt does", strstr(heard(), "text =a//") != NULL && !strstr(text, "submit"), "%s", text);
    one_field(TRUE, "a", (Typing){0});
    type(VK_END);
    type(VK_RETURN);
    check("otherwise it breaks the line", strncmp(heard(), "text =a/", 8) == 0 && !strstr(text, "submit"), "%s", text);
}

static void settings(void) {
    one_field(FALSE, "one", (Typing){0});
    LRESULT out = 0;
    (void)out;
    one_field(FALSE, "one", (Typing){.tells = BN_TELLS_TYPING | BN_TELLS_CARET});
    type(VK_END);
    heard();
    type('X');
    const char *s = heard();
    const char *typing = strstr(s, "typing =x"), *changed = strstr(s, "text =onex"), *caret = strstr(s, "caret =");
    check("a field that is asked to tells of a key, of the text and of its caret", typing && changed && caret && typing < changed, "%s", s);
    type(VK_BACK);
    check("Backspace has its name", strstr(heard(), "typing =Backspace #1") == text, "%s", text);
    begin(); op(BN_OP_INSERT, 1); puts_("!?"); end();
    check("the app types into it as the user does", strstr(heard(), "text =one!? #1") != NULL, "%s", text);
    begin(); command(BN_OP_EDIT); put8(BN_EDIT_UNDO); put64(1); end();
    check("which one step takes back", strstr(heard(), "text =one #1") != NULL, "%s", text);
    begin(); command(BN_OP_EDIT); put8(BN_EDIT_SELECT_ALL); put64(1); command(BN_OP_EDIT); put8(BN_EDIT_CUT); put64(1); end();
    heard();
    same("and it cuts what it selected", clipboard(), "one");

    one_field(FALSE, "some words", (Typing){.flags = 2, .caret = 0xff00ffff});
    int from, to;
    bn_edit_selection(bn_find(1), &from, &to);
    check("a field may select all as it gets the focus", from == 0 && to == 10, "%d to %d", from, to);
    begin(); command(BN_OP_BLUR); end();
    click_at(40, 20);
    said(0);
    bn_edit_selection(bn_find(1), &from, &to);
    check("by a click, too", from == 0 && to == 10, "%d to %d", from, to);
    click_at(20, 20);
    said(0);
    bn_edit_selection(bn_find(1), &from, &to);
    check("and the next one puts the caret somewhere", from == to, "%d to %d", from, to);
    type(VK_END);
    said(0);
    BnPixmap p = shot(10, 10, 200, 80);
    int n = 0;
    for (int i = 0; i < p.w * p.h; i++) n += (p.bits[i] & 0xffffff) == 0xff00ff;
    free(p.bits);
    check("the caret has the color that the app wants", n > 5, "%d dots", n);
    begin(); typing_of(1, (Typing){.flags = 1, .caret = 0xff00ffff}); end();
    p = shot(10, 10, 200, 80);
    n = 0;
    for (int i = 0; i < p.w * p.h; i++) n += (p.bits[i] & 0xffffff) == 0xff00ff;
    free(p.bits);
    check("or does not show", n == 0, "%d dots", n);
    remove_all();
}

/* What the user typed is newer than what the app last said, which changed settings must not bring back. */
static void kept(void) {
    static const struct { UINT msg; const char *what; } news[] = {{WM_SETTINGCHANGE, "changed settings"}, {WM_FONTCHANGE, "new fonts"}, {WM_THEMECHANGED, "another theme"}};
    one_field(FALSE, "one", (Typing){0});
    type(VK_END);
    type('X');
    type('Y');
    type(VK_LEFT);
    heard();
    for (size_t i = 0; i < ARRAYSIZE(news); i++) {
        SendMessageW(bn_host.window, news[i].msg, 0, 0);
        const char *s = heard();
        int from, to;
        size_t at;
        bn_edit_selection(bn_find(1), &from, &to);
        char *t = bn_edit_text(bn_find(1), &at);
        check(news[i].what, strcmp(t, "onexy") == 0 && from == 4 && to == 4 && !strstr(s, "text"), "'%s', %d to %d, told %s", t, from, to, s);
        free(t);
    }
    begin(); command(BN_OP_APPEARANCE); put8(2); end();
    heard();
    char *t = bn_edit_text(bn_find(1), NULL);
    same("and a dark look leave what is typed into a field, and its caret", t, "onexy");
    free(t);
    begin(); command(BN_OP_APPEARANCE); put8(0); end();
    type('Z');
    check("where one types on", strstr(heard(), "text =onexzy #1") != NULL, "%s", text);
    remove_all();
}

static void turns(void) {
    UINT letters = 3, lines = 3;
    SystemParametersInfoW(SPI_GETWHEELSCROLLCHARS, 0, &letters, 0);
    SystemParametersInfoW(SPI_GETWHEELSCROLLLINES, 0, &lines, 0);
    remove_all();
    begin(); create(1, 0, 0, BN_KIND_VIEW, 0); frame(1, 0, 0, 300, 300); wants(1, BN_WANTS_WHEEL); end();
    hand_to(100, 100);
    heard();
    BOOL set = SystemParametersInfoW(SPI_SETWHEELSCROLLCHARS, 5, NULL, 0);
    send(MOUSEEVENTF_HWHEEL, 0, 0, 60);
    const char *s = heard();
    check("a part of a step to the side goes by the letters that the user set", set && strstr(s, "wheel =40,0~"), "%s", s);
    send(MOUSEEVENTF_HWHEEL, 0, 0, WHEEL_DELTA);
    s = heard();
    check("a whole step among parts is told as they are", strncmp(s, "wheel =80,0~", 12) == 0, "%s", s);
    SystemParametersInfoW(SPI_SETWHEELSCROLLCHARS, letters, NULL, 0);

    char many[400] = "";
    for (int i = 0; i < 60; i++) strcat(many, "word\n");
    one_field(TRUE, many, (Typing){0});
    BnView *v = bn_find(1);
    BnBox first = {0};
    hand_to(60, 40);
    type(VK_NEXT); type(VK_NEXT);
    heard();
    bn_edit_spot(v, 0, &first);
    float was = first.top;
    SystemParametersInfoW(SPI_SETWHEELSCROLLLINES, WHEEL_PAGESCROLL, NULL, 0);
    send(MOUSEEVENTF_WHEEL, 0, 0, (DWORD)-WHEEL_DELTA);
    heard();
    bn_edit_spot(v, 0, &first);
    float down = first.top;
    send(MOUSEEVENTF_WHEEL, 0, 0, WHEEL_DELTA);
    heard();
    bn_edit_spot(v, 0, &first);
    SystemParametersInfoW(SPI_SETWHEELSCROLLLINES, lines, NULL, 0);
    check("a wheel that turns whole pages does so in a field", was < -50 && down < was - 40 && down > was - 90 && fabsf(first.top - was) < 3, "from %g to %g and %g", was, down, first.top);
    remove_all();
}

static BOOL in_menu;
static void CALLBACK leave_menu(HWND w, UINT msg, UINT_PTR id, DWORD now) {
    (void)w; (void)msg; (void)id; (void)now;
    GUITHREADINFO g = {.cbSize = sizeof g};
    if (GetGUIThreadInfo(GetCurrentThreadId(), &g) && g.flags & (GUI_INMENUMODE | GUI_SYSTEMMENUMODE)) { in_menu = TRUE; EndMenu(); }
}

static void window_keys(void) {
    one_field(FALSE, "one", (Typing){0});
    UINT_PTR timer = SetTimer(NULL, 0, 100, leave_menu);
    in_menu = FALSE;
    with(VK_MENU, VK_SPACE);
    const char *s = heard();
    check("Alt+Space opens the menu of the window, from a field too", in_menu && !strstr(s, "text"), "%s", s);
    KillTimer(NULL, timer);
    remove_all();
}

/* The core goes on with what is held where a view was that goes away. */
static void taken_away(void) {
    remove_all();
    begin();
    create(1, 0, 0, BN_KIND_VIEW, 0); frame(1, 0, 0, 300, 300);
    create(2, 1, 0, BN_KIND_VIEW, 0); frame(2, 10, 10, 100, 100); wants(2, BN_WANTS_POINTER);
    end();
    hand_to(50, 50);
    heard();
    send(MOUSEEVENTF_LEFTDOWN, 0, 0, 0);
    check("a view that wants the mouse has it", strstr(heard(), "down mouse0.0=40,40 #2") != NULL, "%s", text);
    begin(); op(BN_OP_REMOVE, 2); end();
    hand_to(60, 50);
    send(MOUSEEVENTF_LEFTUP, 0, 0, 0);
    const char *s = heard();
    check("a drag whose view goes away is told to the end", strstr(s, "move mouse0.0=60,50 #1") && strstr(s, "up mouse0.0=60,50 #1"), "%s", s);
    begin();
    create(3, 0, 1, BN_KIND_VIEW, 1); frame(3, 10, 150, 100, 100); wants(3, BN_WANTS_POINTER);
    end();
    bn_finger(7, BN_POINTER_DOWN, 50, 200, NULL);
    heard();
    begin(); op(BN_OP_REMOVE, 3); end();
    bn_finger(7, BN_POINTER_UP, 50, 200, NULL);
    same("so is a finger on something in front of the page", heard(), "up touch1.0=50,200 #1");
    remove_all();
}

static void first_keys(void) {
    one_field(FALSE, "ab", (Typing){0});
    begin();
    command(BN_OP_TAKE_KEYS); put16(4); put32(BN_CTRL); puts_("a"); put32(0); puts_("x"); put32(0); puts_("Enter"); put32(BN_SHIFT); puts_("ArrowLeft");
    end();
    type(VK_END);
    heard();
    type('X');
    const char *s = heard();
    check("a key that the app wants first waits", strncmp(s, "key =x waits #1", 15) == 0 && !strstr(s, "text"), "%s", s);
    begin(); command(BN_OP_PASS_KEY); put8(1); end();
    same("and goes to the field when the app has no use for it", heard(), "text =abx #1");
    type('X');
    heard();
    begin(); command(BN_OP_PASS_KEY); put8(0); end();
    same("but not when it used it", heard(), "");
    type('Y');
    check("others go to the field as ever", strncmp(heard(), "text =abxy", 10) == 0, "%s", text);
    type(VK_RETURN);
    heard();
    begin(); command(BN_OP_PASS_KEY); put8(1); end();
    same("Enter sends after all", heard(), "submit #1");
    with(VK_CONTROL, 'A');
    check("a shortcut", strstr(heard(), "key =a waits #1 +2") != NULL, "%s", text);
    begin(); command(BN_OP_PASS_KEY); put8(1); end();
    said(0);
    int from, to;
    bn_edit_selection(bn_find(1), &from, &to);
    check("which the field then follows", from == 0 && to == 4, "%d to %d", from, to);
    begin(); typing_of(1, (Typing){.flags = 4}); end();
    type(VK_END);
    heard();
    type('X');
    check("what is typed into a secret never waits", strncmp(heard(), "text =abxyx", 11) == 0, "%s", text);
    begin(); command(BN_OP_TAKE_KEYS); put16(0); end();
    remove_all();
}

static void own_items(void) {
    one_field(FALSE, "some words", (Typing){0});
    begin();
    op(BN_OP_MENU, 1); put16(1); puts_("quote"); puts_("Quote &this");
    op(BN_OP_SELECT, 1); put64(5); put64(10);
    end();
    said(0);
    hand_to(60, 20);
    send(MOUSEEVENTF_RIGHTDOWN, 0, 0, 0); send(MOUSEEVENTF_RIGHTUP, 0, 0, 0);
    said(0);
    type(VK_UP); /* the last one */
    type(VK_RETURN);
    const char *s = heard();
    check("the app's own item in the menu of a field gets what is selected", strstr(s, "item =quote|words #1") != NULL, "%s", s);
    remove_all();
    begin();
    create(1, 0, 0, BN_KIND_TEXT, 0); frame(1, 10, 10, 200, 30);
    op(BN_OP_CONTENT, 1);
    size_t part = open_part();
    put8(0); put32(0); put8(1); put8(1); put32(1); puts_("Selectable"); puts_(""); style(0x202020ff, 14);
    close_part(part);
    op(BN_OP_MENU, 1); put16(1); puts_("look"); puts_("Look it up");
    end();
    said(0);
    hand_to(30, 20);
    send(MOUSEEVENTF_RIGHTDOWN, 0, 0, 0); send(MOUSEEVENTF_RIGHTUP, 0, 0, 0);
    said(0);
    type(VK_UP);
    type(VK_RETURN);
    s = heard();
    check("so does one in the menu of a text, for the word that was pressed", strstr(s, "item =look|Selectable #1") != NULL, "%s", s);
    begin(); command(BN_OP_EDIT); put8(BN_EDIT_COPY); put64(0); end();
    same("and the app copies what is selected on the page", clipboard(), "Selectable");
    remove_all();
}

static void typing_goal(void) {
    begin();
    create(1, 0, 0, BN_KIND_VIEW, 0); frame(1, 10, 10, 200, 30); wants(1, BN_WANTS_KEYS | BN_FOCUSABLE);
    create(2, 0, 1, BN_KIND_INPUT, 0); frame(2, 10, 60, 200, 30); field(2, FALSE, ""); wants(2, BN_FOCUSABLE);
    op(BN_OP_FOCUS, 1);
    command(BN_OP_TYPE_INTO); put64(2);
    end();
    heard();
    type('A');
    check("a letter is the core's, which sends it on", strncmp(heard(), "key =a #1", 9) == 0 && bn_host.focus->id == 1, "%s", text);
    PostMessageW(bn_host.window, WM_KEYDOWN, VK_PROCESSKEY, 1);
    said(0);
    check("the field gets the focus once an input method begins", bn_host.focus && bn_host.focus->id == 2, "%llu", bn_host.focus ? (unsigned long long)bn_host.focus->id : 0);
    begin(); command(BN_OP_TYPE_INTO); put64(0); end();
    remove_all();
}

/* A finger that stops what comes back from past an edge, and does nothing else, must not leave it there. */
static void caught_past_an_edge(void) {
    remove_all();
    begin();
    create(1, 0, 0, BN_KIND_SCROLL, 0); frame(1, 0, 0, 300, 200); wants(1, BN_WANTS_SCROLL_STATE); scroller(1, 0, 1, 300, 900);
    create(2, 1, 0, BN_KIND_VIEW, 0); frame(2, 0, 0, 300, 900); wants(2, BN_WANTS_PRESS);
    end();
    BnView *v = bn_find(1);
    for (int given = 0; given < 2; given++) {
        bn_finger(1, 0, 100, 50, NULL);
        drag_by(1, 100, 50, 100, 150);
        Sleep(80);
        bn_finger(1, 2, 100, 150, NULL);
        Sleep(20);
        bn_next(0);
        bn_finger(1, 0, 100, 60, NULL);
        double held = v->past_y;
        Sleep(60);
        bn_next(0);
        check("a finger on what comes back holds it", held < -5 && v->past_y == held, "%g, then %g", held, v->past_y);
        if (given) finger_to(1, 2);
        bn_finger(1, 2, 100, 60, NULL);
        heard_for(900);
        check(given ? "one that the core gave to a view lets it go, too" : "and lets it go on when it is lifted", v->past_y == 0 && !bn_scroll_moves(v), "%g", v->past_y);
    }
    remove_all();
}

static void contact(uint32_t id, UINT msg, BOOL pen, uint32_t flags, int change, float x, float y) {
    BnContact c = {.id = id, .msg = msg, .flags = flags, .change = change, .pen = pen, .x = x, .y = y, .how = {pen ? BN_POINTS_PEN : BN_POINTS_TOUCH, 0.5f, 0, 0}};
    bn_contact(&c);
}

/* What the messages of a touch screen and a pen come to. Wine has none, so they are made here from what Windows says in them. */
static void contacts(void) {
    enum { ON = POINTER_FLAG_INRANGE | POINTER_FLAG_INCONTACT, NEAR_BY = POINTER_FLAG_INRANGE, TAKEN = POINTER_FLAG_CANCELED };
    remove_all();
    begin();
    create(1, 0, 0, BN_KIND_VIEW, 0); frame(1, 0, 0, 540, 400);
    create(2, 1, 0, BN_KIND_VIEW, 0); frame(2, 0, 0, 540, 40); wants(2, BN_WINDOW_DRAG);
    create(3, 1, 2, BN_KIND_VIEW, 0); frame(3, 0, 100, 200, 100); wants(3, BN_WANTS_PRESS | BN_WANTS_CONTEXT);
    create(4, 1, 3, BN_KIND_VIEW, 0); frame(4, 0, 250, 200, 100); wants(4, BN_WANTS_POINTER);
    end();
    bn_hand(BN_HAND_TOUCH);
    heard();
    contact(20, WM_POINTERDOWN, FALSE, ON, 0, 50, 150);
    contact(20, WM_POINTERUP, FALSE, 0, 0, 50, 150);
    same("a finger that is put down and lifted presses", heard(), "press *1 by 1 at 50,50 #3");
    contact(21, WM_POINTERDOWN, FALSE, ON, 0, 50, 150);
    contact(21, WM_POINTERUP, FALSE, TAKEN, 0, 50, 150);
    same("one that Windows takes back, as from a hand that rests, does not", heard(), "");
    contact(22, WM_POINTERDOWN, FALSE, ON, 0, 50, 300);
    contact(22, WM_POINTERCAPTURECHANGED, FALSE, 0, 0, 0, 0);
    same("one that Windows takes away is cancelled where it was", heard(), "down touch1.0=50,50 #4; cancel touch1.0=50,50 #4");
    check("and is forgotten", !bn_is_finger(22), "%d", bn_is_finger(22));
    contact(23, WM_POINTERDOWN, FALSE, ON, 0, 300, 20);
    check("one on the title that the app draws is left to Windows", !bn_is_finger(23), "%d", bn_is_finger(23));
    contact(24, WM_POINTERDOWN, FALSE, ON, 0, 50, 300);
    BnContact move = {.id = 23, .msg = WM_POINTERUPDATE, .flags = ON, .x = 310, .y = 20};
    check("to the end, whatever other fingers do", !bn_contact(&move), "%d", 1);
    contact(24, WM_POINTERUP, FALSE, 0, 0, 50, 300);
    move.msg = WM_POINTERUP;
    check("also when it is lifted", !bn_contact(&move), "%d", 1);
    heard();
    contact(30, WM_POINTERUPDATE, TRUE, NEAR_BY, 0, 50, 310);
    same("a pen that is only near", heard(), "hover pen0.0=50,60 #4");
    contact(30, WM_POINTERUPDATE, TRUE, NEAR_BY, POINTER_CHANGE_SECONDBUTTON_DOWN, 50, 150);
    contact(24, WM_POINTERDOWN, FALSE, ON, 0, 50, 300);
    contact(24, WM_POINTERUP, FALSE, 0, 0, 50, 300);
    contact(30, WM_POINTERUPDATE, TRUE, NEAR_BY, POINTER_CHANGE_SECONDBUTTON_UP, 50, 150);
    const char *s = heard();
    check("its button is the second one of a mouse", strstr(s, "context =50,50 #3") != NULL, "%s", s);
    check("and takes nothing from a finger", strstr(s, "down touch1.0=50,50 #4") && strstr(s, "up touch1.0=50,50 #4") && !bn_is_finger(24), "%s", s);
    contact(30, WM_POINTERDOWN, TRUE, ON, POINTER_CHANGE_FIRSTBUTTON_DOWN, 50, 300);
    contact(30, WM_POINTERUP, TRUE, NEAR_BY, POINTER_CHANGE_FIRSTBUTTON_UP, 50, 300);
    s = heard();
    check("the pen writes on afterwards", strstr(s, "down pen1.0=50,50 #4") && strstr(s, "up pen1.0=50,50 #4"), "%s", s);
    remove_all();
}

/* Two hands on one view that zooms, and fingers on a second one. */
static void four_fingers(void) {
    remove_all();
    begin();
    create(1, 0, 0, BN_KIND_VIEW, 0); frame(1, 0, 0, 540, 400);
    for (uint64_t i = 0; i < 2; i++) {
        create(2 + 2 * i, 1, i ? 2 : 0, BN_KIND_SCROLL, 0); frame(2 + 2 * i, 0, 200 * (double)i, 540, 200); scroller(2 + 2 * i, 0, 8, 540, 200);
        create(3 + 2 * i, 2 + 2 * i, 0, BN_KIND_VIEW, 0); frame(3 + 2 * i, 0, 0, 540, 200);
    }
    end();
    BnView *a = bn_find(2), *b = bn_find(4);
    bn_finger(1, 0, 200, 100, NULL);
    bn_finger(2, 0, 300, 100, NULL);
    bn_finger(3, 0, 200, 300, NULL);
    bn_finger(4, 0, 220, 300, NULL);
    bn_finger(2, 1, 400, 100, NULL);
    check("two fingers zoom their view while others are on the next one", fabsf(a->zoom - 2) < 0.01f && b->zoom == 1, "%g and %g", a->zoom, b->zoom);
    bn_finger(4, 1, 240, 300, NULL);
    check("and those zoom that one", fabsf(a->zoom - 2) < 0.01f && fabsf(b->zoom - 2) < 0.01f, "%g and %g", a->zoom, b->zoom);
    bn_finger(5, 0, 100, 150, NULL);
    bn_finger(6, 0, 110, 150, NULL);
    bn_finger(6, 1, 200, 150, NULL);
    bn_finger(2, 1, 400, 101, NULL);
    check("two more on the same view change nothing", fabsf(a->zoom - 2) < 0.05f, "%g", a->zoom);
    for (uint32_t i = 1; i <= 6; i++) bn_finger(i, 2, 100, 100, NULL);
    heard();
    remove_all();
}

/* What a field does with keys that are held, that change nothing, or that are for the text beside it. */
static void more_in_fields(void) {
    one_field(FALSE, "one", (Typing){.tells = BN_TELLS_TYPING});
    key(VK_RETURN, FALSE); key(VK_RETURN, FALSE); key(VK_RETURN, FALSE); key(VK_RETURN, TRUE);
    const char *s = heard();
    const char *sent = strstr(s, "submit #1");
    check("Enter that is held down sends once", sent && !strstr(sent + 1, "submit"), "%s", s);
    type(VK_ESCAPE);
    s = heard();
    check("Escape is told as a key of the field and goes on to the app", strstr(s, "typing =Escape #1") && strstr(s, "key =Escape #1"), "%s", s);
    begin();
    op(BN_OP_CONTENT, 1);
    size_t at = open_part();
    put8(0); put8(0); put8(0); put8(1); put32(0); put32(0x888888ff); style(0, 0); puts_("hint"); puts_("one");
    close_part(at);
    end();
    heard();
    check("the field can only be read now", bn_edit_readonly(bn_find(1)), "%d", bn_edit_readonly(bn_find(1)));
    type(VK_BACK); type(VK_DELETE); type(VK_RETURN);
    same("one that can only be read tells of no typing but sends", heard(), "typing =Enter #1; submit #1");
    type('A');
    same("and leaves its letters to the app", heard(), "key =a #1; key up =a #1");
    remove_all();

    begin();
    create(1, 0, 0, BN_KIND_INPUT, 0); frame(1, 10, 100, 200, 30); field(1, FALSE, "mine"); wants(1, BN_FOCUSABLE);
    create(2, 0, 1, BN_KIND_TEXT, 0); frame(2, 10, 10, 200, 30);
    op(BN_OP_CONTENT, 2);
    at = open_part();
    put8(0); put32(0); put8(1); put8(1); put32(1); puts_("Beside"); puts_(""); style(0x202020ff, 14);
    close_part(at);
    op(BN_OP_FOCUS, 1);
    end();
    heard();
    Sleep(600);
    hand_to(30, 20);
    for (int i = 0; i < 2; i++) { send(MOUSEEVENTF_LEFTDOWN, 0, 0, 0); send(MOUSEEVENTF_LEFTUP, 0, 0, 0); }
    heard();
    check("a text beside a field is selected and the field keeps the keys", bn_host.focus && bn_host.focus->id == 1, "%d", bn_host.focus != NULL);
    with(VK_CONTROL, 'C');
    heard();
    same("Ctrl+C copies what is selected there if nothing is in the field", clipboard(), "Beside");
    with(VK_CONTROL, 'A');
    with(VK_CONTROL, 'C');
    heard();
    same("and what is selected in the field otherwise", clipboard(), "mine");
    remove_all();
}

/* A button may be about the text that is selected, such as one that copies it. */
static void selection_kept(void) {
    remove_all();
    begin();
    create(1, 0, 0, BN_KIND_SCROLL, 0); frame(1, 0, 0, 300, 300); scroller(1, 0, 1, 300, 900);
    create(2, 1, 0, BN_KIND_TEXT, 0); frame(2, 10, 10, 200, 30);
    op(BN_OP_CONTENT, 2);
    size_t at = open_part();
    put8(0); put32(0); put8(1); put8(1); put32(1); puts_("Quoted"); puts_(""); style(0x202020ff, 14);
    close_part(at);
    create(3, 1, 2, BN_KIND_VIEW, 0); frame(3, 10, 60, 100, 30); wants(3, BN_WANTS_PRESS | BN_FOCUSABLE);
    create(4, 1, 3, BN_KIND_VIEW, 0); frame(4, 10, 100, 100, 30); wants(4, BN_FOCUSABLE | BN_WANTS_KEYS);
    end();
    static const struct { float x, y; BOOL finger, kept; const char *what; } presses[] = {
        {50, 75, FALSE, TRUE, "a press on a button leaves a text selected"}, {50, 75, TRUE, TRUE, "so does a tap on one"}, {294, 20, FALSE, TRUE, "and taking hold of the scroll bar"},
        {50, 115, FALSE, FALSE, "one on what takes the keys ends it"}, {50, 200, FALSE, FALSE, "as one beside everything does"}, {50, 200, TRUE, FALSE, "and a tap there"}};
    for (size_t i = 0; i < ARRAYSIZE(presses); i++) {
        Sleep(600);
        hand_to(30, 20);
        for (int k = 0; k < 2; k++) { send(MOUSEEVENTF_LEFTDOWN, 0, 0, 0); send(MOUSEEVENTF_LEFTUP, 0, 0, 0); }
        heard();
        if (presses[i].finger) { bn_finger(1, 0, presses[i].x, presses[i].y, NULL); bn_finger(1, 2, presses[i].x, presses[i].y, NULL); } else click_at(presses[i].x, presses[i].y);
        heard();
        UINT32 from = 0, to = 0;
        BOOL is = bn_para_selection(bn_find(2)->para, &from, &to) && to - from == 6;
        check(presses[i].what, is == presses[i].kept, "%u to %u", from, to);
    }
    remove_all();
}

/* ---- what comes from other programs ---- */

static HGLOBAL memory(const void *p, size_t n) {
    HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, n);
    void *to = g ? GlobalLock(g) : NULL;
    if (!to) exit(2);
    memcpy(to, p, n);
    GlobalUnlock(g);
    return g;
}
static HGLOBAL file_list(const WCHAR *path) {
    BYTE all[sizeof(DROPFILES) + 2 * MAX_PATH] = {0};
    DROPFILES head = {sizeof head, {0, 0}, FALSE, TRUE};
    size_t n = wcslen(path) + 2;
    memcpy(all, &head, sizeof head);
    memcpy(all + sizeof head, path, (n - 1) * sizeof *path);
    return memory(all, sizeof head + n * sizeof *path);
}
/* Two dots, a red and a blue one. */
static HGLOBAL bitmap(void) {
    struct { BITMAPINFOHEADER h; uint32_t dots[2]; } b = {{sizeof b.h, 2, 1, 1, 32, BI_RGB, 8, 0, 0, 0, 0}, {0x00ff0000, 0x000000ff}};
    return memory(&b, sizeof b);
}
static void copied(UINT format, HGLOBAL data, UINT other, HGLOBAL more) {
    if (!OpenClipboard(bn_host.window)) return;
    EmptyClipboard();
    SetClipboardData(format, data);
    if (more) SetClipboardData(other, more);
    CloseClipboard();
}

/* The path of a file in a list of goods. */
static BOOL path_in(const char *goods, char out[MAX_PATH]) {
    const char *p = strchr(goods, '|');
    size_t n = p ? strcspn(p + 1, "|") : 0;
    if (!n || n >= MAX_PATH) return FALSE;
    memcpy(out, p + 1, n);
    out[n] = 0;
    return TRUE;
}

static void pasted(void) {
    static const WCHAR words[] = L"words";
    static const char page[] = "<html><body><b>w</b></body></html>";
    char html[300];
    snprintf(html, sizeof html, "Version:0.9\r\nStartHTML:0000000105\r\nEndHTML:%010d\r\nStartFragment:%010d\r\nEndFragment:%010d\r\n%s", 105 + (int)strlen(page), 105 + 12, 105 + 20, page);
    char path[MAX_PATH] = "";
    WCHAR here[MAX_PATH];
    GetModuleFileNameW(NULL, here, MAX_PATH);
    one_field(FALSE, "", (Typing){.tells = BN_TELLS_PASTE});
    copied(CF_HDROP, file_list(here), 0, NULL);
    with(VK_CONTROL, 'V');
    const char *s = heard();
    check("files that are pasted into a field go to the app", strstr(s, "pasted =freplay.exe|") && strstr(s, "replay.exe|") && !strstr(s, "text ="), "%s", s);
    copied(CF_DIB, bitmap(), 0, NULL);
    with(VK_CONTROL, 'V');
    s = heard();
    const char *goods = strstr(s, "pasted =f");
    BOOL there = goods && path_in(goods, path);
    int w = 0, h = 0;
    BnStr p = {path, (uint32_t)strlen(path)};
    check("a picture goes into a file for it", there && strstr(goods, "|image/png|") && strstr(goods, "||t"), "%s", s);
    check("which is one", there && bn_picture_size(p, &w, &h) && w == 2 && h == 1, "%s: %d x %d", path, w, h);
    copied(CF_UNICODETEXT, memory(words, sizeof words), RegisterClipboardFormatW(L"HTML Format"), memory(html, strlen(html) + 1));
    with(VK_CONTROL, 'V');
    s = heard();
    check("a text comes with its look, and is written into the field as well", strstr(s, "pasted =twords&h<b>w</b>") && strstr(s, "text =words"), "%s", s);
    begin(); typing_of(1, (Typing){.tells = BN_TELLS_PASTE | BN_HOLDS_PASTE}); end();
    with(VK_CONTROL, 'V');
    s = heard();
    check("unless the app wants to look at it first", strstr(s, "pasted =twords") && !strstr(s, "text ="), "%s", s);
    begin(); op(BN_OP_TYPING, 1); for (int i = 0; i < 8; i++) put8(0); put32(0); put32(0); put8(0); put32(BN_TELLS_PASTE); putd(100); end();
    copied(CF_HDROP, file_list(here), 0, NULL);
    with(VK_CONTROL, 'V');
    s = heard();
    check("one that is larger than it wants is only named", strstr(s, "pasted =freplay.exe||") && strstr(s, "||b"), "%s", s);
    remove_all();
    begin(); create(1, 0, 0, BN_KIND_VIEW, 0); wants(1, BN_FOCUSABLE | BN_WANTS_TEXT | BN_WANTS_KEYS); typing_of(1, (Typing){.tells = BN_TELLS_PASTE}); end();
    copied(CF_DIB, bitmap(), 0, NULL);
    begin(); op(BN_OP_PASTE, 1); end();
    s = heard();
    check("an editor that draws itself gets them, too", strstr(s, "pasted =fpicture.png|") && strstr(s, "paste = #1"), "%s", s);
    if (OpenClipboard(bn_host.window)) { EmptyClipboard(); CloseClipboard(); }
    remove_all();
}

/* Some formats at once, as other programs offer them. */
typedef struct { CLIPFORMAT format; LONG index; HGLOBAL data; } Form;
typedef struct { IDataObjectVtbl *v; const Form *forms; int n; } Data;
static HRESULT STDMETHODCALLTYPE data_query(IDataObject *o, REFIID id, void **out) {
    *out = IsEqualIID(id, &IID_IUnknown) || IsEqualIID(id, &IID_IDataObject) ? o : NULL;
    return *out ? S_OK : E_NOINTERFACE;
}
static ULONG STDMETHODCALLTYPE data_count(IDataObject *o) { (void)o; return 1; }
static const Form *form_for(IDataObject *o, const FORMATETC *f) {
    const Data *d = (const Data *)o;
    for (int i = 0; i < d->n; i++) if (d->forms[i].format == f->cfFormat && f->tymed & TYMED_HGLOBAL && (f->lindex == d->forms[i].index || d->forms[i].index < 0 || f->lindex < 0)) return &d->forms[i];
    return NULL;
}
static HRESULT STDMETHODCALLTYPE data_has(IDataObject *o, FORMATETC *f) { return form_for(o, f) ? S_OK : DV_E_FORMATETC; }
static HRESULT STDMETHODCALLTYPE data_get(IDataObject *o, FORMATETC *f, STGMEDIUM *m) {
    const Form *form = form_for(o, f);
    memset(m, 0, sizeof *m);
    if (!form) return DV_E_FORMATETC;
    m->tymed = TYMED_HGLOBAL;
    m->hGlobal = memory(GlobalLock(form->data), GlobalSize(form->data));
    GlobalUnlock(form->data);
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE data_here(IDataObject *o, FORMATETC *f, STGMEDIUM *m) { (void)o; (void)f; (void)m; return E_NOTIMPL; }
static HRESULT STDMETHODCALLTYPE data_like(IDataObject *o, FORMATETC *f, FORMATETC *out) { (void)o; (void)f; out->ptd = NULL; return E_NOTIMPL; }
static HRESULT STDMETHODCALLTYPE data_set(IDataObject *o, FORMATETC *f, STGMEDIUM *m, BOOL give) { (void)o; (void)f; (void)m; (void)give; return E_NOTIMPL; }
static HRESULT STDMETHODCALLTYPE data_list(IDataObject *o, DWORD way, IEnumFORMATETC **out) {
    FORMATETC f[8];
    const Data *d = (const Data *)o;
    for (int i = 0; i < d->n && i < 8; i++) { FORMATETC one = {d->forms[i].format, NULL, DVASPECT_CONTENT, -1, TYMED_HGLOBAL}; f[i] = one; }
    return way == DATADIR_GET ? SHCreateStdEnumFmtEtc((UINT)min(d->n, 8), f, out) : E_NOTIMPL;
}
static HRESULT STDMETHODCALLTYPE data_watch(IDataObject *o, FORMATETC *f, DWORD flags, IAdviseSink *s, DWORD *id) { (void)o; (void)f; (void)flags; (void)s; (void)id; return OLE_E_ADVISENOTSUPPORTED; }
static HRESULT STDMETHODCALLTYPE data_unwatch(IDataObject *o, DWORD id) { (void)o; (void)id; return OLE_E_ADVISENOTSUPPORTED; }
static HRESULT STDMETHODCALLTYPE data_watches(IDataObject *o, IEnumSTATDATA **out) { (void)o; (void)out; return OLE_E_ADVISENOTSUPPORTED; }

typedef struct { IDropSourceVtbl *v; int asked; BOOL refused; } Source;
static HRESULT STDMETHODCALLTYPE source_query(IDropSource *s, REFIID id, void **out) {
    *out = IsEqualIID(id, &IID_IUnknown) || IsEqualIID(id, &IID_IDropSource) ? s : NULL;
    return *out ? S_OK : E_NOINTERFACE;
}
static ULONG STDMETHODCALLTYPE source_count(IDropSource *s) { (void)s; return 1; }
static HRESULT STDMETHODCALLTYPE source_go_on(IDropSource *s, BOOL escape, DWORD keys) {
    Source *me = (Source *)s;
    (void)escape; (void)keys;
    if (me->refused) bn_drop_answer(FALSE); /* as the app would by now */
    return me->asked++ < 3 ? S_OK : DRAGDROP_S_DROP;
}
static HRESULT STDMETHODCALLTYPE source_picture(IDropSource *s, DWORD effect) { (void)s; (void)effect; return DRAGDROP_S_USEDEFAULTCURSORS; }

static DWORD drag(const Form *forms, int n, double x, double y, BOOL refused) {
    static IDataObjectVtbl data_v = {data_query, data_count, data_count, data_get, data_here, data_has, data_like, data_set, data_list, data_watch, data_unwatch, data_watches};
    static IDropSourceVtbl v = {source_query, source_count, source_count, source_go_on, source_picture};
    Source s = {&v, 0, refused};
    Data d = {&data_v, forms, n};
    DWORD effect = 0;
    POINT p = on_screen(x, y);
    SetCursorPos(p.x, p.y);
    heard();
    DoDragDrop((IDataObject *)&d, (IDropSource *)&s, DROPEFFECT_COPY, &effect);
    for (int i = 0; i < n; i++) GlobalFree(forms[i].data);
    return effect;
}

static uint32_t next_of(size_t n) {
    static uint32_t x = 12345;
    x = x * 1664525 + 1013904223;
    return (x >> 8) % (uint32_t)n;
}

/* Other programs, and what they put into their formats, are not to be trusted. */
static void broken_goods(void) {
    static IDataObjectVtbl v = {data_query, data_count, data_count, data_get, data_here, data_has, data_like, data_set, data_list, data_watch, data_unwatch, data_watches};
    const WCHAR *const formats[] = {CFSTR_INETURLW, CFSTR_INETURLA, CFSTR_FILEDESCRIPTORW, CFSTR_FILECONTENTS, L"HTML Format", L"PNG", L"JFIF"};
    enum { NAMED = ARRAYSIZE(formats), ALL = NAMED + 4 };
    CLIPFORMAT all[ALL] = {CF_UNICODETEXT, CF_DIB, CF_DIBV5, CF_HDROP};
    for (int i = 0; i < NAMED; i++) all[4 + i] = (CLIPFORMAT)RegisterClipboardFormatW(formats[i]);
    int wrong = 0, some = 0;
    for (int round = 0; round < 1500; round++) {
        Form f[3];
        int n = 1 + (int)(next_of(3));
        for (int i = 0; i < n; i++) {
            BYTE bytes[700];
            size_t len = 1 + next_of(sizeof bytes);
            for (size_t k = 0; k < len; k++) bytes[k] = (BYTE)(next_of(3) ? next_of(256) : 0);
            CLIPFORMAT kind = all[next_of(ALL)];
            /* Often it begins as it should. */
            if (next_of(4)) {
                BITMAPINFOHEADER h = {sizeof h, (LONG)(next_of(40000)), (LONG)(next_of(40000)) - 20000, 1, (WORD)(1u << next_of(6)), next_of(4), 0, 0, 0, next_of(300), 0};
                const DROPFILES d = {sizeof d, {0, 0}, FALSE, TRUE};
                char html[120];
                snprintf(html, sizeof html, "Version:0.9\r\nStartFragment:%u\r\nEndFragment:%u\r\n<b>", next_of(900), next_of(900));
                if (kind == CF_DIB || kind == CF_DIBV5) memcpy(bytes, &h, min(len, sizeof h));
                if (kind == CF_HDROP) { memcpy(bytes, &d, min(len, sizeof d)); memset(bytes + len - min(len, 4), 0, min(len, 4)); }
                if (kind == all[8]) memcpy(bytes, html, min(len, strlen(html)));
                if (kind == all[9]) memcpy(bytes, "\x89PNG\r\n\x1a\n", min(len, 8));
            }
            /* The system reads this list itself, and looks for its end. */
            if (kind == CF_HDROP && len < sizeof(DROPFILES) + 4) kind = CF_UNICODETEXT;
            if (kind == CF_HDROP) { bytes[0] = sizeof(DROPFILES); bytes[1] = bytes[2] = bytes[3] = 0; memset(bytes + len - 4, 0, 4); }
            Form one = {kind, -1, memory(bytes, len)};
            f[i] = one;
        }
        Data d = {&v, f, n};
        BOOL plain;
        bn_has_goods((IDataObject *)&d, &plain);
        for (int how = BN_LOOK; how <= BN_READ; how++) {
            char *goods = bn_goods((IDataObject *)&d, how, round % 3 ? 0 : 50);
            some += *goods != 0;
            BOOL files = TRUE;
            /* Each part is of a kind that there is, and files come first. */
            for (const char *p = goods; *p;) {
                size_t part = strcspn(p, "\x1e");
                if (!strchr("fthlk", *p) || !part || (*p == BN_GOODS_FILE && !files)) wrong++;
                files &= *p == BN_GOODS_FILE;
                p += part + (p[part] != 0);
            }
            free(goods);
        }
        for (int i = 0; i < n; i++) GlobalFree(f[i].data);
    }
    check("broken things from other programs do no harm", !wrong && some > 500, "%d wrong of %d", wrong, some);
}

static void dropped(void) {
    static const WCHAR address[] = L"https://example.org/a?b", words[] = L"example";
    begin();
    create(1, 0, 0, BN_KIND_VIEW, 0); frame(1, 100, 100, 200, 100); wants(1, BN_WANTS_DROP);
    create(2, 0, 1, BN_KIND_INPUT, 0); frame(2, 100, 220, 200, 30); field(2, FALSE, ""); wants(2, BN_FOCUSABLE);
    end();
    CLIPFORMAT link = (CLIPFORMAT)RegisterClipboardFormatW(CFSTR_INETURLW);
    Form page[] = {{link, -1, memory(address, sizeof address)}, {CF_UNICODETEXT, -1, memory(words, sizeof words)}};
    drag(page, 2, 150, 130, FALSE);
    same("a link that is dragged is offered, and let go where it is", heard(), "over =1 #1; offer =lhttps://example.org/a?b&ktext/plain #1; over =0 #1; drop =50,30 lhttps://example.org/a?b&texample #1");
    Form pixels[] = {{CF_DIB, -1, bitmap()}};
    drag(pixels, 1, 150, 130, FALSE);
    const char *s = heard();
    check("a picture out of another program", strstr(s, "offer =kimage/png #1") && strstr(s, "drop =50,30 fpicture.png|") && strstr(s, "||t"), "%s", s);
    /* A file that is only in a mail, say. */
    FILEGROUPDESCRIPTORW g;
    memset(&g, 0, sizeof g);
    g.cItems = 1;
    g.fgd[0].dwFlags = FD_FILESIZE;
    g.fgd[0].nFileSizeLow = 3;
    wcscpy(g.fgd[0].cFileName, L"..\\up*one.txt");
    Form mail[] = {{(CLIPFORMAT)RegisterClipboardFormatW(CFSTR_FILEDESCRIPTORW), -1, memory(&g, sizeof g)}, {(CLIPFORMAT)RegisterClipboardFormatW(CFSTR_FILECONTENTS), 0, memory("abcdef", 6)}};
    drag(mail, 2, 150, 130, FALSE);
    s = heard();
    char path[MAX_PATH] = "", got[8] = "";
    const char *drop = strstr(s, "drop =");
    FILE *f = drop && path_in(drop, path) ? fopen(path, "rb") : NULL;
    size_t n = f ? fread(got, 1, 7, f) : 0;
    if (f) fclose(f);
    check("a file that only the other program has is put into one", n == 3 && strcmp(got, "abc") == 0 && strstr(path, "\\up_one.txt"), "%zu of %s in %s", n, path, s);
    check("in no other folder than its own", !strstr(path, ".."), "%s", path);
    Form more[] = {{CF_UNICODETEXT, -1, memory(words, sizeof words)}};
    DWORD effect = drag(more, 1, 150, 130, TRUE);
    s = heard();
    check("what the app refuses is not dropped", effect == DROPEFFECT_NONE && !strstr(s, "drop"), "%lu, %s", effect, s);
    Form into[] = {{CF_UNICODETEXT, -1, memory(words, sizeof words)}};
    drag(into, 1, 150, 235, FALSE);
    check("a field takes a text by itself", strstr(heard(), "text =example #2") != NULL, "%s", text);
    remove_all();
}

static void carried(void) {
    begin();
    create(1, 0, 0, BN_KIND_VIEW, 0); frame(1, 10, 10, 100, 50); wants(1, BN_WANTS_PRESS);
    op(BN_OP_CARRY, 1); put16(0); puts_("take me");
    create(2, 0, 1, BN_KIND_VIEW, 0); frame(2, 10, 200, 200, 100); wants(2, BN_WANTS_DROP);
    end();
    click_at(40, 30);
    same("a view that carries something is pressed as ever", heard(), "hand pointer; press *1 by 0 at 30,20 #1");
    Sleep(600);
    hand_to(40, 30);
    send(MOUSEEVENTF_LEFTDOWN, 0, 0, 0);
    said(0);
    hand_to(60, 60);
    said(0);
    hand_to(60, 230);
    said(0);
    hand_to(62, 232);
    said(0);
    send(MOUSEEVENTF_LEFTUP, 0, 0, 0);
    said_text[0] = 0;
    const char *s = heard();
    /* What came before was read by `said`. */
    check("dragged out of its place it hands that over", strstr(s, "drop =52,32 ttake me #2") && strstr(s, "carried =1 #1") && !strstr(s, "press"), "%s", s);
    remove_all();
}

void page_hands(void) {
    SetForegroundWindow(bn_host.window);
    hand_to(538, 638);
    said(ANY);
    buttons();
    more_keys();
    finding();
    swipes();
    controls();
    pulling();
    zooming();
    sticking();
    entering();
    settings();
    kept();
    turns();
    window_keys();
    taken_away();
    first_keys();
    own_items();
    typing_goal();
    caught_past_an_edge();
    contacts();
    four_fingers();
    more_in_fields();
    selection_kept();
    pasted();
    broken_goods();
    dropped();
    carried();
    said_drawn();
}
