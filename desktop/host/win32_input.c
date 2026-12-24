/* Ported from nsh crates/nsh-platform-windows/src/input.rs, keyboard.rs and scroll.rs (Apache-2.0,
 * Copyright 2026 Longbridge), changed.
 *
 * Pointer, wheel, touch, keys and the keyboard focus of the Win32 host. */
#include "win32_host.h"
#include <math.h>
#include <stdio.h>

/* What a button of the mouse, once down, does until it comes up. */
static struct {
    BnView *press, *drag, *edit, *control, *text, *bar;
    BnView *from;     /* what was pressed; nothing beside it is hovered meanwhile */
    BOOL across;      /* of the scroll bar */
    float grip;       /* where on the thumb it was taken */
    UINT32 anchor_from, anchor_to;
    int clicks;
} held;

static BnView *over;     /* the innermost view under the pointer */
static BnView *selected; /* the text with a selection */
static float last_x, last_y;
static BOOL inside, tracking;

static void push(uint8_t kind, const BnView *v, double a, double b, double c, uint32_t mods) {
    BnEvent e = {.kind = kind, .id = v->id, .a = a, .b = b, .c = c, .mods = mods};
    bn_push(e);
}

uint32_t bn_mods(void) {
    uint32_t m = 0;
    if (GetKeyState(VK_SHIFT) < 0) m |= BN_SHIFT;
    if (GetKeyState(VK_CONTROL) < 0) m |= BN_CTRL;
    if (GetKeyState(VK_MENU) < 0) m |= BN_ALT;
    if (GetKeyState(VK_LWIN) < 0 || GetKeyState(VK_RWIN) < 0) m |= BN_SUPER;
    return m;
}

/* ---- focus ---- */

static BOOL visible(const BnView *v) {
    for (; v; v = v->parent) if (v->look.hidden) return FALSE;
    return TRUE;
}

BOOL bn_can_focus(const BnView *v) {
    return v && (v->wants & BN_FOCUSABLE || v->edit || bn_control_takes_keys(v)) && bn_enabled(v) && visible(v);
}

static void set_focused(BnView *v, BOOL on) {
    if (!v || v->focused == on) return;
    v->focused = on;
    if (v->edit) bn_edit_focus(v, on);
    if (v->control) bn_control_focus(v, on);
    if (v->wants & BN_WANTS_FOCUS) push(BN_EV_FOCUS, v, on, bn_host.focus_visible, 0, 0);
    if (on) bn_access_focus(v);
    bn_dirty();
}

/* Whether the focus is to be seen changes while it stays where it is, too: a ring goes with a click
 * and comes with an arrow key. */
static void show_focus(BOOL on) {
    if (bn_host.focus_visible == on) return;
    bn_host.focus_visible = on;
    BnView *v = bn_host.focus;
    if (!v || !v->focused) return;
    if (v->control) bn_control_focus(v, TRUE);
    if (v->wants & BN_WANTS_FOCUS) push(BN_EV_FOCUS, v, 1, on, 0, 0);
    bn_dirty();
}

void bn_focus(BnView *v, int by) {
    if (v && !bn_can_focus(v)) return;
    BnView *old = bn_host.focus;
    if (old == v) { if (by != BN_BY_APP) show_focus(by == BN_BY_KEY); return; }
    if (by != BN_BY_APP) bn_host.focus_visible = by == BN_BY_KEY;
    bn_host.focus = NULL;
    set_focused(old, FALSE);
    bn_host.focus = v;
    if (bn_host.has_keys) set_focused(v, TRUE);
    /* Typing replaces the text of a field that was not pointed at. */
    if (v && v->edit && by != BN_BY_POINTER) bn_edit_select_all(v);
}

void bn_window_focus(BOOL on) {
    if (on && GetFocus() != bn_host.window && !IsChild(bn_host.window, GetFocus())) {
        SetFocus(bn_host.window); /* comes back here */
        return;
    }
    bn_host.has_keys = on;
    set_focused(bn_host.focus, on);
}

static BnView *top_overlay(void) {
    BnView *v = bn_host.stage ? bn_host.stage->last : NULL;
    return v && v->layer > 0 ? v : NULL;
}

/* The child of the stage that holds a view. */
static BnView *root_of(BnView *v) {
    while (v && v->parent && v->parent != bn_host.stage) v = v->parent;
    return v;
}

static BOOL tab_stop(const BnView *v) { return (v->wants & BN_TAB_STOP || v->edit || v->control) && bn_can_focus(v); }

