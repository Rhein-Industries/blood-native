/* Ported from nsh crates/nsh-platform-windows/src/window_state.rs and window_state/screens.rs (Apache-2.0, Copyright 2026
 * Longbridge), changed.
 * The app's window and the displays: what they are like, and what the app wants of them.
 *
 * Windows counts in pixels, and each display has a size of points of its own. The points of the screen start at the main
 * one's top left corner. Every other display lies beside one that it touches, so that the points on a display are its
 * pixels by its own scale. */
#include "windows_host.h"
#include <dwmapi.h>
#include <math.h>
#include <shellscalingapi.h>
#include <stdlib.h>
#include <string.h>

enum { NORMAL, MAXIMIZED, FULL_SCREEN };
enum { MOST_SCREENS = 32 };

/* --- Displays --- */

typedef struct {
    HMONITOR monitor;
    RECT whole, work; /* in pixels */
    double scale, x, y;
    BOOL main;
    double rate;
    WCHAR id[128], name[128];
} Screen;

typedef struct {
    int count;
    Screen all[MOST_SCREENS];
} Screens;

static double width_of(const Screen *s) { return (s->whole.right - s->whole.left) / s->scale; }
static double height_of(const Screen *s) { return (s->whole.bottom - s->whole.top) / s->scale; }

static BOOL CALLBACK collect(HMONITOR monitor, HDC dc, RECT *at, LPARAM arg) {
    typedef HRESULT(WINAPI * Dpi)(HMONITOR, int, UINT *, UINT *);
    static Dpi dpi_of;
    static BOOL looked;
    Screens *s = (Screens *)arg;
    MONITORINFOEXW info;
    (void)dc, (void)at;
    memset(&info, 0, sizeof info);
    info.cbSize = sizeof info;
    if (s->count == MOST_SCREENS || !GetMonitorInfoW(monitor, (MONITORINFO *)&info) || IsRectEmpty(&info.rcMonitor)) return TRUE;
    if (!looked) {
        FARPROC p = of_library(L"shcore.dll", "GetDpiForMonitor");
        memcpy(&dpi_of, &p, sizeof dpi_of);
        looked = TRUE;
    }
    Screen *one = &s->all[s->count++];
    UINT dpi = 96, same = 96;
    if (dpi_of && FAILED(dpi_of(monitor, 0, &dpi, &same))) dpi = 96;
    *one = (Screen){.monitor = monitor, .whole = info.rcMonitor, .work = info.rcWork, .scale = max(dpi, 48) / 96.0, .main = (info.dwFlags & MONITORINFOF_PRIMARY) != 0};
    /* The path of its interface is the same from one start to the next, the name `\\.\DISPLAY1` only a place in a list. */
    DISPLAY_DEVICEW d = {.cb = sizeof d};
    if (EnumDisplayDevicesW(info.szDevice, 0, &d, EDD_GET_DEVICE_INTERFACE_NAME) && *d.DeviceID) wcsncpy(one->id, d.DeviceID, ARRAYSIZE(one->id) - 1);
    else wcsncpy(one->id, info.szDevice, ARRAYSIZE(one->id) - 1);
    d.cb = sizeof d;
    if (EnumDisplayDevicesW(info.szDevice, 0, &d, 0)) wcsncpy(one->name, d.DeviceString, ARRAYSIZE(one->name) - 1);
    DEVMODEW mode = {.dmSize = sizeof mode};
    /* 0 and 1 stand for the usual one. */
    if (EnumDisplaySettingsW(info.szDevice, ENUM_CURRENT_SETTINGS, &mode) && mode.dmDisplayFrequency > 1) one->rate = mode.dmDisplayFrequency;
    return TRUE;
}

static int main_first(const void *a, const void *b) {
    const Screen *x = a, *y = b;
    if (x->main != y->main) return x->main ? -1 : 1;
    return x->whole.left != y->whole.left ? (x->whole.left < y->whole.left ? -1 : 1) : (x->whole.top > y->whole.top) - (x->whole.top < y->whole.top);
}

