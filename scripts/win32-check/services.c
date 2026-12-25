/* Checks what the package `system` does on Windows, by itself: `services.exe FOLDER [PAGE]` plays an app, asks as
 * system/wire.blood would, looks at what Windows has of it, and acts as the user. FOLDER is for the files it makes. It
 * writes into the registry of the user who runs it, below names of its own, and takes that back.
 * Runs on Windows as well as under Wine. */
#include "native_host.h"
#include "../../system/host/windows_host.h"
#include <math.h>
#include <shellapi.h>
#include <shlobj.h>
#include <stdarg.h>
#include <stdio.h>

static int passed, broken;
static WCHAR folder[MAX_PATH], self[MAX_PATH];
#define ID "org.blood.ServicesCheck"
#define WIDE_ID L"org.blood.ServicesCheck"

static void check(const char *name, BOOL ok, const char *more, ...) {
    if (ok) { passed++; printf("ok    %s\n", name); fflush(stdout); return; }
    va_list a;
    broken++;
    printf("FAIL  %s\n        ", name);
    va_start(a, more);
    vprintf(more, a);
    va_end(a);
    printf("\n");
    fflush(stdout);
}
static void skip(const char *why) { printf("skip  %s\n", why); fflush(stdout); }

/* --- The app --- */

typedef struct Post { struct Post *next; uint8_t kind; char *tag; uint8_t *bytes; size_t len; } Post;
static Post *posts, **posts_end = &posts;
static char facts[4000]; /* the last value of each, as " name=value" */
static uint8_t events[256]; /* how many of each kind */

static void hear_events(size_t n) {
    uint8_t *e = alloc(n + 1);
    bn_read(e, n);
    events[e[0]]++;
    if (e[0] == BN_EV_FACTS) {
        char *at = (char *)e + BN_EVENT_HEAD;
        for (char *name = strtok(at, "\x1f"); name; name = strtok(NULL, "\x1f")) {
            char *value = strtok(NULL, "\x1f");
            size_t len = strlen(facts);
            snprintf(facts + len, sizeof facts - len, " %s=%s", name, value ? value : "");
        }
    }
    free(e);
}

static BOOL thinking; /* the app has not yet done what the last post is about */

/* Lets it all go on for `ms`, as the loop of an app does. */
static void go_on(double ms) {
    double until = bn_now() + ms;
    do {
        size_t n = bn_window() ? bn_next(5) : 0;
        if (!bn_window()) Sleep(5);
        if (n) hear_events(n);
        while ((n = bn_posted()) > 0) {
            uint8_t *b = alloc(n);
            bn_read_post(b, n);
            In in = {b + 4 + 6, b + n};
            Post *p = alloc(sizeof *p);
            p->kind = in_u8(&in);
            p->tag = in_text(&in);
            p->len = (size_t)(in.end - in.at);
            p->bytes = alloc(p->len);
            memcpy(p->bytes, in.at, p->len);
            *posts_end = p;
            posts_end = &p->next;
            free(b);
        }
        if (!thinking) bn_sys_settled(0);
    } while (bn_now() < until);
}

static void forget_posts(void) {
    while (posts) {
        Post *p = posts;
        posts = p->next;
        free(p->tag), free(p->bytes), free(p);
    }
    posts_end = &posts;
}

/* The first answer of a kind and tag, or 0 for any kind. The answer stays until forget_posts. */
static BOOL answer(uint8_t kind, const char *tag, double ms, In *out, uint8_t *is) {
    double until = bn_now() + ms;
    for (;;) {
        for (Post *p = posts; p; p = p->next) {
            if ((kind && p->kind != kind) || strcmp(p->tag, tag) != 0) continue;
            if (out) *out = (In){p->bytes, p->bytes + p->len};
            if (is) *is = p->kind;
            return TRUE;
        }
        if (bn_now() > until) return FALSE;
        go_on(10);
    }
}

/* What an answer says, in words. */
static const char *said(const char *tag, double ms) {
    static char out[3000];
    In in;
    uint8_t kind = 0;
    out[0] = 0;
    if (!answer(0, tag, ms, &in, &kind)) return "nothing";
    if (kind == BN_TELL_DONE) return "done";
    if (kind == BN_TELL_FAILED) {
        uint8_t why = in_u8(&in);
        char *text = in_text(&in);
        snprintf(out, sizeof out, "failed %d: %s", why, text);
        free(text);
    } else if (kind == BN_TELL_FILES) {
        WCHAR **all = in_wides(&in);
        strcpy(out, "files");
        for (WCHAR **p = all; *p; p++) {
            char *s = narrow(*p);
            snprintf(out + strlen(out), sizeof out - strlen(out), " <%s>", s);
            free(s);
        }
        free_wides(all);
    } else snprintf(out, sizeof out, "%d", kind);
    return out;
}

static Out ask(uint8_t kind, const char *tag) { forget_posts(); return event(kind, tag); }
static void send(Out *o) { bn_sys_ask(o->p, o->len); free(o->p); }
static const char *asked(Out *o, const char *tag) { send(o); return said(tag, 5000); }
static BOOL is_done(const char *s) { return strcmp(s, "done") == 0; }

static void out_words(Out *o, int n, ...) {
    va_list a;
    va_start(a, n);
    out_u32(o, (uint32_t)n);
    for (int i = 0; i < n; i++) out_text(o, va_arg(a, const char *));
    va_end(a);
}
static void out_number(Out *o, double x) { out_u8(o, !isnan(x)); if (!isnan(x)) out_f64(o, x); }

static void put(const void *op, size_t n) {
    uint8_t *b = alloc(n + 5);
    uint32_t version = BN_WIRE_VERSION;
    memcpy(b, &version, 4);
    if (n) memcpy(b + 4, op, n);
    b[n + 4] = BN_OP_END;
    bn_apply(b, n + 5);
    free(b);
}

/* --- The user --- */

typedef struct { const WCHAR *class_name, *title; HWND found; } Search;
static BOOL CALLBACK each_window(HWND w, LPARAM arg) {
    Search *s = (Search *)arg;
    WCHAR name[100], title[200];
    DWORD process;
    GetWindowThreadProcessId(w, &process);
    GetClassNameW(w, name, ARRAYSIZE(name));
    GetWindowTextW(w, title, ARRAYSIZE(title));
    if (process != GetCurrentProcessId() || !IsWindowVisible(w) || (s->class_name && wcscmp(name, s->class_name)) || (s->title && wcscmp(title, s->title))) return TRUE;
    s->found = w;
    return FALSE;
}
static HWND window_like(const WCHAR *class_name, const WCHAR *title, double ms) {
    double until = bn_now() + ms;
    Search s = {class_name, title, NULL};
    while (!s.found && bn_now() < until) {
        EnumWindows(each_window, (LPARAM)&s);
        if (!s.found) go_on(20);
    }
    return s.found;
}
static void press(WORD key, BOOL up) {
    INPUT i = {.type = INPUT_KEYBOARD};
    i.ki.wVk = key;
    i.ki.wScan = (WORD)MapVirtualKeyW(key, MAPVK_VK_TO_VSC);
    i.ki.dwFlags = up ? KEYEVENTF_KEYUP : 0;
    SendInput(1, &i, sizeof i);
}
static void type(WORD key) { press(key, FALSE); press(key, TRUE); go_on(150); }

static WCHAR *in_folder(const WCHAR *name) { return joined(folder, L"\\", name, NULL); }
static void make_file(const WCHAR *path, const char *text) {
    DWORD n;
    HANDLE f = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    WriteFile(f, text, (DWORD)strlen(text), &n, NULL);
    CloseHandle(f);
}

/* --- Displays and the window --- */

typedef struct { uint8_t mode; double w, h, x, y; uint8_t minimized, visible, focused, placed; double at[4]; } Window;
static Window last_window(void) {
    Window w = {0};
    for (Post *p = posts; p; p = p->next) {
        if (p->kind != BN_TELL_WINDOW) continue;
        In in = {p->bytes, p->bytes + p->len};
        w.mode = in_u8(&in), w.w = in_f64(&in), w.h = in_f64(&in);
        w.x = in_u8(&in) ? in_f64(&in) : NAN, w.y = in_u8(&in) ? in_f64(&in) : NAN;
        w.minimized = in_u8(&in), w.visible = in_u8(&in), w.focused = in_u8(&in), w.placed = in_u8(&in);
        for (int i = 0; i < 4 && w.placed; i++) w.at[i] = in_f64(&in);
    }
    return w;
}
static const char *words(Window w) {
    static char s[300];
    snprintf(s, sizeof s, "mode %d, %g by %g at %g %g, minimized %d, visible %d, focused %d, on the screen %g %g %g %g", w.mode, w.w, w.h, w.x, w.y, w.minimized, w.visible, w.focused, w.at[0], w.at[1], w.at[2], w.at[3]);
    return s;
}
static BOOL near_to(double a, double b) { return fabs(a - b) <= 1; }

static Window change(uint8_t what, void (*rest)(Out *)) {
    Out o = ask(BN_ASK_WINDOW_CHANGE, "w");
    out_u8(&o, what);
    if (rest) rest(&o);
    const char *s = asked(&o, "w");
    if (!is_done(s)) check("a change of the window is done", FALSE, "%s", s);
    go_on(700);
    return last_window();
}
static void mode_large(Out *o) { out_u8(o, 1); }
static void mode_usual(Out *o) { out_u8(o, 0); }
static void mode_full(Out *o) { out_u8(o, 2); }
static void some_bounds(Out *o) { out_number(o, 140), out_number(o, 90), out_number(o, 420), out_number(o, 330), out_u8(o, 0); }
static void only_width(Out *o) { out_number(o, NAN), out_number(o, NAN), out_number(o, 500), out_number(o, NAN), out_u8(o, 0); }
static void a_placement(Out *o) { out_u8(o, 1), out_f64(o, 380), out_f64(o, 280), out_number(o, 60), out_number(o, 70); }
static void this_display(Out *o) { out_text(o, ""); }

