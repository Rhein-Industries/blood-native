/* Ported from nsh crates/nsh-platform-windows/src/file_drop.rs (Apache-2.0, Copyright 2026
 * Longbridge), changed.
 *
 * Files and text that are dragged onto the window from other programs. */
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
static BOOL files, text;

static HRESULT STDMETHODCALLTYPE drop_query(IDropTarget *t, REFIID id, void **out) {
    if (!out) return E_POINTER;
    *out = IsEqualIID(id, &IID_IUnknown) || IsEqualIID(id, &IID_IDropTarget) ? t : NULL;
    return *out ? S_OK : E_NOINTERFACE;
}

static FORMATETC format(CLIPFORMAT kind) {
    FORMATETC f = {kind, NULL, DVASPECT_CONTENT, -1, TYMED_HGLOBAL};
    return f;
}
static BOOL has(IDataObject *data, CLIPFORMAT kind) {
    FORMATETC f = format(kind);
    return IDataObject_QueryGetData(data, &f) == S_OK;
}

static void push(uint8_t kind, const BnView *v, double a, double b, const char *text_) {
    BnEvent e = {.kind = kind, .id = v->id, .a = a, .b = b, .text = text_};
    bn_push(e);
}

static void set_over(BnView *v) {
    if (v == over) return;
    if (over && !over->edit) push(BN_EV_DRAG_OVER, over, 0, 0, NULL);
    over = v;
    if (over && !over->edit) push(BN_EV_DRAG_OVER, over, 1, 0, NULL);
}

void bn_drop_forget(BnView *v) { if (over == v) over = NULL; }

/* The view that takes what is dragged: a field takes text, any other asks for it. */
static BnView *taker(POINTL at) {
    POINT p = {at.x, at.y};
    ScreenToClient(bn_host.window, &p);
    if (!files && !text) return NULL;
    BnView *v = bn_pick((float)p.x / bn_host.scale, (float)p.y / bn_host.scale, FALSE);
    if (v && v->edit && text && !files && !bn_edit_readonly(v) && bn_enabled(v)) return v;
    while (v && !(v->wants & BN_WANTS_DROP && bn_enabled(v))) v = v->parent;
    return v;
}

static DWORD answer(DWORD allowed) { return over ? allowed & DROPEFFECT_COPY : DROPEFFECT_NONE; }

static HRESULT STDMETHODCALLTYPE drop_enter(IDropTarget *t, IDataObject *data, DWORD keys, POINTL at, DWORD *effect) {
    (void)t; (void)keys;
    files = has(data, CF_HDROP);
    text = has(data, CF_UNICODETEXT);
    set_over(taker(at));
    *effect = answer(*effect);
    POINT p = {at.x, at.y};
    if (picture) IDropTargetHelper_DragEnter(picture, bn_host.window, data, &p, *effect);
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE drop_over(IDropTarget *t, DWORD keys, POINTL at, DWORD *effect) {
    (void)t; (void)keys;
    set_over(taker(at));
    *effect = answer(*effect);
    POINT p = {at.x, at.y};
    if (picture) IDropTargetHelper_DragOver(picture, &p, *effect);
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE drop_leave(IDropTarget *t) {
    (void)t;
    set_over(NULL);
    if (picture) IDropTargetHelper_DragLeave(picture);
    return S_OK;
}

static char *paths(HDROP h) {
    UINT n = DragQueryFileW(h, 0xffffffff, NULL, 0);
    size_t len = 0;
    char *all = bn_alloc(1);
    for (UINT i = 0; i < n; i++) {
        UINT size = DragQueryFileW(h, i, NULL, 0);
        WCHAR *w = bn_alloc(((size_t)size + 1) * sizeof *w);
        DragQueryFileW(h, i, w, size + 1);
        char *one = bn_narrow(w, (int)size);
        size_t more = strlen(one);
        all = realloc(all, len + more + 2);
        if (!all) abort();
        if (len) all[len++] = '\x1f';
        memcpy(all + len, one, more + 1);
        len += more;
        free(one);
        free(w);
    }
    return all;
}

static HRESULT STDMETHODCALLTYPE drop_done(IDropTarget *t, IDataObject *data, DWORD keys, POINTL at, DWORD *effect) {
    (void)t; (void)keys;
    BnView *v = taker(at);
    POINT p = {at.x, at.y};
    set_over(NULL);
    *effect = v ? *effect & DROPEFFECT_COPY : DROPEFFECT_NONE;
    if (picture) IDropTargetHelper_Drop(picture, data, &p, *effect);
    if (!v || !*effect) return S_OK;
    FORMATETC f = format(files ? CF_HDROP : CF_UNICODETEXT);
    STGMEDIUM m;
    /* The other program may take its time, and the app goes on meanwhile. */
    uint64_t id = v->id, born = v->born;
    if (FAILED(IDataObject_GetData(data, &f, &m))) { *effect = DROPEFFECT_NONE; return S_OK; }
    v = bn_find(id);
    if (!v || v->born != born) { ReleaseStgMedium(&m); *effect = DROPEFFECT_NONE; return S_OK; }
    BnPoint q = {0, 0};
    ScreenToClient(bn_host.window, &p);
    BOOL there = bn_to_view(v, (float)p.x / bn_host.scale, (float)p.y / bn_host.scale, &q);
    if (files) {
        char *s = paths((HDROP)m.hGlobal);
        push(BN_EV_DROP_FILES, v, q.x, q.y, s);
        free(s);
    } else {
        const WCHAR *w = GlobalLock(m.hGlobal);
        size_t len = w ? wcsnlen(w, GlobalSize(m.hGlobal) / sizeof *w) : 0;
        WCHAR *own = bn_alloc((len + 1) * sizeof *own);
        if (len) memcpy(own, w, len * sizeof *own);
        if (w) GlobalUnlock(m.hGlobal);
        bn_set_breaks(own, L'\n');
        if (!v->edit) {
            char *s = bn_narrow(own, -1);
            push(BN_EV_DROP_TEXT, v, q.x, q.y, s);
            free(s);
        } else if (w && there) {
            bn_focus(v, BN_BY_POINTER);
            bn_edit_mouse(v, 0, q.x, q.y, 1);
            bn_edit_mouse(v, 2, q.x, q.y, 1);
            bn_edit_type(v, own);
        }
        free(own);
    }
    ReleaseStgMedium(&m);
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
}
