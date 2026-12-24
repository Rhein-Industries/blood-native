/* Ported from nsh crates/nsh-platform-windows/src/input.rs, keyboard.rs and scroll.rs (Apache-2.0,
 * Copyright 2026 Longbridge), changed.
 *
 * Pointer, wheel, touch, keys and the keyboard focus of the Win32 host. */
#include "win32_host.h"
#include <math.h>
#include <stdio.h>

/* What a button of the mouse, once down, does until it comes up. */
static struct {
    BnView *press, *drag, *edit, *control, *text, *bar, *linked;
    char *link;       /* the address that was pressed in `linked` */
    BnView *from;     /* what was pressed; nothing beside it is hovered meanwhile */
    BOOL across;      /* of the scroll bar */
    float grip;       /* where on the thumb it was taken */
    UINT32 anchor_from, anchor_to;
    int clicks;
} held;

static BnView *over;     /* the innermost view under the pointer */
static BnView *bar_view; /* the one whose scroll bar is under it, and which bar */
static int bar_across = -1;
static BnView *selected; /* the text with a selection */
static float last_x, last_y;
static BOOL inside, tracking;
static BnView *told;     /* the view that the app was last told has the focus */
static BnView *space;    /* the view that the space bar holds down */
/* Whether the last thing the user did was on the keyboard, and whether it was Tab. */
static BOOL by_key, by_tab;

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

static void set_active(BnView *v, BOOL on) {
    if (v->active == on) return;
    v->active = on;
    if (v->wants & BN_WANTS_ACTIVE) push(BN_EV_ACTIVE, v, on, 0, 0, 0);
}

static void drop_space(void) {
    BnView *v = space;
    space = NULL;
    if (v) set_active(v, FALSE);
}

/* A field always shows where one types. */
static BOOL shows_focus(const BnView *v) { return bn_host.focus_visible || v->edit; }

/* Tells the app where the focus is by now. While its own changes are carried out it only hears of the
 * end of them. */
void bn_focus_moved(void) {
    if (bn_host.applying) return;
    BnView *v = bn_host.focus, *old = told;
    if (v == old) return;
    told = v;
    drop_space();
    if (old && old->wants & BN_WANTS_FOCUS) push(BN_EV_FOCUS, old, 0, 0, 0, 0);
    if (v && v->wants & BN_WANTS_FOCUS) push(BN_EV_FOCUS, v, 1, shows_focus(v), 0, 0);
}

/* The keyboard itself comes and goes with the window, while the app's focus stays where it is. */
static void give_keys(BnView *v, BOOL on) {
    if (!v) return;
    if (v->edit) bn_edit_focus(v, on);
    if (v->control) bn_control_focus(v, on);
    bn_type_into(on ? v : NULL);
    if (on) bn_access_focus();
    bn_redraw(v);
}

/* Whether the focus is to be seen changes while it stays where it is, too: a ring goes with a click
 * and comes with an arrow key. */
static void show_focus(BOOL on) {
    if (bn_host.focus_visible == on) return;
    bn_host.focus_visible = on;
    BnView *v = bn_host.focus;
    if (!v) return;
    if (v->control && bn_host.has_keys) bn_control_focus(v, TRUE);
    if (v == told && v->wants & BN_WANTS_FOCUS && !v->edit) push(BN_EV_FOCUS, v, 1, on, 0, 0);
    bn_redraw(v);
}

/* The link that Tab went to. No view has the focus then. */
static struct { BnView *v; int n; } at_link;

BnView *bn_link_focus(int *n) {
    if (n) *n = at_link.n;
    return at_link.v;
}

static void leave_link(void) {
    BnView *v = at_link.v;
    at_link.v = NULL;
    at_link.n = 0;
    if (!v) return;
    bn_redraw(v);
    bn_access_focus();
}

static BOOL is_link(const BnView *v, int n) { return v->para && n > 0 && n <= bn_para_links(v->para, -1, NULL, NULL) && bn_enabled(v) && visible(v) && bn_is_reached(v); }

BOOL bn_focus_link(BnView *v, int n) {
    if (!is_link(v, n)) return FALSE;
    bn_focus(NULL, BN_BY_KEY);
    at_link.v = v;
    at_link.n = n;
    by_key = bn_host.focus_visible = TRUE;
    UINT32 from = 0, to = 0;
    BnBox in = bn_view_inside(v);
    bn_para_links(v->para, n, &from, &to);
    BnBox b = bn_para_box(v->para, in.right - in.left, from, to);
    b.left += in.left - 4; b.right += in.left + 4; b.top += in.top - 4; b.bottom += in.top + 4;
    bn_reveal_part(v, b);
    bn_redraw(v);
    bn_access_focus();
    return TRUE;
}

void bn_focus(BnView *v, int by) {
    if (v && !bn_can_focus(v)) return;
    leave_link();
    BnView *old = bn_host.focus;
    if (by != BN_BY_APP) by_key = by == BN_BY_KEY;
    if (old == v) { if (by != BN_BY_APP) show_focus(by_key); return; }
    bn_host.focus_visible = by_key;
    bn_host.focus = NULL;
    if (old) {
        old->focused = FALSE;
        if (bn_host.has_keys) give_keys(old, FALSE);
    }
    bn_host.focus = v;
    if (v) {
        v->focused = TRUE;
        if (bn_host.has_keys) give_keys(v, TRUE);
        /* Tab into a field selects what is in it, as everywhere on Windows. */
        if (v->edit && (by == BN_BY_KEY || (by == BN_BY_APP && by_tab))) bn_edit_select_all(v);
    }
    bn_focus_moved();
}

