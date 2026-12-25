/* Ported from nsh crates/nsh-platform-windows/src/input.rs and window.rs (Apache-2.0, Copyright 2026
 * Longbridge), changed.
 *
 * Fingers and pens. The views that ask for them are told of each one, from where it went down until it is lifted.
 * Until the core says that a finger belongs to a view, it can press what it is on, scroll it, zoom it or ask
 * for its menu, and what it does of that is found out here. */
#include "win32_host.h"
#include <math.h>

enum { FINGERS = 16, SLOP = 8, LONG_PRESS = 500, ACTIVE_LATE = 130 };

typedef enum {
    WAITS,   /* it went down, and may still press */
    SCROLLS, /* `pan` */
    ZOOMS,   /* `pan`, together with the finger `other` */
    SLIDES,  /* `hit`, a slider */
    AS_MOUSE,
    OWNED,   /* it belongs to `raw`, or to whom the core gave it */
    DONE
} State;

typedef struct {
    BOOL down;
    uint32_t pointer;
    State state;
    BnHow how;
    float x, y, from_x, from_y;
    double since, at;   /* when it went down, and was heard of last */
    double vx, vy;      /* points per millisecond */
    BnView *raw;        /* is told of it */
    BnView *hit, *press, *pan, *caught;
    uint8_t ways;       /* where it goes for somebody who waits for that */
    BOOL free, at_once; /* it may scroll, and without going far first */
    BOOL given;         /* the core gave it to somebody */
    BOOL stays;         /* it went where `raw` keeps it */
    BOOL active;        /* `press` looks pressed */
    int other;
} Finger;

static Finger fingers[FINGERS];

/* Two fingers that zoom a view: how far they were apart, and what of the content was between them. */
static struct { double span, zoom; BnPoint of; } pinch;

static int number(const Finger *f) { return (int)(f - fingers) + 1; }

static void tell(Finger *f, uint32_t phase) { if (f->raw) bn_push_pointer(f->raw, phase, f->x, f->y, 1, number(f), &f->how); }

static void set_active(Finger *f, BOOL on) {
    if (f->active == on || !f->press) return;
    f->active = on;
    bn_set_active(f->press, on);
}

/* It presses nothing any more. */
static void no_press(Finger *f) {
    set_active(f, FALSE);
    f->press = NULL;
}

/* ---- where a finger went down ---- */

static BOOL native(const BnView *v) { return v->edit || v->control; }

/* The menu that holding a finger on `hit` opens, unless something further in has another use for that. */
static BOOL has_menu(const BnView *hit) {
    for (const BnView *v = hit; v && v != bn_host.stage; v = v->parent) {
        if (v->long_ms > 0) return FALSE;
        if (v->wants & BN_WANTS_CONTEXT || v->edit) return TRUE;
    }
    return FALSE;
}

static BOOL in_scroller(const BnView *v) {
    for (; v && v != bn_host.stage; v = v->parent) if (v->kind == BN_KIND_SCROLL && (bn_scroll_gives(v, 1, 1) || bn_scroll_way(v, 1, 1) || bn_scroll_way(v, -1, -1))) return TRUE;
    return FALSE;
}

/* What is pressed at a point: something with its own use for that, a link, or a view. */
static BnView *pressed_at(BnView *hit, float x, float y) {
    for (BnView *v = hit; v && v != bn_host.stage; v = v->parent) {
        if (native(v) || bn_can_press(v) || bn_link_at(v, bn_local(v, x, y))) return v;
        if (v->wants & BN_WANTS_POINTER && !v->shares) return NULL;
    }
    return NULL;
}

static void slides(const Finger *f) {
    enum { THUMB = 8 };
    if (!f->hit || !f->hit->control) return;
    const BnControlBox *c = f->hit->control;
    float wide = max(bn_view_frame(f->hit).w - 2 * THUMB, 1), at = bn_local(f->hit, f->x, f->y).x - THUMB;
    bn_control_slide(f->hit, c->lo + (c->hi - c->lo) * (double)min(max(at / wide, 0), 1));
}

static void zoom_begins(Finger *f);

