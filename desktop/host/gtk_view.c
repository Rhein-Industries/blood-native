/* The widget behind every node: drawing its look, placing what it holds, and easing from one look
 * to the next. */
#include "gtk_host.h"
#include <math.h>

static void speaks_init(GtkAccessibleInterface *a);
G_DEFINE_FINAL_TYPE_WITH_CODE(BnView, bn_view, GTK_TYPE_WIDGET, G_IMPLEMENT_INTERFACE(GTK_TYPE_ACCESSIBLE, speaks_init))

/* A larger blur looks much the same and takes seconds to draw. */
#define MOST_BLUR 200.f
/* Cairo counts in 1/256 points with 32 bits. Over what does not fit it crashes, or takes a curve
 * apart without end. So larger views are drawn up to here only, and one that lies farther away from
 * the window is not drawn. */
#define MOST_SIZE 4e6f
#define FAR 2e6f
#define MOST_LINE 1e4f

static float line(float x) { return CLAMP(x, -MOST_LINE, MOST_LINE); }

/* ---- drawing ---- */

static GskRoundedRect rounded(const BnLook *l, float w, float h, float grow) {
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

/* What the border and `pad` leave of a shape, with the corners that go with it. */
static GskRoundedRect inner_shape(const BnLook *l, GskRoundedRect shape, BnSides pad) {
    const BnSides *b = &l->border;
    gsk_rounded_rect_shrink(&shape, line(b->top + pad.top), line(b->right + pad.right), line(b->bottom + pad.bottom), line(b->left + pad.left));
    return shape;
}

static void add_gradient(GtkSnapshot *snap, const BnGradient *g, const graphene_rect_t *box) {
    if (!g->n) return;
    float w = box->size.width, h = box->size.height;
    GskColorStop *s = g_new0(GskColorStop, MAX(g->n, 2));
    float last = 0;
    for (int i = 0; i < MAX(g->n, 2); i++) {
        const BnStop *from = &g->stops[MIN(i, g->n - 1)];
        last = CLAMP(MAX(from->at, last), 0, 1);
        s[i] = (GskColorStop){last, bn_rgba(from->color)};
    }
    gsize n = (gsize)MAX(g->n, 2);
    if (g->kind == 0) {
        /* The line through the center is long enough for the corners to get the end colors. */
        double a = g->angle * G_PI / 180, dx = sin(a), dy = -cos(a);
        double half = (fabs(w * dx) + fabs(h * dy)) / 2;
        graphene_point_t p0 = GRAPHENE_POINT_INIT((float)(w / 2 - dx * half), (float)(h / 2 - dy * half));
        graphene_point_t p1 = GRAPHENE_POINT_INIT((float)(w / 2 + dx * half), (float)(h / 2 + dy * half));
        if (g->repeating) gtk_snapshot_append_repeating_linear_gradient(snap, box, &p0, &p1, s, n);
        else gtk_snapshot_append_linear_gradient(snap, box, &p0, &p1, s, n);
    } else {
        graphene_point_t c = GRAPHENE_POINT_INIT(g->x * w, g->y * h);
        if (g->kind == 1) {
            /* Farthest corner: an ellipse with the proportions of the farthest sides. */
            float rx = MAX(c.x, w - c.x), ry = MAX(c.y, h - c.y);
            if (g->angle != 0) { rx = ry = hypotf(rx, ry); } else { rx *= (float)G_SQRT2; ry *= (float)G_SQRT2; }
            if (rx <= 0 || ry <= 0) { g_free(s); return; }
            if (g->repeating) gtk_snapshot_append_repeating_radial_gradient(snap, box, &c, rx, ry, 0, 1, s, n);
            else gtk_snapshot_append_radial_gradient(snap, box, &c, rx, ry, 0, 1, s, n);
        } else {
            gtk_snapshot_append_conic_gradient(snap, box, &c, g->angle, s, n);
        }
    }
    g_free(s);
}

static void add_line_border(GtkSnapshot *snap, const BnLook *l, float w, float h) {
    if (l->border_style == BN_LINE_NONE) return;
    float widths[4] = {line(l->border.top), line(l->border.right), line(l->border.bottom), line(l->border.left)};
    if (l->border_style == BN_LINE_SOLID) {
        GskRoundedRect r = rounded(l, w, h, 0);
        GdkRGBA c[4];
        for (int i = 0; i < 4; i++) c[i] = bn_rgba(l->border_color[i]);
        gtk_snapshot_append_border(snap, &r, widths, c);
        return;
    }
    for (int i = 0; i < 4; i++) {
        float t = widths[i];
        if (t <= 0) continue;
        GdkRGBA c = bn_rgba(l->border_color[i]);
        /* Each side runs from the middle of one corner to the middle of the next. */
        GskPathBuilder *b = gsk_path_builder_new();
        for (int end = 0; end < 2; end++) {
            int k = (i + end) % 4;
            float r = CLAMP(l->radius[k], 0, MIN(MIN(w, h) / 2, MOST_LINE)), in = r > 0 ? r : t / 2, out = MAX(r - t / 2, 0);
            float x = k == 0 || k == 3 ? in : w - in, y = k < 2 ? in : h - in, from = (float)G_PI * (1 + (float)k / 2 + (end ? 0 : 0.25f)), to = from + (float)G_PI / 4;
            if (end) gsk_path_builder_line_to(b, x + out * cosf(from), y + out * sinf(from));
            else gsk_path_builder_move_to(b, x + out * cosf(from), y + out * sinf(from));
            if (out > 0) gsk_path_builder_svg_arc_to(b, out, out, 0, FALSE, TRUE, x + out * cosf(to), y + out * sinf(to));
        }
        GskPath *path = gsk_path_builder_free_to_path(b);
        GskStroke *stroke = gsk_stroke_new(t);
        gsk_stroke_set_line_cap(stroke, l->border_style == BN_LINE_DOTTED ? GSK_LINE_CAP_ROUND : GSK_LINE_CAP_BUTT);
        /* Those that are too fine to see are too many to draw. */
        float dash[2] = {l->border_style == BN_LINE_DASHED ? 3 * t : 0, l->border_style == BN_LINE_DASHED ? 3 * t : 2 * t};
        if (t * 1e4f > w + h) gsk_stroke_set_dash(stroke, dash, 2);
        gtk_snapshot_append_stroke(snap, path, stroke, &c);
        gsk_stroke_free(stroke);
        gsk_path_unref(path);
    }
}

static void add_image(GtkSnapshot *snap, BnView *v, graphene_rect_t box) {
    BnIn in = {v->content, v->content + v->content_len, 0};
    BnImage i = bn_image(&in);
    double iw = gdk_paintable_get_intrinsic_width(v->image), ih = gdk_paintable_get_intrinsic_height(v->image);
    if (iw <= 0 || ih <= 0) { iw = box.size.width; ih = box.size.height; }
    iw /= i.density > 0 ? i.density : 1;
    ih /= i.density > 0 ? i.density : 1;
    double sx = box.size.width / iw, sy = box.size.height / ih, k = 1;
    double w, h;
    if (i.fit == BN_FIT_FILL) { w = box.size.width; h = box.size.height; }
    else {
        if (i.fit == BN_FIT_CONTAIN) k = MIN(sx, sy);
        else if (i.fit == BN_FIT_COVER) k = MAX(sx, sy);
        else if (i.fit == BN_FIT_SCALE_DOWN) k = MIN(1, MIN(sx, sy));
        w = iw * k; h = ih * k;
    }
    gtk_snapshot_push_clip(snap, &box);
    if (i.tint) gtk_snapshot_push_mask(snap, GSK_MASK_MODE_ALPHA);
    gtk_snapshot_save(snap);
    gtk_snapshot_translate(snap, &GRAPHENE_POINT_INIT((float)(box.origin.x + (box.size.width - w) / 2), (float)(box.origin.y + (box.size.height - h) / 2)));
    gdk_paintable_snapshot(v->image, snap, w, h);
    gtk_snapshot_restore(snap);
    if (i.tint) {
        GdkRGBA c = bn_rgba(i.tint);
        gtk_snapshot_pop(snap);
        gtk_snapshot_append_color(snap, &c, &box);
        gtk_snapshot_pop(snap);
    }
    gtk_snapshot_pop(snap);
}

/* The shadows at time `t`. One that only one side has grows out of nothing or into it. */
static void mix_shadows(BnView *v, BnLook *l, float t) {
    const BnLook *a = &v->from, *b = &v->look;
    int n = MAX(a->n_shadows, b->n_shadows);
    v->mixed = g_renew(BnShadow, v->mixed, MAX(n, 1));
    for (int i = 0; i < n; i++) {
        BnShadow x = i < a->n_shadows ? a->shadows[i] : b->shadows[i], y = i < b->n_shadows ? b->shadows[i] : a->shadows[i];
        if (i >= a->n_shadows) x.color &= 0xffffff00;
        if (i >= b->n_shadows) y.color &= 0xffffff00;
        v->mixed[i] = (BnShadow){x.x + (y.x - x.x) * t, x.y + (y.y - x.y) * t, x.blur + (y.blur - x.blur) * t, x.spread + (y.spread - x.spread) * t, bn_mix_color(x.color, y.color, t), y.inset};
    }
    l->shadows = v->mixed;
    l->n_shadows = (uint16_t)n;
}

/* The look at this moment, on the way from `from` to `look`. Its lists belong to the view. */
static BnLook current_look(BnView *v) {
    BnLook l = v->look;
    if (!v->since) return l;
    float t = v->progress;
    const BnLook *a = &v->from;
    if (l.animate & BN_ANIMATE_COLORS) {
        l.bg = bn_mix_color(a->bg, l.bg, t);
        for (int i = 0; i < 4; i++) l.border_color[i] = bn_mix_color(a->border_color[i], l.border_color[i], t);
        l.outline_color = bn_mix_color(a->outline_color, l.outline_color, t);
    }
    if (l.animate & BN_ANIMATE_SHADOW && (a->n_shadows || l.n_shadows)) mix_shadows(v, &l, t);
    if (l.animate & BN_ANIMATE_OPACITY) l.opacity = a->opacity + (l.opacity - a->opacity) * t;
    if (l.animate & BN_ANIMATE_TRANSFORM) {
        const float *x = (const float *)&a->transform;
        float *y = (float *)&l.transform;
        for (size_t i = 0; i < sizeof l.transform / sizeof(float); i++) y[i] = x[i] + (y[i] - x[i]) * t;
        l.transformed = a->transformed || l.transformed;
    }
    return l;
}

static BnRect current_frame(BnView *v) {
    BnRect f = v->frame, a = v->from_frame;
    if (!v->since || !(v->look.animate & BN_ANIMATE_FRAME)) return f;
    float t = v->progress;
    return (BnRect){a.x + (f.x - a.x) * t, a.y + (f.y - a.y) * t, MAX(a.w + (f.w - a.w) * t, 0), MAX(a.h + (f.h - a.h) * t, 0)};
}

graphene_rect_t bn_inside(BnView *v, const BnLook *l, float w, float h) {
    float left = v->pad.left + l->border.left, top = v->pad.top + l->border.top;
    return GRAPHENE_RECT_INIT(left, top, MAX(w - left - v->pad.right - l->border.right, 0), MAX(h - top - v->pad.bottom - l->border.bottom, 0));
}

/* Whatever a scrolling view does not show is left out: long lists are slow to draw otherwise. */
static void add_shown(BnView *holder, GtkWidget *child, GtkSnapshot *snap) {
    GtkAdjustment *x = gtk_scrolled_window_get_hadjustment(GTK_SCROLLED_WINDOW(gtk_widget_get_ancestor(GTK_WIDGET(holder), GTK_TYPE_SCROLLED_WINDOW)));
    GtkAdjustment *y = gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(gtk_widget_get_ancestor(GTK_WIDGET(holder), GTK_TYPE_SCROLLED_WINDOW)));
    graphene_rect_t page = GRAPHENE_RECT_INIT((float)gtk_adjustment_get_value(x), (float)gtk_adjustment_get_value(y), (float)gtk_adjustment_get_page_size(x), (float)gtk_adjustment_get_page_size(y)), at;
    GtkSnapshot *own = gtk_snapshot_new();
    gtk_widget_snapshot_child(GTK_WIDGET(holder), child, own);
    GskRenderNode *node = gtk_snapshot_free_to_node(own);
    if (!node) return;
    gsk_render_node_get_bounds(node, &at);
    if (graphene_rect_intersection(&page, &at, NULL)) gtk_snapshot_append_node(snap, node);
    gsk_render_node_unref(node);
}

