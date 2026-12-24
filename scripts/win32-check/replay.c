/* Checks the host for Windows by itself: `replay.exe FOLDER PAGE` carries out the changes that the
 * core made for a page of `pages` (FOLDER/PAGE.wire), compares where the views and the native
 * controls stand with the core's own numbers (FOLDER/PAGE.frames), and then uses the page as a
 * person would, with the mouse, the wheel and the keyboard, and looks at the events that come out.
 * `replay.exe FOLDER rules`, `window`, `life`, `parts`, `hands`, `start`, `attack` and `leaks` need no such files: they make their own changes, as the
 * core would and as it never would.
 * Runs on Windows as well as under Wine. With xdotool in reach the keys go through a German layout. */
#include "replay.h"
#include <signal.h>

Frame frames[256];
int n_frames;
static int passed, failed;
BOOL whole_keys;
char said_text[8192];
const char *records;

void check(const char *name, BOOL ok, const char *more, ...) {
    if (ok) { passed++; printf("ok    %s\n", name); fflush(stdout); return; }
    va_list a;
    failed++;
    printf("FAIL  %s\n        ", name);
    va_start(a, more);
    vprintf(more, a);
    va_end(a);
    printf("\n");
    fflush(stdout);
}
void same(const char *name, const char *got, const char *want) { check(name, strcmp(got, want) == 0, "got  %s\n        want %s", got, want); }

/* ---- the end that nobody wants ---- */

static HANDLE user; /* the thread that everything runs on */
static volatile LONG busy_since;

/* What may be a return address, for addr2line: whatever on the stack points into this program. */
static void show_way(const CONTEXT *c) {
    const BYTE *base = (const BYTE *)GetModuleHandleW(NULL);
    const IMAGE_NT_HEADERS *head = (const IMAGE_NT_HEADERS *)(base + ((const IMAGE_DOS_HEADER *)base)->e_lfanew);
    DWORD64 from = (DWORD64)base, to = from + head->OptionalHeader.SizeOfCode, prefer = head->OptionalHeader.ImageBase, at = 0;
    SIZE_T got = 0;
    printf("        at");
    if (c->Rip >= from && c->Rip < to) printf(" %llx", c->Rip - from + prefer);
    for (int i = 0, n = 0; i < 4000 && n < 24; i++) {
        if (!ReadProcessMemory(GetCurrentProcess(), (const void *)(c->Rsp + (DWORD64)i * 8), &at, sizeof at, &got)) break;
        if (at >= from + 0x1000 && at < to) { printf(" %llx", at - from + prefer); n++; }
    }
    printf("\n");
    fflush(stdout);
}
static LONG WINAPI fell(EXCEPTION_POINTERS *e) {
    printf("FAIL  the program fell over: %lx\n", e->ExceptionRecord->ExceptionCode);
    show_way(e->ContextRecord);
    ExitProcess(3);
}
/* The host stops this way when there is no memory left. */
static void gave_up(int what) {
    (void)what;
    CONTEXT c;
    RtlCaptureContext(&c);
    printf("FAIL  the program gave up\n");
    show_way(&c);
    TerminateProcess(GetCurrentProcess(), 5);
}
static DWORD WINAPI watch(void *arg) {
    (void)arg;
    for (;;) {
        Sleep(1000);
        if (GetTickCount() - (DWORD)busy_since < 90000) continue;
        CONTEXT c;
        memset(&c, 0, sizeof c);
        c.ContextFlags = CONTEXT_CONTROL;
        SuspendThread(user);
        GetThreadContext(user, &c);
        printf("FAIL  nothing has happened for 90 seconds\n");
        show_way(&c);
        ExitProcess(4);
    }
}
static void begin_watch(void) {
    DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &user, 0, FALSE, DUPLICATE_SAME_ACCESS);
    busy_since = (LONG)GetTickCount();
    SetUnhandledExceptionFilter(fell);
    signal(SIGABRT, gave_up);
    CloseHandle(CreateThread(NULL, 0, watch, NULL, 0, NULL));
}

/* ---- the page ---- */

