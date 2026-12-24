/* Ported from nsh crates/nsh-platform-windows/src/decor.rs, transition.rs and scroll.rs (Apache-2.0,
 * Copyright 2026 Longbridge), changed.
 *
 * A view of the Win32 host: its look, how it eases to a new one, where it is and what is under a
 * point. Children lie at the places the core worked out. */
#include "win32_host.h"
#include <math.h>

static UINT32 picture_no;

BnView *bn_view_make(uint64_t id, uint32_t kind, uint8_t role) {
    BnView *v = bn_alloc(sizeof *v);
    v->id = id;
    v->kind = kind;
    v->role = role;
    bn_look_plain(&v->look);
    bn_look_plain(&v->from);
    return v;
}

void bn_view_free(BnView *v) {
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
        bn_dirty();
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
    bn_dirty();
}

void bn_view_set_frame(BnView *v, BnRect frame, BnSides pad) {
    BnRect at = bn_view_frame(v);
    BnLook look = current_look(v);
    BOOL ease = memcmp(&frame, &v->frame, sizeof frame) != 0 && v->look.animated && v->look.animate & BN_ANIMATE_FRAME && can_ease(v);
    v->frame = frame;
    v->pad = pad;
    if (ease) ease_from(v, look, at);
    bn_dirty();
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
    bn_dirty();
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

/* From the view to the one that holds it. */
static BnMatrix to_parent(const BnView *v) {
    BnRect f = bn_view_frame(v);
    BnLook l = current_look(v);
    BnMatrix m = {1, 0, 0, 1, f.x, f.y};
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
    bn_dirty();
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
    for (BnView *s = v->parent; s; s = s->parent) {
        BnMatrix back;
        if (s->kind != BN_KIND_SCROLL || !bn_invert(bn_view_world(s), &back)) continue;
        BnRect f = bn_view_frame(v), sf = bn_view_frame(s);
        BnBox own = {0, 0, f.w, f.h}, b = bn_box_of(bn_mul(bn_view_world(v), back), own);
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
    float len = 0;
    for (int i = 1; i < n; i++) len += hypotf(way[i].x - way[i - 1].x, way[i].y - way[i - 1].y);
    if (!(len > 0)) return;
    /* The pattern is stretched a little so that it comes out even at the corners. */
    float unit = max(dots ? 2 * width : 6 * width, 0.25f), count = min(max(roundf(len / unit), 1), 1e6f), step = len / count, on = dots ? 0 : step / 2, first = dots ? step / 2 : step / 4;
    BnSink *s;
    BnGeometry *g = bn_path(&s);
    if (!g) return;
    if (dots) s->v->SetFillMode(s, BN_FILL_WINDING);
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
                    float r = width / 2;
                    BnRound dot = {{q.x - r, q.y - r, q.x + r, q.y + r}, {r, r, r, r}, {r, r, r, r}};
                    bn_add_round(s, &dot);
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
    s->v->Close(s);
    s->v->Release(s);
    if (dots) bn_fill_shape(g, bn_solid(color));
    else bn_gfx.dc->v->DrawGeometry(bn_gfx.dc, g, bn_solid(color), width, NULL);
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
        bn_fill_shape(g, bn_solid((ink & 0xffffff00) | (busy ? 0x99 : 0x55)));
        BN_FREE(g);
        bn_control_cover(bn_box_of(bn_gfx.world, t));
    }
}

/* The area that a view and what it holds can draw to, in the view. */
static BnBox reach(const BnView *v) {
    BnLook l = current_look(v);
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
    }
    if (!clips(v)) {
        for (const BnView *c = v->first; c; c = c->next) {
            if (c->look.hidden) continue;
            BnBox b = bn_box_of(to_parent(c), reach(c));
            r.left = min(r.left, b.left);
            r.top = min(r.top, b.top);
            r.right = max(r.right, b.right);
            r.bottom = max(r.bottom, b.bottom);
        }
    }
    float blur = l.blur * 3;
    r.left -= blur;
    r.top -= blur;
    r.right += blur;
    r.bottom += blur;
    return r;
}

static BOOL straight(BnMatrix m) { return m.b == 0 && m.c == 0; }

static void paint(BnView *v, BnMatrix around) {
    if (v->look.hidden) return;
    BnLook l = current_look(v);
    BnMatrix m = bn_mul(to_parent(v), around);
    v->world = m;
    v->seen = picture_no;
    if (l.opacity <= 0) return;
    BnRect f = bn_view_frame(v);
    BnMatrix was = bn_gfx.world;
    bn_set_world(m);

    BnGroup *whole = NULL;
    BnBox all = {0, 0, 0, 0};
    float opacity = bn_gfx.opacity;
    if (l.opacity < 1 || l.blur > 0) {
        all = reach(v);
        if (!bn_shows(all)) { bn_set_world(was); return; }
        whole = bn_group_begin(all);
        /* With too many inside of each other, each part of it is faded by itself. */
        if (!whole) bn_gfx.opacity *= l.opacity;
        m = bn_gfx.world;
        bn_control_apart(1);
    }

    BnBox box = {0, 0, f.w, f.h}, seen = bn_box_of(m, box);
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
        for (BnView *c = v->first; c; c = c->next) paint(c, here);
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
    if (whole) bn_group_end(whole, l.opacity, NULL, l.blur);
    if (l.opacity < 1 || l.blur > 0) bn_control_apart(-1);
    bn_gfx.opacity = opacity;
    bn_set_world(was);
}

BOOL bn_paint(void) {
    BnMatrix unit = {1, 0, 0, 1, 0, 0};
    if (!bn_host.stage) return TRUE;
    /* What covers a control is known only after everything is drawn, so a change of that is drawn
     * again. */
    for (int turn = 0; turn < 3; turn++) {
        if (!bn_gfx_begin(bn_host.window, bn_host.width, bn_host.height, bn_host.scale, bn_ground())) return FALSE;
        picture_no++;
        bn_controls_begin();
        for (BnView *c = bn_host.stage->first; c; c = c->next) paint(c, unit);
        BOOL again = bn_controls_settle() && turn < 2;
        if (!bn_gfx_end(!again)) return FALSE;
        if (!again) break;
    }
    bn_controls_place();
    return TRUE;
}

UINT32 bn_picture_no(void) { return picture_no; }
