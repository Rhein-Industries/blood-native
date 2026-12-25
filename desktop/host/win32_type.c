/* Ported from nsh crates/nsh-platform-windows/src/text_input.rs (Apache-2.0, Copyright 2026
 * Longbridge), changed.
 *
 * Text that is typed into a view which is no field but draws itself, such as an editor: what the
 * keyboard and the input methods of Windows write, and what is still being composed. */
#include "win32_host.h"
#include <imm.h>
#include <math.h>

static BnView *typing;     /* the view that text is typed into, while the window has the keys */
static BOOL shown;         /* the app was told of something composed that is not finished */
static WCHAR high;         /* the first half of a character */
static uint64_t caret_of;  /* the view that has said where its caret is */
static BnRect caret;

BOOL bn_is_typing(void) { return typing != NULL; }

static void push(uint8_t kind, const WCHAR *text, int len, double a, double b) {
    if (!typing) return;
    char *s = bn_narrow(text, len);
    BnEvent e = {.kind = kind, .id = typing->id, .a = a, .b = b, .text = s};
    bn_push(e);
    free(s);
}

static void compose(const WCHAR *text, int len, double a, double b) {
    if (len <= 0 && !shown) return;
    shown = len > 0;
    push(BN_EV_COMPOSE, text, max(len, 0), a, b);
}

/* ---- where ---- */

/* The caret on the screen's grid, from the window's corner. */
static BOOL spot(RECT *out) {
    if (!typing || caret_of != typing->id) return FALSE;
    BnBox own = {caret.x, caret.y, caret.x + caret.w, caret.y + caret.h}, b = bn_box_of(bn_view_world(typing), own);
    float s = bn_host.scale;
    SetRect(out, (int)floorf(b.left * s), (int)floorf(b.top * s), (int)ceilf(b.right * s), (int)ceilf(b.bottom * s));
    return TRUE;
}

/* The window with the choices goes below the caret, or above it. */
static void place(void) {
    RECT r;
    HIMC c = spot(&r) ? ImmGetContext(bn_host.window) : NULL;
    if (!c) return;
    COMPOSITIONFORM f = {CFS_POINT, {r.left, r.top}, r};
    CANDIDATEFORM k = {0, CFS_EXCLUDE, {r.left, r.bottom}, r};
    ImmSetCompositionWindow(c, &f);
    ImmSetCandidateWindow(c, &k);
    ImmReleaseContext(bn_host.window, c);
}

void bn_type_at(BnView *v, BnRect at) {
    caret_of = v->id;
    caret = at;
    if (v == typing) place();
}

/* ---- the focus ---- */

void bn_type_end(void) {
    HIMC c = typing && shown ? ImmGetContext(bn_host.window) : NULL;
    if (!c) return;
    ImmNotifyIME(c, NI_COMPOSITIONSTR, CPS_COMPLETE, 0);
    ImmReleaseContext(bn_host.window, c);
}

void bn_type_into(BnView *v) {
    if (v && (v->edit || v->control || !(v->wants & BN_WANTS_TEXT))) v = NULL;
    if (v == typing) return;
    if (typing) {
        bn_type_end();
        compose(L"", 0, 0, 0);
    }
    typing = v;
    high = 0;
    shown = FALSE;
    ImmAssociateContextEx(bn_host.window, NULL, v ? IACE_DEFAULT : 0);
    if (v) place();
}

/* The field that typing goes to although nothing that takes text has the focus. Letters come to it from the core;
 * what is composed cannot, so an input method works all the while, and the field gets the focus as
 * soon as that has something. */
static uint64_t goal;

static BOOL takes_text(const BnView *v) { return v && (v->edit || v->wants & BN_WANTS_TEXT); }

void bn_type_goal(uint64_t id) {
    goal = id;
    if (!takes_text(bn_host.focus)) ImmAssociateContextEx(bn_host.window, NULL, id ? IACE_DEFAULT : 0);
}

void bn_type_goal_now(BOOL composes) {
    if (!goal || takes_text(bn_host.focus)) return;
    ImmAssociateContextEx(bn_host.window, NULL, IACE_DEFAULT);
    BnView *v = composes ? bn_find(goal) : NULL;
    if (v && takes_text(v)) bn_focus(v, BN_BY_KEY);
}

/* ---- what is written ---- */

BOOL bn_type_char(WCHAR c) {
    if (!typing) return FALSE;
    WCHAR t[2] = {c, 0};
    if (IS_HIGH_SURROGATE(c)) { high = c; return TRUE; }
    if (IS_LOW_SURROGATE(c)) {
        if (high) { t[0] = high; t[1] = c; push(BN_EV_KEY_TEXT, t, 2, 0, 0); }
    } else if (c >= 32 && c != 127) {
        push(BN_EV_KEY_TEXT, t, 1, 0, 0);
    }
    high = 0;
    return TRUE;
}

/* A text of the input method, or NULL. The caller frees it. */
static WCHAR *text_in(HIMC c, DWORD what, int *len) {
    LONG size = ImmGetCompositionStringW(c, what, NULL, 0);
    *len = 0;
    if (size < 0) return NULL;
    WCHAR *t = bn_alloc((size_t)size + sizeof *t);
    size = ImmGetCompositionStringW(c, what, t, (DWORD)size);
    *len = (int)(max(size, 0) / (LONG)sizeof *t);
    return t;
}