/* Whether a child of `v` at `f` is too far away from the window. One far down in a long list is not
 * once the list is scrolled there. */
static gboolean is_far(BnView *v, BnRect f) {
    if (fabsf(f.x) <= FAR && fabsf(f.y) <= FAR) return FALSE;
    graphene_point_t at;
    if (!bn_stage || !gtk_widget_compute_point(GTK_WIDGET(v), GTK_WIDGET(bn_stage), &GRAPHENE_POINT_INIT(f.x, f.y), &at)) return TRUE;
    /* A large one may start far above and still reach into the window. */
    gboolean near = at.x <= FAR && at.y <= FAR && at.x >= -4 * FAR && at.y >= -4 * FAR && at.x + f.w >= -FAR && at.y + f.h >= -FAR;
    return !near;
}

/* GTK keeps what a view drew, so one that left out what was too far away has to look again when it moves. */
void bn_view_look_again(BnView *v) {
    for (GtkWidget *c = gtk_widget_get_first_child(GTK_WIDGET(v)); c; c = gtk_widget_get_next_sibling(c)) {
        if (!BN_IS_VIEW(c) || !BN_VIEW(c)->leaves_out) continue;
        gtk_widget_queue_draw(c);
        bn_view_look_again(BN_VIEW(c));
    }
}