static void page_window(void) {
    uint8_t *b = alloc(20000);
    size_t n = bn_sys_displays(b, 20000);
    In in = {b, b + n};
    uint32_t count = in_u32(&in);
    char *id = in_text(&in), *name = in_text(&in);
    double r[8];
    for (int i = 0; i < 8; i++) r[i] = in_f64(&in);
    check("there is a display, and it is the main one", count >= 1 && *id && r[0] == 0 && r[1] == 0 && r[2] > 100 && r[6] <= r[2] && in_u8(&in) == 1, "%u, %g %g %g %g", count, r[0], r[1], r[2], r[3]);
    double scale = in_f64(&in);
    check("in points", fabs(r[2] * scale - GetSystemMetrics(SM_CXSCREEN)) < 1, "%g by %g", r[2], scale);
    free(id), free(name), free(b);

    go_on(700);
    HWND w = bn_window();
    Window now = last_window();
    check("the window is where it was wanted", near_to(now.x, 100) && near_to(now.y, 120) && near_to(now.at[0], 100) && near_to(now.at[1], 120) && now.visible && now.mode == 0, "%s", words(now));
    check("and has the size of bn_open", near_to(now.w, 400) && near_to(now.h, 300), "%s", words(now));
    double kept[5];
    bn_sys_window(kept, 5);
    check("bn_sys_window says the same", near_to(kept[0], 400) && near_to(kept[1], 300) && kept[2] == 0 && near_to(kept[3], 100), "%g %g %g %g %g", kept[0], kept[1], kept[2], kept[3], kept[4]);

    now = change(3, some_bounds);
    RECT client;
    GetClientRect(w, &client);
    check("it goes where it is sent", near_to(now.x, 140) && near_to(now.y, 90) && near_to(now.w, 420) && near_to(now.h, 330) && near_to(client.right, 420 * scale), "%s, inside %ld", words(now), client.right);
    now = change(3, only_width);
    check("what is not given stays", near_to(now.x, 140) && near_to(now.w, 500) && near_to(now.h, 330), "%s", words(now));
    now = change(0, mode_large);
    check("it gets large", now.mode == 1 && IsZoomed(w) && near_to(now.w, 500) && near_to(now.x, 140) && now.at[2] > 520, "%s", words(now));
    now = change(3, some_bounds);
    check("a place takes it out of that", now.mode == 0 && !IsZoomed(w) && near_to(now.w, 420) && near_to(now.x, 140), "%s", words(now));
    change(3, only_width);
    change(0, mode_large);
    now = change(5, this_display);
    check("and so does the middle", now.mode == 0 && !IsZoomed(w) && near_to(now.at[0] + now.at[2] / 2, r[4] + r[6] / 2), "%s", words(now));
    change(3, some_bounds);
    change(3, only_width);
    now = change(0, mode_large);
    now = change(1, NULL);
    check("is put away", now.minimized && !now.visible && now.mode == 1 && IsIconic(w), "%s", words(now));
    now = change(2, NULL);
    check("and comes back as it was", !now.minimized && now.visible && now.mode == 1 && IsZoomed(w), "%s", words(now));
    now = change(0, mode_full);
    check("it fills the screen", now.mode == 2 && near_to(now.at[2], r[2]) && near_to(now.at[3], r[3]) && near_to(now.w, 500), "%s", words(now));
    now = change(0, mode_usual);
    check("and is as usual again", now.mode == 0 && near_to(now.w, 500) && near_to(now.h, 330) && near_to(now.x, 140) && near_to(now.y, 90), "%s", words(now));
    now = change(4, a_placement);
    check("a placement gives it both", now.mode == 1 && near_to(now.w, 380) && near_to(now.x, 60) && near_to(now.y, 70), "%s", words(now));
    now = change(0, mode_usual);
    check("which shows in the usual mode", now.mode == 0 && near_to(now.at[0], 60) && near_to(now.at[1], 70) && near_to(now.w, 380) && near_to(now.h, 280), "%s", words(now));
    now = change(5, this_display);
    check("it stands in the middle", near_to(now.at[0] + now.at[2] / 2, r[4] + r[6] / 2) && near_to(now.at[1] + now.at[3] / 2, r[5] + r[7] / 2), "%s", words(now));

    facts[0] = 0;
    Out o = ask(BN_ASK_WINDOW, "w");
    out_u8(&o, 0);
    const char *s = asked(&o, "w");
    go_on(500);
    now = last_window();
    check("the window can go away while the app runs on", is_done(s) && !IsWindowVisible(w) && !now.visible && strstr(facts, " background=1"), "%s, %s,%s", s, words(now), facts);
    /* Nothing is to be done, so the app sleeps. */
    FILETIME a, k0, u0, k1, u1;
    put(NULL, 0);
    bn_want_frame();
    go_on(300);
    GetProcessTimes(GetCurrentProcess(), &a, &a, &k0, &u0);
    for (int i = 0; i < 5; i++) { size_t got = bn_next(200); if (got) hear_events(got); }
    GetProcessTimes(GetCurrentProcess(), &a, &a, &k1, &u1);
    double used = ((double)(k1.dwLowDateTime - k0.dwLowDateTime) + (u1.dwLowDateTime - u0.dwLowDateTime)) / 10000;
    check("and rests", used < 300, "it worked for %g ms in a second", used);
    o = ask(BN_ASK_WINDOW, "w");
    out_u8(&o, 1);
    s = asked(&o, "w");
    go_on(500);
    now = last_window();
    check("and comes back to its place", is_done(s) && IsWindowVisible(w) && now.visible && near_to(now.w, 380) && strstr(facts, " background=0"), "%s, %s", s, words(now));
    now = change(0, mode_large);
    bn_show_window(FALSE);
    go_on(300);
    now = change(0, mode_usual);
    check("a mode that it gets while it is away stays away", !IsWindowVisible(w) && now.mode == 0, "%s", words(now));
    bn_show_window(TRUE);
    go_on(500);
    now = last_window();
    check("until it shows", IsWindowVisible(w) && !IsZoomed(w) && near_to(now.w, 380), "%s", words(now));

    o = ask(BN_ASK_BADGE, "b"), out_u32(&o, 120);
    const char *badge = asked(&o, "b");
    check("a number on the icon", is_done(badge) || strstr(badge, "failed 1"), "%s", badge);
    o = ask(BN_ASK_PROGRESS, "p"), out_u8(&o, 1), out_u8(&o, 1), out_f64(&o, 0.4);
    const char *progress = asked(&o, "p");
    check("how far it is", is_done(progress) || strstr(progress, "failed 1"), "%s", progress);
    o = ask(BN_ASK_ATTENTION, "a"), out_u8(&o, 1), out_u8(&o, 0);
    check("asking for attention", is_done(asked(&o, "a")), "%s", said("a", 0));
}

/* --- The clipboard --- */

static uint8_t *in_clipboard(const WCHAR *name, UINT format, size_t *len) {
    HGLOBAL h;
    uint8_t *own = NULL;
    if (name) format = RegisterClipboardFormatW(name);
    if (!OpenClipboard(NULL)) return NULL;
    if ((h = GetClipboardData(format)) != NULL) {
        *len = GlobalSize(h);
        own = alloc(*len + 2);
        memcpy(own, GlobalLock(h), *len);
        GlobalUnlock(h);
    }
    CloseClipboard();
    return own;
}

/* A PNG file of 2 by 2 dots. */
static const uint8_t *png_file(size_t *len) {
    static uint8_t *made;
    static size_t size;
    if (!made) {
        BYTE bmp[54 + 16] = {'B', 'M', 70, 0, 0, 0, 0, 0, 0, 0, 54, 0, 0, 0, 40, 0, 0, 0, 2, 0, 0, 0, 2, 0, 0, 0, 1, 0, 24, 0};
        const BYTE dots[16] = {255, 0, 0, 255, 255, 255, 0, 0, 0, 0, 255, 0, 255, 0, 0, 0}; /* blue white, red green */
        memcpy(bmp + 54, dots, 16);
        made = png_of(bmp, sizeof bmp, &size);
    }
    *len = size;
    return made;
}

/* What the user copied stays where the app has nothing to put in its place. */
static BOOL text_stays(const char *said_so) {
    size_t len = 0;
    WCHAR *t = (WCHAR *)(void *)in_clipboard(NULL, CF_UNICODETEXT, &len);
    BOOL ok = strstr(said_so, "failed 3") && t && wcscmp(t, L"mine") == 0;
    free(t);
    return ok;
}