static BYTE *load(const char *folder, const char *page, const char *end, DWORD *len) {
    char path[MAX_PATH];
    snprintf(path, sizeof path, "%s/%s.%s", folder, page, end);
    FILE *f = fopen(path, "rb");
    if (!f) { printf("FAIL  cannot read %s\n", path); exit(2); }
    fseek(f, 0, SEEK_END);
    *len = (DWORD)ftell(f);
    rewind(f);
    BYTE *b = malloc(*len + 1);
    if (!b || fread(b, 1, *len, f) != *len) exit(2);
    b[*len] = 0;
    fclose(f);
    return b;
}

/* The views have only numbers here; their paths of keys come from the frames and the tree. */
static void read_frames(char *text) {
    char keys[256][40];
    for (char *l = strtok(text, "\r\n"); l && n_frames < 256; l = strtok(NULL, "\r\n")) {
        Frame *f = &frames[n_frames];
        keys[n_frames][0] = 0;
        if (sscanf(l, "%llu %lf %lf %lf %lf %39s", (unsigned long long *)&f->id, &f->x, &f->y, &f->w, &f->h, keys[n_frames]) >= 5) n_frames++;
    }
    for (int i = 0; i < n_frames; i++) {
        char path[160] = "";
        for (BnView *v = bn_find(frames[i].id); v && v != bn_host.stage; v = v->parent) {
            for (int k = 0; k < n_frames; k++) {
                if (frames[k].id != v->id || !keys[k][0] || strcmp(keys[k], "root") == 0 || strcmp(keys[k], "page") == 0) continue;
                char all[160];
                snprintf(all, sizeof all, "%s%s%s", keys[k], path[0] ? "/" : "", path);
                strcpy(path, all);
            }
        }
        strcpy(frames[i].path, path);
    }
}
const Frame *frame_at(const char *path) {
    for (int i = 0; i < n_frames; i++) if (strcmp(frames[i].path, path) == 0) return &frames[i];
    printf("FAIL  no view %s\n", path);
    exit(2);
}
BnView *view_at(const char *path) { return bn_find(frame_at(path)->id); }
const char *path_of(uint64_t id) {
    static char none[24];
    for (int i = 0; i < n_frames; i++) if (frames[i].id == id) return frames[i].path;
    snprintf(none, sizeof none, "#%llu", (unsigned long long)id);
    return none;
}

static uint32_t page_apply(const BYTE *b, DWORD len) {
    uint32_t whole = 1;
    for (DWORD at = 0; at + 4 <= len;) {
        uint32_t n;
        memcpy(&n, b + at, 4);
        whole &= bn_apply(b + at + 4, n);
        at += 4 + n;
    }
    return whole;
}

void change(uint8_t op, uint64_t id, const void *rest, size_t n) {
    uint8_t b[256];
    uint32_t version = BN_WIRE_VERSION, len = (uint32_t)(8 + n);
    memcpy(b, &version, 4);
    b[4] = op;
    memcpy(b + 5, &len, 4);
    memcpy(b + 9, &id, 8);
    if (n) memcpy(b + 17, rest, n);
    b[17 + n] = BN_OP_END;
    if (!bn_apply(b, 18 + n)) printf("FAIL  a change was refused\n");
}
void focus(const char *path) { change(BN_OP_FOCUS, frame_at(path)->id, NULL, 0); }

/* ---- events ---- */

BOOL take_event(double ms, Event *e) {
    busy_since = (LONG)GetTickCount();
    size_t n = bn_next(ms);
    if (!n) return FALSE;
    uint8_t *b = malloc(n);
    if (!b) exit(2);
    bn_read(b, n);
    memset(e, 0, sizeof *e);
    BnIn in = {b, b + n, 0};
    e->kind = bn_u8(&in); e->id = bn_u64(&in); e->time = bn_f64(&in);
    e->a = bn_f64(&in); e->b = bn_f64(&in); e->c = bn_f64(&in); e->d = bn_f64(&in);
    e->mods = bn_u32(&in); e->code = bn_u32(&in);
    BnStr s = bn_str(&in);
    memcpy(e->text, s.p, min(s.len, sizeof e->text - 1));
    if (in.bad || in.p != in.end) { printf("FAIL  an event of %u bytes is not in the right form\n", (unsigned)n); failed++; }
    free(b);
    return TRUE;
}

