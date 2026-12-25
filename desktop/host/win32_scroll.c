/* Ported from nsh crates/nsh-core/src/scroll.rs and crates/nsh-platform-windows/src/scroll.rs (Apache-2.0,
 * Copyright 2026 Longbridge), changed.
 *
 * How views of the Win32 host scroll and zoom: by a finger that can pull them past their edges, by the
 * wheel, and because the app wants it; and the views that are held in sight meanwhile. An offset counts
 * in points as they are shown, from the corner of the view. */
#include "win32_host.h"
#include <math.h>

/* Slower than this, in points per millisecond, nothing runs on, and what runs stops. */
#define LEAST_FLING 0.05
#define FLING_ENDS 0.02
/* What is past an edge comes back within a few times this, in milliseconds. */
#define BACK 100.0
/* A wheel that has not turned for so long is at rest. */
#define WHEEL_RESTS 150.0

void bn_scroll_set(BnView *v, BnIn *in) {
    BnScroll s = bn_scroll(in);
    if (in->bad) {
        /* Only the first three were sent. */
        BnIn again = {v->content, v->content + v->content_len, 0};
        memset(&s, 0, sizeof s);
        s.x = bn_u8(&again); s.y = bn_u8(&again); s.bars = bn_u8(&again);
        s.by_user = 1;
    }
    if (!(s.zoom_min > 0.01f)) s.zoom_min = in->bad ? 1 : 0.01f;
    if (!(s.zoom_max >= s.zoom_min)) s.zoom_max = s.zoom_min;
    v->how = s;
    /* One that the user can no longer zoom goes back to where nobody could get it from. */
    if (v->zoom < s.zoom_min || v->zoom > s.zoom_max) {
        BnPoint corner = {0, 0};
        bn_zoom(v, v->zoom, bn_content_at(v, corner), corner);
    }
}

/* ---- where it is ---- */

void bn_scroll_room(const BnView *v, double *x, double *y) {
    BnRect f = bn_view_frame(v);
    const BnSides *b = &v->look.border;
    /* Content that is larger than itself can be moved both ways. */
    *x = v->how.x || v->zoom > 1 ? max(((double)v->extent_w - b->left) * v->zoom - (f.w - b->left - b->right), 0) : 0;
    *y = v->how.y || v->zoom > 1 ? max(((double)v->extent_h - b->top) * v->zoom - (f.h - b->top - b->bottom), 0) : 0;
    /* Less than a pixel is the rounding of the frames. */
    if (*x < 0.5) *x = 0;
    if (*y < 0.5) *y = 0;
}

/* Tells how it is moved: when that changes, and each step while it is past an edge. */
static void say(BnView *v, uint8_t phase) {
    BnMotion *m = &v->move;
    if (phase == BN_SCROLL_REST) m->speed_x = m->speed_y = 0;
    BOOL news = phase != m->told || (phase != BN_SCROLL_REST && (v->past_x != m->told_x || v->past_y != m->told_y));
    m->phase = phase;
    if (!(v->wants & BN_WANTS_SCROLL_STATE)) { m->told = BN_SCROLL_REST; return; }
    if (!news) return;
    m->told = phase;
    m->told_x = v->past_x;
    m->told_y = v->past_y;
    BnEvent e = {.kind = BN_EV_SCROLLING, .id = v->id, .code = phase, .a = v->past_x, .b = v->past_y, .c = m->speed_x, .d = m->speed_y};
    bn_push(e);
}

static void put(BnView *v, double x, double y) {
    double rx, ry;
    bn_scroll_room(v, &rx, &ry);
    x = min(max(x, 0), rx);
    y = min(max(y, 0), ry);
    if (x == v->at_x && y == v->at_y) return;
    v->at_x = x;
    v->at_y = y;
    bn_redraw(v);
    if (v->wants & BN_WANTS_SCROLL) {
        BnEvent e = {.kind = BN_EV_SCROLL, .id = v->id, .a = x, .b = y};
        bn_push(e);
    }
}

static void put_past(BnView *v, double x, double y) {
    if (x == v->past_x && y == v->past_y) return;
    v->past_x = x;
    v->past_y = y;
    bn_redraw(v);
}

