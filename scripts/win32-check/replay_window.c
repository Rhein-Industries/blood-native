/* The window as the user and the app have it: its size, its menu, how it is moved, what is opened from
 * it, and what it takes over from Windows. */
#include "replay.h"
#include <shellapi.h>

static const char *text_of_window(HWND w) {
    static char out[512];
    WCHAR t[400] = L"";
    GetWindowTextW(w, t, ARRAYSIZE(t));
    char *s = bn_narrow(t, -1);
    snprintf(out, sizeof out, "%s", s);
    free(s);
    return out;
}

/* The state of the window that the app was told last, as BN_ENV_*. */
static uint32_t told(void) {
    static uint32_t last;
    const char *s = said(ONLY(BN_EV_ENV)), *flags = strrchr(s, ':');
    if (flags) last = (uint32_t)strtoul(flags + 1, NULL, 10);
    return last;
}

/* Under Wine what the window was told before comes back from the X server a little later, and would
 * undo what is done next. */
static void calm(void) { said_for(400, 0); }

static void order(uint8_t code) { calm(); begin(); command(code); end(); }

static BOOL same_place(RECT a, RECT b) { return EqualRect(&a, &b); }

static void by_the_app(void) {
    HWND w = bn_host.window;
    begin(); create(1, 0, 0, BN_KIND_VIEW, 0); end(); /* it shows once there is something in it */
    calm();
    said(ANY);
    begin(); command(BN_OP_TITLE); puts_("Gr\xc3\xb6\xc3\x9f" "e \xe2\x82\xac"); end();
    same("the app names the window", text_of_window(w), "Gr\xc3\xb6\xc3\x9f" "e \xe2\x82\xac");
    said(ANY);
    begin(); command(BN_OP_RESIZE); putf(400); putf(300); end();
    const char *s = said(ONLY(BN_EV_ENV));
    check("and gives it a size", strncmp(s, "env window=400,300,", 19) == 0, "%s", s);
    RECT was, now;
    GetWindowRect(w, &was);
    order(BN_OP_MAXIMIZE);
    uint32_t state = told();
    check("makes it as large as the screen", IsZoomed(w) && state & BN_ENV_MAXIMIZED, "%u", state);
    order(BN_OP_MAXIMIZE);
    state = told();
    GetWindowRect(w, &now);
    check("and as it was before", !IsZoomed(w) && !(state & BN_ENV_MAXIMIZED) && same_place(was, now), "%u, at %ld %ld %ld %ld", state, now.left, now.top, now.right, now.bottom);
    calm();
    begin(); command(BN_OP_FULLSCREEN); put8(1); end();
    state = told();
    GetWindowRect(w, &now);
    MONITORINFO m;
    memset(&m, 0, sizeof m);
    m.cbSize = sizeof m;
    GetMonitorInfoW(MonitorFromWindow(w, MONITOR_DEFAULTTONEAREST), &m);
    check("lets it fill the screen", state & BN_ENV_FULLSCREEN && same_place(now, m.rcMonitor), "%u, at %ld %ld %ld %ld", state, now.left, now.top, now.right, now.bottom);
    calm();
    begin(); command(BN_OP_FULLSCREEN); put8(0); end();
    state = told();
    GetWindowRect(w, &now);
    check("and no longer", !(state & BN_ENV_FULLSCREEN) && same_place(was, now), "%u, at %ld %ld %ld %ld", state, now.left, now.top, now.right, now.bottom);
    SetForegroundWindow(w);
    SetFocus(w);
    said(ANY);
    calm();
    type(VK_F11);
    const char *keys = said(ONLY(BN_EV_KEY) | ONLY(BN_EV_ENV));
    GetWindowRect(w, &now);
    check("F11 does so without the app", !strstr(keys, "key ") && same_place(now, m.rcMonitor), "%s", keys);
    calm();
    type(VK_F11);
    said(0);
    GetWindowRect(w, &now);
    check("and ends it", same_place(was, now), "at %ld %ld %ld %ld", now.left, now.top, now.right, now.bottom);
    with(VK_CONTROL, VK_F11);
    check("with Ctrl it is a key like others", strstr(said(ONLY(BN_EV_KEY)), "=F11| +2") != NULL, "%s", said_text);
}

static BOOL alike(BnPixmap a, BnPixmap b, int by) {
    BOOL ok = a.w == b.w && a.h == b.h && a.bits && b.bits;
    for (int i = 0; ok && i < a.w * a.h; i++) for (int k = 0; k < 24; k += 8) ok &= abs((int)(a.bits[i] >> k & 255) - (int)(b.bits[i] >> k & 255)) <= by;
    return ok;
}

/* A page with things that are made once and kept: a shadow and letters. */
static void shadow_page(void) {
    begin();
    create(1, 0, 0, BN_KIND_VIEW, 0); frame(1, 0, 0, 540, 640); ground(1, 0xf0f0ffff);
    create(2, 1, 0, BN_KIND_VIEW, 0); frame(2, 40, 40, 120, 80);
    op(BN_OP_LOOK, 2);
    put32(1 | 4 | 16);
    put32(0x3366ccff);
    for (int i = 0; i < 4; i++) putf(12);
    put16(1);
    putf(4); putf(6); putf(14); putf(2); put32(0x000000a0); put8(0);
    create(3, 1, 2, BN_KIND_TEXT, 0); frame(3, 40, 160, 200, 30); label(3, "Some letters", NULL);
    end();
    said(0);
}

