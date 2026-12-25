/* Ported from nsh crates/nsh-platform-windows/src/canvas.rs (Apache-2.0, Copyright 2026 Longbridge),
 * changed.
 *
 * Replays a drawing with Direct2D. The operations are listed in native/wire.blood; what they mean is
 * what they mean for a canvas on the web.
 *
 * The result is kept until the drawing changes. Most drawings only put one thing over another, and
 * Direct2D does that by itself, with a group for each clip. As soon as a drawing mixes colors in
 * another way or clears inside of a clip it is started over, and from then on every step is taken
 * back from Direct2D and mixed here, pixel by pixel. */
#include "win32_host.h"
#include <math.h>

typedef struct { uint8_t kind; /* 0 solid, 1 linear, 2 radial, 3 conic */ uint32_t color; float v[6]; BnStop *stops; int n; } Paint;
typedef struct { char what; /* m, l, c, z */ BnPoint p[3]; } Step;

typedef struct {
    BnMatrix m;
    const Paint *fill, *stroke;
    float alpha, width, miter, dash_at;
    const float *dash;
    int n_dash;
    uint8_t cap, join, align_x, base_y, blend;
    float shadow_x, shadow_y, shadow_blur;
    uint32_t shadow;
    BnTextStyle font;
    int clips;      /* that were opened since it was saved */
    uint8_t *mask;  /* what the clips leave, one byte for each pixel; NULL for all */
} State;

typedef struct { BnGroup *group; BnGeometry *shape; BnMatrix base; } Clip;

typedef struct {
    float w, h;         /* points */
    int pw, ph;         /* pixels */
    State now, *saved;
    int n_saved, room_saved;
    Step *path;         /* with the matrix applied */
    int n_path, room_path;
    BnMatrix base;      /* from the drawing to the target */
    Clip *clips;
    int n_clips, room_clips, hidden; /* clips that leave nothing */
    void **owned;
    int n_owned, room_owned;

    BOOL exact, restart;
    BOOL waiting;       /* the target has steps that are not in `out` yet */
    BnBox drawn;        /* where those are, in points */
    BnPixmap out;
} Canvas;

/* Something to draw, in user space. */
typedef struct {
    enum { FILL, STROKE, TEXT, PICTURE } what;
    BnGeometry *shape;
    BnLayout *text;
    float x, y;
    BnBitmap *picture;
    BnBox from, to;
    const Paint *paint;
    BnMatrix m;
    IUnknown *style;
    BnBox reach;        /* in points of the drawing */
} Mark;

static const BnMatrix unit = {1, 0, 0, 1, 0, 0};

/* Memory that lasts until the drawing is done. */
static void *own(Canvas *c, void *p) {
    if (c->n_owned == c->room_owned) {
        c->room_owned = c->room_owned ? 2 * c->room_owned : 32;
        c->owned = realloc(c->owned, (size_t)c->room_owned * sizeof *c->owned);
        if (!c->owned) abort();
    }
    return c->owned[c->n_owned++] = p;
}

static uint32_t premultiplied(uint32_t color) {
    BnRgba k = bn_rgba(color);
    return (uint32_t)(k.a * 255 + 0.5f) << 24 | (uint32_t)(k.r * k.a * 255 + 0.5f) << 16 | (uint32_t)(k.g * k.a * 255 + 0.5f) << 8 | (uint32_t)(k.b * k.a * 255 + 0.5f);
}

/* A division by nothing in the app leaves numbers that Direct2D stumbles over, or never comes to an
 * end with. */
static float within(float x, float most) { return x > -most && x < most ? x : x >= most ? most : x <= -most ? -most : 0; }
static float number(BnIn *in) { return within(bn_f32(in), 1e9f); }
/* A number as it was written. `bn_f32` reads what is no number as 0, which here is one. */
static float stated(BnIn *in) {
    float raw = 0;
    if (in->end - in->p >= 4) memcpy(&raw, in->p, 4);
    float read = number(in);
    return raw != raw ? raw : read;
}

/* A point of the path, with the matrix applied, in points. */
static BnPoint point(BnMatrix m, float x, float y) {
    BnPoint p = bn_apply_to(m, x, y);
    p.x = bn_snap(within(p.x, 1e7f));
    p.y = bn_snap(within(p.y, 1e7f));
    return p;
}

/* ---- the path ---- */

static Step *add(Canvas *c, char what) {
    if (c->n_path == c->room_path) {
        c->room_path = c->room_path ? 2 * c->room_path : 64;
        c->path = realloc(c->path, (size_t)c->room_path * sizeof *c->path);
        if (!c->path) abort();
    }
    Step *s = &c->path[c->n_path++];
    memset(s, 0, sizeof *s);
    s->what = what;
    return s;
}

/* Where the path is, with the matrix applied. */
static BOOL current(const Canvas *c, BnPoint *p) {
    if (!c->n_path) return FALSE;
    const Step *s = &c->path[c->n_path - 1];
    if (s->what == 'z') {
        for (int i = c->n_path - 1; i >= 0; i--) if (c->path[i].what == 'm') { *p = c->path[i].p[0]; return TRUE; }
        return FALSE;
    }
    *p = s->p[s->what == 'c' ? 2 : 0];
    return TRUE;
}

/* A figure goes on from where the closed one before it started. */
static void open_figure(Canvas *c, BnPoint first) {
    BnPoint at = first;
    if (c->n_path && c->path[c->n_path - 1].what != 'z') return;
    current(c, &at);
    add(c, 'm')->p[0] = at;
}

static void move_to(Canvas *c, float x, float y) { add(c, 'm')->p[0] = point(c->now.m, x, y); }
static void line_to(Canvas *c, float x, float y) {
    BnPoint p = point(c->now.m, x, y);
    BOOL some = c->n_path > 0;
    open_figure(c, p);
    if (some) add(c, 'l')->p[0] = p;
}
static void curve_to(Canvas *c, BnPoint a, BnPoint b, BnPoint to) {
    open_figure(c, a);
    Step *s = add(c, 'c');
    s->p[0] = a;
    s->p[1] = b;
    s->p[2] = to;
}
static void close_path(Canvas *c) { if (c->n_path && c->path[c->n_path - 1].what != 'z') add(c, 'z'); }

static void quad_to(Canvas *c, float cx, float cy, float x, float y) {
    BnPoint k = point(c->now.m, cx, cy), to = point(c->now.m, x, y), from = k;
    current(c, &from);
    BnPoint a = {from.x + (k.x - from.x) * 2 / 3, from.y + (k.y - from.y) * 2 / 3}, b = {to.x + (k.x - to.x) * 2 / 3, to.y + (k.y - to.y) * 2 / 3};
    open_figure(c, from);
    curve_to(c, a, b, to);
}

/* Part of an ellipse, from the angle `a` to `b`, with a line to its start. */
static void arc(Canvas *c, float x, float y, float rx, float ry, float turn, double a, double b, BOOL back) {
    const double full = 2 * 3.14159265358979323846;
    double by = b - a;
    if (rx < 0 || ry < 0) return;
    if (back) by = by <= -full ? -full : by - full * ceil(by / full);
    else by = by >= full ? full : by - full * floor(by / full);
    BnMatrix m = c->now.m;
    float co = cosf(turn), si = sinf(turn);
    BnMatrix e = {rx * co, rx * si, -ry * si, ry * co, x, y};
    m = bn_mul(e, m);
    BnPoint from = point(m, (float)cos(a), (float)sin(a));
    BOOL some = c->n_path > 0;
    open_figure(c, from);
    if (some) add(c, 'l')->p[0] = from;
    int parts = (int)ceil(fabs(by) / (full / 4) - 1e-6);
    double step = parts ? by / parts : 0, k = 4.0 / 3 * tan(step / 4);
    for (int i = 0; i < parts; i++) {
        double p = a + step * i, q = p + step;
        curve_to(c, point(m, (float)(cos(p) - k * sin(p)), (float)(sin(p) + k * cos(p))), point(m, (float)(cos(q) + k * sin(q)), (float)(sin(q) - k * cos(q))), point(m, (float)cos(q), (float)sin(q)));
    }
}