/* In the order of the tree. An open overlay keeps the focus inside: past its end it starts again. */
static void move_focus(BOOL back) {
    BnView *at = bn_host.focus, *in = at ? root_of(at) : top_overlay(), *best = NULL;
    if (!in || in->layer == 0) in = bn_host.stage;
    BOOL passed = FALSE;
    for (BnView *v = in; v; v = bn_next_in_tree(v, in)) {
        if (v == at) {
            if (back && best) break;
            passed = TRUE;
            if (!back) best = NULL;
            continue;
        }
        if (v == bn_host.stage || !tab_stop(v)) continue;
        if (back) best = v;                /* the last one before `at`, or of all */
        else if (passed) { best = v; break; }
        else if (!best) best = v;          /* the first of all, if none follows */
    }
    if (!back && !best) for (BnView *v = in; v && !best; v = bn_next_in_tree(v, in)) if (v != at && v != bn_host.stage && tab_stop(v)) best = v;
    if (!best) return;
    bn_focus(best, BN_BY_KEY);
    bn_reveal(best);
}

void bn_set_wants(BnView *v, uint32_t wants) {
    BOOL was = (v->wants & BN_DISABLED) != 0, off = (wants & BN_DISABLED) != 0;
    v->wants = wants;
    if (was == off) return;
    for (BnView *c = v; c; c = bn_next_in_tree(c, v)) if (c->control) bn_control_enable(c);
    if (off && bn_host.focus && bn_within(bn_host.focus, v)) bn_focus(NULL, BN_BY_APP);
    bn_access_changed();
    bn_dirty();
}

void bn_forget(BnView *v) {
    if (bn_host.focus == v) {
        bn_host.focus = NULL;
        if (v->focused) {
            v->focused = FALSE;
            if (v->edit) bn_edit_focus(v, FALSE);
            if (v->control) bn_control_focus(v, FALSE);
        }
    }
    if (over == v) over = v->parent == bn_host.stage ? NULL : v->parent;
    if (selected == v) selected = NULL;
    BnView **const all[] = {&held.press, &held.drag, &held.edit, &held.control, &held.text, &held.bar, &held.from};
    for (size_t i = 0; i < ARRAYSIZE(all); i++) if (*all[i] == v) *all[i] = NULL;
}

/* ---- text that is not in a field ---- */

static void select_none(void) {
    if (!selected) return;
    bn_para_select(selected->para, 0, 0);
    selected = NULL;
    bn_dirty();
}

BOOL bn_copy(const WCHAR *text, int len) {
    if (len < 0) len = (int)wcslen(text);
    /* Other programs keep the clipboard only for a moment. */
    BOOL open = FALSE;
    for (int i = 0; i < 10 && !(open = OpenClipboard(bn_host.window)); i++) Sleep(5);
    if (!open) return FALSE;
    HGLOBAL m = GlobalAlloc(GMEM_MOVEABLE, ((size_t)len * 2 + 1) * sizeof(WCHAR));
    BOOL ok = FALSE;
    if (m) {
        WCHAR *to = GlobalLock(m);
        for (int i = 0; i < len; i++) {
            if (text[i] == L'\r' && i + 1 < len && text[i + 1] == L'\n') continue;
            if (text[i] == L'\n' || text[i] == L'\r') { *to++ = L'\r'; *to++ = L'\n'; }
            else *to++ = text[i];
        }
        *to = 0;
        GlobalUnlock(m);
        EmptyClipboard();
        ok = SetClipboardData(CF_UNICODETEXT, m) != NULL;
        if (!ok) GlobalFree(m);
    }
    CloseClipboard();
    return ok;
}

/* Whether a shortcut was for the selected text. */
static BOOL text_key(UINT vk, uint32_t mods) {
    if (!selected || mods != BN_CTRL) return FALSE;
    const WCHAR *t = bn_para_text(selected->para);
    UINT32 from, to;
    if (vk == 'A') {
        bn_para_select(selected->para, 0, (UINT32)wcslen(t));
        bn_dirty();
        return TRUE;
    }
    if (vk != 'C' && vk != VK_INSERT) return FALSE;
    if (bn_para_selection(selected->para, &from, &to)) bn_copy(t + from, (int)(to - from));
    return TRUE;
}

/* ---- pointer ---- */

static BnPoint local(const BnView *v, float x, float y) {
    BnPoint p = {0, 0};
    bn_to_view(v, x, y, &p);
    return p;
}

static BOOL is_inside(const BnView *v, BnPoint p) {
    BnRect f = bn_view_frame(v);
    return p.x >= 0 && p.y >= 0 && p.x < f.w && p.y < f.h;
}

void bn_set_hovered(BnView *v, BOOL on) {
    if (v->hovered == on) return;
    v->hovered = on;
    if (v->wants & BN_WANTS_HOVER) push(BN_EV_HOVER, v, on, 0, 0, 0);
}

static void set_active(BnView *v, BOOL on) {
    if (v->active == on) return;
    v->active = on;
    if (v->wants & BN_WANTS_ACTIVE) push(BN_EV_ACTIVE, v, on, 0, 0, 0);
}