static void add_children(BnView *v, GtkSnapshot *snap) {
    for (GtkWidget *c = gtk_widget_get_first_child(GTK_WIDGET(v)); c; c = gtk_widget_get_next_sibling(c)) {
        if (v->is_holder) { add_shown(v, c, snap); continue; }
        if (BN_IS_VIEW(c) && is_far(v, current_frame(BN_VIEW(c)))) {
            for (GtkWidget *w = GTK_WIDGET(v); w; w = gtk_widget_get_parent(w)) if (BN_IS_VIEW(w)) BN_VIEW(w)->leaves_out = TRUE;
            continue;
        }
        gtk_widget_snapshot_child(GTK_WIDGET(v), c, snap);
    }
}

static void snapshot(GtkWidget *w, GtkSnapshot *snap) {
    BnView *v = BN_VIEW(w);
    /* GTK knows whole points only, which are too coarse on a screen with a scale such as 1.25. */
    BnRect f = current_frame(v);
    float width = MIN(v->id ? f.w : (float)gtk_widget_get_width(w), MOST_SIZE), height = MIN(v->id ? f.h : (float)gtk_widget_get_height(w), MOST_SIZE);
    BnLook l = current_look(v);
    GskRoundedRect shape = rounded(&l, width, height, 0);
    graphene_rect_t box = GRAPHENE_RECT_INIT(0, 0, width, height);
    /* GSK blurs a picture of all that is inside. One that is too large would leave the whole window
     * empty, so such a view stays sharp. */
    gboolean blurs = l.blur > 0 && width < 16000 && height < 16000 && width * height < 4e7f;
    if (blurs) {
        gtk_snapshot_push_blur(snap, MIN(l.blur, MOST_BLUR) * 2);
        gtk_snapshot_push_clip(snap, &GRAPHENE_RECT_INIT(-1000, -1000, width + 2000, height + 2000));
    }
    for (int i = l.n_shadows - 1; i >= 0; i--) {
        const BnShadow *s = &l.shadows[i];
        GdkRGBA c = bn_rgba(s->color);
        /* GSK, like CSS, blurs with half the given radius as deviation. */
        if (!s->inset) gtk_snapshot_append_outset_shadow(snap, &shape, &c, line(s->x), line(s->y), line(s->spread), CLAMP(s->blur, 0, MOST_BLUR));
    }
    if (l.bg & 0xff || l.n_gradients) {
        gtk_snapshot_push_rounded_clip(snap, &shape);
        GdkRGBA c = bn_rgba(l.bg);
        if (l.bg & 0xff) gtk_snapshot_append_color(snap, &c, &box);
        for (int i = l.n_gradients - 1; i >= 0; i--) add_gradient(snap, &l.gradients[i], &box);
        gtk_snapshot_pop(snap);
    }
    for (int i = l.n_shadows - 1; i >= 0; i--) {
        const BnShadow *s = &l.shadows[i];
        GdkRGBA c = bn_rgba(s->color);
        if (s->inset) gtk_snapshot_append_inset_shadow(snap, &shape, &c, line(s->x), line(s->y), line(s->spread), CLAMP(s->blur, 0, MOST_BLUR));
    }
    add_line_border(snap, &l, width, height);

    graphene_rect_t inside = bn_inside(v, &l, width, height);
    gboolean clip = l.clip || v->kind == BN_KIND_SCROLL;
    GskRoundedRect hole = inner_shape(&l, shape, (BnSides){0});
    if (clip) gtk_snapshot_push_rounded_clip(snap, &hole);
    GdkRGBA ink;
    gtk_widget_get_color(w, &ink);
    if (v->layout && !v->inner) {
        if (pango_layout_get_width(v->layout) >= 0) pango_layout_set_width(v->layout, bn_units(inside.size.width + BN_HAIR));
        gtk_snapshot_save(snap);
        gtk_snapshot_translate(snap, &GRAPHENE_POINT_INIT(inside.origin.x + bn_text_shift(v->layout, inside.size.width), inside.origin.y));
        gtk_snapshot_append_layout(snap, v->layout, &ink);
        gtk_snapshot_restore(snap);
    }
    if (v->image) {
        gboolean round = l.radius[0] > 0 || l.radius[1] > 0 || l.radius[2] > 0 || l.radius[3] > 0;
        GskRoundedRect frame = inner_shape(&l, shape, v->pad);
        if (round) gtk_snapshot_push_rounded_clip(snap, &frame);
        add_image(snap, v, inside);
        if (round) gtk_snapshot_pop(snap);
    }
    if (v->kind == BN_KIND_CANVAS && v->content && inside.size.width > 0 && inside.size.height > 0) {
        /* This becomes a picture of the whole drawing, which has to fit into memory. */
        inside.size.width = MIN(inside.size.width, 1e5f);
        inside.size.height = MIN(inside.size.height, 4e7f / inside.size.width);
        cairo_t *cr = gtk_snapshot_append_cairo(snap, &inside);
        cairo_translate(cr, inside.origin.x, inside.origin.y);
        BnIn in = {v->content, v->content + v->content_len, 0};
        bn_canvas_paint(cr, &in, bn_pango(), ink);
        cairo_destroy(cr);
    }
    add_children(v, snap);
    if (v->hint && GTK_IS_TEXT_VIEW(v->edit) && !v->composing && gtk_text_buffer_get_char_count(gtk_text_view_get_buffer(GTK_TEXT_VIEW(v->edit))) == 0) {
        pango_layout_set_width(v->hint, bn_units(inside.size.width));
        gtk_snapshot_save(snap);
        gtk_snapshot_translate(snap, &inside.origin);
        gtk_snapshot_append_layout(snap, v->hint, &ink);
        gtk_snapshot_restore(snap);
    }
    if (clip) gtk_snapshot_pop(snap);
    if (l.outline_width > 0) {
        float wide = line(l.outline_width);
        GskRoundedRect r = rounded(&l, width, height, line(l.outline_offset) + wide);
        float widths[4] = {wide, wide, wide, wide};
        GdkRGBA c = bn_rgba(l.outline_color), cs[4] = {c, c, c, c};
        gtk_snapshot_append_border(snap, &r, widths, cs);
    }
    if (blurs) {
        gtk_snapshot_pop(snap);
        gtk_snapshot_pop(snap);
    }
}