/* One that is placed and lies where `one` does, or NULL. */
static const Screen *covered(const Screens *s, const BOOL *placed, const Screen *one) {
    for (int i = 0; i < s->count; i++) {
        const Screen *o = &s->all[i];
        if (o == one || !placed[i]) continue;
        if (fmin(one->x + width_of(one), o->x + width_of(o)) - fmax(one->x, o->x) > 0.01 && fmin(one->y + height_of(one), o->y + height_of(o)) - fmax(one->y, o->y) > 0.01) return o;
    }
    return NULL;
}

enum { APART, RIGHT, LEFT, BELOW, ABOVE };

/* Puts `one` beside `by`, if the two touch, and says on which side that is. */
static int put_beside(Screen *one, const Screen *by) {
    const RECT *a = &one->whole, *b = &by->whole;
    BOOL level = a->top < b->bottom && a->bottom > b->top, above = a->left < b->right && a->right > b->left;
    /* How far it is shifted along the edge that they share, by the scale of the one that begins first. */
    double down = (a->top - b->top) / (a->top >= b->top ? by->scale : one->scale), right = (a->left - b->left) / (a->left >= b->left ? by->scale : one->scale);
    if (level && a->left == b->right) { one->x = by->x + width_of(by), one->y = by->y + down; return RIGHT; }
    if (level && a->right == b->left) { one->x = by->x - width_of(one), one->y = by->y + down; return LEFT; }
    if (above && a->top == b->bottom) { one->y = by->y + height_of(by), one->x = by->x + right; return BELOW; }
    if (above && a->bottom == b->top) { one->y = by->y - height_of(one), one->x = by->x + right; return ABOVE; }
    return APART;
}

/* Gives each its place in points. */
static void arrange(Screens *s) {
    BOOL placed[MOST_SCREENS] = {TRUE}, more = TRUE;
    qsort(s->all, (size_t)s->count, sizeof *s->all, main_first);
    for (int i = 0; i < s->count; i++) {
        /* One that touches no other keeps its distance by the main one's scale. */
        s->all[i].x = s->all[i].whole.left / s->all[0].scale;
        s->all[i].y = s->all[i].whole.top / s->all[0].scale;
    }
    while (more) {
        more = FALSE;
        for (int i = 1; i < s->count; i++) {
            Screen was = s->all[i], best = was;
            double least = INFINITY;
            if (placed[i]) continue;
            for (int k = 0; k < s->count; k++) {
                Screen one = was;
                const Screen *other;
                int side = k != i && placed[k] ? put_beside(&one, &s->all[k]) : APART;
                double x = one.x, y = one.y;
                if (side == APART) continue;
                /* Beside one it can cover another, where scales differ. Then it goes on the same way until it covers none. */
                for (int tries = 0; tries < s->count && (other = covered(s, placed, &one)) != NULL; tries++) {
                    if (side == RIGHT) one.x = other->x + width_of(other);
                    if (side == LEFT) one.x = other->x - width_of(&one);
                    if (side == BELOW) one.y = other->y + height_of(other);
                    if (side == ABOVE) one.y = other->y - height_of(&one);
                }
                double moved = fabs(one.x - x) + fabs(one.y - y);
                if (moved < least) least = moved, best = one;
            }
            if (least == INFINITY) continue;
            s->all[i] = best;
            placed[i] = more = TRUE;
        }
    }
}

static Screens read_screens(void) {
    Screens s = {0};
    EnumDisplayMonitors(NULL, NULL, collect, (LPARAM)&s);
    arrange(&s);
    return s;
}

/* The displays, read when something about them may have changed: a window that is dragged asks all the time. */
static BOOL screens_known;
static const Screens *screens(void) {
    static Screens now;
    if (!screens_known) now = read_screens();
    screens_known = TRUE;
    return &now;
}