/* code: the phase in the low byte (0 down, 1 move, 2 up, 3 cancel, 4 hover), then the button. */
static void push_pointer(BnView *v, uint32_t phase, float x, float y, int clicks) {
    BnPoint p = local(v, x, y);
    BnEvent e = {.kind = BN_EV_POINTER, .id = v->id, .a = p.x, .b = p.y, .c = clicks, .mods = bn_mods(), .code = phase};
    bn_push(e);
}

/* Everything around what is under the pointer is hovered as well. */
static void set_over(BnView *now) {
    if (now == over) return;
    for (BnView *v = over; v && v != bn_host.stage; v = v->parent) if (!now || !bn_within(now, v)) bn_set_hovered(v, FALSE);
    BnView *old = over;
    over = now;
    /* From the outside in, as the pointer came. */
    BnView *chain[64];
    int n = 0;
    for (BnView *v = now; v && v != bn_host.stage && n < 64; v = v->parent) if (!old || !v->hovered) chain[n++] = v;
    while (n) bn_set_hovered(chain[--n], TRUE);
}

static BnView *bar_view;
static int bar_across = -1;

/* The scroll bar at a point, among the views around `v`. */
static BnView *find_bar(BnView *v, float x, float y, BOOL *across) {
    for (; v && v != bn_host.stage; v = v->parent) {
        if (v->kind != BN_KIND_SCROLL) continue;
        BnPoint p = local(v, x, y);
        for (int i = 0; i < 2; i++) {
            BnBox track, thumb = bn_bar(v, i, &track);
            if (bn_empty(thumb) || p.x < track.left || p.y < track.top || p.x >= track.right || p.y >= track.bottom) continue;
            *across = i;
            return v;
        }
    }
    return NULL;
}

BOOL bn_bar_busy(const BnView *v, BOOL across) { return (held.bar == v && held.across == across) || (!held.bar && bar_view == v && bar_across == across); }

static void note_bar(void) {
    BOOL across = FALSE;
    BnView *v = inside && !held.from ? find_bar(over, last_x, last_y, &across) : NULL;
    int which = v ? across : -1;
    if (v == bar_view && which == bar_across) return;
    bar_view = v;
    bar_across = which;
    bn_dirty();
}

static void drag_bar(float x, float y) {
    BnBox track, thumb = bn_bar(held.bar, held.across, &track);
    if (bn_empty(thumb)) return;
    BnPoint p = local(held.bar, x, y);
    double rx, ry;
    bn_scroll_room(held.bar, &rx, &ry);
    float len = held.across ? track.right - track.left - (thumb.right - thumb.left) : track.bottom - track.top - (thumb.bottom - thumb.top);
    float at = held.across ? p.x - held.grip - track.left : p.y - held.grip - track.top;
    double k = len > 0 ? min(max(at / len, 0), 1) : 0;
    bn_scroll_to(held.bar, held.across ? k * rx : held.bar->at_x, held.across ? held.bar->at_y : k * ry, 0);
}

static void select_to(float x, float y) {
    BnBox in = bn_view_inside(held.text);
    BnPoint p = local(held.text, x, y);
    UINT32 at = bn_para_at(held.text->para, p.x - in.left, p.y - in.top), from = at, to = at;
    if (held.clicks == 2) bn_para_word(held.text->para, at, &from, &to);
    bn_para_select(held.text->para, min(from, held.anchor_from), max(to, held.anchor_to));
    /* Back over where it began, the other end moves. */
    if (held.clicks == 1) bn_para_select(held.text->para, held.anchor_from, at);
    bn_dirty();
}

static BnView *hover_target(void) {
    BnView *hit = inside ? bn_pick(last_x, last_y) : NULL;
    if (held.from && !(hit && bn_within(hit, held.from))) {
        /* A view that holds both stays hovered. */
        hit = NULL;
    }
    return hit;
}

void bn_mouse_move(float x, float y) {
    if (!tracking) {
        TRACKMOUSEEVENT t = {sizeof t, TME_LEAVE, bn_host.window, 0};
        tracking = TrackMouseEvent(&t);
    }
    /* Windows repeats the last place when windows change below the pointer. */
    if (inside && x == last_x && y == last_y) return;
    last_x = x;
    last_y = y;
    inside = TRUE;
    set_over(hover_target());
    note_bar();
    if (held.bar) drag_bar(x, y);
    else if (held.text) select_to(x, y);
    else if (held.edit) { BnPoint p = local(held.edit, x, y); bn_edit_mouse(held.edit, 1, p.x, p.y, held.clicks); }
    else if (held.control) { BnPoint p = local(held.control, x, y); bn_control_mouse(held.control, 1, p.x, p.y); }
    else if (held.drag) push_pointer(held.drag, 1, x, y, 1);
    else if (!held.from) for (BnView *v = over; v && v != bn_host.stage; v = v->parent) if (v->wants & BN_WANTS_POINTER) push_pointer(v, 4, x, y, 1);
    if (held.from) bn_set_cursor();
}