/* ---- layout ---- */

static GskTransform *child_transform(BnView *c, BnRect f, float dx, float dy) {
    BnLook l = current_look(c);
    GskTransform *t = gsk_transform_translate(NULL, &GRAPHENE_POINT_INIT(f.x - dx, f.y - dy));
    if (!l.transformed) return t;
    const BnTransform *m = &l.transform;
    float ox = CLAMP(f.w * m->origin_x, -FAR, FAR), oy = CLAMP(f.h * m->origin_y, -FAR, FAR);
    t = gsk_transform_translate(t, &GRAPHENE_POINT_INIT(ox + CLAMP(m->x, -FAR, FAR), oy + CLAMP(m->y, -FAR, FAR)));
    /* GSK takes a full turn off again and again, which has no end for an angle that is large enough. One on
     * the way with a curve that goes far past its ends is. */
    if (m->rotate != 0) t = gsk_transform_rotate(t, remainderf(m->rotate, 360));
    /* A quarter turn would make it endless. */
    if (m->skew_x != 0 || m->skew_y != 0) t = gsk_transform_skew(t, CLAMP(remainderf(m->skew_x, 180), -89, 89), CLAMP(remainderf(m->skew_y, 180), -89, 89));
    /* A scale of zero has no inverse, which GTK needs to find what is under the pointer. */
    float sx = m->scale_x == 0 ? 0.0001f : CLAMP(m->scale_x, -100, 100), sy = m->scale_y == 0 ? 0.0001f : CLAMP(m->scale_y, -100, 100);
    if (sx != 1 || sy != 1) t = gsk_transform_scale(t, sx, sy);
    return gsk_transform_translate(t, &GRAPHENE_POINT_INIT(-ox, -oy));
}

