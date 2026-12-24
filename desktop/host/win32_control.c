/* Ported from nsh crates/nsh-platform-windows/src/native.rs and control.rs (Apache-2.0, Copyright
 * 2026 Longbridge), changed.
 *
 * Buttons, check boxes, sliders and progress bars as the windows of Windows' common controls, and
 * the switch and the spinner, which are drawn here because the common controls have none.
 *
 * Child windows lie above everything that is drawn. Where something of the app covers a control, or
 * it is faded, turned or on a gradient, a picture of the window is drawn in its place, and the
 * window stays there without a visible part. */
#include "win32_host.h"
#include <commctrl.h>
#include <math.h>
#include <uxtheme.h>

enum { UNITS = 100000 }; /* a trackbar counts in whole steps */

static HANDLE styles = INVALID_HANDLE_VALUE;
static HFONT font;
static HBRUSH backdrop;
static COLORREF backdrop_color;

/* ---- the themed controls ---- */

/* Windows gives a program the old controls unless a manifest asks for version 6. A library has no
 * say in the program's manifest, so it brings one of its own while it creates them. */
static const char manifest[] =
    "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
    "<assembly xmlns=\"urn:schemas-microsoft-com:asm.v1\" manifestVersion=\"1.0\"><dependency><dependentAssembly>"
    "<assemblyIdentity type=\"win32\" name=\"Microsoft.Windows.Common-Controls\" version=\"6.0.0.0\" processorArchitecture=\"*\" publicKeyToken=\"6595b64144ccf1df\" language=\"*\"/>"
    "</dependentAssembly></dependency></assembly>";

ULONG_PTR bn_styles_on(void) {
    ULONG_PTR cookie = 0;
    if (styles != INVALID_HANDLE_VALUE) ActivateActCtx(styles, &cookie);
    return cookie;
}
void bn_styles_off(ULONG_PTR cookie) { if (cookie) DeactivateActCtx(0, cookie); }

BOOL bn_control_start(void) {
    static BOOL done;
    if (done) return TRUE;
    done = TRUE;
    WCHAR folder[MAX_PATH], path[MAX_PATH];
    if (GetTempPathW(MAX_PATH, folder) && GetTempFileNameW(folder, L"bn", 0, path)) {
        HANDLE f = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_TEMPORARY, NULL);
        DWORD n = 0;
        BOOL ok = f != INVALID_HANDLE_VALUE && WriteFile(f, manifest, sizeof manifest - 1, &n, NULL) && n == sizeof manifest - 1;
        if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
        ACTCTXW c;
        memset(&c, 0, sizeof c);
        c.cbSize = sizeof c;
        c.lpSource = path;
        if (ok) styles = CreateActCtxW(&c);
        DeleteFileW(path);
    }
    ULONG_PTR cookie = bn_styles_on();
    /* Loaded by name, as the version comes from what is active now. */
    HMODULE m = LoadLibraryW(L"comctl32.dll");
    BOOL(WINAPI *init)(const INITCOMMONCONTROLSEX *) = NULL;
    FARPROC p = m ? GetProcAddress(m, "InitCommonControlsEx") : NULL;
    memcpy(&init, &p, sizeof init);
    INITCOMMONCONTROLSEX c = {sizeof c, ICC_STANDARD_CLASSES | ICC_BAR_CLASSES | ICC_PROGRESS_CLASS};
    if (init) init(&c);
    bn_styles_off(cookie);
    return TRUE;
}

/* ---- the windows ---- */

static void changed(BnView *v) {
    BnControlBox *c = v->control;
    c->picture_old = TRUE;
    if (c->own || !c->window) bn_redraw(v);
}

static BOOL relayed; /* the press comes from the main window, which has looked at it already */