void bn_check_focus(void) {
    if (bn_host.focus && !bn_can_focus(bn_host.focus)) bn_focus(NULL, BN_BY_APP);
    if (at_link.v && !is_link(at_link.v, at_link.n)) leave_link();
}

void bn_window_focus(BOOL on) {
    if (on && GetFocus() != bn_host.window && !IsChild(bn_host.window, GetFocus())) {
        SetFocus(bn_host.window); /* comes back here */
        return;
    }
    if (bn_host.has_keys == on) return;
    bn_host.has_keys = on;
    if (!on) drop_space(); /* the key comes up in another window */
    give_keys(bn_host.focus, on);
}

/* ---- overlays ---- */

/* The topmost one, past notices that are nobody's to close. */
static BnView *top_overlay(void) {
    BnView *v = bn_host.stage ? bn_host.stage->last : NULL;
    while (v && v->layer > 0 && v->wants & BN_PASSIVE) v = v->prev;
    return v && v->layer > 0 ? v : NULL;
}

BnView *bn_modal(void) {
    for (BnView *v = bn_host.stage ? bn_host.stage->last : NULL; v && v->layer > 0; v = v->prev) if (v->wants & BN_MODAL) return v;
    return NULL;
}

/* The child of the stage that holds a view. */
static const BnView *root_of(const BnView *v) {
    while (v && v->parent && v->parent != bn_host.stage) v = v->parent;
    return v;
}

BOOL bn_is_reached(const BnView *v) {
    const BnView *at = bn_modal(), *in = root_of(v);
    if (!at) return TRUE;
    while (at && at != in) at = at->next;
    return at != NULL;
}

/* ---- links by keyboard ---- */

/* Where Tab goes: a view that takes the focus, or a link in a text. */
typedef struct { BnView *v; int link; } Stop;

/* As the core has it. */
static BOOL is_stop(const BnView *v) {
    const uint32_t both = BN_FOCUSABLE | BN_TAB_STOP;
    if (!(v->frame.w > 0 && v->frame.h > 0) || !bn_enabled(v) || !visible(v)) return FALSE;
    return v->control ? bn_control_takes_keys(v) : (v->wants & both) == both;
}

/* The next one from `from`, which may also be a view that is none, and past the end from the other end.
 * Without `from` it is the first one. `v` is NULL if there is none. */
static Stop next_stop(Stop from, BOOL back) {
    Stop *all = NULL, found = {NULL, 0};
    int n = 0, room = 0, at = -1;
    BnView *root = bn_modal();
    if (!root) root = bn_host.stage;
    for (BnView *v = root; v; v = bn_next_in_tree(v, root)) {
        int links = is_link(v, 1) ? bn_para_links(v->para, -1, NULL, NULL) : 0;
        if (n + links + 1 > room) {
            room = 2 * room + links + 64;
            all = realloc(all, (size_t)room * sizeof *all);
            if (!all) abort();
        }
        if (is_stop(v) || (v == from.v && !from.link)) { Stop s = {v, 0}; all[n++] = s; }
        for (int i = 1; i <= links; i++) { Stop s = {v, i}; all[n++] = s; }
    }
    for (int i = 0; i < n; i++) if (all[i].v == from.v && all[i].link == from.link) at = i;
    if (n) found = all[at < 0 ? (back ? n - 1 : 0) : (at + (back ? n - 1 : 1)) % n];
    free(all);
    return found;
}

/* The Tab that the app is busy with, and where the focus was. */
static struct { BOOL on, back; uint64_t from; } tab;

void bn_tab(int phase, const char *key, uint32_t mods) {
    if (phase == BN_TAB_TAKEN) {
        tab.on = strncmp(key, "Tab\x1f", 4) == 0 && !(mods & ~(uint32_t)BN_SHIFT);
        tab.back = (mods & BN_SHIFT) != 0;
        tab.from = bn_host.focus ? bn_host.focus->id : 0;
        return;
    }
    if (!tab.on) return;
    tab.on = FALSE;
    /* Without the focus on another view, an answer means that somebody had a use for the key. */
    BnView *to = bn_host.focus, *was = tab.from ? bn_find(tab.from) : NULL;
    if (phase == BN_TAB_ANSWERED && !bn_focus_given) return;
    /* Without an answer nobody had one, unless it was typed into a text that looks the same with it. */
    if (phase == BN_TAB_OVER && was && was->wants & BN_WANTS_TEXT) return;
    if ((tab.from && !was) || at_link.v || (was && to && root_of(was) != root_of(to))) return;
    Stop next = {was, 0};
    if (was || !to) {
        next = next_stop(next, tab.back);
    } else {
        /* Nothing had the focus, so these are the links right before the view that has it now. */
        const Stop end = next_stop(next, !tab.back);
        for (Stop s = {to, 0}, before = s;; s = before) {
            before = next_stop(s, !tab.back);
            if (!before.link || (before.v == end.v && before.link == end.link)) break;
            next = before;
        }
    }
    if (next.v && next.link) bn_focus_link(next.v, next.link);
}