static void measure(GtkWidget *w, GtkOrientation o, int for_size, int *min, int *nat, int *min_base, int *nat_base) {
    (void)for_size;
    BnView *v = BN_VIEW(w);
    gboolean across = o == GTK_ORIENTATION_HORIZONTAL;
    /* Only the content of a scrolling view tells GTK its size; the core decides all others. */
    BnView *s = v->is_holder ? bn_owner(gtk_widget_get_parent(w)) : NULL;
    int size = s && (across ? s->scroll_x : s->scroll_y) ? (int)ceilf(across ? v->extent_w : v->extent_h) : 0;
    *min = *nat = size;
    *min_base = *nat_base = -1;
}

/* The pointer has to find all of a view, so parts of a point count as one. */
static int whole_points(float x) { return (int)ceilf(MAX(x, 0) - 0.01f); }

static void size_allocate(GtkWidget *w, int width, int height, int baseline) {
    (void)baseline;
    BnView *v = BN_VIEW(w);
    float dx = 0, dy = 0;
    if (v->is_holder) {
        BnView *s = bn_owner(gtk_widget_get_parent(w));
        if (s) { dx = s->look.border.left; dy = s->look.border.top; }
    }
    for (GtkWidget *c = gtk_widget_get_first_child(w); c; c = gtk_widget_get_next_sibling(c)) {
        if (!gtk_widget_should_layout(c)) continue;
        if (BN_IS_VIEW(c)) {
            BnRect f = current_frame(BN_VIEW(c));
            gtk_widget_allocate(c, whole_points(f.w), whole_points(f.h), -1, child_transform(BN_VIEW(c), f, dx, dy));
        } else if (c == v->inner) {
            gboolean whole = v->kind == BN_KIND_SCROLL;
            float left = v->look.border.left + (whole ? 0 : v->pad.left), top = v->look.border.top + (whole ? 0 : v->pad.top);
            int cw = width - (int)(left + v->look.border.right + (whole ? 0 : v->pad.right));
            int ch = height - (int)(top + v->look.border.bottom + (whole ? 0 : v->pad.bottom));
            int need_w, need_h;
            /* GTK's labels put letters on whole points, which would break lines elsewhere than was measured. */
            if (GTK_IS_LABEL(c)) pango_context_set_round_glyph_positions(gtk_widget_get_pango_context(c), FALSE);
            gtk_widget_measure(c, GTK_ORIENTATION_HORIZONTAL, -1, &need_w, NULL, NULL, NULL);
            cw = MAX(cw, need_w);
            gtk_widget_measure(c, GTK_ORIENTATION_VERTICAL, cw, &need_h, NULL, NULL, NULL);
            /* A control that needs more height than it gets stays centered. */
            float lift = need_h > ch && !whole ? (float)(need_h - ch) / 2 : 0;
            gtk_widget_allocate(c, cw, MAX(ch, need_h), -1, gsk_transform_translate(NULL, &GRAPHENE_POINT_INIT(left, top - lift)));
        }
    }
    if (v == bn_stage) bn_root_resized(width, height);
}