void bn_mouse_leave(void) {
    POINT p;
    tracking = FALSE;
    /* Onto a control, which tells where the pointer is from now on. */
    if (GetCursorPos(&p) && IsChild(bn_host.window, WindowFromPoint(p))) return;
    inside = FALSE;
    if (!held.from) set_over(NULL);
    note_bar();
}

/* After the views moved below a pointer that rests. */
void bn_recheck_pointer(void) {
    if (!inside) return;
    BnView *was = over;
    set_over(hover_target());
    note_bar();
    if (over != was) {
        POINT p;
        if (GetCursorPos(&p) && WindowFromPoint(p) == bn_host.window) bn_set_cursor();
    }
}

static int count_clicks(float x, float y, int button) {
    static float px, py;
    static double at = -1e9;
    static int n, last;
    double now = bn_now();
    float dx = (float)GetSystemMetrics(SM_CXDOUBLECLK) / 2 / bn_host.scale, dy = (float)GetSystemMetrics(SM_CYDOUBLECLK) / 2 / bn_host.scale;
    n = button == last && now - at < GetDoubleClickTime() && fabsf(x - px) <= dx && fabsf(y - py) <= dy ? n + 1 : 1;
    at = now;
    px = x;
    py = y;
    last = button;
    return n;
}

/* A press beside the open overlays closes those above what was pressed and does nothing else. */
BOOL bn_dismiss(BnView *hit) {
    BnView *in = root_of(hit);
    uint32_t layer = in ? in->layer : 0;
    BOOL any = FALSE;
    for (BnView *v = bn_host.stage->last; v; v = v->prev) {
        if (v == in || v->layer <= layer) continue;
        push(BN_EV_DISMISS, v, 0, 0, 0, 0);
        any = TRUE;
    }
    return any;
}

static void start_bar(BnView *v, BOOL across, float x, float y) {
    BnBox track, thumb = bn_bar(v, across, &track);
    BnPoint p = local(v, x, y);
    float at = across ? p.x : p.y, from = across ? thumb.left : thumb.top, to = across ? thumb.right : thumb.bottom;
    BnRect f = bn_view_frame(v);
    if (at < from || at >= to) {
        /* Beside the thumb it goes on by a page. */
        double page = (across ? f.w : f.h) * (at < from ? -0.9 : 0.9);
        bn_scroll_to(v, v->at_x + (across ? page : 0), v->at_y + (across ? 0 : page), 120);
        return;
    }
    held.bar = v;
    held.across = across;
    held.grip = at - from;
}

/* Lets the user move the window by this view, as by its title. */
static void move_window(float x, float y, int clicks) {
    HWND w = bn_host.window;
    POINT p = {(LONG)(x * bn_host.scale), (LONG)(y * bn_host.scale)};
    ClientToScreen(w, &p);
    ReleaseCapture();
    PostMessageW(w, clicks == 2 ? WM_NCLBUTTONDBLCLK : WM_NCLBUTTONDOWN, HTCAPTION, MAKELPARAM(p.x, p.y));
}

void bn_mouse_down(int button, float x, float y) {
    HWND w = bn_host.window;
    if (GetFocus() != w && !(bn_host.focus && bn_host.focus->control)) SetFocus(w);
    if (held.from) return; /* another button is down already */
    last_x = x;
    last_y = y;
    inside = TRUE;
    BnView *hit = bn_pick(x, y);
    set_over(hit);
    int clicks = count_clicks(x, y, button);
    if (bn_dismiss(hit)) return;
    if (button == 2) {
        for (BnView *v = hit; v && v != bn_host.stage; v = v->parent) {
            if (v->wants & BN_WANTS_CONTEXT) {
                BnPoint p = local(v, x, y);
                push(BN_EV_CONTEXT, v, p.x, p.y, 0, bn_mods());
                return;
            }
            if (v->edit) {
                BnPoint p = local(v, x, y);
                bn_focus(v, BN_BY_POINTER);
                bn_edit_menu(v, p.x, p.y);
                return;
            }
        }
        return;
    }
    if (button != 0 || !hit) { if (button == 0) select_none(); return; }
    BOOL across = FALSE, focused = FALSE;
    BnView *bar = find_bar(hit, x, y, &across);
    if (bar) {
        start_bar(bar, across, x, y);
        if (held.bar) { held.from = bar; SetCapture(w); bn_dirty(); }
        return;
    }
    if (!(hit->para && hit == selected)) select_none();
    held.clicks = clicks;
    for (BnView *v = hit; v && v != bn_host.stage && !held.from; v = v->parent) {
        if (!focused && bn_can_focus(v)) {
            focused = TRUE;
            bn_focus(v, BN_BY_POINTER);
        }
        BnPoint p = local(v, x, y);
        if (v->edit) {
            held.from = held.edit = v;
            SetCapture(w);
            bn_edit_mouse(v, 0, p.x, p.y, clicks);
        } else if (v->control) {
            held.from = held.control = v;
            SetCapture(w);
            bn_control_mouse(v, 0, p.x, p.y);
        } else if (v->para && bn_para_selectable(v->para)) {
            BnBox in = bn_view_inside(v);
            UINT32 at = bn_para_at(v->para, p.x - in.left, p.y - in.top);
            held.from = held.text = selected = v;
            held.anchor_from = held.anchor_to = at;
            held.clicks = clicks % 3 == 0 ? 3 : clicks % 3;
            if (held.clicks == 2) bn_para_word(v->para, at, &held.anchor_from, &held.anchor_to);
            if (held.clicks == 3) { held.anchor_from = 0; held.anchor_to = (UINT32)wcslen(bn_para_text(v->para)); }
            bn_para_select(v->para, held.anchor_from, held.anchor_to);
            bn_dirty();
        } else if (v->wants & BN_WINDOW_DRAG && !(v->wants & (BN_WANTS_PRESS | BN_WANTS_POINTER))) {
            move_window(x, y, clicks);
            return;
        } else if (v->wants & (BN_WANTS_PRESS | BN_WANTS_POINTER)) {
            held.from = v;
            if (v->wants & BN_WANTS_POINTER) {
                held.drag = v;
                push_pointer(v, 0, x, y, clicks);
            }
            if (v->wants & BN_WANTS_PRESS) {
                held.press = v;
                set_active(v, TRUE);
            }
        }
    }
    if (held.from) SetCapture(w);
}