/* What the user does to a control's window concerns the views around it as well. */
static LRESULT CALLBACK control_proc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    BnView *v = (BnView *)GetWindowLongPtrW(w, GWLP_USERDATA);
    if (!v) return DefWindowProcW(w, msg, wp, lp);
    WNDPROC base = v->control->base;
    uint64_t id = v->id;
    if (msg >= WM_MOUSEFIRST && msg <= WM_MOUSELAST && msg != WM_MOUSEWHEEL && msg != WM_MOUSEHWHEEL) {
        POINT p = {(short)LOWORD(lp), (short)HIWORD(lp)};
        MapWindowPoints(w, bn_host.window, &p, 1);
        float x = (float)p.x / bn_host.scale, y = (float)p.y / bn_host.scale;
        if (msg == WM_MOUSEMOVE && GetCapture() != w) {
            TRACKMOUSEEVENT t = {sizeof t, TME_LEAVE, w, 0};
            TrackMouseEvent(&t);
            bn_mouse_move(x, y);
        }
        if (msg == WM_LBUTTONDOWN || msg == WM_LBUTTONDBLCLK) {
            if (!relayed) {
                bn_by_pointer();
                if (bn_dismiss(v) || !bn_is_reached(v)) return 0;
            }
            bn_focus(v, BN_BY_POINTER);
        }
        if (msg == WM_RBUTTONDOWN) { bn_mouse_down(2, x, y); return 0; }
    }
    switch (msg) {
    case WM_MOUSELEAVE: bn_mouse_leave(); break;
    case WM_MOUSEWHEEL: case WM_MOUSEHWHEEL: return SendMessageW(bn_host.window, msg, wp, lp); /* a slider would move */
    case WM_KEYDOWN: case WM_KEYUP: case WM_SYSKEYDOWN: case WM_SYSKEYUP: if (bn_key(msg, wp, lp)) return 0; break;
    case WM_KILLFOCUS: if ((HWND)wp != bn_host.window && !IsChild(bn_host.window, (HWND)wp)) bn_window_focus(FALSE); break;
    case WM_ERASEBKGND: if (v->control->kind != BN_PROGRESS) return 1; break; /* each draws what is behind it as well */
    default: break;
    }
    LRESULT r = CallWindowProcW(base, w, msg, wp, lp);
    /* The app may have removed the view meanwhile. */
    if (bn_find(id) == v && v->control && v->control->own && msg != WM_PRINTCLIENT && msg != WM_PAINT && msg != WM_ERASEBKGND && msg != WM_NCHITTEST && msg != WM_WINDOWPOSCHANGING && msg != WM_WINDOWPOSCHANGED && msg != WM_GETTEXT && msg != WM_SETCURSOR) changed(v);
    return r;
}

/* Whether to draw for a dark ground. The user's setting holds, unless the app plainly has the other
 * kind of ground there: then letters in the color of the setting could not be seen. */
static BOOL dark_on(COLORREF ground) {
    int light = (GetRValue(ground) * 299 + GetGValue(ground) * 587 + GetBValue(ground) * 114) / 1000;
    return bn_host.contrast ? bn_host.dark : light < (bn_host.dark ? 160 : 64);
}

static uint32_t ink_of(const BnControlBox *c) { return bn_host.contrast ? bn_ink() : c->dark ? 0xffffffff : 0x1a1a1aff; }

static void dress(BnControlBox *c) {
    c->dark = dark_on(c->behind);
    if (!c->window) return;
    SetWindowTheme(c->window, c->dark && !bn_host.contrast ? L"DarkMode_Explorer" : NULL, NULL);
    SendMessageW(c->window, WM_SETFONT, (WPARAM)font, TRUE);
    InvalidateRect(c->window, NULL, TRUE);
}

void bn_controls_settings(void) {
    NONCLIENTMETRICSW m;
    memset(&m, 0, sizeof m);
    m.cbSize = sizeof m;
    HFONT old = font;
    font = SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof m, &m, 0, bn_host.dpi) ? CreateFontIndirectW(&m.lfMessageFont) : NULL;
    for (BnView *v = bn_host.stage; v; v = bn_next_in_tree(v, bn_host.stage)) if (v->control) { dress(v->control); changed(v); }
    if (old) DeleteObject(old);
}