/* The display with most of `r`, or the nearest. */
static const Screen *screen_of(const Screens *s, const RECT *r) {
    HMONITOR m = MonitorFromRect(r, MONITOR_DEFAULTTONEAREST);
    for (int i = 0; i < s->count; i++) if (s->all[i].monitor == m) return &s->all[i];
    return s->count ? &s->all[0] : NULL;
}

/* The display that a place in points is on, or the nearest. */
static const Screen *screen_at(const Screens *s, double x, double y) {
    const Screen *best = NULL;
    double least = INFINITY;
    for (int i = 0; i < s->count; i++) {
        const Screen *one = &s->all[i];
        double dx = fmax(fmax(one->x - x, x - one->x - width_of(one)), 0), dy = fmax(fmax(one->y - y, y - one->y - height_of(one)), 0);
        if (dx * dx + dy * dy < least) least = dx * dx + dy * dy, best = one;
    }
    return best;
}

static void points_on(const Screen *s, const RECT *r, double out[4]) {
    if (!s) { memset(out, 0, 4 * sizeof *out); return; }
    out[0] = s->x + (r->left - s->whole.left) / s->scale;
    out[1] = s->y + (r->top - s->whole.top) / s->scale;
    out[2] = (r->right - r->left) / s->scale;
    out[3] = (r->bottom - r->top) / s->scale;
}

void to_points(const RECT *r, double out[4]) {
    points_on(screen_of(screens(), r), r, out);
}

static void out_displays(Out *o) {
    screens_known = FALSE;
    const Screens *s = screens();
    out_u32(o, (uint32_t)s->count);
    for (int i = 0; i < s->count; i++) {
        const Screen *one = &s->all[i];
        double r[4];
        out_wide(o, one->id);
        out_wide(o, one->name);
        points_on(one, &one->whole, r);
        out_rect(o, r);
        points_on(one, &one->work, r);
        out_rect(o, r);
        out_u8(o, one->main);
        out_f64(o, one->scale);
        out_f64(o, one->rate);
        out_u32(o, 0);
    }
}

size_t bn_sys_displays(uint8_t *out, size_t cap) {
    Out o = {NULL, 0, 0};
    out_displays(&o);
    size_t len = o.len;
    if (out && cap) memcpy(out, o.p, min(cap, len));
    free(o.p);
    return len;
}

static uint8_t *known; /* what was told of them last */
static size_t known_len;

void tell_displays(void) {
    Out o = event(BN_TELL_DISPLAYS, "");
    out_displays(&o);
    /* Many messages can be about the displays, or not. */
    if (known && known_len == o.len && memcmp(known, o.p, o.len) == 0) { free(o.p); return; }
    free(known);
    known = alloc(known_len = o.len);
    memcpy(known, o.p, o.len);
    tell(&o);
}

/* A new arrangement comes as many changes. */
void displays_changed(void) { screens_known = FALSE; SetTimer(helper, TIMER_DISPLAYS, 50, NULL); }

/* --- Where the window is --- */

/* What BN_TELL_WINDOW says. */
typedef struct {
    double width, height, x, y; /* as usual */
    uint8_t mode;
    BOOL minimized, visible, focused;
    double at[4]; /* on the screen now, a width of 0 if nowhere */
    WCHAR display[128];
    double scale;
} State;

static State told;
static HWND window;
static WNDPROC base;
static BOOL placing; /* it waits for its first look at how large the edges are that nobody sees */
static double place_x, place_y;

static BOOL corner(const RECT *a, const RECT *b, RECT *out) {
    *out = (RECT){b->left - a->left, b->top - a->top, a->right - b->right, a->bottom - b->bottom};
    /* The compositor can still have the place that the window had before. */
    return out->left >= 0 && out->top >= 0 && out->right >= 0 && out->bottom >= 0 && out->left <= 40 && out->top <= 40 && out->right <= 40 && out->bottom <= 40;
}