/* Lets go of everything, so that losing the capture afterwards changes nothing. */
static void let_go(void) {
    int clicks = held.clicks;
    memset(&held, 0, sizeof held);
    held.clicks = clicks;
    if (GetCapture() == bn_host.window) ReleaseCapture();
    set_over(hover_target());
    note_bar();
    bn_dirty();
}

void bn_mouse_up(int button, float x, float y) {
    if (button != 0 || !held.from) return;
    last_x = x;
    last_y = y;
    BnView *press = held.press, *drag = held.drag;
    int clicks = held.clicks;
    if (held.edit) { BnPoint p = local(held.edit, x, y); bn_edit_mouse(held.edit, 2, p.x, p.y, clicks); }
    if (held.control) { BnPoint p = local(held.control, x, y); bn_control_mouse(held.control, 2, p.x, p.y); }
    let_go();
    if (drag) push_pointer(drag, 2, x, y, 1);
    if (press) {
        set_active(press, FALSE);
        if (bn_enabled(press) && is_inside(press, local(press, x, y))) push(BN_EV_PRESS, press, clicks, 0, 0, bn_mods());
    }
}

/* Something took the mouse away: another window, or a system dialog. */
void bn_mouse_lost(void) {
    if (!held.from) return;
    BnView *press = held.press, *drag = held.drag, *edit = held.edit;
    if (edit) { BnPoint p = local(edit, last_x, last_y); bn_edit_mouse(edit, 2, p.x, p.y, 1); }
    let_go();
    if (drag) push_pointer(drag, 3, last_x, last_y, 1);
    if (press) set_active(press, FALSE);
}

BOOL bn_set_cursor(void) {
    static const WCHAR *const names[] = {
        [BN_CURSOR_DEFAULT] = IDC_ARROW, [BN_CURSOR_POINTER] = IDC_HAND, [BN_CURSOR_TEXT] = IDC_IBEAM, [BN_CURSOR_MOVE] = IDC_SIZEALL,
        [BN_CURSOR_GRAB] = IDC_SIZEALL, [BN_CURSOR_GRABBING] = IDC_SIZEALL, [BN_CURSOR_NOT_ALLOWED] = IDC_NO, [BN_CURSOR_WAIT] = IDC_WAIT,
        [BN_CURSOR_PROGRESS] = IDC_APPSTARTING, [BN_CURSOR_CROSSHAIR] = IDC_CROSS, [BN_CURSOR_HELP] = IDC_HELP, [BN_CURSOR_RESIZE_X] = IDC_SIZEWE,
        [BN_CURSOR_RESIZE_Y] = IDC_SIZENS, [BN_CURSOR_RESIZE_NWSE] = IDC_SIZENWSE, [BN_CURSOR_RESIZE_NESW] = IDC_SIZENESW,
        [BN_CURSOR_COL_RESIZE] = IDC_SIZEWE, [BN_CURSOR_ROW_RESIZE] = IDC_SIZENS, [BN_CURSOR_ZOOM_IN] = IDC_CROSS, [BN_CURSOR_ZOOM_OUT] = IDC_CROSS};
    uint8_t c = BN_CURSOR_AUTO;
    if (!held.bar && !bar_view) {
        for (const BnView *v = held.from ? held.from : over; v && v != bn_host.stage && !c; v = v->parent) {
            c = v->look.cursor;
            if (!c && (v->edit || (v->para && bn_para_selectable(v->para)))) c = BN_CURSOR_TEXT;
            if (!c && v->control) c = BN_CURSOR_DEFAULT;
        }
    }
    if (c == BN_CURSOR_NONE) SetCursor(NULL);
    else SetCursor(LoadCursorW(NULL, c < ARRAYSIZE(names) && names[c] ? names[c] : IDC_ARROW));
    return TRUE;
}