static void make_window(BnView *v) {
    static const struct { const WCHAR *name; DWORD style; } kinds[] = {
        [BN_BUTTON] = {L"BUTTON", BS_PUSHBUTTON}, [BN_CHECKBOX] = {L"BUTTON", BS_AUTOCHECKBOX},
        [BN_SLIDER] = {TRACKBAR_CLASSW, TBS_HORZ | TBS_NOTICKS | TBS_BOTH}, [BN_PROGRESS] = {PROGRESS_CLASSW, PBS_SMOOTH}};
    BnControlBox *c = v->control;
    if (c->kind >= ARRAYSIZE(kinds) || !kinds[c->kind].name) return;
    if (!font) bn_controls_settings();
    ULONG_PTR cookie = bn_styles_on();
    c->window = CreateWindowExW(0, kinds[c->kind].name, L"", WS_CHILD | WS_CLIPSIBLINGS | kinds[c->kind].style, 0, 0, 10, 10, bn_host.window, NULL, GetModuleHandleW(NULL), NULL);
    bn_styles_off(cookie);
    if (!c->window) return;
    SetWindowLongPtrW(c->window, GWLP_USERDATA, (LONG_PTR)v);
    c->base = (WNDPROC)SetWindowLongPtrW(c->window, GWLP_WNDPROC, (LONG_PTR)control_proc);
    dress(c);
    if (c->kind == BN_SLIDER) {
        SendMessageW(c->window, TBM_SETRANGEMIN, FALSE, 0);
        SendMessageW(c->window, TBM_SETRANGEMAX, FALSE, UNITS);
        SendMessageW(c->window, TBM_SETLINESIZE, 0, UNITS / 100);
        SendMessageW(c->window, TBM_SETPAGESIZE, 0, UNITS / 10);
    }
    if (c->kind == BN_PROGRESS) SendMessageW(c->window, PBM_SETRANGE32, 0, UNITS);
}

void bn_control_enable(BnView *v) {
    if (v->control->window) EnableWindow(v->control->window, bn_enabled(v));
    changed(v);
}

static int units_of(const BnControlBox *c) { return c->hi > c->lo ? (int)lround(min(max((c->value - c->lo) / (c->hi - c->lo), 0), 1) * UNITS) : 0; }

void bn_control_set(BnView *v, BnIn *in) {
    BnControl to = bn_control(in);
    if (in->bad) return;
    BnControlBox *c = v->control;
    if (c && c->kind != to.kind) {
        bn_control_free(c);
        c = v->control = NULL;
    }
    BOOL made = !c;
    if (made) {
        c = v->control = bn_alloc(sizeof *c);
        c->kind = to.kind;
        c->label = bn_wide("", 0);
        c->value = to.kind == BN_PROGRESS ? 0 : NAN;
        make_window(v);
        if (c->window) EnableWindow(c->window, bn_enabled(v));
    }
    WCHAR *label = bn_wide(to.label.p, to.label.len);
    if (wcscmp(label, c->label) != 0) {
        free(c->label);
        c->label = label;
        if (c->kind == BN_BUTTON || c->kind == BN_CHECKBOX) {
            /* A single & would underline the next letter. */
            size_t n = wcslen(label);
            WCHAR *shown = bn_alloc((2 * n + 1) * sizeof *shown), *p = shown;
            for (size_t i = 0; i < n; i++) { if (label[i] == L'&') *p++ = L'&'; *p++ = label[i]; }
            SetWindowTextW(c->window, shown);
            free(shown);
        }
    } else {
        free(label);
    }
    BOOL was_endless = c->kind == BN_PROGRESS && !made && c->value < 0;
    c->lo = to.lo;
    c->hi = max(to.hi, to.lo);
    /* If the user moved on, the app answers that next. */
    if (!bn_is_waiting(v, c->kind == BN_SLIDER ? BN_EV_NUMBER : BN_EV_TOGGLE)) c->value = to.value;
    if (c->kind == BN_SLIDER) c->value = min(max(c->value, c->lo), c->hi);
    if (c->kind == BN_CHECKBOX) SendMessageW(c->window, BM_SETCHECK, c->value != 0 ? BST_CHECKED : BST_UNCHECKED, 0);
    if (c->kind == BN_SLIDER) SendMessageW(c->window, TBM_SETPOS, TRUE, units_of(c));
    if (c->kind == BN_PROGRESS) {
        BOOL endless = c->value < 0;
        LONG_PTR style = GetWindowLongPtrW(c->window, GWL_STYLE);
        if (endless != was_endless) {
            SetWindowLongPtrW(c->window, GWL_STYLE, endless ? style | PBS_MARQUEE : style & ~(LONG_PTR)PBS_MARQUEE);
            SendMessageW(c->window, PBM_SETMARQUEE, endless, 30);
        }
        if (!endless) SendMessageW(c->window, PBM_SETPOS, (WPARAM)lround(min(c->value, 1) * UNITS), 0);
    }
    changed(v);
}