/* A line and an arc that touches both the line to (x1, y1) and the one from there to (x2, y2). */
static void arc_to(Canvas *c, float x1, float y1, float x2, float y2, float r) {
    BnPoint at = {x1, y1};
    BnMatrix back;
    if (current(c, &at) && bn_invert(c->now.m, &back)) at = bn_apply_to(back, at.x, at.y);
    double ax = at.x - x1, ay = at.y - y1, bx = x2 - x1, by = y2 - y1, la = hypot(ax, ay), lb = hypot(bx, by), cross = ax * by - ay * bx;
    if (r <= 0 || la == 0 || lb == 0 || fabs(cross) < 1e-9 * la * lb) { line_to(c, x1, y1); return; }
    double half = acos(min(max((ax * bx + ay * by) / (la * lb), -1), 1)) / 2, t = r / tan(half), k = r / sin(half);
    double mx = ax / la + bx / lb, my = ay / la + by / lb, lm = hypot(mx, my), cx = x1 + mx / lm * k, cy = y1 + my / lm * k;
    double sx = x1 + ax / la * t, sy = y1 + ay / la * t, ex = x1 + bx / lb * t, ey = y1 + by / lb * t;
    arc(c, (float)cx, (float)cy, r, r, 0, atan2(sy - cy, sx - cx), atan2(ey - cy, ex - cx), cross > 0);
}

static void rectangle(Canvas *c, BnRect r) {
    move_to(c, r.x, r.y);
    line_to(c, r.x + r.w, r.y);
    line_to(c, r.x + r.w, r.y + r.h);
    line_to(c, r.x, r.y + r.h);
    close_path(c);
}

static void round_rectangle(Canvas *c, BnRect r, const float q[4]) {
    /* As the canvas does it: all radii shrink by one share until no two of them overlap on a side. A negative
     * width or height mirrors the box, with its corners. */
    float wide = fabsf(r.w), high = fabsf(r.h), sx = r.w < 0 ? -1.0f : 1.0f, sy = r.h < 0 ? -1.0f : 1.0f, share = 1, k = 0.5522847498f;
    float n[4];
    for (int i = 0; i < 4; i++) n[i] = max(q[i], 0);
    const float sides[4] = {n[0] + n[1], n[2] + n[3], n[0] + n[3], n[1] + n[2]}, room[4] = {wide, wide, high, high};
    for (int i = 0; i < 4; i++) if (sides[i] > 0) share = min(share, room[i] / sides[i]);
    /* Each corner with the directions of the sides that come to it and leave it, from the top right. */
    const struct { float x, y, ax, ay, bx, by; int i; } corners[4] = {
        {wide, 0, -1, 0, 0, 1, 1}, {wide, high, 0, -1, -1, 0, 2}, {0, high, 1, 0, 0, -1, 3}, {0, 0, 0, 1, 1, 0, 0}};
    for (int i = 0; i < 4; i++) {
        float m = n[corners[i].i] * share, x = corners[i].x, y = corners[i].y, f = m * (1 - k);
        float x0 = r.x + sx * (x + corners[i].ax * m), y0 = r.y + sy * (y + corners[i].ay * m), x1 = r.x + sx * (x + corners[i].bx * m), y1 = r.y + sy * (y + corners[i].by * m);
        if (i) line_to(c, x0, y0); else move_to(c, x0, y0);
        if (m > 0) curve_to(c, point(c->now.m, r.x + sx * (x + corners[i].ax * f), r.y + sy * (y + corners[i].ay * f)),
                            point(c->now.m, r.x + sx * (x + corners[i].bx * f), r.y + sy * (y + corners[i].by * f)), point(c->now.m, x1, y1));
    }
    close_path(c);
}

/* ---- shapes ---- */

static BnPoint through(BnMatrix m, BnPoint p) {
    p = bn_apply_to(m, p.x, p.y);
    p.x = within(p.x, 1e9f);
    p.y = within(p.y, 1e9f);
    return p;
}

static BnGeometry *finish(BnGeometry *g, BnSink *s) {
    HRESULT hr = s->v->Close(s);
    s->v->Release(s);
    if (FAILED(hr)) BN_FREE(g);
    return g;
}

/* A figure that is only drawn along its line. Nothing has to be worked out for its inside then, which
 * may take long where a path crosses itself often. */
enum { HOLLOW = 1 };

/* What all points of the path lie in, those that only bend it too. */
static BnBox path_box(const Canvas *c) {
    BnBox b = {1e9f, 1e9f, -1e9f, -1e9f};
    for (int i = 0; i < c->n_path; i++) {
        const Step *p = &c->path[i];
        for (int k = p->what == 'c' ? 3 : p->what == 'm' || p->what == 'l' ? 1 : 0; k--;) {
            BnBox at = {min(b.left, p->p[k].x), min(b.top, p->p[k].y), max(b.right, p->p[k].x), max(b.bottom, p->p[k].y)};
            b = at;
        }
    }
    return b;
}

/* A curve as straight lines, short ones only where it can be seen. */
static void bend(BnSink *s, BnMatrix back, BnBox seen, const BnPoint p[4], int deep) {
    BnBox hull = {min(min(p[0].x, p[1].x), min(p[2].x, p[3].x)), min(min(p[0].y, p[1].y), min(p[2].y, p[3].y)),
        max(max(p[0].x, p[1].x), max(p[2].x, p[3].x)), max(max(p[0].y, p[1].y), max(p[2].y, p[3].y))};
    double x = p[3].x - p[0].x, y = p[3].y - p[0].y, off = 0;
    for (int i = 1; i < 3; i++) off = max(off, fabs((p[i].x - p[0].x) * y - (p[i].y - p[0].y) * x));
    BOOL beside = hull.right < seen.left || hull.left > seen.right || hull.bottom < seen.top || hull.top > seen.bottom;
    if (!deep || beside || off <= 0.05 * hypot(x, y)) { s->v->AddLine(s, through(back, p[3])); return; }
    BnPoint q[3], r[2], m;
    for (int i = 0; i < 3; i++) { q[i].x = (p[i].x + p[i + 1].x) / 2; q[i].y = (p[i].y + p[i + 1].y) / 2; }
    for (int i = 0; i < 2; i++) { r[i].x = (q[i].x + q[i + 1].x) / 2; r[i].y = (q[i].y + q[i + 1].y) / 2; }
    m.x = (r[0].x + r[1].x) / 2;
    m.y = (r[0].y + r[1].y) / 2;
    BnPoint first[4] = {p[0], q[0], r[0], m}, second[4] = {m, r[1], q[2], p[3]};
    bend(s, back, seen, first, deep - 1);
    bend(s, back, seen, second, deep - 1);
}