/* How far a window's rectangle goes beyond what one sees of it: Windows keeps the edges that size it outside. */
static RECT margins(HWND w) {
    static RECT known;
    static UINT known_dpi;
    RECT all, seen, m;
    UINT dpi = GetDpiForWindow(w);
    if (IsWindowVisible(w) && !IsIconic(w) && !IsZoomed(w) && bn_lies(&all) == NORMAL && GetWindowRect(w, &all) &&
        SUCCEEDED(DwmGetWindowAttribute(w, DWMWA_EXTENDED_FRAME_BOUNDS, &seen, sizeof seen)) && corner(&all, &seen, &m)) {
        known = m;
        known_dpi = dpi;
        return m;
    }
    if (!known_dpi) return (RECT){0, 0, 0, 0};
    return (RECT){MulDiv(known.left, (int)dpi, (int)known_dpi), MulDiv(known.top, (int)dpi, (int)known_dpi), MulDiv(known.right, (int)dpi, (int)known_dpi), MulDiv(known.bottom, (int)dpi, (int)known_dpi)};
}

/* What the frame adds to the content as usual, in pixels. */
static SIZE frame_of(HWND w, UINT dpi) {
    RECT all, in, usual;
    if (!IsIconic(w) && !IsZoomed(w) && bn_lies(&usual) == NORMAL && GetDpiForWindow(w) == dpi && GetWindowRect(w, &all) && GetClientRect(w, &in) && in.right > 0)
        return (SIZE){all.right - all.left - in.right, all.bottom - all.top - in.bottom};
    SetRectEmpty(&all);
    AdjustWindowRectExForDpi(&all, WS_OVERLAPPEDWINDOW, FALSE, (DWORD)GetWindowLongPtrW(w, GWL_EXSTYLE), dpi);
    return (SIZE){all.right - all.left, all.bottom - all.top};
}

static State state_now(void) {
    State s = told;
    HWND w = bn_window();
    if (!w) {
        s.visible = s.focused = s.minimized = FALSE;
        s.at[2] = 0;
        return s;
    }
    RECT usual = {0, 0, 0, 0}, now;
    const Screens *all = screens();
    UINT dpi = GetDpiForWindow(w);
    s.mode = (uint8_t)bn_lies(&usual);
    s.minimized = IsIconic(w);
    s.visible = IsWindowVisible(w) && !s.minimized;
    s.focused = s.visible && GetForegroundWindow() == w;
    s.scale = dpi / 96.0;
    RECT m = margins(w);
    SIZE frame = frame_of(w, dpi);
    s.width = fmax(usual.right - usual.left - frame.cx, 1) / s.scale;
    s.height = fmax(usual.bottom - usual.top - frame.cy, 1) / s.scale;
    RECT seen = {usual.left + m.left, usual.top + m.top, usual.right - m.right, usual.bottom - m.bottom};
    double r[4];
    points_on(screen_of(all, &seen), &seen, r);
    if (!placing) s.x = r[0], s.y = r[1];
    memset(s.at, 0, sizeof s.at);
    GetWindowRect(w, &now);
    const Screen *on = screen_of(all, &now);
    if (s.visible && on) {
        if (s.mode == NORMAL) now = seen;
        else IntersectRect(&now, &now, s.mode == MAXIMIZED ? &on->work : &on->whole);
        points_on(on, &now, s.at);
    }
    if (!s.minimized && on) wcscpy(s.display, on->id);
    return s;
}

static BOOL same_place(const State *a, const State *b) {
    return a->width == b->width && a->height == b->height && a->x == b->x && a->y == b->y && memcmp(a->at, b->at, sizeof a->at) == 0;
}
static BOOL same_else(const State *a, const State *b) {
    return a->mode == b->mode && a->minimized == b->minimized && a->visible == b->visible && a->focused == b->focused && a->scale == b->scale && wcscmp(a->display, b->display) == 0;
}