/* ---- wheel ---- */

static BOOL can_scroll(const BnView *v, double dx, double dy) {
    double rx, ry, x = v->gliding ? v->glide.x : v->at_x, y = v->gliding ? v->glide.y : v->at_y;
    bn_scroll_room(v, &rx, &ry);
    return (dx < 0 && x > 0) || (dx > 0 && x < rx) || (dy < 0 && y > 0) || (dy > 0 && y < ry);
}

void bn_wheel(float x, float y, double dx, double dy, BOOL precise) {
    static uint64_t latch;
    static LONG latched;
    BnView *hit = bn_pick(x, y), *to = NULL;
    uint32_t mods = bn_mods();
    UINT lines = 3;
    SystemParametersInfoW(SPI_GETWHEELSCROLLLINES, 0, &lines, 0);
    double sx = dx, sy = dy;
    if (mods & BN_SHIFT && dx == 0) { sx = dy; sy = 0; }
    /* A turn that began in one view stays with it, instead of going on in the next at its end. What
     * counts is when the wheel was turned: a slow app hears of it later. */
    LONG turned = GetMessageTime();
    BnView *held_by = latch && (DWORD)turned - (DWORD)latched < 300 ? bn_find(latch) : NULL;
    for (BnView *v = hit; v && v != bn_host.stage; v = v->parent) {
        if (v->wants & BN_WANTS_WHEEL) {
            push(BN_EV_WHEEL, v, dx, dy, precise, mods);
            return;
        }
        if (v->edit && bn_edit_wheel(v, sy * lines)) { latch = 0; return; }
        if (v->kind == BN_KIND_SCROLL && (v == held_by || can_scroll(v, sx, sy))) { to = v; break; }
    }
    if (!to) return;
    latch = to->id;
    latched = turned;
    BnRect f = bn_view_frame(to);
    double unit_x = lines * 16.0, unit_y = unit_x;
    if (lines == WHEEL_PAGESCROLL) { unit_x = f.w * 0.9; unit_y = f.h * 0.9; }
    double from_x = to->gliding ? to->glide.x : to->at_x, from_y = to->gliding ? to->glide.y : to->at_y;
    bn_scroll_to(to, from_x + sx * unit_x, from_y + sy * unit_y, precise ? 0 : 120);
}

/* ---- touch ---- */

static struct {
    enum { NO_TOUCH, WAITING, PANNING, AS_MOUSE, DONE, COASTING } state;
    float x, y, from_x, from_y;
    double since, at;
    double vx, vy; /* points per millisecond */
    uint64_t pan;
} finger;

enum { SLOP = 8, LONG_PRESS = 500 };

/* The scrolling view around `v` that can follow a finger. */
static BnView *pannable(BnView *v, double dx, double dy) {
    for (; v && v != bn_host.stage; v = v->parent) if (v->kind == BN_KIND_SCROLL && can_scroll(v, fabs(dx) > fabs(dy) ? dx : 0, fabs(dx) > fabs(dy) ? 0 : dy)) return v;
    return NULL;
}

static BOOL wants_finger(BnView *v) {
    for (; v && v != bn_host.stage && v->kind != BN_KIND_SCROLL; v = v->parent) if (v->wants & BN_WANTS_POINTER || v->edit || v->control) return TRUE;
    return FALSE;
}