/* The path as a shape in user space. `reach` is how far beside the drawing it can still be seen. */
static BnGeometry *shape_of(const Canvas *c, BnMatrix back, BOOL even_odd, BOOL line, float reach) {
    BnSink *s;
    BnGeometry *g = bn_path(&s);
    if (!g) return NULL;
    s->v->SetFillMode(s, even_odd ? BN_FILL_EVEN_ODD : BN_FILL_WINDING);
    BOOL open = FALSE;
    /* Curves that go far beyond the drawing are too much for some versions of Direct2D. */
    BnBox all = path_box(c), seen = {-reach, -reach, c->w + reach, c->h + reach};
    float room = 8 * (c->w + c->h + reach);
    BOOL far_off = !line && (all.left < -room || all.top < -room || all.right > room || all.bottom > room);
    BnPoint last = {0, 0}, start = {0, 0};
    for (int i = 0; i < c->n_path; i++) {
        const Step *p = &c->path[i];
        if (p->what == 'm') {
            start = p->p[0];
            if (open) s->v->EndFigure(s, 0);
            /* Nothing follows, or another start does. */
            open = i + 1 < c->n_path && c->path[i + 1].what != 'm';
            if (open) s->v->BeginFigure(s, through(back, p->p[0]), line ? HOLLOW : 0);
        } else if (p->what == 'l') {
            s->v->AddLine(s, through(back, p->p[0]));
        } else if (p->what == 'c' && far_off) {
            BnPoint of[4] = {last, p->p[0], p->p[1], p->p[2]};
            bend(s, back, seen, of, 14);
        } else if (p->what == 'c') {
            BnBezier b = {through(back, p->p[0]), through(back, p->p[1]), through(back, p->p[2])};
            s->v->AddBezier(s, &b);
        } else if (open) {
            s->v->EndFigure(s, 1);
            open = FALSE;
        }
        last = p->what == 'm' || p->what == 'l' ? p->p[0] : p->what == 'c' ? p->p[2] : start;
    }
    if (open) s->v->EndFigure(s, 0);
    return finish(g, s);
}

/* Walks along the path and starts a new figure for each dash. A drawing may have a line that goes far
 * beyond the canvas, so only the dashes that can be seen are made, and not more than `room`. */
typedef struct { BnSink *to; const float *dash; int n, at, room; double left, all; BOOL on, open; BnPoint last; BnBox seen; } Dasher;

static void dash_end(Dasher *d) {
    if (d->open) d->to->v->EndFigure(d->to, 0);
    d->open = FALSE;
}
static void dash_next(Dasher *d) {
    d->at = (d->at + 1) % d->n;
    d->on = !d->on;
    d->left = d->dash[d->at];
}
/* Goes on by `len` without drawing. */
static void dash_skip(Dasher *d, double len, BnPoint to) {
    if (len <= 0) return;
    dash_end(d);
    d->last = to;
    if (d->room <= 0) return;
    for (len = fmod(len, d->all); len >= d->left; dash_next(d)) len -= d->left;
    d->left -= len;
}

/* The part of a line that lies in the box, as shares of its length. */
static BOOL seen_part(BnBox b, BnPoint from, double dx, double dy, double *t0, double *t1) {
    const double way[4] = {-dx, dx, -dy, dy}, room[4] = {(double)from.x - b.left, (double)b.right - from.x, (double)from.y - b.top, (double)b.bottom - from.y};
    *t0 = 0;
    *t1 = 1;
    for (int i = 0; i < 4; i++) {
        if (way[i] == 0) { if (room[i] < 0) return FALSE; continue; }
        double t = room[i] / way[i];
        if (way[i] < 0) *t0 = max(*t0, t); else *t1 = min(*t1, t);
    }
    return *t0 < *t1;
}

static void dash_line(Dasher *d, BnPoint to) {
    BnPoint from = d->last;
    double dx = (double)to.x - from.x, dy = (double)to.y - from.y, len = hypot(dx, dy), t0, t1;
    if (!(len > 0)) return;
    if (!seen_part(d->seen, from, dx, dy, &t0, &t1)) { dash_skip(d, len, to); return; }
    double done = t0 * len, end = t1 * len;
    BnPoint at = {(float)(from.x + dx * t0), (float)(from.y + dy * t0)};
    dash_skip(d, done, at);
    while (done < end) {
        double by = min(d->left, end - done);
        done += by;
        d->left -= by;
        BnPoint p = {(float)(from.x + dx * done / len), (float)(from.y + dy * done / len)};
        if (d->on) {
            if (!d->open) d->to->v->BeginFigure(d->to, d->last, HOLLOW);
            d->open = TRUE;
            d->to->v->AddLine(d->to, p);
        }
        d->last = p;
        while (d->left <= 0) {
            dash_end(d);
            dash_next(d);
            /* From here on it is one line. */
            if (--d->room <= 0) { d->on = TRUE; d->left = INFINITY; }
        }
    }
    if (t1 < 1) dash_skip(d, len - end, to);
    d->last = to;
}

static void dash_start(Dasher *d, const State *s, BnPoint at) {
    dash_end(d);
    d->last = at;
    if (d->room <= 0) return;
    d->at = 0;
    d->on = TRUE;
    double skip = fmod(s->dash_at, d->all);
    if (skip < 0) skip += d->all;
    while (skip >= d->dash[d->at] && (skip > 0 || d->dash[d->at] <= 0)) {
        skip -= d->dash[d->at];
        d->at = (d->at + 1) % d->n;
        d->on = !d->on;
    }
    d->left = d->dash[d->at] - skip;
}

/* `reach` is how far the line and its shadow go beyond the path, in points of the drawing. */
static BnGeometry *dashed(const Canvas *c, BnMatrix back, float size, float reach) {
    const State *now = &c->now;
    double all = 0;
    for (int i = 0; i < now->n_dash; i++) all += now->dash[i];
    /* So short that nobody can tell it from a line. */
    if (all * size < 0.05) return shape_of(c, back, FALSE, TRUE, 0);
    BnBox seen = {-reach, -reach, c->w + reach, c->h + reach};
    BnSink *s;
    BnGeometry *g = bn_path(&s);
    if (!g) return NULL;
    Dasher d;
    memset(&d, 0, sizeof d);
    d.to = s;
    d.dash = now->dash;
    d.n = now->n_dash;
    d.all = all;
    d.room = 20000; /* more than fit into a window, and time grows with their square in some versions of Direct2D */
    d.seen = bn_box_of(back, seen);
    BnPoint start = {0, 0};
    for (int i = 0; i < c->n_path; i++) {
        const Step *p = &c->path[i];
        if (p->what == 'm') {
            start = through(back, p->p[0]);
            dash_start(&d, now, start);
        } else if (p->what == 'l') {
            dash_line(&d, through(back, p->p[0]));
        } else if (p->what == 'c') {
            BnPoint a = d.last, b = through(back, p->p[0]), e = through(back, p->p[1]), z = through(back, p->p[2]);
            float len = hypotf(b.x - a.x, b.y - a.y) + hypotf(e.x - b.x, e.y - b.y) + hypotf(z.x - e.x, z.y - e.y);
            int parts = (int)min(max(ceilf(len * size / 2), 4), 400);
            for (int k = 1; k <= parts; k++) {
                float t = (float)k / (float)parts, u = 1 - t, w0 = u * u * u, w1 = 3 * u * u * t, w2 = 3 * u * t * t, w3 = t * t * t;
                BnPoint q = {w0 * a.x + w1 * b.x + w2 * e.x + w3 * z.x, w0 * a.y + w1 * b.y + w2 * e.y + w3 * z.y};
                dash_line(&d, q);
            }
        } else {
            dash_line(&d, start);
        }
    }
    dash_end(&d);
    return finish(g, s);
}