/* ---- keyboard focus ---- */

static gboolean grab_focus(GtkWidget *w) {
    BnView *v = BN_VIEW(w);
    GtkWidget *to = v->edit ? v->edit : v->kind == BN_KIND_CONTROL ? v->inner : NULL;
    if (to) return gtk_widget_grab_focus(to);
    if (!(v->wants & BN_FOCUSABLE)) return FALSE;
    return GTK_WIDGET_CLASS(bn_view_parent_class)->grab_focus(w);
}

/* Where the focus goes from here is the core's to say, for Tab and for the arrow keys. */
static gboolean move_focus(GtkWidget *w, GtkDirectionType d) { (void)w, (void)d; return FALSE; }

/* ---- easing ---- */

static void rest(BnView *v) {
    v->since = 0;
    bn_look_free(&v->from);
    if (v->tick) gtk_widget_remove_tick_callback(GTK_WIDGET(v), v->tick);
    v->tick = 0;
}

static void refresh(BnView *v) {
    BnLook l = current_look(v);
    GtkWidget *w = GTK_WIDGET(v), *p = gtk_widget_get_parent(w);
    gtk_widget_set_opacity(w, l.opacity);
    if (p) gtk_widget_queue_allocate(p);
    gtk_widget_queue_draw(w);
}