/* A place is rounded to points. */
const char *said(uint32_t kinds) {
    static const char *const names[] = {"none", "press", "context", "hover", "active", "focus", "key", "pointer", "wheel", "text", "select", "submit", "number", "toggle",
        "scroll", "drag", "files", "drop", "dismiss", "env", "frame", "close", "typed", "link", "locale", "compose", "paste", "loaded"};
    size_t n = 0;
    double end = bn_now() + 3000;
    Event e;
    said_text[0] = 0;
    while (bn_now() < end && take_event(120, &e)) {
        if (e.kind == BN_EV_DROP) e.kind = BN_EV_DROP_TEXT; /* it stands for that */
        if (e.kind >= ARRAYSIZE(names) || !(kinds >> e.kind & 1)) continue;
        for (char *c = e.text; *c; c++) if (*c == '\x1f') *c = '|'; else if (*c == '\x1e') *c = '&'; else if (*c == '\n') *c = '/';
        if (e.kind == BN_EV_KEY && !whole_keys) {
            char *end_of = strchr(e.text, '|');
            if (end_of) end_of = strchr(end_of + 1, '|');
            if (end_of) *end_of = 0;
        }
        char detail[1100] = "";
        switch (e.kind) {
        case BN_EV_LOADED: case BN_EV_PRESS: case BN_EV_HOVER: case BN_EV_ACTIVE: case BN_EV_TOGGLE: case BN_EV_DRAG_OVER: snprintf(detail, sizeof detail, "=%g", e.a); break;
        case BN_EV_NUMBER: case BN_EV_FOCUS: snprintf(detail, sizeof detail, "=%g%s", round(e.a * 10) / 10, e.kind == BN_EV_FOCUS && e.b != 0 ? "!" : ""); break;
        case BN_EV_KEY: snprintf(detail, sizeof detail, "=%s%s%s", e.text, e.a != 0 ? "" : " up", e.b != 0 ? " again" : ""); break;
        case BN_EV_POINTER: snprintf(detail, sizeof detail, "=%u:%g,%g*%g", e.code & 0xff, round(e.a), round(e.b), e.c); break;
        case BN_EV_WHEEL: snprintf(detail, sizeof detail, "=%g,%g%s", e.a, e.b, e.c != 0 ? "~" : ""); break;
        case BN_EV_COMPOSE: snprintf(detail, sizeof detail, "=%s[%g,%g]", e.text, e.a, e.b); break;
        case BN_EV_CONTEXT: case BN_EV_SCROLL: case BN_EV_SELECT: snprintf(detail, sizeof detail, "=%g,%g", round(e.a), round(e.b)); break;
        case BN_EV_DISMISS: if (e.a != 0) snprintf(detail, sizeof detail, "=%s", path_of(strtoull(e.text, NULL, 10))); break;
        case BN_EV_TEXT: case BN_EV_DROP_FILES: case BN_EV_DROP_TEXT: case BN_EV_LINK: case BN_EV_LOCALE: case BN_EV_KEY_TEXT: case BN_EV_PASTE: snprintf(detail, sizeof detail, "=%s", e.text); break;
        case BN_EV_ENV: snprintf(detail, sizeof detail, "=%g,%g,%g:%u", e.a, e.b, e.c, e.mods); break;
        default: break;
        }
        n += (size_t)snprintf(said_text + n, sizeof said_text - n, "%s%s %s%s", n ? "; " : "", names[e.kind], e.kind == BN_EV_ENV || (e.kind == BN_EV_KEY && e.id == 1) ? "window" : path_of(e.id), detail);
        if (e.mods && e.kind != BN_EV_ENV) n += (size_t)snprintf(said_text + n, sizeof said_text - n, " +%u", e.mods);
        if (n > sizeof said_text - 1200) break;
    }
    return said_text;
}

/* ---- the user ---- */