static IUnknown *line_style(const State *s) {
    /* Kept, as most lines of most drawings are alike. */
    static struct { BnStroke key; IUnknown *style; } known[8];
    static int next;
    static const UINT32 caps[] = {BN_CAP_FLAT, BN_CAP_ROUND, BN_CAP_SQUARE}, joins[] = {BN_JOIN_MITER_OR_BEVEL, BN_JOIN_ROUND, BN_JOIN_BEVEL};
    UINT32 cap = caps[min(s->cap, 2)];
    BnStroke k = {cap, cap, cap, joins[min(s->join, 2)], max(s->miter, 1), BN_DASH_SOLID, 0};
    for (int i = 0; i < (int)ARRAYSIZE(known); i++) if (known[i].style && memcmp(&known[i].key, &k, sizeof k) == 0) return known[i].style;
    IUnknown *made = NULL;
    if (FAILED(bn_gfx.factory->v->CreateStrokeStyle(bn_gfx.factory, &k, NULL, 0, &made))) return NULL;
    if (known[next].style) IUnknown_Release(known[next].style);
    known[next].key = k;
    known[next].style = made;
    next = (next + 1) % (int)ARRAYSIZE(known);
    return made;
}

/* ---- paints ---- */

/* The color of two circles' gradient at a point, or FALSE beyond its reach: that of the largest
 * circle between them, and past them, that goes through the point. */
static BOOL between(const float v[6], float x, float y, float *at) {
    double dx = v[3] - v[0], dy = v[4] - v[1], dr = v[5] - v[2], px = x - v[0], py = y - v[1];
    double a = dx * dx + dy * dy - dr * dr, b = px * dx + py * dy + v[2] * dr, c = px * px + py * py - (double)v[2] * v[2];
    double found[2];
    if (fabs(a) < 1e-9) {
        if (b == 0) return FALSE;
        found[0] = found[1] = c / (2 * b);
    } else {
        double root = b * b - a * c;
        if (root < 0) return FALSE;
        root = sqrt(root);
        found[0] = max((b + root) / a, (b - root) / a);
        found[1] = min((b + root) / a, (b - root) / a);
    }
    for (int i = 0; i < 2; i++) if (v[2] + found[i] * dr >= 0) { *at = (float)found[i]; return TRUE; }
    return FALSE;
}

/* Works out the pixels of what Direct2D has no brush for. */
static BnBrush *pixel_brush(const Canvas *c, const Paint *p, BnMatrix m, BnBox reach) {
    float s = bn_gfx.scale;
    BnBox all = {0, 0, c->w, c->h}, b = bn_overlap(reach, all);
    BnMatrix back;
    if (bn_empty(b) || !bn_invert(m, &back)) return NULL;
    int x0 = (int)floorf(b.left * s), y0 = (int)floorf(b.top * s);
    BnPixmap px;
    px.w = (int)ceilf(b.right * s) - x0;
    px.h = (int)ceilf(b.bottom * s) - y0;
    px.bits = bn_alloc((size_t)px.w * (size_t)px.h * 4);
    for (int y = 0; y < px.h; y++) {
        for (int x = 0; x < px.w; x++) {
            BnPoint at = bn_apply_to(back, ((float)(x0 + x) + 0.5f) / s, ((float)(y0 + y) + 0.5f) / s);
            float t = 0;
            if (p->kind == 3) {
                t = (atan2f(at.y - p->v[2], at.x - p->v[1]) - p->v[0]) / 6.2831853f;
                t -= floorf(t);
            } else if (!between(p->v, at.x, at.y, &t)) {
                continue;
            }
            px.bits[(size_t)y * (size_t)px.w + (size_t)x] = premultiplied(bn_color_at(p->stops, p->n, t));
        }
    }
    BnBitmap *map = bn_bitmap(&px, px.w, px.h, 0);
    free(px.bits);
    if (!map) return NULL;
    BnMatrix place = {1, 0, 0, 1, (float)x0 / s, (float)y0 / s};
    BnBitmapBrushProps bp = {0, 0, BN_INTERPOLATE_LINEAR};
    BnBrushProps props = {bn_gfx.opacity, bn_mul(place, back)};
    BnBrush *brush = NULL;
    bn_gfx.dc->v->CreateBitmapBrush1(bn_gfx.dc, map, &bp, &props, &brush);
    BN_FREE(map);
    return brush;
}

/* The brush is the caller's to release if `mine` is set. */
static BnBrush *brush_of(const Canvas *c, const Paint *p, BnMatrix m, BnBox reach, BOOL *mine) {
    *mine = FALSE;
    if (p->kind == 0) return p->color & 0xff ? bn_solid(p->color) : NULL;
    if (!p->n) return NULL;
    *mine = TRUE;
    if (p->kind == 1) return p->v[0] == p->v[2] && p->v[1] == p->v[3] ? NULL : bn_stops_brush(0, p->v, p->stops, p->n);
    if (p->kind == 2) {
        const float *v = p->v;
        float away = hypotf(v[0] - v[3], v[1] - v[4]);
        /* Direct2D has one circle, and a point in it that the colors start from. */
        if (v[5] > v[2] && (away == 0 || (v[2] == 0 && away < v[5]))) {
            float q[6] = {v[3], v[4], v[0] - v[3], v[1] - v[4], v[5], v[5]};
            BnStop *s = bn_alloc((size_t)p->n * sizeof *s);
            for (int i = 0; i < p->n; i++) {
                s[i].color = p->stops[i].color;
                s[i].at = (v[2] + p->stops[i].at * (v[5] - v[2])) / v[5];
            }
            BnBrush *b = bn_stops_brush(1, q, s, p->n);
            free(s);
            return b;
        }
    }
    return pixel_brush(c, p, m, reach);
}

/* ---- marks ---- */

/* Notes that something was drawn there. */
static void note(Canvas *c, BnBox b) {
    if (!c->waiting) { c->drawn = b; c->waiting = TRUE; return; }
    BnBox all = {min(c->drawn.left, b.left), min(c->drawn.top, b.top), max(c->drawn.right, b.right), max(c->drawn.bottom, b.bottom)};
    c->drawn = all;
}

static void draw_mark(const Canvas *c, const Mark *k, float alpha) {
    BnDc *dc = bn_gfx.dc;
    bn_gfx.opacity = alpha;
    bn_set_world(bn_mul(k->m, c->base));
    if (k->what == PICTURE) {
        dc->v->DrawBitmap1(dc, k->picture, &k->to, alpha, BN_INTERPOLATE_LINEAR, &k->from, NULL);
    } else {
        BOOL mine;
        BnBrush *b = brush_of(c, k->paint, k->m, k->reach, &mine);
        if (b && k->what == FILL) dc->v->FillGeometry(dc, k->shape, b, NULL);
        if (b && k->what == STROKE) dc->v->DrawGeometry(dc, k->shape, b, c->now.width, k->style);
        if (b && k->what == TEXT) bn_line_draw(k->text, k->x, k->y, b);
        if (mine) BN_FREE(b);
    }
    bn_set_world(c->base);
    bn_gfx.opacity = 1;
}