static void put_away(void) {
    HWND w = bn_host.window;
    shadow_page();
    BnPixmap was = shot(0, 0, 300, 250);
    size_t kept = bn_gfx_trim();
    bn_dirty();
    said(0);
    order(BN_OP_MINIMIZE);
    said(0);
    check("the app puts the window away", IsIconic(w), "it does not");
    size_t left = bn_gfx_trim();
    check("what was made for drawing is given back then", kept > 0 && left == 0, "%zu bytes, then %zu", kept, left);
    calm();
    ShowWindow(w, SW_RESTORE);
    calm();
    said(0);
    BnPixmap now = on_window(0, 0, 300, 250);
    check("and made again when it comes back", !IsIconic(w) && alike(was, now, 0), "it looks different");
    free(was.bits);
    free(now.bits);
}

/* ---- a graphics card that goes away ---- */

static BnDcVtbl broken;
static HRESULT (BN_CALL *real_end)(BnDc *me, uint64_t *a, uint64_t *b);
static int losses;
static HRESULT BN_CALL end_badly(BnDc *me, uint64_t *a, uint64_t *b) {
    real_end(me, a, b);
    if (losses-- > 0) return (HRESULT)0x8899000cL; /* D2DERR_RECREATE_TARGET */
    return S_OK;
}

static void lose_the_card(void) {
    shadow_page();
    BnPixmap was = shot(0, 0, 300, 250);
    UINT32 age = bn_gfx_age();
    broken = *bn_gfx.dc->v;
    real_end = broken.EndDraw;
    broken.EndDraw = end_badly;
    losses = 1;
    *(const BnDcVtbl **)(uintptr_t)&bn_gfx.dc->v = &broken;
    begin(); ground(2, 0xcc3300ff); end();
    said_for(400, 0);
    BnPixmap other = on_window(0, 0, 300, 250);
    check("after the graphics card was lost there is a new one", bn_gfx_age() > age && losses == 0, "age %u, %d", bn_gfx_age(), losses);
    check("with the change that was lost with it", !alike(was, other, 0), "it is not there");
    shadow_page();
    remove_all();
    shadow_page();
    BnPixmap now = shot(0, 0, 300, 250);
    check("and everything looks as before", alike(was, now, 0), "it does not");
    free(was.bits);
    free(other.bits);
    free(now.bits);
    remove_all();
}

/* ---- the mouse on the title and the edge ---- */

static HWND menu_window(void) {
    HWND m = FindWindowW(L"#32768", NULL);
    return m && IsWindowVisible(m) ? m : NULL;
}

static void to_screen(LONG x, LONG y) {
    INPUT i;
    memset(&i, 0, sizeof i);
    i.type = INPUT_MOUSE;
    i.mi.dx = MulDiv(2 * x + 1, 32768, GetSystemMetrics(SM_CXSCREEN));
    i.mi.dy = MulDiv(2 * y + 1, 32768, GetSystemMetrics(SM_CYSCREEN));
    i.mi.dwFlags = MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE;
    SendInput(1, &i, sizeof i);
}

/* Whether the app is still asked for frames, as it is while nothing holds it up. */
static BOOL goes_on(void) {
    int n = 0;
    for (int i = 0; i < 3; i++) {
        bn_want_frame();
        n += strstr(said(ONLY(BN_EV_FRAME)), "frame") != NULL;
    }
    return n == 3;
}

static void drag_page(void) {
    begin();
    create(1, 0, 0, BN_KIND_VIEW, 0); frame(1, 0, 0, 400, 40); ground(1, 0xddddddff); wants(1, BN_WINDOW_DRAG);
    create(2, 1, 0, BN_KIND_VIEW, 0); frame(2, 10, 5, 60, 30); ground(2, 0xffffffff); wants(2, BN_WANTS_PRESS);
    create(3, 0, 1, BN_KIND_VIEW, 0); frame(3, 0, 50, 400, 200); ground(3, 0xeeeeeeff);
    end();
    said(ANY);
}

static void on_the_title(void) {
    HWND w = bn_host.window;
    drag_page();
    click_at(40, 20);
    same("a button on what moves the window is pressed as ever", said(MAIN), "press #2=1");

    Sleep(600);
    hand_to(200, 20);
    for (int i = 0; i < 4; i++) {
        send(i % 2 ? MOUSEEVENTF_LEFTUP : MOUSEEVENTF_LEFTDOWN, 0, 0, 0);
        for (int k = 0; k < 3; k++) bn_next(10);
    }
    said(0);
    check("two clicks beside it make the window as large as the screen", IsZoomed(w), "they do not");
    calm();
    ShowWindow(w, SW_RESTORE);
    calm();

    hand_to(200, 20);
    send(MOUSEEVENTF_RIGHTDOWN, 0, 0, 0);
    send(MOUSEEVENTF_RIGHTUP, 0, 0, 0);
    said(0);
    BOOL there = menu_window() != NULL, on = goes_on();
    check("a right click opens the menu of the window", there, "there is none");
    check("and the app goes on while it is open", on, "it does not");
    type('X'); /* Maximize */
    said(0);
    said(0);
    check("which does what it says", !menu_window() && IsZoomed(w), "%s", IsZoomed(w) ? "still open" : "it does not");
    calm();
    ShowWindow(w, SW_RESTORE);
    calm();
    hand_to(200, 150);
    send(MOUSEEVENTF_RIGHTDOWN, 0, 0, 0);
    send(MOUSEEVENTF_RIGHTUP, 0, 0, 0);
    said(0);
    check("elsewhere there is no menu", !menu_window(), "there is one");
    remove_all();
}

