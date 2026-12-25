/* The window that draws its own frame: how it lies on the screen by the app's word, and the views that
 * move and size it. And what a press beside a field does. */
#include "replay.h"

static void calm(void) { said_for(400, 0); }

/* What the app was told last of how the window lies, as BN_ENV_*. */
static uint32_t told(void) {
    static uint32_t last;
    const char *s = said(ONLY(BN_EV_ENV)), *flags = strrchr(s, ':');
    if (flags) last = (uint32_t)strtoul(flags + 1, NULL, 10);
    return last & (BN_ENV_MAXIMIZED | BN_ENV_FULLSCREEN | BN_ENV_MINIMIZED);
}

static void order(uint8_t code) { calm(); begin(); command(code); end(); }
static void fill(BOOL on) { calm(); begin(); command(BN_OP_FULLSCREEN); put8(on); end(); }
static BOOL lies(RECT want) { RECT r; GetWindowRect(bn_host.window, &r); return EqualRect(&r, &want); }

static const char *place(void) {
    static char out[60];
    RECT r;
    GetWindowRect(bn_host.window, &r);
    snprintf(out, sizeof out, "%ld %ld %ld %ld", r.left, r.top, r.right, r.bottom);
    return out;
}

/* Every way to lie, and the way back from each. */
void states_of_window(void) {
    HWND w = bn_host.window;
    RECT was, now;
    begin(); create(1, 0, 0, BN_KIND_VIEW, 0); frame(1, 0, 0, 400, 300); wants(1, BN_WINDOW_DRAG); end();
    calm();
    SetWindowPos(w, NULL, 100, 100, 500, 400, SWP_NOZORDER);
    calm();
    GetWindowRect(w, &was);
    told();

    order(BN_OP_RESTORE);
    check("a window that lies as usual stays so when it is restored", told() == 0 && lies(was), "%u", told());
    order(BN_OP_MINIMIZE);
    uint32_t state = told();
    check("the app hears that the window was put away", state == BN_ENV_MINIMIZED && IsIconic(w), "%u", state);
    order(BN_OP_RESTORE);
    state = told();
    check("restoring brings it back", state == 0 && !IsIconic(w) && lies(was), "%u", state);
    order(BN_OP_MAXIMIZE);
    told();
    order(BN_OP_MINIMIZE);
    state = told();
    check("a large one that is put away is both", state == (BN_ENV_MINIMIZED | BN_ENV_MAXIMIZED), "%u", state);
    order(BN_OP_RESTORE);
    state = told();
    calm();
    check("and neither once it is restored", state == 0 && lies(was), "%u", state);
    order(BN_OP_MAXIMIZE);
    fill(TRUE);
    state = told();
    order(BN_OP_RESTORE);
    uint32_t after = told();
    calm();
    check("so is a large one that fills the screen", state == BN_ENV_FULLSCREEN && after == 0 && lies(was), "%u, then %u at %s", state, after, place());

    fill(TRUE);
    told();
    GetWindowRect(w, &now);
    order(BN_OP_MAXIMIZE);
    state = told();
    check("one that fills the screen does not become large", state == BN_ENV_FULLSCREEN && lies(now), "%u", state);
    hand_to(200, 100);
    send(MOUSEEVENTF_LEFTDOWN, 0, 0, 0);
    said(0);
    hand_to(260, 160);
    said(0);
    send(MOUSEEVENTF_LEFTUP, 0, 0, 0);
    said(0);
    check("nor is it moved by what moves the window", lies(now), "it is");
    calm();
    begin(); command(BN_OP_RESIZE); putf(420); putf(320); end();
    said(0);
    BOOL still = lies(now);
    fill(FALSE);
    calm();
    check("a size that it is given is for later", still && fabs(bn_host.width / (double)bn_host.scale - 420) < 1 && fabs(bn_host.height / (double)bn_host.scale - 320) < 1, "%s, %d x %d", still ? "later" : "at once", bn_host.width, bn_host.height);
    begin(); command(BN_OP_RESIZE); putf(540); putf(640); end();
    calm();
    remove_all();
}

