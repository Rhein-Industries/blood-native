// Ported in part from nsh crates/nsh-platform-linux/src/decor.rs and nsh-core/src/shape.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
/* How a box looks: its outline, shadows, gradients, borders, filters and masks, its place in space, and
 * all of that on the way from one look to the next. Nothing here knows of widgets. */
#include "gtk_host.h"
#include <math.h>

/* A larger blur looks much the same and takes seconds to draw. */
#define MOST_BLUR 200.f
#define MOST_LINE 1e4f

static float line(float x) { return CLAMP(x, -MOST_LINE, MOST_LINE); }
static float mix(float a, float b, float t) { return a + (b - a) * t; }

/* ---- outlines ---- */

GskRoundedRect bn_outline(const BnLook *l, float w, float h, float grow) {
    GskRoundedRect r;
    graphene_rect_t box = GRAPHENE_RECT_INIT(-grow, -grow, w + 2 * grow, h + 2 * grow);
    graphene_size_t c[4];
    /* Radii that do not fit are all scaled down alike, as in CSS. */
    float k = 1;
    const float *q = l->radius;
    if (q[0] + q[1] > w && q[0] + q[1] > 0) k = MIN(k, w / (q[0] + q[1]));
    if (q[2] + q[3] > w && q[2] + q[3] > 0) k = MIN(k, w / (q[2] + q[3]));
    if (q[0] + q[3] > h && q[0] + q[3] > 0) k = MIN(k, h / (q[0] + q[3]));
    if (q[1] + q[2] > h && q[1] + q[2] > 0) k = MIN(k, h / (q[1] + q[2]));
    for (int i = 0; i < 4; i++) {
        float v = q[i] > 0 ? CLAMP(q[i] * k + grow, 0, MOST_LINE) : 0;
        c[i] = GRAPHENE_SIZE_INIT(v, v);
    }
    gsk_rounded_rect_init(&r, &box, &c[0], &c[1], &c[2], &c[3]);
    return r;
}

GskRoundedRect bn_inner_outline(const BnLook *l, GskRoundedRect shape, BnSides pad) {
    const BnSides *b = &l->border;
    gsk_rounded_rect_shrink(&shape, line(b->top + pad.top), line(b->right + pad.right), line(b->bottom + pad.bottom), line(b->left + pad.left));
    return shape;
}

gboolean bn_rough, bn_tilted;

gboolean bn_is_old_renderer(void) {
    static int old = -1;
    GskRenderer *r = old < 0 && bn_window ? gtk_native_get_renderer(GTK_NATIVE(bn_window)) : NULL;
    if (r) old = gtk_get_minor_version() < 17 && strcmp(G_OBJECT_TYPE_NAME(r), "GskGLRenderer") == 0;
    return old > 0;
}

static gboolean is_smooth(const BnLook *l) {
    return !bn_rough && l->rare && l->rare->smooth && (l->radius[0] > 0 || l->radius[1] > 0 || l->radius[2] > 0 || l->radius[3] > 0);
}

/* Adds a corner that bends gradually: an arc between two curves that spread the bend over 1.6 times the
 * radius, or as much of that as `room` has. The corner is at `at`, entered along `u` and left along `v`,
 * which are as long as the radius on their side. `room` counts in radii. */
static void add_corner(GskPathBuilder *b, gboolean first, graphene_point_t at, graphene_point_t u, graphene_point_t v, float room) {
#define PLACE(a, c) at.x + u.x * (float)(a) + v.x * (float)(c), at.y + u.y * (float)(a) + v.y * (float)(c)
    double smooth = CLAMP((double)room - 1, 0, 0.6), p = MIN(1 + smooth, MAX(room, 1)), arc = G_PI_2 * (1 - smooth);
    double alpha = (G_PI_2 - arc) / 2, beta = G_PI_4 * smooth, c = tan(alpha / 2) * cos(beta), d = c * tan(beta);
    double s = MAX((p - sin(arc / 2) * G_SQRT2 - c - d) / 3, 0);
    if (first) gsk_path_builder_move_to(b, PLACE(-p, 0)); else gsk_path_builder_line_to(b, PLACE(-p, 0));
    if (smooth > 0) gsk_path_builder_cubic_to(b, PLACE(-p + 2 * s, 0), PLACE(-p + 3 * s, 0), PLACE(-p + 3 * s + c, d));
    double k = 4.0 / 3 * tan(arc / 4), from = -G_PI_4 - arc / 2, to = -G_PI_4 + arc / 2;
    gsk_path_builder_cubic_to(b, PLACE(-1 + cos(from) - k * sin(from), 1 + sin(from) + k * cos(from)),
        PLACE(-1 + cos(to) + k * sin(to), 1 + sin(to) - k * cos(to)), PLACE(-1 + cos(to), 1 + sin(to)));
    if (smooth > 0) gsk_path_builder_cubic_to(b, PLACE(0, p - 3 * s), PLACE(0, p - 2 * s), PLACE(0, p));
#undef PLACE
}

/* How far a corner may reach along an edge that it shares with another, in radii. */
static float share_of(float edge, float r, float other) { return r > 0 ? edge / (r + other) : 100; }

/* A rounded box made of lines and cubic curves alone. GSK takes the round corners that it makes itself apart for
 * Cairo, which has no end if they are far away. */