/* Tab and Enter while a link has the keys. */
static BOOL link_key(const char *name, uint32_t mods, BOOL repeat) {
    if (!at_link.v || mods & ~(uint32_t)BN_SHIFT) return FALSE;
    if (strcmp(name, "Enter") == 0) {
        if (!repeat) bn_press_link(at_link.v, bn_para_address(at_link.v->para, at_link.n));
        return TRUE;
    }
    if (strcmp(name, "Tab") != 0) return FALSE;
    Stop s = {at_link.v, at_link.n};
    s = next_stop(s, (mods & BN_SHIFT) != 0);
    if (s.link) return bn_focus_link(s.v, s.link);
    if (!s.v) return FALSE;
    bn_reveal(s.v);
    bn_focus(s.v, BN_BY_KEY);
    return TRUE;
}

/* Lets go of the mouse without a word. */
static void drop_held(void) {
    int clicks = held.clicks;
    free(held.link);
    memset(&held, 0, sizeof held);
    held.clicks = clicks;
    if (GetCapture() == bn_host.window) ReleaseCapture();
}

void bn_set_wants(BnView *v, uint32_t wants) {
    BOOL was = (v->wants & BN_DISABLED) != 0, off = (wants & BN_DISABLED) != 0;
    uint32_t hears = off ? 0 : wants;
    if ((v->wants ^ wants) & BN_MODAL) bn_access_changed();
    BOOL loads = v->picture && wants & ~v->wants & BN_WANTS_LOAD;
    v->wants = wants;
    if (loads) bn_tell_loaded(v);
    if (v == bn_host.focus && bn_host.has_keys && !v->edit && !v->control) bn_type_into(v);
    /* The core forgets these as well, so nobody waits for their end. */
    if (!(hears & BN_WANTS_HOVER)) v->hover_told = FALSE;
    if (!(hears & BN_WANTS_ACTIVE)) v->active = FALSE;
    if (was == off) return;
    for (BnView *c = v; c; c = bn_next_in_tree(c, v)) if (c->control) bn_control_enable(c);
    if (off && held.from && bn_within(held.from, v)) bn_mouse_lost();
    if (off && space && bn_within(space, v)) drop_space();
    bn_access_changed();
    bn_redraw(v);
}

void bn_forget(BnView *v) {
    if (bn_host.focus == v) {
        bn_host.focus = NULL;
        v->focused = FALSE;
        if (bn_host.has_keys) give_keys(v, FALSE);
    }
    if (told == v) told = NULL;
    if (at_link.v == v) leave_link();
    if (space == v) space = NULL;
    if (over == v) over = v->parent == bn_host.stage ? NULL : v->parent;
    if (selected == v) selected = NULL;
    if (bar_view == v) { bar_view = NULL; bar_across = -1; }
    if (held.from == v) drop_held(); /* all that is held belongs to this one view */
}

/* ---- text that is not in a field ---- */

static void select_none(void) {
    if (!selected) return;
    bn_para_select(selected->para, 0, 0);
    bn_redraw(selected);
    selected = NULL;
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
        bn_redraw(selected);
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
    if (v->hovered != on && v->control && !v->control->window) bn_redraw(v); /* a switch shows it */
    v->hovered = on;
    if (v->hover_told == on || !(v->wants & BN_WANTS_HOVER)) return;
    v->hover_told = on;
    push(BN_EV_HOVER, v, on, 0, 0, 0);
}

/* A place in the window, for the text of an event. What turns, moves or scrolls a view on the screen is in
 * it, which the app cannot know. */
typedef struct { char text[48]; } Place;
static Place place_of(float x, float y) {
    Place p;
    snprintf(p.text, sizeof p.text, "%.6g\x1f%.6g", (double)x, (double)y);
    return p;
}

static BOOL by_finger; /* the pointer events are those of a finger */

/* code: the phase in the low byte (0 down, 1 move, 2 up, 3 cancel, 4 hover), then the button. */
static void push_pointer(BnView *v, uint32_t phase, float x, float y, int clicks) {
    BnPoint p = local(v, x, y);
    Place at = place_of(x, y);
    BnEvent e = {.kind = BN_EV_POINTER, .id = v->id, .a = p.x, .b = p.y, .c = clicks, .mods = bn_mods(), .code = phase, .text = at.text};
    if (by_finger) { e.code |= BN_POINTS_TOUCH << 16; e.d = 1; }
    bn_push(e);
}

/* From the outside in, as the pointer came. */
static void enter(BnView *v) {
    if (!v || v == bn_host.stage) return;
    enter(v->parent);
    bn_set_hovered(v, TRUE);
}

/* Everything around what is under the pointer is hovered as well. */
static void set_over(BnView *now) {
    if (now == over) return;
    BnView *a = over, *b = now;
    while (a && b && a != b) { if (a->depth >= b->depth) a = a->parent; else b = b->parent; }
    for (BnView *v = over; v && v != bn_host.stage && !(b && v == a); v = v->parent) bn_set_hovered(v, FALSE);
    over = now;
    enter(now);
}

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
    if (bar_view) bn_redraw(bar_view);
    if (v) bn_redraw(v);
    bar_view = v;
    bar_across = which;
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
    bn_redraw(held.text);
}