static void page_hard_clipboard(void) {
    Out o = ask(BN_ASK_COPY, "c");
    out_text(&o, "mine"), out_u8(&o, 0);
    asked(&o, "c");
    o = ask(BN_ASK_COPY_IMAGE, "i"), out_bytes(&o, "no picture", 10);
    const char *s = asked(&o, "i");
    check("what is no picture leaves the clipboard alone", text_stays(s), "%s", s);
    o = ask(BN_ASK_COPY_FILES, "f"), out_words(&o, 0);
    s = asked(&o, "f");
    check("and so do no files", text_stays(s), "%s", s);
    o = ask(BN_ASK_COPY_FILES, "f"), out_words(&o, 2, "C:\\a.txt", "\\\\?\\C:\\a.txt.");
    s = asked(&o, "f");
    check("and a file that Explorer would take for another", text_stays(s), "%s", s);

    /* 9 bytes: no whole number of letters, and no end. */
    HGLOBAL g = GlobalAlloc(GMEM_FIXED, 9);
    memcpy((void *)g, "a\0b\0c\0d\0e", 9);
    if (OpenClipboard(helper)) { EmptyClipboard(); SetClipboardData(CF_UNICODETEXT, g); CloseClipboard(); }
    In in;
    o = ask(BN_ASK_PASTE, "p"), send(&o);
    char *t = answer(BN_TELL_TEXT, "p", 2000, &in, NULL) && in_u8(&in) ? in_text(&in) : copy_text("nothing");
    check("a text that another program cut off is read to its end", strncmp(t, "abcd", 4) == 0, "%s", t);
    free(t);

    enum { MANY = 6000000 };
    char *big = alloc(MANY + 1);
    for (int i = 0; i < MANY; i++) big[i] = i % 100 == 99 ? '\n' : (char)('a' + i % 26);
    o = ask(BN_ASK_COPY, "c"), out_text(&o, big), out_u8(&o, 1), out_text(&o, big);
    s = asked(&o, "c");
    o = ask(BN_ASK_PASTE, "p"), send(&o);
    BOOL got = answer(BN_TELL_TEXT, "p", 5000, &in, NULL) && in_u8(&in);
    t = got ? in_text(&in) : copy_text("");
    char *h = got && in_u8(&in) ? in_text(&in) : copy_text("");
    check("millions of letters come back as they were", is_done(s) && strcmp(t, big) == 0 && strcmp(h, big) == 0, "%s, %zu and %zu", s, strlen(t), strlen(h));
    free(big), free(t), free(h);
}

/* As another program leaves it, in formats of these names alone. */
static void leave(int n, const WCHAR *const *names, const void *const *bytes, const size_t *lens) {
    if (!OpenClipboard(helper)) return;
    EmptyClipboard();
    for (int i = 0; i < n; i++) {
        HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE, lens[i]);
        memcpy(GlobalLock(g), bytes[i], lens[i]);
        GlobalUnlock(g);
        SetClipboardData(RegisterClipboardFormatW(names[i]), g);
    }
    CloseClipboard();
}

/* Whether pasting data of this kind gives these bytes. */
static BOOL pastes(const char *kind, const void *want, size_t len) {
    Out o = ask(BN_ASK_PASTE_DATA, "p");
    In in;
    out_text(&o, kind), send(&o);
    if (!answer(BN_TELL_DATA, "p", 2000, &in, NULL)) { printf("        %s: %s\n", kind, said("p", 0)); return FALSE; }
    char *is = in_text(&in);
    BOOL there = in_u8(&in);
    size_t n = 0;
    const uint8_t *bytes = there ? in_part(&in, &n) : NULL;
    BOOL ok = strcmp(is, kind) == 0 && (want ? there && n == len && memcmp(bytes, want, len) == 0 : !there);
    if (!ok) printf("        %s: %s, %zu bytes\n", kind, there ? "there" : "not there", n);
    free(is);
    return ok;
}

static BOOL has_picture(void) {
    Out o = ask(BN_ASK_HAS_IMAGE, "h");
    In in;
    send(&o);
    return answer(BN_TELL_HAS, "h", 2000, &in, NULL) && in_u8(&in) == 1;
}

/* Data of any kind, and pictures in the formats of other programs. */
static void page_data(void) {
    static const uint8_t cards[3] = {0, 1, 255};
    Out o = ask(BN_ASK_COPY_DATA, "d");
    out_u32(&o, 3);
    out_text(&o, "application/x-cards"), out_bytes(&o, cards, sizeof cards);
    out_text(&o, "text/plain"), out_bytes(&o, "a\ncard \xc3\xbc", 9);
    out_text(&o, "text/html"), out_bytes(&o, "<b>card</b>", 11);
    const char *s = asked(&o, "d");
    size_t len = 0;
    uint8_t *own = in_clipboard(L"application/x-cards", 0, &len);
    BOOL there = own && len >= sizeof cards && memcmp(own, cards, sizeof cards) == 0;
    free(own);
    WCHAR *text = (WCHAR *)(void *)in_clipboard(NULL, CF_UNICODETEXT, &len);
    check("data of any kind goes to the clipboard, a text as text", is_done(s) && there && text && wcscmp(text, L"a\r\ncard \xfc") == 0, "%s", s);
    free(text);
    check("and comes back, each kind", pastes("application/x-cards", cards, sizeof cards) && pastes("text/plain", "a\ncard \xc3\xbc", 9) && pastes("text/html", "<b>card</b>", 11), "it does not");
    check("a kind that is not there is none", pastes("application/x-other", NULL, 0), "it is");

    static const uint8_t jpeg[] = {0xff, 0xd8, 0xff, 0xe0, 1, 2, 3, 4}, gif[] = "GIF89a..", webp[] = "RIFF....WEBP....", junk[] = "no picture at all";
    static const struct { const WCHAR *format; const uint8_t *bytes; size_t len; } pictures[] = {
        {L"image/png", (const uint8_t *)"\x89PNG\r\n\x1a\n....", 12}, {L"JPEG", jpeg, sizeof jpeg}, {L"JFIF", jpeg, sizeof jpeg}, {L"image/jpeg", jpeg, sizeof jpeg},
        {L"image/gif", gif, sizeof gif - 1}, {L"image/webp", webp, sizeof webp - 1}};
    for (size_t i = 0; i < ARRAYSIZE(pictures); i++) {
        /* Before it one that says it is a picture and is none. */
        const WCHAR *names[2] = {L"PNG", pictures[i].format};
        const void *bytes[2] = {junk, pictures[i].bytes};
        const size_t lens[2] = {sizeof junk, pictures[i].len};
        int first = i ? 0 : 1;
        leave(2 - first, names + first, bytes + first, lens + first);
        BOOL has = has_picture();
        In in;
        o = ask(BN_ASK_PASTE_IMAGE, "j"), send(&o);
        size_t back = 0;
        const uint8_t *got = answer(BN_TELL_IMAGE, "j", 2000, &in, NULL) && in_u8(&in) ? in_part(&in, &back) : NULL;
        char name[100];
        snprintf(name, sizeof name, "a picture that lies there as %ls alone is pasted", pictures[i].format);
        check(name, has && got && back == pictures[i].len && memcmp(got, pictures[i].bytes, back) == 0, "has %d, %zu bytes", has, back);
    }
}

static void page_clipboard(void) {
    page_hard_clipboard();
    page_data();
    size_t len = 0;
    Out o = ask(BN_ASK_COPY, "c");
    out_text(&o, "a\nb \xc3\xbc"), out_u8(&o, 1), out_text(&o, "<b>\xc3\xbc</b>");
    const char *s = asked(&o, "c");
    uint8_t *raw = in_clipboard(L"HTML Format", 0, &len);
    WCHAR *text = (WCHAR *)(void *)in_clipboard(NULL, CF_UNICODETEXT, &len);
    check("a text comes to the clipboard with both ends of a line", is_done(s) && text && wcscmp(text, L"a\r\nb \xfc") == 0, "%s", s);
    unsigned from = 0, to = 0, page = 0, end = 0;
    if (raw) sscanf((char *)raw, "Version:0.9\r\nStartHTML:%u\r\nEndHTML:%u\r\nStartFragment:%u\r\nEndFragment:%u", &page, &end, &from, &to);
    check("and its HTML with the places in it", raw && to - from == 9 && memcmp(raw + from, "<b>\xc3\xbc</b>", 9) == 0 && raw[page] == '<' && end == strlen((char *)raw), "%u %u %u %u", page, end, from, to);
    free(raw), free(text);
    o = ask(BN_ASK_PASTE, "p"), send(&o);
    In in;
    BOOL got = answer(BN_TELL_TEXT, "p", 2000, &in, NULL) && in_u8(&in) == 1;
    char *t = got ? in_text(&in) : copy_text(""), *h = got && in_u8(&in) ? in_text(&in) : copy_text("");
    check("both come back as they were", strcmp(t, "a\nb \xc3\xbc") == 0 && strcmp(h, "<b>\xc3\xbc</b>") == 0, "<%s> <%s>", t, h);
    free(t), free(h);
    o = ask(BN_ASK_HAS_TEXT, "h"), send(&o);
    check("it says that there is a text", answer(BN_TELL_HAS, "h", 2000, &in, NULL) && in_u8(&in) == 1, "it does not");

    const uint8_t *file = png_file(&len);
    o = ask(BN_ASK_COPY_IMAGE, "i"), out_bytes(&o, file, len);
    s = asked(&o, "i");
    size_t dib_len = 0;
    uint8_t *dib = in_clipboard(NULL, CF_DIBV5, &dib_len);
    BITMAPV5HEADER head = {0};
    if (dib && dib_len >= sizeof head) memcpy(&head, dib, sizeof head);
    check("a picture is there for other programs", is_done(s) && head.bV5Width == 2 && head.bV5Height == 2 && dib_len >= sizeof head + 16 && dib[sizeof head] == 255 && dib[sizeof head + 1] == 0 && dib[sizeof head + 3] == 255, "%s, %ld by %ld", s, head.bV5Width, head.bV5Height);
    free(dib);
    o = ask(BN_ASK_PASTE_IMAGE, "j"), send(&o);
    size_t back = 0;
    const uint8_t *bytes = answer(BN_TELL_IMAGE, "j", 2000, &in, NULL) && in_u8(&in) ? in_part(&in, &back) : NULL;
    check("and comes back as the same file", bytes && back >= len && memcmp(bytes, file, len) == 0, "%zu bytes of %zu", back, len);
    /* As a program would leave it that knows nothing of PNG. */
    BYTE old[40 + 4 * 4 * 2] = {40, 0, 0, 0, 4, 0, 0, 0, 2, 0, 0, 0, 1, 0, 32, 0};
    for (int i = 0; i < 8; i++) old[40 + i * 4 + 2] = 200;
    HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE, sizeof old);
    memcpy(GlobalLock(g), old, sizeof old);
    GlobalUnlock(g);
    if (OpenClipboard(helper)) { EmptyClipboard(); SetClipboardData(CF_DIB, g); CloseClipboard(); }
    o = ask(BN_ASK_PASTE_IMAGE, "k"), send(&o);
    bytes = answer(BN_TELL_IMAGE, "k", 2000, &in, NULL) && in_u8(&in) ? in_part(&in, &back) : NULL;
    Picture p = {0};
    BOOL read = bytes && picture_of(NULL, bytes, back, 0, FALSE, &p);
    check("one from an old program becomes a PNG file", read && p.w == 4 && p.h == 2 && p.bits[2] == 200 && memcmp(bytes, "\x89PNG", 4) == 0, "%d by %d", p.w, p.h);
    free(p.bits);
    o = ask(BN_ASK_COPY_IMAGE, "i"), out_bytes(&o, "no picture", 10);
    s = asked(&o, "i");
    check("what is no picture is refused", strstr(s, "failed 3") != NULL, "%s", s);

    WCHAR *a = in_folder(L"a b.txt"), *b = in_folder(L"\xfc.txt");
    make_file(a, "a"), make_file(b, "b");
    char *na = narrow(a), *nb = narrow(b), want[2 * MAX_PATH];
    o = ask(BN_ASK_COPY_FILES, "f"), out_words(&o, 2, na, nb);
    s = asked(&o, "f");
    check("files are copied", is_done(s), "%s", s);
    o = ask(BN_ASK_PASTE_FILES, "g");
    s = asked(&o, "g");
    snprintf(want, sizeof want, "files <%s> <%s>", na, nb);
    check("and come back", strcmp(s, want) == 0, "%s, not %s", s, want);
    o = ask(BN_ASK_PASTE, "p"), send(&o);
    check("there is no text then", answer(BN_TELL_TEXT, "p", 2000, &in, NULL) && in_u8(&in) == 0, "there is");
    free(a), free(b), free(na), free(nb);
}