static const struct { uint32_t edges; const WCHAR *cursor; int left, top, right, bottom; const char *name; } sides[] = {
    {BN_RESIZE_TOP, IDC_SIZENS, 0, 1, 0, 0, "top"}, {BN_RESIZE_BOTTOM, IDC_SIZENS, 0, 0, 0, 1, "bottom"},
    {BN_RESIZE_LEFT, IDC_SIZEWE, 1, 0, 0, 0, "left"}, {BN_RESIZE_RIGHT, IDC_SIZEWE, 0, 0, 1, 0, "right"},
    {BN_RESIZE_TOP | BN_RESIZE_LEFT, IDC_SIZENWSE, 1, 1, 0, 0, "top left"}, {BN_RESIZE_TOP | BN_RESIZE_RIGHT, IDC_SIZENESW, 0, 1, 1, 0, "top right"},
    {BN_RESIZE_BOTTOM | BN_RESIZE_LEFT, IDC_SIZENESW, 1, 0, 0, 1, "bottom left"}, {BN_RESIZE_BOTTOM | BN_RESIZE_RIGHT, IDC_SIZENWSE, 0, 0, 1, 1, "bottom right"}};

static void to_screen(LONG x, LONG y) {
    POINT o = on_screen(0, 0);
    hand_to((x - o.x + 0.5) / bn_host.scale, (y - o.y + 0.5) / bn_host.scale);
}

/* A view sizes the window by an edge, or by two that meet. */
void by_a_view(void) {
    HWND w = bn_host.window;
    char wrong[300] = "", arrows[200] = "";
    for (size_t i = 0; i < ARRAYSIZE(sides); i++) {
        RECT was, now;
        begin();
        create(1, 0, 0, BN_KIND_VIEW, 0); frame(1, 0, 0, 300, 300);
        create(2, 1, 0, BN_KIND_VIEW, 0); frame(2, 100, 100, 60, 60); wants(2, sides[i].edges);
        end();
        SetWindowPos(w, NULL, 200, 200, 500, 500, SWP_NOZORDER);
        calm();
        GetWindowRect(w, &was);
        POINT at = on_screen(130, 130);
        to_screen(at.x, at.y);
        said(0);
        if (GetCursor() != LoadCursorW(NULL, sides[i].cursor)) snprintf(arrows + strlen(arrows), sizeof arrows - strlen(arrows), "%s ", sides[i].name);
        send(MOUSEEVENTF_LEFTDOWN, 0, 0, 0);
        said(0);
        for (int k = 1; k <= 3; k++) { to_screen(at.x - 10 * k, at.y - 5 * k); said(0); }
        send(MOUSEEVENTF_LEFTUP, 0, 0, 0);
        said(0);
        GetWindowRect(w, &now);
        const int got[4] = {now.left - was.left, now.top - was.top, now.right - was.right, now.bottom - was.bottom};
        const int want[4] = {-30 * sides[i].left, -15 * sides[i].top, -30 * sides[i].right, -15 * sides[i].bottom};
        if (memcmp(got, want, sizeof got) != 0) snprintf(wrong + strlen(wrong), sizeof wrong - strlen(wrong), "%s %d %d %d %d; ", sides[i].name, got[0], got[1], got[2], got[3]);
        remove_all();
    }
    check("a view sizes the window by the edge or corner that it stands for", !*wrong, "%s", wrong);
    check("under the cursor for it", !*arrows, "not %s", arrows);
    calm();
    begin(); command(BN_OP_RESIZE); putf(540); putf(640); end();
    calm();
}

/* ---- a field is left ---- */

static const char *after_click(double x, double y) {
    static char out[600];
    begin(); op(BN_OP_FOCUS, 2); end();
    said(0);
    click_at(x, y);
    snprintf(out, sizeof out, "%s", said(ONLY(BN_EV_FOCUS) | ONLY(BN_EV_PRESS)));
    return out;
}

void beside_a_field(void) {
    SetForegroundWindow(bn_host.window);
    SetFocus(bn_host.window);
    begin();
    create(1, 0, 0, BN_KIND_VIEW, 0); frame(1, 0, 0, 400, 400);
    create(2, 1, 0, BN_KIND_INPUT, 0); frame(2, 10, 10, 200, 30); field(2, FALSE, "in"); wants(2, BN_WANTS_FOCUS | BN_FOCUSABLE);
    create(3, 1, 2, BN_KIND_VIEW, 0); frame(3, 10, 60, 100, 30); wants(3, BN_WANTS_PRESS);
    create(4, 1, 3, BN_KIND_TEXT, 0); frame(4, 10, 100, 200, 30); label(4, "words", NULL);
    create(5, 0, 1, BN_KIND_VIEW, 1); frame(5, 10, 200, 100, 100); wants(5, BN_PRESS_THROUGH);
    create(6, 1, 4, BN_KIND_VIEW, 0); frame(6, 10, 140, 100, 30); wants(6, BN_WANTS_POINTER);
    create(7, 1, 6, BN_KIND_VIEW, 0); frame(7, 150, 140, 100, 30); wants(7, BN_WANTS_PRESS | BN_DISABLED);
    end();
    calm();
    same("a press on an empty place ends the editing of a field", after_click(350, 350), "focus #2=0");
    same("so does one on words", after_click(20, 110), "focus #2=0");
    same("and one where there is nothing at all", after_click(450, 450), "focus #2=0");
    same("a button that takes no focus leaves it in the field", after_click(20, 70), "press #3=1");
    same("so does what is dragged", after_click(20, 150), "");
    same("what is off", after_click(170, 150), "");
    same("and the choices below the field", after_click(50, 250), "");
    remove_all();
}

