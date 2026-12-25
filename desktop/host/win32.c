/* Ported from nsh crates/nsh-platform-windows/src/window.rs and system.rs (Apache-2.0, Copyright
 * 2026 Longbridge), changed.
 *
 * Win32 host: the window, the event queue, waiting, and the changes the core sends. See
 * native_host.h for the interface and win32_host.h for the other files. */
#include "win32_host.h"
#include <dwmapi.h>
#include <math.h>
#include <ole2.h>
#include <shellapi.h>
#include <shlwapi.h>
#include <stdio.h>

BnHost bn_host;

enum { MSG_WAKE = WM_APP + 0x61, TIMER_MODAL = 0x6261, TIMER_BLINK, TIMER_RETRY, TIMER_HELD };
enum { BUCKETS = 4096 };
/* Deeper trees than this are refused, as in the other hosts: they are drawn and searched by recursion. */
enum { MOST_DEEP = 1000, STACK = 16 << 20 };

static BnView *table[BUCKETS];
static LARGE_INTEGER clock_start, clock_rate;
static uint64_t births;
static BOOL removed;  /* some view went during these changes */
BOOL bn_focus_given;

/* ---- small things ---- */

void *bn_alloc(size_t n) {
    void *p = calloc(1, n ? n : 1);
    if (!p) abort();
    return p;
}

WCHAR *bn_wide(const char *utf8, size_t len) {
    int n = len ? MultiByteToWideChar(CP_UTF8, 0, utf8, (int)len, NULL, 0) : 0;
    WCHAR *w = bn_alloc(((size_t)n + 1) * sizeof *w);
    if (n) MultiByteToWideChar(CP_UTF8, 0, utf8, (int)len, w, n);
    return w;
}

char *bn_narrow(const WCHAR *text, int len) {
    if (len < 0) len = (int)wcslen(text);
    int n = len ? WideCharToMultiByte(CP_UTF8, 0, text, len, NULL, 0, NULL, NULL) : 0;
    char *s = bn_alloc((size_t)n + 1);
    if (n) WideCharToMultiByte(CP_UTF8, 0, text, len, s, n, NULL, NULL);
    return s;
}

double bn_now(void) {
    LARGE_INTEGER t;
    if (!clock_rate.QuadPart) {
        QueryPerformanceFrequency(&clock_rate);
        QueryPerformanceCounter(&clock_start);
    }
    QueryPerformanceCounter(&t);
    return (double)(t.QuadPart - clock_start.QuadPart) * 1000 / (double)clock_rate.QuadPart;
}

/* ---- the tree ---- */

static BnView **bucket(uint64_t id) { return &table[(id * 0x9e3779b97f4a7c15u) >> 52]; }

BnView *bn_find(uint64_t id) {
    for (BnView *v = id ? *bucket(id) : NULL; v; v = v->hash_next) if (v->id == id) return v;
    return NULL;
}

static void unlink_view(BnView *v) {
    BnView *p = v->parent;
    if (!p) return;
    if (v->prev) v->prev->next = v->next; else p->first = v->next;
    if (v->next) v->next->prev = v->prev; else p->last = v->prev;
    v->parent = v->prev = v->next = NULL;
}

static void link_view(BnView *v, BnView *p, BnView *after) {
    v->parent = p;
    v->prev = after;
    v->next = after ? after->next : p->first;
    if (v->next) v->next->prev = v; else p->last = v;
    if (after) after->next = v; else p->first = v;
}

BnView *bn_next_in_tree(BnView *v, const BnView *root) {
    if (v->first) return v->first;
    while (v != root && !v->next) v = v->parent;
    return v == root ? NULL : v->next;
}

BOOL bn_within(const BnView *v, const BnView *root) {
    while (v && v != root) v = v->parent;
    return v != NULL;
}

BOOL bn_enabled(const BnView *v) {
    for (; v; v = v->parent) if (v->wants & BN_DISABLED) return FALSE;
    return TRUE;
}

static void remove_view(BnView *v) {
    if (!v) return;
    while (v->last) remove_view(v->last);
    bn_forget(v);
    bn_drop_forget(v);
    bn_access_gone(v);
    for (BnView **at = bucket(v->id); *at; at = &(*at)->hash_next) if (*at == v) { *at = v->hash_next; break; }
    unlink_view(v);
    bn_view_free(v);
    removed = TRUE;
}

/* ---- the queue ---- */

/* `born` tells the view from a later one with the same id. */
typedef struct Queued { struct Queued *next; BnEvent ev; char *text; double time; uint64_t born; } Queued;
static Queued *first, *last;
static uint8_t *current; /* the event bn_next returned */
static size_t current_len;
static volatile LONG woken;

/* Only the last of these matters while the app has not looked yet. */
static BOOL replaces(const BnEvent *a, const BnEvent *b) {
    if (a->kind != b->kind || a->id != b->id) return FALSE;
    if (a->kind == BN_EV_POINTER) return a->code == b->code && a->d == b->d && (a->code & 0xff) != 0 && (a->code & 0xff) != 2 && (a->code & 0xff) != 3;
    if (a->kind == BN_EV_SCROLLING) return a->code == b->code;
    return a->kind == BN_EV_OFFER || a->kind == BN_EV_CARET || a->kind == BN_EV_COMPOSING || a->kind == BN_EV_SCROLL || a->kind == BN_EV_ENV || a->kind == BN_EV_FRAME || a->kind == BN_EV_TEXT || a->kind == BN_EV_NUMBER || a->kind == BN_EV_SELECT;
}

/* What only the user can bring about, never a change that the app makes. */
static BOOL is_users(uint8_t kind) {
    return kind == BN_EV_TEXT || kind == BN_EV_SELECT || kind == BN_EV_NUMBER || kind == BN_EV_TOGGLE || kind == BN_EV_PRESS || kind == BN_EV_SUBMIT;
}

void bn_push(BnEvent ev) {
    Queued *q = last;
    if (!bn_host.window || (bn_host.applying && is_users(ev.kind))) return;
    if (q && replaces(&q->ev, &ev)) {
        free(q->text);
    } else {
        q = bn_alloc(sizeof *q);
        if (last) last->next = q; else first = q;
        last = q;
    }
    q->ev = ev;
    q->text = NULL;
    if (ev.text) {
        q->text = bn_alloc(strlen(ev.text) + 1);
        strcpy(q->text, ev.text);
    }
    BnView *v = bn_find(ev.id);
    q->born = v ? v->born : 0;
    q->time = ev.time > 0 ? ev.time : bn_now();
}

static int handling; /* messages, one inside of the other */

double bn_message_time(void) {
    static double last_told;
    double now = bn_now(), age = handling ? (double)(DWORD)(GetTickCount() - (DWORD)GetMessageTime()) : 0;
    /* One that a program sent has the time of the one before it. */
    if (age > 1000) age = 0;
    return last_told = max(min(now, last_told), now - age);
}

BOOL bn_is_waiting(const BnView *v, uint8_t kind) {
    for (const Queued *q = first; q; q = q->next) if (q->ev.kind == kind && q->born == v->born) return TRUE;
    return FALSE;
}

/* Drops the events of views that have gone. */
static void sweep(void) {
    Queued **at = &first;
    last = NULL;
    while (*at) {
        Queued *q = *at;
        BnView *v = q->born ? bn_find(q->ev.id) : NULL;
        if (!q->born || (v && v->born == q->born)) { last = q; at = &q->next; continue; }
        *at = q->next;
        free(q->text);
        free(q);
    }
}

static BOOL take(void) {
    Queued *q = first;
    free(current);
    current = NULL;
    current_len = 0;
    if (!q) return FALSE;
    first = q->next;
    if (!first) last = NULL;
    uint32_t len = q->text ? (uint32_t)strlen(q->text) : 0;
    uint8_t *p = current = bn_alloc(BN_EVENT_HEAD + (size_t)len);
    const struct { const void *from; size_t n; } parts[] = {
        {&q->ev.kind, 1}, {&q->ev.id, 8}, {&q->time, 8}, {&q->ev.a, 8}, {&q->ev.b, 8}, {&q->ev.c, 8}, {&q->ev.d, 8},
        {&q->ev.mods, 4}, {&q->ev.code, 4}, {&len, 4}, {q->text ? q->text : "", len}};
    for (size_t i = 0; i < ARRAYSIZE(parts); i++) { memcpy(p, parts[i].from, parts[i].n); p += parts[i].n; }
    current_len = (size_t)(p - current);
    if (q->ev.kind == BN_EV_KEY && q->ev.a != 0) bn_tab(BN_TAB_TAKEN, q->text, q->ev.mods);
    free(q->text);
    free(q);
    return TRUE;
}

void bn_read(uint8_t *out, size_t cap) {
    if (current) memcpy(out, current, min(cap, current_len));
}

/* ---- pictures and time ---- */

static BOOL ticking, frame_wanted, shown;
static BOOL filled; /* there is something to show */
static BOOL grown;  /* the window is to be shown as large as the screen */
static BOOL kept_back; /* it is not to be shown before somebody says so */
static double last_tick, frame_ms = 1000.0 / 60;
static BOOL drawn_since_tick;

