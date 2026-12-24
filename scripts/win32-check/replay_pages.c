/* Each page of `pages`, used as a person would. */
#include "replay.h"
#include <ole2.h>
#include <shellapi.h>
#include <shlobj.h>

static void check_drops(void);
static void check_settings(void);
static void check_grounds(void);

void page_controls(void) {
    double x, y;
    read_controls();
    said(ANY);
    click("buttons/press");
    same("a click on a button", said(MAIN), "press buttons/press=1");
    click("buttons/off");
    same("a disabled button does nothing", said(MAIN), "");
    click("buttons/dim/in");
    same("a faded button, of which a picture is shown", said(MAIN), "press buttons/dim/in=1");
    click("buttons/turn/in");
    same("a turned button", said(MAIN), "press buttons/turn/in=1");
    click("ticks/tick");
    same("a check box", said(MAIN), "toggle ticks/tick=0");
    click("ticks/on");
    same("a switch", said(MAIN), "toggle ticks/on=0");
    click("ticks/off");
    same("a disabled switch", said(MAIN), "");
    middle_of("lines/level", &x, &y);
    const Frame *f = frame_at("lines/level");
    hand_to(f->x + 8 + (f->w - 16) * 0.3, y);
    send(MOUSEEVENTF_LEFTDOWN, 0, 0, 0);
    for (int i = 1; i <= 10; i++) { hand_to(f->x + 8 + (f->w - 16) * (0.3 + 0.04 * i), y); said(0); }
    said(0);
    send(MOUSEEVENTF_LEFTUP, 0, 0, 0);
    said(0);
    BnView *level = view_at("lines/level");
    check("the thumb of a slider follows the mouse", fabs(level->control->value - 70) < 4, "it is at %g", level->control->value);

    /* The keyboard. */
    focus("buttons/press");
    said(ANY);
    char order[1024] = "";
    for (int i = 0; i < 13; i++) {
        type(VK_TAB);
        said(0);
        snprintf(order + strlen(order), sizeof order - strlen(order), "%s%s", i ? " " : "", bn_host.focus ? path_of(bn_host.focus->id) : "nothing");
    }
    same("the order of the focus", order, "buttons/dim/in buttons/turn/in ticks/tick ticks/on lines/level name-box/name hint-box/hint secret-box/secret big-box/big "
        "note-box/note last/list/inside last/open buttons/press");
    with(VK_SHIFT, VK_TAB);
    said(0);
    same("and back", path_of(bn_host.focus->id), "last/open");
    focus("buttons/press");
    said(ANY);
    type(VK_SPACE);
    same("the space bar presses a button", said(MAIN), "press buttons/press=1");
    type(VK_RETURN);
    same("so does Enter", said(MAIN), "press buttons/press=1");
    focus("ticks/tick");
    said(ANY);
    type(VK_SPACE);
    same("the space bar ticks a box", said(MAIN), "toggle ticks/tick=1");
    focus("ticks/on");
    said(ANY);
    type(VK_SPACE);
    same("the space bar turns a switch", said(MAIN), "toggle ticks/on=1");
    focus("lines/level");
    said(ANY);
    type(VK_HOME);
    same("Home on a slider", said(MAIN), "number lines/level=0");
    type(VK_RIGHT);
    said(MAIN);
    check("an arrow moves a slider a little", level->control->value > 0 && level->control->value <= 5, "to %g", level->control->value);

    /* Fields. */
    f = frame_at("name-box/name");
    click_at(f->x + f->w - 4, f->y + f->h / 2);
    said(ANY);
    type_text(L"\x20ac");
    same("letters go where the mouse put the cursor", said(IN_FIELDS), "text name-box/name=Gr\xc3\xbc\xc3\x9f" "e\xe2\x82\xac");
    type(VK_LEFT);
    said(ANY);
    key(VK_SHIFT, FALSE);
    for (int i = 0; i < 3; i++) type(VK_LEFT);
    key(VK_SHIFT, TRUE);
    said(ANY);
    int from, to;
    bn_edit_selection(view_at("name-box/name"), &from, &to);
    check("Shift and arrows select", from == 2 && to == 5, "%d to %d", from, to);
    with(VK_CONTROL, 'C');
    said(ANY);
    same("Ctrl+C copies", clipboard(), "\xc3\xbc\xc3\x9f" "e");
    type(VK_DELETE);
    same("Delete takes away what is selected", said(IN_FIELDS), "text name-box/name=Gr\xe2\x82\xac");
    with(VK_CONTROL, 'Z');
    same("Ctrl+Z brings it back", said(IN_FIELDS), "text name-box/name=Gr\xc3\xbc\xc3\x9f" "e\xe2\x82\xac");
    with(VK_CONTROL, 'A');
    type('X');
    same("Ctrl+A selects everything", said(IN_FIELDS), "text name-box/name=x");
    with(VK_CONTROL, 'V');
    same("Ctrl+V pastes", said(IN_FIELDS), "text name-box/name=x\xc3\xbc\xc3\x9f" "e");
    type(VK_RETURN);
    same("Enter in a line of text", said(IN_FIELDS), "submit name-box/name");
    f = frame_at("note-box/note");
    click_at(f->x + 2, f->y + 2);
    said(ANY);
    type(VK_RETURN);
    check("Enter in a text of many lines starts one", strncmp(said(IN_FIELDS), "text note-box/note=/One line/", 29) == 0, "%s", said_text);
    f = frame_at("secret-box/secret");
    click_at(f->x + 4, f->y + f->h / 2);
    with(VK_CONTROL, 'A');
    with(VK_CONTROL, 'C');
    said(ANY);
    same("a password is not copied", clipboard(), "\xc3\xbc\xc3\x9f" "e");
    type(VK_END);
    type('Y');
    same("but it can be typed", said(IN_FIELDS), "text secret-box/secret=secrety");
    click("big-box/big");
    said(ANY);
    type('Q');
    said(ANY);
    same("a text that is only for reading stays as it is", field_text("big-box/big"), "Big and centered");
    f = frame_at("name-box/name");
    click_at(f->x + 5, f->y + f->h / 2);
    send(MOUSEEVENTF_LEFTDOWN, 0, 0, 0);
    send(MOUSEEVENTF_LEFTUP, 0, 0, 0);
    said(0);
    bn_edit_selection(view_at("name-box/name"), &from, &to);
    check("a double click selects the word", from == 0 && to == 4, "%d to %d", from, to);

    /* An input method, driven by a program. */
    f = frame_at("hint-box/hint");
    click_at(f->x + 4, f->y + f->h / 2);
    with(VK_CONTROL, 'A');
    type(VK_DELETE);
    said(ANY);
    HIMC ime = ImmGetContext(bn_host.window);
    check("a field has an input method", ime != NULL, "it has none");
    ImmSetCompositionStringW(ime, SCS_SETSTR, L"\x306b\x307b", 4, NULL, 0);
    same("what an input method writes is not told yet", said(IN_FIELDS), "");
    same("but it shows", field_text("hint-box/hint"), "\xe3\x81\xab\xe3\x81\xbb");
    ImmNotifyIME(ime, NI_COMPOSITIONSTR, CPS_COMPLETE, 0);
    same("once it is done it is told", said(IN_FIELDS), "text hint-box/hint=\xe3\x81\xab\xe3\x81\xbb");
    ImmReleaseContext(bn_host.window, ime);

    /* The wheel. */
    f = frame_at("last/list");
    BnView *list = view_at("last/list");
    list->gliding = FALSE;
    list->at_y = 0;
    hand_to(f->x + 40, f->y + 40);
    said(0);
    send(MOUSEEVENTF_WHEEL, 0, 0, (DWORD)-WHEEL_DELTA);
    UINT lines = 3;
    SystemParametersInfoW(SPI_GETWHEELSCROLLLINES, 0, &lines, 0);
    said(0);
    check("a notch of the wheel scrolls a few lines", fabs(list->at_y - lines * 16.0) < 0.01, "to %g", list->at_y);
    send(MOUSEEVENTF_WHEEL, 0, 0, (DWORD)-30);
    said(0);
    check("a quarter of a notch a quarter as far", fabs(list->at_y - lines * 20.0) < 0.01, "to %g", list->at_y);
    for (int i = 0; i < 20; i++) send(MOUSEEVENTF_WHEEL, 0, 0, (DWORD)-WHEEL_DELTA);
    said(0);
    double rx, ry;
    bn_scroll_room(list, &rx, &ry);
    check("and it ends at the end", fabs(list->at_y - ry) < 0.01 && ry > 100, "at %g of %g", list->at_y, ry);
    click_at(f->x + 40, f->y + f->h - 12);
    same("a button that was scrolled into view", said(MAIN), "press last/list/inside=1");
    BnBox track, thumb = bn_bar(list, FALSE, &track);
    hand_to(f->x + (thumb.left + thumb.right) / 2, f->y + (thumb.top + thumb.bottom) / 2);
    said(0);
    send(MOUSEEVENTF_LEFTDOWN, 0, 0, 0);
    hand_to(f->x + (thumb.left + thumb.right) / 2, f->y - 50);
    said(0);
    send(MOUSEEVENTF_LEFTUP, 0, 0, 0);
    said(0);
    check("the thumb of a scroll bar is dragged to the top", list->at_y == 0, "at %g", list->at_y);

    /* German keys, through the driver of the keyboard: a dead key and AltGr. */
    f = frame_at("name-box/name");
    click_at(f->x + f->w - 4, f->y + f->h / 2);
    with(VK_CONTROL, 'A');
    said(ANY);
    static const struct { const WCHAR *keys; const char *text; } steps[] = {{L"key dead_acute e", "\xc3\xa9"}, {L"keydown 108 key q", "\xc3\xa9@"}, {L"key e", "\xc3\xa9@\xe2\x82\xac"}, {L"keyup 108 key odiaeresis shift+ssharp", "\xc3\xa9@\xe2\x82\xac\xc3\xb6?"}};
    for (size_t i = 0; i < ARRAYSIZE(steps); i++) {
        if (!xdotool(steps[i].keys)) { printf("skip  no xdotool to press German keys\n"); break; }
        for (double end = bn_now() + 5000; bn_now() < end && strcmp(field_text("name-box/name"), steps[i].text) != 0;) said(0);
        same("a dead key, AltGr and umlauts", field_text("name-box/name"), steps[i].text);
    }
    check_grounds();
}