static double bytes(const WCHAR *t, int n) { return n > 0 ? WideCharToMultiByte(CP_UTF8, 0, t, n, NULL, 0, NULL, NULL) : 0; }

/* Tells what is composed, with the part that is being converted, or the place of the cursor. */
static void tell(HIMC c) {
    int len, from = -1, to = -1;
    WCHAR *t = text_in(c, GCS_COMPSTR, &len);
    BYTE *marks = bn_alloc((size_t)len + 1);
    LONG n = len ? ImmGetCompositionStringW(c, GCS_COMPATTR, marks, (DWORD)len) : 0;
    for (int i = 0; i < min(n, len); i++) {
        if (marks[i] != ATTR_TARGET_CONVERTED && marks[i] != ATTR_TARGET_NOTCONVERTED) continue;
        if (from < 0) from = i;
        to = i + 1;
    }
    if (from < 0) {
        LONG at = ImmGetCompositionStringW(c, GCS_CURSORPOS, NULL, 0);
        from = to = at < 0 ? len : min((int)LOWORD(at), len);
    }
    if (t) compose(t, len, bytes(t, from), bytes(t, to));
    free(marks);
    free(t);
}

void bn_type_text(BnView *v, const WCHAR *text) {
    if (v->edit) {
        bn_edit_end_composing(v);
        if (!bn_edit_readonly(v)) bn_edit_type(v, text);
    } else if (v->wants & BN_WANTS_TEXT) {
        if (v == typing) bn_type_end();
        char *s = bn_narrow(text, -1);
        BnEvent e = {.kind = BN_EV_KEY_TEXT, .id = v->id, .text = s};
        bn_push(e);
        free(s);
    }
}

BOOL bn_type_ime(UINT msg, WPARAM w, LPARAM l, LRESULT *out) {
    if (msg == WM_IME_STARTCOMPOSITION) bn_type_goal_now(TRUE);
    if (!typing) return FALSE;
    if (msg == WM_IME_STARTCOMPOSITION) { place(); return TRUE; }
    if (msg == WM_IME_ENDCOMPOSITION) { compose(L"", 0, 0, 0); return TRUE; }
    if (msg == WM_IME_CHAR) return bn_type_char((WCHAR)w);
    if (msg == WM_IME_COMPOSITION) {
        HIMC c = ImmGetContext(bn_host.window);
        if (!c) return FALSE;
        if (l & GCS_RESULTSTR) {
            int len;
            WCHAR *t = text_in(c, GCS_RESULTSTR, &len);
            compose(L"", 0, 0, 0);
            if (len) push(BN_EV_KEY_TEXT, t, len, 0, 0);
            free(t);
        }
        if (l & GCS_COMPSTR) tell(c);
        else if (!(l & GCS_RESULTSTR)) compose(L"", 0, 0, 0);
        ImmReleaseContext(bn_host.window, c);
        place();
        return TRUE;
    }
    RECT r;
    if (msg == WM_IME_REQUEST && w == IMR_QUERYCHARPOSITION && l && spot(&r)) {
        IMECHARPOSITION *p = (IMECHARPOSITION *)l;
        GetClientRect(bn_host.window, &p->rcDocument);
        MapWindowPoints(bn_host.window, NULL, (POINT *)(void *)&p->rcDocument, 2);
        p->pt.x = r.left;
        p->pt.y = r.top;
        ClientToScreen(bn_host.window, &p->pt);
        p->cLineHeight = (UINT)max(r.bottom - r.top, 1);
        *out = 1;
        return TRUE;
    }
    return FALSE;
}

/* ---- the clipboard ---- */

/* Its text with a single character at the end of each line, or NULL. The caller frees it. */
WCHAR *bn_clipboard(void) {
    BOOL open = FALSE;
    /* Other programs keep it only for a moment. */
    for (int i = 0; i < 10 && !(open = OpenClipboard(bn_host.window)); i++) Sleep(5);
    if (!open) return NULL;
    HANDLE data = GetClipboardData(CF_UNICODETEXT);
    const WCHAR *t = data ? GlobalLock(data) : NULL;
    WCHAR *own = NULL;
    if (t) {
        size_t n = wcsnlen(t, GlobalSize(data) / sizeof *t);
        own = bn_alloc((n + 1) * sizeof *own);
        memcpy(own, t, n * sizeof *own);
        GlobalUnlock(data);
        bn_set_breaks(own, L'\n');
    }
    CloseClipboard();
    return own;
}

void bn_paste(BnView *v) {
    if (v->typing.tells & (BN_TELLS_PASTE | BN_HOLDS_PASTE)) {
        char *all = bn_pasted(v->typing.paste_most);
        BnEvent e = {.kind = BN_EV_PASTED, .id = v->id, .text = all};
        if (*all) bn_push(e);
        free(all);
        if (v->typing.tells & BN_HOLDS_PASTE) return;
    }
    WCHAR *t = bn_clipboard();
    char *s = t ? bn_narrow(t, -1) : NULL;
    BnEvent e = {.kind = BN_EV_PASTE, .id = v->id, .text = s ? s : ""};
    bn_push(e);
    free(s);
    free(t);
}