static void by_the_title(void) {
    HWND w = bn_host.window;
    RECT was, now;
    drag_page();
    SetWindowPos(w, NULL, 100, 100, 0, 0, SWP_NOSIZE | SWP_NOZORDER);
    calm();
    GetWindowRect(w, &was);
    POINT at = on_screen(200, 20);
    to_screen(at.x, at.y);
    send(MOUSEEVENTF_LEFTDOWN, 0, 0, 0);
    said(0);
    for (int i = 1; i <= 4; i++) { to_screen(at.x + 15 * i, at.y + 10 * i); said(0); }
    BOOL on = goes_on();
    send(MOUSEEVENTF_LEFTUP, 0, 0, 0);
    said(ANY);
    GetWindowRect(w, &now);
    check("the window is moved by a view that asks for it", now.left - was.left == 60 && now.top - was.top == 40, "by %ld %ld", now.left - was.left, now.top - was.top);
    check("and the app goes on meanwhile", on, "it does not");
}

static void by_the_edge(void) {
    HWND w = bn_host.window;
    RECT was, now;
    calm();
    GetWindowRect(w, &was);
    int width = bn_host.width, height = bn_host.height, steps = 0, followed = 0;
    POINT at = {was.right - 8, was.bottom - 8};
    to_screen(at.x, at.y);
    said(ANY);
    send(MOUSEEVENTF_LEFTDOWN, 0, 0, 0);
    said(0);
    /* Without a window manager Wine keeps the mouse from the frame, so its part in this is played here. */
    PostMessageW(w, WM_NCLBUTTONDOWN, HTBOTTOMRIGHT, MAKELPARAM(at.x, at.y));
    said(0);
    for (int i = 1; i <= 4; i++) {
        to_screen(at.x + 20 * i, at.y + 10 * i);
        /* The app answers each size with a layout for it, and that shows while the button is down. */
        const char *s = said(ONLY(BN_EV_ENV));
        double x = 0, y = 0;
        if (!strstr(s, "env ") || sscanf(strrchr(s, '=') + 1, "%lf,%lf", &x, &y) != 2) continue;
        steps++;
        begin(); frame(3, 0, 0, x, y); end();
        said(0);
        BnPixmap p = on_window(x - 6, y - 6, 4, 4);
        followed += p.bits && (p.bits[5] & 0xffffff) == 0xeeeeee;
        free(p.bits);
    }
    BOOL held = GetKeyState(VK_LBUTTON) < 0 || GetAsyncKeyState(VK_LBUTTON) < 0;
    send(MOUSEEVENTF_LEFTUP, 0, 0, 0);
    said(ANY);
    GetWindowRect(w, &now);
    check("the window is resized by its corner", bn_host.width == width + 80 && bn_host.height == height + 40, "by %d %d", bn_host.width - width, bn_host.height - height);
    check("the app hears of each step and its answer shows before the button is up", held && steps == 4 && followed == 4, "%d steps, %d shown", steps, followed);
    remove_all();
}

/* ---- what the user sees of the mouse, and menus in fields ---- */

static void cursors(void) {
    static const struct { uint8_t is; const WCHAR *system; const char *name; } all[] = {
        {BN_CURSOR_AUTO, IDC_ARROW, "auto"}, {BN_CURSOR_DEFAULT, IDC_ARROW, "default"}, {BN_CURSOR_POINTER, IDC_HAND, "pointer"}, {BN_CURSOR_TEXT, IDC_IBEAM, "text"},
        {BN_CURSOR_MOVE, IDC_SIZEALL, "move"}, {BN_CURSOR_GRAB, IDC_HAND, "grab"}, {BN_CURSOR_GRABBING, IDC_SIZEALL, "grabbing"}, {BN_CURSOR_NOT_ALLOWED, IDC_NO, "not allowed"},
        {BN_CURSOR_WAIT, IDC_WAIT, "wait"}, {BN_CURSOR_PROGRESS, IDC_APPSTARTING, "progress"}, {BN_CURSOR_CROSSHAIR, IDC_CROSS, "crosshair"}, {BN_CURSOR_HELP, IDC_HELP, "help"},
        {BN_CURSOR_RESIZE_X, IDC_SIZEWE, "resize x"}, {BN_CURSOR_RESIZE_Y, IDC_SIZENS, "resize y"}, {BN_CURSOR_RESIZE_NWSE, IDC_SIZENWSE, "resize nwse"},
        {BN_CURSOR_RESIZE_NESW, IDC_SIZENESW, "resize nesw"}, {BN_CURSOR_COL_RESIZE, IDC_SIZEWE, "col resize"}, {BN_CURSOR_ROW_RESIZE, IDC_SIZENS, "row resize"},
        {BN_CURSOR_ZOOM_IN, IDC_CROSS, "zoom in"}, {BN_CURSOR_ZOOM_OUT, IDC_CROSS, "zoom out"}, {BN_CURSOR_NONE, NULL, "none"}};
    char wrong[400] = "";
    begin();
    create(1, 0, 0, BN_KIND_VIEW, 0); frame(1, 0, 0, 540, 640);
    for (uint64_t i = 0; i < ARRAYSIZE(all); i++) {
        create(10 + i, 1, i ? 9 + i : 0, BN_KIND_VIEW, 0); frame(10 + i, 10 + 24 * (double)(i % 10), 10 + 24 * (double)(i / 10), 20, 20);
        op(BN_OP_LOOK, 10 + i); put32(1024); put8(all[i].is);
    }
    create(50, 1, 9 + ARRAYSIZE(all), BN_KIND_INPUT, 0); frame(50, 10, 100, 200, 30); field(50, FALSE, "text");
    end();
    said(0);
    for (size_t i = 0; i < ARRAYSIZE(all); i++) {
        hand_to(20 + 24 * (double)(i % 10), 20 + 24 * (double)(i / 10));
        said(0);
        HCURSOR want = all[i].system ? LoadCursorW(NULL, all[i].system) : NULL;
        if (GetCursor() != want) snprintf(wrong + strlen(wrong), sizeof wrong - strlen(wrong), "%s ", all[i].name);
    }
    check("every cursor is the one of Windows for it", !*wrong, "not %s", wrong);
    hand_to(60, 115);
    said(0);
    check("over a field it is that for text", GetCursor() == LoadCursorW(NULL, IDC_IBEAM), "it is not");
    remove_all();
}