POINT on_screen(double x, double y) {
    POINT p = {(LONG)floor(x * bn_host.scale), (LONG)floor(y * bn_host.scale)};
    ClientToScreen(bn_host.window, &p);
    return p;
}
void send(DWORD flags, double x, double y, DWORD data) {
    INPUT i;
    memset(&i, 0, sizeof i);
    i.type = INPUT_MOUSE;
    if (flags & MOUSEEVENTF_MOVE) {
        POINT p = on_screen(x, y);
        int w = GetSystemMetrics(SM_CXSCREEN), h = GetSystemMetrics(SM_CYSCREEN);
        i.mi.dx = MulDiv(2 * p.x + 1, 32768, w);
        i.mi.dy = MulDiv(2 * p.y + 1, 32768, h);
        flags |= MOUSEEVENTF_ABSOLUTE;
    }
    i.mi.dwFlags = flags;
    i.mi.mouseData = data;
    SendInput(1, &i, sizeof i);
}
void hand_to(double x, double y) { send(MOUSEEVENTF_MOVE, x, y, 0); }
void click_at(double x, double y) {
    /* Never fast enough for a double click by chance. */
    static double last;
    if (bn_now() - last < 550) Sleep((DWORD)(550 - (bn_now() - last)));
    hand_to(x, y);
    send(MOUSEEVENTF_LEFTDOWN, 0, 0, 0);
    send(MOUSEEVENTF_LEFTUP, 0, 0, 0);
    last = bn_now();
}
void middle_of(const char *path, double *x, double *y) {
    const Frame *f = frame_at(path);
    *x = f->x + f->w / 2;
    *y = f->y + f->h / 2;
}
void click(const char *path) { double x, y; middle_of(path, &x, &y); click_at(x, y); }

void key(WORD vk, BOOL up) {
    INPUT i;
    memset(&i, 0, sizeof i);
    i.type = INPUT_KEYBOARD;
    i.ki.wVk = vk;
    static const WORD pad[] = {0x52, 0x4f, 0x50, 0x51, 0x4b, 0x4c, 0x4d, 0x47, 0x48, 0x49};
    i.ki.wScan = vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9 ? pad[vk - VK_NUMPAD0] : (WORD)MapVirtualKeyW(vk, MAPVK_VK_TO_VSC);
    BOOL extended = (vk >= VK_PRIOR && vk <= VK_DOWN) || vk == VK_INSERT || vk == VK_DELETE || vk == VK_APPS;
    i.ki.dwFlags = (up ? KEYEVENTF_KEYUP : 0) | (extended ? KEYEVENTF_EXTENDEDKEY : 0);
    SendInput(1, &i, sizeof i);
}
void type(WORD vk) { key(vk, FALSE); key(vk, TRUE); }
void with(WORD held, WORD vk) { key(held, FALSE); type(vk); key(held, TRUE); }

const char *said_for(double ms, uint32_t kinds) {
    static char all[2000];
    all[0] = 0;
    for (double end = bn_now() + ms; bn_now() < end; Sleep(5)) {
        const char *s = said(kinds);
        size_t n = strlen(all);
        if (*s) snprintf(all + n, sizeof all - n, "%s%s", n ? "; " : "", s);
    }
    return all;
}

BOOL xdotool(const WCHAR *what) {
    WCHAR line[256];
    STARTUPINFOW s;
    PROCESS_INFORMATION p;
    memset(&s, 0, sizeof s);
    s.cb = sizeof s;
    swprintf(line, ARRAYSIZE(line), L"Z:\\usr\\bin\\xdotool %ls", what);
    if (!CreateProcessW(NULL, line, NULL, NULL, FALSE, 0, NULL, NULL, &s, &p)) return FALSE;
    CloseHandle(p.hThread);
    CloseHandle(p.hProcess);
    return TRUE;
}

const char *field_text(const char *path) {
    static char out[1024];
    size_t cursor;
    char *t = bn_edit_text(view_at(path), &cursor);
    snprintf(out, sizeof out, "%s", t);
    for (char *c = out; *c; c++) if (*c == '\n') *c = '/';
    free(t);
    return out;
}
void type_text(const WCHAR *t) {
    for (; *t; t++) for (int up = 0; up < 2; up++) {
        INPUT i;
        memset(&i, 0, sizeof i);
        i.type = INPUT_KEYBOARD;
        i.ki.wScan = *t;
        i.ki.dwFlags = KEYEVENTF_UNICODE | (up ? KEYEVENTF_KEYUP : 0);
        SendInput(1, &i, sizeof i);
    }
}
const char *clipboard(void) {
    static char out[512];
    out[0] = 0;
    if (!OpenClipboard(NULL)) return "(busy)";
    HANDLE h = GetClipboardData(CF_UNICODETEXT);
    const WCHAR *w = h ? GlobalLock(h) : NULL;
    if (w) { char *t = bn_narrow(w, -1); snprintf(out, sizeof out, "%s", t); free(t); GlobalUnlock(h); }
    CloseClipboard();
    return out;
}