static BnView *hover_target(void) {
    BnView *hit = inside ? bn_pick(last_x, last_y, FALSE) : NULL;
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
    /* One that came to want this below the pointer has yet to hear of it. */
    for (BnView *v = over; v && v != bn_host.stage; v = v->parent) if (v->wants & BN_WANTS_HOVER && !v->hover_told) { enter(over); break; }
    note_bar();
    if (held.bar) drag_bar(x, y);
    else if (held.text) select_to(x, y);
    else if (held.edit) { BnPoint p = local(held.edit, x, y); bn_edit_mouse(held.edit, 1, p.x, p.y, held.clicks); }
    else if (held.control) { BnPoint p = local(held.control, x, y); bn_control_mouse(held.control, 1, p.x, p.y); }
    else if (held.drag) push_pointer(held.drag, 1, x, y, 1);
    else if (!held.from) for (BnView *v = over; v && v != bn_host.stage; v = v->parent) if (v->wants & BN_WANTS_POINTER) push_pointer(v, 4, x, y, 1);
    /* Windows asks for the cursor before it tells of the move. */
    bn_set_cursor();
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

/* A press closes the overlays in front of what it lands on, and does nothing else then. Those are told
 * what was pressed: the core knows which overlays belong together. */
BOOL bn_dismiss(BnView *hit) {
    const BnView *in = hit ? root_of(hit) : NULL;
    /* A press on a notice is not one beside what is open. */
    if (in && in->layer > 0 && in->wants & BN_PASSIVE) return FALSE;
    BOOL any = FALSE;
    char on[24];
    snprintf(on, sizeof on, "%llu", hit ? (unsigned long long)hit->id : 0ull);
    for (BnView *v = bn_host.stage->last; v && v != in && v->layer > 0; v = v->prev) {
        if (v->wants & BN_PASSIVE) continue;
        BnEvent e = {.kind = BN_EV_DISMISS, .id = v->id, .a = 1, .text = on};
        bn_push(e);
        any |= !(v->wants & BN_PRESS_THROUGH);
    }
    return any;
}

void bn_by_pointer(void) {
    by_key = by_tab = FALSE;
    leave_link();
    show_focus(FALSE);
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

static const char *link_at(const BnView *v, BnPoint p) {
    if (!v->para) return NULL;
    BnBox in = bn_view_inside(v);
    return bn_para_link(v->para, p.x - in.left, p.y - in.top);
}

/* A text with links in it is pressed at those only. */
static BOOL can_press(const BnView *v) { return v->wants & BN_WANTS_PRESS && !v->edit && !v->control && !(v->para && bn_para_has_link(v->para, NULL)); }

BOOL bn_press(BnView *v) {
    if (!can_press(v) || !bn_enabled(v) || !bn_is_reached(v)) return FALSE;
    push(BN_EV_PRESS, v, 1, 0, 0, 0);
    return TRUE;
}

BOOL bn_press_link(BnView *v, const char *address) {
    if (!v->para || !bn_enabled(v) || !bn_is_reached(v) || !bn_para_has_link(v->para, address)) return FALSE;
    BnEvent e = {.kind = BN_EV_LINK, .id = v->id, .text = address};
    bn_push(e);
    return TRUE;
}

/* Lets the user move the window by this view, as by its title. */
static void move_window(float x, float y, int clicks) {
    HWND w = bn_host.window;
    if (bn_is_fullscreen()) return;
    POINT p = {(LONG)(x * bn_host.scale), (LONG)(y * bn_host.scale)};
    ClientToScreen(w, &p);
    ReleaseCapture();
    PostMessageW(w, clicks % 2 == 0 ? WM_NCLBUTTONDBLCLK : WM_NCLBUTTONDOWN, HTCAPTION, MAKELPARAM(p.x, p.y));
}

/* The sides of the window that a view sizes it by, or 0. */
static const struct { uint32_t edges; WPARAM hit; uint8_t cursor; } edges[] = {
    {BN_RESIZE_TOP, HTTOP, BN_CURSOR_RESIZE_Y}, {BN_RESIZE_BOTTOM, HTBOTTOM, BN_CURSOR_RESIZE_Y},
    {BN_RESIZE_LEFT, HTLEFT, BN_CURSOR_RESIZE_X}, {BN_RESIZE_RIGHT, HTRIGHT, BN_CURSOR_RESIZE_X},
    {BN_RESIZE_TOP | BN_RESIZE_LEFT, HTTOPLEFT, BN_CURSOR_RESIZE_NWSE}, {BN_RESIZE_BOTTOM | BN_RESIZE_RIGHT, HTBOTTOMRIGHT, BN_CURSOR_RESIZE_NWSE},
    {BN_RESIZE_TOP | BN_RESIZE_RIGHT, HTTOPRIGHT, BN_CURSOR_RESIZE_NESW}, {BN_RESIZE_BOTTOM | BN_RESIZE_LEFT, HTBOTTOMLEFT, BN_CURSOR_RESIZE_NESW}};
static int edge_of(const BnView *v) {
    for (size_t i = 0; i < ARRAYSIZE(edges); i++) if ((v->wants & BN_RESIZE_ANY) == edges[i].edges) return (int)i;
    return -1;
}

static void size_by(int edge, float x, float y) {
    HWND w = bn_host.window;
    if (bn_is_fullscreen() || IsZoomed(w)) return;
    POINT p = {(LONG)(x * bn_host.scale), (LONG)(y * bn_host.scale)};
    ClientToScreen(w, &p);
    ReleaseCapture();
    PostMessageW(w, WM_NCLBUTTONDOWN, edges[edge].hit, MAKELPARAM(p.x, p.y));
}

/* The menu of the window at a point, as a right click on its title opens it. */
static void window_menu(float x, float y) {
    HWND w = bn_host.window;
    HMENU m = GetSystemMenu(w, FALSE);
    BOOL large = IsZoomed(w), framed = (GetWindowLongPtrW(w, GWL_STYLE) & WS_CAPTION) != 0;
    if (!m) return;
    const struct { UINT id; BOOL on; } items[] = {{SC_RESTORE, large}, {SC_MOVE, !large && framed}, {SC_SIZE, !large && framed}, {SC_MINIMIZE, TRUE}, {SC_MAXIMIZE, !large && framed}, {SC_CLOSE, TRUE}};
    for (size_t i = 0; i < ARRAYSIZE(items); i++) EnableMenuItem(m, items[i].id, MF_BYCOMMAND | (items[i].on ? MF_ENABLED : MF_GRAYED));
    SetMenuDefaultItem(m, large ? SC_RESTORE : SC_MAXIMIZE, FALSE);
    POINT p = {(LONG)(x * bn_host.scale), (LONG)(y * bn_host.scale)};
    ClientToScreen(w, &p);
    UINT chosen = (UINT)TrackPopupMenuEx(m, TPM_RETURNCMD | TPM_RIGHTBUTTON, p.x, p.y, w, NULL);
    if (chosen && bn_host.window == w) PostMessageW(w, WM_SYSCOMMAND, chosen, MAKELPARAM(p.x, p.y));
}

/* A press on an empty place beside a field ends its editing, so that a list hears its keys again. What can be
 * pressed or dragged but does not take the focus leaves it on purpose, such as the choices below the
 * field or a button that acts on its text. */
static void leave_field(const BnView *hit) {
    const BnView *f = bn_host.focus, *own = f && f->edit ? root_of(f) : NULL, *in = hit ? root_of(hit) : NULL;
    if (!own || (in ? in != own : own->layer > 0)) return;
    const uint32_t uses = BN_WANTS_PRESS | BN_WANTS_POINTER | BN_FOCUSABLE | BN_WINDOW_DRAG | BN_RESIZE_ANY;
    for (const BnView *v = hit; v && v != bn_host.stage; v = v->parent) if (v->wants & uses || v->edit || v->control || (v->para && bn_para_selectable(v->para))) return;
    bn_focus(NULL, BN_BY_POINTER);
}

void bn_mouse_down(int button, float x, float y) {
    HWND w = bn_host.window;
    if (GetFocus() != w && !(bn_host.focus && bn_host.focus->control)) SetFocus(w);
    if (held.from) return; /* another button is down already */
    last_x = x;
    last_y = y;
    inside = TRUE;
    bn_by_pointer();
    bn_type_end();
    BnView *hit = bn_pick(x, y, TRUE);
    set_over(bn_pick(x, y, FALSE));
    int clicks = count_clicks(x, y, button);
    if (bn_dismiss(hit)) return;
    if (hit && !bn_enabled(hit)) return; /* and it is not meant for what is around it */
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
            if (v->wants & BN_WANTS_PRESS) return;
            if (v->wants & BN_WINDOW_DRAG) { window_menu(x, y); return; }
        }
        return;
    }
    if (button != 0) return;
    if (!hit) { select_none(); leave_field(NULL); return; }
    BOOL across = FALSE, focused = FALSE;
    BnView *bar = find_bar(hit, x, y, &across);
    if (bar) {
        select_none();
        start_bar(bar, across, x, y);
        if (held.bar) { held.from = bar; SetCapture(w); bn_redraw(bar); }
        return;
    }
    if (!(hit->para && hit == selected)) select_none();
    leave_field(hit);
    held.clicks = clicks;
    for (BnView *v = hit; v && v != bn_host.stage && !held.from; v = v->parent) {
        if (!focused && bn_can_focus(v)) {
            focused = TRUE;
            bn_focus(v, BN_BY_POINTER);
        }
        BnPoint p = local(v, x, y);
        const char *link = link_at(v, p);
        if (link) {
            /* It opens where the pointer is let go, if that is still on it. */
            held.from = held.linked = v;
            held.link = bn_alloc(strlen(link) + 1);
            strcpy(held.link, link);
        } else if (v->edit) {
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
            bn_redraw(v);
        } else if ((v->wants & BN_WINDOW_DRAG || edge_of(v) >= 0) && !(v->wants & (BN_WANTS_PRESS | BN_WANTS_POINTER))) {
            if (edge_of(v) >= 0) size_by(edge_of(v), x, y);
            else move_window(x, y, clicks);
            return;
        } else if (v->wants & BN_WANTS_POINTER || can_press(v)) {
            held.from = v;
            if (v->wants & BN_WANTS_POINTER) {
                held.drag = v;
                push_pointer(v, 0, x, y, clicks);
            }
            if (can_press(v)) {
                held.press = v;
                set_active(v, TRUE);
            }
        }
    }
    if (held.from) SetCapture(w);
}