static void add_box(GskPathBuilder *b, const GskRoundedRect *r, gboolean smooth) {
    float x0 = r->bounds.origin.x, y0 = r->bounds.origin.y, w = r->bounds.size.width, h = r->bounds.size.height;
    const graphene_size_t *c = r->corner; /* top left, top right, bottom right, bottom left */
    const struct { float x, y, ux, uy, vx, vy, room; } all[4] = {
        {x0 + w, y0, c[1].width, 0, 0, c[1].height, MIN(share_of(w, c[1].width, c[0].width), share_of(h, c[1].height, c[2].height))},
        {x0 + w, y0 + h, 0, c[2].height, -c[2].width, 0, MIN(share_of(h, c[2].height, c[1].height), share_of(w, c[2].width, c[3].width))},
        {x0, y0 + h, -c[3].width, 0, 0, -c[3].height, MIN(share_of(w, c[3].width, c[2].width), share_of(h, c[3].height, c[0].height))},
        {x0, y0, 0, -c[0].height, c[0].width, 0, MIN(share_of(h, c[0].height, c[3].height), share_of(w, c[0].width, c[1].width))}};
    for (int i = 0; i < 4; i++) add_corner(b, i == 0, GRAPHENE_POINT_INIT(all[i].x, all[i].y), GRAPHENE_POINT_INIT(all[i].ux, all[i].uy), GRAPHENE_POINT_INIT(all[i].vx, all[i].vy), smooth ? all[i].room : 1);
    gsk_path_builder_close(b);
}

static GskPath *path_of(const BnLook *l, const GskRoundedRect *r) {
    GskPathBuilder *b = gsk_path_builder_new();
    add_box(b, r, is_smooth(l));
    return gsk_path_builder_free_to_path(b);
}

void bn_push_outline(GtkSnapshot *snap, const BnLook *l, const GskRoundedRect *r) {
    if (!is_smooth(l)) { gtk_snapshot_push_rounded_clip(snap, r); return; }
    GskPath *p = path_of(l, r);
    gtk_snapshot_push_fill(snap, p, GSK_FILL_RULE_WINDING);
    gsk_path_unref(p);
}

/* ---- the shape that a box is cut to ---- */

static float at(BnOffset o, float whole) { return CLAMP(o.px + o.share * whole, -1e6f, 1e6f); }

static GskPath *cut_path(const BnShape *s, float w, float h) {
    GskPathBuilder *b = gsk_path_builder_new();
    if (s->kind == BN_SHAPE_INSET) {
        float m[4] = {at(s->inset[0], h), at(s->inset[1], w), at(s->inset[2], h), at(s->inset[3], w)};
        /* Edges that would pass each other meet, each keeping its share of the way. */
        for (int i = 0; i < 2; i++) {
            float whole = i ? w : h, both = m[i] + m[i + 2];
            if (both > whole && both > 0) { m[i] *= whole / both; m[i + 2] *= whole / both; }
        }
        BnLook l = {.radius = {s->radius[0], s->radius[1], s->radius[2], s->radius[3]}};
        GskRoundedRect r = bn_outline(&l, MAX(w - m[1] - m[3], 0), MAX(h - m[0] - m[2], 0), 0);
        gsk_rounded_rect_offset(&r, m[3], m[0]);
        add_box(b, &r, FALSE);
    } else {
        for (int i = 0; i < s->n; i++) {
            float x = at(s->points[2 * i], w), y = at(s->points[2 * i + 1], h);
            if (i) gsk_path_builder_line_to(b, x, y); else gsk_path_builder_move_to(b, x, y);
        }
        if (s->n) gsk_path_builder_close(b);
    }
    return gsk_path_builder_free_to_path(b);
}

static GskFillRule rule_of(const BnShape *s) { return s->kind == BN_SHAPE_POLYGON_EVEN_ODD ? GSK_FILL_RULE_EVEN_ODD : GSK_FILL_RULE_WINDING; }

gboolean bn_is_in_shape(const BnLook *l, float w, float h, double x, double y) {
    if (!l->rare || !l->rare->shaped) return TRUE;
    GskPath *p = cut_path(&l->rare->shape, w, h);
    gboolean in = !gsk_path_is_empty(p) && gsk_path_in_fill(p, &GRAPHENE_POINT_INIT((float)x, (float)y), rule_of(&l->rare->shape));
    gsk_path_unref(p);
    return in;
}

/* ---- gradients ---- */

typedef struct { uint32_t color; float at; } Stop;

/* A clear stop takes the hue beside it, so that nothing fades through gray. */
static void clear_to_hue(Stop *s, int n) {
    for (int i = 0; i < n; i++) {
        if (s[i].color & 0xff) continue;
        for (int k = 1; k < n; k++) {
            int j = i + k < n ? i + k : n - 1 - k;
            if (s[j].color & 0xff) { s[i].color = s[j].color & 0xffffff00; break; }
        }
    }
}

/* What the stops show from `lo` to `hi`, as stops from 0 to 1: GSK takes no others. */
static GArray *fit_stops(const Stop *s, int n, float lo, float hi) {
    GArray *out = g_array_new(FALSE, FALSE, sizeof(GskColorStop));
    float span = MAX(hi - lo, 1e-6f), last = 0;
#define ADD(c, t) do { last = CLAMP(MAX(t, last), 0, 1); GskColorStop x = {last, bn_rgba(c)}; g_array_append_val(out, x); } while (0)
    for (int i = 0; i < n; i++) {
        float t = (s[i].at - lo) / span, before = i ? (s[i - 1].at - lo) / span : t;
        if (i && before < 0 && t > 0) ADD(bn_mix_color(s[i - 1].color, s[i].color, -before / (t - before)), 0);
        if (t > 1) {
            if (i && before < 1) ADD(bn_mix_color(s[i - 1].color, s[i].color, (1 - before) / (t - before)), 1);
            break;
        }
        if (t >= 0) ADD(s[i].color, t);
    }
    /* All of them are on one side. */
    uint32_t only = s[0].at > hi ? s[0].color : s[n - 1].color;
    if (!out->len) { ADD(only, 0); ADD(only, 1); }
    if (out->len == 1) { GskColorStop x = g_array_index(out, GskColorStop, 0); x.offset = 1; g_array_index(out, GskColorStop, 0).offset = 0; g_array_append_val(out, x); }
#undef ADD
    return out;
}

