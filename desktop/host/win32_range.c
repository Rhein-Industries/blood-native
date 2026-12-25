/* Ported from nsh crates/nsh-platform-windows/src/access/uia/text.rs (Apache-2.0, Copyright 2026
 * Longbridge), changed.
 *
 * The text of a field, or of an editor that a view draws itself, for screen readers: what is selected, where the
 * letters are, and moving through them by characters, words and lines. Of a drawn text only the places of the
 * lines are known, so those of the letters in one are taken to be evenly wide. */
#include "win32_access.h"
#include <math.h>
#include <stddef.h>

enum { IS_READONLY = 40015 };

typedef struct { ITextProvider i; LONG count; BnProvider *of; } Text;
typedef struct { ITextRangeProvider i; LONG count; BnProvider *of; int from, to; } Range;

static const GUID id_unknown = {0, 0, 0, {0xc0, 0, 0, 0, 0, 0, 0, 0x46}};
static const GUID id_text = {0x3589c92c, 0x63f3, 0x4367, {0x99, 0xbb, 0xad, 0xa6, 0x53, 0xb7, 0x7c, 0xf2}};
static const GUID id_range = {0x5347ad7b, 0xc355, 0x46f8, {0xaf, 0xf5, 0x90, 0x90, 0x33, 0x58, 0x2f, 0x63}};

static ITextRangeProvider *make_range(BnProvider *of, int from, int to);

/* ---- the two kinds of text ---- */

static WCHAR *plain(BnView *v, int *len) {
    const BnDrawnText *d = v->drawn_text;
    if (v->edit) return bn_edit_plain(v, len);
    WCHAR *t = bn_alloc(((size_t)d->len + 1) * sizeof *t);
    memcpy(t, d->text, (size_t)d->len * sizeof *t);
    *len = d->len;
    return t;
}
static BOOL has_text(const BnView *v) { return v && (v->edit || v->drawn_text); }
static BOOL is_readonly(const BnView *v) { return v->edit ? bn_edit_readonly(v) : v->read_only || !(v->wants & BN_WANTS_TEXT); }

/* The line of a drawn text around a place, or the last one before it. */
static const BnDrawnLine *drawn_line(const BnView *v, int at) {
    const BnDrawnText *d = v->drawn_text;
    const BnDrawnLine *l = NULL;
    for (int i = 0; i < d->n && (!l || d->lines[i].from <= at); i++) l = &d->lines[i];
    return l;
}
static BOOL line_of(BnView *v, int at, int *from, int *to) {
    if (v->edit) return bn_edit_line(v, at, from, to);
    const BnDrawnText *d = v->drawn_text;
    const BnDrawnLine *l = drawn_line(v, at);
    if (!l) return FALSE;
    *from = l->from;
    *to = l + 1 < d->lines + d->n ? l[1].from : d->len; /* with the break */
    return TRUE;
}
/* The left edge of a letter. */
static BOOL spot_of(BnView *v, int at, BnBox *out) {
    if (v->edit) return bn_edit_spot(v, at, out);
    const BnDrawnLine *l = drawn_line(v, at);
    if (!l) return FALSE;
    float part = l->to > l->from ? min((float)(at - l->from) / (float)(l->to - l->from), 1) : 0;
    *out = l->box;
    out->left = out->right = l->box.left + (l->box.right - l->box.left) * part;
    return TRUE;
}
static int near_to(BnView *v, float x, float y) {
    if (v->edit) return bn_edit_near(v, x, y);
    const BnDrawnText *d = v->drawn_text;
    const BnDrawnLine *l = d->n ? d->lines : NULL;
    for (int i = 1; i < d->n && d->lines[i].box.top <= y; i++) l = &d->lines[i];
    if (!l) return 0;
    float wide = l->box.right - l->box.left, part = wide > 0 ? min(max((x - l->box.left) / wide, 0), 1) : 0;
    return l->from + (int)lroundf(part * (float)(l->to - l->from));
}
static void selected(BnView *v, int *from, int *to) {
    if (v->edit) { bn_edit_selection(v, from, to); return; }
    *from = v->drawn_text->from;
    *to = v->drawn_text->to;
}
static void go_to(BnView *v, int from, int to) {
    if (v->edit) { bn_edit_set_selection(v, from, to); return; }
    /* The app hears of it in bytes and selects it. */
    const WCHAR *t = v->drawn_text->text;
    BnEvent e = {.kind = BN_EV_SELECT, .id = v->id, .a = from ? WideCharToMultiByte(CP_UTF8, 0, t, from, NULL, 0, NULL, NULL) : 0, .b = to ? WideCharToMultiByte(CP_UTF8, 0, t, to, NULL, 0, NULL, NULL) : 0};
    bn_push(e);
}
static BnBox room_of(const BnView *v) {
    if (v->edit) return bn_view_inside(v);
    BnRect f = bn_view_frame(v);
    BnBox all = {0, 0, f.w, f.h};
    return all;
}