static void open_menu(double x, double y) {
    hand_to(x, y);
    send(MOUSEEVENTF_RIGHTDOWN, 0, 0, 0);
    send(MOUSEEVENTF_RIGHTUP, 0, 0, 0);
    said(0);
}

static void field_menu(void) {
    begin(); create(1, 0, 0, BN_KIND_INPUT, 0); frame(1, 10, 10, 200, 30); field(1, FALSE, "old"); wants(1, BN_WANTS_FOCUS | BN_FOCUSABLE); end();
    said(ANY);
    open_menu(100, 25);
    HWND m = menu_window();
    check("a right click in a field opens its menu", m != NULL, "there is none");
    if (!m) { remove_all(); return; }
    check("and gives it the focus", bn_host.focus && bn_host.focus->id == 1, "it does not");
    HMENU menu = (HMENU)SendMessageW(m, MN_GETHMENU, 0, 0);
    char state[80] = "";
    static const UINT ids[] = {WM_UNDO, WM_CUT, WM_COPY, WM_PASTE, WM_CLEAR, EM_SETSEL};
    begin(); command(BN_OP_COPY); puts_("new"); end();
    for (size_t i = 0; i < ARRAYSIZE(ids); i++) strcat(state, GetMenuState(menu, ids[i], MF_BYCOMMAND) & MF_GRAYED ? "-" : "+");
    check("with nothing selected there is nothing to cut or copy", strncmp(state, "---", 3) == 0 && state[4] == '-' && state[5] == '+', "%s", state);
    check("the app goes on while it is open", goes_on(), "it does not");
    type(VK_UP); /* the last one: Select all */
    type(VK_RETURN);
    said(ANY);
    int from = -1, to = -1;
    bn_edit_selection(bn_find(1), &from, &to);
    check("Select all does that", !menu_window() && from == 0 && to == 3, "%d to %d", from, to);
    open_menu(100, 25);
    type('P');
    const char *s = said(ONLY(BN_EV_TEXT));
    same("Paste puts the clipboard's text in its place", s, "text #1=new");
    open_menu(100, 25);
    type('U');
    same("Undo takes that back", said(ONLY(BN_EV_TEXT)), "text #1=old");
    open_menu(100, 25);
    type(VK_ESCAPE);
    said(ANY);
    check("Escape closes the menu", !menu_window(), "it is still there");
    remove_all();
}

/* ---- transitions ---- */

static void eased(uint32_t color, double opacity, double x) {
    op(BN_OP_LOOK, 2);
    put32(1 | (opacity < 1 ? 64 : 0) | (x != 0 ? 256 : 0) | 8192);
    put32(color);
    if (opacity < 1) putf(opacity);
    if (x != 0) { putf(x); putf(0); putf(1); putf(1); for (int i = 0; i < 5; i++) putf(i < 3 ? 0 : 0.5); }
    putf(600); putf(0); put32(BN_ANIMATE_COLORS | BN_ANIMATE_OPACITY | BN_ANIMATE_TRANSFORM | BN_ANIMATE_FRAME);
    putf(0); putf(0); putf(1); putf(1); /* evenly */
}

static int red_at(double x, double y) {
    BnPixmap p = on_window(x, y, 2, 2);
    int r = p.bits ? (int)(p.bits[0] >> 16 & 255) : -1;
    free(p.bits);
    return r;
}

static void transitions(void) {
    begin();
    create(1, 0, 0, BN_KIND_VIEW, 0); frame(1, 0, 0, 540, 640); ground(1, 0x000000ff);
    create(2, 1, 0, BN_KIND_VIEW, 0); frame(2, 0, 0, 100, 100); eased(0x000000ff, 1, 0);
    end();
    said(0);
    check("a view that comes has nothing to change from", red_at(50, 50) == 0, "%d", red_at(50, 50));
    double from = bn_now();
    begin(); eased(0xff0000ff, 1, 0); end();
    int seen[40], n = 0;
    for (; bn_now() < from + 900 && n < 40; Sleep(10)) { said_for(15, 0); seen[n++] = red_at(50, 50); }
    int between = 0, back = 0;
    for (int i = 0; i < n; i++) { between += seen[i] > 10 && seen[i] < 245; back += i && seen[i] < seen[i - 1]; }
    check("a color changes step by step", between >= 2 && !back && seen[n - 1] == 255, "%d in between, %d back, then %d", between, back, seen[n - 1]);
    begin(); eased(0xff0000ff, 1, 200); end();
    said_for(200, 0);
    BnMatrix m = bn_view_world(bn_find(2));
    begin(); eased(0xff0000ff, 1, 0); end();
    BnMatrix turned = bn_view_world(bn_find(2));
    check("a change that is interrupted goes on from where it is", m.e > 5 && m.e < 195 && fabsf(turned.e - m.e) < 5, "at %g, then %g", m.e, turned.e);
    said_for(800, 0);
    check("and ends at the new place", bn_view_world(bn_find(2)).e == 0 && !bn_find(2)->easing, "%g", bn_view_world(bn_find(2)).e);
    begin(); frame(2, 300, 0, 100, 100); end();
    said_for(200, 0);
    BnRect f = bn_view_frame(bn_find(2));
    said_for(800, 0);
    check("a place changes so too, where that is asked for", f.x > 10 && f.x < 290 && bn_view_frame(bn_find(2)).x == 300, "%g on the way", f.x);
    bn_host.still = TRUE;
    begin(); eased(0x00ff00ff, 1, 0); end();
    said(0);
    check("with less motion it is there at once", red_at(350, 50) == 0, "%d", red_at(350, 50));
    bn_host.still = FALSE;
    remove_all();
}

