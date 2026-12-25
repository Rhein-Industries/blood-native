/* Ported from nsh crates/nsh-platform-windows/src/file_drop.rs (Apache-2.0, Copyright 2026
 * Longbridge), changed.
 *
 * What is dragged onto the window from other programs, and what is dragged out of it. */
#include "win32_host.h"
#include <ole2.h>
#include <shellapi.h>
#include <shlobj.h>

static HRESULT STDMETHODCALLTYPE drop_query(IDropTarget *t, REFIID id, void **out);
static HRESULT STDMETHODCALLTYPE drop_enter(IDropTarget *t, IDataObject *data, DWORD keys, POINTL at, DWORD *effect);
static HRESULT STDMETHODCALLTYPE drop_over(IDropTarget *t, DWORD keys, POINTL at, DWORD *effect);
static HRESULT STDMETHODCALLTYPE drop_leave(IDropTarget *t);
static HRESULT STDMETHODCALLTYPE drop_done(IDropTarget *t, IDataObject *data, DWORD keys, POINTL at, DWORD *effect);
/* There is one, for as long as the program runs. */
static ULONG STDMETHODCALLTYPE drop_count(IDropTarget *t) { (void)t; return 1; }

static IDropTargetVtbl vtbl = {drop_query, drop_count, drop_count, drop_enter, drop_over, drop_leave, drop_done};
static IDropTarget target = {&vtbl};
static IDropTargetHelper *picture; /* shows what is dragged */
static BnView *over;
static char *offered;     /* what is dragged, as far as it is known */
static BOOL some, plain;  /* there is something in it, and text */
static BOOL writes;       /* `over` is a field that the text goes into */
static BOOL taken = TRUE; /* it may be let go over `over` */
static BnPoint offered_at;

static HRESULT STDMETHODCALLTYPE drop_query(IDropTarget *t, REFIID id, void **out) {
    if (!out) return E_POINTER;
    *out = IsEqualIID(id, &IID_IUnknown) || IsEqualIID(id, &IID_IDropTarget) ? t : NULL;
    return *out ? S_OK : E_NOINTERFACE;
}

static void push(uint8_t kind, const BnView *v, double a, double b, const char *text) {
    BnEvent e = {.kind = kind, .id = v->id, .a = a, .b = b, .text = text};
    bn_push(e);
}

static void set_over(BnView *v, BOOL writing) {
    if (v == over && writing == writes) return;
    if (over && !writes) push(BN_EV_DRAG_OVER, over, 0, 0, NULL);
    over = v;
    writes = writing;
    taken = TRUE;
    offered_at.x = offered_at.y = -1e9f;
    if (over && !writes) push(BN_EV_DRAG_OVER, over, 1, 0, NULL);
}

void bn_drop_forget(BnView *v) { if (over == v) over = NULL; }
void bn_drop_answer(BOOL yes) { taken = yes; }

/* A place on the screen in points of the window. */
static BnPoint in_window(POINTL at) {
    POINT p = {at.x, at.y};
    ScreenToClient(bn_host.window, &p);
    BnPoint q = {(float)p.x / bn_host.scale, (float)p.y / bn_host.scale};
    return q;
}

/* The view that takes what is dragged: a field writes down a text that is no file, any other asks for it. */
static BnView *taker(POINTL at, BOOL *writing) {
    BnPoint p = in_window(at);
    *writing = FALSE;
    if (!some) return NULL;
    BnView *v = bn_pick(p.x, p.y, FALSE);
    if (v && v->edit && plain && !(offered && *offered == BN_GOODS_FILE) && !bn_edit_readonly(v) && bn_enabled(v)) { *writing = TRUE; return v; }
    while (v && !(v->wants & BN_WANTS_DROP && bn_enabled(v))) v = v->parent;
    return v;
}

/* Something is dragged to a place: tells whoever is there. */
static DWORD drag_to(POINTL at, DWORD allowed) {
    BOOL writing;
    BnView *v = taker(at, &writing);
    set_over(v, writing);
    if (!over) return DROPEFFECT_NONE;
    BnPoint p = in_window(at), q = {0, 0};
    if (!writes && bn_to_view(over, p.x, p.y, &q) && (q.x != offered_at.x || q.y != offered_at.y)) {
        offered_at = q;
        push(BN_EV_OFFER, over, q.x, q.y, offered);
    }
    /* The app answers after this, and Windows asks again with every move and now and then without one. */
    return taken ? allowed & DROPEFFECT_COPY : DROPEFFECT_NONE;
}