static gboolean step(GtkWidget *w, GdkFrameClock *clock, gpointer data) {
    (void)data;
    BnView *v = BN_VIEW(w);
    double ms = (double)(gdk_frame_clock_get_frame_time(clock) - v->since) / 1000 - v->look.delay;
    float t = v->look.ms > 0 ? (float)(ms / v->look.ms) : 1;
    v->progress = bn_ease(v->look.easing, t);
    if (t >= 1) {
        v->tick = 0;
        v->since = 0;
        bn_look_free(&v->from);
        refresh(v);
        return G_SOURCE_REMOVE;
    }
    refresh(v);
    return G_SOURCE_CONTINUE;
}

static gboolean can_ease(BnView *v) {
    gboolean on = !bn_is_new(v);
    if (!on) return FALSE;
    g_object_get(gtk_widget_get_settings(GTK_WIDGET(v)), "gtk-enable-animations", &on, NULL);
    /* A view that has not been shown yet has nothing to start from. */
    return on && gtk_widget_get_mapped(GTK_WIDGET(v)) && gtk_widget_get_frame_clock(GTK_WIDGET(v)) && v->frame.w > 0;
}

/* Starts from what is on screen, so an interrupted change turns around where it is. */
static void ease_from(BnView *v, BnLook look, BnRect frame) {
    BnLook was = v->from;
    v->from = look;
    v->from.gradients = NULL;
    v->from.n_gradients = 0;
    /* `look` may point to `mixed` or to a look that is about to go. */
    size_t bytes = look.n_shadows * sizeof(BnShadow);
    v->from.shadows = bytes ? malloc(bytes) : NULL;
    if (bytes) memcpy(v->from.shadows, look.shadows, bytes);
    bn_look_free(&was);
    v->from_frame = frame;
    v->progress = 0;
    v->since = gdk_frame_clock_get_frame_time(gtk_widget_get_frame_clock(GTK_WIDGET(v)));
    if (!v->tick) v->tick = gtk_widget_add_tick_callback(GTK_WIDGET(v), step, NULL, NULL);
}

static const char *const cursor_names[] = {
    NULL, "default", "pointer", "text", "move", "grab", "grabbing", "not-allowed", "wait", "progress", "crosshair", "help",
    "ew-resize", "ns-resize", "nwse-resize", "nesw-resize", "col-resize", "row-resize", "zoom-in", "zoom-out", "none"};

void bn_view_cursor(BnView *v, const char *over) {
    const char *own = v->look.cursor < G_N_ELEMENTS(cursor_names) ? cursor_names[v->look.cursor] : NULL;
    if (!own) own = bn_edge_cursor(v->wants);
    gtk_widget_set_cursor_from_name(GTK_WIDGET(v), over ? over : own);
}

void bn_view_set_look(BnView *v, BnLook look) {
    BnLook at = current_look(v);
    BnRect frame = current_frame(v);
    gboolean ease = look.animated && look.ms > 0 && can_ease(v);
    BnLook old = v->look;
    v->look = look;
    if (ease) ease_from(v, at, frame);
    else rest(v);
    bn_look_free(&old);
    GtkWidget *w = GTK_WIDGET(v);
    if (look.cursor != at.cursor) bn_view_cursor(v, NULL);
    if (look.hidden) bn_drop_focus(w);
    /* This tells GTK that what is cut off is not under the pointer. It cuts what is drawn around the
     * view, too, so one with a shadow or a ring goes without. */
    gboolean cuts = (look.clip || v->kind == BN_KIND_SCROLL) && !(look.outline_width > 0);
    for (int i = 0; i < look.n_shadows; i++) if (!look.shadows[i].inset) cuts = FALSE;
    gtk_widget_set_overflow(w, cuts ? GTK_OVERFLOW_HIDDEN : GTK_OVERFLOW_VISIBLE);
    gtk_widget_set_visible(w, !look.hidden);
    gtk_widget_set_can_target(w, !look.inert && !(v->wants & BN_NO_POINTER));
    refresh(v);
}