/* ---- what Windows says ---- */

/* The window comes to a screen with one and a half times the dots. */
static void other_screen(void) {
    HWND w = bn_host.window;
    float scale = bn_host.scale;
    UINT dpi = bn_host.dpi;
    RECT was, to;
    begin(); create(1, 0, 0, BN_KIND_VIEW, 0); frame(1, 10, 10, 94, 94); ground(1, 0x3366ccff); end();
    said(ANY);
    GetWindowRect(w, &was);
    double wide = bn_host.width / (double)scale;
    to = was;
    to.right += bn_host.width / 2;
    to.bottom += bn_host.height / 2;
    SendMessageW(w, WM_DPICHANGED, MAKEWPARAM(dpi * 3 / 2, dpi * 3 / 2), (LPARAM)&to);
    const char *s = said(ONLY(BN_EV_ENV));
    double x = 0, y = 0, k = 0;
    if (strchr(s, '=')) sscanf(strrchr(s, '=') + 1, "%lf,%lf,%lf", &x, &y, &k);
    check("on a screen with smaller dots the app has the same room", fabs(x - wide) < 1 && fabs(k - scale * 1.5) < 0.01, "%s", s);
    BnPixmap p = on_window(0, 0, 130, 130);
    BOOL sharp = p.bits != NULL;
    int edge = (int)(104 * bn_host.scale + 0.5f), row = (int)(50 * bn_host.scale);
    if (sharp) sharp = (p.bits[row * p.w + edge - 1] & 0xffffff) == 0x3366cc && (p.bits[row * p.w + edge] & 0xffffff) != 0x3366cc;
    check("and is drawn with all of them", sharp, "the edge is not at %d", edge);
    free(p.bits);
    SendMessageW(w, WM_DPICHANGED, MAKEWPARAM(dpi, dpi), (LPARAM)&was);
    said(ANY);
    remove_all();
}

static uint32_t rgb_at(double x, double y) {
    BnPixmap p = on_window(x, y, 2, 2);
    uint32_t c = p.bits ? p.bits[0] & 0xffffff : 0;
    free(p.bits);
    return c;
}

/* Wine does not turn it on, so the host is told that it is on. The colors are those of Windows. */
static void high_contrast(void) {
    static const INT which[] = {COLOR_WINDOW, COLOR_WINDOWTEXT, COLOR_HIGHLIGHT, COLOR_HIGHLIGHTTEXT};
    static const COLORREF loud[] = {RGB(0, 0, 0), RGB(255, 255, 0), RGB(0, 255, 255), RGB(16, 0, 16)};
    COLORREF was[4];
    for (int i = 0; i < 4; i++) was[i] = GetSysColor(which[i]);
    begin();
    create(1, 0, 0, BN_KIND_CONTROL, 0); frame(1, 10, 10, 40, 20); control(1, BN_SWITCH, 1, "");
    create(2, 0, 1, BN_KIND_SCROLL, 0); frame(2, 10, 50, 100, 100);
    op(BN_OP_CONTENT, 2); put32(3); put8(0); put8(1); put8(1);
    op(BN_OP_EXTENT, 2); putf(100); putf(200);
    end();
    said(0);
    SetSysColors(4, which, loud);
    said(ANY);
    bn_host.contrast = TRUE;
    bn_dirty();
    said(0);
    check("in high contrast the window has its ground", rgb_at(200, 200) == 0x000000, "%06x", rgb_at(200, 200));
    check("a switch that is on the color for what is chosen", rgb_at(22, 20) == 0x00ffff, "%06x", rgb_at(22, 20));
    check("with its knob in that for text on it", rgb_at(40, 20) == 0x100010, "%06x", rgb_at(40, 20));
    check("and scroll bars that of text, without a shade", rgb_at(103.5, 75) == 0xffff00, "%06x", rgb_at(103.5, 75));
    bn_host.contrast = FALSE;
    SetSysColors(4, which, was);
    said(ANY);
    remove_all();
}

/* ---- what is opened ---- */

static WCHAR mark[MAX_PATH];

static void find_mark(void) {
    GetTempPathW(MAX_PATH - 40, mark);
    wcscat(mark, L"win32-check-opened.txt");
}

int was_opened(const char *address) {
    find_mark();
    FILE *f = _wfopen(mark, L"wb");
    if (!f) return 1;
    fputs(address, f);
    fclose(f);
    return 0;
}

static const char *opened(int ms) {
    static char text[400];
    text[0] = 0;
    for (int t = 0; t < ms && !text[0]; t += 100) {
        said(0);
        FILE *f = _wfopen(mark, L"rb");
        if (f) { text[fread(text, 1, sizeof text - 1, f)] = 0; fclose(f); }
    }
    DeleteFileW(mark);
    return text;
}

static void open_address(const char *url) { begin(); command(BN_OP_OPEN_URL); puts_(url); end(); }