void page_open(void) {
    said(ANY);
    click("buttons/press");
    same("a press beside an overlay only closes it", said(MAIN), "dismiss menu=buttons/press");
    click("menu/m");
    same("a press on it does not", said(MAIN), "");
    type(VK_ESCAPE);
    same("Escape closes it", said(IN_FIELDS), "dismiss menu");
    click("menu/ok");
    same("a button in it works", said(MAIN), "press menu/ok=1");
    focus("menu/ok");
    said(ANY);
    type(VK_TAB);
    same("the focus stays in it", said(ONLY(BN_EV_FOCUS)), "");
}

void page_input(void) {
    double x, y;
    middle_of("button", &x, &y);
    said(ANY);
    hand_to(x, y);
    same("the pointer over a view", said(ANY), "hover button=1");
    send(MOUSEEVENTF_LEFTDOWN, 0, 0, 0);
    same("held down", said(ANY), "focus button=1; active button=1");
    send(MOUSEEVENTF_LEFTUP, 0, 0, 0);
    same("let go", said(ANY), "active button=0; press button=1");
    Sleep(GetDoubleClickTime() + 50);
    for (int i = 0; i < 2; i++) { send(MOUSEEVENTF_LEFTDOWN, 0, 0, 0); send(MOUSEEVENTF_LEFTUP, 0, 0, 0); }
    same("twice", said(MAIN), "press button=1; press button=2");
    Sleep(GetDoubleClickTime() + 50);
    send(MOUSEEVENTF_LEFTDOWN, 0, 0, 0);
    hand_to(400, 600);
    said(0);
    send(MOUSEEVENTF_LEFTUP, 0, 0, 0);
    same("let go elsewhere", said(ANY), "active button=0");
    click_at(x, y);
    said(ANY);
    key(VK_CONTROL, FALSE);
    click_at(x, y);
    key(VK_CONTROL, TRUE);
    same("with Ctrl held", said(ONLY(BN_EV_PRESS)), "press button=1 +2");
    hand_to(x + 1, y + 2);
    send(MOUSEEVENTF_RIGHTDOWN, 0, 0, 0);
    send(MOUSEEVENTF_RIGHTUP, 0, 0, 0);
    char want[120];
    snprintf(want, sizeof want, "context button=%g,%g", x + 1 - frame_at("button")->x, y + 2 - frame_at("button")->y);
    same("the other button", said(MAIN), want);

    type(VK_DOWN);
    same("an arrow key shows the focus", said(ANY & ~ONLY(BN_EV_HOVER)), "focus button=1!; key button=ArrowDown|; key button=ArrowDown| up");
    type(VK_DOWN);
    same("and says so once", said(ONLY(BN_EV_FOCUS)), "");
    click_at(x, y);
    same("a click hides it again", said(ONLY(BN_EV_FOCUS)), "focus button=1");
    type(VK_F5);
    same("a key", said(MAIN), "key button=F5|; key button=F5| up");
    type('A');
    same("a letter", said(MAIN), "key button=a|a; key button=a|a up");
    with(VK_SHIFT, 'A');
    same("a capital letter", said(MAIN), "key button=Shift| +1; key button=A|A +1; key button=A|A up +1; key button=Shift| up");
    with(VK_CONTROL, 'A');
    same("a shortcut", said(MAIN), "key button=Control| +2; key button=a| +2; key button=a| up +2; key button=Control| up");
    with(VK_MENU, VK_LEFT);
    same("with Alt", said(MAIN), "key button=Alt| +4; key button=ArrowLeft| +4; key button=ArrowLeft| up +4; key button=Alt| up");
    type(VK_SPACE);
    same("the space bar, for a view that asked for keys", said(MAIN), "key button= | ; key button= |  up");
    type(VK_APPS);
    check("the menu key", strncmp(said(ONLY(BN_EV_CONTEXT)), "context button=", 15) == 0, "%s", said_text);
    if (xdotool(L"keydown 108 key q")) {
        const char *s = said_for(1500, ONLY(BN_EV_KEY));
        check("AltGr and Q is one letter", strstr(s, "key button=@|@") != NULL, "%s", s);
        xdotool(L"keyup 108 key adiaeresis dead_circumflex a");
        s = said_for(1500, ONLY(BN_EV_KEY));
        check("an umlaut is one letter", strstr(s, "key button=\xc3\xa4|\xc3\xa4;") != NULL, "%s", s);
        check("a letter after a dead key comes with it or by itself", strstr(s, "key button=\xc3\xa2|\xc3\xa2") != NULL || strstr(s, "key button=a|a") != NULL, "%s", s);
    }
    click("off");
    same("a disabled view", said(ANY & ~(ONLY(BN_EV_HOVER) | ONLY(BN_EV_FOCUS))), "");
    check("which does not take the focus", bn_host.focus == view_at("button"), "it does");

    middle_of("pad", &x, &y);
    const Frame *pad = frame_at("pad");
    hand_to(pad->x + 80, pad->y + 60);
    same("a view that follows the pointer", said(ANY), "hover pad=1; pointer pad=4:80,60*1");
    hand_to(pad->x + 10, pad->y + 10);
    same("a view in it", said(ANY), "hover pad/in=1; pointer pad=4:10,10*1");
    send(MOUSEEVENTF_LEFTDOWN, 0, 0, 0);
    same("down", said(ANY), "pointer pad=0:10,10*1");
    hand_to(pad->x + 300, pad->y - 5);
    same("it follows outside of the view", said(ANY), "hover pad/in=0; hover pad=0; pointer pad=1:300,-5*1");
    send(MOUSEEVENTF_LEFTUP, 0, 0, 0);
    same("up", said(ANY & ~ONLY(BN_EV_HOVER)), "pointer pad=2:300,-5*1");
    hand_to(pad->x + 80, pad->y + 60);
    said(ANY);
    send(MOUSEEVENTF_LEFTDOWN, 0, 0, 0);
    said(ANY);
    ReleaseCapture();
    same("taken away", said(ANY & ~ONLY(BN_EV_HOVER)), "pointer pad=3:80,60*1");
    send(MOUSEEVENTF_LEFTUP, 0, 0, 0);
    said(ANY);
    send(MOUSEEVENTF_WHEEL, 0, 0, (DWORD)-WHEEL_DELTA);
    same("a view that takes the wheel", said(MAIN), "wheel pad=0,1");
    send(MOUSEEVENTF_WHEEL, 0, 0, 30);
    same("a finer wheel", said(MAIN), "wheel pad=0,-0.25~");
    send(MOUSEEVENTF_HWHEEL, 0, 0, WHEEL_DELTA);
    same("a wheel that goes sideways", said(MAIN), "wheel pad=1,0");

    /* A view that scrolls in one that does. */
    const Frame *inner = frame_at("outer/inner");
    BnView *in = view_at("outer/inner"), *out = view_at("outer");
    double rx, ry;
    hand_to(inner->x + 50, inner->y + 20);
    said(ANY);
    bn_scroll_room(in, &rx, &ry);
    for (int i = 0; i < 10; i++) send(MOUSEEVENTF_WHEEL, 0, 0, (DWORD)-WHEEL_DELTA);
    said(0);
    check("the wheel stays with the inner view", in->at_y == ry && out->at_y == 0, "inner at %g of %g, outer at %g", in->at_y, ry, out->at_y);
    Sleep(400);
    send(MOUSEEVENTF_WHEEL, 0, 0, (DWORD)-WHEEL_DELTA);
    said(0);
    check("after a rest it goes on with the outer one", out->at_y > 0, "outer at %g", out->at_y);
    change(BN_OP_SCROLL_TO, out->id, "\0\0\0\0\0\0\0\0", 9);
    change(BN_OP_SCROLL_TO, in->id, "\0\0\0\0\0\0\0\0", 9);
    said(0);

    /* A finger, which only a touch screen has. */
    float fx = (float)inner->x + 50, fy = (float)inner->y + 60;
    bn_touch(0, fx, fy);
    for (int i = 1; i <= 6; i++) { bn_touch(1, fx, fy - 8.0f * (float)i); Sleep(16); }
    double dragged = in->at_y;
    bn_touch(2, fx, fy - 48);
    check("a finger drags what is under it", dragged > 25 && dragged <= 48, "by %g", dragged);
    said(0);
    check("and it runs on when let go", in->at_y > dragged, "at %g after %g", in->at_y, dragged);
    middle_of("button", &x, &y);
    said(ANY);
    bn_touch(0, (float)x, (float)y);
    bn_touch(2, (float)x, (float)y);
    check("a tap presses", strstr(said(MAIN), "press button=1") != NULL, "%s", said_text);
    bn_touch(0, (float)x, (float)y);
    const char *all = said_for(700, MAIN);
    bn_touch(2, (float)x, (float)y);
    check("a finger that stays opens the menu", strncmp(all, "context button=", 15) == 0 && !*said(MAIN), "%s %s", all, said_text);
    check_drops();
    check_settings();
}

