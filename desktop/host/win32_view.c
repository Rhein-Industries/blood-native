/* Ported from nsh crates/nsh-platform-windows/src/decor.rs, transition.rs and scroll.rs (Apache-2.0,
 * Copyright 2026 Longbridge), changed.
 *
 * A view of the Win32 host: its look, how it eases to a new one, where it is and what is under a
 * point. Children lie at the places the core worked out. */
#include "win32_host.h"
#include <math.h>

static UINT32 picture_no; /* counts those that were painted whole */
float bn_painted;

BnView *bn_view_make(uint64_t id, uint32_t kind, uint8_t role) {
    BnView *v = bn_alloc(sizeof *v);
    v->id = id;
    v->kind = kind;
    v->role = role;
    bn_look_plain(&v->look);
    bn_look_plain(&v->from);
    return v;
}

static void uncover(BnView *v, BOOL window);

void bn_view_free(BnView *v) {
    BOOL window = v->control && v->control->window;
    bn_look_free(&v->look);
    bn_look_free(&v->from);
    bn_para_free(v->para);
    bn_picture_free(v->picture);
    bn_edit_free(v->edit);
    bn_control_free(v->control);
    BN_FREE(v->drawing);
    free(v->content);
    free(v->label);
    free(v->hint);
    free(v->value);
    free(v->description);
    free(v->test_id);
    uncover(v, window);
    free(v);
}

/* ---- easing ---- */

/* The look at this moment, on the way from `from` to `look`. Arrays belong to the source. */
static BnLook current_look(const BnView *v) {
    BnLook l = v->look;
    if (!v->easing) return l;
    float t = v->progress;
    const BnLook *a = &v->from;
    if (l.animate & BN_ANIMATE_COLORS) {
        l.bg = bn_mix_color(a->bg, l.bg, t);
        for (int i = 0; i < 4; i++) l.border_color[i] = bn_mix_color(a->border_color[i], l.border_color[i], t);
        l.outline_color = bn_mix_color(a->outline_color, l.outline_color, t);
    }
    if (l.animate & BN_ANIMATE_OPACITY) l.opacity = a->opacity + (l.opacity - a->opacity) * t;
    if (l.animate & BN_ANIMATE_TRANSFORM) {
        float x[sizeof l.transform / sizeof(float)], y[sizeof l.transform / sizeof(float)];
        memcpy(x, &a->transform, sizeof x);
        memcpy(y, &l.transform, sizeof y);
        for (size_t i = 0; i < ARRAYSIZE(x); i++) y[i] = x[i] + (y[i] - x[i]) * t;
        memcpy(&l.transform, y, sizeof y);
        l.transformed = a->transformed || l.transformed;
    }
    return l;
}

BnRect bn_view_frame(const BnView *v) {
    BnRect f = v->frame, a = v->from_frame;
    if (!v->easing || !(v->look.animate & BN_ANIMATE_FRAME)) return f;
    float t = v->progress;
    BnRect r = {a.x + (f.x - a.x) * t, a.y + (f.y - a.y) * t, a.w + (f.w - a.w) * t, a.h + (f.h - a.h) * t};
    return r;
}

static void rest(BnView *v) {
    v->easing = FALSE;
    bn_look_free(&v->from);
}

/* A view that has not been shown yet has nothing to start from. */
static BOOL can_ease(const BnView *v) { return !bn_host.still && v->seen && v->frame.w > 0 && v->look.ms > 0; }

/* Starts from what is on screen, so an interrupted change turns around where it is. */
static void ease_from(BnView *v, BnLook look, BnRect frame) {
    BnLook gone = v->from;
    v->from = look;
    v->from.gradients = NULL;
    v->from.shadows = NULL;
    v->from.n_gradients = v->from.n_shadows = 0;
    bn_look_free(&gone);
    v->from_frame = frame;
    v->progress = 0;
    v->since = bn_now();
    v->easing = TRUE;
    bn_want_tick();
}

static void put_scroll(BnView *v, double x, double y);

BOOL bn_view_step(BnView *v, double now) {
    BOOL more = FALSE;
    if (v->easing) {
        double t = (now - v->since - v->look.delay) / v->look.ms;
        v->progress = bn_ease(v->look.easing, (float)t);
        if (t >= 1) rest(v);
        more |= v->easing;
        bn_redraw(v);
    }
    if (v->gliding) {
        double t = min(max((now - v->glide.since) / v->glide.ms, 0), 1), left = 1 - t, k = 1 - left * left * left;
        put_scroll(v, v->glide.from_x + (v->glide.x - v->glide.from_x) * k, v->glide.from_y + (v->glide.y - v->glide.from_y) * k);
        if (t >= 1) v->gliding = FALSE;
        more |= v->gliding;
    }
    return more;
}

void bn_view_set_look(BnView *v, BnLook look) {
    BnLook at = current_look(v), old = v->look;
    BnRect frame = bn_view_frame(v);
    v->look = look;
    if (look.animated && can_ease(v)) ease_from(v, at, frame);
    else rest(v);
    bn_look_free(&old);
    bn_redraw(v);
}

void bn_view_set_frame(BnView *v, BnRect frame, BnSides pad, BnStick stick) {
    BnRect at = bn_view_frame(v);
    BnLook look = current_look(v);
    BOOL ease = memcmp(&frame, &v->frame, sizeof frame) != 0 && v->look.animated && v->look.animate & BN_ANIMATE_FRAME && can_ease(v);
    v->frame = frame;
    v->pad = pad;
    v->stick = stick;
    if (ease) ease_from(v, look, at);
    bn_redraw(v);
}

/* ---- content ---- */

void bn_tell_loaded(const BnView *v) {
    BnEvent e = {.kind = BN_EV_LOADED, .id = v->id, .a = bn_picture_good(v->picture)};
    bn_push(e);
}