/* --- Links, files and login --- */

static BOOL value_is(const WCHAR *key, const WCHAR *name, const WCHAR *want) {
    WCHAR *s = registry_text(key, name);
    BOOL ok = want ? s && _wcsicmp(s, want) == 0 : !s;
    if (!ok) printf("        %ls has %ls\n", key, s ? s : L"nothing");
    free(s);
    return ok;
}

static DWORD start_again(const WCHAR *args, const WCHAR *in) {
    WCHAR *line = joined(L"\"", self, L"\" ", args, NULL);
    STARTUPINFOW si = {.cb = sizeof si};
    PROCESS_INFORMATION pi;
    DWORD code = 99;
    if (!CreateProcessW(self, line, NULL, NULL, FALSE, 0, NULL, in, &si, &pi)) { free(line); return 98; }
    for (int i = 0; i < 1000 && WaitForSingleObject(pi.hProcess, 0) == WAIT_TIMEOUT; i++) go_on(20);
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess), CloseHandle(pi.hThread);
    free(line);
    return code;
}

static void page_links(void) {
    WCHAR *command = joined(L"\"", self, L"\" \"%1\"", NULL), *alone = joined(L"\"", self, L"\"", NULL);
    set_registry_text(L"Software\\Classes\\bloodtaken\\shell\\open\\command", NULL, L"\"C:\\windows\\system32\\cmd.exe\" \"%1\"");
    set_registry_text(L"Software\\Classes\\bloodgone\\shell\\open\\command", NULL, L"\"C:\\is\\not\\there.exe\" \"%1\"");
    Out o = ask(41, "links");
    out_words(&o, 2, "bloodcheck", "bloodgone");
    out_u32(&o, 2);
    out_text(&o, "Check"), out_words(&o, 2, "bcheck", "bcheck2"), out_u8(&o, 0);
    out_text(&o, "Folders"), out_words(&o, 0), out_u8(&o, 1);
    const char *s = asked(&o, "links");
    check("schemes are written down", is_done(s) && value_is(L"Software\\Classes\\bloodcheck\\shell\\open\\command", NULL, command) && value_is(L"Software\\Classes\\bloodcheck", L"URL Protocol", L"") && value_is(L"Software\\Classes\\bloodgone\\shell\\open\\command", NULL, command), "%s", s);
    check("and kinds of files", value_is(L"Software\\Classes\\" WIDE_ID L".1\\shell\\open\\command", NULL, command) && value_is(L"Software\\Classes\\.bcheck\\OpenWithProgids", WIDE_ID L".1", L"") && value_is(L"Software\\Classes\\.bcheck2\\OpenWithProgids", WIDE_ID L".1", L""), "they are not");
    check("and folders", value_is(L"Software\\Classes\\Directory\\shell\\" WIDE_ID L"\\command", NULL, command), "they are not");

    /* A link with a quote in it makes arguments of what follows it. */
    DWORD code = start_again(L"\"bloodcheck:x\" \"--nsh-unregister\"", folder);
    check("a link with a quote in it does not take the app out of the registry", code == 0 && value_is(L"Software\\Classes\\bloodcheck", L"BloodApp", WIDE_ID), "it ended with %lu", code);

    /* Another app, written down without quotes around a path with spaces, or without a command at all. */
    WCHAR *dir = in_folder(L"Other Apps"), *other = joined(dir, L"\\an app.exe", NULL), *unquoted = joined(other, L" \"%1\"", NULL);
    CreateDirectoryW(dir, NULL);
    make_file(other, "x");
    set_registry_text(L"Software\\Classes\\bloodspaces\\shell\\open\\command", NULL, unquoted);
    set_registry_text(L"Software\\Classes\\blooddelegate\\shell\\open\\command", L"DelegateExecute", L"{00000000-0000-0000-0000-000000000001}");
    static const char *const theirs[] = {"bloodspaces", "blooddelegate"};
    for (int i = 0; i < 2; i++) {
        WCHAR *scheme = wide(theirs[i]), *key = joined(L"Software\\Classes\\", scheme, NULL);
        o = ask(41, "links"), out_words(&o, 3, "bloodcheck", "bloodgone", theirs[i]), out_u32(&o, 2);
        out_text(&o, "Check"), out_words(&o, 2, "bcheck", "bcheck2"), out_u8(&o, 0);
        out_text(&o, "Folders"), out_words(&o, 0), out_u8(&o, 1);
        s = asked(&o, "links");
        char name[100];
        snprintf(name, sizeof name, "a scheme of another app stays its: %s", theirs[i]);
        check(name, strstr(s, "failed 2") && value_is(key, L"BloodApp", NULL), "%s", s);
        delete_registry_key(key);
        free(scheme), free(key);
    }
    DeleteFileW(other), RemoveDirectoryW(dir);
    free(dir), free(other), free(unquoted);

    /* All the way: Windows starts the app for a link, and the one that runs hears of it. */
    memset(events, 0, sizeof events);
    /* Wine knows no links of a single user. */
    BOOL wine = GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "wine_get_version") != NULL;
    if (wine) {
        RegSetKeyValueW(HKEY_CLASSES_ROOT, L"bloodcheck", L"URL Protocol", REG_SZ, L"", 2);
        RegSetKeyValueW(HKEY_CLASSES_ROOT, L"bloodcheck\\shell\\open\\command", NULL, REG_SZ, command, (DWORD)(wcslen(command) + 1) * 2);
    }
    o = ask(BN_ASK_OPEN_URL, "u"), out_text(&o, "bloodcheck:hello?a=1&b=%20");
    s = asked(&o, "u");
    In in;
    BOOL heard = answer(BN_TELL_LAUNCHED, "", 15000, &in, NULL);
    WCHAR **args = heard ? in_wides(&in) : NULL;
    go_on(200);
    check("a link opens the app that runs", is_done(s) && args && args[0] && wcscmp(args[0], L"bloodcheck:hello?a=1&b=%20") == 0 && !args[1] && events[BN_EV_REOPEN] == 1, "%s, %ls, opened again %d times", s, args && args[0] ? args[0] : L"nothing", events[BN_EV_REOPEN]);
    if (args) free_wides(args);
    if (wine) RegDeleteTreeW(HKEY_CLASSES_ROOT, L"bloodcheck");

    o = ask(41, "links");
    out_words(&o, 1, "bloodtaken");
    out_u32(&o, 0);
    s = asked(&o, "links");
    check("a scheme of another app stays its", strstr(s, "failed 2") && value_is(L"Software\\Classes\\bloodtaken\\shell\\open\\command", NULL, L"\"C:\\windows\\system32\\cmd.exe\" \"%1\""), "%s", s);
    check("what the app opens no longer is gone", value_is(L"Software\\Classes\\bloodcheck\\shell\\open\\command", NULL, NULL) && value_is(L"Software\\Classes\\bloodgone", L"BloodApp", NULL) && value_is(L"Software\\Classes\\.bcheck\\OpenWithProgids", WIDE_ID L".1", NULL) && value_is(L"Software\\Classes\\" WIDE_ID L".1", NULL, NULL) && value_is(L"Software\\Classes\\Directory\\shell\\" WIDE_ID, NULL, NULL), "it is not");
    delete_registry_key(L"Software\\Classes\\bloodtaken");