/* ---- where things stand ---- */

static BOOL is_turned(BnView *v) {
    BnMatrix m = bn_view_world(v);
    return m.b != 0 || m.c != 0 || m.a != 1 || m.d != 1;
}

static void check_places(void) {
    int turned = 0, off = 0, windows = 0, astray = 0;
    char first[200] = "", stray[200] = "";
    for (int i = 0; i < n_frames; i++) {
        const Frame *f = &frames[i];
        BnView *v = bn_find(f->id);
        if (!v || f->id == 1) continue;
        BnRect r = bn_view_frame(v);
        BnBox own = {0, 0, r.w, r.h}, b = bn_box_of(bn_view_world(v), own);
        if (is_turned(v)) { turned++; continue; }
        if (fabs(b.left - f->x) > 0.02 || fabs(b.top - f->y) > 0.02 || fabs(b.right - b.left - f->w) > 0.02 || fabs(b.bottom - b.top - f->h) > 0.02) {
            if (!off++) snprintf(first, sizeof first, "%s is at %g %g %g %g, not %g %g %g %g", f->path, b.left, b.top, b.right - b.left, b.bottom - b.top, f->x, f->y, f->w, f->h);
        }
        if (!v->control || !v->control->window || v->control->own || !v->control->shown) continue;
        RECT c;
        POINT at = on_screen(f->x, f->y);
        windows++;
        GetWindowRect(v->control->window, &c);
        /* The core puts everything on whole pixels. */
        if (abs(c.left - at.x) > 1 || abs(c.top - at.y) > 1 || fabs(c.right - c.left - f->w * bn_host.scale) > 1.01 || fabs(c.bottom - c.top - f->h * bn_host.scale) > 1.01) {
            if (!astray++) snprintf(stray, sizeof stray, "%s has its window at %ld %ld %ld %ld, not %ld %ld", f->path, c.left, c.top, c.right - c.left, c.bottom - c.top, at.x, at.y);
        }
    }
    char name[160];
    snprintf(name, sizeof name, "%d views stand where the core put them, %d turned ones apart", n_frames - 1 - turned, turned);
    check(name, !off, "%d do not: %s", off, first);
    if (!windows) return;
    snprintf(name, sizeof name, "%d native controls are where their views are", windows);
    check(name, !astray, "%d are not: %s", astray, stray);
}

static BnPixmap copy_window(double x, double y, double w, double h) {
    BnPixmap p = {NULL, 0, 0};
    RECT r = {(LONG)floor(x * bn_host.scale), (LONG)floor(y * bn_host.scale), (LONG)ceil((x + w) * bn_host.scale), (LONG)ceil((y + h) * bn_host.scale)};
    HDC from = GetDC(bn_host.window), to = CreateCompatibleDC(from);
    BITMAPINFO i;
    memset(&i, 0, sizeof i);
    i.bmiHeader.biSize = sizeof i.bmiHeader;
    i.bmiHeader.biWidth = r.right - r.left;
    i.bmiHeader.biHeight = -(r.bottom - r.top);
    i.bmiHeader.biPlanes = 1;
    i.bmiHeader.biBitCount = 32;
    void *bits;
    HBITMAP b = CreateDIBSection(from, &i, DIB_RGB_COLORS, &bits, NULL, 0);
    if (b) {
        HGDIOBJ old = SelectObject(to, b);
        BitBlt(to, 0, 0, r.right - r.left, r.bottom - r.top, from, r.left, r.top, SRCCOPY);
        GdiFlush();
        p.w = r.right - r.left;
        p.h = r.bottom - r.top;
        p.bits = malloc((size_t)p.w * (size_t)p.h * 4);
        if (p.bits) memcpy(p.bits, bits, (size_t)p.w * (size_t)p.h * 4);
        SelectObject(to, old);
        DeleteObject(b);
    }
    DeleteDC(to);
    ReleaseDC(bn_host.window, from);
    return p;
}