static void addresses(void) {
    /* Wine knows no kinds of a single user. */
    BOOL wine = GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "wine_get_version") != NULL;
    HKEY in = wine ? HKEY_CLASSES_ROOT : HKEY_CURRENT_USER;
    const WCHAR *kind = wine ? L"win32-check" : L"Software\\Classes\\win32-check";
    WCHAR program[MAX_PATH], line[MAX_PATH + 40], script[MAX_PATH];
    find_mark();
    DeleteFileW(mark);
    GetModuleFileNameW(NULL, program, MAX_PATH);
    swprintf(line, ARRAYSIZE(line), L"\"%ls\" --opened \"%%1\"", program);
    WCHAR command[100];
    swprintf(command, ARRAYSIZE(command), L"%ls\\shell\\open\\command", kind);
    RegSetKeyValueW(in, kind, L"URL Protocol", REG_SZ, L"", 2);
    RegSetKeyValueW(in, command, NULL, REG_SZ, line, (DWORD)(wcslen(line) + 1) * 2);
    open_address("win32-check://some/where?a=b&c=%20d");
    same("an address goes to the program for it", opened(8000), "win32-check://some/where?a=b&c=%20d");
    RegDeleteTreeW(in, kind);

    /* A program is not opened, however its address is written. */
    GetTempPathW(MAX_PATH - 40, script);
    wcscat(script, L"win32-check.bat");
    FILE *f = _wfopen(script, L"wb");
    if (f) { char *m = bn_narrow(mark, -1); fprintf(f, "echo started > \"%s\"\r\n", m); free(m); fclose(f); }
    char *path = bn_narrow(script, -1), url[MAX_PATH * 3];
    open_address(path);
    snprintf(url, sizeof url, "file:///%s", path);
    open_address(url);
    snprintf(url, sizeof url, "\\\\?\\%s", path);
    open_address(url);
    /* The same place with letters as numbers, and with a part and a question behind it. */
    char *coded = strrchr(path, '.');
    *coded = 0;
    static const char *const ends[] = {"%2ebat", ".b%61t", ".bat#here", ".bat?a=b.txt", ".bat%20", ".bat::$DATA"};
    for (size_t i = 0; i < ARRAYSIZE(ends); i++) { snprintf(url, sizeof url, "file:///%s%s", path, ends[i]); open_address(url); }
    open_address(path); /* there is no such file, but a program of that name */
    *coded = '.';
    static const char *const same_file[] = {" ", ".", " . ", "::$DATA"};
    for (size_t i = 0; i < ARRAYSIZE(same_file); i++) { snprintf(url, sizeof url, "%s%s", path, same_file[i]); open_address(url); }
    same("a program is not started that way", opened(2500), "");
    free(path);
    DeleteFileW(script);
    if (!wine) return;
    /* Files are opened by what is there for them, also under an address with numbers for letters. */
    RegSetKeyValueW(in, L".win32-check", NULL, REG_SZ, L"win32-check", 24);
    RegSetKeyValueW(in, command, NULL, REG_SZ, line, (DWORD)(wcslen(line) + 1) * 2);
    GetTempPathW(MAX_PATH - 40, script);
    wcscat(script, L"a b.win32-check");
    f = _wfopen(script, L"wb");
    if (f) fclose(f);
    path = bn_narrow(script, -1);
    open_address(path);
    const char *got = opened(8000);
    check("a file is", strstr(got, "a b.win32-check") != NULL, "%s", got);
    char *gap = strrchr(path, ' ');
    snprintf(url, sizeof url, "file:///%.*s%%20%s", (int)(gap - path), path, gap + 1);
    open_address(url);
    got = opened(8000);
    check("and by its address", *got != 0, "it is not");
    free(path);
    DeleteFileW(script);
    RegDeleteTreeW(in, kind);
    RegDeleteTreeW(in, L".win32-check");
}

/* ---- photos ---- */

/* A copy of record/photo.jpg that says how the camera was held. */
static BOOL held_photo(int orientation, BOOL little, char *path, size_t room) {
    char from[MAX_PATH * 2];
    snprintf(from, sizeof from, "%s/photo.jpg", records);
    FILE *f = fopen(from, "rb");
    if (!f) return FALSE;
    static BYTE all[200000];
    size_t n = fread(all, 1, sizeof all, f);
    fclose(f);
    BYTE part[] = {0xff, 0xe1, 0, 34, 'E', 'x', 'i', 'f', 0, 0, 'M', 'M', 0, '*', 0, 0, 0, 8, 0, 1, 1, 0x12, 0, 3, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0};
    static const BYTE other[] = {'I', 'I', '*', 0, 8, 0, 0, 0, 1, 0, 0x12, 1, 3, 0, 1, 0, 0, 0};
    if (little) memcpy(part + 10, other, sizeof other);
    part[little ? 28 : 29] = (BYTE)orientation;
    char folder[MAX_PATH];
    GetTempPathA(sizeof folder, folder);
    snprintf(path, room, "%swin32-check-%d%s.jpg", folder, orientation, little ? "i" : "m");
    f = fopen(path, "wb");
    if (!f) return FALSE;
    BOOL ok = fwrite(all, 1, 2, f) == 2 && fwrite(part, 1, sizeof part, f) == sizeof part && fwrite(all + 2, 1, n - 2, f) == n - 2;
    return fclose(f) == 0 && ok;
}

static char letter_of(uint32_t c) {
    BOOL r = (c >> 16 & 255) > 128, g = (c >> 8 & 255) > 128, b = (c & 255) > 128;
    return r && g && b ? 'w' : r && !g && !b ? 'r' : g && !r && !b ? 'g' : b && !r && !g ? 'b' : '?';
}