/* ---- dragging, by OLE itself ---- */

typedef struct { IDropSourceVtbl *v; int asked; } Source;
static HRESULT STDMETHODCALLTYPE source_query(IDropSource *s, REFIID id, void **out) {
    *out = IsEqualIID(id, &IID_IUnknown) || IsEqualIID(id, &IID_IDropSource) ? s : NULL;
    return *out ? S_OK : E_NOINTERFACE;
}
static ULONG STDMETHODCALLTYPE source_count(IDropSource *s) { (void)s; return 1; }
static HRESULT STDMETHODCALLTYPE source_go_on(IDropSource *s, BOOL escape, DWORD keys) { (void)escape; (void)keys; return ((Source *)s)->asked++ < 2 ? S_OK : DRAGDROP_S_DROP; }
static HRESULT STDMETHODCALLTYPE source_picture(IDropSource *s, DWORD effect) { (void)s; (void)effect; return DRAGDROP_S_USEDEFAULTCURSORS; }

/* One format in memory. */
typedef struct { IDataObjectVtbl *v; CLIPFORMAT format; HGLOBAL data; } Data;
static HRESULT STDMETHODCALLTYPE data_query(IDataObject *o, REFIID id, void **out) {
    *out = IsEqualIID(id, &IID_IUnknown) || IsEqualIID(id, &IID_IDataObject) ? o : NULL;
    return *out ? S_OK : E_NOINTERFACE;
}
static ULONG STDMETHODCALLTYPE data_count(IDataObject *o) { (void)o; return 1; }
static HRESULT STDMETHODCALLTYPE data_has(IDataObject *o, FORMATETC *f) { return f->cfFormat == ((Data *)o)->format && f->tymed & TYMED_HGLOBAL ? S_OK : DV_E_FORMATETC; }
static HRESULT STDMETHODCALLTYPE data_get(IDataObject *o, FORMATETC *f, STGMEDIUM *m) {
    if (data_has(o, f) != S_OK) return DV_E_FORMATETC;
    SIZE_T n = GlobalSize(((Data *)o)->data);
    memset(m, 0, sizeof *m);
    m->tymed = TYMED_HGLOBAL;
    m->hGlobal = GlobalAlloc(GMEM_MOVEABLE, n);
    void *to = m->hGlobal ? GlobalLock(m->hGlobal) : NULL;
    if (!to) return E_OUTOFMEMORY;
    memcpy(to, GlobalLock(((Data *)o)->data), n);
    GlobalUnlock(((Data *)o)->data);
    GlobalUnlock(m->hGlobal);
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE data_here(IDataObject *o, FORMATETC *f, STGMEDIUM *m) { (void)o; (void)f; (void)m; return E_NOTIMPL; }
static HRESULT STDMETHODCALLTYPE data_like(IDataObject *o, FORMATETC *f, FORMATETC *out) { (void)o; (void)f; out->ptd = NULL; return E_NOTIMPL; }
static HRESULT STDMETHODCALLTYPE data_set(IDataObject *o, FORMATETC *f, STGMEDIUM *m, BOOL give) { (void)o; (void)f; (void)m; (void)give; return E_NOTIMPL; }
static HRESULT STDMETHODCALLTYPE data_list(IDataObject *o, DWORD way, IEnumFORMATETC **out) {
    FORMATETC f = {((Data *)o)->format, NULL, DVASPECT_CONTENT, -1, TYMED_HGLOBAL};
    return way == DATADIR_GET ? SHCreateStdEnumFmtEtc(1, &f, out) : E_NOTIMPL;
}
static HRESULT STDMETHODCALLTYPE data_watch(IDataObject *o, FORMATETC *f, DWORD flags, IAdviseSink *s, DWORD *id) { (void)o; (void)f; (void)flags; (void)s; (void)id; return OLE_E_ADVISENOTSUPPORTED; }
static HRESULT STDMETHODCALLTYPE data_unwatch(IDataObject *o, DWORD id) { (void)o; (void)id; return OLE_E_ADVISENOTSUPPORTED; }
static HRESULT STDMETHODCALLTYPE data_watches(IDataObject *o, IEnumSTATDATA **out) { (void)o; (void)out; return OLE_E_ADVISENOTSUPPORTED; }

static void drag(CLIPFORMAT format, HGLOBAL data, const char *path) {
    static IDataObjectVtbl data_v = {data_query, data_count, data_count, data_get, data_here, data_has, data_like, data_set, data_list, data_watch, data_unwatch, data_watches};
    static IDropSourceVtbl v = {source_query, source_count, source_count, source_go_on, source_picture};
    Source s = {&v, 0};
    double x, y;
    DWORD effect = 0;
    middle_of(path, &x, &y);
    POINT p = on_screen(x, y);
    SetCursorPos(p.x, p.y);
    said(ANY);
    Data d = {&data_v, format, data};
    DoDragDrop((IDataObject *)&d, (IDropSource *)&s, DROPEFFECT_COPY, &effect);
    GlobalFree(data);
}
static HGLOBAL wide_data(const void *head, size_t head_len, const WCHAR *t, size_t n) {
    HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, head_len + n * sizeof(WCHAR));
    char *p = g ? GlobalLock(g) : NULL;
    if (!p) exit(2);
    if (head_len) memcpy(p, head, head_len);
    memcpy(p + head_len, t, n * sizeof(WCHAR));
    GlobalUnlock(g);
    return g;
}
static void check_drops(void) {
    static const WCHAR text[] = L"Dropped \x20ac", names[] = L"C:\\one.txt\0C:\\two \xfc.txt\0";
    DROPFILES head = {sizeof head, {0, 0}, FALSE, TRUE};
    drag(CF_UNICODETEXT, wide_data(NULL, 0, text, ARRAYSIZE(text)), "target");
    same("text is dropped", said(MAIN), "drag target=1; drag target=0; drop target=Dropped \xe2\x82\xac");
    drag(CF_HDROP, wide_data(&head, sizeof head, names, ARRAYSIZE(names)), "target");
    same("files are dropped", said(MAIN), "drag target=1; drag target=0; files target=C:\\one.txt|C:\\two \xc3\xbc.txt");
    drag(CF_UNICODETEXT, wide_data(NULL, 0, text, ARRAYSIZE(text)), "off");
    same("other views take nothing", said(MAIN), "");
}