/* The stops of a cone again and again up to a whole turn, as GSK has no cone that repeats. */
static GArray *tile_stops(const Stop *s, int n) {
    GArray *out = g_array_new(FALSE, FALSE, sizeof(Stop));
    float period = s[n - 1].at - s[0].at;
    for (float k = floorf(-s[0].at / period) - 1; (int)out->len + n <= 512 && s[0].at + k * period <= 1; k++)
        for (int i = 0; i < n; i++) { Stop x = {s[i].color, s[i].at + k * period}; g_array_append_val(out, x); }
    return out;
}

void bn_add_gradient(GtkSnapshot *snap, const BnGradient *g, const graphene_rect_t *box) {
    float w = box->size.width, h = box->size.height;
    if (!g->n || w <= 0 || h <= 0) return;
    int n = g->n;
    Stop *s = g_new(Stop, n);
    for (int i = 0; i < n; i++) s[i] = (Stop){g->stops[i].color, CLAMP(i ? MAX(g->stops[i].at, s[i - 1].at) : g->stops[i].at, -1e4f, 1e4f)};
    clear_to_hue(s, n);
    float first = s[0].at, last = s[n - 1].at;
    gboolean again = g->repeating && last - first > 1e-4f;
    GArray *stops = NULL;
#define STOPS (const GskColorStop *)(void *)stops->data, stops->len
    if (g->kind == 0) {
        /* The line through the center is long enough for the corners to get the end colors. It covers the stops
         * beyond its ends, or one time through. */
        double a = g->angle * G_PI / 180, dx = sin(a), dy = -cos(a), half = (fabs(w * dx) + fabs(h * dy)) / 2;
        float lo = again ? first : MIN(first, 0), hi = again ? last : MAX(last, 1);
        double from = half * (2 * (double)lo - 1), to = half * (2 * (double)hi - 1);
        graphene_point_t p0 = GRAPHENE_POINT_INIT((float)(w / 2 + dx * from), (float)(h / 2 + dy * from)), p1 = GRAPHENE_POINT_INIT((float)(w / 2 + dx * to), (float)(h / 2 + dy * to));
        stops = fit_stops(s, n, lo, hi);
        if (again) gtk_snapshot_append_repeating_linear_gradient(snap, box, &p0, &p1, STOPS);
        else gtk_snapshot_append_linear_gradient(snap, box, &p0, &p1, STOPS);
    } else {
        graphene_point_t c = GRAPHENE_POINT_INIT(CLAMP(g->x * w, -BN_FAR, MAX(w, BN_FAR)), CLAMP(g->y * h, -BN_FAR, MAX(h, BN_FAR)));
        if (g->kind == 1) {
            /* Cairo gives up on rings around a place far away, and draws nothing of the window from there on. */
            if (fabsf(c.x) > 3e4f || fabsf(c.y) > 3e4f) again = FALSE;
            /* Farthest corner: an ellipse with the proportions of the farthest sides. */
            float rx = MAX(c.x, w - c.x), ry = MAX(c.y, h - c.y);
            if (g->angle != 0) { rx = ry = hypotf(rx, ry); } else { rx *= (float)G_SQRT2; ry *= (float)G_SQRT2; }
            float lo = again ? MAX(first, 0) : 0, hi = again ? last : MAX(last, 1);
            if (rx > 0 && ry > 0 && hi > lo) {
                stops = fit_stops(s, n, lo, hi);
                rx = MAX(rx * hi, 0.01f); ry = MAX(ry * hi, 0.01f);
                if (again) {
                    /* GTK's function of that name forgets to repeat. */
                    GskRenderNode *node = gsk_repeating_radial_gradient_node_new(box, &c, rx, ry, lo / hi, 1, STOPS);
                    gtk_snapshot_append_node(snap, node);
                    gsk_render_node_unref(node);
                } else gtk_snapshot_append_radial_gradient(snap, box, &c, rx, ry, lo / hi, 1, STOPS);
            }
        } else {
            GArray *all = again ? tile_stops(s, n) : NULL;
            stops = all && all->len ? fit_stops((const Stop *)(void *)all->data, (int)all->len, 0, 1) : fit_stops(s, n, 0, 1);
            if (all) g_array_unref(all);
            gtk_snapshot_append_conic_gradient(snap, box, &c, g->angle, STOPS);
        }
    }
#undef STOPS
    if (stops) g_array_unref(stops);
    g_free(s);
}

/* ---- the box ---- */

static void add_outset(GtkSnapshot *snap, const BnLook *l, float w, float h, const BnShadow *s, const GdkRGBA *c) {
    GskRoundedRect shape = bn_outline(l, w, h, 0);
    if (!is_smooth(l) && !bn_tilted) {
        /* GSK, like CSS, blurs with half the given radius as deviation. */
        gtk_snapshot_append_outset_shadow(snap, &shape, c, line(s->x), line(s->y), line(s->spread), CLAMP(s->blur, 0, MOST_BLUR));
        return;
    }
    /* A shadow is not under the box itself, which may let it through. */
    GskPath *box = path_of(l, &shape);
    GskRoundedRect larger = bn_outline(l, w, h, line(s->spread));
    gsk_rounded_rect_offset(&larger, line(s->x), line(s->y));
    GskPath *cast = path_of(l, &larger);
    GdkRGBA full = {0, 0, 0, 1};
    gtk_snapshot_push_mask(snap, GSK_MASK_MODE_INVERTED_ALPHA);
    gtk_snapshot_append_fill(snap, box, GSK_FILL_RULE_WINDING, &full);
    gtk_snapshot_pop(snap);
    gtk_snapshot_push_blur(snap, CLAMP(s->blur, 0, MOST_BLUR));
    gtk_snapshot_append_fill(snap, cast, GSK_FILL_RULE_WINDING, c);
    gtk_snapshot_pop(snap);
    gtk_snapshot_pop(snap);
    gsk_path_unref(box);
    gsk_path_unref(cast);
}

