/* A color from anywhere on the screen. Windows has nothing for this, so a window that shows the screen as it was lies over all
 * displays until the user has clicked on a place. */
#include "windows_host.h"
#include <windowsx.h>

typedef struct {
    HDC picture;
    BOOL over, chosen;
    COLORREF color;
    int x, y, width, height;
} Picking;

enum { LENS = 11, DOT = 10 }; /* so many pixels are shown around the pointer, each so large */

static void draw_lens(HDC dc, const Picking *p, POINT at) {
    int side = LENS * DOT, half = LENS / 2, x = at.x + 24, y = at.y + 24;
    if (x + side > p->width) x = at.x - 24 - side;
    if (y + side > p->height) y = at.y - 24 - side;
    SetStretchBltMode(dc, COLORONCOLOR);
    StretchBlt(dc, x, y, side, side, p->picture, at.x - half, at.y - half, LENS, LENS, SRCCOPY);
    RECT all = {x - 1, y - 1, x + side + 1, y + side + 1}, mid = {x + half * DOT, y + half * DOT, x + (half + 1) * DOT, y + (half + 1) * DOT};
    FrameRect(dc, &all, GetStockObject(BLACK_BRUSH));
    FrameRect(dc, &mid, GetStockObject(BLACK_BRUSH));
    InflateRect(&mid, 1, 1);
    FrameRect(dc, &mid, GetStockObject(WHITE_BRUSH));
}

static LRESULT CALLBACK picking_proc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    Picking *p = (Picking *)GetWindowLongPtrW(w, GWLP_USERDATA);
    if (!p) return DefWindowProcW(w, msg, wp, lp);
    switch (msg) {
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        POINT at;
        HDC dc = BeginPaint(w, &ps), off = CreateCompatibleDC(dc);
        /* Drawn apart, so that the lens does not flicker. */
        HBITMAP on = CreateCompatibleBitmap(dc, p->width, p->height);
        HGDIOBJ was = SelectObject(off, on);
        const RECT *r = &ps.rcPaint;
        BitBlt(off, r->left, r->top, r->right - r->left, r->bottom - r->top, p->picture, r->left, r->top, SRCCOPY);
        GetCursorPos(&at);
        ScreenToClient(w, &at);
        draw_lens(off, p, at);
        BitBlt(dc, r->left, r->top, r->right - r->left, r->bottom - r->top, off, r->left, r->top, SRCCOPY);
        SelectObject(off, was);
        DeleteObject(on);
        DeleteDC(off);
        EndPaint(w, &ps);
        return 0;
    }
    case WM_MOUSEMOVE: InvalidateRect(w, NULL, FALSE); return 0;
    case WM_LBUTTONUP:
        p->color = GetPixel(p->picture, GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
        p->chosen = p->color != CLR_INVALID;
        p->over = TRUE;
        return 0;
    case WM_KEYDOWN: if (wp == VK_ESCAPE) p->over = TRUE; return 0;
    /* Another window came to the front. */
    case WM_ACTIVATE: if (LOWORD(wp) == WA_INACTIVE) p->over = TRUE; return 0;
    case WM_RBUTTONUP: case WM_CLOSE: p->over = TRUE; return 0;
    default: return DefWindowProcW(w, msg, wp, lp);
    }
}

void color_job(uint8_t kind, const char *tag, In *in, HWND owner) {
    (void)kind, (void)in, (void)owner;
    /* In pixels of all displays. */
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    Picking p = {.x = GetSystemMetrics(SM_XVIRTUALSCREEN), .y = GetSystemMetrics(SM_YVIRTUALSCREEN), .width = GetSystemMetrics(SM_CXVIRTUALSCREEN), .height = GetSystemMetrics(SM_CYVIRTUALSCREEN)};
    WNDCLASSW c = {.lpfnWndProc = picking_proc, .hInstance = GetModuleHandleW(NULL), .hCursor = LoadCursorW(NULL, IDC_CROSS), .lpszClassName = L"BloodPicking"};
    RegisterClassW(&c);
    HDC screen = GetDC(NULL);
    p.picture = CreateCompatibleDC(screen);
    HBITMAP all = CreateCompatibleBitmap(screen, p.width, p.height);
    HGDIOBJ was = SelectObject(p.picture, all);
    BitBlt(p.picture, 0, 0, p.width, p.height, screen, p.x, p.y, SRCCOPY | CAPTUREBLT);
    ReleaseDC(NULL, screen);
    HWND w = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, c.lpszClassName, app_name, WS_POPUP, p.x, p.y, p.width, p.height, NULL, NULL, c.hInstance, NULL);
    if (w) {
        MSG m;
        SetWindowLongPtrW(w, GWLP_USERDATA, (LONG_PTR)&p);
        ShowWindow(w, SW_SHOW);
        SetForegroundWindow(w);
        SetFocus(w);
        while (!p.over && GetMessageW(&m, NULL, 0, 0) > 0) DispatchMessageW(&m);
        SetWindowLongPtrW(w, GWLP_USERDATA, 0);
        DestroyWindow(w);
        Out o = event(BN_TELL_COLOR, tag);
        out_u8(&o, p.chosen != 0);
        if (p.chosen) out_u32(&o, (uint32_t)GetRValue(p.color) << 24 | (uint32_t)GetGValue(p.color) << 16 | (uint32_t)GetBValue(p.color) << 8 | 0xff);
        tell(&o);
    } else failed_with(tag, HRESULT_FROM_WIN32(GetLastError()));
    SelectObject(p.picture, was);
    DeleteObject(all);
    DeleteDC(p.picture);
}