void bn_view_set_frame(BnView *v, BnRect frame, BnSides pad) {
    BnRect at = current_frame(v);
    BnLook look = current_look(v);
    gboolean moved = memcmp(&frame, &v->frame, sizeof frame) != 0;
    gboolean ease = moved && v->look.animated && (v->look.animate & BN_ANIMATE_FRAME) && v->look.ms > 0 && can_ease(v);
    v->frame = frame;
    v->pad = pad;
    if (v->inner) bn_update_bars(v);
    if (ease) ease_from(v, look, at);
    gtk_widget_queue_allocate(GTK_WIDGET(v));
    refresh(v);
}

/* ---- life ---- */

static void dispose(GObject *o) {
    BnView *v = BN_VIEW(o);
    bn_view_goes(v);
    /* Losing the focus or its text while it is torn down must not reach the app as an edit. */
    bn_view_drop_content(v);
    rest(v);
    if (v->glide) gtk_widget_remove_tick_callback(GTK_WIDGET(v), v->glide);
    v->glide = 0;
    v->press = NULL;
    GtkWidget *c;
    while ((c = gtk_widget_get_first_child(GTK_WIDGET(o)))) gtk_widget_unparent(c);
    G_OBJECT_CLASS(bn_view_parent_class)->dispose(o);
}

static void finalize(GObject *o) {
    BnView *v = BN_VIEW(o);
    bn_look_free(&v->look);
    bn_look_free(&v->from);
    g_free(v->mixed);
    g_free(v->content);
    g_free(v->uri);
    g_free(v->held);
    g_free(v->label);
    g_free(v->help);
    g_free(v->value);
    G_OBJECT_CLASS(bn_view_parent_class)->finalize(o);
}

static void bn_view_class_init(BnViewClass *k) {
    G_OBJECT_CLASS(k)->dispose = dispose;
    G_OBJECT_CLASS(k)->finalize = finalize;
    GtkWidgetClass *w = GTK_WIDGET_CLASS(k);
    w->snapshot = snapshot;
    w->measure = measure;
    w->size_allocate = size_allocate;
    w->grab_focus = grab_focus;
    w->focus = move_focus;
    gtk_widget_class_set_css_name(w, "bnview");
}

/* GTK shows screen readers what is marked as hidden all the same, so it is left out here. */
static GtkAccessible *first_told(GtkWidget *w) {
    while (w && BN_IS_VIEW(w) && BN_VIEW(w)->said.hidden) w = gtk_widget_get_next_sibling(w);
    return w ? g_object_ref(GTK_ACCESSIBLE(w)) : NULL;
}

/* For each view that comes or goes GTK counts those in front of it, to tell screen readers its place. That is
 * minutes for ten thousand rows in one update. So with many changes it finds none to count, and screen readers
 * hear that the place is unknown, upon which they ask anew for what the view around holds. */
#define MANY_CHANGES 200

static GtkAccessible *first_child_told(GtkAccessible *a) {
    if (bn_applying && bn_changes > MANY_CHANGES) return NULL;
    return first_told(gtk_widget_get_first_child(GTK_WIDGET(a)));
}

static GtkAccessible *next_told(GtkAccessible *a) { return first_told(gtk_widget_get_next_sibling(GTK_WIDGET(a))); }

static void speaks_init(GtkAccessibleInterface *a) {
    a->get_first_accessible_child = first_child_told;
    a->get_next_accessible_sibling = next_told;
}

static void bn_view_init(BnView *v) {
    bn_look_plain(&v->look);
    bn_look_plain(&v->from);
}

BnView *bn_view_make(uint64_t id, uint32_t kind, uint8_t role) {
    BnView *v = g_object_new(BN_TYPE_VIEW, "accessible-role", bn_role_of(role, kind), NULL);
    v->id = id;
    v->kind = kind;
    v->role = role;
    if (kind == BN_KIND_SCROLL) {
        v->holder = g_object_new(BN_TYPE_VIEW, "accessible-role", GTK_ACCESSIBLE_ROLE_GENERIC, NULL);
        v->holder->is_holder = TRUE;
        GtkWidget *s = gtk_scrolled_window_new();
        gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(s), GTK_WIDGET(v->holder));
        /* A press on something half in view must not move it away; for the keyboard the core asks. */
        gtk_viewport_set_scroll_to_focus(GTK_VIEWPORT(gtk_scrolled_window_get_child(GTK_SCROLLED_WINDOW(s))), FALSE);
        bn_watch_scroller(v, s);
        bn_view_set_inner(v, s);
    }
    return v;
}

BnView *bn_holder(BnView *v) { return v->holder ? v->holder : v; }