/* ---- pictures ---- */

static int dark_in(const BnPixmap *p, int x0, int y0, int x1, int y1) {
    int n = 0;
    for (int y = max(y0, 0); y < min(y1, p->h); y++) for (int x = max(x0, 0); x < min(x1, p->w); x++) n += (p->bits[y * p->w + x] >> 8 & 0xff) < 0x90;
    return n;
}
static uint32_t dot(const BnPixmap *p, double x, double y) {
    int ix = (int)(x * bn_host.scale), iy = (int)(y * bn_host.scale);
    return p->bits && ix >= 0 && iy >= 0 && ix < p->w && iy < p->h ? p->bits[iy * p->w + ix] & 0xffffff : 0x1000000;
}
static BOOL near_color(uint32_t a, uint32_t b, int by) {
    for (int s = 0; s < 24; s += 8) if (abs((int)(a >> s & 0xff) - (int)(b >> s & 0xff)) > by) return FALSE;
    return a <= 0xffffff;
}
static void color_at(const char *name, const BnPixmap *p, const char *path, double x, double y, uint32_t want, int by) {
    const Frame *f = frame_at(path);
    uint32_t got = dot(p, f->x + x, f->y + y);
    check(name, near_color(got, want, by), "%06x, not %06x", got, want);
}

void page_looks(void) {
    said(0);
    BnPixmap p = shot(0, 0, 540, 640);
    const uint32_t card = 0xddf4ff, blue = 0x0969da, red = 0xcf222e, green = 0x1a7f37, white = 0xffffff;
    color_at("a round corner is cut off", &p, "line-0/round", 1, 1, white, 2);
    color_at("the inside is filled", &p, "line-0/round", 50, 35, card, 2);
    color_at("a border at one side", &p, "line-0/under", 50, 68, red, 2);
    color_at("no border at the others", &p, "line-0/under", 50, 1, card, 2);
    const Frame *f = frame_at("line-1/shadow");
    check("a shadow lies below", dot(&p, f->x + 52, f->y + 73) < 0xf0f0f0 && dot(&p, f->x + 52, f->y + 73) > 0x808080, "%06x", dot(&p, f->x + 52, f->y + 73));
    color_at("not under the view", &p, "line-1/shadow", 52, 35, white, 0);
    f = frame_at("line-1/inner");
    check("an inner shadow lies inside", dot(&p, f->x + 52, f->y + 1) < 0xe0e0e0, "%06x", dot(&p, f->x + 52, f->y + 1));
    color_at("but not in the middle", &p, "line-1/inner", 52, 35, white, 0);
    color_at("an outline is outside", &p, "line-1/outline", 50, -4, red, 2);
    color_at("a gradient begins", &p, "line-2/linear", 6, 6, blue, 24);
    color_at("a gradient ends", &p, "line-2/linear", 98, 64, red, 24);
    color_at("a round gradient", &p, "line-2/radial", 31, 21, white, 12);
    color_at("a gradient around a point", &p, "line-2/conic", 54, 5, blue, 12);
    color_at("half its opacity", &p, "line-3/faded", 52, 35, 0x84b4ec, 3);
    color_at("faded once, not by each part", &p, "line-3/faded", 8, 35, 0xeef9ff, 3);
    color_at("what sticks out is not cut", &p, "line-3/faded", 52, 35, 0x84b4ec, 3);
    color_at("what a clip cuts off", &p, "line-3/clip", 52, -6, white, 0);
    color_at("inside of the clip", &p, "line-3/clip", 52, 4, blue, 2);
    color_at("the higher layer covers the lower", &p, "line-4/holder", 40, 30, red, 2);
    color_at("what it does not cover", &p, "line-4/holder", 15, 15, green, 2);
    f = frame_at("line-4/gone");
    check("a hidden view shows nothing", dot(&p, f->x + 52, f->y + 35) == white, "%06x", dot(&p, f->x + 52, f->y + 35));
    free(p.bits);
}