static void tell_window(State s) {
    told = s;
    Out o = event(BN_TELL_WINDOW, "");
    out_u8(&o, s.mode);
    out_f64(&o, s.width), out_f64(&o, s.height);
    out_u8(&o, 1), out_f64(&o, s.x);
    out_u8(&o, 1), out_f64(&o, s.y);
    out_u8(&o, s.minimized != 0), out_u8(&o, s.visible != 0), out_u8(&o, s.focused != 0);
    out_u8(&o, s.at[2] > 0);
    if (s.at[2] > 0) out_rect(&o, s.at);
    out_wide(&o, s.display);
    out_f64(&o, s.scale);
    tell(&o);
}

static void look_again(void) {
    State s = state_now();
    BOOL place = same_place(&s, &told);
    if (!same_else(&s, &told)) tell_window(s);
    /* Dragging an edge changes the size many times a second, and a new mode comes in several steps. */
    if (!place) SetTimer(helper, TIMER_REST, 300, NULL);
}

void window_rests(void) {
    State s = state_now();
    if (!same_place(&s, &told) || !same_else(&s, &told)) tell_window(s);
}

/* --- What the app wants of it --- */

/* The rectangle of a window whose visible top left corner is at x and y, in points, with that much content. */
static RECT rect_for(const Screens *all, double x, double y, double width, double height) {
    HWND w = bn_window();
    const Screen *on = screen_at(all, x + fmin(width, 100) / 2, y + 10);
    double scale = on ? on->scale : 1;
    SIZE frame = frame_of(w, (UINT)(scale * 96 + 0.5));
    RECT m = margins(w);
    LONG left = (LONG)round((x - (on ? on->x : 0)) * scale) + (on ? on->whole.left : 0) - m.left, top = (LONG)round((y - (on ? on->y : 0)) * scale) + (on ? on->whole.top : 0) - m.top;
    return (RECT){left, top, left + (LONG)round(fmin(fmax(width, 1), 30000) * scale) + frame.cx, top + (LONG)round(fmin(fmax(height, 1), 30000) * scale) + frame.cy};
}

static void lay(int mode, double x, double y, double width, double height) {
    RECT r = rect_for(screens(), x, y, width, height);
    bn_lay(mode, &r);
}

static double in_place(In *in) { return in_u8(in) ? in_f64(in) : NAN; }

/* Puts it into the middle of the display `id`, or of the one it is on. */
static BOOL center(const WCHAR *id) {
    const Screens *all = screens();
    State s = state_now();
    const Screen *on = NULL;
    for (int i = 0; i < all->count; i++) if (_wcsicmp(all->all[i].id, *id ? id : s.display) == 0) on = &all->all[i];
    if (!on) on = all->count ? &all->all[0] : NULL;
    if (!on) return FALSE;
    double work[4];
    points_on(on, &on->work, work);
    RECT m = margins(bn_window()), first = rect_for(all, work[0], work[1], s.width, s.height);
    double width = (first.right - first.left - m.left - m.right) / on->scale, height = (first.bottom - first.top - m.top - m.bottom) / on->scale;
    lay(s.mode, work[0] + (work[2] - width) / 2, work[1] + fmax((work[3] - height) / 2, 0), s.width, s.height);
    return TRUE;
}

static void change_window(const char *tag, In *in) {
    enum { MODE, MINIMIZE, RESTORE, BOUNDS, PLACEMENT, CENTER };
    HWND w = bn_window();
    BOOL ok = TRUE;
    switch (in_u8(in)) {
    case MODE: bn_lay(in_u8(in), NULL); break;
    case MINIMIZE: ShowWindow(w, SW_MINIMIZE); break;
    case RESTORE: bn_show_window(TRUE); break;
    case BOUNDS: {
        State s = state_now();
        double x = in_place(in), y = in_place(in), width = in_place(in), height = in_place(in);
        /* One that fills the screen goes on to, and has these when it goes back. */
        lay(s.mode, isnan(x) ? s.x : x, isnan(y) ? s.y : y, isnan(width) ? s.width : width, isnan(height) ? s.height : height);
        break;
    }
    case PLACEMENT: {
        State s = state_now();
        uint8_t mode = in_u8(in);
        double width = in_f64(in), height = in_f64(in), x = in_place(in), y = in_place(in);
        lay(mode, isnan(x) ? s.x : x, isnan(y) ? s.y : y, width, height);
        break;
    }
    case CENTER: {
        WCHAR *id = in_wide(in);
        ok = center(id);
        free(id);
        break;
    }
    default: failed(tag, BN_NO_UNAVAILABLE, "this version of the package cannot do that with a window"); return;
    }
    if (ok) done(tag);
    else failed(tag, BN_NO_MISSING, "there is no display");
}