void bn_view_set_content(BnView *v, const uint8_t *bytes, size_t len) {
    uint8_t *copy = bn_alloc(len + 1);
    if (len) memcpy(copy, bytes, len);
    free(v->content);
    v->content = copy;
    v->content_len = len;
    BnIn in = {copy, copy + len, 0};
    if (v->kind == BN_KIND_TEXT) {
        UINT32 from = 0, to = 0;
        BnPara *old = v->para;
        v->para = bn_para(&in);
        /* What was selected stays so while the text is the same. */
        if (old && bn_para_selection(old, &from, &to) && wcscmp(bn_para_text(old), bn_para_text(v->para)) == 0) bn_para_select(v->para, from, to);
        bn_para_free(old);
    } else if (v->kind == BN_KIND_IMAGE) {
        BnPicture *old = v->picture;
        v->picture = bn_picture(bn_image(&in).uri);
        if (v->picture != old && v->wants & BN_WANTS_LOAD) bn_tell_loaded(v);
        bn_picture_free(old);
    } else if (v->kind == BN_KIND_INPUT) {
        bn_edit_set(v, &in);
    } else if (v->kind == BN_KIND_CONTROL) {
        bn_control_set(v, &in);
    } else if (v->kind == BN_KIND_SCROLL) {
        v->scroll_x = bn_u8(&in);
        v->scroll_y = bn_u8(&in);
        v->bars = bn_u8(&in);
    } else if (v->kind == BN_KIND_CANVAS) {
        BN_FREE(v->drawing);
    }
    bn_redraw(v);
}

/* ---- places ---- */

BnBox bn_view_inside(const BnView *v) {
    BnRect f = bn_view_frame(v);
    const BnSides *b = &v->look.border;
    BnBox r = {v->pad.left + b->left, v->pad.top + b->top, f.w - v->pad.right - b->right, f.h - v->pad.bottom - b->bottom};
    r.right = max(r.right, r.left);
    r.bottom = max(r.bottom, r.top);
    return r;
}

/* Scrolled content sits on whole pixels, or its text would be blurred. */
static float on_pixel(double at) { return (float)(round(at * bn_host.scale) / bn_host.scale); }

/* How far a view is moved along one direction: it is `size` long at `from`, its parent has room for it from
 * `room_from` to `room_to`, and what shows starts at `start` and is `page` long. native/stick.blood has the same. */
static float held_along(float from, float size, float room_from, float room_to, float start, float page, const float *near_by, const float *far_off) {
    if (near_by) return min(max(start + *near_by - from, 0), max(room_to - size - from, 0));
    if (far_off) return max(min(start + page - *far_off - size - from, 0), min(room_from - from, 0));
    return 0;
}

/* How far a view with the frame `f` is moved to stay in sight while what is around it scrolls. */
static BnPoint held_by(const BnView *v, BnRect f) {
    BnPoint by = {0, 0};
    const BnView *p = v->parent, *s = p;
    float x = 0, y = 0;
    if (!v->stick.sides) return by;
    for (; s && s->kind != BN_KIND_SCROLL; s = s->parent) { x += s->frame.x; y += s->frame.y; }
    if (!s) return by;
    const BnSides *b = &p->look.border, *e = &s->look.border;
    float w = p->frame.w, h = p->frame.h;
    /* What scrolls has room for all that it holds. */
    if (p == s) { w = max(s->extent_w + b->right, w); h = max(s->extent_h + b->bottom, h); }
    const float *at = v->stick.at;
    uint8_t on = v->stick.sides;
    if (s->scroll_x) by.x = held_along(x + f.x, f.w, x + b->left + p->pad.left, x + w - b->right - p->pad.right, on_pixel(s->at_x) + e->left, s->frame.w - e->left - e->right, on & 8 ? &at[3] : NULL, on & 2 ? &at[1] : NULL);
    if (s->scroll_y) by.y = held_along(y + f.y, f.h, y + b->top + p->pad.top, y + h - b->bottom - p->pad.bottom, on_pixel(s->at_y) + e->top, s->frame.h - e->top - e->bottom, on & 1 ? &at[0] : NULL, on & 4 ? &at[2] : NULL);
    return by;
}

/* From the view to the one that holds it. */
static BnMatrix to_parent(const BnView *v) {
    BnRect f = bn_view_frame(v);
    BnLook l = current_look(v);
    BnPoint held = held_by(v, f);
    BnMatrix m = {1, 0, 0, 1, f.x + held.x, f.y + held.y};
    if (v->parent && v->parent->kind == BN_KIND_SCROLL) {
        m.e -= on_pixel(v->parent->at_x);
        m.f -= on_pixel(v->parent->at_y);
    }
    if (!l.transformed) return m;
    const BnTransform *t = &l.transform;
    float ox = f.w * t->origin_x, oy = f.h * t->origin_y, turn = t->rotate * 0.01745329252f;
    /* A scale of zero has no inverse, which finding what is under the pointer needs. */
    float sx = t->scale_x == 0 ? 0.0001f : t->scale_x, sy = t->scale_y == 0 ? 0.0001f : t->scale_y;
    BnMatrix back = {1, 0, 0, 1, -ox, -oy}, size = {sx, 0, 0, sy, 0, 0};
    BnMatrix skew = {1, tanf(t->skew_y * 0.01745329252f), tanf(t->skew_x * 0.01745329252f), 1, 0, 0};
    BnMatrix spin = {cosf(turn), sinf(turn), -sinf(turn), cosf(turn), 0, 0}, there = {1, 0, 0, 1, ox + t->x, oy + t->y};
    if (t->rotate == 0) { spin.a = spin.d = 1; spin.b = spin.c = 0; }
    return bn_mul(bn_mul(bn_mul(bn_mul(bn_mul(back, size), skew), spin), there), m);
}

BnMatrix bn_view_world(const BnView *v) {
    BnMatrix m = {1, 0, 0, 1, 0, 0};
    for (; v && v->parent; v = v->parent) m = bn_mul(m, to_parent(v));
    return m;
}

BOOL bn_to_view(const BnView *v, float x, float y, BnPoint *out) {
    BnMatrix back;
    if (!bn_invert(bn_view_world(v), &back)) return FALSE;
    *out = bn_apply_to(back, x, y);
    return TRUE;
}