void page_images(void) {
    said(0);
    BnPixmap p = shot(0, 0, 540, 640);
    const uint32_t line = 0xd0d7de;
    color_at("a picture inside of its place leaves room", &p, "fits/fit-0", 2, 30, line, 2);
    color_at("in the middle it covers", &p, "fits/fit-0", 45, 30, 0x7f0080, 12);
    color_at("a picture that covers is cut to the corners", &p, "fits/fit-1", 0.5, 0.5, 0xffffff, 2);
    color_at("a picture in its own size", &p, "fits/fit-3", 20, 30, line, 2);
    color_at("a picture as a stencil", &p, "tint", 30, 30, 0xcf222e, 2);
    const Frame *own = frame_at("own"), *dense = frame_at("dense");
    check("a picture says its size", own->w == 40 && own->h == 30 && dense->w == 20 && dense->h == 15, "%g x %g, dense %g x %g", own->w, own->h, dense->w, dense->h);
    free(p.bits);
}

/* The text of a view has to fit the size that the core was given for it. */
void page_text(void) {
    int over = 0;
    char first[200] = "";
    said(0);
    BnPixmap p = shot(0, 0, 540, 640);
    for (int i = 0; i < n_frames; i++) {
        const Frame *f = &frames[i];
        BnView *v = bn_find(f->id);
        if (!v || !v->para) continue;
        int x0 = (int)(f->x * bn_host.scale), y0 = (int)(f->y * bn_host.scale), x1 = (int)ceil((f->x + f->w) * bn_host.scale), y1 = (int)ceil((f->y + f->h) * bn_host.scale);
        int within = dark_in(&p, x0 - 1, y0 - 1, x1 + 1, y1 + 1), around = dark_in(&p, x0 - 1, y0 - 4, x1 + 60, y1 + 4);
        if (strncmp(f->path, "sides", 5) == 0) around = within;
        if (!within || within != around) if (!over++) snprintf(first, sizeof first, "%s has %d dark dots, %d of them inside", f->path, around, within);
    }
    free(p.bits);
    check("text stays inside of what was measured for it", !over, "%d do not: %s", over, first);
    BnView *two = view_at("two"), *one = view_at("one");
    check("two lines", fabs(two->frame.h - 2 * one->frame.h) <= 1, "%g high, one line %g", two->frame.h, one->frame.h);

    const Frame *f = frame_at("select");
    click_at(f->x + 5, f->y + f->h / 2);
    send(MOUSEEVENTF_LEFTDOWN, 0, 0, 0);
    send(MOUSEEVENTF_LEFTUP, 0, 0, 0);
    said(0);
    with(VK_CONTROL, 'C');
    said(0);
    same("a double click selects a word, which Ctrl+C copies", clipboard(), "Selectable");
    BnPixmap marked = shot(f->x, f->y, 40, f->h);
    COLORREF c = GetSysColor(COLOR_HIGHLIGHT);
    int blue = 0;
    for (int i = 0; i < marked.w * marked.h; i++) blue += (marked.bits[i] & 0xffffff) != 0xffffff && (int)(marked.bits[i] & 0xff) - (int)(marked.bits[i] >> 16 & 0xff) > (GetBValue(c) - GetRValue(c)) / 4;
    check("which shows", blue > marked.w * marked.h / 3, "%d of %d dots", blue, marked.w * marked.h);
    free(marked.bits);
    with(VK_CONTROL, 'A');
    with(VK_CONTROL, 'C');
    said(0);
    same("Ctrl+A selects all of it", clipboard(), "Selectable text");
    hand_to(f->x + 0.5, f->y + f->h / 2);
    Sleep(GetDoubleClickTime() + 50);
    send(MOUSEEVENTF_LEFTDOWN, 0, 0, 0);
    BnTextStyle plain;
    memset(&plain, 0, sizeof plain);
    plain.family.p = "";
    BnExtent size;
    BnLayout *l = bn_line_layout(&plain, L"Sele", 4, 0, &size);
    BN_FREE(l);
    hand_to(f->x + size.w + 0.5, f->y + f->h / 2);
    said(0);
    send(MOUSEEVENTF_LEFTUP, 0, 0, 0);
    said(0);
    with(VK_CONTROL, 'C');
    said(0);
    same("dragging selects letter by letter", clipboard(), "Sele");
}