double bn_scroll_goal(const BnView *v, BOOL across) {
    if (v->move.gliding) return across ? v->move.glide.x : v->move.glide.y;
    return across ? v->at_x : v->at_y;
}

BOOL bn_scroll_way(const BnView *v, double dx, double dy) {
    double rx, ry, x = bn_scroll_goal(v, TRUE), y = bn_scroll_goal(v, FALSE);
    if (!v->how.by_user) return FALSE;
    bn_scroll_room(v, &rx, &ry);
    return (dx < 0 && x > 0) || (dx > 0 && x < rx) || (dy < 0 && y > 0) || (dy > 0 && y < ry);
}

static BOOL gives(const BnView *v, BOOL across) {
    double rx, ry;
    bn_scroll_room(v, &rx, &ry);
    if (v->how.bounce == 2 || !v->how.by_user) return FALSE;
    return (across ? rx : ry) > 0 || (v->how.bounce == 1 && (across ? v->how.x : v->how.y));
}
BOOL bn_scroll_gives(const BnView *v, double dx, double dy) { return (dx != 0 && gives(v, TRUE)) || (dy != 0 && gives(v, FALSE)); }

/* ---- past the edges ---- */

/* How far content comes that a finger has moved `over` points past an edge of a page `page` long, and back. */
static double rubber(double over, double page) { page = max(page, 1); return (1 - 1 / (over * 0.55 / page + 1)) * page; }
static double unrubber(double past, double page) { page = max(page, 1); return (1 / (1 - min(past / page, 0.99)) - 1) * page / 0.55; }

static double page_of(const BnView *v, BOOL across) {
    BnRect f = bn_view_frame(v);
    const BnSides *b = &v->look.border;
    return across ? f.w - b->left - b->right : f.h - b->top - b->bottom;
}

/* One direction of a move by `d`: where it ends within the room, and how far past that. */
static void pull(const BnView *v, BOOL across, double d, double *at, double *past) {
    double rx, ry, page = page_of(v, across), was = across ? v->past_x : v->past_y;
    bn_scroll_room(v, &rx, &ry);
    double room = across ? rx : ry, raw = (across ? v->at_x : v->at_y) + (was < 0 ? -unrubber(-was, page) : unrubber(was, page)) + d;
    *at = min(max(raw, 0), room);
    double over = raw - *at;
    *past = !gives(v, across) ? 0 : over < 0 ? -rubber(-over, page) : rubber(over, page);
}

static void stop(BnView *v) {
    BnMotion *m = &v->move;
    m->gliding = m->flinging = m->back[0] = m->back[1] = FALSE;
    m->rests_at = 0;
}

void bn_scroll_pull(BnView *v, double dx, double dy, double vx, double vy) {
    double x, y, px, py;
    stop(v);
    pull(v, TRUE, dx, &x, &px);
    pull(v, FALSE, dy, &y, &py);
    put_past(v, px, py);
    put(v, x, y);
    v->move.speed_x = vx * 1000;
    v->move.speed_y = vy * 1000;
    say(v, BN_SCROLL_DRAG);
}

/* Comes back from past an edge, on a spring that does not swing. */
static void come_back(BnView *v, int k, double speed, double now) {
    BnMotion *m = &v->move;
    m->back[k] = TRUE;
    m->back_from[k] = k ? v->past_y : v->past_x;
    m->back_v[k] = speed;
    m->back_since[k] = now;
}

void bn_scroll_let_go(BnView *v, double vx, double vy) {
    BnMotion *m = &v->move;
    double now = bn_now();
    stop(v);
    if (bn_host.still) {
        put_past(v, 0, 0);
        say(v, BN_SCROLL_REST);
        return;
    }
    if (v->past_x != 0) { come_back(v, 0, vx, now); vx = 0; }
    if (v->past_y != 0) { come_back(v, 1, vy, now); vy = 0; }
    if (hypot(vx, vy) > LEAST_FLING && bn_scroll_way(v, vx, vy)) {
        m->flinging = TRUE;
        m->vx = vx;
        m->vy = vy;
        m->last = now;
    }
    if (bn_scroll_moves(v)) bn_want_tick();
    say(v, bn_scroll_moves(v) ? BN_SCROLL_GLIDE : BN_SCROLL_REST);
}