#define RUN L"Software\\Microsoft\\Windows\\CurrentVersion\\Run"
#define APPROVED L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\Run"
    RegDeleteKeyValueW(HKEY_CURRENT_USER, RUN, WIDE_ID);
    int on[6], waits[6];
    const uint8_t set[6] = {0, 2, 0, 1, 0, 1};
    BOOL written[6];
    for (int i = 0; i < 6; i++) {
        /* Another copy of the app neither counts nor is switched off. */
        if (i == 4) set_registry_text(RUN, WIDE_ID, L"\"C:\\other\\app.exe\"");
        o = ask(40, "login"), out_u8(&o, set[i]), send(&o);
        BOOL said_so = answer(8, "login", 2000, &in, NULL);
        on[i] = said_so ? in_u8(&in) : -1;
        /* Whether it waits for the person: a host that writes no second flag reads as none, so it has to be there. */
        waits[i] = said_so && in.at < in.end ? in_u8(&in) : -1;
        WCHAR *v = registry_text(RUN, WIDE_ID);
        written[i] = v && _wcsicmp(v, i < 4 ? alone : L"\"C:\\other\\app.exe\"") == 0;
        free(v);
    }
    check("starting at login is switched on and off", on[0] == 0 && on[1] == 1 && written[1] && on[2] == 1 && on[3] == 0 && !written[3], "%d %d %d %d", on[0], on[1], on[2], on[3]);
    check("and that of another copy is left alone", on[4] == 0 && on[5] == 0 && written[4] && written[5], "%d %d", on[4], on[5]);
    check("nothing waits for the person who switched nothing off", !waits[0] && !waits[1] && !waits[2] && !waits[3] && !waits[4] && !waits[5], "%d %d %d %d %d %d", waits[0], waits[1], waits[2], waits[3], waits[4], waits[5]);
    const BYTE off[12] = {3};
    RegSetKeyValueW(HKEY_CURRENT_USER, APPROVED, WIDE_ID, REG_BINARY, off, sizeof off);
    o = ask(40, "login"), out_u8(&o, 2);
    s = asked(&o, "login");
    char refused[300];
    strcpy(refused, s);
    o = ask(40, "login"), out_u8(&o, 0), send(&o);
    BOOL said_so = answer(8, "login", 2000, &in, NULL);
    int state = said_so ? in_u8(&in) : -1, waiting = said_so && in.at < in.end ? in_u8(&in) : -1;
    check("what the user switched off in the settings stays so", strstr(refused, "failed 2") && state == 0 && waiting == 1, "%s, %d, waits %d", refused, state, waiting);
    RegDeleteKeyValueW(HKEY_CURRENT_USER, APPROVED, WIDE_ID);
    set_registry_text(RUN, WIDE_ID, alone);
    o = ask(41, "links"), out_words(&o, 1, "bloodcheck"), out_u32(&o, 0), asked(&o, "links");
    forget_app();
    check("an uninstaller finds nothing left", value_is(L"Software\\Classes\\bloodcheck", L"BloodApp", NULL) && value_is(L"Software\\Classes\\" WIDE_ID, L"BloodSchemes", NULL) && value_is(RUN, WIDE_ID, NULL) && value_is(L"Software\\Classes\\AppUserModelId\\" WIDE_ID, L"DisplayName", NULL), "it does");
    free(command), free(alone);
}

/* --- One of them --- */

static void page_once(void) {
    forget_posts();
    ShowWindow(bn_window(), SW_MINIMIZE);
    go_on(300);
    DWORD code = start_again(L"\"a b\" --flag \x4e2d", folder);
    In in;
    BOOL heard = answer(BN_TELL_LAUNCHED, "", 3000, &in, NULL);
    WCHAR **args = heard ? in_wides(&in) : alloc(sizeof *args), *from = heard && in_u8(&in) ? in_wide(&in) : copy_wide(L"");
    go_on(500);
    check("a second start ends", code == 0, "with %lu", code);
    check("after it handed over its arguments", args[0] && args[1] && args[2] && !args[3] && wcscmp(args[0], L"a b") == 0 && wcscmp(args[2], L"\x4e2d") == 0, "%ls", args[0] ? args[0] : L"none");
    check("and its folder", _wcsicmp(from, folder) == 0, "%ls", from);
    check("and the window came back", !IsIconic(bn_window()), "it is still away");
    /* What is no launch does nothing. */
    COPYDATASTRUCT odd = {0x424c4431, 6, "\xff\xff\xff\xff" "ab"}, other = {7, 4, "abcd"};
    forget_posts();
    SendMessageW(helper, WM_COPYDATA, 0, (LPARAM)&odd);
    LRESULT took = SendMessageW(helper, WM_COPYDATA, 0, (LPARAM)&other);
    go_on(100);
    check("nonsense from another program harms nobody", !took, "it was taken");

    /* An app that may run twice: what `instance_of` in system/app.blood asks of each start. */
    forget_posts();
    code = start_again(L"--once=4 bloodcheck:x", folder);
    /* It goes on, and finds that it was not given the folder to work in. */
    check("a start that stays for itself does", code == 2 && !answer(BN_TELL_LAUNCHED, "", 500, NULL, NULL), "it ended with %lu", code);
    code = start_again(L"--once=2 bloodcheck:x", folder);
    check("one that only brings a link hands it over", code == 0 && answer(BN_TELL_LAUNCHED, "", 3000, NULL, NULL), "it ended with %lu", code);
    free_wides(args), free(from);
}

/* --- Dialogs --- */

static DWORD WINAPI close_later(void *arg) { Sleep(8000); PostMessageW(arg, WM_CLOSE, 0, 0); return 0; }

static void dialog(uint8_t kind, const char *name, BOOL folders) {
    char *in = narrow(folder);
    Out o = ask(kind, "d");
    out_text(&o, "Checked dialog"), out_text(&o, ""), out_text(&o, in), out_text(&o, name);
    out_u32(&o, 1), out_text(&o, "Text"), out_words(&o, 2, "txt", "md");
    if (kind == BN_ASK_OPEN) out_u8(&o, folders), out_u8(&o, 0);
    send(&o);
    free(in);
}

static void page_paths(void) {
    static const struct { const WCHAR *path, *plain; } all[] = {
        {L"C:/a/b c.txt", L"C:\\a\\b c.txt"}, {L"\\\\?\\C:\\a\\b.txt", L"C:\\a\\b.txt"}, {L"\\\\?\\C:\\", L"C:\\"}, {L"\\\\?\\C:\\a\\", L"C:\\a\\"},
        {L"\\\\?\\UNC\\server\\share\\a", L"\\\\server\\share\\a"}, {L"\\\\?\\unc\\server\\share", L"\\\\server\\share"}, {L"//server/share/a", L"\\\\server\\share\\a"},
        {L"\\\\?\\UNC\\server", NULL}, {L"\\\\?\\UNC\\server\\", NULL}, {L"\\\\?\\C:\\a.", NULL}, {L"\\\\?\\C:\\a \\b", NULL}, {L"\\\\?\\C:\\a/b", NULL}, {L"\\\\?\\C:\\a\\\\b", NULL},
        {L"\\\\?\\C:\\..\\b", NULL}, {L"\\\\?\\C:\\nul.txt", NULL}, {L"\\\\?\\C:\\com1", NULL}, {L"\\\\?\\C:\\com\xb2 .x", NULL}, {L"\\\\?\\C:\\com10", L"C:\\com10"}, {L"\\\\?\\C:\\null", L"C:\\null"},
        {L"\\\\?\\Volume{12}\\a", NULL}, {L"\\\\.\\PhysicalDrive0", NULL}, {L"//?/C:/a", NULL}, {L"", L""}, {L"\\", L"\\"}, {L"C:\\a.", L"C:\\a."}};
    int wrong = 0;
    for (size_t i = 0; i < ARRAYSIZE(all); i++) {
        WCHAR *p = copy_wide(all[i].path);
        BOOL ok = as_explorer(p);
        if (ok != (all[i].plain != NULL) || (ok && wcscmp(p, all[i].plain) != 0)) { wrong++; printf("        %ls became %ls, %d\n", all[i].path, p, ok); }
        free(p);
    }
    WCHAR *longer = alloc(400 * sizeof *longer);
    wcscpy(longer, L"\\\\?\\C:\\");
    for (int i = 7; i < 300; i++) longer[i] = L'a';
    check("paths are written as Explorer does, or not at all", !wrong && !as_explorer(longer), "%d of them, or one that is too long", wrong);
    free(longer);
    check("and compared as Windows does", same_path(L"\\\\?\\C:\\A b.exe", L"c:/a B.exe") && !same_path(L"C:\\a", L"C:\\b"), "they are not");
}