/* The mark in one color and blurred. The offset does not follow the matrix. */
static void draw_shadow(Canvas *c, const Mark *k) {
    const State *now = &c->now;
    float s = bn_gfx.scale, deviation = max(now->shadow_blur, 0) / 2, edge = 3 * deviation + 1;
    if (!(now->shadow & 0xff) || now->alpha <= 0 || (now->shadow_blur <= 0 && now->shadow_x == 0 && now->shadow_y == 0)) return;
    /* What can throw a shadow into the drawing. */
    BnBox near_by = {-now->shadow_x - edge, -now->shadow_y - edge, c->w - now->shadow_x + edge, c->h - now->shadow_y + edge}, b = bn_overlap(k->reach, near_by);
    if (bn_empty(b)) return;
    int x0 = (int)floorf((b.left - edge) * s), y0 = (int)floorf((b.top - edge) * s), w = (int)ceilf((b.right + edge) * s) - x0, h = (int)ceilf((b.bottom + edge) * s) - y0;
    BnBitmap *apart = bn_bitmap(NULL, w, h, BN_BITMAP_TARGET);
    if (!apart) return;
    BnGroup *g = bn_group_on(apart, w, h);
    Canvas moved = *c;
    BnMatrix to = {1, 0, 0, 1, (float)-x0 / s, (float)-y0 / s};
    moved.base = to;
    draw_mark(&moved, k, 1);
    BnPixmap p;
    RECT all = {0, 0, w, h};
    BOOL ok = bn_read_target(all, &p);
    bn_group_leave(g);
    BN_FREE(apart);
    if (!ok) return;
    BnRgba ink = bn_rgba(now->shadow);
    uint32_t shade[256];
    for (int i = 0; i < 256; i++) {
        float a = ink.a * (float)i;
        shade[i] = (uint32_t)(a + 0.5f) << 24 | (uint32_t)(ink.r * a + 0.5f) << 16 | (uint32_t)(ink.g * a + 0.5f) << 8 | (uint32_t)(ink.b * a + 0.5f);
    }
    for (size_t i = 0; i < (size_t)w * (size_t)h; i++) p.bits[i] = shade[p.bits[i] >> 24];
    if (deviation > 0) bn_blur(&p, deviation * s);
    BnBitmap *made = bn_bitmap(&p, w, h, 0);
    free(p.bits);
    BnBox at = {(float)x0 / s + now->shadow_x, (float)y0 / s + now->shadow_y, (float)(x0 + w) / s + now->shadow_x, (float)(y0 + h) / s + now->shadow_y};
    bn_set_world(c->base);
    if (made) bn_gfx.dc->v->DrawBitmap(bn_gfx.dc, made, &at, now->alpha, BN_INTERPOLATE_LINEAR, NULL);
    if (c->exact) note(c, at);
    BN_FREE(made);
}

/* ---- mixing pixel by pixel ---- */

static float mix_channel(int mode, float s, float d) {
    switch (mode) {
    case 11: return s * d;
    case 12: return s + d - s * d;
    case 13: return d <= 0.5f ? 2 * s * d : 1 - 2 * (1 - s) * (1 - d);
    case 14: return min(s, d);
    case 15: return max(s, d);
    case 16: return d <= 0 ? 0 : s >= 1 ? 1 : min(d / (1 - s), 1);
    case 17: return d >= 1 ? 1 : s <= 0 ? 0 : 1 - min((1 - d) / s, 1);
    case 18: return s <= 0.5f ? 2 * s * d : 1 - 2 * (1 - s) * (1 - d);
    case 19:
        if (s <= 0.5f) return d - (1 - 2 * s) * d * (1 - d);
        return d + (2 * s - 1) * ((d <= 0.25f ? ((16 * d - 12) * d + 4) * d : sqrtf(d)) - d);
    case 20: return fabsf(s - d);
    default: return s + d - 2 * s * d;
    }
}

static float light(const float c[3]) { return 0.3f * c[0] + 0.59f * c[1] + 0.11f * c[2]; }
static float strength(const float c[3]) { return max(max(c[0], c[1]), c[2]) - min(min(c[0], c[1]), c[2]); }

static void set_light(float c[3], float l) {
    float by = l - light(c);
    for (int i = 0; i < 3; i++) c[i] += by;
    float at = light(c), lo = min(min(c[0], c[1]), c[2]), hi = max(max(c[0], c[1]), c[2]);
    for (int i = 0; i < 3 && lo < 0; i++) c[i] = at + (c[i] - at) * at / (at - lo);
    for (int i = 0; i < 3 && hi > 1; i++) c[i] = at + (c[i] - at) * (1 - at) / (hi - at);
}
static void set_strength(float c[3], float to) {
    float lo = min(min(c[0], c[1]), c[2]), by = strength(c);
    for (int i = 0; i < 3; i++) c[i] = by > 0 ? (c[i] - lo) * to / by : 0;
}

/* 22 hue, 23 saturation, 24 color, 25 luminosity: some of it from the one, the rest from the other. */
static void mix_color(int mode, const float s[3], const float d[3], float out[3]) {
    const float *from = mode == 23 || mode == 25 ? d : s;
    float c[3] = {from[0], from[1], from[2]};
    if (mode == 22) set_strength(c, strength(d));
    if (mode == 23) set_strength(c, strength(s));
    set_light(c, light(mode == 25 ? s : d));
    memcpy(out, c, sizeof c);
}

/* Premultiplied colors, alpha last. */
static void blend(int mode, const float s[4], float d[4]) {
    float sa = s[3], da = d[3], a = 0, b = 0;
    switch (mode) {
    case 0: a = 1; b = 1 - sa; break;
    case 1: a = da; break;
    case 2: a = 1 - da; break;
    case 3: a = da; b = 1 - sa; break;
    case 4: a = 1 - da; b = 1; break;
    case 5: b = sa; break;
    case 6: b = 1 - sa; break;
    case 7: a = 1 - da; b = sa; break;
    case 8: a = b = 1; break;
    case 9: a = 1; break;
    case 10: a = 1 - da; b = 1 - sa; break;
    default: {
        float sc[3] = {0, 0, 0}, dc[3] = {0, 0, 0}, m[3];
        for (int i = 0; i < 3; i++) {
            if (sa > 0) sc[i] = s[i] / sa;
            if (da > 0) dc[i] = d[i] / da;
        }
        if (mode >= 22) mix_color(mode, sc, dc, m);
        else for (int i = 0; i < 3; i++) m[i] = mix_channel(mode, sc[i], dc[i]);
        for (int i = 0; i < 3; i++) d[i] = (1 - sa) * d[i] + (1 - da) * s[i] + sa * da * m[i];
        d[3] = sa + da - sa * da;
        return;
    }
    }
    for (int i = 0; i < 4; i++) d[i] = min(a * s[i] + b * d[i], 1);
}

/* These change what is there where nothing is drawn, too. */
static BOOL everywhere(int mode) { return mode == 1 || mode == 2 || mode == 5 || mode == 7 || mode == 9; }

static void clear_target(void) {
    BnRgba none = {0, 0, 0, 0};
    bn_gfx.dc->v->Clear(bn_gfx.dc, &none);
}

/* The whole pixels that a part of the drawing touches. */
static RECT pixels(const Canvas *c, BnBox b) {
    float s = bn_gfx.scale, w = (float)c->pw, h = (float)c->ph;
    RECT r = {(LONG)min(max(floorf(b.left * s) - 1, 0), w), (LONG)min(max(floorf(b.top * s) - 1, 0), h), (LONG)min(max(ceilf(b.right * s) + 1, 0), w), (LONG)min(max(ceilf(b.bottom * s) + 1, 0), h)};
    return r;
}

