/* Ported from nsh crates/nsh-platform-windows/src/{notifications,shell}.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
 * The app's button on the taskbar: a number, how far it is, and that it wants to be looked at. */
#include "windows_host.h"
#include <math.h>
#include <shobjidl.h>
#include <stdio.h>
#include <string.h>

static uint32_t badge;
static uint8_t state; /* of the progress: 0 none, 1 running, 2 paused, 3 failed */
static double share = -1; /* below 0 if unknown */

static ITaskbarList3 *taskbar(HRESULT *hr) {
    static ITaskbarList3 *list;
    *hr = S_OK;
    if (list) return list;
    *hr = CoCreateInstance(&CLSID_TaskbarList, NULL, CLSCTX_INPROC_SERVER, &IID_ITaskbarList3, (void **)&list);
    if (SUCCEEDED(*hr) && FAILED(*hr = ITaskbarList3_HrInit(list))) DROP(list);
    return list;
}

/* The number in white on a red disc. */
static HICON badge_icon(const WCHAR *label, int side) {
    BITMAPINFO b;
    DWORD *bits = NULL;
    memset(&b, 0, sizeof b);
    b.bmiHeader.biSize = sizeof b.bmiHeader;
    b.bmiHeader.biWidth = side;
    b.bmiHeader.biHeight = -side;
    b.bmiHeader.biPlanes = 1;
    b.bmiHeader.biBitCount = 32;
    HDC dc = CreateCompatibleDC(NULL);
    HBITMAP on = CreateDIBSection(dc, &b, DIB_RGB_COLORS, (void **)&bits, NULL, 0);
    if (!on) { DeleteDC(dc); return NULL; }
    HGDIOBJ was = SelectObject(dc, on);
    /* Fewer digits have room to be larger. */
    HFONT font = CreateFontW(-side * (wcslen(label) > 2 ? 5 : 7) / 10, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    HGDIOBJ was_font = SelectObject(dc, font);
    RECT all = {0, 0, side, side};
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(255, 255, 255));
    DrawTextW(dc, label, -1, &all, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOCLIP);
    GdiFlush();
    Picture p = {side, side, alloc((size_t)side * (size_t)side * 4)};
    for (int i = 0; i < side * side; i++) {
        double r = side / 2.0, x = i % side + 0.5 - r, y = i / side + 0.5 - r;
        double in = fmin(fmax(r - sqrt(x * x + y * y) + 0.5, 0), 1), text = (bits[i] >> 8 & 0xff) / 255.0;
        const int red[3] = {28, 43, 196}; /* blue first */
        for (int k = 0; k < 3; k++) p.bits[i * 4 + k] = (BYTE)(red[k] + (255 - red[k]) * text + 0.5);
        p.bits[i * 4 + 3] = (BYTE)(in * 255 + 0.5);
    }
    SelectObject(dc, was_font);
    SelectObject(dc, was);
    DeleteObject(font);
    DeleteObject(on);
    DeleteDC(dc);
    HICON icon = icon_of(&p);
    free(p.bits);
    return icon;
}

static HRESULT show_badge(ITaskbarList3 *list, HWND w) {
    WCHAR label[8] = L"";
    if (badge > 99) wcscpy(label, L"99+");
    else if (badge) _itow((int)badge, label, 10);
    HICON icon = badge ? badge_icon(label, max(GetSystemMetricsForDpi(SM_CXSMICON, GetDpiForWindow(w)), 16)) : NULL;
    HRESULT hr = ITaskbarList3_SetOverlayIcon(list, w, icon, label);
    /* The taskbar has a copy. */
    if (icon) DestroyIcon(icon);
    return hr;
}

static HRESULT show_progress(ITaskbarList3 *list, HWND w) {
    static const TBPFLAG flags[] = {TBPF_NOPROGRESS, TBPF_NORMAL, TBPF_PAUSED, TBPF_ERROR};
    BOOL known = share >= 0;
    /* One that is not known runs from side to side, which only one that goes on does. */
    HRESULT hr = ITaskbarList3_SetProgressState(list, w, state == 1 && !known ? TBPF_INDETERMINATE : flags[state]);
    if (SUCCEEDED(hr) && state && (known || state > 1)) hr = ITaskbarList3_SetProgressValue(list, w, known ? (ULONGLONG)(share * 10000 + 0.5) : 10000, 10000);
    return hr;
}

/* The taskbar made a button for the window, and knows nothing about it. */
void taskbar_button(void) {
    HRESULT hr;
    ITaskbarList3 *list = bn_window() && (badge || state) ? taskbar(&hr) : NULL;
    if (list && badge) show_badge(list, bn_window());
    if (list && state) show_progress(list, bn_window());
}

static void attention(const char *tag, In *in) {
    BOOL on = in_u8(in), critical = in_u8(in);
    HWND w = bn_window();
    FLASHWINFO f = {.cbSize = sizeof f, .hwnd = w};
    if (on && GetForegroundWindow() != w) {
        f.dwFlags = critical ? FLASHW_ALL | FLASHW_TIMERNOFG : FLASHW_TRAY;
        f.uCount = critical ? 0 : 3;
    } else f.dwFlags = FLASHW_STOP;
    FlashWindowEx(&f);
    done(tag);
}

void taskbar_ask(uint8_t kind, const char *tag, In *in) {
    HWND w = bn_window();
    HRESULT hr;
    if (!w) { failed(tag, BN_NO_MISSING, "there is no window"); return; }
    if (kind == BN_ASK_ATTENTION) { attention(tag, in); return; }
    if (kind == BN_ASK_BADGE) badge = in_u32(in);
    else {
        state = in_u8(in);
        if (state > 3) state = 1;
        BOOL known = in_u8(in);
        double x = in_f64(in);
        share = known && x == x ? fmin(fmax(x, 0), 1) : -1;
    }
    ITaskbarList3 *list = taskbar(&hr);
    if (list) hr = kind == BN_ASK_BADGE ? show_badge(list, w) : show_progress(list, w);
    /* Before the window shows it has no button. taskbar_button makes up for that. */
    if (SUCCEEDED(hr) || (list && !IsWindowVisible(w))) done(tag);
    else failed_with(tag, hr);
}