void bn_control_free(BnControlBox *c) {
    if (!c) return;
    if (c->window) {
        SetWindowLongPtrW(c->window, GWLP_USERDATA, 0);
        SetWindowLongPtrW(c->window, GWLP_WNDPROC, (LONG_PTR)c->base);
        DestroyWindow(c->window);
    }
    BN_FREE(c->picture);
    free(c->label);
    free(c);
}

/* ---- sizes ---- */

enum { SLIDER_H = 26, PROGRESS_H = 15, SWITCH_W = 40, SWITCH_H = 20, RING = 20 };

void bn_control_measure(BnControl c, double *w, double *h, double *baseline) {
    BnTextStyle plain;
    memset(&plain, 0, sizeof plain);
    plain.family.p = "";
    if (c.kind == BN_BUTTON || c.kind == BN_CHECKBOX) {
        WCHAR *label = bn_wide(c.label.p, c.label.len);
        BnExtent e;
        BnFontInfo f = bn_font_info(&plain);
        BnLayout *l = bn_line_layout(&plain, label, (int)wcslen(label), 0, &e);
        BN_FREE(l);
        free(label);
        /* The controls write with GDI, whose letters can be a little wider. */
        *w = ceil(e.w * 1.02) + (c.kind == BN_BUTTON ? 24 : e.w > 0 ? 13 + 8 : 13);
        *h = max(ceil(f.line), 13) + (c.kind == BN_BUTTON ? 8 : 2);
        *baseline = (*h - f.line) / 2 + f.ascent;
        return;
    }
    static const struct { uint8_t w, h; } sizes[] = {[BN_SWITCH] = {SWITCH_W, SWITCH_H}, [BN_SLIDER] = {120, SLIDER_H}, [BN_PROGRESS] = {120, PROGRESS_H}, [BN_SPINNER] = {RING, RING}};
    if (c.kind >= ARRAYSIZE(sizes)) return;
    *w = sizes[c.kind].w;
    *h = *baseline = sizes[c.kind].h;
}

/* ---- drawing ---- */

static BnView **drawn;
static int n_drawn, room_drawn, apart;
static RECT drawn_in; /* around all of them */

void bn_controls_begin(void) { n_drawn = apart = 0; }
void bn_control_apart(int by) { apart += by; }

static RECT pixels(BnBox b) {
    float s = bn_host.scale;
    RECT r = {(LONG)lroundf((b.left + bn_gfx.origin.x) * s), (LONG)lroundf((b.top + bn_gfx.origin.y) * s), (LONG)lroundf((b.right + bn_gfx.origin.x) * s), (LONG)lroundf((b.bottom + bn_gfx.origin.y) * s)};
    return r;
}

void bn_control_cover(BnBox area) {
    if (!n_drawn) return;
    RECT r = pixels(bn_overlap(area, bn_gfx.clip)), both;
    if (!IntersectRect(&both, &r, &drawn_in)) return;
    for (int i = 0; i < n_drawn; i++) if (IntersectRect(&both, &r, &drawn[i]->control->at)) drawn[i]->control->covered = TRUE;
}

static uint32_t over_color(uint32_t top, uint32_t below) {
    uint32_t a = top & 0xff, out = 0xff;
    for (int s = 8; s < 32; s += 8) out |= (((top >> s) & 0xff) * a + ((below >> s) & 0xff) * (255 - a) + 127) / 255 << s;
    return out;
}

/* The one color behind a view, or FALSE if there is more than one. */
static BOOL ground_of(const BnView *v, uint32_t *color) {
    const BnView *p = v->parent;
    if (!p || p == bn_host.stage) {
        *color = bn_ground();
        return TRUE;
    }
    BOOL plain = ground_of(p, color);
    if ((p->look.bg & 0xff) == 0xff) plain = TRUE;
    if (p->look.bg & 0xff) *color = over_color(p->look.bg, *color);
    if (p->look.n_gradients || (p->easing && p->look.animate & BN_ANIMATE_COLORS)) plain = FALSE;
    return plain;
}

static COLORREF rgb_of(uint32_t c) { return RGB(c >> 24, (c >> 16) & 0xff, (c >> 8) & 0xff); }

/* A picture of the control's window with its transparency, which a window itself does not tell: it is
 * drawn on black and on white, and what differs shines through. */