BOOL bn_scroll_catch(BnView *v) {
    BOOL ran = v->move.flinging;
    if (!ran && !v->move.back[0] && !v->move.back[1]) return FALSE;
    stop(v);
    if (v->past_x == 0 && v->past_y == 0) say(v, BN_SCROLL_REST);
    return ran;
}

/* ---- with time ---- */

BOOL bn_scroll_moves(const BnView *v) { return v->move.gliding || v->move.flinging || v->move.back[0] || v->move.back[1] || v->move.rests_at > 0; }

static void show_zoom(BnView *v, float zoom) {
    if (zoom == v->zoom) return;
    v->zoom = zoom;
    bn_redraw(v);
    BnEvent e = {.kind = BN_EV_ZOOMED, .id = v->id, .a = zoom};
    bn_push(e);
}

/* The way of a fling along one direction, up to an edge, where what is left of it goes past that. */
static double run(BnView *v, int k, double by, double *speed, double now) {
    double rx, ry, at = k ? v->at_y : v->at_x;
    bn_scroll_room(v, &rx, &ry);
    double room = k ? ry : rx, to = at + by;
    if (to >= 0 && to <= room) return to;
    if (gives(v, !k) && fabs(*speed) > 0.1) come_back(v, k, *speed, now);
    *speed = 0;
    return min(max(to, 0), room);
}

BOOL bn_scroll_step(BnView *v, double now) {
    BnMotion *m = &v->move;
    double x = v->at_x, y = v->at_y, px = v->past_x, py = v->past_y;
    if (m->gliding) {
        const BnGlide g = m->glide;
        double t = min(max((now - g.since) / g.ms, 0), 1), left = 1 - t, k = 1 - left * left * left;
        if (t >= 1) m->gliding = FALSE;
        show_zoom(v, t >= 1 ? g.zoom : g.from_zoom + (g.zoom - g.from_zoom) * (float)k);
        put(v, g.from_x + (g.x - g.from_x) * k, g.from_y + (g.y - g.from_y) * k);
    }
    if (m->flinging) {
        double dt = min(max(now - m->last, 0), 50), keep = v->how.fling > 0 && v->how.fling < 1 ? pow(v->how.fling, dt) : exp(-dt / 325);
        m->last = now;
        double to_x = run(v, 0, m->vx * dt, &m->vx, now), to_y = run(v, 1, m->vy * dt, &m->vy, now);
        put(v, to_x, to_y);
        m->vx *= keep;
        m->vy *= keep;
        if (hypot(m->vx, m->vy) < FLING_ENDS) m->flinging = FALSE;
    }
    double past[2] = {v->past_x, v->past_y};
    for (int k = 0; k < 2; k++) {
        if (!m->back[k]) continue;
        double t = max(now - m->back_since[k], 0), at = (m->back_from[k] + (m->back_v[k] + m->back_from[k] / BACK) * t) * exp(-t / BACK);
        double most = page_of(v, !k) / 2;
        past[k] = min(max(at, -most), most);
        if (t > 3 * BACK && fabs(at) < 0.3) { past[k] = 0; m->back[k] = FALSE; }
    }
    put_past(v, past[0], past[1]);
    if (m->rests_at > 0 && now >= m->rests_at) m->rests_at = 0;
    BOOL more = bn_scroll_moves(v);
    if (m->rests_at == 0) {
        double dt = max(now - m->last, 1);
        if (m->gliding) { m->speed_x = (v->at_x + v->past_x - x - px) * 1000 / dt; m->speed_y = (v->at_y + v->past_y - y - py) * 1000 / dt; }
        else { m->speed_x = m->vx * 1000; m->speed_y = m->vy * 1000; }
        say(v, more ? BN_SCROLL_GLIDE : BN_SCROLL_REST);
    }
    m->last = now;
    return more;
}