/* Takes what is on the target and mixes it into the result. */
static void take(Canvas *c, int mode) {
    BnPixmap p;
    RECT all = {0, 0, c->pw, c->ph}, part = everywhere(mode) ? all : pixels(c, c->drawn);
    c->waiting = FALSE;
    if (part.left >= part.right || part.top >= part.bottom || !bn_read_target(part, &p)) { clear_target(); return; }
    const uint8_t *mask = c->now.mask;
    BOOL rest = everywhere(mode);
    for (int y = 0; y < p.h; y++) for (int x = 0; x < p.w; x++) {
        size_t i = (size_t)(part.top + y) * (size_t)c->pw + (size_t)(part.left + x);
        uint32_t from = p.bits[(size_t)y * (size_t)p.w + (size_t)x], was = c->out.bits[i];
        if ((!from && !rest) || (mask && !mask[i])) continue;
        if (mode == 0 && from >> 24 == 255 && (!mask || mask[i] == 255)) { c->out.bits[i] = from; continue; }
        float s[4], d[4], d0[4];
        for (int k = 0; k < 4; k++) {
            s[k] = (float)((from >> (8 * k)) & 0xff) / 255;
            d0[k] = d[k] = (float)((was >> (8 * k)) & 0xff) / 255;
        }
        /* In the order red, green, blue for the weights of the colors. */
        float t = s[0]; s[0] = s[2]; s[2] = t;
        t = d[0]; d[0] = d[2]; d[2] = t;
        blend(mode, s, d);
        t = d[0]; d[0] = d[2]; d[2] = t;
        float part = mask ? (float)mask[i] / 255 : 1;
        uint32_t out = 0;
        for (int k = 0; k < 4; k++) out |= (uint32_t)(min(max(d0[k] + (d[k] - d0[k]) * part, 0), 1) * 255 + 0.5f) << (8 * k);
        c->out.bits[i] = out;
    }
    free(p.bits);
    clear_target();
}

static void settle(Canvas *c) { if (c->waiting) take(c, 0); }

/* Draws a mark the way the state asks for. Releases it. */
static void emit(Canvas *c, Mark *k) {
    int mode = c->now.blend;
    if (mode && !c->exact) c->restart = TRUE;
    if (!c->restart && !(c->hidden && !c->exact)) {
        if (mode) settle(c);
        if (c->exact) note(c, k->reach);
        draw_shadow(c, k);
        if (c->now.alpha > 0) draw_mark(c, k, c->now.alpha);
        if (mode) take(c, mode);
    }
    BN_FREE(k->shape);
    BN_FREE(k->text);
}

static BnBox grown(BnBox b, float by) {
    BnBox r = {b.left - by, b.top - by, b.right + by, b.bottom + by};
    return r;
}

static float zoom(BnMatrix m) { return sqrtf(max(m.a * m.a + m.b * m.b, m.c * m.c + m.d * m.d)); }

/* The path filled or as a line. It stays as it is. */
static void draw_path(Canvas *c, BOOL line, BOOL even_odd) {
    Mark k;
    BnMatrix back;
    memset(&k, 0, sizeof k);
    if (!bn_invert(c->now.m, &back) || !c->n_path) return;
    k.m = c->now.m;
    k.what = line ? STROKE : FILL;
    k.paint = line ? c->now.stroke : c->now.fill;
    if (line && c->now.width <= 0) return;
    float wide = line ? c->now.width / 2 * zoom(k.m) * (c->now.join == 0 ? max(c->now.miter, 1.5f) : 1.5f) : 0;
    float shade = c->now.shadow & 0xff ? max(fabsf(c->now.shadow_x), fabsf(c->now.shadow_y)) + 1.5f * max(c->now.shadow_blur, 0) : 0;
    k.shape = line && c->now.n_dash ? dashed(c, back, zoom(k.m) * bn_gfx.scale, wide + shade + 2) : shape_of(c, back, even_odd, line, shade + 2);
    if (!k.shape) return;
    if (line) {
        k.style = line_style(&c->now);
        k.reach = grown(path_box(c), wide);
    } else if (FAILED(k.shape->v->GetBounds(k.shape, &k.m, &k.reach))) {
        BN_FREE(k.shape);
        return;
    }
    k.reach = grown(k.reach, 1);
    emit(c, &k);
}

static void draw_text(Canvas *c, BnIn *in) {
    float x = number(in), y = number(in), most = number(in);
    uint8_t line = bn_u8(in);
    BnStr t = bn_str(in);
    BnExtent size;
    Mark k;
    memset(&k, 0, sizeof k);
    WCHAR *text = bn_wide(t.p, t.len);
    BnLayout *l = bn_line_layout(&c->now.font, text, (int)wcslen(text), 0, &size);
    free(text);
    if (!l) return;
    float squeeze = most > 0 && size.w > most ? most / size.w : 1, w = size.w * squeeze;
    float left = x - (c->now.align_x == 1 ? w / 2 : c->now.align_x == 2 ? w : 0);
    float top = y - (c->now.base_y == 0 ? size.baseline : c->now.base_y == 2 ? size.h / 2 : c->now.base_y == 3 ? size.h : 0);
    BnMatrix narrow = {squeeze, 0, 0, 1, left - left * squeeze, 0};
    k.m = bn_mul(narrow, c->now.m);
    k.paint = line ? c->now.stroke : c->now.fill;
    BnBox box = {left - size.h, top - size.h, left + size.w + size.h, top + 2 * size.h};
    k.reach = bn_box_of(k.m, box);
    if (line) {
        k.what = STROKE;
        k.shape = bn_line_outline(l, left, top);
        k.style = line_style(&c->now);
        BN_FREE(l);
        if (!k.shape || c->now.width <= 0) { BN_FREE(k.shape); return; }
    } else {
        k.what = TEXT;
        k.text = l;
        k.x = left;
        k.y = top;
    }
    emit(c, &k);
}

static BnRect rect(BnIn *in) {
    BnRect r;
    r.x = number(in); r.y = number(in); r.w = number(in); r.h = number(in);
    return r;
}

/* How many pixels of a picture make a point, by the `@2x` at the end of its name. As `images.density` in
 * packages/images. */
static double density_of(BnStr uri) {
    const char *u = uri.p;
    size_t end = uri.len, start;
    if (end >= 5 && !memcmp(u, "data:", 5)) return 1;
    if ((end >= 7 && !memcmp(u, "http://", 7)) || (end >= 8 && !memcmp(u, "https://", 8))) for (end = 0; end < uri.len && u[end] != '?' && u[end] != '#';) end++;
    for (start = end; start > 0 && u[start - 1] != '/' && u[start - 1] != '\\';) start--;
    size_t stem = end, at;
    for (size_t i = end; i > start; i--) if (u[i - 1] == '.') { stem = i - 1; break; }
    for (at = stem; at > start && u[at - 1] != '@';) at--;
    if (at == start || stem < at + 2 || u[stem - 1] != 'x') return 1;
    double d = 0, part = 1;
    int points = 0;
    for (size_t i = at; i < stem - 1; i++) {
        if (u[i] == '.') { points++; continue; }
        if (u[i] < '0' || u[i] > '9') return 1;
        d = d * 10 + (u[i] - '0');
        if (points) part *= 10;
    }
    if (points > 1 || u[at] == '.' || u[stem - 2] == '.') return 1;
    d /= part;
    return isfinite((float)d) && (float)d > 0 && isfinite((float)UINT32_MAX / (float)d) ? d : 1;
}