static void goes_down(Finger *f) {
    BOOL across;
    bn_hand(BN_HAND_TOUCH);
    bn_by_pointer();
    BnView *hit = bn_pick(f->x, f->y, TRUE);
    if (bn_dismiss(hit) || !hit || !bn_enabled(hit)) {
        f->state = DONE;
        if (!hit) { bn_select_none(); bn_leave_field(NULL); }
        return;
    }
    f->hit = hit;
    /* A slider goes along with the finger, and so does the thumb of a scroll bar. Where the window of a slider
     * shows, it has the finger itself. */
    if (hit->control && hit->control->kind == BN_SLIDER) {
        f->state = SLIDES;
        bn_focus(hit, BN_BY_POINTER);
        slides(f);
        return;
    }
    if (bn_bar_at(hit, f->x, f->y, &across)) {
        f->state = AS_MOUSE;
        bn_mouse_down(0, f->x, f->y);
        return;
    }
    for (BnView *v = hit; v && v != bn_host.stage; v = v->parent) if (v->kind == BN_KIND_SCROLL && bn_scroll_catch(v)) f->caught = v;
    f->raw = bn_hears_pointer(hit);
    f->press = f->caught ? NULL : pressed_at(hit, f->x, f->y);
    if (f->raw && !f->raw->shares) {
        /* It has all of its fingers for itself, but not those on something that scrolls inside of it. */
        for (const BnView *v = hit; v != f->raw; v = v->parent) if (v->kind == BN_KIND_SCROLL) { f->raw = NULL; break; }
        if (f->raw) f->state = OWNED;
    } else if (f->raw) {
        for (const BnView *v = f->raw; v && v != bn_host.stage; v = v->parent) if (v->wants & BN_WANTS_POINTER && v->shares) f->ways |= v->ways;
    }
    f->free = !f->ways;
    tell(f, BN_POINTER_DOWN);
    if (f->press && !native(f->press) && (f->state == OWNED || !in_scroller(hit))) set_active(f, TRUE);
    if (f->state == WAITS) zoom_begins(f);
    bn_want_tick(); /* it may stay for a long press */
}

/* ---- what it does then ---- */

/* The view around `v` that scrolls along with a finger that goes this way, or at least gives a little. */
static BnView *pannable(BnView *v, double dx, double dy) {
    if (fabs(dx) > fabs(dy)) dy = 0; else dx = 0;
    BnView *soft = NULL;
    for (; v && v != bn_host.stage; v = v->parent) {
        if (v->kind != BN_KIND_SCROLL) continue;
        if (bn_scroll_way(v, dx, dy)) return v;
        if (!soft && bn_scroll_gives(v, dx, dy)) soft = v;
    }
    return soft;
}

static BOOL is_taken(const BnView *pan) {
    for (int i = 0; i < FINGERS; i++) if (fingers[i].down && fingers[i].state == SCROLLS && fingers[i].pan == pan) return TRUE;
    return FALSE;
}

/* A field of several lines scrolls by itself. */
static BOOL scrolls_field(Finger *f, double dy) { return f->hit && f->hit->edit && bn_edit_wheel(f->hit, dy / 16, 1); }

static void begins_to_scroll(Finger *f, BnView *pan, double now) {
    no_press(f);
    f->state = SCROLLS;
    f->pan = pan;
    f->caught = NULL;
    f->at = now;
    f->vx = f->vy = 0;
    if (pan) bn_scroll_pull(pan, 0, 0, 0, 0);
}

static uint8_t way_of(float dx, float dy) { return fabsf(dx) > fabsf(dy) ? (dx < 0 ? BN_WAY_LEFT : BN_WAY_RIGHT) : dy < 0 ? BN_WAY_UP : BN_WAY_DOWN; }

/* A view that has its fingers for itself may leave those that go one way to what scrolls around it. */
static void may_leave(Finger *f, double now) {
    float dx = f->x - f->from_x, dy = f->y - f->from_y;
    if (f->given || f->stays || !f->raw || hypotf(dx, dy) < SLOP) return;
    BnView *pan = f->raw->leaves & way_of(dx, dy) ? pannable(f->raw->parent, -dx, -dy) : NULL;
    if (!pan || is_taken(pan)) { f->stays = TRUE; return; }
    tell(f, BN_POINTER_CANCEL);
    f->raw = NULL;
    begins_to_scroll(f, pan, now);
}