static void glide(BnView *v, double x, double y, float zoom, double ms) {
    double rx, ry;
    float was = v->zoom;
    v->zoom = zoom;
    bn_scroll_room(v, &rx, &ry);
    v->zoom = was;
    BnGlide g = {v->at_x, v->at_y, min(max(x, 0), rx), min(max(y, 0), ry), bn_now(), ms, was, zoom};
    v->move.glide = g;
    v->move.gliding = g.x != g.from_x || g.y != g.from_y || g.zoom != g.from_zoom;
    v->move.last = g.since;
    if (v->move.gliding) bn_want_tick();
}

void bn_scroll_to(BnView *v, double x, double y, double ms) {
    stop(v);
    put_past(v, 0, 0);
    if (ms <= 0 || bn_host.still || !v->seen) {
        put(v, x, y);
        say(v, BN_SCROLL_REST);
        return;
    }
    glide(v, x, y, v->zoom, ms);
    say(v, v->move.gliding ? BN_SCROLL_GLIDE : BN_SCROLL_REST);
}

void bn_scroll_wheel(BnView *v, double x, double y, double ms) {
    if (ms > 0) { bn_scroll_to(v, x, y, ms); return; }
    double was_x = v->at_x, was_y = v->at_y, now = bn_now(), dt = v->move.rests_at > 0 ? max(now - v->move.last, 1) : 16;
    stop(v);
    put_past(v, 0, 0);
    put(v, x, y);
    v->move.speed_x = (v->at_x - was_x) * 1000 / dt;
    v->move.speed_y = (v->at_y - was_y) * 1000 / dt;
    v->move.last = now;
    v->move.rests_at = now + WHEEL_RESTS;
    say(v, BN_SCROLL_DRAG);
    bn_want_tick();
}

void bn_scroll_hold(BnView *v, BOOL on) {
    stop(v);
    say(v, on ? BN_SCROLL_DRAG : BN_SCROLL_REST);
}

void bn_scroll_settle(BnView *v) {
    if (v->kind == BN_KIND_SCROLL) put(v, v->at_x, v->at_y);
}

/* ---- zoom ---- */

BOOL bn_zooms(const BnView *v) { return v->kind == BN_KIND_SCROLL && v->how.zoom_max > v->how.zoom_min; }

BnPoint bn_content_at(const BnView *v, BnPoint at) {
    BnPoint p = {(float)((v->at_x + v->past_x + at.x) / v->zoom), (float)((v->at_y + v->past_y + at.y) / v->zoom)};
    return p;
}

static float zoom_within(const BnView *v, double zoom) { return (float)min(max(zoom, (double)v->how.zoom_min), (double)v->how.zoom_max); }

void bn_zoom(BnView *v, double zoom, BnPoint of, BnPoint at) {
    float to = zoom_within(v, zoom);
    stop(v);
    put_past(v, 0, 0);
    show_zoom(v, to);
    put(v, (double)of.x * to - at.x, (double)of.y * to - at.y);
}

void bn_zoom_to(BnView *v, float zoom, double x, double y, double ms) {
    float to = zoom_within(v, zoom);
    stop(v);
    put_past(v, 0, 0);
    if (ms <= 0 || bn_host.still || !v->seen) {
        show_zoom(v, to);
        put(v, x, y);
        say(v, BN_SCROLL_REST);
        return;
    }
    glide(v, x, y, to, ms);
    say(v, v->move.gliding ? BN_SCROLL_GLIDE : BN_SCROLL_REST);
}

/* ---- views that are held in sight ---- */

/* How far a view is moved along one direction: it is `size` long at `from`, its parent has room for it from
 * `room_from` to `room_to`, and what shows starts at `start` and is `page` long. native/stick.blood has the same. */
static float held_along(float from, float size, float room_from, float room_to, float start, float page, const float *first, const float *last) {
    if (first) return min(max(start + *first - from, 0), max(room_to - size - from, 0));
    if (last) return max(min(start + page - *last - size - from, 0), min(room_from - from, 0));
    return 0;
}