static void draw_picture(Canvas *c, BnIn *in) {
    BnRect src = rect(in), dst = rect(in);
    int w, h;
    BnStr uri = bn_str(in);
    /* A width and a height of -1 ask for the picture's own size. */
    BOOL own = dst.w == -1 && dst.h == -1;
    double density = own ? density_of(uri) : 1;
    BnShown *p = bn_shown(uri);
    Mark k;
    memset(&k, 0, sizeof k);
    k.what = PICTURE;
    k.m = c->now.m;
    k.picture = in->bad ? NULL : bn_picture_bitmap(p, 0, &w, &h);
    if (k.picture && (own || (dst.w > 0 && dst.h > 0))) {
        if (src.w <= 0 || src.h <= 0) { src.x = src.y = 0; src.w = (float)w; src.h = (float)h; }
        if (own) { dst.w = (float)(src.w / density); dst.h = (float)(src.h / density); }
        /* A part that sticks out of the picture leaves its share of the place empty. */
        float kx = dst.w / src.w, ky = dst.h / src.h, l = max(src.x, 0), t = max(src.y, 0), r = min(src.x + src.w, (float)w), b = min(src.y + src.h, (float)h), s = bn_gfx.scale;
        BnBox from = {l / s, t / s, r / s, b / s}, to = {dst.x + (l - src.x) * kx, dst.y + (t - src.y) * ky, dst.x + (r - src.x) * kx, dst.y + (b - src.y) * ky};
        k.from = from;
        k.to = to;
        k.reach = bn_box_of(k.m, to);
        if (!bn_empty(from)) emit(c, &k);
    }
    bn_picture_free(p);
}

/* ---- clips and the rest of the state ---- */

/* The mask is the state's own, unless it still has that of the state saved before it. */
static void drop_mask(Canvas *c) {
    if (c->now.mask && !(c->n_saved && c->saved[c->n_saved - 1].mask == c->now.mask)) free(c->now.mask);
    c->now.mask = NULL;
}

static void clip(Canvas *c, BOOL even_odd) {
    BnGeometry *g = shape_of(c, unit, even_odd, FALSE, 2);
    if (!c->exact) {
        if (c->n_clips == c->room_clips) {
            c->room_clips = c->room_clips ? 2 * c->room_clips : 8;
            c->clips = realloc(c->clips, (size_t)c->room_clips * sizeof *c->clips);
            if (!c->clips) abort();
        }
        Clip k = {NULL, g, c->base};
        BnBox b;
        bn_set_world(c->base);
        if (g && !c->hidden && SUCCEEDED(g->v->GetBounds(g, NULL, &b)) && !bn_empty(b)) k.group = bn_group_begin(b);
        if (k.group) c->base = bn_gfx.world;
        else { c->hidden++; BN_FREE(k.shape); }
        c->clips[c->n_clips++] = k;
        c->now.clips++;
        return;
    }
    settle(c);
    uint8_t *mask = bn_alloc((size_t)c->pw * (size_t)c->ph), *was = c->now.mask;
    BnPixmap p;
    BnBox b;
    bn_set_world(c->base);
    if (g && SUCCEEDED(g->v->GetBounds(g, NULL, &b)) && !bn_empty(b)) {
        RECT part = pixels(c, b);
        bn_fill_shape(g, bn_solid(0xffffffff));
        if (part.left < part.right && part.top < part.bottom && bn_read_target(part, &p)) {
            for (int y = 0; y < p.h; y++) for (int x = 0; x < p.w; x++) {
                size_t i = (size_t)(part.top + y) * (size_t)c->pw + (size_t)(part.left + x);
                uint32_t a = p.bits[(size_t)y * (size_t)p.w + (size_t)x] >> 24;
                mask[i] = (uint8_t)(was ? (a * was[i] + 127) / 255 : a);
            }
            free(p.bits);
        }
    }
    clear_target();
    BN_FREE(g);
    drop_mask(c);
    c->now.mask = mask;
}

static void end_clips(Canvas *c, int n) {
    while (n-- > 0) {
        Clip k = c->clips[--c->n_clips];
        if (k.group) bn_group_end(k.group, 1, k.shape, 0);
        else c->hidden--;
        c->base = k.base;
    }
}

static void save(Canvas *c) {
    if (c->n_saved == c->room_saved) {
        c->room_saved = c->room_saved ? 2 * c->room_saved : 16;
        c->saved = realloc(c->saved, (size_t)c->room_saved * sizeof *c->saved);
        if (!c->saved) abort();
    }
    c->saved[c->n_saved++] = c->now;
    c->now.clips = 0;
}

static void restore(Canvas *c) {
    if (!c->n_saved) return;
    if (c->now.mask != c->saved[c->n_saved - 1].mask) settle(c);
    end_clips(c, c->now.clips);
    drop_mask(c);
    c->now = c->saved[--c->n_saved];
}

static void clear_rectangle(Canvas *c, BnRect r) {
    BnBox b = {min(r.x, r.x + r.w), min(r.y, r.y + r.h), max(r.x, r.x + r.w), max(r.y, r.y + r.h)};
    if (!c->exact) {
        if (c->now.m.b != 0 || c->now.m.c != 0 || c->n_clips) { c->restart = TRUE; return; }
        BnBox was = bn_gfx.clip, to = bn_overlap(bn_box_of(c->now.m, b), was);
        if (bn_empty(to)) return;
        bn_set_clip(to);
        clear_target();
        bn_set_clip(was);
        return;
    }
    settle(c);
    bn_set_world(bn_mul(c->now.m, c->base));
    bn_fill_box(b, 0xffffffff);
    bn_set_world(c->base);
    note(c, bn_box_of(c->now.m, b));
    take(c, 6);
}

static const Paint *paint(Canvas *c, BnIn *in) {
    Paint *p = own(c, bn_alloc(sizeof *p));
    p->kind = bn_u8(in);
    static const int numbers[] = {0, 4, 6, 3};
    if (p->kind > 3) p->kind = 0;
    if (!p->kind) { p->color = bn_u32(in); return p; }
    for (int i = 0; i < numbers[p->kind]; i++) p->v[i] = number(in);
    uint16_t n;
    p->stops = own(c, bn_stops(in, &n));
    p->n = n;
    return p;
}