static HRESULT STDMETHODCALLTYPE drop_enter(IDropTarget *t, IDataObject *data, DWORD keys, POINTL at, DWORD *effect) {
    (void)t; (void)keys;
    free(offered);
    offered = bn_goods(data, BN_LOOK, 0);
    some = bn_has_goods(data, &plain);
    *effect = drag_to(at, *effect);
    POINT p = {at.x, at.y};
    if (picture) IDropTargetHelper_DragEnter(picture, bn_host.window, data, &p, *effect);
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE drop_over(IDropTarget *t, DWORD keys, POINTL at, DWORD *effect) {
    (void)t; (void)keys;
    *effect = drag_to(at, *effect);
    POINT p = {at.x, at.y};
    if (picture) IDropTargetHelper_DragOver(picture, &p, *effect);
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE drop_leave(IDropTarget *t) {
    (void)t;
    set_over(NULL, FALSE);
    if (picture) IDropTargetHelper_DragLeave(picture);
    return S_OK;
}

/* Puts a text where it was let go in a field. */
static void into_field(BnView *v, BnPoint at, const char *goods) {
    for (const char *p = goods; *p;) {
        size_t n = strcspn(p, "\x1e");
        if (*p == BN_GOODS_TEXT) {
            WCHAR *t = bn_wide(p + 1, n - 1);
            bn_focus(v, BN_BY_POINTER);
            bn_edit_mouse(v, 0, at.x, at.y, 1);
            bn_edit_mouse(v, 2, at.x, at.y, 1);
            bn_edit_type(v, t);
            free(t);
            return;
        }
        p += n + (p[n] != 0);
    }
}

static HRESULT STDMETHODCALLTYPE drop_done(IDropTarget *t, IDataObject *data, DWORD keys, POINTL at, DWORD *effect) {
    (void)t; (void)keys;
    BOOL writing;
    BnView *v = taker(at, &writing);
    POINT p = {at.x, at.y};
    if (v && v == over && !taken) v = NULL;
    set_over(NULL, FALSE);
    *effect = v ? *effect & DROPEFFECT_COPY : DROPEFFECT_NONE;
    if (picture) IDropTargetHelper_Drop(picture, data, &p, *effect);
    if (!v || !*effect) return S_OK;
    /* The other program may take its time, and the app goes on meanwhile. */
    uint64_t id = v->id, born = v->born;
    char *goods = bn_goods(data, BN_READ, v->typing.paste_most);
    v = bn_find(id);
    BnPoint q = {0, 0}, w = in_window(at);
    if (!v || v->born != born || !*goods || !bn_to_view(v, w.x, w.y, &q)) *effect = DROPEFFECT_NONE;
    else if (writing && v->edit) into_field(v, q, goods);
    else push(BN_EV_DROP, v, q.x, q.y, goods);
    free(goods);
    return S_OK;
}

void bn_drop_start(HWND window) {
    if (!picture && FAILED(CoCreateInstance(&CLSID_DragDropHelper, NULL, CLSCTX_INPROC_SERVER, &IID_IDropTargetHelper, (void **)&picture))) picture = NULL;
    RegisterDragDrop(window, &target);
}

void bn_drop_stop(HWND window) {
    RevokeDragDrop(window);
    if (picture) IDropTargetHelper_Release(picture);
    picture = NULL;
    over = NULL;
    free(offered);
    offered = NULL;
    bn_goods_stop();
}

/* ---- out of the window ---- */

struct BnCarry {
    HGLOBAL files, text; /* as other programs read them, or NULL */
};

static HGLOBAL in_memory(const void *head, size_t head_len, const WCHAR *t, size_t n) {
    HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, head_len + n * sizeof *t);
    char *p = g ? GlobalLock(g) : NULL;
    if (!p) return NULL;
    if (head_len) memcpy(p, head, head_len);
    memcpy(p + head_len, t, n * sizeof *t);
    GlobalUnlock(g);
    return g;
}

void bn_carry_free(BnCarry *c) {
    if (!c) return;
    if (c->files) GlobalFree(c->files);
    if (c->text) GlobalFree(c->text);
    free(c);
}

void bn_carry(BnView *v, BnIn *in) {
    uint16_t n = bn_u16(in);
    WCHAR *all = NULL;
    size_t len = 0;
    for (int i = 0; i < n && !in->bad; i++) {
        BnStr s = bn_str(in);
        WCHAR *path = bn_wide(s.p, s.len);
        size_t more = wcslen(path) + 1;
        for (WCHAR *p = path; *p; p++) if (*p == L'/') *p = L'\\';
        if (more > 1) {
            all = realloc(all, (len + more) * sizeof *all);
            if (!all) abort();
            memcpy(all + len, path, more * sizeof *all);
            len += more;
        }
        free(path);
    }
    BnStr text = bn_str(in);
    if (in->bad) { free(all); return; }
    bn_carry_free(v->carry);
    v->carry = NULL;
    if (len || text.len) {
        BnCarry *c = v->carry = bn_alloc(sizeof *c);
        DROPFILES head = {sizeof head, {0, 0}, FALSE, TRUE};
        /* The list ends with an empty name. */
        if (len) {
            all = realloc(all, (len + 1) * sizeof *all);
            if (!all) abort();
            all[len] = 0;
            c->files = in_memory(&head, sizeof head, all, len + 1);
        }
        if (text.len) {
            WCHAR *t = bn_wide(text.p, text.len);
            c->text = in_memory(NULL, 0, t, wcslen(t) + 1);
            free(t);
        }
    }
    free(all);
}

/* What is handed over: a copy, as the view may go away while it is dragged. */
typedef struct { IDataObject i; LONG count; HGLOBAL data[2]; } Goods;
static const CLIPFORMAT forms[2] = {CF_HDROP, CF_UNICODETEXT};

static HRESULT STDMETHODCALLTYPE data_query(IDataObject *o, REFIID id, void **out) {
    if (!out) return E_POINTER;
    *out = IsEqualIID(id, &IID_IUnknown) || IsEqualIID(id, &IID_IDataObject) ? o : NULL;
    if (*out) InterlockedIncrement(&((Goods *)o)->count);
    return *out ? S_OK : E_NOINTERFACE;
}
static ULONG STDMETHODCALLTYPE data_hold(IDataObject *o) { return (ULONG)InterlockedIncrement(&((Goods *)o)->count); }
static ULONG STDMETHODCALLTYPE data_release(IDataObject *o) {
    Goods *g = (Goods *)o;
    LONG n = InterlockedDecrement(&g->count);
    if (n) return (ULONG)n;
    for (int i = 0; i < 2; i++) if (g->data[i]) GlobalFree(g->data[i]);
    free(g);
    return 0;
}
static HGLOBAL data_for(const Goods *g, const FORMATETC *f) {
    for (int i = 0; i < 2; i++) if (f->cfFormat == forms[i] && f->tymed & TYMED_HGLOBAL && f->dwAspect == DVASPECT_CONTENT) return g->data[i];
    return NULL;
}
static HGLOBAL copy_of(HGLOBAL from) {
    size_t n = from ? GlobalSize(from) : 0;
    const void *p = n ? GlobalLock(from) : NULL;
    HGLOBAL g = p ? GlobalAlloc(GMEM_MOVEABLE, n) : NULL;
    if (g) { memcpy(GlobalLock(g), p, n); GlobalUnlock(g); }
    if (p) GlobalUnlock(from);
    return g;
}
static HRESULT STDMETHODCALLTYPE data_get(IDataObject *o, FORMATETC *f, STGMEDIUM *m) {
    HGLOBAL h = data_for((Goods *)o, f);
    memset(m, 0, sizeof *m);
    if (!h) return DV_E_FORMATETC;
    m->tymed = TYMED_HGLOBAL;
    m->hGlobal = copy_of(h);
    return m->hGlobal ? S_OK : E_OUTOFMEMORY;
}
static HRESULT STDMETHODCALLTYPE data_get_here(IDataObject *o, FORMATETC *f, STGMEDIUM *m) { (void)o; (void)f; (void)m; return DV_E_FORMATETC; }
static HRESULT STDMETHODCALLTYPE data_has(IDataObject *o, FORMATETC *f) { return data_for((Goods *)o, f) ? S_OK : DV_E_FORMATETC; }
static HRESULT STDMETHODCALLTYPE data_like(IDataObject *o, FORMATETC *f, FORMATETC *out) { (void)o; (void)f; out->ptd = NULL; return DATA_S_SAMEFORMATETC; }
static HRESULT STDMETHODCALLTYPE data_set(IDataObject *o, FORMATETC *f, STGMEDIUM *m, BOOL give) { (void)o; (void)f; (void)m; (void)give; return E_NOTIMPL; }
static HRESULT STDMETHODCALLTYPE data_list(IDataObject *o, DWORD way, IEnumFORMATETC **out) {
    FORMATETC all[2];
    UINT n = 0;
    *out = NULL;
    if (way != DATADIR_GET) return E_NOTIMPL;
    for (int i = 0; i < 2; i++) {
        FORMATETC f = {forms[i], NULL, DVASPECT_CONTENT, -1, TYMED_HGLOBAL};
        if (((Goods *)o)->data[i]) all[n++] = f;
    }
    return SHCreateStdEnumFmtEtc(n, all, out);
}
static HRESULT STDMETHODCALLTYPE data_watch(IDataObject *o, FORMATETC *f, DWORD flags, IAdviseSink *s, DWORD *id) { (void)o; (void)f; (void)flags; (void)s; (void)id; return OLE_E_ADVISENOTSUPPORTED; }
static HRESULT STDMETHODCALLTYPE data_unwatch(IDataObject *o, DWORD id) { (void)o; (void)id; return OLE_E_ADVISENOTSUPPORTED; }
static HRESULT STDMETHODCALLTYPE data_watches(IDataObject *o, IEnumSTATDATA **out) { (void)o; (void)out; return OLE_E_ADVISENOTSUPPORTED; }

static HRESULT STDMETHODCALLTYPE source_query(IDropSource *s, REFIID id, void **out) {
    if (!out) return E_POINTER;
    *out = IsEqualIID(id, &IID_IUnknown) || IsEqualIID(id, &IID_IDropSource) ? s : NULL;
    return *out ? S_OK : E_NOINTERFACE;
}
static ULONG STDMETHODCALLTYPE source_count(IDropSource *s) { (void)s; return 1; }
static HRESULT STDMETHODCALLTYPE source_go_on(IDropSource *s, BOOL escape, DWORD keys) {
    (void)s;
    return escape || keys & MK_RBUTTON ? DRAGDROP_S_CANCEL : keys & MK_LBUTTON ? S_OK : DRAGDROP_S_DROP;
}
static HRESULT STDMETHODCALLTYPE source_shows(IDropSource *s, DWORD effect) { (void)s; (void)effect; return DRAGDROP_S_USEDEFAULTCURSORS; }

void bn_carry_begin(BnView *v) {
    static IDataObjectVtbl data_vtbl = {data_query, data_hold, data_release, data_get, data_get_here, data_has, data_like, data_set, data_list, data_watch, data_unwatch, data_watches};
    static IDropSourceVtbl source_vtbl = {source_query, source_count, source_count, source_go_on, source_shows};
    static IDropSource source = {&source_vtbl};
    static BOOL busy;
    /* A slow app hears of the move after the button came up, and then nothing would end it. */
    if (busy || !v->carry || GetAsyncKeyState(GetSystemMetrics(SM_SWAPBUTTON) ? VK_RBUTTON : VK_LBUTTON) >= 0) return;
    Goods *g = bn_alloc(sizeof *g);
    g->i.lpVtbl = &data_vtbl;
    g->count = 1;
    g->data[0] = copy_of(v->carry->files);
    g->data[1] = copy_of(v->carry->text);
    uint64_t id = v->id, born = v->born;
    DWORD effect = DROPEFFECT_NONE;
    busy = TRUE;
    bn_mouse_lost();
    /* Windows runs a loop of its own until the button comes up. */
    bn_in_loop(TRUE);
    HRESULT hr = DoDragDrop(&g->i, &source, DROPEFFECT_COPY | DROPEFFECT_LINK, &effect);
    bn_in_loop(FALSE);
    busy = FALSE;
    data_release(&g->i);
    v = bn_find(id);
    if (v && v->born == born) push(BN_EV_CARRIED, v, hr == DRAGDROP_S_DROP && effect != DROPEFFECT_NONE, 0, NULL);
}
