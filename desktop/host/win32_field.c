/* Ported from nsh crates/nsh-platform-windows/src/text_input.rs and richedit.rs (Apache-2.0,
 * Copyright 2026 Longbridge), changed.
 *
 * Text fields. The editing is done by RichEdit's text services, which work without a window of their
 * own, so that a field can lie anywhere among the views. The services keep the text, the selection
 * and the undo history, and work with the input methods; the cursor, the hint and the background are
 * drawn here.
 *
 * Inside the services lines end with \r, everywhere else with \n. */
#include "win32_host.h"
#include <imm.h>
#include <math.h>
#include <richedit.h>

typedef HRESULT(BN_CALL *MakeServices)(IUnknown *, BnTextHost *, IUnknown **);

struct BnEdit {
    BnTextHost host; /* first: the services hold this pointer */
    LONG refs;
    BnView *view;    /* NULL for one that only measures */
    BnServices *services;
    BOOL direct;     /* it draws with Direct2D */

    /* As the app has set it. */
    BnField field;   /* its strings are not used */
    uint32_t caret, chosen; /* colors of the caret and of what is selected, 0 for the system's */
    COLORREF chosen_back;   /* the last one over what is behind the field */
    char *family;
    WCHAR *hint;
    WCHAR *text;     /* as last told or set, with \n */
    WCHAR *waiting;  /* set by the app while an input method was at work */

    /* What the services ask for. */
    CHARFORMAT2W letters;
    PARAFORMAT2 lines;
    DWORD bits;
    RECT client;     /* in pixels from the top left of the content */
    float scale;
    BnFontInfo font;
    uint32_t ink;
    int tail;        /* characters after the text that are the services' own */
    int sel_from, sel_to; /* what is selected, as last told or set */

    int caret_x, caret_y, caret_w, caret_h;
    BOOL caret_on, lit;
    BOOL busy;       /* what it announces now was not done by the user */
    BOOL noted, composing, ime, focused, empty, later;
    BOOL fresh;      /* a click gave it the focus, and is to select what is in it */
    BnRect told_caret;
    WCHAR *told_composed;
    WCHAR high;      /* the first half of a character */
    double turned;   /* of the wheel, not yet scrolled */

    BnBitmap *picture;
    UINT32 picture_age;
    RECT picture_of;
    BOOL stale;
};

static const IID IID_Host = {0x13e670f4, 0x1a5a, 0x11cf, {0xab, 0xeb, 0x00, 0xaa, 0x00, 0xb6, 0x5e, 0xa1}};
static const IID IID_Host2 = {0x13e670f5, 0x1a5a, 0x11cf, {0xab, 0xeb, 0x00, 0xaa, 0x00, 0xb6, 0x5e, 0xa1}};

/* ---- timers, which the services expect of a window ---- */

typedef struct { UINT_PTR system; BnEdit *edit; UINT id; } Timer;
#define SETTLE 0xffffffffu /* the id of the one that is ours */
static Timer *timers;
static int n_timers, room_timers;

static void settle(BnEdit *e);
static LRESULT send(BnEdit *e, UINT msg, WPARAM w, LPARAM l);

static void stop_timer(BnEdit *e, UINT id, BOOL all) {
    for (int i = n_timers - 1; i >= 0; i--) {
        if (timers[i].edit != e || (!all && timers[i].id != id)) continue;
        KillTimer(NULL, timers[i].system);
        timers[i] = timers[--n_timers];
    }
}

static void CALLBACK on_timer(HWND w, UINT msg, UINT_PTR system, DWORD time) {
    (void)w; (void)msg; (void)time;
    for (int i = 0; i < n_timers; i++) {
        if (timers[i].system != system) continue;
        Timer t = timers[i];
        if (t.id == SETTLE) {
            stop_timer(t.edit, SETTLE, FALSE);
            t.edit->later = FALSE;
        } else {
            send(t.edit, WM_TIMER, t.id, 0);
        }
        settle(t.edit);
        return;
    }
}

static BOOL start_timer(BnEdit *e, UINT id, UINT ms) {
    stop_timer(e, id, FALSE);
    if (n_timers == room_timers) {
        room_timers = room_timers ? 2 * room_timers : 8;
        timers = realloc(timers, (size_t)room_timers * sizeof *timers);
        if (!timers) abort();
    }
    UINT_PTR system = SetTimer(NULL, 0, ms, on_timer);
    if (!system) return FALSE;
    Timer t = {system, e, id};
    timers[n_timers++] = t;
    return TRUE;
}

/* ---- what the services ask of their host ---- */

static BnEdit *of(BnTextHost *h) { return (BnEdit *)h; }

static void redraw(BnEdit *e) {
    e->stale = TRUE;
    if (e->view && !e->busy) bn_redraw(e->view);
}

static HRESULT BN_CALL host_query(BnTextHost *h, REFIID id, void **out) {
    if (!out) return E_POINTER;
    if (!IsEqualIID(id, &IID_IUnknown) && !IsEqualIID(id, &IID_Host) && !IsEqualIID(id, &IID_Host2)) {
        *out = NULL;
        return E_NOINTERFACE;
    }
    of(h)->refs++;
    *out = h;
    return S_OK;
}
static ULONG BN_CALL host_add(BnTextHost *h) { return (ULONG)++of(h)->refs; }
static ULONG BN_CALL host_release(BnTextHost *h) {
    ULONG n = (ULONG)--of(h)->refs;
    if (!n) free(of(h));
    return n;
}
static HDC BN_CALL host_dc(BnTextHost *h) { (void)h; return GetDC(bn_host.window); }
static INT BN_CALL host_release_dc(BnTextHost *h, HDC dc) { (void)h; return ReleaseDC(bn_host.window, dc); }
static BOOL BN_CALL host_show_bar(BnTextHost *h, INT bar, BOOL show) { (void)h; (void)bar; (void)show; return FALSE; }
static BOOL BN_CALL host_enable_bar(BnTextHost *h, INT flags, INT arrows) { (void)h; (void)flags; (void)arrows; return FALSE; }
static BOOL BN_CALL host_bar_range(BnTextHost *h, INT bar, LONG lo, INT hi, BOOL draw) { (void)h; (void)bar; (void)lo; (void)hi; (void)draw; return FALSE; }
static BOOL BN_CALL host_bar_at(BnTextHost *h, INT bar, INT at, BOOL draw) { (void)bar; (void)at; (void)draw; redraw(of(h)); return TRUE; }
static void BN_CALL host_invalidate(BnTextHost *h, const RECT *r, BOOL erase) { (void)r; (void)erase; redraw(of(h)); }
static void BN_CALL host_view_change(BnTextHost *h, BOOL update) { (void)update; redraw(of(h)); }
static BOOL BN_CALL host_make_caret(BnTextHost *h, HBITMAP picture, INT w, INT tall) {
    (void)picture;
    of(h)->caret_w = max(w, 1);
    of(h)->caret_h = tall;
    return TRUE;
}
static BOOL BN_CALL host_show_caret(BnTextHost *h, BOOL show) { of(h)->caret_on = show; redraw(of(h)); return TRUE; }
static BOOL BN_CALL host_caret_at(BnTextHost *h, INT x, INT y) { of(h)->caret_x = x; of(h)->caret_y = y; redraw(of(h)); return TRUE; }
static BOOL BN_CALL host_set_timer(BnTextHost *h, UINT id, UINT ms) { return start_timer(of(h), id, ms); }
static void BN_CALL host_kill_timer(BnTextHost *h, UINT id) { stop_timer(of(h), id, FALSE); }
static void BN_CALL host_scroll(BnTextHost *h, INT dx, INT dy, const RECT *part, const RECT *clip, HRGN region, RECT *update, UINT flags) {
    (void)dx; (void)dy; (void)part; (void)clip; (void)region; (void)update; (void)flags;
    redraw(of(h));
}
/* The window sees to these: it has the mouse while a button is down, the focus and the pointer. */
static void BN_CALL host_capture(BnTextHost *h, BOOL on) { (void)h; (void)on; }
static void BN_CALL host_focus(BnTextHost *h) { (void)h; }
static void BN_CALL host_cursor(BnTextHost *h, HCURSOR c, BOOL text) { (void)h; (void)c; (void)text; }
static HCURSOR BN_CALL host_cursor2(BnTextHost *h, HCURSOR c, BOOL text) { (void)h; (void)c; (void)text; return NULL; }