/* ---- units ----
 *
 * A place is a number of UTF-16 units from the start. */

static BOOL ends_line(WCHAR c) { return c == L'\n'; }

/* The line on the screen around a place. */
static void line_at(BnView *v, int len, int at, int *from, int *to) {
    if (!line_of(v, at, from, to)) { *from = 0; *to = len; }
    *from = min(max(*from, 0), len);
    *to = min(max(*to, *from), len);
}

static BOOL starts(enum TextUnit unit, BnView *v, const WCHAR *t, int len, int at) {
    int from, to;
    if (at <= 0 || at >= len) return TRUE;
    switch (unit) {
    case TextUnit_Character: return (t[at] & 0xfc00) != 0xdc00;
    case TextUnit_Word: return ends_line(t[at - 1]) || (!iswspace(t[at]) && iswspace(t[at - 1]));
    case TextUnit_Line: line_at(v, len, at, &from, &to); return from == at;
    case TextUnit_Paragraph: return ends_line(t[at - 1]);
    default: return FALSE; /* a field has one page and one format */
    }
}
static int after(enum TextUnit unit, BnView *v, const WCHAR *t, int len, int at) {
    int from, to;
    if (at >= len || unit == TextUnit_Format || unit >= TextUnit_Page) return len;
    if (unit == TextUnit_Line) { line_at(v, len, at, &from, &to); return max(to, at + 1); }
    do at++; while (!starts(unit, v, t, len, at));
    return at;
}
static int before(enum TextUnit unit, BnView *v, const WCHAR *t, int len, int at) {
    int from, to;
    if (at <= 0 || unit == TextUnit_Format || unit >= TextUnit_Page) return 0;
    if (unit == TextUnit_Line) { line_at(v, len, at - 1, &from, &to); return min(from, at - 1); }
    do at--; while (!starts(unit, v, t, len, at));
    return at;
}
/* The unit around a place; at the end of the text, the last one unless a new one starts there. */
static void around(enum TextUnit unit, BnView *v, const WCHAR *t, int len, int at, int *from, int *to) {
    at = min(max(at, 0), len);
    BOOL fresh = at == len && (at == 0 || (ends_line(t[at - 1]) && unit != TextUnit_Page && unit != TextUnit_Document && unit != TextUnit_Format));
    *from = fresh || (at < len && starts(unit, v, t, len, at)) ? at : before(unit, v, t, len, at);
    *to = after(unit, v, t, len, *from);
}
static int move_by(enum TextUnit unit, BnView *v, const WCHAR *t, int len, int at, int count, int *moved) {
    *moved = 0;
    for (; *moved < count && at < len; ++*moved) at = after(unit, v, t, len, at);
    for (; *moved > count && at > 0; --*moved) at = before(unit, v, t, len, at);
    return at;
}

/* ---- a range ---- */

#define RANGE Range *r = (Range *)(void *)i
/* The field and its text, and the ends brought back into it. */
#define FIELD_TEXT RANGE; BnView *v = bn_element_view(r->of); int len; if (!v || !has_text(v)) return BN_E_NOT_AVAILABLE; \
    WCHAR *t = plain(v, &len); r->from = min(r->from, len); r->to = min(max(r->to, r->from), len)

static HRESULT STDMETHODCALLTYPE range_query(ITextRangeProvider *i, REFIID id, void **out) {
    if (!out) return E_POINTER;
    *out = IsEqualIID(id, &id_unknown) || IsEqualIID(id, &id_range) ? i : NULL;
    if (*out) InterlockedIncrement(&((Range *)(void *)i)->count);
    return *out ? S_OK : E_NOINTERFACE;
}
static ULONG STDMETHODCALLTYPE range_hold(ITextRangeProvider *i) { return (ULONG)InterlockedIncrement(&((Range *)(void *)i)->count); }
static ULONG STDMETHODCALLTYPE range_release(ITextRangeProvider *i) {
    RANGE;
    LONG n = InterlockedDecrement(&r->count);
    if (!n) { bn_element_drop(r->of); free(r); }
    return (ULONG)n;
}