void bn_touch(int phase, float x, float y) {
    double now = bn_now();
    if (phase == 0) {
        BnView *hit = bn_pick(x, y);
        memset(&finger, 0, sizeof finger);
        finger.x = finger.from_x = x;
        finger.y = finger.from_y = y;
        finger.since = finger.at = now;
        BOOL across;
        if (wants_finger(hit) || find_bar(hit, x, y, &across)) {
            finger.state = AS_MOUSE;
            bn_mouse_down(0, x, y);
            return;
        }
        finger.state = WAITING;
        bn_want_tick(); /* it may stay for a long press */
        return;
    }
    if (phase == 1) {
        if (finger.state == AS_MOUSE) { bn_mouse_move(x, y); return; }
        if (finger.state == WAITING && hypotf(x - finger.from_x, y - finger.from_y) >= SLOP) {
            BnView *hit = bn_pick(finger.from_x, finger.from_y), *pan = pannable(hit, finger.from_x - x, finger.from_y - y);
            if (pan) {
                finger.state = PANNING;
                finger.pan = pan->id;
                finger.x = x; /* what the slop took is not made up for */
                finger.y = y;
                finger.at = now;
            } else {
                finger.state = DONE;
            }
            return;
        }
        BnView *v = finger.state == PANNING ? bn_find(finger.pan) : NULL;
        if (!v) return;
        double dx = finger.x - x, dy = finger.y - y, dt = max(now - finger.at, 1);
        bn_scroll_to(v, v->at_x + dx, v->at_y + dy, 0);
        double k = min(dt / 40, 1);
        finger.vx += (dx / dt - finger.vx) * k;
        finger.vy += (dy / dt - finger.vy) * k;
        finger.x = x;
        finger.y = y;
        finger.at = now;
        return;
    }
    if (finger.state == AS_MOUSE) {
        if (phase == 2) bn_mouse_up(0, x, y); else bn_mouse_lost();
        bn_mouse_leave();
    } else if (finger.state == WAITING && phase == 2) {
        bn_mouse_down(0, finger.from_x, finger.from_y);
        bn_mouse_up(0, finger.from_x, finger.from_y);
        bn_mouse_leave();
    } else if (finger.state == PANNING && phase == 2 && now - finger.at < 60 && hypot(finger.vx, finger.vy) > 0.05 && !bn_host.still) {
        finger.state = COASTING;
        finger.at = now;
        bn_want_tick();
        return;
    }
    finger.state = NO_TOUCH;
}

BOOL bn_touch_step(double now) {
    if (finger.state == WAITING) {
        if (now - finger.since < LONG_PRESS) return TRUE;
        finger.state = DONE;
        bn_mouse_down(2, finger.from_x, finger.from_y);
        bn_mouse_leave();
        return FALSE;
    }
    if (finger.state != COASTING) return FALSE;
    BnView *v = bn_find(finger.pan);
    double dt = min(now - finger.at, 50), fade = exp(-dt / 325);
    finger.at = now;
    if (v) {
        double x = v->at_x, y = v->at_y;
        bn_scroll_to(v, x + finger.vx * dt, y + finger.vy * dt, 0);
        if (v->at_x == x && v->at_y == y) v = NULL; /* the end */
    }
    finger.vx *= fade;
    finger.vy *= fade;
    if (!v || hypot(finger.vx, finger.vy) < 0.02) finger.state = NO_TOUCH;
    return finger.state == COASTING;
}

/* ---- keys ---- */

static const char *key_name(UINT vk, LPARAM info, uint32_t *mods, char buf[8]) {
    static const struct { uint8_t vk; const char *name; } names[] = {
        {VK_RETURN, "Enter"}, {VK_TAB, "Tab"}, {VK_ESCAPE, "Escape"}, {VK_BACK, "Backspace"}, {VK_DELETE, "Delete"}, {VK_INSERT, "Insert"},
        {VK_UP, "ArrowUp"}, {VK_DOWN, "ArrowDown"}, {VK_LEFT, "ArrowLeft"}, {VK_RIGHT, "ArrowRight"}, {VK_HOME, "Home"}, {VK_END, "End"},
        {VK_PRIOR, "PageUp"}, {VK_NEXT, "PageDown"}, {VK_SHIFT, "Shift"}, {VK_LSHIFT, "Shift"}, {VK_RSHIFT, "Shift"}, {VK_CONTROL, "Control"},
        {VK_LCONTROL, "Control"}, {VK_RCONTROL, "Control"}, {VK_MENU, "Alt"}, {VK_LMENU, "Alt"}, {VK_RMENU, "Alt"}, {VK_LWIN, "Meta"},
        {VK_RWIN, "Meta"}, {VK_APPS, "ContextMenu"}, {VK_CAPITAL, "CapsLock"}, {VK_SNAPSHOT, "PrintScreen"}, {VK_PAUSE, "Pause"}, {VK_CANCEL, "Pause"}, {VK_SPACE, " "}};
    for (size_t i = 0; i < ARRAYSIZE(names); i++) if (names[i].vk == vk) return names[i].name;
    if (vk >= VK_F1 && vk <= VK_F24) { snprintf(buf, 8, "F%u", vk - VK_F1 + 1); return buf; }
    BYTE state[256];
    WCHAR w[8];
    if (!GetKeyboardState(state)) return NULL;
    HKL layout = GetKeyboardLayout(0);
    UINT scan = (UINT)(info >> 16) & 0xff;
    /* Bit 2 leaves a dead key that waits for its letter as it is. */
    int n = ToUnicodeEx(vk, scan, state, w, 8, 4, layout);
    if (n < 0) return NULL;
    BOOL typed = n > 0 && w[0] >= 0x20 && w[0] != 0x7f;
    if (typed && *mods & BN_CTRL && *mods & BN_ALT) *mods &= ~(uint32_t)(BN_CTRL | BN_ALT); /* AltGr */
    if (!typed) {
        /* Ctrl+A types a control character; the name is still "a". */
        state[VK_CONTROL] = state[VK_LCONTROL] = state[VK_RCONTROL] = state[VK_MENU] = state[VK_LMENU] = state[VK_RMENU] = 0;
        n = ToUnicodeEx(vk, scan, state, w, 8, 4, layout);
        if (n <= 0 || w[0] < 0x20 || w[0] == 0x7f) return NULL;
    }
    /* A letter that waits in a dead key comes first; the key itself is the last one. */
    int from = n > 1 && !IS_SURROGATE_PAIR(w[n - 2], w[n - 1]) ? n - 1 : max(n - 2, 0);
    n = WideCharToMultiByte(CP_UTF8, 0, w + from, n - from, buf, 7, NULL, NULL);
    buf[max(n, 0)] = 0;
    return n > 0 ? buf : NULL;
}