void bn_add_shadows(GtkSnapshot *snap, const BnLook *l, float w, float h, gboolean inset) {
    for (int i = bn_rough ? -1 : l->n_shadows - 1; i >= 0; i--) {
        const BnShadow *s = &l->shadows[i];
        if (!!s->inset != inset) continue;
        GdkRGBA c = bn_rgba(s->color);
        /* One that has shrunk to nothing casts none, and GTK's first GL renderer ends the program over it. */
        if (!inset && (w + 2 * s->spread <= 0 || h + 2 * s->spread <= 0)) continue;
        if (!inset) { add_outset(snap, l, w, h, s, &c); continue; }
        /* It falls inside the border, as in CSS. */
        GskRoundedRect shape = bn_inner_outline(l, bn_outline(l, w, h, 0), (BnSides){0});
        if (is_smooth(l)) bn_push_outline(snap, l, &shape);
        gtk_snapshot_append_inset_shadow(snap, &shape, &c, line(s->x), line(s->y), line(s->spread), CLAMP(s->blur, 0, MOST_BLUR));
        if (is_smooth(l)) gtk_snapshot_pop(snap);
    }
}

void bn_add_fill(GtkSnapshot *snap, const BnLook *l, const graphene_rect_t *box) {
    GdkRGBA c = bn_rgba(l->bg);
    if (l->bg & 0xff) gtk_snapshot_append_color(snap, &c, box);
    for (int i = l->n_gradients - 1; i >= 0; i--) bn_add_gradient(snap, &l->gradients[i], box);
}

/* Cuts what follows to one side of a border, where it meets the others at 45 degrees. */
static void push_side(GtkSnapshot *snap, int side, float w, float h) {
    float m = MIN(w, h) / 2;
    const float corners[4][8] = {{0, 0, w, 0, w - m, m, m, m}, {w, 0, w, h, w - m, h - m, w - m, m}, {w, h, 0, h, m, h - m, w - m, h - m}, {0, h, 0, 0, m, m, m, h - m}};
    GskPathBuilder *b = gsk_path_builder_new();
    gsk_path_builder_move_to(b, corners[side][0], corners[side][1]);
    for (int k = 2; k < 8; k += 2) gsk_path_builder_line_to(b, corners[side][k], corners[side][k + 1]);
    gsk_path_builder_close(b);
    GskPath *path = gsk_path_builder_free_to_path(b);
    gtk_snapshot_push_fill(snap, path, GSK_FILL_RULE_WINDING);
    gsk_path_unref(path);
}

/* The area between a box with corners that bend gradually and what its border leaves, a side at a time where
 * their colors differ. */
static void add_smooth_border(GtkSnapshot *snap, const BnLook *l, float w, float h) {
    GskRoundedRect outer = bn_outline(l, w, h, 0), inner = bn_inner_outline(l, outer, (BnSides){0});
    GskPathBuilder *b = gsk_path_builder_new();
    add_box(b, &outer, TRUE);
    add_box(b, &inner, TRUE);
    GskPath *ring = gsk_path_builder_free_to_path(b);
    const uint32_t *all = l->border_color;
    gboolean same = all[0] == all[1] && all[1] == all[2] && all[2] == all[3];
    for (int i = 0; i < (same ? 1 : 4); i++) {
        GdkRGBA c = bn_rgba(all[i]);
        if (!same) push_side(snap, i, w, h);
        gtk_snapshot_append_fill(snap, ring, GSK_FILL_RULE_EVEN_ODD, &c);
        if (!same) gtk_snapshot_pop(snap);
    }
    gsk_path_unref(ring);
}

/* Dashes and dots that are too fine to see are too many to draw. */
static GskStroke *stroke_of(uint8_t style, float t, float around) {
    GskStroke *stroke = gsk_stroke_new(t);
    if (style == BN_LINE_SOLID) return stroke;
    gsk_stroke_set_line_cap(stroke, style == BN_LINE_DOTTED ? GSK_LINE_CAP_ROUND : GSK_LINE_CAP_BUTT);
    float dash[2] = {style == BN_LINE_DASHED ? 3 * t : 0, style == BN_LINE_DASHED ? 3 * t : 2 * t};
    if (t * 1e4f > around) gsk_stroke_set_dash(stroke, dash, 2);
    return stroke;
}

void bn_add_border(GtkSnapshot *snap, const BnLook *l, float w, float h) {
    float widths[4] = {line(l->border.top), line(l->border.right), line(l->border.bottom), line(l->border.left)};
    if (l->border_style == BN_LINE_NONE || (widths[0] <= 0 && widths[1] <= 0 && widths[2] <= 0 && widths[3] <= 0)) return;
    if (l->border_style == BN_LINE_SOLID || bn_rough) {
        if (is_smooth(l)) { add_smooth_border(snap, l, w, h); return; }
        GskRoundedRect r = bn_outline(l, w, h, 0);
        GdkRGBA c[4];
        for (int i = 0; i < 4; i++) c[i] = bn_rgba(l->border_color[i]);
        gtk_snapshot_append_border(snap, &r, widths, c);
        return;
    }
    /* One line all around, or for each side one of its own that shows between the corners. */
    const uint32_t *all = l->border_color;
    gboolean same = all[0] == all[1] && all[1] == all[2] && all[2] == all[3] && widths[0] == widths[1] && widths[1] == widths[2] && widths[2] == widths[3];
    for (int i = 0; i < (same ? 1 : 4); i++) {
        float t = widths[i];
        if (t <= 0) continue;
        GdkRGBA c = bn_rgba(all[i]);
        GskRoundedRect middle = bn_outline(l, w, h, 0);
        gsk_rounded_rect_shrink(&middle, t / 2, t / 2, t / 2, t / 2);
        GskPath *path = path_of(l, &middle);
        GskStroke *stroke = stroke_of(l->border_style, t, w + h);
        if (!same) push_side(snap, i, w, h);
        gtk_snapshot_append_stroke(snap, path, stroke, &c);
        if (!same) gtk_snapshot_pop(snap);
        gsk_stroke_free(stroke);
        gsk_path_unref(path);
    }
}