/* A press and the pointer say where they are, in the view and in the window, also in what is turned. */
void places_of_a_press(void) {
    begin();
    create(1, 0, 0, BN_KIND_VIEW, 0); frame(1, 100, 100, 100, 100); wants(1, BN_WANTS_PRESS | BN_WANTS_POINTER);
    op(BN_OP_LOOK, 1); put32(256); putf(20); putf(0); putf(1); putf(1); putf(90); putf(0); putf(0); putf(0.5); putf(0.5);
    end();
    said(ANY);
    click_at(130, 110);
    char got[300] = "";
    for (Event e; take_event(150, &e);) {
        if (e.kind != BN_EV_PRESS && (e.kind != BN_EV_POINTER || (e.code & 0xff) == 4)) continue;
        for (char *c = e.text; *c; c++) if (*c == '\x1f') *c = ' ';
        double x = 0, y = 0;
        sscanf(e.text, "%lf %lf", &x, &y);
        snprintf(got + strlen(got), sizeof got - strlen(got), "%s %.0f %.0f in %.0f %.0f; ", e.kind == BN_EV_PRESS ? "press" : "pointer", round(e.kind == BN_EV_PRESS ? e.b : e.a), round(e.kind == BN_EV_PRESS ? e.c : e.b), round(x), round(y));
    }
    same("a press says where it was", got, "pointer 10 90 in 130 110; pointer 10 90 in 130 110; press 10 90 in 130 110; ");
    remove_all();
}

/* A row that can be swiped lies in a list that scrolls, and can be pressed. */
void shared_finger(void) {
    begin();
    create(1, 0, 0, BN_KIND_SCROLL, 0); frame(1, 0, 0, 300, 200); wants(1, BN_WANTS_SCROLL);
    op(BN_OP_CONTENT, 1); put32(3); put8(0); put8(1); put8(1);
    op(BN_OP_EXTENT, 1); putf(300); putf(900);
    create(2, 1, 0, BN_KIND_VIEW, 0); frame(2, 0, 0, 300, 150); wants(2, BN_WANTS_POINTER);
    op(BN_OP_TOUCH, 2); for (int i = 0; i < 4; i++) putf(0); put8(BN_WAY_LEFT | BN_WAY_RIGHT); put8(0); putf(0); put8(0);
    create(3, 2, 0, BN_KIND_VIEW, 0); frame(3, 0, 0, 300, 60); wants(3, BN_WANTS_PRESS);
    end();
    said(ANY);
    bn_touched(0, 100, 30); bn_touched(2, 100, 30);
    const char *s = said(ONLY(BN_EV_PRESS));
    same("a tap presses what is in it", s, "press #3=1");
    bn_touched(0, 100, 100); bn_touched(1, 100, 70); bn_touched(1, 100, 40); Sleep(100); bn_touched(2, 100, 40);
    s = said(ONLY(BN_EV_POINTER) | ONLY(BN_EV_SCROLL));
    check("a finger that goes up scrolls the list, while the row hears of it", strstr(s, "scroll #1=") != NULL && strncmp(s, "pointer #2=0:100,100", 20) == 0, "%s", s);
    begin(); op(BN_OP_SCROLL_TO, 1); putf(0); putf(0); put8(0); end();
    said(ANY);
    bn_touched(0, 100, 30); bn_touched(1, 60, 32);
    begin(); command(BN_OP_FINGER); put32(1); put64(2); end();
    bn_touched(1, 40, 32); bn_touched(2, 40, 32);
    char got[200] = "";
    for (Event e; take_event(150, &e);) if (e.kind == BN_EV_POINTER || e.kind == BN_EV_SCROLL || e.kind == BN_EV_PRESS) snprintf(got + strlen(got), sizeof got - strlen(got), "%u/%x of %g at %.0f; ", e.kind, e.code, e.d, e.a);
    same("one that goes aside is the row's", got, "7/1010000 of 1 at 100; 7/1010001 of 1 at 40; 7/10002 of 1 at 40; ");
    begin(); op(BN_OP_TOUCH, 2); for (int i = 0; i < 4; i++) putf(0); put8(0); put8(1); putf(0); put8(0); end();
    bn_touched(0, 100, 100); bn_touched(1, 100, 40); bn_touched(2, 100, 40);
    s = said(ONLY(BN_EV_POINTER) | ONLY(BN_EV_SCROLL));
    check("and every one, if the row wants it for good", strstr(s, "pointer #2=0:") && !strstr(s, "scroll"), "%s", s);
    remove_all();
}