/* The services count from the content's corner; the view may be anywhere, and turned. */
static BOOL BN_CALL host_to_client(BnTextHost *h, POINT *p) {
    BnView *v = of(h)->view;
    BnPoint at;
    if (!v || !ScreenToClient(bn_host.window, p)) return FALSE;
    if (!bn_to_view(v, (float)p->x / bn_host.scale, (float)p->y / bn_host.scale, &at)) return FALSE;
    BnBox in = bn_view_inside(v);
    p->x = lroundf((at.x - in.left) * bn_host.scale);
    p->y = lroundf((at.y - in.top) * bn_host.scale);
    return TRUE;
}
static BOOL BN_CALL host_to_screen(BnTextHost *h, POINT *p) {
    BnView *v = of(h)->view;
    if (!v) return FALSE;
    BnBox in = bn_view_inside(v);
    BnPoint at = bn_apply_to(bn_view_world(v), (float)p->x / bn_host.scale + in.left, (float)p->y / bn_host.scale + in.top);
    p->x = lroundf(at.x * bn_host.scale);
    p->y = lroundf(at.y * bn_host.scale);
    return ClientToScreen(bn_host.window, p);
}
static HRESULT BN_CALL host_activate(BnTextHost *h, LONG *old) { (void)h; if (old) *old = 0; return S_OK; }
static HRESULT BN_CALL host_deactivate(BnTextHost *h, LONG state) { (void)h; (void)state; return S_OK; }
static HRESULT BN_CALL host_client(BnTextHost *h, RECT *r) { *r = of(h)->client; return S_OK; }
static HRESULT BN_CALL host_inset(BnTextHost *h, RECT *r) { (void)h; SetRectEmpty(r); return S_OK; }
static HRESULT BN_CALL host_letters(BnTextHost *h, const void **f) { *f = &of(h)->letters; return S_OK; }
static HRESULT BN_CALL host_lines(BnTextHost *h, const void **f) { *f = &of(h)->lines; return S_OK; }
static COLORREF BN_CALL host_color(BnTextHost *h, int index) {
    const BnEdit *e = of(h);
    if (e->chosen & 0xff && index == COLOR_HIGHLIGHT) return e->chosen_back;
    if (e->chosen & 0xff && index == COLOR_HIGHLIGHTTEXT) return RGB(e->ink >> 24, (e->ink >> 16) & 0xff, (e->ink >> 8) & 0xff);
    return GetSysColor(index);
}
static HRESULT BN_CALL host_back(BnTextHost *h, UINT32 *style) { (void)h; *style = 0; return S_OK; } /* see-through */
static HRESULT BN_CALL host_max(BnTextHost *h, DWORD *n) { (void)h; *n = 0x7fffffff; return S_OK; }
static HRESULT BN_CALL host_bars(BnTextHost *h, DWORD *bars) { *bars = of(h)->field.multiline ? WS_VSCROLL | ES_AUTOVSCROLL : ES_AUTOHSCROLL; return S_OK; }
static HRESULT BN_CALL host_password(BnTextHost *h, WCHAR *c) { (void)h; *c = 0x25cf; return S_OK; }
static HRESULT BN_CALL host_accelerator(BnTextHost *h, LONG *at) { (void)h; *at = -1; return S_OK; }
static HRESULT BN_CALL host_extent(BnTextHost *h, SIZEL *s) { (void)h; (void)s; return E_NOTIMPL; } /* no zoom */
static HRESULT BN_CALL host_changed(BnTextHost *h, const void *f) { (void)h; (void)f; return S_OK; }
static HRESULT BN_CALL host_bits(BnTextHost *h, DWORD mask, DWORD *bits) { *bits = of(h)->bits & mask; return S_OK; }

static HRESULT BN_CALL host_notify(BnTextHost *h, DWORD code, void *info) {
    BnEdit *e = of(h);
    (void)info;
    if (code == EN_STARTCOMPOSITION) e->composing = TRUE;
    else if (code == EN_ENDCOMPOSITION) e->composing = FALSE;
    else if (code != EN_CHANGE && code != EN_SELCHANGE) return S_OK;
    e->stale = TRUE;
    if (e->busy || !e->view) return S_OK;
    e->noted = TRUE;
    /* Input methods also write outside of the messages that are sent from here. */
    if (!e->later) e->later = start_timer(e, SETTLE, 0);
    return S_OK;
}

static HANDLE BN_CALL host_imm(BnTextHost *h) { (void)h; return ImmGetContext(bn_host.window); }
static void BN_CALL host_release_imm(BnTextHost *h, HANDLE c) { (void)h; ImmReleaseContext(bn_host.window, (HIMC)c); }
static HRESULT BN_CALL host_selection_bar(BnTextHost *h, LONG *w) { (void)h; *w = 0; return S_OK; }
static BOOL BN_CALL host_double(BnTextHost *h) { (void)h; return FALSE; }
static HRESULT BN_CALL host_window(BnTextHost *h, HWND *w) { (void)h; *w = bn_host.window; return S_OK; }
static HRESULT BN_CALL host_foreground(BnTextHost *h) { (void)h; return S_OK; }
static HPALETTE BN_CALL host_palette(BnTextHost *h) { (void)h; return NULL; }
static HRESULT BN_CALL host_asian(BnTextHost *h, LONG *flags) { (void)h; *flags = 0; return S_OK; }
static void BN_CALL host_freed(BnTextHost *h) { (void)h; }
static HRESULT BN_CALL host_edit_style(BnTextHost *h, DWORD item, DWORD *data) { (void)h; (void)item; *data = 0; return E_NOTIMPL; }
static HRESULT BN_CALL host_styles(BnTextHost *h, DWORD *style, DWORD *ex) { (void)h; *style = WS_VISIBLE | WS_CHILD; *ex = 0; return S_OK; }
static HRESULT BN_CALL host_drop_caret(BnTextHost *h, BOOL show, HDC dc, const RECT *r) { (void)h; (void)show; (void)dc; (void)r; return S_OK; }
static HRESULT BN_CALL host_no_caret(BnTextHost *h) { of(h)->caret_on = FALSE; redraw(of(h)); return S_OK; }
static HRESULT BN_CALL host_width(BnTextHost *h, LONG *w) { (void)h; *w = 0; return S_FALSE; }

static const BnTextHostVtbl host_vtbl = {
    host_query, host_add, host_release, host_dc, host_release_dc, host_show_bar, host_enable_bar, host_bar_range, host_bar_at,
    host_invalidate, host_view_change, host_make_caret, host_show_caret, host_caret_at, host_set_timer, host_kill_timer,
    host_scroll, host_capture, host_focus, host_cursor, host_to_client, host_to_screen, host_activate, host_deactivate,
    host_client, host_inset, host_letters, host_lines, host_color, host_back, host_max, host_bars, host_password,
    host_accelerator, host_extent, host_changed, host_changed, host_bits, host_notify, host_imm, host_release_imm,
    host_selection_bar, host_double, host_window, host_foreground, host_palette, host_asian, host_cursor2, host_freed,
    host_edit_style, host_styles, host_drop_caret, host_no_caret, host_width};

/* ---- the services ---- */

static HRESULT call(BnEdit *e, UINT msg, WPARAM w, LPARAM l, LRESULT *out) {
    *out = 0;
    return e->services ? e->services->v->TxSendMessage(e->services, msg, w, l, out) : S_FALSE;
}
static LRESULT send(BnEdit *e, UINT msg, WPARAM w, LPARAM l) {
    LRESULT out;
    call(e, msg, w, l, &out);
    return out;
}

/* The text as the services have it. The caller frees it. */
static WCHAR *raw_text(BnEdit *e, int *len) {
    BSTR all = NULL;
    if (e->services) e->services->v->TxGetText(e->services, &all);
    int n = max((all ? (int)SysStringLen(all) : 0) - e->tail, 0);
    WCHAR *t = bn_alloc(((size_t)n + 1) * sizeof *t);
    if (n) memcpy(t, all, (size_t)n * sizeof *t);
    SysFreeString(all);
    *len = n;
    return t;
}
static WCHAR *text_of(BnEdit *e, int *len) {
    WCHAR *t = raw_text(e, len);
    for (int i = 0; i < *len; i++) if (t[i] == L'\r' || t[i] == L'\v') t[i] = L'\n';
    return t;
}

/* Whether the lines stand at the right side: where text ends, or where it starts if the system's
 * language runs from right to left. */
static BOOL ends_right(const BnEdit *e) { return e->field.align != BN_ALIGN_CENTER && (e->field.align == BN_ALIGN_END) != bn_host.rtl; }

/* Lines that end with `end`, or without lines, a space for each break. Changes the text in place. */
void bn_set_breaks(WCHAR *t, WCHAR end) {
    WCHAR *to = t;
    for (const WCHAR *p = t; *p; p++) {
        if (*p == L'\r' && p[1] == L'\n') p++;
        *to++ = *p == L'\r' || *p == L'\n' ? end : *p;
    }
    *to = 0;
}

static void selection(BnEdit *e, int *from, int *to) {
    CHARRANGE r = {0, 0};
    send(e, EM_EXGETSEL, 0, (LPARAM)&r);
    *from = r.cpMin;
    *to = r.cpMax;
}
static void set_selection(BnEdit *e, int from, int to) {
    CHARRANGE r = {from, to};
    send(e, EM_EXSETSEL, 0, (LPARAM)&r);
}

static void tell(BnEdit *e, DWORD mask) {
    if (e->services) e->services->v->OnTxPropertyBitsChange(e->services, mask, (e->bits & mask) | (mask & (BN_TX_CLIENT_RECT | BN_TX_EXTENT | BN_TX_CHAR_FORMAT | BN_TX_PARA_FORMAT | BN_TX_SCROLL_BARS)));
}