static BOOL clips(const BnView *v) { return v->look.clip || v->kind == BN_KIND_SCROLL; }

static BnRound outline_of(const BnLook *l, BnRect f, float grow) { return bn_round(l->radius, bn_snap(f.w), bn_snap(f.h), grow); }

static BOOL in_round(const BnRound *r, float x, float y) {
    if (x < r->box.left || y < r->box.top || x >= r->box.right || y >= r->box.bottom) return FALSE;
    for (int i = 0; i < 4; i++) {
        if (r->r[i] <= 0 || r->ry[i] <= 0) continue;
        float cx = i == 0 || i == 3 ? r->box.left + r->r[i] : r->box.right - r->r[i], cy = i < 2 ? r->box.top + r->ry[i] : r->box.bottom - r->ry[i];
        float dx = (x - cx) / r->r[i], dy = (y - cy) / r->ry[i];
        BOOL here = (i == 0 || i == 3 ? dx < 0 : dx > 0) && (i < 2 ? dy < 0 : dy > 0);
        if (here && dx * dx + dy * dy > 1) return FALSE;
    }
    return TRUE;
}

/* What is under a point given in the space of the view's parent. */
static BnView *pick(BnView *v, BnPoint at, BOOL disabled) {
    BnMatrix back;
    if (v->look.hidden || v->look.inert || v->wants & BN_NO_POINTER || (v->wants & BN_DISABLED && !disabled) || !bn_invert(to_parent(v), &back)) return NULL;
    BnPoint p = bn_apply_to(back, at.x, at.y);
    BnRect f = bn_view_frame(v);
    BnRound shape = outline_of(&v->look, f, 0);
    BnRound inner = bn_round_in(shape, v->look.border);
    if (!clips(v) || in_round(&inner, p.x, p.y)) {
        for (BnView *c = v->last; c; c = c->prev) {
            BnView *hit = pick(c, p, disabled);
            if (hit) return hit;
        }
    }
    return p.x >= 0 && p.y >= 0 && p.x < f.w && p.y < f.h ? v : NULL;
}

BnView *bn_pick(float x, float y, BOOL disabled) {
    BnPoint p = {x, y};
    if (!bn_host.stage) return NULL;
    for (BnView *c = bn_host.stage->last; c; c = c->prev) {
        BnView *hit = pick(c, p, disabled);
        if (hit) return hit;
        if (c->layer > 0 && c->wants & BN_MODAL) return NULL; /* nothing behind it is in reach */
    }
    return NULL;
}

/* ---- scrolling ---- */

void bn_scroll_room(const BnView *v, double *x, double *y) {
    BnRect f = bn_view_frame(v);
    const BnSides *b = &v->look.border;
    *x = v->scroll_x ? max((double)v->extent_w - b->left - (f.w - b->left - b->right), 0) : 0;
    *y = v->scroll_y ? max((double)v->extent_h - b->top - (f.h - b->top - b->bottom), 0) : 0;
    /* Less than a pixel is the rounding of the frames. */
    if (*x < 0.5) *x = 0;
    if (*y < 0.5) *y = 0;
}