void bn_add_ring(GtkSnapshot *snap, const BnLook *l, float w, float h) {
    if (l->outline_width <= 0 || l->outline_style == BN_LINE_NONE) return;
    float wide = line(l->outline_width), off = line(l->outline_offset);
    if (w + 2 * (off + wide) <= 0 || h + 2 * (off + wide) <= 0) return;
    GdkRGBA c = bn_rgba(l->outline_color), cs[4] = {c, c, c, c};
    if ((l->outline_style == BN_LINE_SOLID && !is_smooth(l)) || bn_rough) {
        GskRoundedRect r = bn_outline(l, w, h, off + wide);
        float widths[4] = {wide, wide, wide, wide};
        gtk_snapshot_append_border(snap, &r, widths, cs);
        return;
    }
    GskRoundedRect r = bn_outline(l, w, h, off + wide / 2);
    GskPath *path = path_of(l, &r);
    GskStroke *stroke = stroke_of(l->outline_style, wide, w + h);
    gtk_snapshot_append_stroke(snap, path, stroke, &c);
    gsk_stroke_free(stroke);
    gsk_path_unref(path);
}

/* ---- filters, the cut and the mask ---- */

/* One that is too large would leave the whole window empty, as GSK makes a picture of all that is inside. */
static gboolean can_filter(float w, float h) { return !bn_rough && w < 16000 && h < 16000 && w * h < 4e7f; }

int bn_push_filters(GtkSnapshot *snap, const BnFilter *f, int n, float w, float h) {
    if (!n || !can_filter(w, h)) return 0;
    /* Cairo gets a picture as large as all that is inside, and for a shadow one as large as what may be seen. So both
     * are told where to end. */
    graphene_rect_t around = GRAPHENE_RECT_INIT(-1000, -1000, w + 2000, h + 2000);
    gtk_snapshot_push_clip(snap, &around);
    int pushed = 2;
    /* The first applies first, so it goes innermost. */
    for (int i = n - 1; i >= 0; i--) {
        const float *v = f[i].v;
        if (f[i].kind == BN_FILTER_BLUR && v[0] > 0) {
            gtk_snapshot_push_blur(snap, MIN(v[0], MOST_BLUR) * 2);
        } else if (f[i].kind == BN_FILTER_COLORS) {
            /* Graphene has what a channel gives to the others in a row. */
            float m[16];
            for (int k = 0; k < 16; k++) m[k] = v[(k % 4) * 5 + k / 4];
            graphene_matrix_t matrix;
            graphene_vec4_t offset;
            graphene_matrix_init_from_float(&matrix, m);
            graphene_vec4_init(&offset, v[4], v[9], v[14], v[19]);
            gtk_snapshot_push_color_matrix(snap, &matrix, &offset);
        } else if (f[i].kind == BN_FILTER_SHADOW && f[i].color & 0xff) {
            GskShadow s = {bn_rgba(f[i].color), CLAMP(v[0], -1000, 1000), CLAMP(v[1], -1000, 1000), CLAMP(v[2], 0, MOST_BLUR)};
            gtk_snapshot_push_shadow(snap, &s, 1);
        } else continue;
        pushed++;
    }
    gtk_snapshot_push_clip(snap, &around);
    return pushed;
}

int bn_push_effects(GtkSnapshot *snap, const BnLook *l, float w, float h) {
    const BnRare *r = l->rare;
    int pushed = 0;
    if (r && r->masked && !bn_rough) {
        graphene_rect_t box = GRAPHENE_RECT_INIT(0, 0, w, h);
        gtk_snapshot_push_mask(snap, GSK_MASK_MODE_ALPHA);
        bn_add_gradient(snap, &r->mask, &box);
        gtk_snapshot_pop(snap);
        pushed++;
    }
    if (r && r->shaped && !bn_rough) {
        GskPath *p = cut_path(&r->shape, w, h);
        /* GSK has no path with nothing in it. */
        if (gsk_path_is_empty(p)) gtk_snapshot_push_clip(snap, &GRAPHENE_RECT_INIT(0, 0, 0, 0));
        else gtk_snapshot_push_fill(snap, p, rule_of(&r->shape));
        gsk_path_unref(p);
        pushed++;
    }
    int filters = 0;
    if (r && r->n_filters) filters = bn_push_filters(snap, r->filters, r->n_filters, w, h);
    else if (l->blur > 0) filters = bn_push_filters(snap, &(BnFilter){.kind = BN_FILTER_BLUR, .v = {l->blur}}, 1, w, h);
    return pushed + filters;
}

/* ---- moves, turns and scales ---- */

/* GSK takes a full turn off again and again, which has no end for an angle that is large enough. One on the
 * way with a curve that goes far past its ends is. */
static float turn(float a) { return remainderf(a, 360); }
/* A quarter turn would make a slant endless. */
static float slant(float a) { return CLAMP(remainderf(a, 180), -89, 89); }
/* A scale of zero has no inverse, which GTK needs to find what is under the pointer, and close to it Cairo runs out
 * of numbers. */
static float factor(float k) { return fabsf(k) < 0.0001f ? 0.0001f : CLAMP(k, -100, 100); }