static BOOL load(BnEdit *e) {
    static MakeServices make;
    static IID with_direct2d = {0x8d33f741, 0xcf58, 0x11ce, {0xa8, 0x9d, 0x00, 0xaa, 0x00, 0x6c, 0xad, 0xc5}};
    static IID older = {0x8d33f740, 0xcf58, 0x11ce, {0xa8, 0x9d, 0x00, 0xaa, 0x00, 0x6c, 0xad, 0xc5}};
    static BOOL looked;
    if (!looked) {
        looked = TRUE;
        HMODULE m = LoadLibraryExW(L"msftedit.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
        FARPROC p = m ? GetProcAddress(m, "CreateTextServices") : NULL;
        memcpy(&make, &p, sizeof make);
        /* The library knows the names itself. */
        const void *id = NULL;
        p = m ? GetProcAddress(m, "IID_ITextServices2") : NULL;
        memcpy(&id, &p, sizeof id);
        if (id) memcpy(&with_direct2d, id, sizeof with_direct2d);
        p = m ? GetProcAddress(m, "IID_ITextServices") : NULL;
        memcpy(&id, &p, sizeof id);
        if (id) memcpy(&older, id, sizeof older);
    }
    IUnknown *made = NULL;
    void *s = NULL;
    if (!make || FAILED(make(NULL, &e->host, &made)) || !made) return FALSE;
    e->direct = SUCCEEDED(IUnknown_QueryInterface(made, &with_direct2d, &s)) && s;
    if (!e->direct && FAILED(IUnknown_QueryInterface(made, &older, &s))) s = NULL;
    IUnknown_Release(made);
    e->services = s;
    return s != NULL;
}

/* The services of a field, or for `view` NULL some that only measure. */
static BnEdit *make_edit(BnView *view, const BnField *f) {
    BnEdit *e = bn_alloc(sizeof *e);
    e->host.v = &host_vtbl;
    e->refs = 1;
    e->view = view;
    e->busy = e->empty = e->stale = TRUE;
    e->field = *f;
    e->field.multiline = f->multiline;
    e->bits = BN_TX_RICH | BN_TX_NO_DRAG | BN_TX_HIDE_SELECTION | (f->multiline ? BN_TX_MULTILINE | BN_TX_WRAP : 0);
    e->text = bn_wide("", 0);
    e->hint = bn_wide("", 0);
    e->letters.cbSize = sizeof e->letters;
    e->lines.cbSize = sizeof e->lines;
    /* Wide until it has a place, or each letter that is put in would get a line of its own. */
    SetRect(&e->client, 0, 0, 4096, 256);
    if (!load(e)) return e;
    if (e->direct) e->bits |= BN_TX_D2D;
    e->services->v->OnTxInPlaceActivate(e->services, &e->client);
    /* Plain text would ignore the height of the lines. */
    send(e, EM_SETTEXTMODE, TM_RICHTEXT | TM_MULTILEVELUNDO | TM_MULTICODEPAGE, 0);
    send(e, EM_SETEVENTMASK, 0, ENM_CHANGE | ENM_SELCHANGE | ENM_STARTCOMPOSITION | ENM_ENDCOMPOSITION);
    /* Dictation, the emoji panel and the touch keyboard write through the text services framework. */
    send(e, EM_SETEDITSTYLE, SES_USECTF, SES_USECTF);
    /* Tells of changes while an input method composes, and keeps one font for all letters. */
    send(e, EM_SETLANGOPTIONS, 0, (send(e, EM_GETLANGOPTIONS, 0, 0) | IMF_IMEALWAYSSENDNOTIFY) & ~(LRESULT)(IMF_DUALFONT | IMF_SPELLCHECKING | IMF_TKBPREDICTION));
    send(e, EM_SETTYPOGRAPHYOPTIONS, TO_ADVANCEDTYPOGRAPHY, TO_ADVANCEDTYPOGRAPHY);
    int len;
    free(raw_text(e, &len));
    e->tail = len;
    e->busy = e->noted = FALSE;
    return e;
}

void bn_edit_free(BnEdit *e) {
    if (!e) return;
    /* The input methods must not keep a field that is going. */
    if (e->focused && e->view) bn_edit_focus(e->view, FALSE);
    stop_timer(e, 0, TRUE);
    e->view = NULL;
    e->busy = TRUE;
    if (e->services) {
        e->services->v->OnTxInPlaceDeactivate(e->services);
        e->services->v->Release(e->services);
        e->services = NULL;
    }
    stop_timer(e, 0, TRUE);
    BN_FREE(e->picture);
    free(e->told_composed);
    e->told_composed = NULL;
    free(e->family);
    free(e->hint);
    free(e->text);
    free(e->waiting);
    e->family = NULL;
    e->hint = e->text = e->waiting = NULL;
    host_release(&e->host);
}

/* ---- looks ---- */

static BOOL same_font(const BnFontInfo *a, const BnFontInfo *b) {
    return a->size == b->size && a->line == b->line && a->ascent == b->ascent && a->weight == b->weight && a->italic == b->italic && wcscmp(a->family, b->family) == 0;
}

static BnTextStyle style_of(const BnEdit *e) {
    BnTextStyle t = e->field.style;
    t.family.p = e->family ? e->family : "";
    t.family.len = strlen(t.family.p);
    return t;
}

/* One line of a field in pixels. The services only know whole ones. */
static int pitch(const BnFontInfo *f, float scale) { return max((int)lroundf(f->line * scale), 1); }

/* Passes on the font, the color and the alignment where they changed. */
static void dress(BnEdit *e, float scale) {
    BnTextStyle t = style_of(e);
    BnFontInfo f = bn_font_info(&t);
    uint32_t ink = t.color ? t.color : bn_ink();
    if (scale == e->scale && ink == e->ink && same_font(&f, &e->font)) return;
    e->scale = scale;
    e->ink = ink;
    e->font = f;
    e->stale = TRUE;
    HDC dc = GetDC(bn_host.window);
    double twips = 1440.0 / GetDeviceCaps(dc, LOGPIXELSY);
    ReleaseDC(bn_host.window, dc);

    CHARFORMAT2W *c = &e->letters;
    memset(c, 0, sizeof *c);
    c->cbSize = sizeof *c;
    /* The weight without the mark for bold, which would win over it. */
    c->dwMask = CFM_FACE | CFM_CHARSET | CFM_SIZE | CFM_WEIGHT | CFM_ITALIC | CFM_COLOR | CFM_SPACING;
    c->dwEffects = f.italic ? CFE_ITALIC : 0;
    c->yHeight = (LONG)lround(f.size * scale * twips);
    c->wWeight = f.weight;
    c->sSpacing = (SHORT)lround(t.spacing * scale * twips);
    c->crTextColor = RGB(ink >> 24, (ink >> 16) & 0xff, (ink >> 8) & 0xff);
    c->bCharSet = ANSI_CHARSET;
    memcpy(c->szFaceName, f.family, sizeof c->szFaceName);

    PARAFORMAT2 *p = &e->lines;
    memset(p, 0, sizeof *p);
    p->cbSize = sizeof *p;
    p->dwMask = PFM_ALIGNMENT | PFM_LINESPACING;
    p->wAlignment = e->field.align == BN_ALIGN_CENTER ? PFA_CENTER : ends_right(e) ? PFA_RIGHT : PFA_LEFT;
    p->bLineSpacingRule = 4; /* exactly this high, whatever fonts a line has */
    p->dyLineSpacing = (LONG)lround(pitch(&f, scale) * twips);

    BOOL was = e->busy;
    e->busy = TRUE;
    tell(e, BN_TX_CHAR_FORMAT | BN_TX_PARA_FORMAT);
    /* Where that did not reach the text it is set like a change of the user's. */
    CHARFORMAT2W has;
    PARAFORMAT2 now;
    memset(&has, 0, sizeof has);
    memset(&now, 0, sizeof now);
    has.cbSize = sizeof has;
    now.cbSize = sizeof now;
    send(e, EM_GETCHARFORMAT, SCF_DEFAULT, (LPARAM)&has);
    if (has.yHeight != c->yHeight || has.crTextColor != c->crTextColor || has.wWeight != c->wWeight || wcscmp(has.szFaceName, c->szFaceName) != 0) {
        send(e, EM_SETCHARFORMAT, SCF_DEFAULT, (LPARAM)c);
        send(e, EM_SETCHARFORMAT, SCF_ALL, (LPARAM)c);
    }
    send(e, EM_GETPARAFORMAT, 0, (LPARAM)&now);
    if (now.dyLineSpacing != p->dyLineSpacing || now.bLineSpacingRule != p->bLineSpacingRule || now.wAlignment != p->wAlignment) {
        int from, to;
        selection(e, &from, &to);
        set_selection(e, 0, -1);
        send(e, EM_SETPARAFORMAT, 0, (LPARAM)p);
        set_selection(e, from, to);
    }
    e->busy = was;
}

static void set_client(BnEdit *e, RECT r) {
    if (EqualRect(&r, &e->client)) return;
    BOOL sized = r.right - r.left != e->client.right - e->client.left || r.bottom - r.top != e->client.bottom - e->client.top, was = e->busy;
    e->caret_x += r.left - e->client.left;
    e->caret_y += r.top - e->client.top;
    e->client = r;
    e->busy = e->stale = TRUE;
    /* The lines are only laid out again for another extent. */
    tell(e, BN_TX_CLIENT_RECT | (sized ? BN_TX_EXTENT : 0));
    e->busy = was;
}

/* ---- drawing ---- */

/* The text in `part` of the client area with its transparency: it is drawn on black and on white,
 * and what differs shines through. */
static BOOL draw_apart(BnEdit *e, RECT part, BnPixmap *out) {
    int w = part.right - part.left, h = part.bottom - part.top;
    memset(out, 0, sizeof *out);
    if (w <= 0 || h <= 0 || !e->services) return FALSE;
    BITMAPINFO info;
    memset(&info, 0, sizeof info);
    info.bmiHeader.biSize = sizeof info.bmiHeader;
    info.bmiHeader.biWidth = w;
    info.bmiHeader.biHeight = -h;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    HDC dc = CreateCompatibleDC(NULL);
    uint32_t *bits = NULL;
    HBITMAP map = CreateDIBSection(dc, &info, DIB_RGB_COLORS, (void **)&bits, NULL, 0);
    BOOL ok = map && bits;
    size_t n = (size_t)w * (size_t)h;
    if (ok) {
        HGDIOBJ old = SelectObject(dc, map);
        RECTL bounds = {e->client.left, e->client.top, e->client.right, e->client.bottom};
        SetViewportOrgEx(dc, -part.left, -part.top, NULL);
        out->bits = bn_alloc(n * 4);
        out->w = w;
        out->h = h;
        for (int white = 0; white < 2 && ok; white++) {
            memset(bits, white ? 0xff : 0, n * 4);
            /* 1: the content, 0: the active view */
            ok = SUCCEEDED(e->services->v->TxDraw(e->services, 1, 0, NULL, NULL, dc, NULL, &bounds, NULL, NULL, NULL, 0, 0));
            GdiFlush();
            if (!white) { memcpy(out->bits, bits, n * 4); continue; }
            for (size_t i = 0; i < n; i++) {
                uint32_t on_black = out->bits[i], on_white = bits[i], a = 0, c = 0;
                for (int s = 0; s < 24; s += 8) a += 255 - (((on_white >> s) & 0xff) - min((on_black >> s) & 0xff, (on_white >> s) & 0xff));
                a = min((a + 1) / 3, 255);
                for (int s = 0; s < 24; s += 8) c |= min((on_black >> s) & 0xff, a) << s;
                out->bits[i] = a << 24 | c;
            }
        }
        SelectObject(dc, old);
        if (!ok) { free(out->bits); out->bits = NULL; }
    }
    if (map) DeleteObject(map);
    DeleteDC(dc);
    return ok;
}

/* How far below the top of the client area the letters of the first line stand. Versions of the
 * services share out the height of a line differently, so a letter is drawn to see it. */
static int first_baseline(BnEdit *e) {
    static struct { BnFontInfo font; float scale; int at; } seen[16];
    static int next, n;
    for (int i = 0; i < n; i++) if (seen[i].scale == e->scale && same_font(&seen[i].font, &e->font)) return seen[i].at;
    int at = pitch(&e->font, e->scale) - (int)lroundf(e->font.descent * e->scale), high = 2 * pitch(&e->font, e->scale) + 8;
    BnField f;
    memset(&f, 0, sizeof f);
    f.multiline = 1;
    f.style = style_of(e);
    f.style.color = 0x000000ff;
    f.style.spacing = 0;
    BnEdit *probe = make_edit(NULL, &f);
    probe->family = e->family ? _strdup(e->family) : NULL;
    dress(probe, e->scale);
    RECT r = {0, 0, high * 2, high};
    set_client(probe, r);
    BnPixmap p;
    if (probe->services && SUCCEEDED(probe->services->v->TxSetText(probe->services, L"H")) && draw_apart(probe, r, &p)) {
        int found = -1;
        for (int y = p.h - 1; y >= 0 && found < 0; y--) for (int x = 0; x < p.w; x++) if (p.bits[y * p.w + x] >> 24 > 0x60) { found = y + 1; break; }
        /* A font without this letter shows something else in its place. */
        if (found > 0 && abs(found - at) < high / 4) at = found;
        free(p.bits);
    }
    bn_edit_free(probe);
    seen[next].font = e->font;
    seen[next].scale = e->scale;
    seen[next].at = at;
    next = (next + 1) % (int)ARRAYSIZE(seen);
    n = min(n + 1, (int)ARRAYSIZE(seen));
    return at;
}

/* How far below the top of its line the letters stand, in pixels, where the text of a view has them. */
static int baseline_of(const BnEdit *e) { return (int)lroundf(((e->font.line - e->font.ascent - e->font.descent) / 2 + e->font.ascent) * e->scale); }

/* Gives the services the font and the place that the view has now. */
static void fit(BnEdit *e, BnBox inside) {
    float s = bn_host.scale;
    dress(e, s);
    int w = max((int)lroundf((inside.right - inside.left) * s), 1), h = max((int)lroundf((inside.bottom - inside.top) * s), 1);
    int line = pitch(&e->font, s), top = baseline_of(e) - first_baseline(e);
    RECT r;
    /* Not narrower than a letter: a line for each of them takes long to lay out, and nobody sees it. */
    if (e->field.multiline) SetRect(&r, 0, top, max(w, line), max(h, top + line));
    else SetRect(&r, 0, top + (h - line) / 2, w, top + (h - line) / 2 + line + max(line / 2, 2)); /* room for what hangs below the line */
    set_client(e, r);
}

static void draw_hint(BnEdit *e, float w, float h) {
    BnTextStyle t = style_of(e);
    BnExtent size;
    int len = (int)wcslen(e->hint);
    if (!len) return;
    BOOL many = e->field.multiline;
    BnLayout *l = bn_line_layout(&t, e->hint, len, many ? w : 0, &size);
    if (!l) return;
    float x = 0;
    BOOL center = e->field.align == BN_ALIGN_CENTER;
    /* To the side where the text will be, whichever way the hint itself runs. */
    if (many) l->v->SetTextAlignment(l, center ? BN_TEXT_CENTER : ends_right(e) != bn_runs_left(e->hint, len) ? BN_TEXT_TRAILING : BN_TEXT_LEADING);
    else if (center || ends_right(e)) x = max((w - size.w) / (center ? 2 : 1), 0);
    uint32_t color = e->field.hint_color ? e->field.hint_color : (e->ink & 0xffffff00) | (e->ink & 0xff) / 2;
    /* Where the text will stand, on the same pixels. */
    int above = many ? 0 : ((int)lroundf(h * e->scale) - pitch(&e->font, e->scale)) / 2;
    bn_line_draw(l, x, (float)(above + baseline_of(e)) / e->scale - size.baseline, bn_solid(color));
    BN_FREE(l);
}

/* What the services draw, in pixels of the client area with the target's transform. */
static void draw_text(BnEdit *e, RECT part) {
    float s = bn_host.scale;
    BnMatrix here = bn_gfx.world;
    if (e->direct) {
        /* They count in units of the system's scale, whatever the target has. */
        HDC dc = GetDC(bn_host.window);
        float k = (float)GetDeviceCaps(dc, LOGPIXELSY) / (96 * s);
        ReleaseDC(bn_host.window, dc);
        BnMatrix m = {k, 0, 0, k, 0, 0};
        RECTL bounds = {e->client.left, e->client.top, e->client.right, e->client.bottom};
        bn_set_world(bn_mul(m, here));
        BOOL ok = SUCCEEDED(e->services->v->TxDrawD2D(e->services, bn_gfx.dc, &bounds, NULL, 0));
        bn_set_world(here);
        if (ok) return;
    }
    if (e->stale || !e->picture || e->picture_age != bn_gfx_age() || !EqualRect(&part, &e->picture_of)) {
        BnPixmap p;
        BN_FREE(e->picture);
        if (draw_apart(e, part, &p)) {
            e->picture = bn_bitmap(&p, p.w, p.h, 0);
            free(p.bits);
        }
        e->picture_age = bn_gfx_age();
        e->picture_of = part;
        e->stale = FALSE;
    }
    BnBox to = {(float)part.left / s, (float)part.top / s, (float)part.right / s, (float)part.bottom / s};
    if (e->picture) bn_gfx.dc->v->DrawBitmap(bn_gfx.dc, e->picture, &to, 1, here.b == 0 && here.c == 0 && here.a == 1 ? BN_INTERPOLATE_NEAREST : BN_INTERPOLATE_LINEAR, NULL);
}

static void draw_bar(BnEdit *e, float w, float h) {
    LONG lo = 0, hi = 0, at = 0, page = 0;
    BOOL on = FALSE;
    e->services->v->TxGetVScroll(e->services, &lo, &hi, &at, &page, &on);
    if (page <= 0) page = e->client.bottom - e->client.top;
    if (hi - lo <= page || h < 24) return;
    float tall = max(h * (float)page / (float)(hi - lo), 16), y = (h - tall) * min(max((float)(at - lo) / (float)(hi - lo - page), 0), 1);
    BnRound r = {{w - 5, y + 2, w - 2, y + tall - 2}, {1.5f, 1.5f, 1.5f, 1.5f}, {1.5f, 1.5f, 1.5f, 1.5f}};
    BnGeometry *g = bn_round_shape(&r, NULL);
    bn_fill_shape(g, bn_solid((bn_ink() & 0xffffff00) | 0x70));
    BN_FREE(g);
}

/* Where the caret stands in the field, for an app that puts something beside it. */
static void tell_caret(BnEdit *e) {
    BnView *v = e->view;
    if (!v || !(v->typing.tells & BN_TELLS_CARET) || !e->focused || !e->services || e->scale <= 0 || e->caret_h <= 0) return;
    BnBox in = bn_view_inside(v);
    BnRect r = {in.left + (float)e->caret_x / e->scale, in.top + (float)e->caret_y / e->scale, (float)max(e->caret_w, 1) / e->scale, (float)e->caret_h / e->scale};
    if (memcmp(&r, &e->told_caret, sizeof r) == 0) return;
    e->told_caret = r;
    BnEvent ev = {.kind = BN_EV_CARET, .id = v->id, .a = r.x, .b = r.y, .c = r.w, .d = r.h};
    bn_push(ev);
}

void bn_edit_draw(BnView *v, BnBox in) {
    BnEdit *e = v->edit;
    float w = in.right - in.left, h = in.bottom - in.top, s = bn_host.scale;
    if (!e || w <= 0 || h <= 0) return;
    BOOL was = e->busy;
    e->busy = TRUE; /* what it wants drawn again is being drawn */
    fit(e, in);
    BnMatrix around = bn_gfx.world, move = {1, 0, 0, 1, in.left, in.top};
    bn_set_world(bn_mul(move, around));
    BnBox clip = bn_gfx.clip;
    RECT part = {0, min(0, e->client.top), e->client.right, max((LONG)lroundf(h * s), e->client.bottom)};
    /* One line may be higher than its field, and then the view cuts it. */
    BnBox seen = {0, e->field.multiline ? 0 : (float)part.top / s, w, e->field.multiline ? h : (float)part.bottom / s};
    BnBox cut = bn_overlap(clip, bn_box_of(bn_gfx.world, seen));
    if (!bn_empty(cut)) {
        bn_set_clip(cut);
        if (e->empty) draw_hint(e, w, h);
        /* An empty field is drawn too: only then its cursor gets the height of the line. The color
         * of the services has no opacity. */
        float fade = (float)(e->ink & 0xff) / 255 * bn_gfx.opacity;
        BnGroup *g = NULL;
        if (e->services && fade > 0) {
            if (fade < 1) g = bn_group_begin(seen);
            if (g || fade >= 1) draw_text(e, part);
            if (g) bn_group_end(g, fade, NULL, 0);
        }
        if (e->services && e->focused && e->lit && e->caret_on && !e->field.read_only && !v->typing.hide_caret) {
            BnMatrix m = bn_gfx.world;
            float wide = (float)max(e->caret_w, (int)lroundf(s)), x = min(max((float)e->caret_x, 0), max(w * s - wide, 0)), y = (float)e->caret_y;
            /* On whole pixels, so that it stays sharp. */
            if (m.b == 0 && m.c == 0 && m.a == 1) x = roundf(x + m.e * s) - m.e * s;
            BnBox line = {x / s, y / s, (x + wide) / s, (y + (float)e->caret_h) / s};
            bn_fill_box(line, e->caret & 0xff ? e->caret : e->ink | 0xff);
        }
        if (e->services && e->field.multiline) draw_bar(e, w, h);
        bn_set_clip(clip);
    }
    bn_set_world(around);
    e->busy = was;
    tell_caret(e);
}

/* ---- changes ---- */

static void wake(BnEdit *e) {
    e->lit = TRUE;
    UINT ms = GetCaretBlinkTime();
    if (e->focused && !e->field.read_only && ms != INFINITE && ms) bn_blink_after(ms);
}

BOOL bn_edit_blink(BnView *v) {
    BnEdit *e = v->edit;
    if (!e || !e->focused || e->field.read_only) return FALSE;
    e->lit = !e->lit;
    bn_redraw(v);
    return TRUE;
}

static BOOL composing(const BnEdit *e) { return e->composing || e->ime; }

/* How: written down where it was begun (CPS_COMPLETE), or given up (CPS_CANCEL). */
static void end_composing(DWORD how) {
    HIMC c = ImmGetContext(bn_host.window);
    if (!c) return;
    ImmNotifyIME(c, NI_COMPOSITIONSTR, how, 0);
    ImmReleaseContext(bn_host.window, c);
}

BOOL bn_edit_composing(const BnView *v) { return composing(v->edit); }
void bn_edit_end_composing(BnView *v) { if (composing(v->edit)) end_composing(CPS_COMPLETE); }

static int characters(const WCHAR *t, int n) {
    int c = 0;
    for (int i = 0; i < n; i++) if ((t[i] & 0xfc00) != 0xdc00) c++;
    return c;
}

static double bytes_before(const WCHAR *t, int at) {
    size_t bytes = 0;
    /* Both halves of a pair have two of its four bytes. */
    for (int i = 0; i < at && t[i]; i++) bytes += t[i] < 0x80 ? 1 : t[i] < 0x800 || (t[i] & 0xf800) == 0xd800 ? 2 : 3;
    return (double)bytes;
}

/* Notes what is selected in the text by now, and tells the app of it if the user has selected it. */
static void note_selection(BnEdit *e, BOOL users) {
    int from, to, len = (int)wcslen(e->text);
    selection(e, &from, &to);
    from = min(max(from, 0), len);
    to = min(max(to, from), len);
    if (from == e->sel_from && to == e->sel_to) return;
    e->sel_from = from;
    e->sel_to = to;
    if (!users || !e->view || !(e->view->wants & BN_WANTS_SELECT)) return;
    BnEvent ev = {.kind = BN_EV_SELECT, .id = e->view->id, .a = bytes_before(e->text, from), .b = bytes_before(e->text, to)};
    bn_push(ev);
}

/* Puts the app's text in. The cursor stays where it was as far as the text goes. */
static void put(BnEdit *e, const WCHAR *text) {
    WCHAR *t = _wcsdup(text), *own = _wcsdup(text);
    int from, to;
    if (!t || !own) abort();
    bn_set_breaks(t, L'\r');
    int len = (int)wcslen(t);
    BOOL was = e->busy;
    e->busy = TRUE;
    selection(e, &from, &to);
    if (e->services) e->services->v->TxSetText(e->services, t);
    set_selection(e, min(from, len), min(to, len));
    e->busy = was;
    e->empty = len == 0;
    e->stale = TRUE;
    free(t);
    free(e->text);
    e->text = own;
    note_selection(e, FALSE);
    if (e->view) bn_redraw(e->view);
}

/* Takes out what the last change put in beyond the field's length. */
static WCHAR *shorten(BnEdit *e, WCHAR *t, int *len) {
    int most = (int)min(e->field.max_len, 0x7fffffff), old = (int)wcslen(e->text), n = *len, over = characters(t, n) - most;
    if (!most || over <= 0 || characters(t, n) <= characters(e->text, old)) return t;
    int head = 0, end = 0;
    while (head < old && head < n && t[head] == e->text[head]) head++;
    while (end < old - head && end < n - head && t[n - 1 - end] == e->text[old - 1 - end]) end++;
    int to = n - end, from = to;
    while (from > head && (over > 0 || (t[from] & 0xfc00) == 0xdc00)) if ((t[--from] & 0xfc00) != 0xdc00) over--;
    e->busy = TRUE;
    set_selection(e, from, to);
    send(e, EM_REPLACESEL, FALSE, (LPARAM)L"");
    send(e, EM_EMPTYUNDOBUFFER, 0, 0);
    e->busy = FALSE;
    free(t);
    return text_of(e, len);
}

/* Tells what is being composed: what the field shows besides its text, `now`. */
static void tell_composed(BnEdit *e, const WCHAR *now, int len) {
    if (!(e->view->typing.tells & BN_TELLS_COMPOSING)) return;
    int old = (int)wcslen(e->text), head = 0, end = 0;
    while (head < old && head < len && now[head] == e->text[head]) head++;
    while (end < old - head && end < len - head && now[len - 1 - end] == e->text[old - 1 - end]) end++;
    WCHAR *part = bn_alloc(((size_t)(len - end - head) + 1) * sizeof *part);
    if (composing(e)) memcpy(part, now + head, (size_t)(len - end - head) * sizeof *part);
    if (wcscmp(part, e->told_composed ? e->told_composed : L"") == 0) { free(part); return; }
    free(e->told_composed);
    e->told_composed = part;
    char *s = bn_narrow(part, -1);
    BnEvent ev = {.kind = BN_EV_COMPOSING, .id = e->view->id, .text = s};
    bn_push(ev);
    free(s);
}

/* A key goes to the field: what it types, or its name. */
static void tell_typing(BnEdit *e, const char *what) {
    if (!e->view || !(e->view->typing.tells & BN_TELLS_TYPING)) return;
    BnEvent ev = {.kind = BN_EV_TYPING, .id = e->view->id, .text = what};
    bn_push(ev);
}

/* Tells of what the user has done to the text since it was last looked at. */
static void settle(BnEdit *e) {
    bn_access_changed();
    if (!e->noted || !e->view) return;
    if (bn_host.applying) {
        /* Done by a change of the app's, such as a focus that moved on while something was composed. The
         * app hears of it afterwards. */
        if (!e->later) e->later = start_timer(e, SETTLE, 0);
        return;
    }
    e->noted = FALSE;
    int len;
    WCHAR *t = text_of(e, &len);
    wake(e);
    bn_redraw(e->view);
    tell_composed(e, t, len);
    tell_caret(e);
    /* What an input method composes is not part of the text yet. */
    if (composing(e)) {
        e->empty = len == 0;
        free(t);
        return;
    }
    t = shorten(e, t, &len);
    e->empty = len == 0;
    if (wcscmp(t, e->text) != 0) {
        free(e->text);
        e->text = t;
        /* The app gets to see the new text and will answer that. */
        free(e->waiting);
        e->waiting = NULL;
        char *utf8 = bn_narrow(t, len);
        BnEvent ev = {.kind = BN_EV_TEXT, .id = e->view->id, .text = utf8};
        bn_push(ev);
        free(utf8);
        note_selection(e, TRUE);
        return;
    }
    free(t);
    note_selection(e, TRUE);
    if (e->waiting) {
        WCHAR *w = e->waiting;
        e->waiting = NULL;
        put(e, w);
        free(w);
    }
}

/* Whether the user has written something that the app has not answered yet. */
static BOOL is_ahead(BnEdit *e) {
    if (bn_is_waiting(e->view, BN_EV_TEXT)) return TRUE;
    if (!e->noted || composing(e)) return FALSE;
    int len;
    WCHAR *t = text_of(e, &len);
    BOOL ahead = wcscmp(t, e->text) != 0;
    free(t);
    return ahead;
}

/* Puts text in for the selection, as much of it as there is room for. The user can undo it. */
static void insert(BnEdit *e, const WCHAR *text) {
    WCHAR *t = _wcsdup(text);
    if (!t) abort();
    bn_set_breaks(t, e->field.multiline ? L'\r' : L' ');
    int len, from, to;
    if (e->field.max_len) {
        WCHAR *now = raw_text(e, &len);
        selection(e, &from, &to);
        from = min(max(from, 0), len);
        to = min(max(to, from), len);
        int room = (int)min(e->field.max_len, 0x7fffffff) - characters(now, from) - characters(now + to, len - to), n = 0;
        free(now);
        while (t[n] && (room > 0 || (n && (t[n] & 0xfc00) == 0xdc00))) if ((t[n++] & 0xfc00) != 0xdc00) room--;
        /* No room must not delete what is selected. */
        if (!n && *t) { free(t); return; }
        t[n] = 0;
    }
    send(e, EM_REPLACESEL, TRUE, (LPARAM)t);
    free(t);
    settle(e);
}

/* The colors of the caret and of what is selected. The services fill that with one that hides what is
 * behind it, so it is mixed here. */
static void color_field(BnEdit *e) {
    BnView *v = e->view;
    uint32_t chosen = v->typing.selection ? v->typing.selection : e->field.letters.selection, below = bn_ground() | 0xff;
    e->caret = v->typing.caret ? v->typing.caret : e->field.letters.caret;
    for (const BnView *p = v; p && p != bn_host.stage; p = p->parent) if ((p->look.bg & 0xff) == 0xff) { below = p->look.bg; break; }
    uint32_t back = bn_mix_color(below, chosen | 0xff, (float)(chosen & 0xff) / 255);
    COLORREF was = e->chosen_back;
    e->chosen_back = RGB(back >> 24, (back >> 16) & 0xff, (back >> 8) & 0xff);
    if (chosen == e->chosen && was == e->chosen_back) return;
    e->chosen = chosen;
    send(e, WM_USER + 275 /* EM_SETEDITSTYLEEX */, chosen & 0xff ? 0x100000 /* SES_EX_NOACETATESELECTION */ : 0, 0x100000);
    e->stale = TRUE;
}

void bn_edit_typing(BnView *v) {
    enum { SPELLING = 0x0800, GUESSES = 0x1000, CORRECTS = 0x2000 };
    const BnTyping *t = &v->typing;
    BnEdit *e = v->edit;
    if (!e || !e->services) return;
    BOOL secret = t->secret || e->field.purpose == 1;
    LRESULT was = send(e, EM_GETLANGOPTIONS, 0, 0), now = was & ~(LRESULT)(SPELLING | GUESSES | CORRECTS);
    /* What the system does by itself is to mark mistakes and to offer words, but not to change any. */
    if (!secret && t->spelling != 1) now |= SPELLING;
    if (!secret && t->correct != 1) now |= GUESSES;
    if (!secret && t->correct == 2) now |= CORRECTS;
    if (now != was) send(e, EM_SETLANGOPTIONS, 0, now);
    color_field(e);
    memset(&e->told_caret, 0, sizeof e->told_caret);
    redraw(e);
}

static BOOL keeps_text; /* while only the looks of a field are read again */

/* Reads once more what the app said of the field, but for the text: the app may know a newer one from the user. */
void bn_edit_again(BnView *v, BnIn *in) {
    keeps_text = TRUE;
    bn_edit_set(v, in);
    keeps_text = FALSE;
}

void bn_edit_set(BnView *v, BnIn *in) {
    BnField f = bn_field(in);
    if (in->bad) return;
    BnEdit *e = v->edit;
    BOOL again = e && e->field.multiline != f.multiline, had_focus = again && e->focused;
    if (again) {
        /* One line and many are laid out by different parts of the services. */
        if (had_focus) bn_edit_focus(v, FALSE);
        bn_edit_free(e);
        e = NULL;
    }
    BOOL made = !e;
    if (made) e = v->edit = make_edit(v, &f);
    if (composing(e) && (f.read_only || f.purpose == 1)) end_composing(f.purpose == 1 ? CPS_CANCEL : CPS_COMPLETE);
    DWORD bits = (e->bits & ~(DWORD)(BN_TX_PASSWORD | BN_TX_READONLY)) | (f.purpose == 1 ? BN_TX_PASSWORD : 0) | (f.read_only ? BN_TX_READONLY : 0), other = bits ^ e->bits;
    BOOL aligned = f.align == e->field.align;
    e->field = f;
    free(e->family);
    e->family = bn_alloc(f.style.family.len + 1);
    memcpy(e->family, f.style.family.p, f.style.family.len);
    free(e->hint);
    e->hint = bn_wide(f.hint.p, f.hint.len);
    if (other) {
        BOOL was = e->busy;
        e->bits = bits;
        e->busy = TRUE;
        tell(e, other);
        e->busy = was;
        if (e->focused) bn_edit_focus(v, TRUE);
    }
    if (!aligned) e->scale = 0;
    e->fresh &= e->focused;
    color_field(e);
    dress(e, bn_host.scale);
    if (v->frame.w > 0 && v->frame.h > 0) fit(e, bn_view_inside(v));
    WCHAR *text = bn_wide(f.text.p, f.text.len);
    bn_set_breaks(text, L'\n');
    if (keeps_text || is_ahead(e)) {
        free(text);
    } else if (wcscmp(text, e->text) == 0) {
        free(text);
        free(e->waiting);
        e->waiting = NULL;
    } else if (composing(e)) {
        /* Changing the text now would take away what is being written. */
        free(e->waiting);
        e->waiting = text;
    } else {
        put(e, text);
        free(text);
    }
    if (made) bn_edit_typing(v);
    if (had_focus) bn_edit_focus(v, TRUE);
    e->stale = TRUE;
    bn_redraw(v);
}

/* ---- size ---- */

void bn_edit_measure(BnIn *in, double width, double *w, double *h, double *baseline) {
    BnField f = bn_field(in);
    BnFontInfo font = bn_font_info(&f.style);
    float s = bn_host.scale > 0 ? bn_host.scale : 1;
    int line = pitch(&font, s), lines = 1;
    *w = 160;
    if (f.multiline && f.text.len) {
        /* Lines must break here as they will in the field, so the services break them. */
        static BnEdit *ruler;
        if (!ruler) ruler = make_edit(NULL, &f);
        free(ruler->family);
        ruler->family = bn_alloc(f.style.family.len + 1);
        memcpy(ruler->family, f.style.family.p, f.style.family.len);
        ruler->field = f;
        dress(ruler, s);
        RECT r = {0, 0, (LONG)min(max(lround((width >= 0 ? min(width, 1e5) : 160) * s), 1), 0x7fff), 10 * line};
        set_client(ruler, r);
        WCHAR *t = bn_wide(f.text.p, f.text.len);
        bn_set_breaks(t, L'\r');
        if (ruler->services) {
            ruler->services->v->TxSetText(ruler->services, t);
            lines = max((int)send(ruler, EM_GETLINECOUNT, 0, 0), 1);
        }
        free(t);
    }
    *h = (double)lines * line / s;
    *baseline = (font.line - font.ascent - font.descent) / 2 + font.ascent;
}

/* ---- focus, keys and input methods ---- */

/* Input methods only write into a field that shows what is written. */
static void allow_ime(const BnEdit *e) {
    if (bn_host.window) ImmAssociateContextEx(bn_host.window, NULL, e && !e->field.read_only && e->field.purpose != 1 ? IACE_DEFAULT : 0);
}

void bn_edit_focus(BnView *v, BOOL on) {
    BnEdit *e = v ? v->edit : NULL;
    allow_ime(on ? e : NULL);
    if (!e || !e->services) return;
    if (on != e->focused) {
        e->focused = on;
        e->fresh = on && v->typing.select_on_focus;
        memset(&e->told_caret, 0, sizeof e->told_caret);
        if (on) {
            e->services->v->OnTxUIActivate(e->services);
            send(e, WM_SETFOCUS, 0, 0);
        } else {
            send(e, WM_KILLFOCUS, 0, 0);
            e->services->v->OnTxUIDeactivate(e->services);
            e->ime = FALSE;
            bn_blink_after(-1);
        }
    }
    settle(e);
    if (on) wake(e);
    redraw(e);
}

void bn_edit_select_all(BnView *v) {
    int len;
    if (!v->edit) return;
    free(raw_text(v->edit, &len));
    set_selection(v->edit, 0, len);
    settle(v->edit);
}

static BOOL copy(BnEdit *e) {
    int len, from, to;
    if (e->field.purpose == 1) return FALSE;
    selection(e, &from, &to);
    WCHAR *t = text_of(e, &len);
    to = min(to, len);
    BOOL some = from >= 0 && from < to;
    /* Other programs expect both characters at the end of a line. */
    WCHAR *out = bn_alloc((2 * (size_t)max(to - from, 0) + 1) * sizeof *out), *p = out;
    for (int i = from; some && i < to; i++) { if (t[i] == L'\n') *p++ = L'\r'; *p++ = t[i]; }
    some = some && bn_copy(out, (int)(p - out));
    free(out);
    free(t);
    return some;
}

static void paste(BnEdit *e) {
    BnView *v = e->view;
    if (v && v->typing.tells & (BN_TELLS_PASTE | BN_HOLDS_PASTE)) {
        char *all = bn_pasted(v->typing.paste_most);
        BnEvent ev = {.kind = BN_EV_PASTED, .id = v->id, .text = all};
        if (*all) bn_push(ev);
        free(all);
        if (v->typing.tells & BN_HOLDS_PASTE) return;
    }
    WCHAR *own = bn_clipboard();
    if (own && *own) insert(e, own);
    free(own);
}

/* What the menu and the shortcuts share. */
static void act(BnEdit *e, UINT what) {
    BOOL writes = !e->field.read_only && !composing(e);
    if (what == WM_UNDO && writes) send(e, EM_UNDO, 0, 0);
    if (what == EM_REDO && writes) send(e, EM_REDO, 0, 0);
    if (what == WM_COPY) copy(e);
    if (what == WM_CUT && writes && copy(e)) insert(e, L"");
    if (what == WM_CLEAR && writes) insert(e, L"");
    if (what == WM_PASTE && writes) paste(e);
    if (what == EM_SETSEL && e->view) bn_edit_select_all(e->view);
    settle(e);
}

void bn_edit_do(BnView *v, int what) {
    static const UINT as[] = {[BN_EDIT_UNDO] = WM_UNDO, [BN_EDIT_REDO] = EM_REDO, [BN_EDIT_CUT] = WM_CUT, [BN_EDIT_COPY] = WM_COPY, [BN_EDIT_PASTE] = WM_PASTE, [BN_EDIT_SELECT_ALL] = EM_SETSEL};
    if (v->edit->services && what >= 0 && what < (int)ARRAYSIZE(as)) act(v->edit, as[what]);
}

/* Sent as the keyboard does it, as the services look at the keys that are down themselves. */
static void press(BnEdit *e, UINT vk, uint32_t mods) {
    static const struct { UINT vk; uint32_t mod; } held[] = {{VK_SHIFT, BN_SHIFT}, {VK_CONTROL, BN_CTRL}, {VK_MENU, BN_ALT}};
    BYTE keys[256], was[256];
    LPARAM info = 1 | (LPARAM)MapVirtualKeyW(vk, MAPVK_VK_TO_VSC) << 16 | (LPARAM)(vk != VK_BACK) << 24;
    GetKeyboardState(was);
    memcpy(keys, was, sizeof keys);
    for (size_t i = 0; i < ARRAYSIZE(held); i++) keys[held[i].vk] = mods & held[i].mod ? 0x80 : 0;
    SetKeyboardState(keys);
    send(e, WM_KEYDOWN, vk, info);
    send(e, WM_KEYUP, vk, info | (LPARAM)3 << 30);
    SetKeyboardState(was);
    settle(e);
}

/* Enter breaks the line, sends, or is left to the app. */
static BOOL enter(BnEdit *e, uint32_t mods, BOOL repeat) {
    BnView *v = e->view;
    uint8_t does = v->typing.on_return;
    BOOL many = e->field.multiline != 0, sends = !many || does == BN_DOES_SEND || does == BN_DOES_SEND_AND_LEAVE;
    /* With Alt it breaks the line only where it would send without. */
    if (many && !(mods & (BN_CTRL | BN_SUPER)) && (sends ? mods & (BN_SHIFT | BN_ALT) : !(mods & BN_ALT))) {
        if (e->field.read_only) return TRUE;
        tell_typing(e, "Enter");
        insert(e, L"\n");
        return TRUE;
    }
    if (mods || !sends) return FALSE;
    if (repeat) return TRUE; /* a key that is held down sends once */
    tell_typing(e, "Enter");
    BnEvent ev = {.kind = BN_EV_SUBMIT, .id = v->id};
    bn_push(ev);
    return TRUE;
}

BOOL bn_edit_key(BnView *v, UINT vk, uint32_t mods, BOOL repeat) {
    BnEdit *e = v->edit;
    BOOL ctrl = (mods & BN_CTRL) != 0, shift = (mods & BN_SHIFT) != 0, many = e->field.multiline != 0;
    if (!e->services) return FALSE;
    if (composing(e) && (vk == VK_RETURN || vk == VK_ESCAPE)) { end_composing(vk == VK_RETURN ? CPS_COMPLETE : CPS_CANCEL); return TRUE; }
    if (vk == VK_RETURN) return enter(e, mods, repeat);
    if (mods & (BN_ALT | BN_SUPER)) return FALSE;
    switch (vk) {
    case VK_ESCAPE:
        if (!mods && !repeat) tell_typing(e, "Escape");
        return FALSE;
    case VK_UP: case VK_DOWN: case VK_PRIOR: case VK_NEXT:
        if (!many) return FALSE;
        press(e, vk, mods);
        return TRUE;
    case VK_LEFT: case VK_RIGHT: case VK_HOME: case VK_END:
        press(e, vk, mods);
        return TRUE;
    case VK_BACK: case VK_DELETE:
        if (!e->field.read_only) tell_typing(e, vk == VK_BACK ? "Backspace" : "Delete");
        if (vk == VK_DELETE && shift && !ctrl) act(e, WM_CUT);
        else if (!e->field.read_only) press(e, vk, mods & ~(uint32_t)BN_SHIFT);
        return TRUE;
    case VK_INSERT:
        if (ctrl == shift) return FALSE;
        act(e, ctrl ? WM_COPY : WM_PASTE);
        return TRUE;
    default: break;
    }
    if (!ctrl) return FALSE;
    if (vk == 'Z' || vk == 'Y') act(e, vk == 'Z' && !shift ? WM_UNDO : EM_REDO);
    else if (shift) return FALSE;
    else if (vk == 'A') act(e, EM_SETSEL);
    else if (vk == 'C') act(e, WM_COPY);
    else if (vk == 'X') act(e, WM_CUT);
    else if (vk == 'V') act(e, WM_PASTE);
    else return FALSE;
    return TRUE;
}

void bn_edit_char(BnView *v, WCHAR c) {
    BnEdit *e = v ? v->edit : NULL;
    if (!e || !e->services || e->field.read_only || c < 32 || c == 127) return;
    WCHAR t[3] = {c, 0, 0};
    if ((c & 0xfc00) == 0xd800) { e->high = c; return; }
    if ((c & 0xfc00) == 0xdc00) {
        if (!e->high) return;
        t[0] = e->high;
        t[1] = c;
    }
    e->high = 0;
    int from, to;
    char *typed = bn_narrow(t, -1);
    tell_typing(e, typed);
    free(typed);
    selection(e, &from, &to);
    /* As a message the letter joins the word before it for undoing. Others get a font that has them
     * only as inserted text. */
    if (c < 0x100 && !(e->field.max_len && characters(e->text, (int)wcslen(e->text)) - (to - from) >= (int)e->field.max_len)) {
        send(e, WM_CHAR, c, 1);
        settle(e);
    } else {
        insert(e, t);
    }
}

/* The services look for mistakes only in words whose letters follow a key. The key itself writes nothing, except with
 * Ctrl or Alt: those make shortcuts of the services' own of what AltGr types. */
void bn_edit_typed(BnView *v, UINT vk, LPARAM info) {
    if (GetKeyState(VK_CONTROL) < 0 || GetKeyState(VK_MENU) < 0) return;
    if (v->edit->services && v->typing.spelling != 1 && !v->typing.secret && !bn_edit_password(v)) send(v->edit, WM_KEYDOWN, vk, info);
}

void bn_edit_type(BnView *v, const WCHAR *text) { if (v->edit->services) insert(v->edit, text); }

void bn_edit_insert(BnView *v, const WCHAR *text) {
    int from, to;
    if (!v->edit->services) return;
    selection(v->edit, &from, &to);
    set_selection(v->edit, to, to);
    insert(v->edit, text);
}

BOOL bn_edit_ime(BnView *v, UINT msg, WPARAM w, LPARAM l, LRESULT *out) {
    BnEdit *e = v ? v->edit : NULL;
    if (!e || !e->focused || e->field.read_only || msg == WM_INPUTLANGCHANGE) return FALSE;
    if (msg == WM_IME_SETCONTEXT) return FALSE;
    if (msg == WM_IME_STARTCOMPOSITION || (msg == WM_IME_COMPOSITION && l & GCS_COMPSTR)) e->ime = TRUE;
    HRESULT hr = call(e, msg, w, l, out);
    /* What was composed may be done before the input method leaves. */
    if (msg == WM_IME_ENDCOMPOSITION || (msg == WM_IME_COMPOSITION && l & GCS_RESULTSTR && !(l & GCS_COMPSTR))) {
        e->ime = e->composing = FALSE;
        e->noted = TRUE;
    }
    settle(e);
    return hr == S_OK;
}

/* ---- mouse ---- */

void bn_edit_mouse(BnView *v, int phase, float x, float y, int clicks) {
    static const UINT messages[] = {WM_LBUTTONDOWN, WM_MOUSEMOVE, WM_LBUTTONUP};
    BnEdit *e = v->edit;
    if (!e->services) return;
    if (phase == 0 && e->focused && composing(e)) end_composing(CPS_COMPLETE);
    int first, last;
    BnBox in = bn_view_inside(v);
    int px = (int)floorf((x - in.left) * bn_host.scale), py = (int)floorf((y - in.top) * bn_host.scale);
    /* A press beside the text means the line next to it. */
    if (!e->field.multiline || phase == 0) py = min(max(py, e->client.top + 1), e->client.bottom - 2);
    WPARAM keys = (phase < 2 ? MK_LBUTTON : 0u) | (GetKeyState(VK_SHIFT) < 0 ? MK_SHIFT : 0u) | (GetKeyState(VK_CONTROL) < 0 ? MK_CONTROL : 0u);
    send(e, phase == 0 && clicks == 2 ? WM_LBUTTONDBLCLK : messages[phase], keys, MAKELPARAM(px, py));
    if (phase == 0 && clicks > 2) {
        if (e->field.multiline) {
            int from, to, len;
            WCHAR *t = text_of(e, &len);
            selection(e, &from, &to);
            from = min(max(from, 0), len);
            to = from;
            while (from > 0 && t[from - 1] != L'\n') from--;
            while (to < len && t[to] != L'\n') to++;
            free(t);
            set_selection(e, from, to);
        } else {
            bn_edit_select_all(v);
        }
    }
    /* The click that brought the focus selects all, unless it was a drag that selected something. */
    if (phase == 2 && e->fresh) {
        e->fresh = FALSE;
        selection(e, &first, &last);
        if (first == last) bn_edit_select_all(v);
    }
    settle(e);
}

BOOL bn_edit_wheel(BnView *v, double dy, UINT lines) {
    BnEdit *e = v->edit;
    if (!e->services || !e->field.multiline || dy == 0) return FALSE;
    LONG lo = 0, hi = 0, at = 0, page = 0;
    BOOL on;
    e->services->v->TxGetVScroll(e->services, &lo, &hi, &at, &page, &on);
    if (page <= 0) page = e->client.bottom - e->client.top;
    int last = max(hi - page, 0);
    if (dy < 0 ? at <= lo : at >= last) { e->turned = 0; return FALSE; }
    e->turned += dy * (lines == WHEEL_PAGESCROLL ? page * 0.9 : (double)min(lines, 100) * pitch(&e->font, e->scale));
    int by = (int)e->turned;
    e->turned -= by;
    POINT to = {0, 0};
    send(e, EM_GETSCROLLPOS, 0, (LPARAM)&to);
    to.y = min(max(at + by, lo), last);
    send(e, EM_SETSCROLLPOS, 0, (LPARAM)&to);
    redraw(e);
    return TRUE;
}

/* The menu of Windows' own fields, which is in the user's language, or else one like it. */
static HMENU edit_menu(void) {
    static const UINT ids[] = {WM_UNDO, WM_CUT, WM_COPY, WM_PASTE, WM_CLEAR, EM_SETSEL};
    static const WCHAR *const names[] = {L"&Undo", L"Cu&t", L"&Copy", L"&Paste", L"&Delete", L"Select &all"};
    HMENU bar = LoadMenuW(GetModuleHandleW(L"user32.dll"), MAKEINTRESOURCEW(1)), menu = bar ? GetSubMenu(bar, 0) : NULL;
    BOOL ok = menu != NULL;
    for (size_t i = 0; i < ARRAYSIZE(ids) && ok; i++) ok = GetMenuState(menu, ids[i], MF_BYCOMMAND) != (UINT)-1;
    if (ok) {
        RemoveMenu(bar, 0, MF_BYPOSITION);
        /* What only an edit window can do goes, and the line before it. */
        for (int i = GetMenuItemCount(menu) - 1; i >= 0 && GetMenuItemID(menu, i) != EM_SETSEL; i--) DeleteMenu(menu, (UINT)i, MF_BYPOSITION);
    } else {
        menu = CreatePopupMenu();
        for (size_t i = 0; i < ARRAYSIZE(ids); i++) {
            if (i == 1 || i == 5) AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
            AppendMenuW(menu, MF_STRING, ids[i], names[i]);
        }
    }
    if (bar) DestroyMenu(bar);
    return menu;
}

static char *selected_part(BnView *v) {
    int len, from, to;
    WCHAR *t = text_of(v->edit, &len);
    selection(v->edit, &from, &to);
    from = min(max(from, 0), len);
    to = min(max(to, from), len);
    char *s = bn_narrow(t + from, bn_edit_password(v) ? 0 : to - from);
    free(t);
    return s;
}

void bn_edit_menu(BnView *v, float x, float y) {
    BnEdit *e = v->edit;
    if (!e->services) return;
    int from, to;
    selection(e, &from, &to);
    BOOL writes = !e->field.read_only, some = to > from, secret = e->field.purpose == 1;
    HMENU m = edit_menu();
    const struct { UINT id; BOOL on; } items[] = {
        {WM_UNDO, writes && send(e, EM_CANUNDO, 0, 0)}, {WM_CUT, writes && some && !secret}, {WM_COPY, some && !secret},
        {WM_PASTE, writes && (IsClipboardFormatAvailable(CF_UNICODETEXT) || (v->typing.tells & BN_TELLS_PASTE && bn_pasteable()))}, {WM_CLEAR, writes && some}, {EM_SETSEL, !e->empty}};
    for (size_t i = 0; i < ARRAYSIZE(items); i++) EnableMenuItem(m, items[i].id, items[i].on ? MF_ENABLED : MF_GRAYED);
    BnPoint at = bn_apply_to(bn_view_world(v), x, y);
    uint64_t id = v->id;
    UINT chosen = bn_text_menu(v, m, at.x, at.y, selected_part);
    /* The app went on while the menu was open. */
    if (chosen && bn_find(id) == v && v->edit) act(v->edit, chosen);
}

UINT bn_text_menu(BnView *v, HMENU m, float x, float y, char *(*selected)(BnView *v)) {
    enum { OWN = 0x4000 };
    uint64_t id = v->id;
    char *text = selected(v);
    if (v->n_items && *text) AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    for (int i = 0; i < v->n_items && *text; i++) AppendMenuW(m, MF_STRING, (UINT_PTR)(OWN + i), v->items[i].label);
    POINT p = {(LONG)(x * bn_host.scale), (LONG)(y * bn_host.scale)};
    ClientToScreen(bn_host.window, &p);
    UINT chosen = (UINT)TrackPopupMenuEx(m, TPM_RETURNCMD | TPM_RIGHTBUTTON, p.x, p.y, bn_host.window, NULL);
    DestroyMenu(m);
    if (chosen >= OWN && bn_find(id) == v && (int)(chosen - OWN) < v->n_items) {
        const char *name = v->items[chosen - OWN].name;
        char *all = bn_alloc(strlen(name) + strlen(text) + 2);
        strcpy(all, name);
        strcat(all, "\x1f");
        strcat(all, text);
        BnEvent e = {.kind = BN_EV_MENU_ITEM, .id = id, .text = all};
        bn_push(e);
        free(all);
    }
    free(text);
    return bn_find(id) == v && chosen < OWN ? chosen : 0;
}

/* ---- for the core and for tests ---- */

void bn_edit_select(BnView *v, size_t from, size_t to) {
    BnEdit *e = v->edit;
    int len, at = 0;
    size_t bytes = 0;
    int ends[2] = {-1, -1};
    WCHAR *t = text_of(e, &len);
    for (;; at++) {
        if (ends[0] < 0 && bytes >= from) ends[0] = at;
        if (ends[1] < 0 && bytes >= to) ends[1] = at;
        if (at >= len || ends[1] >= 0) break;
        /* Both halves of a pair have two of its four bytes. */
        bytes += t[at] < 0x80 ? 1 : t[at] < 0x800 || (t[at] & 0xf800) == 0xd800 ? 2 : 3;
    }
    free(t);
    BOOL was = e->busy;
    e->busy = TRUE;
    set_selection(e, ends[0] < 0 ? len : ends[0], ends[1] < 0 ? len : ends[1]);
    send(e, EM_SCROLLCARET, 0, 0);
    e->busy = was;
    if (!e->noted) note_selection(e, FALSE);
    wake(e);
    redraw(e);
}

void bn_edit_compose(BnView *v, BOOL on) {
    v->edit->composing = on;
    if (on) return;
    v->edit->noted = TRUE;
    settle(v->edit);
}

char *bn_edit_text(BnView *v, size_t *cursor) {
    int len, from, to;
    WCHAR *t = text_of(v->edit, &len);
    selection(v->edit, &from, &to);
    if (cursor) *cursor = (size_t)characters(t, min(max(to, 0), len));
    char *s = bn_narrow(t, len);
    free(t);
    return s;
}

WCHAR *bn_edit_plain(BnView *v, int *len) {
    WCHAR *t = text_of(v->edit, len);
    if (bn_edit_password(v)) for (int i = 0; i < *len; i++) t[i] = 0x25cf;
    return t;
}

void bn_edit_selection(BnView *v, int *from, int *to) {
    int len;
    free(raw_text(v->edit, &len));
    selection(v->edit, from, to);
    *from = min(max(*from, 0), len);
    *to = min(max(*to, *from), len);
}

void bn_edit_set_selection(BnView *v, int from, int to) {
    set_selection(v->edit, from, to);
    send(v->edit, EM_SCROLLCARET, 0, 0);
    settle(v->edit);
    wake(v->edit);
    redraw(v->edit);
}

BOOL bn_edit_line(BnView *v, int at, int *from, int *to) {
    BnEdit *e = v->edit;
    int len;
    if (!e->services || !e->field.multiline) return FALSE;
    free(raw_text(e, &len));
    LRESULT line = send(e, EM_EXLINEFROMCHAR, 0, at), start = send(e, EM_LINEINDEX, (WPARAM)line, 0), next = send(e, EM_LINEINDEX, (WPARAM)line + 1, 0);
    if (start < 0) return FALSE;
    *from = (int)start;
    *to = next > start ? (int)next : len;
    return TRUE;
}

BOOL bn_edit_spot(BnView *v, int at, BnBox *out) {
    BnEdit *e = v->edit;
    POINTL p = {0, 0};
    if (!e->services || e->scale <= 0) return FALSE;
    BnBox in = bn_view_inside(v);
    send(e, EM_POSFROMCHAR, (WPARAM)&p, at);
    out->left = out->right = in.left + (float)p.x / e->scale;
    out->top = in.top + (float)p.y / e->scale;
    out->bottom = out->top + (float)pitch(&e->font, e->scale) / e->scale;
    return TRUE;
}

int bn_edit_near(BnView *v, float x, float y) {
    BnEdit *e = v->edit;
    int len;
    BnBox in = bn_view_inside(v);
    POINTL p = {(LONG)floorf((x - in.left) * bn_host.scale), (LONG)floorf((y - in.top) * bn_host.scale)};
    free(raw_text(e, &len));
    return min(max((int)send(e, EM_CHARFROMPOS, 0, (LPARAM)&p), 0), len);
}

void bn_edit_show(BnView *v, int at) {
    BnBox b, in = bn_view_inside(v);
    BnEdit *e = v->edit;
    if (!e->field.multiline || !bn_edit_spot(v, at, &b)) return;
    int page = (int)((in.bottom - in.top) * e->scale), up = (int)((b.top - in.top) * e->scale), down = (int)((b.bottom - in.top) * e->scale) - page;
    if (up >= 0 && down <= 0) return;
    POINT to = {0, 0};
    send(e, EM_GETSCROLLPOS, 0, (LPARAM)&to);
    to.y = max(to.y + (up < 0 ? up : down), 0);
    send(e, EM_SETSCROLLPOS, 0, (LPARAM)&to);
    redraw(e);
}

BOOL bn_edit_selects(BnView *v) {
    int from, to;
    if (!v->edit->services) return FALSE;
    selection(v->edit, &from, &to);
    return to > from;
}

BOOL bn_edit_search(const BnView *v) { return v->edit->field.purpose == 6; }
BOOL bn_edit_password(const BnView *v) { return v->edit->field.purpose == 1; }
BOOL bn_edit_readonly(const BnView *v) { return v->edit->field.read_only != 0; }
const WCHAR *bn_edit_hint(const BnView *v) { return v->edit->hint; }