/* One dot of the window is enough to be asked for a picture, and tells such a request from one of
 * Windows, which names what it has uncovered. */
static const RECT one_dot = {0, 0, 1, 1};

void bn_ask_paint(void) {
    if (bn_host.dirty) return;
    bn_host.dirty = TRUE;
    if (bn_host.window) InvalidateRect(bn_host.window, &one_dot, FALSE);
}

void bn_dirty(void) {
    bn_damage_all();
    bn_ask_paint();
}

void bn_want_tick(void) { ticking = TRUE; }

void bn_want_frame(void) {
    if (!bn_host.window) return;
    frame_wanted = TRUE;
    ticking = TRUE;
}

static BOOL out_of_sight(void) { return IsIconic(bn_host.window) || !IsWindowVisible(bn_host.window); }

/* When the next tick is due. Showing a picture waits for the screen, so after one the next step
 * follows at once; without one, or where showing does not wait, the clock paces. */
static double tick_at(void) {
    double wait = drawn_since_tick ? frame_ms * 0.6 : frame_ms;
    if (out_of_sight()) wait = 100;
    return last_tick + wait;
}

static void tick(void) {
    double now = bn_now();
    BOOL more = FALSE;
    if (!ticking || !bn_host.window || now < tick_at()) return;
    last_tick = now;
    drawn_since_tick = FALSE;
    ticking = FALSE;
    for (BnView *v = bn_host.stage; v; v = bn_next_in_tree(v, bn_host.stage)) {
        if (v->easing || bn_scroll_moves(v)) more |= bn_view_step(v, now);
        if (v->control && bn_control_moves(v) && bn_in_sight(v)) { more = TRUE; bn_redraw(v); }
    }
    more |= bn_touch_step(now);
    if (more) ticking = TRUE;
    if (frame_wanted) {
        frame_wanted = FALSE;
        BnEvent e = {.kind = BN_EV_FRAME};
        bn_push(e);
    }
}

/* ---- waiting ----
 *
 * Messages are handled on a fiber of their own. While the user moves or sizes the window, or has its
 * menu open, Windows runs a loop inside of one message; from there the fiber can still go back to
 * the app, which draws and lays out all the while. Its stack is large enough for the deepest tree,
 * which that of the program need not be, so pictures are drawn there only. */

static void *main_fiber, *pump_fiber;
static double deadline;
static BOOL polled, modal;

static void paint_now(void) {
    static BOOL painting;
    if (painting || !bn_host.window || !bn_host.dirty) return;
    if (bn_host.applying || (pump_fiber && GetCurrentFiber() != pump_fiber)) {
        /* Not now, so Windows has to ask again. */
        bn_host.dirty = FALSE;
        bn_ask_paint();
        return;
    }
    /* A window that is put away shows nothing, and is painted whole when it comes back. */
    if (IsIconic(bn_host.window) || kept_back) { bn_host.dirty = FALSE; return; }
    painting = TRUE;
    bn_host.dirty = FALSE;
    /* The graphics card can go away for a while, as when its driver is updated. */
    if (!bn_paint()) SetTimer(bn_host.window, TIMER_RETRY, 100, NULL);
    drawn_since_tick = TRUE;
    painting = FALSE;
    /* What lies under a resting pointer may be another view now. */
    bn_recheck_pointer();
}

void bn_blink_after(double ms) {
    if (!bn_host.window) return;
    if (ms < 0) KillTimer(bn_host.window, TIMER_BLINK);
    else SetTimer(bn_host.window, TIMER_BLINK, (UINT)max(ms, 10), NULL);
}

static BOOL ready(void) {
    if (first) return TRUE;
    if (InterlockedCompareExchange(&woken, 0, 0)) return TRUE;
    return deadline >= 0 && bn_now() >= deadline;
}

void bn_in_loop(BOOL on) {
    modal = on;
    if (on) SetTimer(bn_host.window, TIMER_MODAL, 10, NULL);
    else KillTimer(bn_host.window, TIMER_MODAL);
}

/* Lets the app handle what has come in, from within a message. */
void bn_yield(void) {
    if (pump_fiber && GetCurrentFiber() == pump_fiber && ready()) SwitchToFiber(main_fiber);
}

/* How the window lay before it filled the screen. */
static WINDOWPLACEMENT framed;

static void show_window(void) {
    if (shown || kept_back || !filled || !bn_host.window) return;
    shown = TRUE;
    if (grown && bn_is_fullscreen()) { grown = FALSE; framed.showCmd = SW_SHOWMAXIMIZED; }
    /* The first picture is there before the window is. */
    bn_dirty();
    paint_now();
    ShowWindow(bn_host.window, grown ? SW_SHOWMAXIMIZED : SW_SHOWNORMAL);
    bn_dirty();
}