void window_ask(uint8_t kind, const char *tag, In *in) {
    if (!bn_window()) { failed(tag, BN_NO_MISSING, "there is no window"); return; }
    placing = FALSE;
    if (kind == BN_ASK_WINDOW_CHANGE) change_window(tag, in);
    else {
        bn_show_window(in_u8(in) != 0);
        done(tag);
    }
    look_again();
}

/* --- Following it --- */

static UINT button_made;

/* In front of the window's own procedure. */
static LRESULT CALLBACK window_proc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    WNDPROC on = base;
    if (msg == WM_NCDESTROY) {
        SetWindowLongPtrW(w, GWLP_WNDPROC, (LONG_PTR)on);
        window = NULL;
        KillTimer(helper, TIMER_REST);
        return CallWindowProcW(on, w, msg, wp, lp);
    }
    LRESULT out = CallWindowProcW(on, w, msg, wp, lp);
    /* The app may have closed it meanwhile. */
    if (window != w || bn_window() != w) return out;
    switch (msg) {
    case WM_WINDOWPOSCHANGED:
        if (placing && ((const WINDOWPOS *)lp)->flags & SWP_SHOWWINDOW && IsWindowVisible(w)) {
            /* Only now Windows says how much of its frame nobody sees. */
            RECT m = margins(w), usual;
            placing = FALSE;
            int mode = bn_lies(&usual);
            if (m.left || m.top) { OffsetRect(&usual, -m.left, -m.top); bn_lay(mode, &usual); }
        }
        look_again();
        break;
    case WM_ACTIVATE: case WM_SIZE: look_again(); break;
    case WM_DISPLAYCHANGE: case WM_DPICHANGED: case WM_SETTINGCHANGE:
        displays_changed();
        look_again();
        break;
    default: if (button_made && msg == button_made) taskbar_button(); break;
    }
    return out;
}

void bn_sys_opened(const double *place, size_t len) {
    HWND w = bn_window();
    if (!w) return;
    int mode = len > 0 && place[0] == 1 ? MAXIMIZED : len > 0 && place[0] == 2 ? FULL_SCREEN : NORMAL;
    button_made = RegisterWindowMessageW(L"TaskbarButtonCreated");
    ChangeWindowMessageFilterEx(w, button_made, MSGFLT_ALLOW, NULL);
    State s = state_now();
    if (len > 2 && !isnan(place[1]) && !isnan(place[2])) {
        place_x = place[1], place_y = place[2];
        lay(mode, place_x, place_y, s.width, s.height);
        placing = TRUE;
        told.x = place_x, told.y = place_y;
    } else if (mode != NORMAL) bn_lay(mode, NULL);
    window = w;
    base = (WNDPROC)SetWindowLongPtrW(w, GWLP_WNDPROC, (LONG_PTR)window_proc);
    tell_displays();
    tell_window(state_now());
}

void bn_sys_window(double *place, size_t len) {
    State s = state_now();
    double all[5] = {s.width, s.height, s.mode, s.x, s.y};
    for (size_t i = 0; i < len; i++) place[i] = i < ARRAYSIZE(all) ? all[i] : 0;
}

void window_stop(void) {
    placing = FALSE;
    free(known);
    known = NULL;
    if (helper) KillTimer(helper, TIMER_REST), KillTimer(helper, TIMER_DISPLAYS);
}