static void waits(Finger *f, float was_x, float was_y, double now) {
    float dx = f->x - f->from_x, dy = f->y - f->from_y;
    if (!f->at_once && hypotf(dx, dy) < SLOP) return;
    if (f->at_once) { dx = f->x - was_x; dy = f->y - was_y; }
    if (dx == 0 && dy == 0) return;
    uint8_t way = way_of(dx, dy);
    /* Whose it is will be known soon. */
    if (!f->free && f->ways & way) return;
    if (way & (BN_WAY_UP | BN_WAY_DOWN) && scrolls_field(f, -dy)) { begins_to_scroll(f, NULL, now); return; }
    BnView *pan = pannable(f->hit, -dx, -dy);
    if (pan && is_taken(pan)) { no_press(f); f->state = DONE; return; }
    if (pan) { begins_to_scroll(f, pan, now); return; }
    if (f->hit && f->hit->edit && f->press == f->hit) {
        /* Nothing scrolls, so it selects. */
        f->state = AS_MOUSE;
        f->press = NULL;
        bn_mouse_down(0, f->from_x, f->from_y);
        bn_mouse_move(f->x, f->y);
    }
}

static void scrolls(Finger *f, float was_x, float was_y, double now) {
    double dx = was_x - f->x, dy = was_y - f->y, dt = max(now - f->at, 1), k = min(dt / 40, 1);
    if (!f->pan) { scrolls_field(f, dy); return; }
    f->vx += (dx / dt - f->vx) * k;
    f->vy += (dy / dt - f->vy) * k;
    bn_scroll_pull(f->pan, dx, dy, f->vx, f->vy);
}

/* ---- two fingers ---- */

static BnView *zoomable(BnView *v) {
    /* What asks for pinches further in gets them. */
    for (; v && v != bn_host.stage && !(v->wants & BN_WANTS_PINCH); v = v->parent) if (bn_zooms(v)) return v;
    return NULL;
}

static BnPoint between(const Finger *a, const Finger *b, const BnView *v) { return bn_local(v, (a->x + b->x) / 2, (a->y + b->y) / 2); }
static double span(const Finger *a, const Finger *b) { return max(hypot((double)a->x - b->x, (double)a->y - b->y), 1); }

/* The place in the view does not depend on how that shows its content. */
static void zoom_begins(Finger *f) {
    BnView *v = zoomable(f->hit);
    if (!v) return;
    for (int i = 0; i < FINGERS; i++) {
        Finger *o = &fingers[i];
        if (!o->down || o == f || (o->state != WAITS && o->state != SCROLLS) || !o->hit || zoomable(o->hit) != v) continue;
        no_press(f);
        no_press(o);
        f->state = o->state = ZOOMS;
        f->pan = o->pan = v;
        f->caught = o->caught = NULL;
        f->other = i;
        o->other = (int)(f - fingers);
        pinch.span = span(f, o);
        pinch.zoom = v->zoom;
        pinch.of = bn_content_at(v, between(f, o, v));
        bn_scroll_pull(v, 0, 0, 0, 0);
        return;
    }
}

static void zooms(const Finger *f) {
    const Finger *o = &fingers[f->other];
    bn_zoom(f->pan, pinch.zoom * span(f, o) / pinch.span, pinch.of, between(f, o, f->pan));
}

/* The one that is left goes on scrolling. */
static void zoom_ends(Finger *f, double now) {
    Finger *o = &fingers[f->other];
    BnView *v = f->pan;
    f->state = DONE;
    f->pan = NULL;
    if (o->down && o->state == ZOOMS) begins_to_scroll(o, v, now);
}

/* ---- the end ---- */

static void taps(Finger *f) {
    BnView *press = f->press, *hit = f->hit;
    if (!hit || f->caught) return;
    BOOL here = press && bn_view_holds(press, bn_local(press, f->x, f->y));
    if (press ? !here : hypotf(f->x - f->from_x, f->y - f->from_y) >= SLOP) return;
    bn_type_end();
    if (!(hit->para && press == hit)) bn_select_none();
    bn_leave_field(hit);
    BOOL focused = FALSE;
    for (BnView *v = hit; v && v != bn_host.stage && !focused; v = v->parent) {
        if (bn_can_focus(v)) { focused = TRUE; bn_focus(v, BN_BY_POINTER); }
        if (v == press) break;
    }
    int clicks = bn_count_clicks(f->x, f->y, 0);
    if (!press) return;
    BnPoint p = bn_local(press, f->x, f->y);
    const char *link = bn_link_at(press, p);
    if (press->edit) { bn_edit_mouse(press, 0, p.x, p.y, clicks); bn_edit_mouse(press, 2, p.x, p.y, clicks); }
    else if (press->control) bn_control_press(press);
    else if (link) bn_press_link(press, link);
    else bn_press_at(press, f->x, f->y, clicks, number(f));
}