static void page_dialogs(void) {
    page_paths();
    WCHAR *a = in_folder(L"chosen.txt"), *made = in_folder(L"made.txt");
    make_file(a, "x");
    DeleteFileW(made);
    char *na = narrow(a), *nm = narrow(made), want[MAX_PATH + 20];
    dialog(BN_ASK_OPEN, "chosen.txt", FALSE);
    HWND d = window_like(NULL, L"Checked dialog", 8000);
    go_on(800);
    double t0 = bn_now();
    go_on(100);
    check("a dialog opens over the window, which lives on", d && bn_now() - t0 < 1000 && !IsWindowEnabled(bn_window()), d ? "the window is not held back" : "there is none");
    SetForegroundWindow(d);
    go_on(200);
    PostMessageW(d, WM_COMMAND, IDOK, 0);
    const char *s = said("d", 5000);
    snprintf(want, sizeof want, "files <%s>", na);
    check("it says which file it is", _stricmp(s, want) == 0, "%s, not %s", s, want);
    go_on(200);
    check("and the window is free again", IsWindowEnabled(bn_window()), "it is not");
    dialog(BN_ASK_SAVE, "made", FALSE);
    d = window_like(NULL, L"Checked dialog", 8000);
    go_on(800);
    PostMessageW(d, WM_COMMAND, IDOK, 0);
    s = said("d", 5000);
    snprintf(want, sizeof want, "files <%s>", nm);
    check("one to save says where, with the usual ending", _stricmp(s, want) == 0, "%s, not %s", s, want);
    dialog(BN_ASK_OPEN, "", FALSE);
    d = window_like(NULL, L"Checked dialog", 8000);
    go_on(800);
    PostMessageW(d, WM_COMMAND, IDCANCEL, 0);
    s = said("d", 5000);
    check("one that is closed says no files", strcmp(s, "files") == 0, "%s", s);
    WCHAR *inner = in_folder(L"inner");
    CreateDirectoryW(inner, NULL);
    dialog(BN_ASK_OPEN, "inner", TRUE);
    d = window_like(NULL, L"Checked dialog", 8000);
    go_on(800);
    PostMessageW(d, WM_COMMAND, IDOK, 0);
    s = said("d", 5000);
    char *in = narrow(inner);
    snprintf(want, sizeof want, "files <%s>", in);
    check("a folder can be chosen", _stricmp(s, want) == 0, "%s, not %s", s, want);
    RemoveDirectoryW(inner);
    free(inner);
    if (strcmp(s, "nothing") == 0 && d) PostMessageW(d, WM_COMMAND, IDCANCEL, 0);
    free(in);

    Out o = ask(BN_ASK_ALERT, "q");
    out_text(&o, "Save the changes?"), out_text(&o, "Else they are lost."), out_words(&o, 3, "Cancel", "Discard", "Save"), out_u32(&o, 0), out_u32(&o, 2), out_u8(&o, 0), out_u32(&o, 1);
    send(&o);
    d = window_like(NULL, L"Services", 6000);
    go_on(600);
    if (d) SetForegroundWindow(d);
    go_on(200);
    HANDLE t = CreateThread(NULL, 0, close_later, d, 0, NULL);
    CloseHandle(t);
    type(VK_RETURN);
    In answered;
    uint32_t chosen = answer(BN_TELL_CHOSEN, "q", 10000, &answered, NULL) ? in_u32(&answered) : 77;
    check("a question is answered with Enter", chosen == 2, "%u: %s", chosen, said("q", 0));
    o = ask(BN_ASK_ALERT, "r");
    out_text(&o, "Really?"), out_text(&o, ""), out_words(&o, 2, "No", "Yes"), out_u32(&o, 0), out_u32(&o, 1), out_u8(&o, 0), out_u32(&o, BN_SYS_NONE);
    send(&o);
    d = window_like(NULL, L"Services", 6000);
    go_on(600);
    if (d) SetForegroundWindow(d);
    go_on(200);
    type(VK_ESCAPE);
    /* The one of Wine knows no Escape. */
    if (IsWindow(d) && GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "wine_get_version")) PostMessageW(d, WM_CLOSE, 0, 0);
    chosen = answer(BN_TELL_CHOSEN, "r", 3000, &answered, NULL) ? in_u32(&answered) : 77;
    check("and with Escape, which is the button that cancels", chosen == 0, "%u: %s", chosen, said("r", 0));

    o = ask(BN_ASK_ALERT, "f");
    out_text(&o, "Name?"), out_text(&o, ""), out_words(&o, 1, "OK"), out_u32(&o, BN_SYS_NONE), out_u32(&o, 0);
    out_u8(&o, 1), out_text(&o, "Ann"), out_text(&o, "Name"), out_u8(&o, 0), out_u8(&o, 0), out_u32(&o, BN_SYS_NONE);
    s = asked(&o, "f");
    check("a question with a field is refused at once", strstr(s, "failed 1") != NULL, "%s", s);

    /* A box that loses something, and names no button for Enter: the one that cancels, else the last that loses nothing. */
    static const struct { const char *buttons[3]; uint32_t lost, cancel, wanted; } lossy[] = {
        {{"Delete", "Keep"}, 0, 1, 1}, {{"Delete", "Keep"}, 0, BN_SYS_NONE, 1}, {{"Keep", "Delete", "Not now"}, 1, 0, 0}, {{"Delete", "Keep", "Not now"}, 0, BN_SYS_NONE, 2}};
    for (size_t i = 0; i < ARRAYSIZE(lossy); i++) {
        uint32_t n = lossy[i].buttons[2] ? 3 : 2;
        o = ask(BN_ASK_ALERT, "x");
        out_text(&o, "Sure?"), out_text(&o, ""), out_words(&o, (int)n, lossy[i].buttons[0], lossy[i].buttons[1], lossy[i].buttons[2]);
        out_u32(&o, lossy[i].cancel), out_u32(&o, BN_SYS_NONE), out_u8(&o, 0), out_u32(&o, lossy[i].lost);
        send(&o);
        d = window_like(NULL, L"Services", 6000);
        go_on(600);
        if (d) SetForegroundWindow(d);
        go_on(200);
        t = CreateThread(NULL, 0, close_later, d, 0, NULL);
        CloseHandle(t);
        type(VK_RETURN);
        chosen = answer(BN_TELL_CHOSEN, "x", 10000, &answered, NULL) ? in_u32(&answered) : 77;
        char name[100];
        snprintf(name, sizeof name, "Enter spares what would be lost, box %zu", i + 1);
        check(name, chosen == lossy[i].wanted, "button %u, not %u", chosen, lossy[i].wanted);
    }

    /* The app takes a box back: it is answered with no button, and then the request with done. One is taken back while it
     * shows, one before it does. */
    for (int early = 0; early < 2; early++) {
        o = ask(BN_ASK_ALERT, "w");
        out_text(&o, "One moment"), out_text(&o, ""), out_words(&o, 2, "Stop", "Wait"), out_u32(&o, 0), out_u32(&o, 1), out_u8(&o, 0), out_u32(&o, BN_SYS_NONE);
        send(&o);
        d = NULL;
        if (!early) {
            d = window_like(NULL, L"Services", 6000);
            go_on(600);
        }
        Out back = event(BN_ASK_CLOSE_ALERT, "w");
        send(&back);
        BOOL answered_both = answer(BN_TELL_CHOSEN, "w", 4000, &answered, NULL);
        chosen = answered_both ? in_u32(&answered) : 77;
        answered_both = answered_both && answer(BN_TELL_DONE, "w", 2000, NULL, NULL);
        int order = 0;
        for (Post *p = posts; p; p = p->next) if (strcmp(p->tag, "w") == 0) order = order * 100 + p->kind;
        go_on(300);
        check(early ? "also before it shows" : "a box that the app takes back goes", answered_both && chosen == BN_SYS_NONE && order == BN_TELL_CHOSEN * 100 + BN_TELL_DONE && !window_like(NULL, L"Services", 100), "button %u, answers %d", chosen, order);
        /* If it stayed, it goes now. */
        if (!answered_both) {
            d = window_like(NULL, L"Services", 2000);
            if (d) PostMessageW(d, WM_CLOSE, 0, 0);
            go_on(800);
        }
    }
    o = ask(BN_ASK_CLOSE_ALERT, "w");
    s = asked(&o, "w");
    check("one that is gone cannot be taken back", strstr(s, "failed 4") != NULL, "%s", s);

    /* A drive of a network has no Recycle Bin. The scripts that run this under Wine make one of the folder's. */
    if (GetDriveTypeW(L"Q:\\") == DRIVE_REMOTE) {
        WCHAR *there = in_folder(L"net.txt");
        make_file(there, "x");
        o = ask(BN_ASK_TRASH, "t"), out_text(&o, "Q:\\net.txt");
        s = asked(&o, "t");
        check("what no Recycle Bin takes is not deleted", strstr(s, "failed 1") && GetFileAttributesW(there) != INVALID_FILE_ATTRIBUTES, "%s", s);
        DeleteFileW(there);
        free(there);
    } else skip("there is no drive Q: of a network");

    /* What Windows tells while it moves a file there. Wine has no IFileOperation, so it is told here. */
    TrashSink sink;
    trash_sink(&sink);
    IShellItem *item = NULL;
    SHCreateItemFromParsingName(a, NULL, &IID_IShellItem, (void **)&item);
    HRESULT lets = sink.face.lpVtbl->PreDeleteItem(&sink.face, 0x80, item);
    check("what goes to the bin is let go", lets == S_OK && !sink.refused, "%lx", lets);
    sink.face.lpVtbl->PostDeleteItem(&sink.face, 0x80, item, E_FAIL, item);
    sink.face.lpVtbl->PostDeleteItem(&sink.face, 0x80, item, S_OK, NULL);
    check("what did not go there, or nobody knows where, has no place", !sink.went, "%ls", sink.went);
    sink.face.lpVtbl->PostDeleteItem(&sink.face, 0x80, item, S_OK, item);
    check("and what did is where Windows says", sink.went && _wcsicmp(sink.went, a) == 0, "%ls", sink.went ? sink.went : L"nowhere");
    free(sink.went);
    lets = sink.face.lpVtbl->PreDeleteItem(&sink.face, 0, item);
    check("what would be gone for good is not", lets == E_ABORT && sink.refused, "%lx", lets);
    DROP(item);
    /* The older call, which is all Wine has, does not say where: the answer is that it is done, and no path. */
    WCHAR *asked_where = in_folder(L"where.txt");
    make_file(asked_where, "x");
    char *aw = narrow(asked_where);
    o = ask(BN_ASK_TRASH, "t"), out_text(&o, aw), out_u8(&o, 1);
    s = asked(&o, "t");
    check("where nobody says where a file went, none is made up", is_done(s) || strncmp(s, "files <", 7) == 0, "%s", s);
    free(asked_where), free(aw);

    o = ask(BN_ASK_TRASH, "t"), out_text(&o, na);
    s = asked(&o, "t");
    check("a file goes to the Recycle Bin", is_done(s) && GetFileAttributesW(a) == INVALID_FILE_ATTRIBUTES, "%s", s);
    o = ask(BN_ASK_TRASH, "t"), out_text(&o, na);
    s = asked(&o, "t");
    check("one that is not there does not", strstr(s, "failed 4") != NULL, "%s", s);
    o = ask(BN_ASK_OPEN_PATH, "t"), out_text(&o, "notepad");
    s = asked(&o, "t");
    check("a name without a folder opens nothing", strstr(s, "failed 3") != NULL, "%s", s);
    o = ask(BN_ASK_OPEN_URL, "t"), out_text(&o, "bloodnobody:x");
    s = asked(&o, "t");
    check("a link that nobody opens is a failure", strstr(s, "failed") != NULL, "%s", s);

    make_file(made, "x");
    o = ask(BN_ASK_RECENT, "l"), out_u8(&o, 1), out_text(&o, nm), out_text(&o, "text/plain"), send(&o);
    BOOL found = FALSE;
    if (answer(BN_TELL_RECENT, "l", 8000, &answered, NULL)) {
        for (uint32_t n = in_u32(&answered); n; n--) {
            char *path = in_text(&answered), *mime = in_text(&answered);
            double at = in_f64(&answered);
            FILETIME now;
            GetSystemTimeAsFileTime(&now);
            double ms = (double)((ULONGLONG)now.dwHighDateTime << 32 | now.dwLowDateTime) / 10000 - 11644473600000.0;
            found |= _stricmp(path, nm) == 0 && fabs(at - ms) < 60000;
            if (!found) printf("        %s, %g s ago\n", path, (ms - at) / 1000);
            free(path), free(mime);
        }
    }
    check("a file that was used is in the list", found, "%s", said("l", 0));
    o = ask(BN_ASK_RECENT, "l"), out_u8(&o, 2), out_text(&o, nm), send(&o);
    found = FALSE;
    if (answer(BN_TELL_RECENT, "l", 8000, &answered, NULL)) {
        for (uint32_t n = in_u32(&answered); n; n--) {
            char *path = in_text(&answered), *mime = in_text(&answered);
            in_f64(&answered);
            found |= _stricmp(path, nm) == 0;
            free(path), free(mime);
        }
    } else found = TRUE;
    check("and out of it when it is forgotten", !found, "it is still there");
    DeleteFileW(made);
    free(a), free(made), free(na), free(nm);
}