static void put_scroll(BnView *v, double x, double y) {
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

void bn_scroll_to(BnView *v, double x, double y, double ms) {
    double rx, ry;
    bn_scroll_room(v, &rx, &ry);
    v->gliding = FALSE;
    if (ms <= 0 || bn_host.still || !v->seen) { put_scroll(v, x, y); return; }
    BnGlide g = {v->at_x, v->at_y, min(max(x, 0), rx), min(max(y, 0), ry), bn_now(), ms};
    v->glide = g;
    v->gliding = g.x != g.from_x || g.y != g.from_y;
    if (v->gliding) bn_want_tick();
}

void bn_scroll_settle(BnView *v) {
    if (v->kind == BN_KIND_SCROLL) put_scroll(v, v->at_x, v->at_y);
}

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

enum { BAR = 12, THUMB = 6, LEAST_THUMB = 24, LEAST_VIEW = 60 };

BnBox bn_bar(const BnView *v, BOOL across, BnBox *track) {
    BnBox none = {0, 0, 0, 0};
    double rx, ry;
    *track = none;
    if (v->kind != BN_KIND_SCROLL || !v->bars) return none;
    BnRect f = bn_view_frame(v);
    bn_scroll_room(v, &rx, &ry);
    double room = across ? rx : ry;
    if (room <= 0 || f.w < LEAST_VIEW || f.h < LEAST_VIEW) return none;
    const BnSides *b = &v->look.border;
    BnBox t = {b->left, b->top, f.w - b->right, f.h - b->bottom};
    /* The one that stands is where lines end, which is on the left if they are read from the right. */
    float beside = bn_host.rtl ? t.left + BAR : t.right - BAR;
    if (across) { t.top = t.bottom - BAR; if (ry > 0) *(bn_host.rtl ? &t.left : &t.right) = beside; }
    else { *(bn_host.rtl ? &t.right : &t.left) = beside; if (rx > 0) t.bottom -= BAR; }
    *track = t;
    float page = across ? f.w - b->left - b->right : f.h - b->top - b->bottom, len = across ? t.right - t.left : t.bottom - t.top;
    float thumb = min(max(len * page / (page + (float)room), LEAST_THUMB), len), at = (len - thumb) * (float)((across ? v->at_x : v->at_y) / room);
    if (across) { t.left += at; t.right = t.left + thumb; } else { t.top += at; t.bottom = t.top + thumb; }
    return t;
}

/* ---- drawing ---- */

/* Half of a corner's curve: the first or the second. */
static BnBezier half_corner(const BnRound *r, int i, BOOL second, BnPoint *from) {
    BnPoint a;
    BnBezier b = bn_corner(r, i, &a);
#define MID(p, q) {((p).x + (q).x) / 2, ((p).y + (q).y) / 2}
    BnPoint ab = MID(a, b.c1), bc = MID(b.c1, b.c2), cd = MID(b.c2, b.to), abc = MID(ab, bc), bcd = MID(bc, cd), mid = MID(abc, bcd);
#undef MID
    BnBezier first = {ab, abc, mid}, last = {bcd, cd, b.to};
    *from = second ? mid : a;
    return second ? last : first;
}

/* One side of a border, up to the middle of its corners. */
static void border_side(const BnRound *outer, const BnRound *inner, int side, uint32_t color) {
    int a = side, b = (side + 1) % 4;
    BnSink *s;
    BnGeometry *g = bn_path(&s);
    if (!g) return;
    BnPoint p;
    BnBezier z = half_corner(outer, a, TRUE, &p);
    s->v->BeginFigure(s, p, 0);
    s->v->AddBezier(s, &z);
    z = half_corner(outer, b, FALSE, &p);
    s->v->AddLine(s, p);
    s->v->AddBezier(s, &z);
    /* The inner edge runs back. */
    z = half_corner(inner, b, FALSE, &p);
    s->v->AddLine(s, z.to);
    BnBezier back = {z.c2, z.c1, p};
    s->v->AddBezier(s, &back);
    z = half_corner(inner, a, TRUE, &p);
    s->v->AddLine(s, z.to);
    BnBezier end = {z.c2, z.c1, p};
    s->v->AddBezier(s, &end);
    s->v->EndFigure(s, 1);
    s->v->Close(s);
    s->v->Release(s);
    bn_fill_shape(g, bn_solid(color));
    BN_FREE(g);
}

static BnPoint on_curve(BnPoint a, const BnBezier *b, float t) {
    float u = 1 - t, k0 = u * u * u, k1 = 3 * u * u * t, k2 = 3 * u * t * t, k3 = t * t * t;
    BnPoint p = {k0 * a.x + k1 * b->c1.x + k2 * b->c2.x + k3 * b->to.x, k0 * a.y + k1 * b->c1.y + k2 * b->c2.y + k3 * b->to.y};
    return p;
}

/* One side of a dashed or dotted border, along the middle of the line. */
static void broken_side(const BnRound *mid, int side, float width, uint32_t color, BOOL dots) {
    enum { STEPS = 16 };
    BnPoint way[2 * STEPS + 2], p;
    int n = 0;
    BnBezier z = half_corner(mid, side, TRUE, &p);
    for (int i = 0; i <= STEPS; i++) way[n++] = on_curve(p, &z, (float)i / STEPS);
    z = half_corner(mid, (side + 1) % 4, FALSE, &p);
    for (int i = 0; i <= STEPS; i++) way[n++] = on_curve(p, &z, (float)i / STEPS);
    /* Lines of no length have no direction, and what is drawn at their ends goes anywhere. */
    int kept = 1;
    for (int i = 1; i < n; i++) if (hypotf(way[i].x - way[kept - 1].x, way[i].y - way[kept - 1].y) > 0.05f) way[kept++] = way[i];
    n = kept;
    float len = 0;
    for (int i = 1; i < n; i++) len += hypotf(way[i].x - way[i - 1].x, way[i].y - way[i - 1].y);
    if (!(len > 0)) return;
    /* The pattern is stretched a little so that it comes out even at the corners. One that is finer than
     * the screen would take long and only be a shade. */
    float zoom = bn_gfx.scale * max(hypotf(bn_gfx.world.a, bn_gfx.world.b), hypotf(bn_gfx.world.c, bn_gfx.world.d));
    float unit = max(max(dots ? 2 * width : 6 * width, 0.25f), zoom > 0.01f ? 2 / zoom : 200), count = min(max(roundf(len / unit), 1), 1e6f), step = len / count, on = dots ? 0 : step / 2, first = dots ? step / 2 : step / 4;
    /* Dots are drawn one by one: many of them in one shape take long to tell apart. */
    BnSink *s = NULL;
    BnGeometry *g = dots ? NULL : bn_path(&s);
    if (!dots && !g) return;
    /* Only what shows, or a very long side would take a very long time. */
    BnMatrix back;
    BnBox seen = {-1e9f, -1e9f, 1e9f, 1e9f};
    if (bn_invert(bn_gfx.world, &back)) seen = bn_box_of(back, bn_gfx.clip);
    float past = width + step;
    int k = 1;
    float gone = 0; /* the length of the way before way[k - 1] */
    for (int i = 0; i < (int)count && k < n; i++) {
        float from = first + (float)i * step, to = from + on;
        BOOL open = FALSE;
        for (; k < n; k++) {
            float piece = hypotf(way[k].x - way[k - 1].x, way[k].y - way[k - 1].y);
            if (!open && from <= gone + piece && piece > 0) {
                float t = (from - gone) / piece;
                BnPoint q = {way[k - 1].x + (way[k].x - way[k - 1].x) * t, way[k - 1].y + (way[k].y - way[k - 1].y) * t};
                if (q.x < seen.left - past || q.y < seen.top - past || q.x > seen.right + past || q.y > seen.bottom + past) break;
                if (dots) {
                    BnEllipse dot = {q, width / 2, width / 2};
                    bn_gfx.dc->v->FillEllipse(bn_gfx.dc, &dot, bn_solid(color));
                    break;
                }
                s->v->BeginFigure(s, q, 1);
                open = TRUE;
            }
            if (open) {
                if (to <= gone + piece || k + 1 == n) {
                    float t = piece > 0 ? min((to - gone) / piece, 1) : 1;
                    BnPoint q = {way[k - 1].x + (way[k].x - way[k - 1].x) * t, way[k - 1].y + (way[k].y - way[k - 1].y) * t};
                    s->v->AddLine(s, q);
                    s->v->EndFigure(s, 0);
                    open = FALSE;
                    break;
                }
                s->v->AddLine(s, way[k]);
            }
            gone += piece;
        }
        if (open) s->v->EndFigure(s, 0);
    }
    if (dots) return;
    s->v->Close(s);
    s->v->Release(s);
    bn_gfx.dc->v->DrawGeometry(bn_gfx.dc, g, bn_solid(color), width, NULL);
    BN_FREE(g);
}

static void draw_border(BnRound outer, uint8_t style, BnSides by, const uint32_t color[4]) {
    /* What is far thinner than a pixel does not show, and two edges that nearly are the same take
     * Direct2D very long to tell apart. */
    float most = 64 * max(hypotf(bn_gfx.world.a, bn_gfx.world.b), hypotf(bn_gfx.world.c, bn_gfx.world.d));
    if (by.top * most < 1) by.top = 0;
    if (by.right * most < 1) by.right = 0;
    if (by.bottom * most < 1) by.bottom = 0;
    if (by.left * most < 1) by.left = 0;
    float w[4] = {by.top, by.right, by.bottom, by.left};
    if (style == BN_LINE_NONE || (w[0] <= 0 && w[1] <= 0 && w[2] <= 0 && w[3] <= 0)) return;
    BnRound inner = bn_round_in(outer, by);
    if (style == BN_LINE_SOLID) {
        BOOL same = TRUE;
        uint32_t c = 0;
        for (int i = 0; i < 4; i++) {
            if (w[i] <= 0) continue;
            if (c && c != color[i]) same = FALSE;
            c = color[i];
        }
        if (same) {
            if (!(c & 0xff)) return;
            BnGeometry *g = bn_round_shape(&outer, &inner);
            bn_fill_shape(g, bn_solid(c));
            BN_FREE(g);
        } else {
            for (int i = 0; i < 4; i++) if (w[i] > 0 && color[i] & 0xff) border_side(&outer, &inner, i, color[i]);
        }
        return;
    }
    BnSides half = {by.top / 2, by.right / 2, by.bottom / 2, by.left / 2};
    BnRound mid = bn_round_in(outer, half);
    for (int i = 0; i < 4; i++) if (w[i] > 0 && color[i] & 0xff) broken_side(&mid, i, w[i], color[i], style == BN_LINE_DOTTED);
}

static void draw_image(BnView *v, BnBox box, const BnRound *shape) {
    BnIn in = {v->content, v->content + v->content_len, 0};
    BnImage i = bn_image(&in);
    int pw = 0, ph = 0;
    BnBitmap *b = v->picture ? bn_picture_bitmap(v->picture, i.tint, &pw, &ph) : NULL;
    float bw = box.right - box.left, bh = box.bottom - box.top;
    if (!b || pw <= 0 || ph <= 0 || bw <= 0 || bh <= 0) return;
    float iw = (float)pw / (i.density > 0 ? i.density : 1), ih = (float)ph / (i.density > 0 ? i.density : 1);
    float sx = bw / iw, sy = bh / ih, w = bw, h = bh;
    if (i.fit != BN_FIT_FILL) {
        float k = i.fit == BN_FIT_CONTAIN ? min(sx, sy) : i.fit == BN_FIT_COVER ? max(sx, sy) : i.fit == BN_FIT_SCALE_DOWN ? min(1, min(sx, sy)) : 1;
        w = iw * k;
        h = ih * k;
    }
    BnBox to = {box.left + (bw - w) / 2, box.top + (bh - h) / 2, 0, 0};
    to.right = to.left + w;
    to.bottom = to.top + h;
    BnGroup *g = NULL;
    BnGeometry *mask = NULL;
    BnBox was = bn_gfx.clip;
    BnMatrix m = bn_gfx.world;
    if (!bn_is_square(shape) && (mask = bn_round_shape(shape, NULL)) != NULL) {
        g = bn_group_begin(shape->box);
        if (!g) { BN_FREE(mask); return; }
    }
    BOOL straight = m.b == 0 && m.c == 0;
    if (straight && (w > bw + 0.01f || h > bh + 0.01f)) bn_set_clip(bn_overlap(bn_gfx.clip, bn_box_of(bn_gfx.world, box)));
    /* What is far larger than its place needs more than its four nearest pixels. */
    float shrink = min(w * bn_gfx.scale * hypotf(m.a, m.b) / (float)pw, h * bn_gfx.scale * hypotf(m.c, m.d) / (float)ph);
    bn_gfx.dc->v->DrawBitmap1(bn_gfx.dc, b, &to, bn_gfx.opacity, shrink < 0.75f ? BN_INTERPOLATE_HIGH : BN_INTERPOLATE_LINEAR, NULL, NULL);
    if (g) bn_group_end(g, 1, mask, 0);
    else bn_set_clip(was);
}

static void draw_bars(BnView *v) {
    uint32_t ink = bn_ink();
    for (int across = 0; across < 2; across++) {
        BnBox track, t = bn_bar(v, across, &track);
        if (bn_empty(t)) continue;
        BOOL busy = bn_bar_busy(v, across);
        float side = (BAR - (float)(busy ? THUMB + 2 : THUMB)) / 2;
        if (across) { t.top += side; t.bottom -= side; t.left += 2; t.right -= 2; } else { t.left += side; t.right -= side; t.top += 2; t.bottom -= 2; }
        float r = min(t.right - t.left, t.bottom - t.top) / 2;
        BnRound shape = {t, {r, r, r, r}, {r, r, r, r}};
        BnGeometry *g = bn_round_shape(&shape, NULL);
        bn_fill_shape(g, bn_solid((ink & 0xffffff00) | (bn_host.contrast ? 0xff : busy ? 0x99 : 0x55)));
        BN_FREE(g);
        bn_control_cover(bn_box_of(bn_gfx.world, t));
    }
}

static BnBox unite(BnBox a, BnBox b) {
    if (bn_empty(a)) return b;
    if (bn_empty(b)) return a;
    BnBox r = {min(a.left, b.left), min(a.top, b.top), max(a.right, b.right), max(a.bottom, b.bottom)};
    return r;
}

/* The area that a view can draw to by itself, in the view, but for the blur of all of it. */
static BnBox own_reach(const BnView *v, const BnLook *look) {
    const BnLook l = *look;
    BnRect f = bn_view_frame(v);
    BnBox r = {0, 0, f.w, f.h};
    for (int i = 0; i < l.n_shadows; i++) {
        const BnShadow *s = &l.shadows[i];
        if (s->inset) continue;
        float out = max(s->blur * 1.5f + s->spread, 0) + 2;
        r.left = min(r.left, s->x - out);
        r.top = min(r.top, s->y - out);
        r.right = max(r.right, f.w + s->x + out);
        r.bottom = max(r.bottom, f.h + s->y + out);
    }
    float out = l.outline_width > 0 ? max(l.outline_offset + l.outline_width, 0) + 1 : 0;
    if (v->para) out = max(out, 16); /* letters can hang over */
    r.left = min(r.left, -out);
    r.top = min(r.top, -out);
    r.right = max(r.right, f.w + out);
    r.bottom = max(r.bottom, f.h + out);
    if (v->para) {
        double w, h, base;
        BnBox in = bn_view_inside(v);
        bn_para_measure(v->para, in.right - in.left + 0.6f, &w, &h, &base);
        r.bottom = max(r.bottom, in.top + (float)h);
        /* A word that is longer than its line goes on beyond it, to either side. */
        float beyond = (float)w - (in.right - in.left);
        if (beyond > 0) { r.left -= beyond; r.right += beyond; }
    }
    if (v->control && v->control->kind == BN_SWITCH) {
        /* It keeps its size in a smaller place, and has a ring while it has the focus. */
        double w, h, base;
        BnControl plain = {v->control->kind, 0, 0, 1, {"", 0}};
        BnBox in = bn_view_inside(v);
        bn_control_measure(plain, &w, &h, &base);
        BnBox whole = {in.left - 4, in.top - 4, in.left + (float)w + 4, max(in.top + (float)h, in.bottom) + 4};
        r = unite(r, whole);
    }
    return r;
}

/* The area that a view and what it holds can draw to, in the view. */
static BnBox reach(const BnView *v) {
    BnLook l = current_look(v);
    BnBox r = own_reach(v, &l);
    if (!clips(v)) for (const BnView *c = v->first; c; c = c->next) if (!c->look.hidden) r = unite(r, bn_box_of(to_parent(c), reach(c)));
    float blur = l.blur * 3;
    r.left -= blur;
    r.top -= blur;
    r.right += blur;
    r.bottom += blur;
    return r;
}

/* Around the link that Tab went to. */
static void draw_link_ring(BnView *v, BnBox inside) {
    int n;
    UINT32 from = 0, to = 0;
    if (!bn_host.has_keys || !bn_host.focus_visible || bn_link_focus(&n) != v) return;
    if (bn_para_links(v->para, n, &from, &to) < n) return;
    BnBox b = bn_para_box(v->para, inside.right - inside.left, from, to);
    BnRound out = {{inside.left + b.left - 4, inside.top + b.top - 3, inside.left + b.right + 4, inside.top + b.bottom + 3}, {4, 4, 4, 4}, {4, 4, 4, 4}};
    BnSides by = {2, 2, 2, 2};
    BnRound in = bn_round_in(out, by);
    BnGeometry *g = bn_round_shape(&out, &in);
    bn_fill_shape(g, bn_solid(bn_ink()));
    BN_FREE(g);
}

/* ---- what has to be painted ---- */

enum { MOST_PARTS = 8, MOST_STALE = 256 };

/* Parts of the window that are far apart are painted one by one. They do not overlap. */
typedef struct { BnBox box[MOST_PARTS]; int n; BOOL all; } Parts;
static Parts damage = {.all = TRUE}; /* since the last picture */
static Parts before;                 /* what that one changed: the one that is painted next lacks it */
static BnView *stale[MOST_STALE];    /* the views in `damage` whose new places are not in it yet */
static int n_stale;
static BnBox doing;                  /* the part that is being painted */

static float size_of(BnBox b) { return bn_empty(b) ? 0 : (b.right - b.left) * (b.bottom - b.top); }

static BnBox window_box(void) {
    BnBox b = {0, 0, (float)bn_host.width / bn_host.scale, (float)bn_host.height / bn_host.scale};
    return b;
}

static void add_part(Parts *p, BnBox b) {
    float s = bn_host.scale;
    if (p->all || bn_empty(b)) return;
    /* Whole pixels, and one more for what is rounded on the way there. */
    b.left = (floorf(b.left * s) - 1) / s;
    b.top = (floorf(b.top * s) - 1) / s;
    b.right = (ceilf(b.right * s) + 1) / s;
    b.bottom = (ceilf(b.bottom * s) + 1) / s;
    b = bn_overlap(b, window_box());
    if (bn_empty(b)) return;
    for (;;) {
        int with = -1;
        float least = 0;
        for (int i = 0; i < p->n; i++) {
            BOOL meet = !bn_empty(bn_overlap(b, p->box[i]));
            float more = size_of(unite(b, p->box[i])) - size_of(b) - size_of(p->box[i]);
            if (!meet && p->n < MOST_PARTS) continue;
            if (with >= 0 && more >= least) continue;
            with = i;
            least = more;
        }
        if (with < 0) break;
        b = unite(b, p->box[with]);
        p->box[with] = p->box[--p->n];
    }
    p->box[p->n++] = b;
}

static void damage_is_all(void) {
    damage.all = TRUE;
    damage.n = 0;
    for (int i = 0; i < n_stale; i++) stale[i]->stale = FALSE;
    n_stale = 0;
}

void bn_damage(BnBox part) { add_part(&damage, part); }
void bn_damage_all(void) { damage_is_all(); }

void bn_redraw(BnView *v) {
    if (!damage.all && !v->stale) {
        bn_damage(v->area);
        if (n_stale == MOST_STALE) {
            damage_is_all();
        } else {
            v->stale = TRUE;
            stale[n_stale++] = v;
        }
    }
    bn_ask_paint();
}

/* A view leaves the tree, and what it covered shows. */
static void uncover(BnView *v, BOOL window) {
    bn_damage(v->area);
    if (window) damage_is_all();
    if (!v->stale) return;
    v->stale = FALSE;
    for (int i = 0; i < n_stale; i++) if (stale[i] == v) { stale[i] = stale[--n_stale]; return; }
}

/* The part of `b`, which lies in the window, that the views around `v` let through. */
static BnBox let_through(const BnView *v, BnBox b) {
    for (const BnView *p = v->parent; p && p != bn_host.stage && !bn_empty(b); p = p->parent) {
        if (!clips(p)) continue;
        BnRect f = bn_view_frame(p);
        BnBox room = {0, 0, f.w, f.h};
        b = bn_overlap(b, bn_box_of(bn_view_world(p), room));
    }
    return b;
}

static BOOL is_shown(const BnView *v) {
    for (; v; v = v->parent) if (v->look.hidden || current_look(v).opacity <= 0) return FALSE;
    return TRUE;
}

BOOL bn_in_sight(const BnView *v) { return is_shown(v) && !bn_empty(bn_overlap(v->area, window_box())); }

/* Where the stale views are by now has to be painted as well. */
static void find_damage(void) {
    for (int i = 0; i < n_stale; i++) {
        BnView *v = stale[i];
        if (!is_shown(v)) continue;
        BnBox now = let_through(v, bn_box_of(bn_view_world(v), reach(v)));
        for (BnView *p = v->parent; p && p != bn_host.stage; p = p->parent) {
            /* A blur carries what changed in it to all sides. */
            if (current_look(p).blur > 0) now = unite(unite(now, p->area), let_through(p, bn_box_of(bn_view_world(p), reach(p))));
            p->area = unite(p->area, now);
        }
        bn_damage(now);
    }
}

/* A view that is blurred can only be painted as a whole. Returns FALSE if the whole window has to be,
 * too: what covers the window of a control is known only then. */
static BOOL complete(Parts *todo) {
    BOOL more = TRUE;
    for (int turn = 0; more; turn++) {
        if (turn == 4) return FALSE;
        more = FALSE;
        for (BnView *v = bn_host.stage; v; v = bn_next_in_tree(v, bn_host.stage)) {
            BOOL window = v->control && v->control->window;
            if (!window && current_look(v).blur <= 0) continue;
            BnRect f = bn_view_frame(v);
            BnBox own = {0, 0, f.w, f.h}, now = bn_overlap(window ? bn_box_of(bn_view_world(v), own) : v->area, window_box());
            BOOL meets = FALSE, within = FALSE;
            for (int i = 0; i < todo->n; i++) {
                BnBox a = bn_overlap(now, todo->box[i]);
                meets |= !bn_empty(a) || (window && !bn_empty(bn_overlap(v->area, todo->box[i])));
                within |= size_of(now) <= size_of(a);
            }
            if (meets && window) return FALSE;
            if (!meets || within) continue;
            add_part(todo, now);
            more = TRUE;
        }
    }
    return TRUE;
}

static BOOL straight(BnMatrix m) { return m.b == 0 && m.c == 0; }

/* A box that is about to be drawn to, in the window. */
static BnBox in_window(BnBox b) {
    b.left += bn_gfx.origin.x;
    b.right += bn_gfx.origin.x;
    b.top += bn_gfx.origin.y;
    b.bottom += bn_gfx.origin.y;
    return b;
}

/* `anew`: something around it has changed, so its place is not known. */
static void paint(BnView *v, BnMatrix around, BOOL anew) {
    BnBox none = {0, 0, 0, 0};
    anew |= v->stale;
    if (v->look.hidden) { v->area = none; return; }
    if (!anew && bn_empty(bn_overlap(v->area, doing))) return;
    BnLook l = current_look(v);
    BnMatrix m = bn_mul(to_parent(v), around);
    v->seen = picture_no;
    if (l.opacity <= 0) { v->area = none; return; }
    BnRect f = bn_view_frame(v);
    BnMatrix was = bn_gfx.world;
    bn_set_world(m);

    BnGroup *whole = NULL;
    BnBox all = {0, 0, 0, 0};
    float opacity = bn_gfx.opacity;
    if (l.opacity < 1 || l.blur > 0) {
        all = reach(v);
        v->area = in_window(bn_box_of(m, all));
        if (!bn_shows(all)) { bn_set_world(was); return; }
        whole = bn_group_begin(all);
        /* With too many inside of each other, each part of it is faded by itself. */
        if (!whole) bn_gfx.opacity *= l.opacity;
        m = bn_gfx.world;
        bn_control_apart(1);
    }

    BnBox box = {0, 0, f.w, f.h}, seen = bn_box_of(m, box), area = in_window(bn_box_of(m, own_reach(v, &l)));
    BOOL shown = !bn_empty(bn_overlap(seen, bn_gfx.clip));
    BnRound shape = outline_of(&l, f, 0), inner = bn_round_in(shape, l.border);
    BOOL opaque = (l.bg & 0xff) == 0xff;
    for (int i = l.n_shadows - 1; i >= 0; i--) if (!l.shadows[i].inset && f.w > 0 && f.h > 0) bn_shadow(&shape, &l.shadows[i], opaque);
    if (shown && (l.bg & 0xff || l.n_gradients)) {
        BnGeometry *g = bn_is_square(&shape) ? NULL : bn_round_shape(&shape, NULL);
        for (int i = l.n_gradients; i >= 0; i--) {
            BnBrush *made = i < l.n_gradients ? bn_gradient(&l.gradients[i], f.w, f.h) : NULL;
            BnBrush *b = made ? made : i == l.n_gradients && l.bg & 0xff ? bn_solid(l.bg) : NULL;
            if (!b) continue;
            if (g) bn_fill_shape(g, b);
            else bn_gfx.dc->v->FillRectangle(bn_gfx.dc, &box, b);
            BN_FREE(made);
        }
        BN_FREE(g);
        bn_control_cover(seen);
    }
    if (shown) {
        for (int i = l.n_shadows - 1; i >= 0; i--) if (l.shadows[i].inset) bn_inner_shadow(&inner, &l.shadows[i]);
        draw_border(shape, l.border_style, l.border, l.border_color);
        if (l.border_style != BN_LINE_NONE && !(l.bg & 0xff) && (l.border.top > 0 || l.border.right > 0 || l.border.bottom > 0 || l.border.left > 0)) bn_control_cover(seen);
    }

    BnBox own_clip = bn_gfx.clip;
    BnGroup *cut = NULL;
    BnGeometry *mask = NULL;
    BOOL inside_shown = TRUE;
    if (clips(v)) {
        if (bn_is_square(&inner) && straight(m)) {
            BnBox c = bn_overlap(own_clip, bn_box_of(m, inner.box));
            inside_shown = !bn_empty(c);
            if (inside_shown) bn_set_clip(c);
        } else {
            mask = bn_round_shape(&inner, NULL);
            inside_shown = bn_shows(inner.box);
            cut = mask && inside_shown ? bn_group_begin(inner.box) : NULL;
            if (!cut) BN_FREE(mask);
            if (!cut && inside_shown) bn_set_clip(bn_overlap(own_clip, bn_box_of(m, inner.box)));
        }
    }
    if (inside_shown) {
        BnMatrix here = bn_gfx.world;
        BnBox inside = bn_view_inside(v);
        if (v->para && f.w > 0) {
            /* The size was rounded to pixels after measuring; the lines must still break alike. */
            bn_para_draw(v->para, inside.left, inside.top, inside.right - inside.left + 0.6f, bn_ink());
            if (shown) bn_control_cover(seen);
            draw_link_ring(v, inside);
        }
        if (shown) {
            if (v->kind == BN_KIND_IMAGE) {
                draw_image(v, inside, &inner);
                bn_control_cover(seen);
            } else if (v->kind == BN_KIND_CANVAS && inside.right > inside.left && inside.bottom > inside.top) {
                bn_canvas_draw(v, inside);
                bn_control_cover(seen);
            } else if (v->kind == BN_KIND_INPUT) {
                bn_edit_draw(v, inside);
                bn_control_cover(seen);
            } else if (v->kind == BN_KIND_CONTROL) {
                bn_control_draw(v, inside);
            }
        }
        BnBox room = in_window(bn_box_of(here, inner.box));
        for (BnView *c = v->first; c; c = c->next) {
            paint(c, here, anew);
            area = unite(area, clips(v) ? bn_overlap(c->area, room) : c->area);
        }
        bn_set_world(here);
        if (v->kind == BN_KIND_SCROLL && shown) draw_bars(v);
    }
    if (cut) bn_group_end(cut, 1, mask, 0);
    else if (clips(v)) bn_set_clip(own_clip);
    bn_set_world(m);

    if (l.outline_width > 0 && l.outline_color & 0xff && l.outline_style != BN_LINE_NONE) {
        float t = l.outline_width;
        BnRound r = outline_of(&l, f, l.outline_offset + t);
        BnSides by = {t, t, t, t};
        uint32_t c[4] = {l.outline_color, l.outline_color, l.outline_color, l.outline_color};
        draw_border(r, l.outline_style, by, c);
    }
    if (l.opacity >= 1 && l.blur <= 0) v->area = area;
    if (whole) bn_group_end(whole, l.opacity, NULL, l.blur);
    if (l.opacity < 1 || l.blur > 0) bn_control_apart(-1);
    bn_gfx.opacity = opacity;
    bn_set_world(was);
}

static void paint_part(BnBox part, BOOL anew) {
    BnMatrix unit = {1, 0, 0, 1, 0, 0};
    doing = part;
    bn_set_clip(part);
    bn_fill_box(part, bn_ground() | 0xff);
    for (BnView *c = bn_host.stage->first; c; c = c->next) paint(c, unit, anew);
}

static BOOL paint_all(const RECT *changed, int n) {
    /* What covers a control is known only after everything is drawn, so a change of that is drawn
     * again. */
    for (int turn = 0; turn < 3; turn++) {
        if (turn && !bn_gfx_begin(bn_host.window, bn_host.width, bn_host.height, bn_host.scale)) return FALSE;
        picture_no++;
        bn_controls_begin();
        paint_part(window_box(), TRUE);
        BOOL again = bn_controls_settle() && turn < 2;
        /* A control that is drawn by now, or no longer, changes in all of its place. */
        if (again) n = 0;
        if (!bn_gfx_end(!again, changed, n)) return FALSE;
        if (!again) break;
    }
    bn_controls_place();
    return TRUE;
}

/* Paints what has changed. The window has two pictures, one that shows and one to paint on, so what
 * changed the time before is missing there, too. */
BOOL bn_paint(void) {
    RECT changed[MOST_PARTS];
    float s = bn_host.scale, much = 0;
    if (!bn_host.stage) return TRUE;
    BOOL ok = bn_gfx_begin(bn_host.window, bn_host.width, bn_host.height, s);
    if (!ok) { damage_is_all(); return FALSE; }
    if (!damage.all) find_damage();
    Parts now = damage, todo = damage;
    todo.all |= before.all || !bn_gfx_holds();
    for (int i = 0; i < before.n; i++) add_part(&todo, before.box[i]);
    if (!todo.all && !complete(&todo)) todo.all = TRUE;
    for (int i = 0; i < todo.n; i++) much += size_of(todo.box[i]) / size_of(window_box());
    for (int i = 0; i < now.n; i++) {
        const BnBox *b = &now.box[i];
        SetRect(&changed[i], (int)lroundf(b->left * s), (int)lroundf(b->top * s), (int)lroundf(b->right * s), (int)lroundf(b->bottom * s));
    }
    if (todo.all || much > 0.7f) {
        bn_painted = 1;
        ok = paint_all(changed, now.n);
    } else {
        bn_painted = much;
        for (int i = 0; i < todo.n; i++) paint_part(todo.box[i], FALSE);
        ok = bn_gfx_end(TRUE, changed, now.n);
    }
    damage_is_all(); /* clears what it knows of the views */
    damage.all = !ok;
    before = now;
    return ok;
}

UINT32 bn_picture_no(void) { return picture_no; }