static void replay(Canvas *c, BnIn *in) {
    Paint ink = {0, bn_ink(), {0}, NULL, 0};
    memset(&c->now, 0, sizeof c->now);
    c->now.m = unit;
    c->now.fill = c->now.stroke = &ink;
    c->now.alpha = c->now.width = 1;
    c->now.miter = 10;
    c->now.font.family.p = "";
    uint32_t n = bn_u32(in);
    for (uint32_t i = 0; i < n && !in->bad && !c->restart; i++) {
        State *s = &c->now;
        uint8_t op = bn_u8(in);
        switch (op) {
        case 1: save(c); break;
        case 2: restore(c); break;
        case 3: { float x = number(in), y = number(in); BnMatrix m = {1, 0, 0, 1, x, y}; s->m = bn_mul(m, s->m); break; }
        case 4: { float x = number(in), y = number(in); BnMatrix m = {x, 0, 0, y, 0, 0}; if (x != 0 && y != 0) s->m = bn_mul(m, s->m); break; }
        case 5: { float a = number(in); BnMatrix m = {cosf(a), sinf(a), -sinf(a), cosf(a), 0, 0}; s->m = bn_mul(m, s->m); break; }
        case 6: {
            BnMatrix m;
            m.a = number(in); m.b = number(in); m.c = number(in); m.d = number(in); m.e = number(in); m.f = number(in);
            if (m.a * m.d - m.b * m.c != 0) s->m = bn_mul(m, s->m);
            break;
        }
        case 7: c->n_path = 0; break;
        case 8: draw_path(c, FALSE, bn_u8(in)); break;
        case 9: draw_path(c, TRUE, FALSE); break;
        case 10: clip(c, bn_u8(in)); break;
        case 11: case 12: {
            /* These leave the path as it is. */
            BnRect r = rect(in);
            Step *path = c->path;
            int len = c->n_path, room = c->room_path;
            c->path = NULL;
            c->n_path = c->room_path = 0;
            rectangle(c, r);
            draw_path(c, op == 12, FALSE);
            free(c->path);
            c->path = path;
            c->n_path = len;
            c->room_path = room;
            break;
        }
        case 13: clear_rectangle(c, rect(in)); break;
        case 14: s->fill = paint(c, in); break;
        case 15: s->stroke = paint(c, in); break;
        case 16: { float x = number(in); if (x > 0) s->width = x; break; }
        case 17: s->cap = bn_u8(in); break;
        case 18: s->join = bn_u8(in); break;
        case 19: s->miter = number(in); break;
        case 20: {
            s->dash_at = number(in);
            int count = bn_u16(in), twice = count % 2 ? 2 * count : count;
            float *d = own(c, bn_alloc(((size_t)twice + 1) * sizeof *d)), sum = 0;
            for (int k = 0; k < count; k++) { float x = number(in); d[k] = max(x, 0); sum += d[k]; }
            /* An odd list goes on and off in turn the second time through. */
            for (int k = count; k < twice; k++) d[k] = d[k - count];
            s->dash = d;
            s->n_dash = sum > 0 ? twice : 0;
            break;
        }
        case 21: { float x = stated(in); if (x >= 0 && x <= 1) s->alpha = x; break; }
        case 22: { uint8_t b = bn_u8(in); if (b <= 25) s->blend = b; break; }
        case 23: {
            float x = number(in), y = number(in), wide = number(in);
            s->shadow_x = x;
            s->shadow_y = y;
            s->shadow_blur = min(wide, 4000);
            s->shadow = bn_u32(in);
            break;
        }
        case 24: s->font = bn_text_style(in); break;
        case 25: s->align_x = bn_u8(in); s->base_y = bn_u8(in); break;
        case 26: draw_text(c, in); break;
        case 27: draw_picture(c, in); break;
        case 40: { float x = number(in), y = number(in); move_to(c, x, y); break; }
        case 41: { float x = number(in), y = number(in); line_to(c, x, y); break; }
        case 42: { float cx = number(in), cy = number(in), x = number(in), y = number(in); quad_to(c, cx, cy, x, y); break; }
        case 43: {
            BnPoint p[3];
            for (int k = 0; k < 3; k++) { float x = number(in), y = number(in); p[k] = point(s->m, x, y); }
            curve_to(c, p[0], p[1], p[2]);
            break;
        }
        case 44: { float x = number(in), y = number(in), r = number(in), a = number(in), b = number(in); arc(c, x, y, r, r, 0, a, b, bn_u8(in)); break; }
        case 45: { float v[5]; for (int k = 0; k < 5; k++) v[k] = number(in); arc_to(c, v[0], v[1], v[2], v[3], v[4]); break; }
        case 46: { float v[7]; for (int k = 0; k < 7; k++) v[k] = number(in); arc(c, v[0], v[1], v[2], v[3], v[4], v[5], v[6], bn_u8(in)); break; }
        case 47: rectangle(c, rect(in)); break;
        case 48: { BnRect r = rect(in); float q[4]; for (int k = 0; k < 4; k++) q[k] = number(in); round_rectangle(c, r, q); break; }
        case 49: close_path(c); break;
        default: in->bad = 1;
        }
    }
    while (c->n_saved) restore(c);
    end_clips(c, c->now.clips);
    if (c->exact) settle(c);
    drop_mask(c);
}

static BnBitmap *render(const BnView *v, float w, float h, int pw, int ph, BOOL exact, BOOL *restart) {
    Canvas c;
    memset(&c, 0, sizeof c);
    c.w = w;
    c.h = h;
    c.pw = pw;
    c.ph = ph;
    c.exact = exact;
    c.base = unit;
    BnBitmap *map = bn_bitmap(NULL, pw, ph, BN_BITMAP_TARGET);
    if (!map) return NULL;
    if (exact) {
        c.out.w = pw;
        c.out.h = ph;
        c.out.bits = bn_alloc((size_t)pw * (size_t)ph * 4);
    }
    BnGroup *g = bn_group_on(map, pw, ph);
    BnIn in = {v->content, v->content + v->content_len, 0};
    replay(&c, &in);
    bn_group_leave(g);
    *restart = c.restart;
    if (exact || c.restart) BN_FREE(map);
    if (exact) map = bn_bitmap(&c.out, pw, ph, 0);
    free(c.out.bits);
    for (int i = 0; i < c.n_owned; i++) free(c.owned[i]);
    free(c.owned);
    free(c.saved);
    free(c.clips);
    free(c.path);
    return map;
}

BOOL bn_canvas_exact;

void bn_canvas_draw(BnView *v, BnBox in) {
    float s = bn_gfx.scale, w = in.right - in.left, h = in.bottom - in.top;
    UINT32 most = bn_gfx.dc->v->GetMaximumBitmapSize(bn_gfx.dc);
    BnSizeU size = {min((UINT32)ceilf(w * s - 0.01f), most), min((UINT32)ceilf(h * s - 0.01f), most)};
    if (!size.w || !size.h) return;
    /* 256 MB are enough for one of them; what lies further down is cut off. */
    size.h = min(size.h, max((1u << 26) / size.w, 1));
    if (!v->drawing || v->drawing_age != bn_gfx_age() || v->drawing_size.w != size.w || v->drawing_size.h != size.h || v->drawing_scale != s || v->drawing_ink != bn_ink()) {
        BN_FREE(v->drawing);
        BOOL restart = FALSE;
        if (!bn_canvas_exact) v->drawing = render(v, w, h, (int)size.w, (int)size.h, FALSE, &restart);
        if (bn_canvas_exact || restart) v->drawing = render(v, w, h, (int)size.w, (int)size.h, TRUE, &restart);
        v->drawing_age = bn_gfx_age();
        v->drawing_size = size;
        v->drawing_scale = s;
        v->drawing_ink = bn_ink();
    }
    if (!v->drawing) return;
    BnMatrix m = bn_gfx.world;
    float x = (in.left + m.e) * s, y = (in.top + m.f) * s;
    BOOL even = m.a == 1 && m.d == 1 && m.b == 0 && m.c == 0 && fabsf(x - roundf(x)) < 0.02f && fabsf(y - roundf(y)) < 0.02f;
    BnBox to = {in.left, in.top, in.left + (float)size.w / s, in.top + (float)size.h / s};
    bn_gfx.dc->v->DrawBitmap(bn_gfx.dc, v->drawing, &to, bn_gfx.opacity, even ? BN_INTERPOLATE_NEAREST : BN_INTERPOLATE_LINEAR, NULL);
}