BnPoint bn_held_by(const BnView *v, BnRect f) {
    BnPoint by = {0, 0};
    const BnView *p = v->parent, *s = p;
    float x = 0, y = 0;
    for (; s && s->kind != BN_KIND_SCROLL; s = s->parent) { x += s->frame.x; y += s->frame.y; }
    if (!s || !v->stick.sides) return by;
    const BnSides *b = &p->look.border, *e = &s->look.border;
    float w = p->frame.w - b->right, h = p->frame.h - b->bottom;
    /* What scrolls has room for all that it holds. */
    if (p == s) { w = max(s->extent_w, w); h = max(s->extent_h, h); }
    const float *at = v->stick.at;
    uint8_t on = v->stick.sides;
    if (s->how.x) by.x = held_along(x + f.x, f.w, x + b->left + p->pad.left, x + w - p->pad.right, bn_on_pixel(s->at_x + s->past_x) / s->zoom + e->left, (s->frame.w - e->left - e->right) / s->zoom, on & 8 ? &at[3] : NULL, on & 2 ? &at[1] : NULL);
    if (s->how.y) by.y = held_along(y + f.y, f.h, y + b->top + p->pad.top, y + h - p->pad.bottom, bn_on_pixel(s->at_y + s->past_y) / s->zoom + e->top, (s->frame.h - e->top - e->bottom) / s->zoom, on & 1 ? &at[0] : NULL, on & 4 ? &at[2] : NULL);
    return by;
}

/* ---- showing something ---- */

void bn_reveal(BnView *v) {
    BnRect f = bn_view_frame(v);
    BnBox own = {0, 0, f.w, f.h};
    bn_reveal_part(v, own);
}

void bn_reveal_part(BnView *v, BnBox part) {
    for (BnView *s = v->parent; s; s = s->parent) {
        BnMatrix back;
        if (s->kind != BN_KIND_SCROLL || !bn_invert(bn_view_world(s), &back)) continue;
        BnRect sf = bn_view_frame(s);
        BnBox b = bn_box_of(bn_mul(bn_view_world(v), back), part);
        const BnSides *e = &s->look.border;
        BnBox see = {e->left, e->top, sf.w - e->right, sf.h - e->bottom};
        double dx = 0, dy = 0;
        if (b.right > see.right) dx = b.right - see.right;
        if (b.left - dx < see.left) dx = b.left - see.left;
        if (b.bottom > see.bottom) dy = b.bottom - see.bottom;
        if (b.top - dy < see.top) dy = b.top - see.top;
        if (dx != 0 || dy != 0) bn_scroll_to(s, s->at_x + dx, s->at_y + dy, 0);
    }
}

enum { BAR = 12, LEAST_THUMB = 24, LEAST_VIEW = 60 };

BnBox bn_bar(const BnView *v, BOOL across, BnBox *track) {
    BnBox none = {0, 0, 0, 0};
    double rx, ry;
    *track = none;
    if (v->kind != BN_KIND_SCROLL || !v->how.bars) return none;
    BnRect f = bn_view_frame(v);
    bn_scroll_room(v, &rx, &ry);
    double room = across ? rx : ry;
    if (room <= 0 || f.w < LEAST_VIEW || f.h < LEAST_VIEW) return none;
    const BnSides *b = &v->look.border;
    const BnSides *clear = &v->how.bar_inset;
    BnBox t = {b->left + clear->left, b->top + clear->top, f.w - b->right - clear->right, f.h - b->bottom - clear->bottom};
    /* The one that stands is where lines end, which is on the left if they are read from the right. */
    float beside = bn_host.rtl ? t.left + BAR : t.right - BAR;
    if (across) { t.top = t.bottom - BAR; if (ry > 0) *(bn_host.rtl ? &t.left : &t.right) = beside; }
    else { *(bn_host.rtl ? &t.right : &t.left) = beside; if (rx > 0) t.bottom -= BAR; }
    if (bn_empty(t)) return none;
    *track = t;
    float page = (float)page_of(v, across), len = across ? t.right - t.left : t.bottom - t.top;
    float thumb = min(max(len * page / (page + (float)room), LEAST_THUMB), len), at = (len - thumb) * (float)((across ? v->at_x : v->at_y) / room);
    if (across) { t.left += at; t.right = t.left + thumb; } else { t.top += at; t.bottom = t.top + thumb; }
    return t;
}