/* What the window shows by now, as anyone else sees it. A picture is on its way for a moment. */
BnPixmap on_window(double x, double y, double w, double h) {
    BnPixmap was = copy_window(x, y, w, h);
    for (int i = 0; i < 20; i++) {
        Sleep(12);
        BnPixmap now = copy_window(x, y, w, h);
        BOOL same = was.bits && now.bits && was.w == now.w && was.h == now.h && memcmp(was.bits, now.bits, (size_t)now.w * (size_t)now.h * 4) == 0;
        free(was.bits);
        was = now;
        if (same) break;
    }
    return was;
}

BnPixmap shot(double x, double y, double w, double h) {
    bn_dirty();
    while (bn_next(0)) {}
    return on_window(x, y, w, h);
}

int main(int argc, char **argv) {
    static const struct { const char *page; void (*check)(void); } pages[] = {
        {"controls", page_controls}, {"controls-open", page_open}, {"input", page_input}, {"roles", page_roles}, {"looks", page_looks}, {"images", page_images}, {"text", page_text}, {"canvas", page_canvas}};
    static const struct { const char *page; void (*check)(void); } alone[] = {{"rules", page_rules}, {"attack", page_attack}, {"leaks", page_leaks}, {"window", page_window}, {"life", page_life}, {"hand", page_hand}, {"hebrew", page_hebrew}, {"parts", page_parts}, {"hands", page_hands}};
    if (argc == 3 && strcmp(argv[1], OPENED) == 0) return was_opened(argv[2]);
    if (argc < 3) return 2;
    const char *page = argv[2];
    begin_watch();
    if (argc > 3) rounds = (uint32_t)atoi(argv[3]);
    records = argv[1];
    if (strcmp(page, "start") == 0) {
        page_start();
        printf("%d passed, %d failed\n", passed, failed);
        return failed != 0;
    }
    for (size_t i = 0; i < ARRAYSIZE(alone); i++) {
        if (strcmp(alone[i].page, page) != 0) continue;
        if (!bn_open((const uint8_t *)"Replay", 6, 540, 640)) { printf("FAIL  no window\n"); return 2; }
        alone[i].check();
        bn_close();
        printf("%d passed, %d failed\n", passed, failed);
        return failed != 0;
    }
    DWORD wire_len, frames_len;
    BYTE *wire = load(argv[1], page, "wire", &wire_len);
    char *text = (char *)load(argv[1], page, "frames", &frames_len);
    if (!bn_open((const uint8_t *)"Replay", 6, 540, 640)) { printf("FAIL  no window\n"); return 2; }
    check("the changes were read to their end", page_apply(wire, wire_len) != 0, "bn_apply returned 0");
    read_frames(text);
    int views = 0;
    for (BnView *v = bn_host.stage; v; v = bn_next_in_tree(v, bn_host.stage)) views += v != bn_host.stage;
    check("every view of the core exists once", views == n_frames, "%d views, the core has %d", views, n_frames);
    Event e;
    BOOL env = take_event(3000, &e) && e.kind == BN_EV_FACTS;
    check("the first event tells what surrounds the app", env && strstr(e.text, "languages\x1f"), "kind %u: %s", e.kind, e.text);
    env = take_event(3000, &e) && e.kind == BN_EV_LOCALE;
    WCHAR *tag = bn_wide(e.text, strlen(e.text));
    check("the next one the language", env && IsValidLocaleName(tag), "kind %u: %s", e.kind, e.text);
    free(tag);
    env = take_event(3000, &e) && e.kind == BN_EV_ENV;
    check("and the one after that the size", env && e.a == 540 && e.b == 640 && e.c > 0, "kind %u: %g x %g at %g", e.kind, e.a, e.b, e.c);
    SetForegroundWindow(bn_host.window);
    hand_to(538, 638);
    said(ANY);
    check_places();
    for (size_t i = 0; i < ARRAYSIZE(pages); i++) if (strcmp(pages[i].page, page) == 0) pages[i].check();
    bn_close();
    printf("%d passed, %d failed\n", passed, failed);
    free(wire);
    free(text);
    return failed != 0;
}