static GskTransform *add_step(GskTransform *t, BnTransformStep s) {
    graphene_vec3_t axis;
    switch (s.kind) {
    case BN_STEP_MOVE_X: return gsk_transform_translate(t, &GRAPHENE_POINT_INIT(CLAMP(s.by, -BN_FAR, BN_FAR), 0));
    case BN_STEP_MOVE_Y: return gsk_transform_translate(t, &GRAPHENE_POINT_INIT(0, CLAMP(s.by, -BN_FAR, BN_FAR)));
    case BN_STEP_SCALE: return gsk_transform_scale(t, factor(s.by), factor(s.by));
    case BN_STEP_SCALE_X: return gsk_transform_scale(t, factor(s.by), 1);
    case BN_STEP_SCALE_Y: return gsk_transform_scale(t, 1, factor(s.by));
    case BN_STEP_ROTATE: return gsk_transform_rotate(t, turn(s.by));
    case BN_STEP_ROTATE_X: return gsk_transform_rotate_3d(t, turn(s.by), graphene_vec3_init_from_vec3(&axis, graphene_vec3_x_axis()));
    case BN_STEP_ROTATE_Y: return gsk_transform_rotate_3d(t, turn(s.by), graphene_vec3_init_from_vec3(&axis, graphene_vec3_y_axis()));
    case BN_STEP_SKEW_X: return gsk_transform_skew(t, slant(s.by), 0);
    case BN_STEP_SKEW_Y: return gsk_transform_skew(t, 0, slant(s.by));
    case BN_STEP_PERSPECTIVE: return s.by > 0 ? gsk_transform_perspective(t, MAX(s.by, 1)) : t;
    default: return t;
    }
}

GskTransform *bn_transform(GskTransform *t, const BnLook *l, const BnPlay *play, float w, float h) {
    if (!l->transformed && !(l->rare && l->rare->n_steps) && !play) return t;
    const BnTransform *m = &l->transform;
    if (play && play->lift != 0) t = gsk_transform_translate(t, &GRAPHENE_POINT_INIT(0, play->lift * h));
    float ox = CLAMP(w * m->origin_x, -BN_FAR, BN_FAR), oy = CLAMP(h * m->origin_y, -BN_FAR, BN_FAR);
    t = gsk_transform_translate(t, &GRAPHENE_POINT_INIT(ox, oy));
    if (l->rare && l->rare->n_steps) {
        for (int i = 0; i < l->rare->n_steps; i++) t = add_step(t, l->rare->steps[i]);
    } else {
        if (m->x != 0 || m->y != 0) t = gsk_transform_translate(t, &GRAPHENE_POINT_INIT(CLAMP(m->x, -BN_FAR, BN_FAR), CLAMP(m->y, -BN_FAR, BN_FAR)));
        if (m->rotate != 0) t = gsk_transform_rotate(t, turn(m->rotate));
        if (m->skew_x != 0 || m->skew_y != 0) t = gsk_transform_skew(t, slant(m->skew_x), slant(m->skew_y));
        float sx = factor(m->scale_x), sy = factor(m->scale_y);
        if (sx != 1 || sy != 1) t = gsk_transform_scale(t, sx, sy);
    }
    if (play && play->turn != 0) t = gsk_transform_rotate(t, turn(play->turn));
    if (play && play->scale != 1) t = gsk_transform_scale(t, factor(play->scale), factor(play->scale));
    return gsk_transform_translate(t, &GRAPHENE_POINT_INIT(-ox, -oy));
}

GskTransform *bn_perspective(GskTransform *t, const BnLook *l, float w, float h) {
    if (!l->rare || l->rare->perspective <= 0) return t;
    graphene_point_t middle = GRAPHENE_POINT_INIT(w / 2, h / 2);
    t = gsk_transform_perspective(gsk_transform_translate(t, &middle), MAX(l->rare->perspective, 1));
    return gsk_transform_translate(t, &GRAPHENE_POINT_INIT(-middle.x, -middle.y));
}

gboolean bn_is_turned_away(const BnLook *l) {
    if (!l->rare || !l->rare->back_hidden || !l->rare->n_steps) return FALSE;
    GskTransform *t = bn_transform(NULL, l, NULL, 0, 0);
    graphene_matrix_t m;
    gsk_transform_to_matrix(t, &m);
    gsk_transform_unref(t);
    /* What the axis towards the eye keeps of itself. */
    return graphene_matrix_get_value(&m, 2, 2) < 0;
}

/* ---- from one look to the next ---- */

/* The time that a group of properties takes, or one with no time at all. */
static BnTiming timing_of(const BnLook *l, uint32_t group) {
    for (int i = l->rare ? l->rare->n_timings - 1 : -1; i >= 0; i--) if (l->rare->timings[i].props & group) return l->rare->timings[i];
    BnTiming t = {.ms = l->animated && l->animate & group ? l->ms : 0, .delay = l->delay, .props = l->animate & group};
    memcpy(t.easing, l->easing, sizeof t.easing);
    return t;
}

/* How far a spring that starts at rest is after so many seconds, from 0 to 1 and past it. `rest` is what
 * is left of its swing. */
static double spring_at(const BnTiming *t, double s, double *rest) {
    double k = CLAMP(t->stiffness, 0.01, 1e5), m = CLAMP(t->mass, 0.001, 1e4), c = CLAMP(t->damping, 0.01, 1e5), w0 = sqrt(k / m), z = c / (2 * sqrt(k * m));
    if (z < 1) {
        double wd = w0 * sqrt(1 - z * z), e = exp(-z * w0 * s);
        *rest = e / sqrt(1 - z * z);
        return 1 - e * (cos(wd * s) + z * w0 / wd * sin(wd * s));
    }
    if (z - 1 < 1e-4) { double e = exp(-w0 * s) * (1 + w0 * s); *rest = e; return 1 - e; }
    double r = w0 * sqrt(z * z - 1), a = -z * w0 + r, b = -z * w0 - r, e = (b * exp(a * s) - a * exp(b * s)) / (b - a);
    *rest = fabs(e);
    return 1 - e;
}