static void take_picture(BnControlBox *c, int w, int h) {
    BITMAPINFO info;
    memset(&info, 0, sizeof info);
    info.bmiHeader.biSize = sizeof info.bmiHeader;
    info.bmiHeader.biWidth = w;
    info.bmiHeader.biHeight = -h;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    HDC dc = CreateCompatibleDC(NULL);
    uint32_t *bits[2] = {NULL, NULL};
    HBITMAP maps[2];
    COLORREF behind = c->behind;
    for (int i = 0; i < 2; i++) {
        maps[i] = CreateDIBSection(dc, &info, DIB_RGB_COLORS, (void **)&bits[i], NULL, 0);
        if (!maps[i] || !bits[i]) continue;
        HGDIOBJ old = SelectObject(dc, maps[i]);
        RECT all = {0, 0, w, h};
        c->behind = i ? RGB(255, 255, 255) : RGB(0, 0, 0);
        FillRect(dc, &all, GetStockObject(i ? WHITE_BRUSH : BLACK_BRUSH));
        SendMessageW(c->window, WM_PRINTCLIENT, (WPARAM)dc, PRF_CLIENT | PRF_ERASEBKGND);
        GdiFlush();
        SelectObject(dc, old);
    }
    c->behind = behind;
    BN_FREE(c->picture);
    if (bits[0] && bits[1]) {
        BnPixmap p = {bits[0], w, h};
        for (size_t i = 0; i < (size_t)w * (size_t)h; i++) {
            uint32_t b = bits[0][i], a = 255 - min(((bits[1][i] >> 8) & 0xff) - min((b >> 8) & 0xff, (bits[1][i] >> 8) & 0xff), 255), out = a << 24;
            for (int s = 0; s < 24; s += 8) out |= min((b >> s) & 0xff, a) << s;
            bits[0][i] = out;
        }
        c->picture = bn_bitmap(&p, w, h, 0);
    }
    for (int i = 0; i < 2; i++) if (maps[i]) DeleteObject(maps[i]);
    DeleteDC(dc);
    c->picture_old = FALSE;
    c->picture_age = bn_gfx_age();
}

static uint32_t accent(void) {
    DWORD v = 0, size = sizeof v;
    if (bn_host.contrast) return bn_system_color(COLOR_HIGHLIGHT);
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\DWM", L"AccentColor", RRF_RT_REG_DWORD, NULL, &v, &size) != ERROR_SUCCESS) return 0x0067c0ff;
    return (v & 0xff) << 24 | (v & 0xff00) << 8 | (v & 0xff0000) >> 8 | 0xff;
}

static void fill_round(float l, float t, float r, float b, float radius, uint32_t color) {
    BnRound s = {{l, t, r, b}, {radius, radius, radius, radius}, {radius, radius, radius, radius}};
    BnGeometry *g = bn_round_shape(&s, NULL);
    bn_fill_shape(g, bn_solid(color));
    BN_FREE(g);
}

static void draw_switch(BnView *v, BnBox b) {
    BnControlBox *c = v->control;
    float w = SWITCH_W, h = SWITCH_H, x = b.left, y = b.top + max((b.bottom - b.top - h) / 2, 0), r = h / 2;
    uint32_t behind;
    ground_of(v, &behind);
    c->behind = rgb_of(behind);
    c->dark = dark_on(c->behind);
    uint32_t ink = ink_of(c) & 0xffffff00;
    BOOL on = c->value != 0, enabled = bn_enabled(v);
    uint32_t edge = ink | (enabled ? 0x9c : 0x5c), off = ink | 0x5c, dot = 0xffffffff;
    if (bn_host.contrast) {
        /* Full colors only, those that the user has chosen. */
        off = bn_system_color(COLOR_GRAYTEXT);
        edge = enabled ? bn_ink() : off;
        dot = bn_system_color(enabled ? COLOR_HIGHLIGHTTEXT : COLOR_WINDOW);
    }
    float knob = v->hovered && enabled ? 7 : 6;
    if (on) {
        uint32_t a = accent();
        fill_round(x, y, x + w, y + h, r, enabled ? a : off);
        fill_round(x + w - r - knob, y + r - knob, x + w - r + knob, y + r + knob, knob, dot);
    } else {
        BnSides by = {1, 1, 1, 1};
        BnRound out = {{x, y, x + w, y + h}, {r, r, r, r}, {r, r, r, r}}, in = bn_round_in(out, by);
        if (!bn_host.contrast) fill_round(x, y, x + w, y + h, r, ink | 0x0a);
        BnGeometry *g = bn_round_shape(&out, &in);
        bn_fill_shape(g, bn_solid(edge));
        BN_FREE(g);
        fill_round(x + r - knob, y + r - knob, x + r + knob, y + r + knob, knob, edge);
    }
    if (v->focused && bn_host.focus_visible) {
        BnSides by = {2, 2, 2, 2};
        BnRound out = {{x - 3, y - 3, x + w + 3, y + h + 3}, {r + 3, r + 3, r + 3, r + 3}, {r + 3, r + 3, r + 3, r + 3}}, in = bn_round_in(out, by);
        BnGeometry *g = bn_round_shape(&out, &in);
        bn_fill_shape(g, bn_solid(bn_host.contrast ? bn_ink() : ink | 0xe4));
        BN_FREE(g);
    }
}