/* A key that goes down in one window and comes up in another one says nothing when it is pressed again. */
void key_that_never_came_up(void) {
    begin();
    create(1, 0, 0, BN_KIND_VIEW, 0); frame(1, 0, 0, 100, 50); wants(1, BN_WANTS_TEXT | BN_WANTS_KEYS | BN_FOCUSABLE);
    create(2, 0, 1, BN_KIND_VIEW, 0); frame(2, 0, 60, 100, 50); wants(2, BN_WANTS_KEYS | BN_FOCUSABLE);
    op(BN_OP_FOCUS, 1);
    end();
    said(ANY);
    SendMessageW(bn_host.window, WM_KEYDOWN, 'A', 1 | 0x1e0000);
    said(ANY);
    begin(); op(BN_OP_FOCUS, 2); end();
    said(ANY);
    type('A');
    same("a key whose end went elsewhere goes down and up as ever", said(ONLY(BN_EV_KEY)), "key #2=a|a; key #2=a|a up");
    remove_all();
}

/* What an app wants of its window before anybody has seen it, a window that hardly has any room, and one
 * that goes away in the middle of something. */
void first_orders(void) {
    if (!bn_open((const uint8_t *)"First", 5, 300, 200)) { check("a window opens again", FALSE, "it does not"); return; }
    HWND w = bn_host.window;
    begin(); create(1, 0, 0, BN_KIND_VIEW, 0); command(BN_OP_MAXIMIZE); command(BN_OP_FULLSCREEN); put8(1); end();
    calm();
    BOOL full = bn_is_fullscreen() && IsWindowVisible(w);
    begin(); command(BN_OP_FULLSCREEN); put8(0); end();
    calm();
    check("a window can fill the screen from the start and be large after that", full && IsZoomed(w), "%d, %d", full, IsZoomed(w));
    begin(); command(BN_OP_RESTORE); end();
    calm();
    check("and have its first size at last", !IsZoomed(w) && bn_host.width == 300 * (int)bn_host.dpi / 96 && bn_host.height == 200 * (int)bn_host.dpi / 96, "%d x %d", bn_host.width, bn_host.height);
    bn_close();

    bn_open((const uint8_t *)"First", 5, 300, 200);
    w = bn_host.window;
    begin(); create(1, 0, 0, BN_KIND_VIEW, 0); command(BN_OP_FULLSCREEN); put8(1); command(BN_OP_MAXIMIZE); command(BN_OP_RESTORE); end();
    calm();
    check("orders that cancel each other leave it as it is", IsWindowVisible(w) && !IsZoomed(w) && !bn_is_fullscreen() && bn_host.width == 300 * (int)bn_host.dpi / 96, "%d wide", bn_host.width);
    begin();
    create(2, 1, 0, BN_KIND_TEXT, 0); label(2, "words", "https://example.org");
    create(3, 1, 2, BN_KIND_INPUT, 0); field(3, TRUE, "a\nb");
    create(4, 1, 3, BN_KIND_CONTROL, 0); control(4, BN_SLIDER, 0.5, "");
    command(BN_OP_RESIZE); putf(1); putf(1);
    end();
    calm();
    BnRect all = {0, 0, 0, 0};
    all.w = (float)bn_host.width;
    check("one with hardly any room does no harm", IsWindow(w) && all.w > 0, "%g", (double)all.w);
    begin(); command(BN_OP_RESIZE); putf(300); putf(200); wants(1, BN_WINDOW_DRAG); end();
    calm();
    hand_to(100, 60);
    send(MOUSEEVENTF_RIGHTDOWN, 0, 0, 0);
    send(MOUSEEVENTF_RIGHTUP, 0, 0, 0);
    said(0);
    BOOL open = FindWindowW(L"#32768", NULL) != NULL;
    bn_close();
    check("a window can go while its menu is open", open && !IsWindow(w), "%d", open);
    BOOL again = bn_open((const uint8_t *)"First", 5, 300, 200) != 0;
    begin(); create(1, 0, 0, BN_KIND_VIEW, 0); frame(1, 0, 0, 300, 200); wants(1, BN_WANTS_PRESS); end();
    calm();
    SetForegroundWindow(bn_host.window);
    click_at(100, 100);
    same("and the next one works", again ? said(MAIN) : "none", "press #1=1");
    bn_close();
}