float bn_progress(const BnLook *l, uint32_t group, double ms, gboolean *moves) {
    BnTiming t = timing_of(l, group);
    double at = ms - (double)t.delay;
    if (!t.props || (t.ms <= 0 && t.stiffness <= 0 && at >= 0)) return 1;
    if (at < 0) { *moves = TRUE; return 0; }
    if (t.stiffness > 0) {
        double rest, x = spring_at(&t, at / 1000, &rest);
        if (rest < 0.001 || at > 20000) return 1;
        *moves = TRUE;
        return (float)x;
    }
    if (at < t.ms) *moves = TRUE;
    return bn_ease(t.easing, (float)(at / t.ms));
}

gboolean bn_eases(const BnLook *l, uint32_t group) {
    BnTiming t = timing_of(l, group);
    return t.props && (t.ms > 0 || t.stiffness > 0);
}

/* What a filter does nothing with. */
static BnFilter idle_filter(BnFilter f) {
    for (int i = 0; i < 20 && f.kind == BN_FILTER_COLORS; i++) f.v[i] = i % 6 ? 0 : 1;
    if (f.kind == BN_FILTER_BLUR) f.v[0] = 0;
    if (f.kind == BN_FILTER_SHADOW) f.color &= 0xffffff00;
    return f;
}

/* The filters at `t`. A list that has more than the other grows out of nothing or into it; lists of
 * different kinds change at once. */
static void mix_filters(BnFilter **out, uint16_t *n, const BnFilter *a, int na, const BnFilter *b, int nb, float t) {
    int count = MAX(na, nb);
    BnFilter *f = calloc((size_t)MAX(count, 1), sizeof *f);
    for (int i = 0; i < count; i++) {
        BnFilter x = i < na ? a[i] : idle_filter(b[i]), y = i < nb ? b[i] : idle_filter(a[i]);
        f[i] = y;
        if (x.kind != y.kind) { if (nb) memcpy(f, b, (size_t)nb * sizeof *f); count = nb; break; }
        for (int k = 0; k < 20; k++) f[i].v[k] = mix(x.v[k], y.v[k], t);
        f[i].color = bn_mix_color(x.color, y.color, t);
    }
    free(*out);
    *out = f;
    *n = (uint16_t)count;
}

static void mix_offsets(BnOffset *out, const BnOffset *a, const BnOffset *b, int n, float t) {
    for (int i = 0; i < n; i++) out[i] = (BnOffset){mix(a[i].px, b[i].px, t), mix(a[i].share, b[i].share, t)};
}

/* A flat transform as steps, or as many still ones as `like` has if it does nothing. */
static int steps_of(const BnLook *l, const BnTransformStep *like, int n_like, BnTransformStep *out, int cap) {
    const BnTransform *m = &l->transform;
    if (l->rare && l->rare->n_steps) {
        int n = MIN(l->rare->n_steps, cap);
        memcpy(out, l->rare->steps, (size_t)n * sizeof *out);
        return n;
    }
    gboolean still = m->x == 0 && m->y == 0 && m->rotate == 0 && m->skew_x == 0 && m->skew_y == 0 && m->scale_x == 1 && m->scale_y == 1;
    if (still) {
        int n = MIN(n_like, cap);
        for (int i = 0; i < n; i++) out[i] = (BnTransformStep){like[i].kind, like[i].kind >= BN_STEP_SCALE && like[i].kind <= BN_STEP_SCALE_Y ? 1 : like[i].kind == BN_STEP_PERSPECTIVE ? like[i].by : 0};
        return n;
    }
    /* What it has is put into the steps of the other, the first of each kind. */
    float left[] = {m->x, m->y, 1, m->scale_x, m->scale_y, m->rotate, 0, 0, m->skew_x, m->skew_y};
    int n = MIN(n_like, cap);
    for (int i = 0; i < n; i++) {
        uint8_t k = like[i].kind;
        gboolean scales = k >= BN_STEP_SCALE && k <= BN_STEP_SCALE_Y;
        out[i] = (BnTransformStep){k, k == BN_STEP_PERSPECTIVE ? like[i].by : k < G_N_ELEMENTS(left) ? left[k] : 0};
        if (k < G_N_ELEMENTS(left)) left[k] = scales ? 1 : 0;
    }
    return n;
}

static void mix_steps(BnRare *r, const BnLook *a, const BnLook *b, float t) {
    enum { MOST = 32 };
    BnTransformStep x[MOST], y[MOST];
    const BnTransformStep *sa = a->rare ? a->rare->steps : NULL, *sb = b->rare ? b->rare->steps : NULL;
    int na = a->rare ? a->rare->n_steps : 0, nb = b->rare ? b->rare->n_steps : 0;
    if (!na && !nb) return;
    na = steps_of(a, sb, nb, x, MOST);
    nb = steps_of(b, sa, na, y, MOST);
    /* Lists that do not match change at once. */
    if (na != nb) return;
    for (int i = 0; i < na; i++) if (x[i].kind != y[i].kind) return;
    free(r->steps);
    r->steps = calloc((size_t)MAX(na, 1), sizeof *r->steps);
    r->n_steps = (uint16_t)na;
    for (int i = 0; i < na; i++) r->steps[i] = (BnTransformStep){x[i].kind, mix(x[i].by, y[i].by, t)};
}

static void *copy_of(const void *p, size_t n) {
    void *out = malloc(n ? n : 1);
    if (n) memcpy(out, p, n);
    return out;
}