/* What the CPU mixes and what Direct2D mixes has to look alike. */
void page_canvas(void) {
    said(0);
    BnPixmap fast = shot(0, 0, 540, 640);
    bn_canvas_exact = TRUE;
    for (BnView *v = bn_host.stage; v; v = bn_next_in_tree(v, bn_host.stage)) BN_FREE(v->drawing);
    BnPixmap exact = shot(0, 0, 540, 640);
    bn_canvas_exact = FALSE;
    int off = 0, all = 0, worst = 0;
    const Frame *f = frame_at("shapes");
    for (int y = (int)(f->y * bn_host.scale); y < (int)((f->y + f->h) * bn_host.scale); y++) for (int x = (int)(f->x * bn_host.scale); x < (int)((f->x + f->w) * bn_host.scale); x++) {
        uint32_t a = fast.bits[y * fast.w + x], b = exact.bits[y * exact.w + x];
        int most = 0;
        for (int s = 0; s < 24; s += 8) most = max(most, abs((int)(a >> s & 0xff) - (int)(b >> s & 0xff)));
        all++;
        off += most > 6;
        worst = max(worst, most);
    }
    check("both ways to draw agree", off * 1000 < all, "%d of %d dots differ, by up to %d", off, all, worst);
    const uint32_t paper = 0xf6f8fa;
    color_at("a stroke", &fast, "shapes", 32, 20, 0x0969da, 40);
    color_at("a hole by the even-odd rule", &fast, "shapes", 330, 40, paper, 2);
    color_at("no hole by the other", &fast, "shapes", 400, 40, 0x1a7f37, 2);
    color_at("outside of a clip", &fast, "shapes", 18, 214, paper, 2);
    color_at("cleared", &fast, "shapes", 109, 239, paper, 2);
    free(fast.bits);
    free(exact.bits);
}