static size_t letters(const char *s) {
    size_t n = 0;
    for (; *s; s++) n += ((unsigned char)*s & 0xc0) != 0x80;
    return n;
}

BOOL bn_send_key(const char *name, uint32_t mods, BOOL down, BOOL repeat) {
    BnView *v = bn_host.focus;
    if (down && !mods && strcmp(name, "Escape") == 0 && top_overlay()) {
        push(BN_EV_DISMISS, top_overlay(), 0, 0, 0, 0);
        return TRUE;
    }
    BOOL press = strcmp(name, "Enter") == 0 || strcmp(name, " ") == 0;
    if (v && !v->edit && !v->control && v->wants & BN_WANTS_PRESS && bn_enabled(v) && !mods && press) {
        if (down && !repeat) push(BN_EV_PRESS, v, 1, 0, 0, 0);
        return TRUE;
    }
    if (down && v && v->wants & BN_WANTS_CONTEXT && (strcmp(name, "ContextMenu") == 0 || (strcmp(name, "F10") == 0 && mods == BN_SHIFT))) {
        push(BN_EV_CONTEXT, v, v->frame.w / 2, v->frame.h / 2, 0, 0);
        return TRUE;
    }
    BOOL types = !(mods & ~(uint32_t)BN_SHIFT) && letters(name) == 1;
    char text[32];
    snprintf(text, sizeof text, "%s\x1f%s", name, types ? name : "");
    BnEvent e = {.kind = BN_EV_KEY, .id = v ? v->id : 1, .a = down, .b = repeat, .mods = mods, .text = text};
    bn_push(e);
    return FALSE;
}

/* The characters that Windows made of a key which was used for something else. */
static void drop_chars(void) {
    MSG m;
    while (PeekMessageW(&m, NULL, WM_CHAR, WM_CHAR, PM_REMOVE)) {}
    while (PeekMessageW(&m, NULL, WM_SYSCHAR, WM_SYSCHAR, PM_REMOVE)) {}
}

BOOL bn_key(UINT msg, WPARAM key, LPARAM info) {
    UINT vk = (UINT)key;
    BOOL down = msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN, repeat = down && info & 0x40000000;
    if (vk == VK_PROCESSKEY || vk == VK_PACKET) return FALSE; /* an input method has it */
    uint32_t mods = bn_mods();
    char buf[8];
    const char *name = key_name(vk, info, &mods, buf);
    BnView *v = bn_host.focus;
    if (v && v->edit && down) {
        if (bn_edit_key(v, vk, mods)) { drop_chars(); return TRUE; }
        /* What the field gets to write comes as WM_CHAR. */
        if (name && letters(name) == 1 && !(mods & ~(uint32_t)BN_SHIFT) && !bn_edit_readonly(v)) return TRUE;
    }
    if (!name) return FALSE;
    /* Such a key often makes the app move the focus, which then has to be seen. */
    BOOL moves = vk >= VK_PRIOR && vk <= VK_DOWN; /* the pages, End, Home and the arrows */
    if (down && moves && !(mods & ~(uint32_t)BN_SHIFT) && !(v && v->edit)) show_focus(TRUE);
    if (v && v->control && bn_control_key(v, vk, mods, down, repeat)) {
        if (down) drop_chars();
        return FALSE;
    }
    if (down && !(v && v->edit) && text_key(vk, mods)) { drop_chars(); return TRUE; }
    BOOL used = bn_send_key(name, mods, down, repeat);
    if (down && !used && vk == VK_TAB && !(mods & (BN_CTRL | BN_ALT))) {
        move_focus(mods & BN_SHIFT);
        used = TRUE;
    }
    if (down) drop_chars();
    /* Windows still needs the keys that it uses itself, such as Alt+F4. */
    return used || (msg != WM_SYSKEYDOWN && msg != WM_SYSKEYUP);
}