BnRare *bn_copy_rare(const BnRare *from) {
    if (!from) return NULL;
    BnRare *r = copy_of(from, sizeof *from);
    r->filters = copy_of(from->filters, from->n_filters * sizeof *r->filters);
    r->backdrop = copy_of(from->backdrop, from->n_backdrop * sizeof *r->backdrop);
    r->shape.points = copy_of(from->shape.points, from->shape.n * 2 * sizeof *r->shape.points);
    r->mask.stops = copy_of(from->mask.stops, from->mask.n * sizeof *r->mask.stops);
    r->steps = copy_of(from->steps, from->n_steps * sizeof *r->steps);
    r->timings = copy_of(from->timings, from->n_timings * sizeof *r->timings);
    return r;
}

/* The mask at `t`, if both have one of the same kind with as many stops. */
static void mix_masks(BnRare *r, const BnRare *a, const BnRare *b, float t) {
    if (!a || !b || !a->masked || !b->masked || a->mask.kind != b->mask.kind || a->mask.n != b->mask.n) return;
    r->mask.angle = mix(a->mask.angle, b->mask.angle, t);
    r->mask.x = mix(a->mask.x, b->mask.x, t);
    r->mask.y = mix(a->mask.y, b->mask.y, t);
    for (int i = 0; i < r->mask.n; i++) r->mask.stops[i] = (BnStop){bn_mix_color(a->mask.stops[i].color, b->mask.stops[i].color, t), mix(a->mask.stops[i].at, b->mask.stops[i].at, t)};
}

BnRare *bn_mix_rare(const BnLook *from, const BnLook *to, double ms) {
    const BnRare *a = from->rare, *b = to->rare;
    if (!a && !b) return NULL;
    BnRare *r = b ? bn_copy_rare(b) : calloc(1, sizeof *r);
    static const BnRare none;
    if (!a) a = &none;
    if (!b) b = &none;
    gboolean moves = FALSE;
    if (bn_eases(to, BN_ANIMATE_FILTER)) {
        float t = bn_progress(to, BN_ANIMATE_FILTER, ms, &moves);
        /* One that has a blur alone has it in its look. */
        BnFilter x = {.kind = BN_FILTER_BLUR, .v = {from->blur}}, y = {.kind = BN_FILTER_BLUR, .v = {to->blur}};
        const BnFilter *fa = a->filters, *fb = b->filters;
        int na = a->n_filters, nb = b->n_filters;
        if ((na || nb) && !na && from->blur > 0) { fa = &x; na = 1; }
        if ((na || nb) && !nb && to->blur > 0) { fb = &y; nb = 1; }
        if (na || nb) mix_filters(&r->filters, &r->n_filters, fa, na, fb, nb, t);
        if (a->n_backdrop || b->n_backdrop) mix_filters(&r->backdrop, &r->n_backdrop, a->backdrop, a->n_backdrop, b->backdrop, b->n_backdrop, t);
    }
    if (bn_eases(to, BN_ANIMATE_SHAPE) && a->shaped && b->shaped && a->shape.kind == b->shape.kind && a->shape.n == b->shape.n) {
        float t = bn_progress(to, BN_ANIMATE_SHAPE, ms, &moves);
        mix_offsets(r->shape.inset, a->shape.inset, b->shape.inset, 4, t);
        mix_offsets(r->shape.points, a->shape.points, b->shape.points, 2 * a->shape.n, t);
        for (int i = 0; i < 4; i++) r->shape.radius[i] = MAX(mix(a->shape.radius[i], b->shape.radius[i], t), 0);
    }
    if (bn_eases(to, BN_ANIMATE_MASK)) mix_masks(r, a, b, bn_progress(to, BN_ANIMATE_MASK, ms, &moves));
    if (bn_eases(to, BN_ANIMATE_TRANSFORM)) {
        float t = bn_progress(to, BN_ANIMATE_TRANSFORM, ms, &moves);
        mix_steps(r, from, to, t);
        r->perspective = a->perspective > 0 && b->perspective > 0 ? mix(a->perspective, b->perspective, t) : b->perspective;
        /* While it turns to where it is flat, its back is still its back. */
        r->back_hidden = b->back_hidden || (a->back_hidden && t < 1);
    }
    return r;
}

/* ---- what goes on by itself ---- */

gboolean bn_play(const BnRare *r, double ms, BnPlay *out) {
    double at = ms - (double)r->delay, one = MAX(r->ms, 1);
    *out = (BnPlay){0, 1, 1, 0};
    if (!(r->ms > 0)) return FALSE; /* nothing can go round in no time */
    if (r->times && at >= one * r->times) return FALSE;
    if (at < 0) return TRUE;
    float p = (float)fmod(at / one, 1), first = 2 * p, second = first - 1, k;
    static const float down[4] = {0.8f, 0, 1, 1}, up[4] = {0, 0, 0.2f, 1};
    switch (r->keyframes) {
    case BN_KEYFRAMES_SPIN: out->turn = 360 * bn_ease(r->easing, p); break;
    /* All is over after three quarters of the time. */
    case BN_KEYFRAMES_PING: k = bn_ease(r->easing, MIN(p / 0.75f, 1)); out->scale = 1 + k; out->opacity = 1 - k; break;
    case BN_KEYFRAMES_PULSE: k = p < 0.5f ? bn_ease(r->easing, first) : 1 - bn_ease(r->easing, second); out->opacity = 1 - k / 2; break;
    /* It falls faster and faster, and slows down on its way up. */
    case BN_KEYFRAMES_BOUNCE: out->lift = -0.25f * (p < 0.5f ? 1 - bn_ease(down, first) : bn_ease(up, second)); break;
    default: break;
    }
    return TRUE;
}