static void draw_ring(BnBox b) {
    enum { STEPS = 24 };
    float size = min(b.right - b.left, b.bottom - b.top), width = max(size / 9, 1.5f), r = (size - width) / 2;
    float cx = (b.left + b.right) / 2, cy = (b.top + b.bottom) / 2;
    if (r <= 0) return;
    float turn = bn_host.still ? 0 : (float)fmod(bn_now() / 1100, 1) * 6.2831853f;
    BnSink *s;
    BnGeometry *g = bn_path(&s);
    if (!g) return;
    for (int i = 0; i <= STEPS; i++) {
        float a = turn + 4.4f * (float)i / STEPS;
        BnPoint p = {cx + r * sinf(a), cy - r * cosf(a)};
        if (i) s->v->AddLine(s, p); else s->v->BeginFigure(s, p, 1);
    }
    s->v->EndFigure(s, 0);
    s->v->Close(s);
    s->v->Release(s);
    static IUnknown *round_ends;
    if (!round_ends) {
        BnStroke k = {BN_CAP_ROUND, BN_CAP_ROUND, BN_CAP_FLAT, BN_JOIN_ROUND, 10, BN_DASH_SOLID, 0};
        bn_gfx.factory->v->CreateStrokeStyle(bn_gfx.factory, &k, NULL, 0, &round_ends);
    }
    bn_gfx.dc->v->DrawGeometry(bn_gfx.dc, g, bn_solid(accent()), width, round_ends);
    BN_FREE(g);
}

BOOL bn_control_moves(const BnView *v) {
    const BnControlBox *c = v->control;
    return !bn_host.still && (c->kind == BN_SPINNER || (c->own && c->kind == BN_PROGRESS && c->value < 0));
}