/* Handles what is there; without anything to handle it waits, unless `polling`. */
static void step(BOOL polling) {
    MSG m;
    if (PeekMessageW(&m, NULL, 0, 0, PM_REMOVE)) {
        TranslateMessage(&m);
        DispatchMessageW(&m);
        bn_access_tell();
        tick();
        /* That comes when nothing else is left, and drawing may ask for more of it. */
        if (polling && m.message == WM_PAINT) polled = TRUE;
        return;
    }
    tick();
    if (polling) { polled = TRUE; return; }
    /* Windows does not ask a window for its picture that nobody can see. */
    if (bn_host.dirty && bn_host.window && !IsWindowVisible(bn_host.window)) bn_host.dirty = FALSE;
    if (ready() || bn_host.dirty) return;
    double now = bn_now(), until = deadline;
    if (ticking && bn_host.window && (until < 0 || tick_at() < until)) until = tick_at();
    DWORD ms = until < 0 ? INFINITE : (DWORD)ceil(min(max(until - now, 0), 1e6));
    static HANDLE timer;
    if (!timer) {
        timer = CreateWaitableTimerExW(NULL, NULL, 2 /* high resolution */, TIMER_ALL_ACCESS);
        if (!timer) timer = CreateWaitableTimerW(NULL, FALSE, NULL);
    }
    LARGE_INTEGER due;
    due.QuadPart = -(LONGLONG)(max(until - now, 0) * 10000) - 1;
    if (until >= 0 && until - now < 100 && timer && SetWaitableTimer(timer, &due, 0, NULL, NULL, FALSE)) MsgWaitForMultipleObjectsEx(1, &timer, ms + 20, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
    else MsgWaitForMultipleObjectsEx(0, NULL, ms, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
}

static BOOL polling_only;

static void CALLBACK pump(void *arg) {
    (void)arg;
    for (;;) {
        show_window();
        step(polling_only);
        if (ready() || (polling_only && polled)) SwitchToFiber(main_fiber);
    }
}

size_t bn_next(double ms) {
    bn_tab(BN_TAB_OVER, NULL, 0);
    bn_access_tell();
    if (isnan(ms)) ms = 0;
    if (first) return take() ? current_len : 0;
    deadline = ms < 0 ? -1 : bn_now() + ms;
    polling_only = ms == 0;
    if (!main_fiber) {
        main_fiber = IsThreadAFiber() ? GetCurrentFiber() : ConvertThreadToFiberEx(NULL, FIBER_FLAG_FLOAT_SWITCH);
        if (main_fiber) pump_fiber = CreateFiberEx(0, STACK, FIBER_FLAG_FLOAT_SWITCH, pump, NULL);
    }
    polled = FALSE;
    while (!first && !InterlockedCompareExchange(&woken, 0, 1)) {
        if (polled || (ms > 0 && bn_now() >= deadline)) break;
        /* A loop inside of a message never says that nothing is left, so it gets one turn. */
        polled = modal && polling_only;
        if (pump_fiber) SwitchToFiber(pump_fiber);
        else { show_window(); step(polling_only); }
    }
    return take() ? current_len : 0;
}

void bn_wake(void) {
    InterlockedExchange(&woken, 1);
    HWND w = bn_host.window;
    if (w) PostMessageW(w, MSG_WAKE, 0, 0);
}

/* ---- surroundings ---- */

static DWORD setting(const WCHAR *key, const WCHAR *name, DWORD otherwise) {
    DWORD v = otherwise, size = sizeof v;
    if (RegGetValueW(HKEY_CURRENT_USER, key, name, RRF_RT_REG_DWORD, NULL, &v, &size) != ERROR_SUCCESS) return otherwise;
    return v;
}

uint32_t bn_system_color(int which) {
    COLORREF c = GetSysColor(which);
    return (uint32_t)GetRValue(c) << 24 | (uint32_t)GetGValue(c) << 16 | (uint32_t)GetBValue(c) << 8 | 0xff;
}

uint32_t bn_ink(void) { return bn_host.contrast ? bn_system_color(COLOR_WINDOWTEXT) : bn_host.dark ? 0xffffffff : 0x1a1a1aff; }
uint32_t bn_ground(void) { return bn_host.contrast ? bn_system_color(COLOR_WINDOW) : bn_host.dark ? 0x202020ff : 0xffffffff; }

/* Windows' own menus, that of the window's title bar among them, follow the app only if they are told. The two functions
 * have no names, and are there from version 1903 on, which is build 18362; before that 135 took a yes or no. */
static void theme_menus(BOOL dark) {
    static int (WINAPI *prefer)(int);
    static void (WINAPI *flush)(void);
    static int now = -1;
    enum { SETS = 135, FLUSHES = 136, DARK = 2, LIGHT = 3, SINCE = 18362 };
    if (now == dark) return;
    if (now < 0) {
        HMODULE m = bn_build() >= SINCE ? LoadLibraryExW(L"uxtheme.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32) : NULL;
        FARPROC p = m ? GetProcAddress(m, MAKEINTRESOURCEA(SETS)) : NULL, f = m ? GetProcAddress(m, MAKEINTRESOURCEA(FLUSHES)) : NULL;
        if (p && f) { memcpy(&prefer, &p, sizeof prefer); memcpy(&flush, &f, sizeof flush); }
    }
    now = dark;
    if (!prefer) return;
    prefer(dark ? DARK : LIGHT);
    flush();
}

static uint8_t own_side; /* 1 if the app has a language of its own that starts at the left, 2 at the right */

static void read_settings(void) {
    HIGHCONTRASTW c;
    memset(&c, 0, sizeof c);
    c.cbSize = sizeof c;
    BOOL moves = TRUE;
    DWORD layout = 0;
    bn_host.contrast = SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof c, &c, 0) && c.dwFlags & HCF_HIGHCONTRASTON;
    bn_host.system_dark = !bn_host.contrast && setting(L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", L"AppsUseLightTheme", 1) == 0;
    if (bn_host.contrast) {
        COLORREF w = GetSysColor(COLOR_WINDOW);
        bn_host.system_dark = GetRValue(w) + GetGValue(w) + GetBValue(w) < 384;
    }
    /* With high contrast the colors are the user's, whatever the app wants. */
    bn_host.dark = bn_host.appearance && !bn_host.contrast ? bn_host.appearance == 2 : bn_host.system_dark;
    bn_host.still = SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &moves, 0) && !moves;
    bn_host.system_rtl = GetLocaleInfoW(MAKELCID(GetUserDefaultUILanguage(), SORT_DEFAULT), LOCALE_IREADINGLAYOUT | LOCALE_RETURN_NUMBER, (WCHAR *)&layout, sizeof layout / sizeof(WCHAR)) && layout == 1;
    bn_host.rtl = own_side ? own_side == 2 : bn_host.system_rtl;
    if (bn_host.window) {
        BOOL dark = bn_host.dark;
        theme_menus(dark);
        if (FAILED(DwmSetWindowAttribute(bn_host.window, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof dark))) DwmSetWindowAttribute(bn_host.window, 19, &dark, sizeof dark);
    }
}

static int font_changes;

/* Whether fingers are the main way to use this computer: a tablet, or a laptop turned into one. */
static BOOL by_touch(void) {
    return GetSystemMetrics(SM_DIGITIZER) & NID_INTEGRATED_TOUCH && !GetSystemMetrics(SM_CONVERTIBLESLATEMODE) && !GetSystemMetrics(SM_SYSTEMDOCKED);
}

static BnEvent sent; /* the last BN_EV_ENV, none before the first one */

static void push_env(void) {
    static uint32_t state; /* how it lies when it is not put away */
    if (!bn_host.window) return;
    BnEvent e = {.kind = BN_EV_ENV, .a = bn_host.width / (double)bn_host.scale, .b = bn_host.height / (double)bn_host.scale, .c = bn_host.scale, .d = font_changes, .code = BN_OS_WINDOWS};
    e.mods = (bn_host.system_dark ? BN_ENV_DARK : 0u) | (bn_host.still ? BN_ENV_LESS_MOTION : 0u) | (bn_host.contrast ? BN_ENV_CONTRAST : 0u) | (bn_host.system_rtl ? BN_ENV_RTL : 0u) |
        (bn_host.active ? BN_ENV_ACTIVE : 0u) | (by_touch() ? BN_ENV_TOUCH : 0u) | BN_ENV_CORE_KEYS;
    BOOL small = IsIconic(bn_host.window);
    if (!small) state = bn_is_fullscreen() ? BN_ENV_FULLSCREEN : IsZoomed(bn_host.window) ? BN_ENV_MAXIMIZED : 0u;
    e.mods |= state | (small ? BN_ENV_MINIMIZED : 0u);
    if (sent.kind && sent.a == e.a && sent.b == e.b && sent.c == e.c && sent.d == e.d && sent.mods == e.mods) return;
    sent = e;
    bn_push(e);
}

static void settings_changed(BOOL fonts) {
    read_settings();
    if (bn_text_settings(fonts) || fonts) font_changes++;
    bn_controls_settings();
    bn_host.applying++;
    for (BnView *v = bn_host.stage; v; v = bn_next_in_tree(v, bn_host.stage)) {
        /* Text without a font or color of its own follows the system's. */
        if (v->content && (v->kind == BN_KIND_TEXT || v->kind == BN_KIND_INPUT)) {
            size_t n = v->content_len;
            if (v->edit) { BnIn in = {v->content, v->content + n, 0}; bn_edit_again(v, &in); continue; }
            uint8_t *copy = bn_alloc(n + 1);
            memcpy(copy, v->content, n);
            bn_view_set_content(v, copy, n);
            free(copy);
        }
        BN_FREE(v->drawing);
    }
    bn_host.applying--;
    bn_host.dirty = FALSE;
    bn_dirty();
    bn_facts_settings(FALSE);
    push_env();
}

/* ---- the window ---- */

/* A program that has no icon of its own takes the one in `icon.ico` beside it, for the title, the
 * taskbar and Alt+Tab. */
static void set_icon(HWND w) {
    static HICON icons[2];
    static UINT made_for;
    WCHAR path[MAX_PATH + 16];
    DWORD n = GetModuleFileNameW(NULL, path, MAX_PATH);
    if (LoadIconW(GetModuleHandleW(NULL), MAKEINTRESOURCEW(1)) || !n || n >= MAX_PATH) return;
    if (made_for != bn_host.dpi) {
        PathRemoveFileSpecW(path);
        wcscat(path, L"\\icon.ico");
        for (int big = 0; big < 2; big++) {
            int side = GetSystemMetricsForDpi(big ? SM_CXICON : SM_CXSMICON, bn_host.dpi);
            HICON was = icons[big];
            icons[big] = LoadImageW(NULL, path, IMAGE_ICON, side, side, LR_LOADFROMFILE);
            SendMessageW(w, WM_SETICON, (WPARAM)(big ? ICON_BIG : ICON_SMALL), (LPARAM)icons[big]);
            if (was) DestroyIcon(was);
        }
        made_for = bn_host.dpi;
        return;
    }
    for (int big = 0; big < 2; big++) SendMessageW(w, WM_SETICON, (WPARAM)(big ? ICON_BIG : ICON_SMALL), (LPARAM)icons[big]);
}

/* Nobody sees the window: what can be made again is given back, and so is the memory that the program
 * does not touch until then. */
static void rest(void) {
    bn_gfx_trim();
    for (BnView *v = bn_host.stage; v; v = bn_next_in_tree(v, bn_host.stage)) BN_FREE(v->drawing);
    HeapCompact(GetProcessHeap(), 0);
    SetProcessWorkingSetSize(GetCurrentProcess(), (SIZE_T)-1, (SIZE_T)-1);
}

/* A program for the desktop has no other way to say why it ends. */
static void say_why(const WCHAR *title, const WCHAR *text) {
    USEROBJECTFLAGS f = {FALSE, FALSE, 0};
    DWORD n;
    if (!GetUserObjectInformationW(GetProcessWindowStation(), UOI_FLAGS, &f, sizeof f, &n) || !(f.dwFlags & WSF_VISIBLE)) return; /* nobody would ever close it */
    MessageBoxW(NULL, text, *title ? title : L"Error", MB_OK | MB_ICONERROR | MB_SETFOREGROUND);
}

static void resized(HWND w) {
    RECT r;
    GetClientRect(w, &r);
    if (IsIconic(w) || r.right <= 0 || r.bottom <= 0) return;
    float scale = (float)bn_host.dpi / 96;
    if (bn_host.width == r.right && bn_host.height == r.bottom && bn_host.scale == scale) return;
    if (bn_host.scale != scale) bn_controls_settings();
    bn_host.width = r.right;
    bn_host.height = r.bottom;
    bn_host.scale = scale;
    HDC dc = GetDC(w);
    int rate = dc ? GetDeviceCaps(dc, VREFRESH) : 0;
    if (dc) ReleaseDC(w, dc);
    frame_ms = 1000.0 / (rate > 1 ? rate : 60);
    push_env();
    bn_dirty();
}

static BOOL away; /* the window was put away */
static BOOL laying; /* the app moves it */

/* ---- the end of the session ----
 *
 * Windows asks each window whether the user may log out, and tells it when that happens. The app hears the
 * question as BN_EV_CLOSE and answers before the message does: from here the fiber goes back to it. Windows
 * itself waits five seconds. */

enum { MOST_HELD = 110000, LAST_WORDS = 4500, SETTLES = 500 };
static int answer = -1; /* what the app said: BN_WAIT, BN_STAY, or nothing yet */
static BOOL asking;     /* Windows waits for that */
static BOOL held;       /* it was asked, has asked for time, and has not said more yet */

/* Whatever the app still did about it is over, or took too long. */
static void let_go(HWND w) {
    held = FALSE;
    KillTimer(w, TIMER_HELD);
    ShutdownBlockReasonDestroy(w);
}

/* Whether what comes in can go to the app from here. */
static BOOL on_pump(void) { return pump_fiber && GetCurrentFiber() == pump_fiber; }

/* Lets the app work off what is queued, for `ms` at most; whether it did. It has nothing more to say about it then. */
static BOOL work_off(HWND w, DWORD ms) {
    ULONGLONG until = GetTickCount64() + ms;
    while (first && bn_host.window == w && on_pump() && GetTickCount64() < until) SwitchToFiber(main_fiber);
    return !first;
}

static BOOL may_end(HWND w, LPARAM how) {
    /* An installer wants to replace the program, or there is no time: neither can be held up. */
    BOOL must = (how & (ENDSESSION_CLOSEAPP | ENDSESSION_CRITICAL)) != 0;
    /* It is still busy with the same question. */
    if (held && !must) return FALSE;
    if (!must) {
        /* Another app or the user can still say no, so nothing ends yet. */
        BnEvent e = {.kind = BN_EV_CLOSE, .code = BN_CLOSE_LOGOUT, .a = 1};
        answer = -1;
        asking = TRUE;
        bn_push(e);
        BOOL heard = work_off(w, LAST_WORDS);
        asking = FALSE;
        if (bn_host.window != w) return TRUE;
        if (answer == BN_STAY) return FALSE;
        if (answer == BN_WAIT || !heard) {
            /* The user reads this beside the name of the app, and can wait or end it all the same. */
            ShutdownBlockReasonCreate(w, L"This app is still saving.");
            SetTimer(w, TIMER_HELD, MOST_HELD, NULL);
            held = TRUE;
            return FALSE;
        }
    }
    /* What the app does when nobody sees it any more it does now, as the end can come at any time. */
    bn_session_ends(TRUE);
    work_off(w, SETTLES);
    return TRUE;
}

/* `now`: when this returns the program may be over. Otherwise somebody else said no. */
static void end_session(HWND w, BOOL now) {
    if (!now) { bn_session_ends(FALSE); return; }
    BnEvent e = {.kind = BN_EV_CLOSE, .code = BN_CLOSE_LOGOUT, .a = 2};
    ULONGLONG until = GetTickCount64() + LAST_WORDS;
    bn_session_ends(TRUE);
    bn_push(e);
    /* It can take its time to save, up to a point. */
    while (bn_host.window == w && on_pump() && GetTickCount64() < until) {
        if (ready()) SwitchToFiber(main_fiber); else Sleep(5);
    }
}

static LRESULT handle(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    LRESULT out = 0;
    float s = bn_host.scale;
    if (!bn_host.window || w != bn_host.window) return DefWindowProcW(w, msg, wp, lp);
    switch (msg) {
    case WM_CLOSE: {
        BnEvent e = {.kind = BN_EV_CLOSE, .code = BN_CLOSE_WINDOW};
        bn_push(e); /* the app closes the window with bn_close */
        break;
    }
    case WM_QUERYENDSESSION: out = may_end(w, lp); break;
    case WM_ENDSESSION: end_session(w, wp != 0); break;
    case WM_WINDOWPOSCHANGED:
        out = DefWindowProcW(w, msg, wp, lp);
        if (((const WINDOWPOS *)lp)->flags & (SWP_SHOWWINDOW | SWP_HIDEWINDOW)) bn_life_changed();
        break;
    case BN_MSG_NETWORK: case WM_TIMECHANGE: case WM_WTSSESSION_CHANGE: case WM_POWERBROADCAST:
        if (!bn_facts_message(msg, wp, lp)) return DefWindowProcW(w, msg, wp, lp);
        out = 1;
        break;
    case WM_ERASEBKGND: out = 1; break;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        BeginPaint(w, &ps);
        EndPaint(w, &ps);
        /* Another window may have been over it, so it is drawn even if nothing changed. */
        if (!EqualRect(&ps.rcPaint, &one_dot)) {
            BnBox bare = {(float)ps.rcPaint.left / s, (float)ps.rcPaint.top / s, (float)ps.rcPaint.right / s, (float)ps.rcPaint.bottom / s};
            bn_damage(bare);
            bn_host.dirty = TRUE;
        }
        paint_now();
        break;
    }
    case WM_SIZE:
        resized(w);
        bn_life_changed();
        if (wp == SIZE_MINIMIZED) { away = TRUE; push_env(); rest(); break; }
        if (away) bn_dirty();
        away = FALSE;
        push_env();
        /* The app lays out for the new size before the window shows it. */
        bn_yield();
        paint_now();
        break;
    case WM_DPICHANGED: {
        const RECT *r = (const RECT *)lp;
        bn_host.dpi = max(HIWORD(wp), 48);
        set_icon(w);
        /* Where the app itself put it, it has the size for this screen already. */
        if (!laying) SetWindowPos(w, NULL, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
        resized(w);
        break;
    }
    case WM_ENTERSIZEMOVE: case WM_ENTERMENULOOP:
        bn_in_loop(TRUE);
        break;
    case WM_EXITSIZEMOVE: case WM_EXITMENULOOP:
        bn_in_loop(FALSE);
        break;
    case WM_TIMER:
        if (wp == TIMER_MODAL) tick();
        else if (wp == TIMER_BLINK) { if (!bn_host.focus || !bn_edit_blink(bn_host.focus)) KillTimer(w, TIMER_BLINK); }
        else if (wp == TIMER_RETRY) { KillTimer(w, TIMER_RETRY); bn_dirty(); }
        else if (wp == TIMER_HELD) let_go(w);
        else return DefWindowProcW(w, msg, wp, lp);
        break;
    case WM_ACTIVATE:
        bn_host.active = LOWORD(wp) != WA_INACTIVE;
        push_env();
        /* Leaves the focus where it was among the controls. */
        if (LOWORD(wp) != WA_INACTIVE && !HIWORD(wp)) bn_window_focus(TRUE);
        break;
    case WM_SETFOCUS: bn_window_focus(TRUE); break;
    case WM_KILLFOCUS: if (!wp || !IsChild(w, (HWND)wp)) bn_window_focus(FALSE); break;
    case WM_SETTINGCHANGE: case WM_THEMECHANGED: case WM_SYSCOLORCHANGE: case WM_DWMCOLORIZATIONCOLORCHANGED: case WM_FONTCHANGE:
        settings_changed(msg == WM_FONTCHANGE);
        out = DefWindowProcW(w, msg, wp, lp);
        break;
    case WM_MOUSEMOVE: bn_mouse_move((float)(short)LOWORD(lp) / s, (float)(short)HIWORD(lp) / s); break;
    case WM_MOUSELEAVE: bn_mouse_leave(); break;
    case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK: bn_mouse_down(0, (float)(short)LOWORD(lp) / s, (float)(short)HIWORD(lp) / s); break;
    case WM_MBUTTONDOWN: case WM_MBUTTONDBLCLK: bn_mouse_down(1, (float)(short)LOWORD(lp) / s, (float)(short)HIWORD(lp) / s); break;
    case WM_RBUTTONDOWN: case WM_RBUTTONDBLCLK: bn_mouse_down(2, (float)(short)LOWORD(lp) / s, (float)(short)HIWORD(lp) / s); break;
    case WM_LBUTTONUP: bn_mouse_up(0, (float)(short)LOWORD(lp) / s, (float)(short)HIWORD(lp) / s); break;
    case WM_MBUTTONUP: bn_mouse_up(1, (float)(short)LOWORD(lp) / s, (float)(short)HIWORD(lp) / s); break;
    case WM_RBUTTONUP: bn_mouse_up(2, (float)(short)LOWORD(lp) / s, (float)(short)HIWORD(lp) / s); break;
    case WM_CAPTURECHANGED: if ((HWND)lp != w) bn_mouse_lost(); break;
    case WM_XBUTTONDOWN: case WM_XBUTTONDBLCLK: case WM_XBUTTONUP: {
        int button = HIWORD(wp) == XBUTTON2 ? 4 : 3;
        (msg == WM_XBUTTONUP ? bn_mouse_up : bn_mouse_down)(button, (float)(short)LOWORD(lp) / s, (float)(short)HIWORD(lp) / s);
        out = 1;
        break;
    }
    case WM_APPCOMMAND:
        if (!bn_command_key(GET_APPCOMMAND_LPARAM(lp), GET_DEVICE_LPARAM(lp) == FAPPCOMMAND_KEY)) return DefWindowProcW(w, msg, wp, lp);
        out = 1;
        break;
    case WM_POINTERDOWN: case WM_POINTERUPDATE: case WM_POINTERUP: case WM_POINTERCAPTURECHANGED:
        if (!bn_pointer_message(w, msg, wp, lp)) return DefWindowProcW(w, msg, wp, lp);
        break;
    case WM_POINTERLEAVE: {
        POINTER_INPUT_TYPE type = PT_POINTER;
        if (GetPointerType(LOWORD(wp), &type) && type == PT_PEN) bn_mouse_leave();
        return DefWindowProcW(w, msg, wp, lp);
    }
    case WM_MOUSEWHEEL: case WM_MOUSEHWHEEL: {
        POINT p = {(short)LOWORD(lp), (short)HIWORD(lp)};
        ScreenToClient(w, &p);
        int turn = (short)HIWORD(wp);
        double n = turn / (double)WHEEL_DELTA;
        /* A touchpad or a fine wheel sends parts of a notch, which can come to a whole one now and then. */
        static struct { BOOL on; LONG at; } fine[2];
        BOOL across = msg == WM_MOUSEHWHEEL, part = turn % WHEEL_DELTA != 0;
        part = part || (fine[across].on && (DWORD)GetMessageTime() - (DWORD)fine[across].at < 500);
        fine[across].on = part;
        fine[across].at = GetMessageTime();
        bn_wheel((float)p.x / s, (float)p.y / s, across ? n : 0, across ? 0 : -n, part, (LOWORD(wp) & MK_CONTROL) != 0);
        break;
    }
    case WM_SETCURSOR:
        if (LOWORD(lp) != HTCLIENT || !bn_set_cursor()) return DefWindowProcW(w, msg, wp, lp);
        out = 1;
        break;
    case WM_KEYDOWN: case WM_KEYUP: case WM_SYSKEYDOWN: case WM_SYSKEYUP:
        if (!bn_key(msg, wp, lp)) return DefWindowProcW(w, msg, wp, lp);
        break;
    case WM_CHAR: if (!bn_type_char((WCHAR)wp)) bn_edit_char(bn_host.focus, (WCHAR)wp); break;
    case WM_SYSCHAR:
        /* Alt with a letter would only make Windows beep, as there is no menu. Alt+Space has one. */
        if (wp == VK_SPACE) return DefWindowProcW(w, msg, wp, lp);
        break;
    case WM_SYSCOMMAND:
        if ((wp & 0xfff0) == SC_KEYMENU && lp == 0) break; /* Alt alone looks for a menu bar */
        return DefWindowProcW(w, msg, wp, lp);
    case WM_IME_SETCONTEXT: case WM_IME_STARTCOMPOSITION: case WM_IME_COMPOSITION: case WM_IME_ENDCOMPOSITION: case WM_IME_NOTIFY: case WM_IME_REQUEST: case WM_IME_CHAR: case WM_IME_SELECT: case WM_INPUTLANGCHANGE:
        if (bn_type_ime(msg, wp, lp, &out)) break;
        if (!bn_edit_ime(bn_host.focus, msg, wp, lp, &out)) return DefWindowProcW(w, msg, wp, msg == WM_IME_SETCONTEXT ? lp & ~(LPARAM)ISC_SHOWUICOMPOSITIONWINDOW : lp);
        break;
    case WM_GETOBJECT:
        out = bn_access_object(w, wp, lp);
        if (!out) return DefWindowProcW(w, msg, wp, lp);
        break;
    case BN_MSG_MENU: bn_context_of(bn_find((uint64_t)lp)); break;
    case MSG_WAKE: break;
    default:
        if (bn_control_message(msg, wp, lp, &out)) break;
        return DefWindowProcW(w, msg, wp, lp);
    }
    if (modal) bn_yield();
    return out;
}

static LRESULT CALLBACK window_proc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    handling++;
    LRESULT out = handle(w, msg, wp, lp);
    handling--;
    return out;
}

/* Makes the client area this large, in points, and keeps the window on its screen. One that fills the
 * screen has this size when it no longer does. */
static void size_window(HWND w, double width, double height) {
    UINT dpi = bn_host.dpi;
    BOOL full = bn_host.window && bn_is_fullscreen();
    LONG_PTR style = GetWindowLongPtrW(w, GWL_STYLE) | (full ? WS_OVERLAPPEDWINDOW : 0);
    width = min(max(width, 1), 30000);
    height = min(max(height, 1), 30000);
    RECT r = {0, 0, (LONG)round(width * dpi / 96), (LONG)round(height * dpi / 96)}, at;
    AdjustWindowRectExForDpi(&r, (DWORD)style, FALSE, (DWORD)GetWindowLongPtrW(w, GWL_EXSTYLE), dpi);
    int cx = r.right - r.left, cy = r.bottom - r.top;
    if (full) at = framed.rcNormalPosition; else GetWindowRect(w, &at);
    MONITORINFO m;
    memset(&m, 0, sizeof m);
    m.cbSize = sizeof m;
    if (GetMonitorInfoW(MonitorFromWindow(w, MONITOR_DEFAULTTONEAREST), &m)) {
        cx = min(cx, m.rcWork.right - m.rcWork.left);
        cy = min(cy, m.rcWork.bottom - m.rcWork.top);
        at.left = max(min(at.left, m.rcWork.right - cx), m.rcWork.left);
        at.top = max(min(at.top, m.rcWork.bottom - cy), m.rcWork.top);
    }
    if (full) {
        SetRect(&framed.rcNormalPosition, at.left, at.top, at.left + cx, at.top + cy);
        framed.showCmd = SW_SHOWNORMAL;
        return;
    }
    SetWindowPos(w, NULL, at.left, at.top, cx, cy, SWP_NOZORDER | SWP_NOACTIVATE);
}

uint32_t bn_open(const uint8_t *title, size_t title_len, double width, double height) {
    static const WCHAR name[] = L"BloodNative";
    static ATOM made;
    if (bn_host.window) return 0;
    bn_now();
    /* A program with a manifest has decided this itself, and then the call does nothing. */
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    OleInitialize(NULL);
    HINSTANCE me = GetModuleHandleW(NULL);
    if (!made) {
        WNDCLASSEXW c;
        memset(&c, 0, sizeof c);
        c.cbSize = sizeof c;
        c.style = CS_DBLCLKS;
        c.lpfnWndProc = window_proc;
        c.hInstance = me;
        c.hIcon = LoadIconW(me, MAKEINTRESOURCEW(1)); /* the program's own, if it has one */
        c.lpszClassName = name;
        made = RegisterClassExW(&c);
    }
    HWND w = NULL;
    WCHAR *t = bn_wide((const char *)title, title_len);
    BOOL draws = bn_gfx_start() && bn_text_start();
    if (made && draws) {
        w = CreateWindowExW(0, name, t, WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, CW_USEDEFAULT, CW_USEDEFAULT, 640, 480, NULL, NULL, me, NULL);
    }
    if (!w) {
        say_why(t, draws ? L"The app cannot start: Windows did not open a window for it." : L"The app cannot start: Direct2D, which it draws with, is missing here.");
        free(t);
        bn_text_stop();
        bn_gfx_stop();
        OleUninitialize();
        return 0;
    }
    free(t);
    bn_host.dpi = GetDpiForWindow(w);
    size_window(w, width, height);
    set_icon(w);
    shown = FALSE;
    bn_host.window = w;
    bn_host.stage = bn_view_make(0, BN_KIND_VIEW, 0);
    bn_control_start();
    bn_edit_focus(NULL, FALSE);
    read_settings();
    kept_back = bn_starts_hidden() != 0;
    bn_facts_start(w);
    if (kept_back) bn_life_changed();
    resized(w);
    push_env();
    bn_drop_start(w);
    return 1;
}

void bn_close(void) {
    HWND w = bn_host.window;
    if (!w) return;
    /* The program may be over before its answer is on its way. */
    if (asking) ReplyMessage(TRUE);
    asking = FALSE;
    while (bn_host.stage->last) remove_view(bn_host.stage->last);
    bn_access_stop();
    bn_input_stop();
    bn_drop_stop(w);
    bn_view_free(bn_host.stage);
    bn_gfx_stop();
    bn_text_stop();
    let_go(w);
    bn_facts_stop();
    memset(&bn_host, 0, sizeof bn_host);
    ticking = frame_wanted = modal = filled = grown = kept_back = laying = FALSE;
    sent.kind = 0;
    DestroyWindow(w);
    /* Windows' own messages about the end, so that the next window starts afresh. */
    MSG m;
    while (PeekMessageW(&m, NULL, 0, 0, PM_REMOVE)) DispatchMessageW(&m);
    while (take()) {}
    OleUninitialize();
}

/* ---- changes ---- */

static void create(BnIn *in) {
    uint64_t id = bn_u64(in), parent = bn_u64(in), after = bn_u64(in);
    uint8_t kind = bn_u8(in);
    uint32_t layer = bn_u32(in);
    uint8_t role = bn_u8(in);
    BnView *p = parent ? bn_find(parent) : bn_host.stage, *s = after ? bn_find(after) : NULL;
    if (in->bad || !id || kind > BN_KIND_CONTROL || !p || p->depth >= MOST_DEEP || bn_find(id) || (after && (!s || s->parent != p))) return;
    /* A text, a field or a control has nothing inside. */
    if (p->kind != BN_KIND_VIEW && p->kind != BN_KIND_SCROLL) return;
    BnView *v = bn_view_make(id, kind, role);
    v->born = ++births;
    v->layer = layer;
    v->depth = p->depth + 1;
    v->hash_next = *bucket(id);
    *bucket(id) = v;
    link_view(v, p, s);
    bn_redraw(v);
}

static void move_view(BnView *v, uint64_t after) {
    BnView *s = after ? bn_find(after) : NULL;
    if (!v || s == v || (after && (!s || s->parent != v->parent))) return;
    BnView *p = v->parent;
    unlink_view(v);
    link_view(v, p, s);
    bn_redraw(v);
}

static BOOL is_missing(const WCHAR *path) { return GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES; }

/* Whether `says` something of all the places that an address of a file can mean: letters in it can be written
 * as numbers, and what comes behind the name may be a part of it or not. */
static BOOL of_places(const WCHAR *address, BOOL (*says)(const WCHAR *path), BOOL all) {
    size_t n = wcslen(address), name = wcscspn(address, L"?#");
    WCHAR *part = bn_alloc((n + 1) * sizeof *part), *path = bn_alloc((n + MAX_PATH) * sizeof *path);
    wcscpy(part, address);
    BOOL so = all;
    for (int i = 0; i < 2 && so == all; i++) {
        DWORD room = (DWORD)n + MAX_PATH;
        so = FAILED(PathCreateFromUrlW(part, path, &room, 0)) || says(path);
        part[name] = 0;
    }
    free(part);
    free(path);
    return so;
}

static BOOL is_file_address(const WCHAR *u) { return _wcsnicmp(u, L"file:", 5) == 0; }

static DWORD WINAPI open_thread(void *arg) {
    WCHAR *url = arg;
    /* Windows looks for a program of the same name when there is no such file. */
    if (is_file_address(url) ? of_places(url, is_missing, TRUE) : (url[1] == L':' || url[0] == L'\\') && is_missing(url)) { free(url); return 0; }
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    ShellExecuteW(NULL, L"open", url, NULL, NULL, SW_SHOWNORMAL);
    CoUninitialize();
    free(url);
    return 0;
}

/* Whether opening a file of this kind can start something. What Windows says of it depends on its
 * version, so the usual ones are here as well. */
static BOOL is_program(const WCHAR *path) {
    static const WCHAR *const kinds[] = {L"exe", L"com", L"bat", L"cmd", L"scr", L"pif", L"cpl", L"msi", L"msp", L"msc", L"ps1", L"vbs", L"vbe", L"js", L"jse", L"wsf", L"wsh", L"hta", L"jar", L"lnk", L"url", L"reg", L"application", L"appref-ms"};
    const WCHAR *name = path + wcslen(path);
    while (name > path && name[-1] != L'\\' && name[-1] != L'/') name--;
    /* A part of a file can be named behind it, and dots and spaces at the end of a name count for nothing. */
    size_t n = wcscspn(name, L":");
    while (n && (name[n - 1] == L'.' || name[n - 1] == L' ')) n--;
    size_t dot = n;
    while (dot && name[dot - 1] != L'.') dot--;
    if (!dot || dot == n) return FALSE;
    WCHAR kind[20] = L".";
    n -= dot;
    if (n > 18) return FALSE;
    memcpy(kind + 1, name + dot, n * sizeof *kind);
    for (size_t i = 0; i < ARRAYSIZE(kinds); i++) if (_wcsicmp(kinds[i], kind + 1) == 0) return TRUE;
    return AssocIsDangerous(kind);
}

/* Opens an address, or the file at a whole path. What would start a program is left alone. */
static void open_url(BnStr url) {
    static const WCHAR *const code[] = {L"javascript:", L"vbscript:", L"data:", L"blob:", L"about:"};
    WCHAR *u = bn_wide(url.p, url.len);
    size_t n = 0;
    while (IsCharAlphaNumericW(u[n]) || u[n] == L'+' || u[n] == L'-' || u[n] == L'.') n++;
    BOOL ok = n >= 2 && u[n] == L':', file = (ok && n == 4 && _wcsnicmp(u, L"file", 4) == 0) || (n == 1 && u[1] == L':' && u[2] == L'\\') || (u[0] == L'\\' && u[1] == L'\\');
    if (file) ok = !(is_file_address(u) ? of_places(u, is_program, FALSE) || is_program(u) : is_program(u));
    for (size_t i = 0; i < ARRAYSIZE(code); i++) ok &= _wcsnicmp(u, code[i], wcslen(code[i])) != 0;
    /* Finding the program for an address can take long and runs a loop of its own. */
    HANDLE t = ok ? CreateThread(NULL, 0, open_thread, u, 0, NULL) : NULL;
    if (t) CloseHandle(t); else free(u);
}

BOOL bn_is_fullscreen(void) { return !(GetWindowLongPtrW(bn_host.window, GWL_STYLE) & WS_CAPTION); }

void bn_fullscreen(BOOL on) {
    HWND w = bn_host.window;
    if (on == bn_is_fullscreen()) return;
    if (on && IsIconic(w)) ShowWindow(w, SW_RESTORE);
    LONG_PTR style = GetWindowLongPtrW(w, GWL_STYLE);
    if (on) {
        MONITORINFO m;
        memset(&m, 0, sizeof m);
        m.cbSize = sizeof m;
        framed.length = sizeof framed;
        if (!GetWindowPlacement(w, &framed) || !GetMonitorInfoW(MonitorFromWindow(w, MONITOR_DEFAULTTONEAREST), &m)) return;
        SetWindowLongPtrW(w, GWL_STYLE, style & ~(LONG_PTR)WS_OVERLAPPEDWINDOW);
        SetWindowPos(w, HWND_TOP, m.rcMonitor.left, m.rcMonitor.top, m.rcMonitor.right - m.rcMonitor.left, m.rcMonitor.bottom - m.rcMonitor.top, SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
    } else {
        if (!IsWindowVisible(w)) framed.showCmd = SW_HIDE;
        SetWindowLongPtrW(w, GWL_STYLE, style | WS_OVERLAPPEDWINDOW);
        SetWindowPlacement(w, &framed);
        SetWindowPos(w, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
    }
}

/* Neither put away nor as large as the screen, in whatever way. */
static void restore(void) {
    HWND w = bn_host.window;
    if (!shown) grown = FALSE;
    framed.showCmd = SW_SHOWNORMAL;
    bn_fullscreen(FALSE);
    if (IsIconic(w)) ShowWindow(w, SW_SHOWNORMAL);
    /* One that was large comes back so. */
    if (IsZoomed(w)) ShowWindow(w, SW_SHOWNORMAL);
}

/* ---- how it lies, for the package `system` too ---- */

HWND bn_window(void) { return bn_host.window; }

void bn_show_window(BOOL on) {
    HWND w = bn_host.window;
    if (!w) return;
    if (!on) {
        WINDOWPLACEMENT p = {.length = sizeof p};
        if (kept_back) return;
        if (shown) grown = bn_is_fullscreen() ? framed.showCmd == SW_SHOWMAXIMIZED : IsZoomed(w) || (IsIconic(w) && GetWindowPlacement(w, &p) && p.flags & WPF_RESTORETOMAXIMIZED);
        kept_back = TRUE;
        shown = FALSE;
        ShowWindow(w, SW_HIDE);
        rest();
        return;
    }
    if (kept_back || !shown) {
        kept_back = FALSE;
        show_window(); /* or once there is something to show */
    } else if (IsIconic(w)) ShowWindow(w, SW_RESTORE);
    if (shown) SetForegroundWindow(w);
}

void bn_reopened(void) {
    BnEvent e = {.kind = BN_EV_REOPEN};
    bn_push(e);
}

/* WINDOWPLACEMENT counts from the corner of the screen's part that the taskbar leaves. */
static void to_work(RECT *r, int by) {
    MONITORINFO m = {.cbSize = sizeof m};
    if (GetMonitorInfoW(MonitorFromRect(r, MONITOR_DEFAULTTONEAREST), &m)) OffsetRect(r, by * (m.rcWork.left - m.rcMonitor.left), by * (m.rcWork.top - m.rcMonitor.top));
}

int bn_lies(RECT *usual) {
    HWND w = bn_host.window;
    WINDOWPLACEMENT p = {.length = sizeof p};
    BOOL full = bn_is_fullscreen(), small = IsIconic(w);
    if (full) p = framed; else GetWindowPlacement(w, &p);
    BOOL large = !full && (shown ? IsZoomed(w) || (small && p.flags & WPF_RESTORETOMAXIMIZED) : grown);
    if (!full && !small && !IsZoomed(w)) GetWindowRect(w, usual);
    else { *usual = p.rcNormalPosition; to_work(usual, 1); }
    return full ? 2 : large;
}

void bn_lay(int mode, const RECT *usual) {
    HWND w = bn_host.window;
    BOOL seen = IsWindowVisible(w);
    laying = TRUE;
    if (bn_is_fullscreen() && (mode != 2 || usual)) {
        framed.showCmd = mode == 1 && seen ? SW_SHOWMAXIMIZED : SW_SHOWNORMAL;
        bn_fullscreen(FALSE);
    }
    if (usual && !IsZoomed(w) && !IsIconic(w)) {
        SetWindowPos(w, NULL, usual->left, usual->top, usual->right - usual->left, usual->bottom - usual->top, SWP_NOZORDER | SWP_NOACTIVATE);
    } else if (usual) {
        WINDOWPLACEMENT p = {.length = sizeof p};
        GetWindowPlacement(w, &p);
        p.rcNormalPosition = *usual;
        to_work(&p.rcNormalPosition, -1);
        if (!seen) p.showCmd = SW_HIDE;
        SetWindowPlacement(w, &p);
    }
    if (!seen) grown = mode == 1;
    else if (mode == 1 && !IsZoomed(w)) ShowWindow(w, SW_MAXIMIZE);
    else if (mode == 0 && (IsZoomed(w) || IsIconic(w))) ShowWindow(w, SW_SHOWNORMAL);
    if (mode == 2) bn_fullscreen(TRUE);
    laying = FALSE;
}

/* What the app said of the keys that wait for it. They go on once its changes are carried out, as what they do then
 * is the user's doing. */
static BYTE answers[64];
static int n_answers;

/* The app's own items in the menu of a text. */
static void set_items(BnView *v, BnIn *in) {
    int n = bn_u16(in);
    while (v->n_items) { v->n_items--; free(v->items[v->n_items].name); free(v->items[v->n_items].label); }
    free(v->items);
    v->items = bn_alloc((size_t)n * sizeof *v->items);
    for (int i = 0; i < n && !in->bad; i++) {
        BnAction a = bn_action(in);
        if (in->bad) break;
        BnItem *to = &v->items[v->n_items++];
        to->name = bn_alloc(a.name.len + 1);
        memcpy(to->name, a.name.p, a.name.len);
        to->label = bn_wide(a.label.p, a.label.len);
    }
}

/* Carries out one operation, of which `in` has the bytes. */
static void carry_out(uint8_t op, BnIn *in) {
    BnView *v = NULL;
    if ((op >= BN_OP_REMOVE && op <= BN_OP_CARRY) || op == BN_OP_INSERT || op == BN_OP_END_COMPOSING || op == BN_OP_ZOOM_TO || op == BN_OP_FOCUS || (op >= BN_OP_REVEAL && op <= BN_OP_SELECT) || op == BN_OP_PASTE || op == BN_OP_TYPE_AT) v = bn_find(bn_u64(in));
    switch (op) {
    case BN_OP_CREATE: create(in); break;
    case BN_OP_REMOVE: remove_view(v); bn_ask_paint(); break;
    case BN_OP_MOVE: { uint64_t after = bn_u64(in); if (!in->bad) move_view(v, after); break; }
    case BN_OP_FRAME: {
        BnRect r; BnSides s;
        r.x = bn_f32(in); r.y = bn_f32(in); r.w = bn_f32(in); r.h = bn_f32(in);
        s.top = bn_f32(in); s.right = bn_f32(in); s.bottom = bn_f32(in); s.left = bn_f32(in);
        BnStick stick = bn_stick(in);
        if (v && !in->bad) bn_view_set_frame(v, r, s, stick);
        break;
    }
    case BN_OP_LOOK: {
        BnLook l = bn_look(in);
        if (v && !in->bad) bn_view_set_look(v, l); else bn_look_free(&l);
        break;
    }
    case BN_OP_CONTENT: {
        uint32_t n = bn_u32(in);
        const uint8_t *p = n ? bn_take(in, n) : in->p;
        if (v && !in->bad) bn_view_set_content(v, p, n);
        break;
    }
    case BN_OP_WANTS: { uint32_t w = bn_u32(in); if (v && !in->bad) bn_set_wants(v, w); break; }
    case BN_OP_ACCESS: { BnAccess a = bn_access(in); if (v && !in->bad) bn_access_set(v, a); break; }
    case BN_OP_EXTENT: { float w = bn_f32(in), h = bn_f32(in); if (v && !in->bad) { v->extent_w = w; v->extent_h = h; bn_redraw(v); } break; }
    case BN_OP_TOUCH: {
        BnTouch t = bn_touch(in);
        if (!v || in->bad) break;
        v->shares = !t.for_good;
        v->ways = t.ways;
        v->leaves = t.leaves;
        v->slop = t.slop;
        v->long_ms = t.long_ms;
        bn_reopeners += (t.finds == BN_FINDS_ALL) - (v->finds == BN_FINDS_ALL);
        v->finds = t.finds;
        break;
    }
    case BN_OP_TYPING: { BnTyping t = bn_typing(in); if (v && !in->bad) { v->typing = t; bn_edit_typing(v); } break; }
    case BN_OP_MENU: if (v) set_items(v, in); break;
    case BN_OP_CARRY: if (v) bn_carry(v, in); break;
    case BN_OP_FINGER: { uint32_t finger = bn_u32(in); uint64_t to = bn_u64(in); if (!in->bad) bn_finger_given(finger, to); break; }
    case BN_OP_TAKE_DROP: { uint8_t yes = bn_u8(in); if (!in->bad) bn_drop_answer(yes != 0); break; }
    case BN_OP_INSERT: { BnStr s = bn_str(in); if (!v || in->bad) break; WCHAR *t = bn_wide(s.p, s.len); bn_type_text(v, t); free(t); break; }
    case BN_OP_END_COMPOSING: if (v && v->edit) bn_edit_end_composing(v); else if (v && v == bn_host.focus) bn_type_end(); break;
    case BN_OP_EDIT: {
        uint8_t what = bn_u8(in);
        uint64_t id = bn_u64(in);
        BnView *to = bn_find(id);
        if (in->bad) break;
        if (!id) bn_selected_do(what); else if (to && to->edit) bn_edit_do(to, what);
        break;
    }
    case BN_OP_TAKE_KEYS: bn_take_keys(in); break;
    case BN_OP_PASS_KEY: { uint8_t on = bn_u8(in); if (!in->bad && n_answers < (int)sizeof answers) answers[n_answers++] = on != 0; break; }
    case BN_OP_TYPE_INTO: { uint64_t id = bn_u64(in); if (!in->bad) bn_type_goal(id); break; }
    case BN_OP_ZOOM_TO: { float z = bn_f32(in), x = bn_f32(in), y = bn_f32(in); uint8_t smooth = bn_u8(in); if (v && !in->bad && v->kind == BN_KIND_SCROLL) bn_zoom_to(v, z, x, y, smooth ? 250 : 0); break; }
    case BN_OP_FOCUS: if (v && bn_can_focus(v)) { bn_reveal(v); bn_focus(v, BN_BY_APP); bn_focus_given = TRUE; } break;
    case BN_OP_BLUR: bn_focus(NULL, BN_BY_APP); break;
    case BN_OP_REVEAL: if (v) bn_reveal(v); break;
    case BN_OP_SCROLL_TO: { float x = bn_f32(in), y = bn_f32(in); uint8_t smooth = bn_u8(in); if (v && !in->bad && v->kind == BN_KIND_SCROLL) bn_scroll_to(v, x, y, smooth ? 250 : 0); break; }
    case BN_OP_SELECT: { uint64_t a = bn_u64(in), b = bn_u64(in); if (v && !in->bad && v->edit) bn_edit_select(v, (size_t)a, (size_t)b); break; }
    case BN_OP_TITLE: { BnStr s = bn_str(in); if (in->bad) break; WCHAR *t = bn_wide(s.p, s.len); SetWindowTextW(bn_host.window, t); free(t); break; }
    case BN_OP_COPY: { BnStr s = bn_str(in); if (in->bad) break; WCHAR *t = bn_wide(s.p, s.len); bn_copy(t, -1); free(t); break; }
    case BN_OP_OPEN_URL: { BnStr s = bn_str(in); if (!in->bad) open_url(s); break; }
    case BN_OP_RESIZE: { float w = bn_f32(in), h = bn_f32(in); if (!in->bad && w > 0 && h > 0) { if (IsZoomed(bn_host.window)) ShowWindow(bn_host.window, SW_RESTORE); size_window(bn_host.window, w, h); } break; }
    case BN_OP_MINIMIZE: shown = TRUE; kept_back = FALSE; ShowWindow(bn_host.window, SW_MINIMIZE); break;
    case BN_OP_MAXIMIZE:
        if (!shown) grown = !grown;
        else if (!bn_is_fullscreen()) ShowWindow(bn_host.window, IsZoomed(bn_host.window) ? SW_RESTORE : SW_MAXIMIZE);
        break;
    case BN_OP_FULLSCREEN: { uint8_t on = bn_u8(in); if (!in->bad) bn_fullscreen(on != 0); break; }
    case BN_OP_RESTORE: restore(); break;
    case BN_OP_SHOW: { uint8_t on = bn_u8(in); if (!in->bad) bn_show_window(on != 0); break; }
    case BN_OP_ANSWER: answer = bn_u8(in); if (answer == BN_STAY) let_go(bn_host.window); break;
    case BN_OP_APPEARANCE: {
        uint8_t want = bn_u8(in);
        if (in->bad || want == bn_host.appearance) break;
        bn_host.appearance = want;
        settings_changed(FALSE);
        break;
    }
    case BN_OP_LANGUAGE: {
        uint8_t rtl = bn_u8(in);
        BnStr tag = bn_str(in);
        if (in->bad) break;
        BOOL was = bn_host.rtl;
        own_side = !tag.len ? 0 : rtl ? 2 : 1;
        bn_text_language(tag);
        read_settings();
        /* English says nothing new to a computer in English, and spares it to measure all texts again. */
        if (bn_text_settings(FALSE) || was != bn_host.rtl) { font_changes++; settings_changed(FALSE); }
        break;
    }
    case BN_OP_ANNOUNCE: { BOOL at_once = bn_u8(in) != 0; BnStr s = bn_str(in); if (!in->bad) bn_access_announce(s, at_once); break; }
    case BN_OP_READER_FOCUS: { BnView *to = bn_find(bn_u64(in)); if (to) bn_access_go_on_from(to); break; }
    case BN_OP_APP_SETTINGS: ShellExecuteW(NULL, L"open", bn_settings_page(), NULL, NULL, SW_SHOWNORMAL); break;
    case BN_OP_PASTE: if (v && !in->bad) bn_paste(v); break;
    case BN_OP_TYPE_AT: {
        BnRect r;
        r.x = bn_f32(in); r.y = bn_f32(in); r.w = bn_f32(in); r.h = bn_f32(in);
        if (v && !in->bad) bn_type_at(v, r);
        break;
    }
    default: break; /* from a later version of the core */
    }
}

static BOOL apply(const uint8_t *bytes, size_t len) {
    BnIn in = {bytes, bytes + len, 0};
    if (!bn_host.window || bn_u32(&in) != BN_WIRE_VERSION) return FALSE;
    while (!in.bad) {
        BnIn part;
        uint8_t op = bn_next_op(&in, &part);
        if (op == BN_OP_END) return !in.bad;
        carry_out(op, &part);
        in.bad |= part.bad;
    }
    return FALSE;
}

uint32_t bn_apply(const uint8_t *bytes, size_t len) {
    if (!bn_host.window) return 0;
    bn_host.applying++;
    removed = bn_focus_given = FALSE;
    BOOL whole = apply(bytes, len);
    filled |= whole;
    /* Content that became smaller cannot stay scrolled past its end. */
    if (bn_host.stage) for (BnView *v = bn_host.stage; v; v = bn_next_in_tree(v, bn_host.stage)) bn_scroll_settle(v);
    bn_check_focus();
    bn_tab(BN_TAB_ANSWERED, NULL, 0);
    bn_host.applying--;
    bn_focus_moved();
    if (removed) sweep();
    for (int i = 0, n = n_answers; i < n; i++) bn_pass_key(answers[i]);
    n_answers = 0;
    bn_access_changed();
    return whole;
}

/* ---- sizes ---- */

void bn_measure(uint32_t kind, const uint8_t *bytes, size_t len, double w, double h, double room_w, double *out, size_t cap) {
    if (cap < 3) return;
    BnIn in = {bytes, bytes + len, 0};
    double mw = 0, mh = 0, baseline = 0, width = w >= 0 ? w : room_w;
    bn_text_start();
    if (kind == BN_KIND_TEXT) {
        BnPara *p = bn_para(&in);
        bn_para_measure(p, (float)min(width, 1e6), &mw, &mh, &baseline);
        bn_para_free(p);
    } else if (kind == BN_KIND_INPUT) {
        bn_edit_measure(&in, width, &mw, &mh, &baseline);
    } else if (kind == BN_KIND_IMAGE) {
        BnImage i = bn_image(&in);
        int pw = 0, ph = 0;
        if (bn_picture_size(i.uri, &pw, &ph)) {
            mw = pw / (i.density > 0 ? i.density : 1);
            mh = ph / (i.density > 0 ? i.density : 1);
            if (w >= 0 && h < 0 && mw > 0) mh = mh * w / mw;
            else if (h >= 0 && w < 0 && mh > 0) mw = mw * h / mh;
        }
    } else if (kind == BN_KIND_CONTROL) {
        bn_control_measure(bn_control(&in), &mw, &mh, &baseline);
    }
    /* A picture of no width, say, must not give the layout a size that is no number. */
    out[0] = w >= 0 ? w : isfinite(mw) ? mw : 0;
    out[1] = h >= 0 ? h : isfinite(mh) ? mh : 0;
    out[2] = isfinite(baseline) ? baseline : 0;
}

/* ---- tests ---- */

uint32_t bn_probe(uint32_t what, uint64_t id, double a, double b, const uint8_t *text, size_t len) {
    if (!bn_host.window) return 0;
    BnView *v = bn_find(id);
    uint32_t done = 1;
    char *t = bn_alloc(len + 1);
    if (len) memcpy(t, text, len);
    if (what == BN_EV_KEY) {
        bn_type_key(t, (uint32_t)a);
    } else if (!v || !bn_enabled(v) || !bn_is_reached(v)) {
        done = 0;
    } else if (what == BN_EV_PRESS) {
        done = (uint32_t)(v->control ? bn_control_press(v) : bn_press(v));
    } else if (what == BN_EV_LINK) {
        done = (uint32_t)bn_press_link(v, t);
    } else if (what == BN_PROBE_COMPOSE && v->edit) {
        bn_edit_compose(v, len > 0);
    } else if (what == BN_EV_TEXT && v->edit) {
        WCHAR *w = bn_wide(t, len);
        bn_edit_insert(v, w);
        free(w);
    } else if (((what == BN_EV_KEY_TEXT || what == BN_EV_COMPOSE || what == BN_EV_PASTE) && v->wants & BN_WANTS_TEXT) || ((what == BN_EV_DROP_TEXT || what == BN_EV_DROP) && v->wants & BN_WANTS_DROP)) {
        BnEvent e = {.kind = (uint8_t)what, .id = id, .a = a, .b = b, .text = t};
        bn_push(e);
    } else if (what == BN_EV_NUMBER && v->control) {
        done = (uint32_t)bn_control_slide(v, a);
    } else if (what == BN_EV_FOCUS) {
        done = (uint32_t)bn_can_focus(v);
        if (done) bn_focus(v, BN_BY_APP);
    } else if (what == BN_EV_SCROLL && v->kind == BN_KIND_SCROLL) {
        bn_scroll_to(v, a, b, 0);
    } else if (what == BN_EV_HOVER) {
        bn_set_hovered(v, a != 0);
    } else {
        done = 0;
    }
    free(t);
    return done;
}

typedef struct { char *p; size_t len, cap; } Text;

static void add(Text *t, const char *s) {
    size_t n = strlen(s);
    if (t->len + n + 1 > t->cap) {
        t->cap = (t->len + n + 1) * 2;
        t->p = realloc(t->p, t->cap);
        if (!t->p) abort();
    }
    memcpy(t->p + t->len, s, n + 1);
    t->len += n;
}

static void dump(BnView *v, int depth, Text *out) {
    char line[256];
    for (; v; v = v->next) {
        BnRect f = bn_view_frame(v);
        BnBox own = {0, 0, f.w, f.h}, b = bn_box_of(bn_view_world(v), own);
        snprintf(line, sizeof line, "%d %llu %u %g %g %g %g", depth, (unsigned long long)v->id, (unsigned)v->kind, (double)b.left, (double)b.top, (double)(b.right - b.left), (double)(b.bottom - b.top));
        add(out, line);
        if (v->para) {
            char *s = bn_narrow(bn_para_text(v->para), -1);
            add(out, " ");
            add(out, s);
            free(s);
        }
        if (v->edit) {
            size_t cursor;
            char *s = bn_edit_text(v, &cursor);
            add(out, " ");
            add(out, s);
            snprintf(line, sizeof line, "|%llu", (unsigned long long)cursor);
            add(out, line);
            free(s);
        }
        if (v->control) {
            const BnControlBox *c = v->control;
            char *s = bn_narrow(c->label, -1);
            line[0] = 0;
            if (c->kind == BN_BUTTON || c->kind == BN_CHECKBOX) { add(out, " "); add(out, s); }
            if (c->kind == BN_CHECKBOX) snprintf(line, sizeof line, "|%d", c->value != 0);
            if (c->kind == BN_SWITCH) snprintf(line, sizeof line, " %d", c->value != 0);
            if (c->kind == BN_SLIDER) snprintf(line, sizeof line, " %.2f", c->value);
            add(out, line);
            free(s);
        }
        if (v->kind == BN_KIND_SCROLL) {
            snprintf(line, sizeof line, " scrolled %g of %g, page %g", v->at_y, (double)max((v->extent_h - v->look.border.top) * v->zoom, f.h - v->look.border.top - v->look.border.bottom), (double)(f.h - v->look.border.top - v->look.border.bottom));
            add(out, line);
        }
        if (v->focused) add(out, " [focus]");
        int link;
        if (bn_link_focus(&link) == v) { snprintf(line, sizeof line, " [link %d]", link); add(out, line); }
        add(out, "\n");
        dump(v->first, depth + 1, out);
    }
}

size_t bn_probe_dump(uint8_t *out, size_t cap) {
    Text t = {NULL, 0, 0};
    if (bn_host.stage) dump(bn_host.stage->first, 0, &t);
    if (t.len) memcpy(out, t.p, min(t.len, cap));
    free(t.p);
    return t.len;
}