/* --- The tray, shortcuts and the rest --- */

static void entry(Out *o, uint32_t number, uint32_t parent, uint8_t kind, const char *label, const char *id, const char *role, uint8_t checked, const char *key) {
    out_u32(o, number), out_u32(o, parent), out_u8(o, kind), out_text(o, label), out_text(o, id), out_text(o, role);
    out_u8(o, 0), out_u8(o, checked), out_u8(o, checked != 0), out_text(o, ""), out_text(o, "star"), out_text(o, "Second line"), out_u8(o, *key ? 1 : 0), out_text(o, key);
}
static const char *tray(const char *tooltip, BOOL clicks, BOOL opening, const char *first) {
    Out o = ask(BN_ASK_TRAY, "icon");
    out_text(&o, ""), out_text(&o, tooltip), out_text(&o, ""), out_u8(&o, clicks != 0), out_u8(&o, opening != 0);
    out_u32(&o, 5);
    entry(&o, 11, 0, 0, first, first, "", 0, "k");
    entry(&o, 12, 0, 2, "", "", "", 0, "");
    entry(&o, 13, 0, 1, "More & more", "more", "", 0, "");
    entry(&o, 14, 13, 0, "Inside", "inside", "", 2, "");
    entry(&o, 15, 0, 0, "Quit", "", "quit", 0, "");
    return asked(&o, "icon");
}
static void act(UINT what) { PostMessageW(helper, MSG_TRAY, MAKEWPARAM(300, 200), MAKELPARAM(what, 1)); }

static const char *chosen_in(const char *tag, double ms) {
    static char out[200];
    In in;
    if (!answer(BN_TELL_MENU_CHOSEN, tag, ms, &in, NULL)) return "nothing";
    char *id = in_text(&in), *role = in_text(&in);
    snprintf(out, sizeof out, "%s/%s", id, role);
    free(id), free(role);
    return out;
}

static void menu_text(HWND menu, char *out, size_t room) {
    HMENU m = (HMENU)SendMessageW(menu, 0x1e1 /* MN_GETHMENU */, 0, 0);
    out[0] = 0;
    for (int i = 0; i < GetMenuItemCount(m); i++) {
        WCHAR s[100] = L"";
        GetMenuStringW(m, (UINT)i, s, ARRAYSIZE(s), MF_BYPOSITION);
        char *t = narrow(s);
        snprintf(out + strlen(out), room - strlen(out), "%s[%s]", i ? " " : "", t);
        free(t);
    }
}

/* A tray icon with this picture and an empty menu. */
static const char *pictured(const char *tag, const char *picture) {
    Out o = ask(BN_ASK_TRAY, tag);
    out_text(&o, picture), out_text(&o, ""), out_text(&o, ""), out_u8(&o, 0), out_u8(&o, 0), out_u32(&o, 0);
    return asked(&o, tag);
}