static void goes_up(Finger *f, int phase) {
    State was = f->state;
    double now = bn_message_time();
    BOOL taps_it = !f->given && (was == WAITS || was == OWNED);
    if (was == ZOOMS) zoom_ends(f, now);
    /* A short tap is seen, too. */
    if (phase == 2 && was == WAITS && f->press && !native(f->press) && bn_view_holds(f->press, bn_local(f->press, f->x, f->y))) set_active(f, TRUE);
    tell(f, phase == 2 ? BN_POINTER_UP : BN_POINTER_CANCEL);
    if (was == AS_MOUSE) {
        if (phase == 2) bn_mouse_up(0, f->x, f->y); else bn_mouse_lost();
        bn_mouse_leave();
    }
    BnView *press = f->press;
    BOOL looked = f->active;
    f->active = FALSE;
    if (press && looked) bn_set_active(press, FALSE);
    if (was == SCROLLS && f->pan) {
        BOOL rests = phase == 3 || now - f->at > 60;
        bn_scroll_let_go(f->pan, rests ? 0 : f->vx, rests ? 0 : f->vy);
    }
    if (f->caught) bn_scroll_let_go(f->caught, 0, 0);
    if (phase == 2 && taps_it) taps(f);
    memset(f, 0, sizeof *f);
}

void bn_finger(uint32_t pointer, int phase, float x, float y, const BnHow *how) {
    static const BnHow plain = {BN_POINTS_TOUCH, 0.5f, 0, 0};
    double now = bn_message_time();
    Finger *f = NULL;
    for (int i = 0; i < FINGERS && !f; i++) if (fingers[i].down && fingers[i].pointer == pointer) f = &fingers[i];
    if (phase == 0) {
        if (f) goes_up(f, 3); /* its end was lost */
        f = NULL;
        for (int i = 0; i < FINGERS && !f; i++) if (!fingers[i].down) f = &fingers[i];
        if (!f) return;
        memset(f, 0, sizeof *f);
        f->down = TRUE;
        f->pointer = pointer;
        f->how = how ? *how : plain;
        f->x = f->from_x = x;
        f->y = f->from_y = y;
        f->since = f->at = now;
        goes_down(f);
        return;
    }
    if (!f) return;
    if (how) f->how = *how;
    if (phase != 1) {
        /* Nothing says where a finger was that the system took away. */
        if (phase == 2) { f->x = x; f->y = y; }
        goes_up(f, phase);
        return;
    }
    float was_x = f->x, was_y = f->y;
    f->x = x;
    f->y = y;
    if (f->state == AS_MOUSE) { bn_mouse_move(x, y); return; }
    if (f->state == SLIDES) { slides(f); return; }
    tell(f, BN_POINTER_MOVE);
    if (x == was_x && y == was_y) return;
    if (f->state == WAITS) waits(f, was_x, was_y, now);
    else if (f->state == SCROLLS) scrolls(f, was_x, was_y, now);
    else if (f->state == ZOOMS) zooms(f);
    else if (f->state == OWNED) may_leave(f, now);
    f->at = now;
}

BOOL bn_touch_step(double now) {
    BOOL more = FALSE;
    for (int i = 0; i < FINGERS; i++) {
        Finger *f = &fingers[i];
        if (!f->down || f->state != WAITS) continue;
        if (f->press && !f->active && !native(f->press) && now - f->since >= ACTIVE_LATE && hypotf(f->x - f->from_x, f->y - f->from_y) < SLOP) set_active(f, TRUE);
        more |= f->press && !f->active;
        if (f->caught || f->at_once || !has_menu(f->hit) || hypotf(f->x - f->from_x, f->y - f->from_y) >= SLOP) continue;
        if (now - f->since < LONG_PRESS) { more = TRUE; continue; }
        no_press(f);
        f->state = DONE;
        bn_open_menu(f->hit, f->from_x, f->from_y);
    }
    return more;
}

void bn_finger_given(uint32_t id, uint64_t to) {
    if (id == 0) { if (to) bn_mouse_given(to); return; }
    Finger *f = id <= FINGERS ? &fingers[id - 1] : NULL;
    if (!f || !f->down) return;
    if (!to) {
        f->free = TRUE;
        if (f->state != OWNED || !f->given) return;
        /* From where it is by now. */
        f->state = WAITS;
        f->at_once = TRUE;
        f->from_x = f->x;
        f->from_y = f->y;
        return;
    }
    if (f->state == AS_MOUSE) return;
    if (f->state == ZOOMS) zoom_ends(f, bn_now());
    if (f->state == SCROLLS && f->pan) bn_scroll_let_go(f->pan, 0, 0);
    if (f->caught) bn_scroll_let_go(f->caught, 0, 0);
    no_press(f);
    f->pan = f->caught = NULL;
    f->state = OWNED;
    f->given = TRUE;
}