/* The photo is red, green, blue and white in its four corners, line by line. */
static void photos(void) {
    static const char *const want[] = {"rgbw", "grwb", "wbgr", "bwrg", "rbgw", "brwg", "wgbr", "gwrb"};
    char path[MAX_PATH * 2], got[200] = "", all[200] = "";
    for (int o = 1; o <= 8; o++) {
        if (!held_photo(o, o % 2 == 0, path, sizeof path)) { puts("      without a photo"); return; }
        restart_at(0);
        put8(BN_FIT_FILL); put32(0); putf(1); puts_(path);
        double size[3];
        bn_measure(BN_KIND_IMAGE, made_bytes(), made(), -1, -1, 1000, size, 3);
        begin();
        create(1, 0, 0, BN_KIND_IMAGE, 0); frame(1, 0, 0, size[0], size[1]);
        op(BN_OP_CONTENT, 1);
        size_t at = open_part();
        put8(BN_FIT_FILL); put32(0); putf(1); puts_(path);
        close_part(at);
        end();
        said(0);
        bn_dirty();
        said(0);
        size_t n = strlen(got);
        for (int k = 0; k < 4; k++) got[n + (size_t)k] = letter_of(rgb_at(size[0] * (k % 2 ? 0.75 : 0.25), size[1] * (k / 2 ? 0.75 : 0.25)));
        snprintf(got + n + 4, sizeof got - n - 4, " %gx%g ", size[0], size[1]);
        snprintf(all + strlen(all), sizeof all - strlen(all), "%s %s ", want[o - 1], o > 4 ? "30x40" : "40x30");
        remove_all();
        DeleteFileA(path);
    }
    same("a photo stands upright however the camera was held", got, all);
}

/* ---- links by keyboard ---- */

static const char *link_at(void) {
    static char out[40];
    int n;
    BnView *v = bn_link_focus(&n);
    snprintf(out, sizeof out, v ? "#%llu.%d" : "none", v ? (unsigned long long)v->id : 0ull, n);
    return out;
}

/* The core's side of Tab: it knows the views that take the focus, and nothing of links. */
static const char *tab_to(BOOL back, uint64_t to) {
    Event e;
    if (back) with(VK_SHIFT, VK_TAB); else type(VK_TAB);
    BOOL asked = FALSE;
    while (take_event(150, &e)) {
        if (e.kind != BN_EV_KEY || strncmp(e.text, "Tab", 3) != 0 || e.a == 0) continue;
        asked = TRUE;
        if (to) { begin(); op(BN_OP_FOCUS, to); op(BN_OP_REVEAL, to); end(); }
    }
    static char out[80];
    snprintf(out, sizeof out, "%s%s, view %llu", asked ? "asked, " : "", link_at(), bn_host.focus ? (unsigned long long)bn_host.focus->id : 0ull);
    return out;
}

static void links_by_key(void) {
    const uint32_t stop = BN_WANTS_FOCUS | BN_FOCUSABLE | BN_TAB_STOP;
    begin();
    create(1, 0, 0, BN_KIND_SCROLL, 0); frame(1, 0, 0, 300, 200);
    op(BN_OP_CONTENT, 1); put32(3); put8(0); put8(1); put8(1);
    op(BN_OP_EXTENT, 1); putf(300); putf(900);
    create(2, 1, 0, BN_KIND_VIEW, 0); frame(2, 0, 0, 90, 30); wants(2, stop | BN_WANTS_PRESS);
    create(3, 1, 2, BN_KIND_TEXT, 0); frame(3, 0, 40, 250, 30); label(3, "the manual", "https://example.org/a"); wants(3, BN_WANTS_PRESS);
    create(4, 1, 3, BN_KIND_TEXT, 0); frame(4, 0, 400, 250, 30); label(4, "the source", "https://example.org/b"); wants(4, BN_WANTS_PRESS);
    create(5, 1, 4, BN_KIND_INPUT, 0); frame(5, 0, 80, 250, 30); field(5, FALSE, "in"); wants(5, stop);
    op(BN_OP_FOCUS, 2);
    end();
    SetForegroundWindow(bn_host.window);
    said(ANY);
    same("Tab goes to a link on its way", tab_to(FALSE, 5), "asked, #3.1, view 0");
    same("and from there to the next one", tab_to(FALSE, 0), "#4.1, view 0");
    check("which is brought into sight", bn_find(1)->at_y > 200, "%g", bn_find(1)->at_y);
    said(ANY);
    type(VK_RETURN);
    same("Enter opens it", said(MAIN), "link #4=https://example.org/b");
    type('A');
    same("other keys are nobody's", said(MAIN), "key window=a|a; key window=a|a up");
    same("then Tab goes to the field after them", tab_to(FALSE, 0), "none, view 5");
    type('A');
    same("which is written in again", said(IN_FIELDS), "text #5=a");
    same("Shift+Tab goes back to the link before it", tab_to(TRUE, 2), "asked, #4.1, view 0");
    same("and the one before that", tab_to(TRUE, 0), "#3.1, view 0");
    BnPixmap ring = on_window(0, 35, 250, 40);
    same("and to the button", tab_to(TRUE, 0), "none, view 2");
    said(0);
    BnPixmap plain = on_window(0, 35, 250, 40);
    check("one sees which link it is", !alike(ring, plain, 40), "both look the same");
    free(ring.bits);
    free(plain.bits);
    tab_to(FALSE, 5);
    begin(); label(3, "no manual", NULL); end();
    same("a link that goes is left", link_at(), "none");
    tab_to(TRUE, 2);
    begin(); label(3, "the manual", "https://example.org/a"); end();
    tab_to(FALSE, 5);
    click_at(20, 95);
    said(ANY);
    same("so is one when the user clicks elsewhere", link_at(), "none");
    begin(); op(BN_OP_FOCUS, 2); end();
    tab_to(FALSE, 5);
    click_at(200, 160);
    said(ANY);
    same("also where there is nothing", link_at(), "none");
    /* The app has a use for Tab: it answers, but moves the focus nowhere. */
    begin(); op(BN_OP_FOCUS, 2); end();
    said(ANY);
    type(VK_TAB);
    Event e;
    while (take_event(150, &e)) if (e.kind == BN_EV_KEY && e.a != 0) { begin(); ground(2, 0xff0000ff); end(); }
    same("a Tab that the app uses goes nowhere", link_at(), "none");
    remove_all();
    begin(); create(3, 0, 0, BN_KIND_TEXT, 0); frame(3, 0, 40, 250, 30); label(3, "the manual", "https://example.org/a"); wants(3, BN_WANTS_PRESS); end();
    said(ANY);
    same("where nothing else takes the focus a link does", tab_to(FALSE, 0), "asked, #3.1, view 0");
    remove_all();
    /* With a core that leads through the links of a text itself, the text has the focus, and the host adds no stops. */
    begin();
    create(2, 0, 0, BN_KIND_VIEW, 0); frame(2, 0, 0, 90, 30); wants(2, stop | BN_WANTS_PRESS);
    create(3, 0, 2, BN_KIND_TEXT, 0); frame(3, 0, 40, 250, 30); label(3, "the manual", "https://example.org/a");
    wants(3, stop | BN_WANTS_PRESS | BN_WANTS_KEYS);
    create(4, 0, 3, BN_KIND_VIEW, 0); frame(4, 0, 80, 90, 30); wants(4, stop | BN_WANTS_PRESS);
    op(BN_OP_FOCUS, 2);
    end();
    said(ANY);
    same("a text that takes the focus gets it from the core", tab_to(FALSE, 3), "asked, none, view 3");
    said(ANY);
    type(VK_RETURN);
    same("which hears of Enter in it, once", said(MAIN), "key #3=Enter|; key #3=Enter| up");
    same("and leads on from there", tab_to(FALSE, 4), "asked, none, view 4");
    same("and back", tab_to(TRUE, 3), "asked, none, view 3");
    begin(); op(BN_OP_FOCUS, 2); end();
    said(ANY);
    check("a screen reader goes to its link", bn_focus_link(bn_find(3), 1), "it does not");
    same("by giving it the focus", tab_to(FALSE, 0), "asked, none, view 3");
    remove_all();
}