void bn_control_draw(BnView *v, BnBox in) {
    BnControlBox *c = v->control;
    if (!c) return;
    if (c->kind == BN_SWITCH) { draw_switch(v, in); return; }
    if (c->kind == BN_SPINNER) { if (bn_control_moves(v)) bn_want_tick(); draw_ring(in); return; }
    if (!c->window) return;
    /* These keep their height in a larger or smaller place. */
    float tall = c->kind == BN_SLIDER ? SLIDER_H : c->kind == BN_PROGRESS ? min(PROGRESS_H, in.bottom - in.top) : 0;
    if (tall > 0) {
        in.top = (in.top + in.bottom - tall) / 2;
        in.bottom = in.top + tall;
    }
    BnMatrix m = bn_gfx.world;
    uint32_t behind;
    BOOL plain = ground_of(v, &behind), still = m.a == 1 && m.d == 1 && m.b == 0 && m.c == 0;
    COLORREF color = rgb_of(behind);
    if (color != c->behind) {
        c->behind = color;
        if (dark_on(color) != c->dark) { dress(c); changed(v); }
        InvalidateRect(c->window, NULL, TRUE);
    }
    c->at = pixels(bn_box_of(m, in));
    c->clip = pixels(bn_gfx.clip);
    c->covered = FALSE;
    c->must_draw = !plain || !still || apart > 0;
    if (n_drawn == room_drawn) {
        room_drawn = room_drawn ? 2 * room_drawn : 32;
        drawn = realloc(drawn, (size_t)room_drawn * sizeof *drawn);
        if (!drawn) abort();
    }
    drawn[n_drawn++] = v;
    c->drawn_no = bn_picture_no();
    if (n_drawn == 1) drawn_in = c->at;
    else UnionRect(&drawn_in, &drawn_in, &c->at);
    if (!c->own) return;
    int w = (int)lroundf((in.right - in.left) * bn_host.scale), h = (int)lroundf((in.bottom - in.top) * bn_host.scale);
    if (w <= 0 || h <= 0) return;
    RECT r;
    GetClientRect(c->window, &r);
    if (r.right != w || r.bottom != h) {
        SetWindowPos(c->window, NULL, 0, 0, w, h, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        c->picture_old = TRUE;
    }
    if (c->picture_old || c->picture_age != bn_gfx_age() || !c->picture || bn_control_moves(v)) take_picture(c, w, h);
    BnBox to = {in.left, in.top, in.left + (float)w / bn_host.scale, in.top + (float)h / bn_host.scale};
    if (c->picture) bn_gfx.dc->v->DrawBitmap(bn_gfx.dc, c->picture, &to, bn_gfx.opacity, still ? BN_INTERPOLATE_NEAREST : BN_INTERPOLATE_LINEAR, NULL);
}

BOOL bn_controls_settle(void) {
    BOOL again = FALSE;
    for (int i = 0; i < n_drawn; i++) {
        BnControlBox *c = drawn[i]->control;
        BOOL own = c->must_draw || c->covered;
        again |= own != c->own;
        if (own != c->own) c->picture_old = TRUE;
        c->own = own;
    }
    return again;
}

/* ---- places ---- */

void bn_controls_place(void) {
    UINT32 now = bn_picture_no();
    for (BnView *v = bn_host.stage; v; v = bn_next_in_tree(v, bn_host.stage)) {
        BnControlBox *c = v->control;
        if (!c || !c->window) continue;
        BOOL here = c->drawn_no == now;
        RECT at = c->at, clip = c->clip, both;
        if (!here || c->own || !IntersectRect(&both, &at, &clip)) SetRectEmpty(&clip);
        if (!here && !v->focused) {
            if (c->shown) ShowWindow(c->window, SW_HIDE);
            c->shown = FALSE;
            continue;
        }
        BOOL moved = !EqualRect(&at, &c->put);
        if (moved || !EqualRect(&clip, &c->put_clip) || !c->shown) {
            BOOL whole = clip.left <= at.left && clip.top <= at.top && clip.right >= at.right && clip.bottom >= at.bottom;
            /* The window takes over the region. */
            SetWindowRgn(c->window, whole ? NULL : CreateRectRgn(clip.left - at.left, clip.top - at.top, clip.right - at.left, clip.bottom - at.top), TRUE);
            SetWindowPos(c->window, NULL, at.left, at.top, at.right - at.left, at.bottom - at.top, SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOCOPYBITS | (c->shown ? 0 : SWP_SHOWWINDOW));
            c->put = at;
            c->put_clip = clip;
            c->shown = TRUE;
        }
        /* Together with the page: while something on it moves, the page is always to be painted first
         * and the control would wait. */
        UpdateWindow(c->window);
    }
}

/* ---- what the user does ---- */

static void push(uint8_t kind, const BnView *v, double a) {
    BnEvent e = {.kind = kind, .id = v->id, .a = a};
    bn_push(e);
}

BOOL bn_control_takes_keys(const BnView *v) { return v->control && v->control->kind != BN_PROGRESS && v->control->kind != BN_SPINNER; }

static void toggle(BnView *v) {
    BnControlBox *c = v->control;
    c->value = c->value == 0;
    if (c->window) SendMessageW(c->window, BM_SETCHECK, c->value != 0 ? BST_CHECKED : BST_UNCHECKED, 0);
    push(BN_EV_TOGGLE, v, c->value);
    changed(v);
    bn_access_changed();
}

BOOL bn_control_press(BnView *v) {
    uint8_t kind = v->control->kind;
    if (kind == BN_BUTTON) push(BN_EV_PRESS, v, 1);
    else if (kind == BN_CHECKBOX || kind == BN_SWITCH) toggle(v);
    else return FALSE;
    return TRUE;
}

BOOL bn_control_slide(BnView *v, double value) {
    BnControlBox *c = v->control;
    if (c->kind != BN_SLIDER) return FALSE;
    value = min(max(value, c->lo), c->hi);
    if (value == c->value) return TRUE;
    c->value = value;
    SendMessageW(c->window, TBM_SETPOS, TRUE, units_of(c));
    push(BN_EV_NUMBER, v, value);
    changed(v);
    return TRUE;
}

BOOL bn_control_message(UINT msg, WPARAM w, LPARAM l, LRESULT *out) {
    if (msg != WM_COMMAND && msg != WM_HSCROLL && msg != WM_CTLCOLORBTN && msg != WM_CTLCOLORSTATIC) return FALSE;
    HWND from = (HWND)l;
    BnView *v = from && GetParent(from) == bn_host.window ? (BnView *)GetWindowLongPtrW(from, GWLP_USERDATA) : NULL;
    if (!v || !v->control || v->control->window != from) return FALSE;
    BnControlBox *c = v->control;
    *out = 0;
    if (msg == WM_COMMAND) {
        if (HIWORD(w) != BN_CLICKED) return TRUE;
        if (c->kind == BN_BUTTON) push(BN_EV_PRESS, v, 1);
        if (c->kind == BN_CHECKBOX) {
            c->value = SendMessageW(from, BM_GETCHECK, 0, 0) == BST_CHECKED;
            push(BN_EV_TOGGLE, v, c->value);
        }
        return TRUE;
    }
    if (msg == WM_HSCROLL) {
        int at = (int)SendMessageW(from, TBM_GETPOS, 0, 0);
        if (at == units_of(c)) return TRUE;
        c->value = at == UNITS ? c->hi : c->lo + (c->hi - c->lo) * at / UNITS;
        push(BN_EV_NUMBER, v, c->value);
        return TRUE;
    }
    if (!backdrop || backdrop_color != c->behind) {
        if (backdrop) DeleteObject(backdrop);
        backdrop = CreateSolidBrush(c->behind);
        backdrop_color = c->behind;
    }
    SetBkColor((HDC)w, c->behind);
    SetTextColor((HDC)w, rgb_of(ink_of(c)));
    *out = (LRESULT)backdrop;
    return TRUE;
}

void bn_control_focus(BnView *v, BOOL on) {
    HWND w = v->control->window;
    if (!w) { changed(v); return; }
    if (on) {
        SendMessageW(w, WM_UPDATEUISTATE, MAKEWPARAM(bn_host.focus_visible ? UIS_CLEAR : UIS_SET, UISF_HIDEFOCUS), 0);
        if (GetFocus() != w) SetFocus(w);
    } else if (GetFocus() == w) {
        SetFocus(bn_host.window);
    }
    changed(v);
}

void bn_control_mouse(BnView *v, int phase, float x, float y) {
    BnControlBox *c = v->control;
    if (c->window) {
        /* Its picture was pressed. The window takes the mouse and goes on by itself. */
        if (phase != 0) return;
        BnPoint p = bn_apply_to(bn_view_world(v), x, y);
        relayed = TRUE;
        SendMessageW(c->window, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM((int)(p.x * bn_host.scale) - c->at.left, (int)(p.y * bn_host.scale) - c->at.top));
        relayed = FALSE;
        return;
    }
    if (phase == 0) c->held = TRUE;
    BnRect f = bn_view_frame(v);
    if (phase == 2 && c->held && x >= 0 && y >= 0 && x < f.w && y < f.h) bn_control_press(v);
    if (phase == 2) c->held = FALSE;
}

BOOL bn_control_key(BnView *v, UINT vk, uint32_t mods, BOOL down, BOOL repeat) {
    BnControlBox *c = v->control;
    if (mods) return FALSE;
    if (c->kind == BN_SLIDER) return vk == VK_LEFT || vk == VK_RIGHT || vk == VK_UP || vk == VK_DOWN || vk == VK_HOME || vk == VK_END || vk == VK_PRIOR || vk == VK_NEXT;
    if (!bn_control_takes_keys(v) || (vk != VK_SPACE && vk != VK_RETURN)) return FALSE;
    if (vk == VK_SPACE && c->window) return TRUE; /* it shows as pressed until the key comes up */
    if (down && !repeat) bn_control_press(v);
    return TRUE;
}