void bn_touch_forget(BnView *v) {
    for (int i = 0; i < FINGERS; i++) {
        Finger *f = &fingers[i];
        if (!f->down) continue;
        if (f->raw == v) f->raw = bn_goes_on(v);
        if (f->press == v) { f->press = NULL; f->active = FALSE; }
        if (f->caught == v) f->caught = NULL;
        if (f->hit == v) { f->hit = v->parent == bn_host.stage ? NULL : v->parent; if (f->state == SLIDES) f->state = DONE; }
        if (f->pan != v) continue;
        f->pan = NULL;
        f->state = DONE;
    }
}

/* ---- the messages ---- */

/* A press on the title or an edge that the app draws is the system's, which knows only the mouse there. */
static BOOL for_system(float x, float y) {
    for (const BnView *v = bn_pick(x, y, TRUE); v && v != bn_host.stage; v = v->parent) {
        if (v->wants & (BN_WANTS_PRESS | BN_WANTS_POINTER) || native(v)) return FALSE;
        if (v->wants & (BN_WINDOW_DRAG | BN_RESIZE_ANY)) return TRUE;
    }
    return FALSE;
}

BOOL bn_pointer_message(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    static UINT32 left; /* the one that is left to the system */
    static BOOL pen_menu;
    UINT32 id = LOWORD(wp);
    POINTER_INPUT_TYPE type = PT_POINTER;
    /* Windows turns what is not used here into messages of a mouse. */
    if (!GetPointerType(id, &type) || (type != PT_TOUCH && type != PT_PEN)) return FALSE;
    BnHow how = {BN_POINTS_TOUCH, 0.5f, 0, 0};
    BOOL barrel = FALSE, touches = TRUE;
    POINTER_PEN_INFO pen;
    POINTER_TOUCH_INFO touch;
    memset(&pen, 0, sizeof pen);
    memset(&touch, 0, sizeof touch);
    if (type == PT_PEN) {
        how.points = BN_POINTS_PEN;
        if (GetPointerPenInfo(id, &pen)) {
            if (pen.penFlags & (PEN_FLAG_ERASER | PEN_FLAG_INVERTED)) how.points = BN_POINTS_ERASER;
            if (pen.penMask & PEN_MASK_PRESSURE) how.pressure = (float)min(pen.pressure, 1024) / 1024;
            if (pen.penMask & PEN_MASK_TILT_X) how.right = (float)pen.tiltX;
            if (pen.penMask & PEN_MASK_TILT_Y) how.down = (float)pen.tiltY;
            barrel = (pen.penFlags & PEN_FLAG_BARREL) != 0;
            touches = (pen.pointerInfo.pointerFlags & POINTER_FLAG_INCONTACT) != 0;
        }
    } else if (GetPointerTouchInfo(id, &touch) && touch.touchMask & TOUCH_MASK_PRESSURE) {
        how.pressure = (float)min(touch.pressure, 1024) / 1024;
    }
    POINT p = {(short)LOWORD(lp), (short)HIWORD(lp)};
    ScreenToClient(w, &p);
    float x = (float)p.x / bn_host.scale, y = (float)p.y / bn_host.scale;
    if (msg == WM_POINTERDOWN) left = for_system(x, y) ? id : 0;
    if (left && left == id) return FALSE;
    if (msg == WM_POINTERDOWN && barrel) {
        /* The button at the side of a pen is the second one of a mouse. */
        pen_menu = TRUE;
        bn_mouse_down(2, x, y);
        return TRUE;
    }
    if (pen_menu && (msg == WM_POINTERUP || msg == WM_POINTERCAPTURECHANGED)) {
        pen_menu = FALSE;
        bn_mouse_up(2, x, y);
        return TRUE;
    }
    if (pen_menu) return TRUE;
    if (msg == WM_POINTERUPDATE && !touches) { bn_pen_over(x, y, &how); return TRUE; }
    if (msg == WM_POINTERDOWN && type == PT_PEN) bn_mouse_leave();
    bn_finger(id, msg == WM_POINTERDOWN ? 0 : msg == WM_POINTERUPDATE ? 1 : msg == WM_POINTERUP ? 2 : 3, x, y, &how);
    return TRUE;
}