/* Lets go of everything, so that losing the capture afterwards changes nothing. */
static void let_go(void) {
    if (held.bar) bn_redraw(held.bar);
    drop_held();
    set_over(hover_target());
    note_bar();
}

void bn_mouse_up(int button, float x, float y) {
    if (button != 0 || !held.from) return;
    last_x = x;
    last_y = y;
    BnView *press = held.press, *drag = held.drag;
    int clicks = held.clicks;
    if (held.linked) {
        BnPoint p = local(held.linked, x, y);
        const char *link = is_inside(held.linked, p) ? link_at(held.linked, p) : NULL;
        if (link && strcmp(link, held.link) == 0) bn_press_link(held.linked, link);
    }
    if (held.edit) { BnPoint p = local(held.edit, x, y); bn_edit_mouse(held.edit, 2, p.x, p.y, clicks); }
    if (held.control) { BnPoint p = local(held.control, x, y); bn_control_mouse(held.control, 2, p.x, p.y); }
    let_go();
    if (drag) push_pointer(drag, 2, x, y, 1);
    if (press) {
        set_active(press, FALSE);
        BnPoint p = local(press, x, y);
        if (can_press(press) && bn_enabled(press) && is_inside(press, p)) {
            Place at = place_of(x, y);
            BnEvent e = {.kind = BN_EV_PRESS, .id = press->id, .a = clicks, .b = p.x, .c = p.y, .mods = bn_mods(), .text = at.text};
            bn_push(e);
        }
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

/* Windows has no cursors for taking hold and for zooming: the hand offers to take something, and the
 * cross shows where a picture will grow or shrink. */
BOOL bn_set_cursor(void) {
    static const WCHAR *const names[] = {
        [BN_CURSOR_DEFAULT] = IDC_ARROW, [BN_CURSOR_POINTER] = IDC_HAND, [BN_CURSOR_TEXT] = IDC_IBEAM, [BN_CURSOR_MOVE] = IDC_SIZEALL,
        [BN_CURSOR_GRAB] = IDC_HAND, [BN_CURSOR_GRABBING] = IDC_SIZEALL, [BN_CURSOR_NOT_ALLOWED] = IDC_NO, [BN_CURSOR_WAIT] = IDC_WAIT,
        [BN_CURSOR_PROGRESS] = IDC_APPSTARTING, [BN_CURSOR_CROSSHAIR] = IDC_CROSS, [BN_CURSOR_HELP] = IDC_HELP, [BN_CURSOR_RESIZE_X] = IDC_SIZEWE,
        [BN_CURSOR_RESIZE_Y] = IDC_SIZENS, [BN_CURSOR_RESIZE_NWSE] = IDC_SIZENWSE, [BN_CURSOR_RESIZE_NESW] = IDC_SIZENESW,
        [BN_CURSOR_COL_RESIZE] = IDC_SIZEWE, [BN_CURSOR_ROW_RESIZE] = IDC_SIZENS, [BN_CURSOR_ZOOM_IN] = IDC_CROSS, [BN_CURSOR_ZOOM_OUT] = IDC_CROSS};
    uint8_t c = BN_CURSOR_AUTO;
    if (!held.bar && !bar_view) {
        for (const BnView *v = held.from ? held.from : over; v && v != bn_host.stage && !c; v = v->parent) {
            c = v->look.cursor;
            if (!c && edge_of(v) >= 0) c = edges[edge_of(v)].cursor;
            if (!c && link_at(v, local(v, last_x, last_y))) c = BN_CURSOR_POINTER;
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
    BnView *hit = bn_pick(x, y, FALSE), *to = NULL;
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
    for (; v && v != bn_host.stage && v->kind != BN_KIND_SCROLL; v = v->parent) if ((v->wants & BN_WANTS_POINTER && !v->shares) || v->edit || v->control) return TRUE;
    return FALSE;
}

/* The view around `v` whose drag begins with a finger that goes this way. */
static BnView *dragged(BnView *v, double dx, double dy) {
    uint8_t way = fabs(dx) > fabs(dy) ? (dx < 0 ? BN_WAY_LEFT : BN_WAY_RIGHT) : dy < 0 ? BN_WAY_UP : BN_WAY_DOWN;
    for (; v && v != bn_host.stage; v = v->parent) if (v->wants & BN_WANTS_POINTER && v->shares && v->ways & way) return v;
    return NULL;
}

void bn_touched(int phase, float x, float y) {
    double now = bn_now();
    if (phase == 0) {
        BnView *hit = bn_pick(x, y, FALSE);
        memset(&finger, 0, sizeof finger);
        by_finger = FALSE;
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
            BnView *hit = bn_pick(finger.from_x, finger.from_y, FALSE), *pan = pannable(hit, finger.from_x - x, finger.from_y - y);
            BnView *drag = held.from ? NULL : dragged(hit, x - finger.from_x, y - finger.from_y);
            if (drag) {
                finger.state = AS_MOUSE;
                by_finger = TRUE;
                held.from = held.drag = drag;
                push_pointer(drag, 0, finger.from_x, finger.from_y, 1);
                bn_mouse_move(x, y);
            } else if (pan) {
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
        by_finger = FALSE;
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
    if (w[from] >= 0x370 && *mods & (BN_CTRL | BN_ALT | BN_SUPER)) {
        /* On a Greek or Russian keyboard, Ctrl and the key with C on it is still Ctrl+C. */
        static const struct { uint8_t vk; char is; } marks[] = {{VK_OEM_1, ';'}, {VK_OEM_PLUS, '='}, {VK_OEM_COMMA, ','}, {VK_OEM_MINUS, '-'},
            {VK_OEM_PERIOD, '.'}, {VK_OEM_2, '/'}, {VK_OEM_3, '`'}, {VK_OEM_4, '['}, {VK_OEM_5, '\\'}, {VK_OEM_6, ']'}, {VK_OEM_7, '\''}};
        char is = (char)(vk >= '0' && vk <= '9' ? vk : vk >= 'A' && vk <= 'Z' ? vk - 'A' + 'a' : 0);
        for (size_t i = 0; i < ARRAYSIZE(marks); i++) if (marks[i].vk == vk) is = marks[i].is;
        if (is) { buf[0] = is; buf[1] = 0; return buf; }
    }
    n = WideCharToMultiByte(CP_UTF8, 0, w + from, n - from, buf, 7, NULL, NULL);
    buf[max(n, 0)] = 0;
    return n > 0 ? buf : NULL;
}

/* The place of a key on the keyboard, as the web names it, by the number the keyboard sends for it. */
static const char *place_name(UINT vk, LPARAM info) {
    static const char *const names[] = {
        [0x01] = "Escape", "Digit1", "Digit2", "Digit3", "Digit4", "Digit5", "Digit6", "Digit7", "Digit8", "Digit9", "Digit0", "Minus", "Equal", "Backspace",
        "Tab", "KeyQ", "KeyW", "KeyE", "KeyR", "KeyT", "KeyY", "KeyU", "KeyI", "KeyO", "KeyP", "BracketLeft", "BracketRight", "Enter",
        "ControlLeft", "KeyA", "KeyS", "KeyD", "KeyF", "KeyG", "KeyH", "KeyJ", "KeyK", "KeyL", "Semicolon", "Quote", "Backquote",
        "ShiftLeft", "Backslash", "KeyZ", "KeyX", "KeyC", "KeyV", "KeyB", "KeyN", "KeyM", "Comma", "Period", "Slash", "ShiftRight",
        "NumpadMultiply", "AltLeft", "Space", "CapsLock", "F1", "F2", "F3", "F4", "F5", "F6", "F7", "F8", "F9", "F10", "Pause", "ScrollLock",
        "Numpad7", "Numpad8", "Numpad9", "NumpadSubtract", "Numpad4", "Numpad5", "Numpad6", "NumpadAdd", "Numpad1", "Numpad2", "Numpad3", "Numpad0", "NumpadDecimal",
        "PrintScreen", [0x56] = "IntlBackslash", "F11", "F12", [0x64] = "F13", "F14", "F15", "F16", "F17", "F18", "F19", "F20", "F21", "F22", "F23",
        [0x70] = "KanaMode", [0x73] = "IntlRo", [0x76] = "F24", [0x79] = "Convert", [0x7b] = "NonConvert", [0x7d] = "IntlYen"};
    /* The keys that later keyboards added beside the old ones. */
    static const char *const added[] = {
        [0x1c] = "NumpadEnter", "ControlRight", [0x35] = "NumpadDivide", [0x37] = "PrintScreen", "AltRight", [0x45] = "NumLock", "Pause", "Home", "ArrowUp", "PageUp",
        [0x4b] = "ArrowLeft", [0x4d] = "ArrowRight", [0x4f] = "End", "ArrowDown", "PageDown", "Insert", "Delete", [0x5b] = "MetaLeft", "MetaRight", "ContextMenu"};
    UINT scan = (UINT)(info >> 16) & 0xff;
    /* Programs that press keys often leave it out. */
    if (!scan && vk) scan = MapVirtualKeyW(vk, MAPVK_VK_TO_VSC);
    const char *name = info & 0x1000000 ? (scan < ARRAYSIZE(added) ? added[scan] : NULL) : scan < ARRAYSIZE(names) ? names[scan] : NULL;
    return name ? name : "";
}

/* What a key types without modifiers, or nothing. */
static void base_text(UINT vk, LPARAM info, char buf[8]) {
    static const BYTE state[256] = {[VK_NUMLOCK] = 1};
    WCHAR w[8];
    int n = vk ? ToUnicodeEx(vk, (UINT)(info >> 16) & 0xff, state, w, 8, 4, GetKeyboardLayout(0)) : 0;
    n = n > 0 && w[0] >= 0x20 && w[0] != 0x7f ? WideCharToMultiByte(CP_UTF8, 0, w, min(n, 2), buf, 7, NULL, NULL) : 0;
    buf[max(n, 0)] = 0;
}

static size_t letters(const char *s) {
    size_t n = 0;
    for (; *s; s++) n += ((unsigned char)*s & 0xc0) != 0x80;
    return n;
}

static BOOL is_modifier(const char *name) {
    return strcmp(name, "Shift") == 0 || strcmp(name, "Control") == 0 || strcmp(name, "Alt") == 0 || strcmp(name, "Meta") == 0 || strcmp(name, "CapsLock") == 0;
}

static BOOL is_plain_tab(const char *name, uint32_t mods) { return strcmp(name, "Tab") == 0 && !(mods & ~(uint32_t)BN_SHIFT); }

static void note_key(const char *name, uint32_t mods) {
    if (is_modifier(name)) return;
    by_key = TRUE;
    by_tab = is_plain_tab(name, mods);
}

/* The menu key opens the menu of the nearest view that has one, at its lower corner. */
static BOOL open_context(void) {
    BnView *v = bn_host.focus;
    while (v && v != bn_host.stage && !(v->wants & BN_WANTS_CONTEXT)) v = v->parent;
    if (!v || v == bn_host.stage) return FALSE;
    push(BN_EV_CONTEXT, v, bn_host.rtl ? v->frame.w : 0, v->frame.h, 0, 0);
    return TRUE;
}

/* Sends a key to the app, or what it stands for. `vk` and `info` are as Windows has them, or 0. Returns
 * whether it stood for something. */
static BOOL send_key(UINT vk, LPARAM info, const char *name, uint32_t mods, BOOL down, BOOL repeat) {
    BnView *v = bn_host.focus;
    BOOL enter_key = strcmp(name, "Enter") == 0, space_key = strcmp(name, " ") == 0;
    if (!down && space_key && space) {
        BnView *was = space;
        space = NULL;
        set_active(was, FALSE);
        bn_press(was);
        return TRUE;
    }
    if (down && !mods && strcmp(name, "Escape") == 0 && top_overlay()) {
        push(BN_EV_DISMISS, top_overlay(), 0, 0, 0, 0);
        return TRUE;
    }
    if ((enter_key || space_key) && !(mods & ~(uint32_t)BN_SHIFT) && v && !v->edit && !v->control && v->wants & BN_WANTS_PRESS && !(v->wants & BN_WANTS_KEYS)) {
        if (!down || repeat) return TRUE;
        if (enter_key) { bn_press(v); return TRUE; }
        /* The space bar holds it down, like the pointer. */
        space = v;
        set_active(v, TRUE);
        return TRUE;
    }
    if (down && (strcmp(name, "ContextMenu") == 0 || (strcmp(name, "F10") == 0 && mods == BN_SHIFT)) && open_context()) return TRUE;
    BOOL types = !(mods & ~(uint32_t)BN_SHIFT) && letters(name) == 1;
    char text[64];
    char base[8];
    base_text(vk, info, base);
    snprintf(text, sizeof text, "%.12s\x1f%.12s\x1f%s\x1f%s", name, types ? name : "", place_name(vk, info), base);
    BnEvent e = {.kind = BN_EV_KEY, .id = v ? v->id : 1, .a = down, .b = repeat, .mods = mods, .text = text};
    bn_push(e);
    return FALSE;
}

void bn_type_key(const char *name, uint32_t mods) {
    note_key(name, mods);
    if (link_key(name, mods, FALSE)) return;
    send_key(0, 0, name, mods, TRUE, FALSE);
    send_key(0, 0, name, mods, FALSE, FALSE);
}

void bn_step(BnView *v, BOOL up) {
    BnEvent e = {.kind = BN_EV_KEY, .id = v->id, .a = 1, .text = up ? "ArrowUp\x1f" : "ArrowDown\x1f"};
    bn_push(e);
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
    static BYTE typed[256]; /* the keys that are down and came as text */
    if (typed[vk & 255] && !repeat) {
        /* Its end may have gone to another window. */
        typed[vk & 255] = FALSE;
        if (!down) return TRUE;
    }
    uint32_t mods = bn_mods();
    char buf[8];
    const char *name = key_name(vk, info, &mods, buf);
    BnView *v = bn_host.focus;
    if (name && down) {
        note_key(name, mods);
        /* A shortcut such as Ctrl+C says nothing about how the user gets around. */
        if (!is_modifier(name) && !(mods & ~(uint32_t)BN_SHIFT)) show_focus(TRUE);
    }
    if (down && name && strcmp(name, "F11") == 0 && !mods) {
        if (!repeat) bn_fullscreen(!bn_is_fullscreen());
        typed[vk & 255] = TRUE;
        return TRUE;
    }
    if (down && name && link_key(name, mods, repeat)) {
        typed[vk & 255] = TRUE;
        drop_chars();
        return TRUE;
    }
    if (v && v->edit && down) {
        if (bn_edit_key(v, vk, mods)) { drop_chars(); return TRUE; }
        /* What the field gets to write comes as WM_CHAR. */
        if (name && letters(name) == 1 && !(mods & ~(uint32_t)BN_SHIFT) && !bn_edit_readonly(v)) return TRUE;
    }
    if (!name) return FALSE;
    /* So does what is typed into a view that takes text. */
    if (down && bn_is_typing() && letters(name) == 1 && !(mods & ~(uint32_t)BN_SHIFT)) { typed[vk & 255] = TRUE; return TRUE; }
    if (v && v->control && bn_control_key(v, vk, mods, down, repeat)) {
        if (down) drop_chars();
        return FALSE;
    }
    if (down && !(v && v->edit) && text_key(vk, mods)) { drop_chars(); return TRUE; }
    BOOL used = send_key(vk, info, name, mods, down, repeat);
    if (down) drop_chars();
    /* Windows still needs the keys that it uses itself, such as Alt+F4. */
    return used || (msg != WM_SYSKEYDOWN && msg != WM_SYSKEYUP);
}