void page_window(void) {
    SetForegroundWindow(bn_host.window);
    said(ANY);
    HICON own = (HICON)SendMessageW(bn_host.window, WM_GETICON, ICON_BIG, 0), small = (HICON)SendMessageW(bn_host.window, WM_GETICON, ICON_SMALL, 0);
    ICONINFO info;
    BITMAP b;
    memset(&b, 0, sizeof b);
    if (own && GetIconInfo(own, &info)) { GetObjectW(info.hbmColor, sizeof b, &b); DeleteObject(info.hbmColor); DeleteObject(info.hbmMask); }
    check("the window has the icon that lies beside the program", own && small && b.bmWidth == GetSystemMetricsForDpi(SM_CXICON, bn_host.dpi), "%p %p, %ld wide", (void *)own, (void *)small, b.bmWidth);
    by_the_app();
    states_of_window();
    beside_a_field();
    key_that_never_came_up();
    places_of_a_press();
    shared_finger();
    put_away();
    lose_the_card();
    on_the_title();
    field_menu();
    transitions();
    other_screen();
    high_contrast();
    addresses();
    photos();
    links_by_key();
}

/* What Windows does itself while a button is down on the frame. Not with a window manager under Wine: that
 * does it then. */
void page_hand(void) {
    SetForegroundWindow(bn_host.window);
    by_the_title();
    by_the_edge();
    by_a_view();
    cursors();
}

/* For a user whose language is read from the right. */
void page_hebrew(void) {
    const char *s = said(ONLY(BN_EV_LOCALE) | ONLY(BN_EV_ENV)), *flags = strrchr(s, ':');
    check("the app hears of the user's language", strncmp(s, "locale #0=he", 12) == 0, "%s", s);
    check("and that text starts on the right", flags && strtoul(flags + 1, NULL, 10) & BN_ENV_RTL, "%s", s);
}

/* ---- a start that fails ---- */

static char box_text[600];

static DWORD WINAPI close_box(void *arg) {
    (void)arg;
    for (int i = 0; i < 100; i++, Sleep(100)) {
        HWND w = FindWindowW(L"#32770", NULL);
        if (!w || !IsWindowVisible(w)) continue;
        snprintf(box_text, sizeof box_text, "%s: ", text_of_window(w));
        for (HWND c = GetWindow(w, GW_CHILD); c; c = GetWindow(c, GW_HWNDNEXT)) {
            WCHAR kind[20] = L"";
            GetClassNameW(c, kind, 20);
            if (_wcsicmp(kind, L"Static") == 0) strcat(box_text, text_of_window(c));
        }
        PostMessageW(w, WM_COMMAND, IDOK, 0);
        return 0;
    }
    return 0;
}

void page_start(void) {
    /* Somebody has the name of the host's kind of window already. */
    WNDCLASSW c;
    memset(&c, 0, sizeof c);
    c.lpfnWndProc = DefWindowProcW;
    c.hInstance = GetModuleHandleW(NULL);
    c.lpszClassName = L"BloodNative";
    RegisterClassW(&c);
    HANDLE t = CreateThread(NULL, 0, close_box, NULL, 0, NULL);
    uint32_t ok = bn_open((const uint8_t *)"My App", 6, 300, 200);
    WaitForSingleObject(t, 15000);
    CloseHandle(t);
    check("an app that cannot start says so", !ok && strncmp(box_text, "My App: The app cannot start", 28) == 0, "%u, %s", ok, box_text);
    UnregisterClassW(L"BloodNative", c.hInstance);
    ok = bn_open((const uint8_t *)"My App", 6, 300, 200);
    check("and can try again", ok != 0, "it cannot");
    bn_close();
    first_orders();
    first_away();
}