/* Turns dark mode on, or puts back what the user has. */
static void set_dark(BOOL on) {
    static const WCHAR themes[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize";
    static DWORD was;
    static BOOL there;
    DWORD size = sizeof was, dark = 0;
    if (on) {
        there = RegGetValueW(HKEY_CURRENT_USER, themes, L"AppsUseLightTheme", RRF_RT_REG_DWORD, NULL, &was, &size) == ERROR_SUCCESS;
        RegSetKeyValueW(HKEY_CURRENT_USER, themes, L"AppsUseLightTheme", REG_DWORD, &dark, sizeof dark);
    } else if (there) {
        RegSetKeyValueW(HKEY_CURRENT_USER, themes, L"AppsUseLightTheme", REG_DWORD, &was, sizeof was);
    } else {
        RegDeleteKeyValueW(HKEY_CURRENT_USER, themes, L"AppsUseLightTheme");
    }
    SendMessageW(bn_host.window, WM_SETTINGCHANGE, 0, (LPARAM)L"ImmersiveColorSet");
}

/* How many dots of a view stand out from what is behind it; -1 if something else is behind it. */
static int seen(const char *path, double from, uint32_t ground) {
    const Frame *f = frame_at(path);
    said(0);
    BnPixmap p = shot(f->x + from, f->y, f->w - from, f->h);
    int n = 0;
    for (int i = 0; i < p.w * p.h; i++) n += !near_color(p.bits[i] & 0xffffff, ground, 0x40);
    if (!near_color(p.bits[0] & 0xffffff, ground, 2)) n = -1;
    free(p.bits);
    return n;
}

/* An app with a ground of its own, whatever the system says: labels and switches can still be seen. */
static void check_grounds(void) {
    enum { LABEL = 18 }; /* where it begins, beside the box */
    BnView *page = view_at("ticks");
    while ((page->look.bg & 0xff) != 0xff) page = page->parent;
    uint32_t was = page->look.bg;
    int label = seen("ticks/tick", LABEL, 0xffffff), off = seen("ticks/off", 0, 0xffffff);
    check("a label and a switch on a light page", label > 0 && off > 0, "%d and %d dots", label, off);
    set_dark(TRUE);
    int now = seen("ticks/tick", LABEL, 0xffffff), off_now = seen("ticks/off", 0, 0xffffff);
    check("the same page in dark mode", now == label && off_now == off, "%d and %d dots, not %d and %d", now, off_now, label, off);
    set_dark(FALSE);
    page->look.bg = 0x202020ff;
    bn_dirty();
    now = seen("ticks/tick", LABEL, 0x202020);
    off_now = seen("ticks/off", 0, 0x202020);
    check("a dark page in light mode", now > label / 2 && off_now > off / 2, "%d and %d dots", now, off_now);
    page->look.bg = was;
    bn_dirty();
    said(ANY);
}

/* The surroundings an app can adapt to. Puts everything back. */
static void check_settings(void) {
    said(ANY);
    set_dark(TRUE);
    const char *s = said(ONLY(BN_EV_ENV));
    const char *flags = strrchr(s, ':');
    check("dark mode is told", flags && atoi(flags + 1) & 1, "%s", s);
    set_dark(FALSE);
    s = said(ONLY(BN_EV_ENV));
    flags = strrchr(s, ':');
    check("and its end", flags && !(atoi(flags + 1) & 1), "%s", s);
    BOOL moves = TRUE;
    if (SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &moves, 0) && moves && SystemParametersInfoW(SPI_SETCLIENTAREAANIMATION, 0, NULL, 0)) {
        SendMessageW(bn_host.window, WM_SETTINGCHANGE, SPI_SETCLIENTAREAANIMATION, 0);
        s = said(ONLY(BN_EV_ENV));
        flags = strrchr(s, ':');
        check("less motion is told", flags && atoi(flags + 1) & 2, "%s", s);
        SystemParametersInfoW(SPI_SETCLIENTAREAANIMATION, 0, (void *)(INT_PTR)1, 0);
        SendMessageW(bn_host.window, WM_SETTINGCHANGE, SPI_SETCLIENTAREAANIMATION, 0);
        said(ANY);
    }
    HIGHCONTRASTW c;
    memset(&c, 0, sizeof c);
    c.cbSize = sizeof c;
    if (SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof c, &c, 0) && !(c.dwFlags & HCF_HIGHCONTRASTON)) {
        c.dwFlags |= HCF_HIGHCONTRASTON;
        if (SystemParametersInfoW(SPI_SETHIGHCONTRAST, sizeof c, &c, 0) && SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof c, &c, 0) && c.dwFlags & HCF_HIGHCONTRASTON) {
            SendMessageW(bn_host.window, WM_SETTINGCHANGE, SPI_SETHIGHCONTRAST, 0);
            s = said(ONLY(BN_EV_ENV));
            flags = strrchr(s, ':');
            check("high contrast is told", flags && atoi(flags + 1) & 4, "%s", s);
            c.dwFlags &= ~(DWORD)HCF_HIGHCONTRASTON;
            SystemParametersInfoW(SPI_SETHIGHCONTRAST, sizeof c, &c, 0);
            SendMessageW(bn_host.window, WM_SETTINGCHANGE, SPI_SETHIGHCONTRAST, 0);
            said(ANY);
        } else {
            printf("skip  high contrast cannot be turned on here\n");
        }
    }
    RECT r;
    GetWindowRect(bn_host.window, &r);
    SetWindowPos(bn_host.window, NULL, 0, 0, r.right - r.left - 40, r.bottom - r.top - 30, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    char want[80];
    snprintf(want, sizeof want, "env window=%g,%g,%g:", (bn_host.width) / bn_host.scale, (bn_host.height) / bn_host.scale, bn_host.scale);
    s = said(ONLY(BN_EV_ENV));
    check("a new size is told", strncmp(s, want, strlen(want)) == 0, "%s", s);
    PostMessageW(bn_host.window, WM_CLOSE, 0, 0);
    same("closing is left to the app", said(ONLY(BN_EV_CLOSE)), "close #0");
    check("so the window is still there", IsWindow(bn_host.window), "it is gone");
}