static HRESULT STDMETHODCALLTYPE range_clone(ITextRangeProvider *i, ITextRangeProvider **out) { RANGE; *out = make_range(r->of, r->from, r->to); return S_OK; }

/* The other range, if it belongs to the same field. */
static const Range *same(const Range *r, ITextRangeProvider *other) {
    const Range *o = (const Range *)(void *)other;
    return other && other->lpVtbl == r->i.lpVtbl && o->of == r->of ? o : NULL;
}
static HRESULT STDMETHODCALLTYPE range_same(ITextRangeProvider *i, ITextRangeProvider *other, BOOL *out) {
    RANGE;
    const Range *o = same(r, other);
    *out = o && o->from == r->from && o->to == r->to;
    return S_OK;
}
static int end_of(const Range *r, enum TextPatternRangeEndpoint e) { return e == TextPatternRangeEndpoint_Start ? r->from : r->to; }
static HRESULT STDMETHODCALLTYPE range_compare(ITextRangeProvider *i, enum TextPatternRangeEndpoint e, ITextRangeProvider *other, enum TextPatternRangeEndpoint oe, int *out) {
    RANGE;
    const Range *o = same(r, other);
    if (!o) return E_INVALIDARG;
    *out = end_of(r, e) - end_of(o, oe);
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE range_expand(ITextRangeProvider *i, enum TextUnit unit) {
    FIELD_TEXT;
    around(unit, v, t, len, r->from, &r->from, &r->to);
    free(t);
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE range_attribute(ITextRangeProvider *i, TEXTATTRIBUTEID id, VARIANT value, BOOL back, ITextRangeProvider **out) {
    RANGE;
    BnView *v = bn_element_view(r->of);
    (void)back;
    *out = NULL;
    if (!v || !has_text(v)) return BN_E_NOT_AVAILABLE;
    /* All of the text has the same. */
    if (id == IS_READONLY && V_VT(&value) == VT_BOOL && (V_BOOL(&value) != VARIANT_FALSE) == is_readonly(v)) *out = make_range(r->of, r->from, r->to);
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE range_find(ITextRangeProvider *i, BSTR what, BOOL back, BOOL any_case, ITextRangeProvider **out) {
    *out = NULL;
    FIELD_TEXT;
    int n = (int)SysStringLen(what), room = r->to - r->from - n;
    for (int k = 0; n && k <= room; k++) {
        int at = r->from + (back ? room - k : k);
        if (CompareStringOrdinal(t + at, n, what, n, any_case) != CSTR_EQUAL) continue;
        *out = make_range(r->of, at, at + n);
        break;
    }
    free(t);
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE range_value(ITextRangeProvider *i, TEXTATTRIBUTEID id, VARIANT *out) {
    RANGE;
    BnView *v = bn_element_view(r->of);
    VariantInit(out);
    if (!v || !has_text(v)) return BN_E_NOT_AVAILABLE;
    if (id == IS_READONLY) {
        V_VT(out) = VT_BOOL;
        V_BOOL(out) = is_readonly(v) ? VARIANT_TRUE : VARIANT_FALSE;
        return S_OK;
    }
    IUnknown *none = NULL;
    HRESULT hr = bn_uia.unsupported(&none);
    if (SUCCEEDED(hr)) { V_VT(out) = VT_UNKNOWN; V_UNKNOWN(out) = none; }
    return hr;
}

/* A box for each line that shows, as left, top, width and height on the screen. */
static HRESULT STDMETHODCALLTYPE range_boxes(ITextRangeProvider *i, SAFEARRAY **out) {
    *out = NULL;
    FIELD_TEXT;
    free(t);
    BnMatrix world = bn_view_world(v);
    BnBox room = room_of(v);
    POINT o = {0, 0};
    double *all = NULL;
    ULONG n = 0;
    ClientToScreen(bn_host.window, &o);
    for (int at = r->from; at < r->to;) {
        int from, to;
        BnBox a, b;
        line_at(v, len, at, &from, &to);
        to = max(min(to, r->to), at + 1);
        /* The break itself stands at the end of its line. */
        if (spot_of(v, at, &a) && spot_of(v, to == r->to ? to : to - 1, &b)) {
            if (b.top != a.top) b.left = b.right = room.right; /* it is on the next line */
            BnBox box = {min(a.left, b.left), a.top, max(a.left, b.left), a.bottom};
            box = bn_overlap(box, room);
            if (box.bottom > box.top && box.right >= box.left) {
                box = bn_box_of(world, box);
                all = realloc(all, (n + 4) * sizeof *all);
                if (!all) abort();
                all[n++] = o.x + (double)box.left * bn_host.scale;
                all[n++] = o.y + (double)box.top * bn_host.scale;
                all[n++] = (double)(box.right - box.left) * bn_host.scale;
                all[n++] = (double)(box.bottom - box.top) * bn_host.scale;
            }
        }
        at = to;
    }
    *out = SafeArrayCreateVector(VT_R8, 0, n);
    for (LONG k = 0; *out && k < (LONG)n; k++) SafeArrayPutElement(*out, &k, &all[k]);
    free(all);
    return *out ? S_OK : E_OUTOFMEMORY;
}

static HRESULT STDMETHODCALLTYPE range_element(ITextRangeProvider *i, IRawElementProviderSimple **out) { RANGE; *out = bn_element_simple(r->of); return S_OK; }

static HRESULT STDMETHODCALLTYPE range_text(ITextRangeProvider *i, int most, BSTR *out) {
    *out = NULL;
    FIELD_TEXT;
    int from = r->from, to = most >= 0 && most < r->to - from ? from + most : r->to;
    /* Half a character is not text. */
    if (from < to && !starts(TextUnit_Character, v, t, len, from)) from++;
    if (from < to && !starts(TextUnit_Character, v, t, len, to)) to--;
    *out = SysAllocStringLen(t + from, (UINT)(to - from));
    free(t);
    return *out ? S_OK : E_OUTOFMEMORY;
}

static HRESULT STDMETHODCALLTYPE range_move(ITextRangeProvider *i, enum TextUnit unit, int count, int *out) {
    FIELD_TEXT;
    BOOL empty = r->from == r->to;
    int from, to;
    around(unit, v, t, len, r->from, &from, &to);
    int at = empty ? r->from : from, moved = 0;
    if (empty) {
        at = move_by(unit, v, t, len, at, count, &moved);
        if (moved) r->from = r->to = at;
    } else {
        /* What holds text moves only to where there is some. */
        for (int next; moved < count && (next = after(unit, v, t, len, at)) < len; moved++) at = next;
        for (; moved > count && at > 0; moved--) at = before(unit, v, t, len, at);
        if (moved) around(unit, v, t, len, at, &r->from, &r->to);
    }
    *out = moved;
    free(t);
    return S_OK;
}

static void put_end(Range *r, enum TextPatternRangeEndpoint e, int at) {
    if (e == TextPatternRangeEndpoint_Start) { r->from = at; r->to = max(r->to, at); }
    else { r->to = at; r->from = min(r->from, at); }
}
static HRESULT STDMETHODCALLTYPE range_move_end(ITextRangeProvider *i, enum TextPatternRangeEndpoint e, enum TextUnit unit, int count, int *out) {
    FIELD_TEXT;
    put_end(r, e, move_by(unit, v, t, len, end_of(r, e), count, out));
    free(t);
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE range_put_end(ITextRangeProvider *i, enum TextPatternRangeEndpoint e, ITextRangeProvider *other, enum TextPatternRangeEndpoint oe) {
    RANGE;
    const Range *o = same(r, other);
    if (!o) return E_INVALIDARG;
    put_end(r, e, end_of(o, oe));
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE range_select(ITextRangeProvider *i) {
    FIELD_TEXT;
    free(t);
    go_to(v, r->from, r->to);
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE range_no(ITextRangeProvider *i) { (void)i; return BN_E_NOT_SUPPORTED; }
static HRESULT STDMETHODCALLTYPE range_reveal(ITextRangeProvider *i, BOOL top) {
    FIELD_TEXT;
    free(t);
    (void)top;
    if (v->edit) { bn_reveal(v); bn_edit_show(v, r->from); return S_OK; }
    BnBox at;
    if (spot_of(v, r->from, &at)) bn_reveal_part(v, at); else bn_reveal(v);
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE range_children(ITextRangeProvider *i, SAFEARRAY **out) { (void)i; *out = SafeArrayCreateVector(VT_UNKNOWN, 0, 0); return *out ? S_OK : E_OUTOFMEMORY; }

static ITextRangeProvider *make_range(BnProvider *of, int from, int to) {
    static ITextRangeProviderVtbl vtbl = {
        range_query, range_hold, range_release, range_clone, range_same, range_compare, range_expand, range_attribute, range_find, range_value,
        range_boxes, range_element, range_text, range_move, range_move_end, range_put_end, range_select, range_no, range_no, range_reveal, range_children};
    Range *r = bn_alloc(sizeof *r);
    r->i.lpVtbl = &vtbl;
    r->count = 1;
    r->of = of;
    r->from = from;
    r->to = to;
    bn_element_hold(of);
    return &r->i;
}

/* ---- all of the text ---- */

static HRESULT STDMETHODCALLTYPE text_query(ITextProvider *i, REFIID id, void **out) {
    if (!out) return E_POINTER;
    *out = IsEqualIID(id, &id_unknown) || IsEqualIID(id, &id_text) ? i : NULL;
    if (*out) InterlockedIncrement(&((Text *)(void *)i)->count);
    return *out ? S_OK : E_NOINTERFACE;
}
static ULONG STDMETHODCALLTYPE text_hold(ITextProvider *i) { return (ULONG)InterlockedIncrement(&((Text *)(void *)i)->count); }
static ULONG STDMETHODCALLTYPE text_release(ITextProvider *i) {
    Text *x = (Text *)(void *)i;
    LONG n = InterlockedDecrement(&x->count);
    if (!n) { bn_element_drop(x->of); free(x); }
    return (ULONG)n;
}

#define FIELD BnProvider *of = ((Text *)(void *)i)->of; BnView *v = bn_element_view(of); if (!v || !has_text(v)) return BN_E_NOT_AVAILABLE

static HRESULT one_range(BnProvider *of, int from, int to, SAFEARRAY **out) {
    LONG at = 0;
    *out = SafeArrayCreateVector(VT_UNKNOWN, 0, 1);
    if (!*out) return E_OUTOFMEMORY;
    ITextRangeProvider *r = make_range(of, from, to);
    SafeArrayPutElement(*out, &at, (IUnknown *)r);
    range_release(r);
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE text_selection(ITextProvider *i, SAFEARRAY **out) {
    *out = NULL;
    FIELD;
    int from, to;
    selected(v, &from, &to);
    return one_range(of, from, to, out);
}
static HRESULT STDMETHODCALLTYPE text_visible(ITextProvider *i, SAFEARRAY **out) {
    *out = NULL;
    FIELD;
    BnBox in = room_of(v);
    int len, from, to, last = near_to(v, in.right - 1, in.bottom - 1);
    free(plain(v, &len));
    line_at(v, len, near_to(v, in.left, in.top + 1), &from, &to);
    return one_range(of, from, max(last, from), out);
}
static HRESULT STDMETHODCALLTYPE text_child(ITextProvider *i, IRawElementProviderSimple *child, ITextRangeProvider **out) { (void)i; (void)child; *out = NULL; return E_INVALIDARG; }
static HRESULT STDMETHODCALLTYPE text_near(ITextProvider *i, struct UiaPoint at, ITextRangeProvider **out) {
    *out = NULL;
    FIELD;
    POINT o = {0, 0};
    BnPoint p;
    ClientToScreen(bn_host.window, &o);
    if (!bn_to_view(v, (float)(at.x - o.x) / bn_host.scale, (float)(at.y - o.y) / bn_host.scale, &p)) return E_INVALIDARG;
    int n = near_to(v, p.x, p.y);
    *out = make_range(of, n, n);
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE text_all(ITextProvider *i, ITextRangeProvider **out) {
    *out = NULL;
    FIELD;
    int len;
    free(plain(v, &len));
    *out = make_range(of, 0, len);
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE text_selects(ITextProvider *i, enum SupportedTextSelection *out) { (void)i; *out = SupportedTextSelection_Single; return S_OK; }

ITextProvider *bn_text_provider(BnProvider *of) {
    static ITextProviderVtbl vtbl = {text_query, text_hold, text_release, text_selection, text_visible, text_child, text_near, text_all, text_selects};
    Text *x = bn_alloc(sizeof *x);
    x->i.lpVtbl = &vtbl;
    x->count = 1;
    x->of = of;
    bn_element_hold(of);
    return &x->i;
}