static void page_tray(void) {
    char text[500];
    const char *s = tray("Tip", FALSE, FALSE, "First");
    /* The first program that wants one may be ahead of the taskbar. */
    for (int i = 0; i < 10 && !is_done(s); i++) { go_on(1000); s = tray("Tip", FALSE, FALSE, "First"); }
    check("an icon comes beside the clock", is_done(s), "%s", s);
    WCHAR *broken_png = in_folder(L"broken.png"), *gone = in_folder(L"gone.ico");
    make_file(broken_png, "no picture");
    char *bp = narrow(broken_png), *gp = narrow(gone);
    s = pictured("bad", bp);
    check("a picture that cannot be read is told", strstr(s, "failed 4") != NULL, "%s", s);
    s = pictured("bad", gp);
    check("and one that is not there", strstr(s, "failed 4") != NULL, "%s", s);
    DeleteFileW(broken_png);
    free(broken_png), free(gone), free(bp), free(gp);
    forget_posts();
    act(WM_CONTEXTMENU);
    HWND m = window_like(L"#32768", NULL, 3000);
    go_on(200);
    menu_text(m, text, sizeof text);
    check("its menu opens, with the keys beside the labels", strcmp(text, "[First\tCtrl+K] [] [More && more] [Quit]") == 0, "%s", text);
    double now = bn_now();
    bn_want_frame();
    memset(events, 0, sizeof events);
    go_on(300);
    check("the app goes on while it is open", IsWindow(m) && bn_now() - now < 1500 && events[BN_EV_FRAME] > 0, "%g ms, %d frames", bn_now() - now, events[BN_EV_FRAME]);
    type(VK_UP);
    type(VK_RETURN);
    s = chosen_in("icon", 3000);
    check("what is chosen is told", strcmp(s, "/quit") == 0, "%s", s);

    tray("Tip", FALSE, TRUE, "Old");
    forget_posts();
    thinking = TRUE;
    act(NIN_SELECT);
    In in;
    BOOL told = answer(BN_TELL_TRAY_OPENS, "icon", 1000, &in, NULL);
    go_on(300);
    told &= FindWindowW(L"#32768", NULL) == NULL;
    /* The menu waits for this. */
    Out o = event(BN_ASK_TRAY, "icon");
    out_text(&o, ""), out_text(&o, ""), out_text(&o, "Title"), out_u8(&o, 0), out_u8(&o, 1), out_u32(&o, 1);
    entry(&o, 11, 0, 0, "New", "new", "", 0, "");
    bn_sys_ask(o.p, o.len);
    free(o.p);
    thinking = FALSE;
    m = window_like(L"#32768", NULL, 3000);
    go_on(200);
    menu_text(m, text, sizeof text);
    check("the app hears that it opens, and may change it", told && strcmp(text, "[New]") == 0, "%d, %s", told, text);
    type(VK_ESCAPE);
    go_on(200);
    check("a menu that is closed says nothing", strcmp(chosen_in("icon", 200), "nothing") == 0, "%s", chosen_in("icon", 0));

    tray("Tip", TRUE, FALSE, "First");
    forget_posts();
    act(NIN_SELECT);
    BOOL clicked = answer(BN_TELL_TRAY_CLICKED, "icon", 2000, &in, NULL);
    BOOL placed = clicked && in_u8(&in);
    double at[4] = {0};
    for (int i = 0; i < 4 && placed; i++) at[i] = in_f64(&in);
    check("a click on it is told, with its place", placed && at[0] + at[2] > 0, "%d, %g %g %g %g", clicked, at[0], at[1], at[2], at[3]);
    /* The app takes an icon back while its menu is open. */
    tray("Tip", FALSE, FALSE, "First");
    forget_posts();
    act(WM_CONTEXTMENU);
    m = window_like(L"#32768", NULL, 3000);
    go_on(200);
    o = ask(BN_ASK_NO_TRAY, "icon"), asked(&o, "icon");
    go_on(300);
    check("the menu of an icon goes with it", m && !FindWindowW(L"#32768", NULL), "it stays");
    /* Again and again, with pictures and submenus. */
    DWORD before = GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS), icons_before = GetGuiResources(GetCurrentProcess(), GR_USEROBJECTS);
    for (int i = 0; i < 2000; i++) {
        char tip[40];
        snprintf(tip, sizeof tip, "%d", i);
        o = event(i % 5 == 4 ? BN_ASK_NO_TRAY : BN_ASK_TRAY, i % 2 ? "one" : "two");
        if (i % 5 != 4) out_text(&o, i % 3 ? "" : "C:\\not there.png"), out_text(&o, tip), out_text(&o, ""), out_u8(&o, 0), out_u8(&o, 0), out_u32(&o, 0);
        send(&o);
    }
    o = event(BN_ASK_NO_TRAY, "one"), send(&o);
    o = event(BN_ASK_NO_TRAY, "two"), send(&o);
    go_on(500);
    DWORD gdi = GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS), user = GetGuiResources(GetCurrentProcess(), GR_USEROBJECTS);
    check("thousands of changes leave nothing behind", gdi <= before + 20 && user <= icons_before + 20, "%lu and %lu things of Windows, first %lu and %lu", gdi, user, before, icons_before);
    forget_posts();
    s = tray("Tip", FALSE, FALSE, "First");
    /* Explorer starts anew. */
    PostMessageW(HWND_BROADCAST, RegisterWindowMessageW(L"TaskbarCreated"), 0, 0);
    go_on(300);
    o = ask(BN_ASK_NO_TRAY, "icon");
    check("and it goes again", is_done(asked(&o, "icon")), "it does not");

    RegisterHotKey(NULL, 77, MOD_CONTROL | MOD_ALT, 'J');
    o = ask(BN_ASK_SHORTCUT, "s"), out_u8(&o, 3), out_text(&o, "j"), out_text(&o, "Check");
    s = asked(&o, "s");
    check("a shortcut that is taken is refused", strstr(s, "failed 2") != NULL, "%s", s);
    UnregisterHotKey(NULL, 77);
    o = ask(BN_ASK_SHORTCUT, "s"), out_u8(&o, 7), out_text(&o, "f9"), out_text(&o, "Check"), send(&o);
    BOOL ready = answer(BN_TELL_SHORTCUT_READY, "s", 2000, &in, NULL);
    char *label = ready ? in_text(&in) : copy_text("none");
    check("a free one works, and says its keys", strcmp(label, "Ctrl+Alt+Shift+F9") == 0, "%s", label);
    free(label);
    /* Where the keyboard types it with Shift only, it is the key that has it in the United States. */
    o = ask(BN_ASK_SHORTCUT, "u"), out_u8(&o, 3), out_text(&o, "/"), out_text(&o, "Check");
    s = asked(&o, "u");
    check("a character that needs Shift here has a key, too", strcmp(s, "10") == 0, "%s", s);
    o = ask(BN_ASK_NO_SHORTCUT, "u"), asked(&o, "u");
    o = ask(BN_ASK_SHORTCUT, "u"), out_u8(&o, 3), out_text(&o, "\xe4\xb8\xad"), out_text(&o, "Check");
    s = asked(&o, "u");
    check("one that no key types is refused", strstr(s, "failed 1") != NULL, "%s", s);
    press(VK_CONTROL, FALSE), press(VK_MENU, FALSE), press(VK_SHIFT, FALSE), press(VK_F9, FALSE), press(VK_F9, TRUE), press(VK_SHIFT, TRUE), press(VK_MENU, TRUE), press(VK_CONTROL, TRUE);
    check("a press on it is told", answer(BN_TELL_SHORTCUT_PRESSED, "s", 3000, &in, NULL), "it is not");
    o = ask(BN_ASK_NO_SHORTCUT, "s"), asked(&o, "s");
    check("and it is given back", RegisterHotKey(NULL, 78, MOD_CONTROL | MOD_ALT | MOD_SHIFT, VK_F9), "it is not");
    UnregisterHotKey(NULL, 78);

    o = ask(BN_ASK_KEEP_AWAKE, "k"), out_text(&o, "Checking"), out_u8(&o, 1), out_u8(&o, 1);
    s = asked(&o, "k");
    check("the computer stays awake", is_done(s) || strstr(s, "failed 1"), "%s", s);
    if (!is_done(s)) skip("this Windows cannot be asked to stay awake");
    o = ask(BN_ASK_LET_SLEEP, "k");
    check("and may sleep again", is_done(asked(&o, "k")), "%s", said("k", 0));

    o = ask(BN_ASK_MAY_NOTIFY, "n"), out_u8(&o, 1), send(&o);
    char *may = answer(BN_TELL_MAY_NOTIFY, "n", 5000, &in, NULL) ? in_text(&in) : copy_text("nothing");
    check("it says whether notifications show", strcmp(may, "nothing") != 0, "%s", may);
    o = ask(BN_ASK_NOTIFY, "n");
    out_text(&o, "New <mail> & more"), out_text(&o, "Lunch?"), out_u8(&o, 1), out_text(&o, ""), out_u32(&o, 1), out_text(&o, "yes"), out_text(&o, "Yes \"now\"");
    s = asked(&o, "n");
    check("a notification shows, or says that there are none here", strcmp(may, "granted") == 0 ? is_done(s) : strstr(s, "failed") != NULL, "%s, %s", may, s);
    if (strcmp(may, "granted") != 0) skip("this Windows shows no notifications");
    free(may);
    o = ask(BN_ASK_MEDIA, "m"), out_u8(&o, 1), out_text(&o, "Solstice"), out_u8(&o, 0), out_u8(&o, 0), out_u8(&o, 1), out_u8(&o, 3);
    s = asked(&o, "m");
    check("what plays is shown, or it says that nothing shows it here", is_done(s) || strstr(s, "failed"), "%s", s);
    if (!is_done(s)) skip("this Windows has no player for apps");
    const uint8_t none[] = {BN_ASK_MENU_BAR, BN_ASK_SHARE, BN_ASK_HANDOFF, BN_ASK_DOCK_MENU, BN_ASK_PICTURES, BN_ASK_PERFORM, 200};
    for (size_t i = 0; i < sizeof none; i++) {
        o = ask(none[i], "x");
        s = asked(&o, "x");
        check("what Windows does not have is refused", strstr(s, "failed 1") != NULL, "%d: %s", none[i], s);
    }

    /* A window of one color to pick from. */
    WNDCLASSW c = {.lpfnWndProc = DefWindowProcW, .hInstance = GetModuleHandleW(NULL), .lpszClassName = L"Colored", .hbrBackground = CreateSolidBrush(RGB(0x12, 0xab, 0x34))};
    RegisterClassW(&c);
    HWND w = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"Colored", L"", WS_POPUP | WS_VISIBLE, 600, 400, 200, 200, NULL, NULL, c.hInstance, NULL);
    UpdateWindow(w);
    go_on(400);
    o = ask(BN_ASK_COLOR, "c"), send(&o);
    HWND over = window_like(L"BloodPicking", NULL, 5000);
    go_on(400);
    SetCursorPos(700, 500);
    go_on(200);
    INPUT i[2] = {{.type = INPUT_MOUSE}, {.type = INPUT_MOUSE}};
    i[0].mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
    i[1].mi.dwFlags = MOUSEEVENTF_LEFTUP;
    SendInput(2, i, sizeof *i);
    uint32_t color = answer(BN_TELL_COLOR, "c", 4000, &in, NULL) && in_u8(&in) ? in_u32(&in) : 0;
    check("a color is picked from the screen", over && color == 0x12ab34ff, "%08x", color);
    o = ask(BN_ASK_COLOR, "c"), send(&o);
    over = window_like(L"BloodPicking", NULL, 5000);
    go_on(400);
    if (over) PostMessageW(over, WM_KEYDOWN, VK_ESCAPE, 0);
    check("or not", answer(BN_TELL_COLOR, "c", 4000, &in, NULL) && in_u8(&in) == 0, "it is");
    DestroyWindow(w);
}

/* --- The program --- */

static LONG WINAPI fell(EXCEPTION_POINTERS *e) {
    printf("FAIL  the program fell over: %lx at %llx\n", e->ExceptionRecord->ExceptionCode, (unsigned long long)e->ContextRecord->Rip - (unsigned long long)(uintptr_t)GetModuleHandleW(NULL) + 0x140000000u);
    ExitProcess(3);
}

int main(void) {
    int count = 0;
    WCHAR **args = CommandLineToArgvW(GetCommandLineW(), &count);
    Out given = {NULL, 0, 0};
    SetUnhandledExceptionFilter(fell);
    GetModuleFileNameW(NULL, self, MAX_PATH);
    out_u32(&given, (uint32_t)(count - 1));
    for (int i = 1; i < count; i++) out_wide(&given, args[i]);
    /* Started without a folder there has to be one that runs. */
    BOOL first = count > 1 && GetFileAttributesW(args[1]) != INVALID_FILE_ATTRIBUTES && GetFileAttributesW(args[1]) & FILE_ATTRIBUTE_DIRECTORY;
    /* `--once=N` first says how this start is to be taken. */
    uint32_t once = count > 1 && wcsncmp(args[1], L"--once=", 7) == 0 ? (uint32_t)(args[1][7] - L'0') : 1;
    uint32_t started = bn_sys_start((const uint8_t *)ID, strlen(ID), (const uint8_t *)"Services", 8, once, given.p, given.len);
    if (!started) return 0;
    if (!first && count > 1 && wcsncmp(args[1], L"--once=", 7) == 0) return 2;
    if (!first) { printf("FAIL  %ls is no folder, and none runs yet\n", count > 1 ? args[1] : L"nothing"); return 2; }
    GetFullPathNameW(args[1], MAX_PATH, folder, NULL);
    const WCHAR *page = count > 2 ? args[2] : L"";
    const double place[3] = {0, 100, 120};
    if (!bn_open((const uint8_t *)"Checked window", 14, 400, 300)) { printf("FAIL  there is no window\n"); return 2; }
    bn_sys_opened(place, 3);
    put(NULL, 0);
    static const struct { const WCHAR *name; void (*run)(void); } pages[] = {{L"window", page_window}, {L"clipboard", page_clipboard}, {L"links", page_links}, {L"once", page_once}, {L"dialogs", page_dialogs}, {L"tray", page_tray}};
    for (size_t i = 0; i < ARRAYSIZE(pages); i++) {
        if (*page && wcscmp(page, pages[i].name) != 0) continue;
        if (i) go_on(400);
        printf("--- %ls\n", pages[i].name);
        pages[i].run();
    }
    bn_close();
    double after[5];
    bn_sys_window(after, 5);
    check("how it lay is known after it closed", after[0] > 100 && after[1] > 100, "%g by %g", after[0], after[1]);
    bn_sys_stop();
    notices_forget();
    printf("%d right, %d wrong\n", passed, broken);
    return broken ? 1 : 0;
}
