/* The widget behind every node: drawing its look, placing its children, holding GTK's own widgets
 * where a node is one, and easing from one look to the next. */
#include "gtk_host.h"
#include <math.h>

G_DEFINE_FINAL_TYPE(BnView, bn_view, GTK_TYPE_WIDGET)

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
        float v = q[i] > 0 ? MAX(q[i] * k + grow, 0) : 0;
        c[i] = GRAPHENE_SIZE_INIT(v, v);
    }
    gsk_rounded_rect_init(&r, &box, &c[0], &c[1], &c[2], &c[3]);
    return r;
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
    float widths[4] = {l->border.top, l->border.right, l->border.bottom, l->border.left};
    if (l->border_style == BN_LINE_SOLID) {
        GskRoundedRect r = rounded(l, w, h, 0);
        GdkRGBA c[4];
        for (int i = 0; i < 4; i++) c[i] = bn_rgba(l->border_color[i]);
        gtk_snapshot_append_border(snap, &r, widths, c);
        return;
    }
    graphene_rect_t box = GRAPHENE_RECT_INIT(0, 0, w, h);
    cairo_t *cr = gtk_snapshot_append_cairo(snap, &box);
    for (int i = 0; i < 4; i++) {
        float t = widths[i];
        if (t <= 0) continue;
        GdkRGBA c = bn_rgba(l->border_color[i]);
        double dash[2] = {l->border_style == BN_LINE_DASHED ? 3 * t : 0, l->border_style == BN_LINE_DASHED ? 3 * t : 2 * t};
        cairo_set_source_rgba(cr, c.red, c.green, c.blue, c.alpha);
        cairo_set_line_width(cr, t);
        cairo_set_line_cap(cr, l->border_style == BN_LINE_DOTTED ? CAIRO_LINE_CAP_ROUND : CAIRO_LINE_CAP_BUTT);
        cairo_set_dash(cr, dash, 2, 0);
        float m = MIN(w, h) / 2, r[4];
        for (int k = 0; k < 4; k++) r[k] = MIN(l->radius[k], m);
        double o = t / 2;
        cairo_new_path(cr);
        /* Each side runs from the middle of one corner to the middle of the next. */
        if (i == 0) { cairo_arc(cr, r[0] + (r[0] ? 0 : o), r[0] + (r[0] ? 0 : o), MAX(r[0] - o, 0), 1.25 * G_PI, 1.5 * G_PI); cairo_arc(cr, w - r[1] - (r[1] ? 0 : o), r[1] + (r[1] ? 0 : o), MAX(r[1] - o, 0), 1.5 * G_PI, 1.75 * G_PI); }
        if (i == 1) { cairo_arc(cr, w - r[1] - (r[1] ? 0 : o), r[1] + (r[1] ? 0 : o), MAX(r[1] - o, 0), 1.75 * G_PI, 2 * G_PI); cairo_arc(cr, w - r[2] - (r[2] ? 0 : o), h - r[2] - (r[2] ? 0 : o), MAX(r[2] - o, 0), 0, 0.25 * G_PI); }
        if (i == 2) { cairo_arc(cr, w - r[2] - (r[2] ? 0 : o), h - r[2] - (r[2] ? 0 : o), MAX(r[2] - o, 0), 0.25 * G_PI, 0.5 * G_PI); cairo_arc(cr, r[3] + (r[3] ? 0 : o), h - r[3] - (r[3] ? 0 : o), MAX(r[3] - o, 0), 0.5 * G_PI, 0.75 * G_PI); }
        if (i == 3) { cairo_arc(cr, r[3] + (r[3] ? 0 : o), h - r[3] - (r[3] ? 0 : o), MAX(r[3] - o, 0), 0.75 * G_PI, G_PI); cairo_arc(cr, r[0] + (r[0] ? 0 : o), r[0] + (r[0] ? 0 : o), MAX(r[0] - o, 0), G_PI, 1.25 * G_PI); }
        cairo_stroke(cr);
    }
    cairo_destroy(cr);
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

/* The look at this moment, on the way from `from` to `look`. Arrays belong to the source. */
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
    return (BnRect){a.x + (f.x - a.x) * t, a.y + (f.y - a.y) * t, a.w + (f.w - a.w) * t, a.h + (f.h - a.h) * t};
}

static void snapshot(GtkWidget *w, GtkSnapshot *snap) {
    BnView *v = BN_VIEW(w);
    float width = (float)gtk_widget_get_width(w), height = (float)gtk_widget_get_height(w);
    BnLook l = current_look(v);
    GskRoundedRect shape = rounded(&l, width, height, 0);
    graphene_rect_t box = GRAPHENE_RECT_INIT(0, 0, width, height);
    if (l.blur > 0) gtk_snapshot_push_blur(snap, l.blur * 2);
    for (int i = l.n_shadows - 1; i >= 0; i--) {
        const BnShadow *s = &l.shadows[i];
        GdkRGBA c = bn_rgba(s->color);
        /* GSK, like CSS, blurs with half the given radius as deviation. */
        if (!s->inset) gtk_snapshot_append_outset_shadow(snap, &shape, &c, s->x, s->y, s->spread, s->blur);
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
        if (s->inset) gtk_snapshot_append_inset_shadow(snap, &shape, &c, s->x, s->y, s->spread, s->blur);
    }
    add_line_border(snap, &l, width, height);

    float left = v->pad.left + l.border.left, top = v->pad.top + l.border.top;
    float right = v->pad.right + l.border.right, bottom = v->pad.bottom + l.border.bottom;
    graphene_rect_t inside = GRAPHENE_RECT_INIT(left, top, MAX(width - left - right, 0), MAX(height - top - bottom, 0));
    gboolean clip = l.clip || v->kind == BN_KIND_SCROLL;
    if (clip) gtk_snapshot_push_rounded_clip(snap, &shape);
    GdkRGBA ink;
    gtk_widget_get_color(w, &ink);
    if (v->layout && !v->inner) {
        /* The size was rounded to pixels after measuring; the lines must still break alike. */
        if (pango_layout_get_width(v->layout) >= 0) pango_layout_set_width(v->layout, (int)ceil((inside.size.width + 0.6) * PANGO_SCALE));
        gtk_snapshot_save(snap);
        gtk_snapshot_translate(snap, &inside.origin);
        gtk_snapshot_append_layout(snap, v->layout, &ink);
        gtk_snapshot_restore(snap);
    }
    if (v->image) add_image(snap, v, inside);
    if (v->kind == BN_KIND_CANVAS && v->content && inside.size.width > 0 && inside.size.height > 0) {
        cairo_t *cr = gtk_snapshot_append_cairo(snap, &inside);
        cairo_translate(cr, inside.origin.x, inside.origin.y);
        BnIn in = {v->content, v->content + v->content_len, 0};
        bn_canvas_paint(cr, &in, bn_pango(), ink);
        cairo_destroy(cr);
    }
    for (GtkWidget *c = gtk_widget_get_first_child(w); c; c = gtk_widget_get_next_sibling(c)) gtk_widget_snapshot_child(w, c, snap);
    if (v->hint && v->edit && gtk_text_buffer_get_char_count(gtk_text_view_get_buffer(GTK_TEXT_VIEW(v->edit))) == 0) {
        pango_layout_set_width(v->hint, (int)(inside.size.width * PANGO_SCALE));
        gtk_snapshot_save(snap);
        gtk_snapshot_translate(snap, &inside.origin);
        gtk_snapshot_append_layout(snap, v->hint, &ink);
        gtk_snapshot_restore(snap);
    }
    if (clip) gtk_snapshot_pop(snap);
    if (l.outline_width > 0) {
        float grow = l.outline_offset + l.outline_width;
        GskRoundedRect r = rounded(&l, width, height, grow);
        float widths[4] = {l.outline_width, l.outline_width, l.outline_width, l.outline_width};
        GdkRGBA c = bn_rgba(l.outline_color), cs[4] = {c, c, c, c};
        gtk_snapshot_append_border(snap, &r, widths, cs);
    }
    if (l.blur > 0) gtk_snapshot_pop(snap);
}

/* ---- layout ---- */

static GskTransform *child_transform(BnView *c, BnRect f, float dx, float dy) {
    BnLook l = current_look(c);
    GskTransform *t = gsk_transform_translate(NULL, &GRAPHENE_POINT_INIT(f.x - dx, f.y - dy));
    if (!l.transformed) return t;
    const BnTransform *m = &l.transform;
    float ox = f.w * m->origin_x, oy = f.h * m->origin_y;
    t = gsk_transform_translate(t, &GRAPHENE_POINT_INIT(ox + m->x, oy + m->y));
    if (m->rotate != 0) t = gsk_transform_rotate(t, m->rotate);
    if (m->skew_x != 0 || m->skew_y != 0) t = gsk_transform_skew(t, m->skew_x, m->skew_y);
    /* A scale of zero has no inverse, which GTK needs to find what is under the pointer. */
    float sx = m->scale_x == 0 ? 0.0001f : m->scale_x, sy = m->scale_y == 0 ? 0.0001f : m->scale_y;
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
            gtk_widget_allocate(c, (int)MAX(f.w, 0), (int)MAX(f.h, 0), -1, child_transform(BN_VIEW(c), f, dx, dy));
        } else if (c == v->inner) {
            gboolean whole = v->kind == BN_KIND_SCROLL;
            float left = v->look.border.left + (whole ? 0 : v->pad.left), top = v->look.border.top + (whole ? 0 : v->pad.top);
            int cw = width - (int)(left + v->look.border.right + (whole ? 0 : v->pad.right));
            int ch = height - (int)(top + v->look.border.bottom + (whole ? 0 : v->pad.bottom));
            int need_w, need_h;
            gtk_widget_measure(c, GTK_ORIENTATION_HORIZONTAL, -1, &need_w, NULL, NULL, NULL);
            cw = MAX(cw, need_w);
            gtk_widget_measure(c, GTK_ORIENTATION_VERTICAL, cw, &need_h, NULL, NULL, NULL);
            /* A control that needs more height than it gets stays centered. */
            float lift = need_h > ch && !whole ? (float)(need_h - ch) / 2 : 0;
            gtk_widget_allocate(c, cw, MAX(ch, need_h), -1, gsk_transform_translate(NULL, &GRAPHENE_POINT_INIT(left, top - lift)));
        }
    }
    if (bn_is_stage(v)) bn_root_resized(width, height);
}

/* ---- keyboard focus ---- */

static gboolean grab_focus(GtkWidget *w) {
    BnView *v = BN_VIEW(w);
    GtkWidget *to = v->edit ? v->edit : v->kind == BN_KIND_CONTROL ? v->inner : NULL;
    if (to) return gtk_widget_grab_focus(to);
    if (!(v->wants & BN_FOCUSABLE)) return FALSE;
    return GTK_WIDGET_CLASS(bn_view_parent_class)->grab_focus(w);
}

/* Tab stops at a node itself and then at what it holds. Nodes that take the focus without being
 * a tab stop are passed over. */
static gboolean move_focus(GtkWidget *w, GtkDirectionType d) {
    BnView *v = BN_VIEW(w);
    gboolean back = d == GTK_DIR_TAB_BACKWARD || d == GTK_DIR_UP || d == GTK_DIR_LEFT;
    gboolean stop = (v->wants & BN_FOCUSABLE) && (v->wants & BN_TAB_STOP) && !v->edit;
    if (gtk_widget_is_focus(w) && back) return FALSE;
    GtkWidget *held = gtk_widget_get_focus_child(w), *c = held;
    if (!c && !gtk_widget_is_focus(w) && !back && stop) return gtk_widget_grab_focus(w);
    if (!c) c = back ? gtk_widget_get_last_child(w) : gtk_widget_get_first_child(w);
    for (; c; c = back ? gtk_widget_get_prev_sibling(c) : gtk_widget_get_next_sibling(c)) {
        if (gtk_widget_child_focus(c, d)) return TRUE;
    }
    if (back && stop) return gtk_widget_grab_focus(w);
    /* An open overlay keeps the focus inside: past its end it starts again. */
    if (held && v->layer > 0 && v->parent_id == 0) {
        for (c = back ? gtk_widget_get_last_child(w) : gtk_widget_get_first_child(w); c && c != held; c = back ? gtk_widget_get_prev_sibling(c) : gtk_widget_get_next_sibling(c)) {
            if (gtk_widget_child_focus(c, d)) return TRUE;
        }
        return TRUE;
    }
    return FALSE;
}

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
    gboolean on = TRUE;
    g_object_get(gtk_widget_get_settings(GTK_WIDGET(v)), "gtk-enable-animations", &on, NULL);
    /* A view that has not been shown yet has nothing to start from. */
    return on && gtk_widget_get_mapped(GTK_WIDGET(v)) && gtk_widget_get_frame_clock(GTK_WIDGET(v)) && v->frame.w > 0;
}

/* Starts from what is on screen, so an interrupted change turns around where it is. */
static void ease_from(BnView *v, BnLook look, BnRect frame) {
    rest(v);
    v->from = look;
    v->from.gradients = NULL;
    v->from.shadows = NULL;
    v->from.n_gradients = v->from.n_shadows = 0;
    v->from_frame = frame;
    v->progress = 0;
    v->since = gdk_frame_clock_get_frame_time(gtk_widget_get_frame_clock(GTK_WIDGET(v)));
    v->tick = gtk_widget_add_tick_callback(GTK_WIDGET(v), step, NULL, NULL);
}

/* A scroll bar has a least length, and GTK would make the whole area that large. */
static void update_bars(BnView *v) {
    gboolean fits = v->bars && v->frame.w >= 60 && v->frame.h >= 60;
    GtkPolicyType shown = fits ? GTK_POLICY_AUTOMATIC : GTK_POLICY_EXTERNAL;
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(v->inner), v->scroll_x ? shown : GTK_POLICY_NEVER, v->scroll_y ? shown : GTK_POLICY_NEVER);
}

static const char *cursor_names[] = {
    NULL, "default", "pointer", "text", "move", "grab", "grabbing", "not-allowed", "wait", "progress", "crosshair", "help",
    "ew-resize", "ns-resize", "nwse-resize", "nesw-resize", "col-resize", "row-resize", "zoom-in", "zoom-out", "none"};

void bn_view_set_look(BnView *v, BnLook look) {
    BnLook at = current_look(v);
    BnRect frame = current_frame(v);
    gboolean ease = look.animated && look.ms > 0 && can_ease(v);
    BnLook old = v->look;
    v->look = look;
    /* This tells GTK that what is cut off is not under the pointer. It cuts what is drawn around this
     * node, too, so one with a shadow goes without. */
    gboolean cuts = look.clip || v->kind == BN_KIND_SCROLL;
    for (int i = 0; i < look.n_shadows; i++) if (!look.shadows[i].inset) cuts = FALSE;
    gtk_widget_set_overflow(GTK_WIDGET(v), cuts ? GTK_OVERFLOW_HIDDEN : GTK_OVERFLOW_VISIBLE);
    if (ease) ease_from(v, at, frame);
    else rest(v);
    bn_look_free(&old);
    GtkWidget *w = GTK_WIDGET(v);
    gtk_widget_set_cursor_from_name(w, look.cursor < G_N_ELEMENTS(cursor_names) ? cursor_names[look.cursor] : NULL);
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
    if (v->kind == BN_KIND_SCROLL) update_bars(v);
    if (ease) ease_from(v, look, at);
    gtk_widget_queue_allocate(GTK_WIDGET(v));
    refresh(v);
}

/* ---- content ---- */

void bn_silence(BnView *v, gboolean on) {
    if (!v->changed) return;
    if (on) g_signal_handler_block(v->source, v->changed);
    else g_signal_handler_unblock(v->source, v->changed);
}

/* One style sheet for the window: transparent text areas, and a class for each pair of colors of a
 * text and its hint. */
static const char *ink_class(uint32_t ink, uint32_t hint) {
    static GHashTable *known;
    static GString *css;
    static GtkCssProvider *provider;
    if (!provider) {
        provider = gtk_css_provider_new();
        css = g_string_new(".bn-plain, .bn-plain text { background: none; } .bn-plain { padding: 0; min-height: 0; }\n");
        known = g_hash_table_new_full(g_int64_hash, g_int64_equal, g_free, g_free);
        gtk_style_context_add_provider_for_display(gdk_display_get_default(), GTK_STYLE_PROVIDER(provider), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    }
    gint64 key = (gint64)((uint64_t)ink << 32 | hint);
    char *name = g_hash_table_lookup(known, &key);
    if (!name) {
        name = g_strdup_printf("bn-ink-%08x-%08x", ink, hint);
        g_hash_table_insert(known, g_memdup2(&key, sizeof key), name);
        if (ink) g_string_append_printf(css, ".%s, .%s text { color: #%08x; caret-color: #%08x; }\n", name, name, ink, ink | 0xff);
        if (hint) g_string_append_printf(css, ".%s > placeholder { color: #%08x; opacity: 1; }\n", name, hint);
        gtk_css_provider_load_from_string(provider, css->str);
    }
    return name;
}

static void on_text(GtkEditable *e, gpointer data) {
    bn_push((BnEvent){.kind = BN_EV_TEXT, .id = ((BnView *)data)->id, .text = gtk_editable_get_text(e)});
}

static void on_buffer(GtkTextBuffer *b, gpointer data) {
    GtkTextIter from, to;
    gtk_text_buffer_get_bounds(b, &from, &to);
    char *t = gtk_text_buffer_get_text(b, &from, &to, TRUE);
    gtk_widget_queue_draw(GTK_WIDGET(data)); /* the hint comes and goes */
    bn_push((BnEvent){.kind = BN_EV_TEXT, .id = ((BnView *)data)->id, .text = t});
    g_free(t);
}

static void on_submit(GtkText *t, gpointer data) {
    (void)t;
    bn_push((BnEvent){.kind = BN_EV_SUBMIT, .id = ((BnView *)data)->id});
}

static void on_inner_focus(GObject *o, GParamSpec *p, gpointer data) {
    (void)p;
    BnView *v = data;
    gboolean on = gtk_widget_has_focus(GTK_WIDGET(o));
    if (on == v->focused) return;
    v->focused = on;
    GtkRoot *root = gtk_widget_get_root(GTK_WIDGET(o));
    gboolean visible = GTK_IS_WINDOW(root) && gtk_window_get_focus_visible(GTK_WINDOW(root));
    if (v->wants & BN_WANTS_FOCUS) bn_push((BnEvent){.kind = BN_EV_FOCUS, .id = v->id, .a = on, .b = visible});
}

static void set_inner(BnView *v, GtkWidget *inner) {
    if (v->inner) gtk_widget_unparent(v->inner);
    v->inner = inner;
    v->edit = NULL;
    v->ink = NULL;
    v->changed = 0;
    if (inner) gtk_widget_insert_before(inner, GTK_WIDGET(v), gtk_widget_get_first_child(GTK_WIDGET(v)));
}

static void set_field(BnView *v, BnIn *in) {
    BnField f = bn_field(in);
    gboolean many = v->edit && GTK_IS_TEXT_VIEW(v->edit);
    if (!v->edit || many != f.multiline) {
        if (f.multiline) {
            GtkWidget *scroller = gtk_scrolled_window_new(), *t = gtk_text_view_new();
            gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroller), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
            gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroller), t);
            gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(t), GTK_WRAP_WORD_CHAR);
            set_inner(v, scroller);
            v->edit = t;
            v->source = G_OBJECT(gtk_text_view_get_buffer(GTK_TEXT_VIEW(t)));
            v->changed = g_signal_connect(v->source, "changed", G_CALLBACK(on_buffer), v);
        } else {
            GtkWidget *t = gtk_text_new();
            set_inner(v, t);
            v->edit = t;
            v->source = G_OBJECT(t);
            v->changed = g_signal_connect(t, "changed", G_CALLBACK(on_text), v);
            g_signal_connect(t, "activate", G_CALLBACK(on_submit), v);
        }
        gtk_widget_add_css_class(v->edit, "bn-plain");
        g_signal_connect(v->edit, "notify::has-focus", G_CALLBACK(on_inner_focus), v);
    }
    char *text = bn_dup(f.text), *hint = bn_dup(f.hint);
    const char *ink = ink_class(f.style.color, f.hint_color);
    if (v->ink != ink) {
        if (v->ink) gtk_widget_remove_css_class(v->edit, v->ink);
        gtk_widget_add_css_class(v->edit, ink);
        v->ink = ink;
    }
    /* Attributes would color the hint as well. */
    f.style.color = 0;
    bn_silence(v, TRUE);
    if (f.multiline) {
        GtkTextView *t = GTK_TEXT_VIEW(v->edit);
        GtkTextBuffer *b = gtk_text_view_get_buffer(t);
        GtkTextIter from, to;
        gtk_text_buffer_get_bounds(b, &from, &to);
        char *was = gtk_text_buffer_get_text(b, &from, &to, TRUE);
        if (strcmp(was, text) != 0) {
            GtkTextIter at;
            gtk_text_buffer_get_iter_at_mark(b, &at, gtk_text_buffer_get_insert(b));
            int offset = gtk_text_iter_get_offset(&at);
            gtk_text_buffer_set_text(b, text, -1);
            gtk_text_buffer_get_iter_at_offset(b, &at, offset);
            gtk_text_buffer_place_cursor(b, &at);
        }
        g_free(was);
        GtkTextTagTable *tags = gtk_text_buffer_get_tag_table(b);
        GtkTextTag *tag = gtk_text_tag_table_lookup(tags, "all");
        if (tag) gtk_text_tag_table_remove(tags, tag);
        PangoFontDescription *font = pango_font_description_new();
        bn_font(f.style, font);
        tag = gtk_text_buffer_create_tag(b, "all", "font-desc", font, NULL);
        pango_font_description_free(font);
        gtk_text_buffer_get_bounds(b, &from, &to);
        gtk_text_buffer_apply_tag(b, tag, &from, &to);
        /* GTK's text view has no hint, so it is drawn by the view around it. */
        g_clear_object(&v->hint);
        if (*hint) {
            v->hint = pango_layout_new(bn_pango());
            pango_layout_set_text(v->hint, hint, -1);
            f.style.color = f.hint_color;
            PangoAttrList *attrs = bn_text_attrs(f.style, 0, G_MAXUINT, pango_attr_list_new());
            pango_layout_set_attributes(v->hint, attrs);
            pango_attr_list_unref(attrs);
        }
        gtk_text_view_set_editable(t, !f.read_only);
        gtk_text_view_set_justification(t, f.align == BN_ALIGN_CENTER ? GTK_JUSTIFY_CENTER : f.align == BN_ALIGN_END ? GTK_JUSTIFY_RIGHT : GTK_JUSTIFY_LEFT);
    } else {
        GtkText *t = GTK_TEXT(v->edit);
        GtkEditable *e = GTK_EDITABLE(t);
        if (strcmp(gtk_editable_get_text(e), text) != 0) {
            /* Replacing the text would send the cursor to the start while the user is typing. */
            int at = gtk_editable_get_position(e);
            gtk_editable_set_text(e, text);
            gtk_editable_set_position(e, MIN(at, (int)g_utf8_strlen(text, -1)));
        }
        PangoAttrList *attrs = bn_text_attrs(f.style, 0, G_MAXUINT, pango_attr_list_new());
        gtk_text_set_attributes(t, attrs);
        pango_attr_list_unref(attrs);
        gtk_text_set_placeholder_text(t, hint);
        gtk_text_set_visibility(t, f.purpose != 1);
        gtk_text_set_max_length(t, (int)f.max_len);
        static const GtkInputPurpose purposes[] = {GTK_INPUT_PURPOSE_FREE_FORM, GTK_INPUT_PURPOSE_PASSWORD, GTK_INPUT_PURPOSE_EMAIL, GTK_INPUT_PURPOSE_NUMBER, GTK_INPUT_PURPOSE_PHONE, GTK_INPUT_PURPOSE_URL, GTK_INPUT_PURPOSE_FREE_FORM};
        gtk_text_set_input_purpose(t, f.purpose < G_N_ELEMENTS(purposes) ? purposes[f.purpose] : GTK_INPUT_PURPOSE_FREE_FORM);
        gtk_editable_set_editable(e, !f.read_only);
        gtk_editable_set_alignment(e, f.align == BN_ALIGN_CENTER ? 0.5f : f.align == BN_ALIGN_END ? 1 : 0);
    }
    bn_silence(v, FALSE);
    gtk_accessible_update_property(GTK_ACCESSIBLE(v->edit), GTK_ACCESSIBLE_PROPERTY_LABEL, hint, -1);
    g_free(text);
    g_free(hint);
}

static GtkWidget *make_control(uint8_t kind) {
    switch (kind) {
    case BN_CHECKBOX: return gtk_check_button_new_with_label("");
    case BN_SWITCH: return gtk_switch_new();
    case BN_SLIDER: {
        GtkWidget *s = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0, 1, 0.01);
        gtk_scale_set_draw_value(GTK_SCALE(s), FALSE);
        return s;
    }
    case BN_PROGRESS: { GtkWidget *p = gtk_progress_bar_new(); gtk_widget_set_valign(p, GTK_ALIGN_CENTER); return p; }
    case BN_SPINNER: { GtkWidget *s = gtk_spinner_new(); gtk_spinner_start(GTK_SPINNER(s)); return s; }
    default: return gtk_button_new_with_label("");
    }
}

void bn_measure_control(BnControl c, double *w, double *h, double *baseline) {
    static GtkWidget *samples[6];
    if (c.kind >= G_N_ELEMENTS(samples)) return;
    if (!samples[c.kind]) samples[c.kind] = g_object_ref_sink(make_control(c.kind));
    GtkWidget *s = samples[c.kind];
    char *label = bn_dup(c.label);
    if (c.kind == BN_BUTTON) gtk_button_set_label(GTK_BUTTON(s), label);
    if (c.kind == BN_CHECKBOX) gtk_check_button_set_label(GTK_CHECK_BUTTON(s), label);
    g_free(label);
    int nat, base = -1, min;
    gtk_widget_measure(s, GTK_ORIENTATION_HORIZONTAL, -1, &min, &nat, NULL, NULL);
    /* These have hardly any width of their own. */
    *w = c.kind == BN_SLIDER || c.kind == BN_PROGRESS ? MAX(nat, 120) : nat;
    gtk_widget_measure(s, GTK_ORIENTATION_VERTICAL, -1, &min, &nat, NULL, &base);
    *h = nat;
    *baseline = base >= 0 ? base : nat;
}

static void on_clicked(GtkButton *b, gpointer data) {
    (void)b;
    bn_push((BnEvent){.kind = BN_EV_PRESS, .id = ((BnView *)data)->id, .a = 1});
}
static void on_check(GtkCheckButton *b, gpointer data) {
    bn_push((BnEvent){.kind = BN_EV_TOGGLE, .id = ((BnView *)data)->id, .a = gtk_check_button_get_active(b)});
}
static void on_switch(GObject *s, GParamSpec *p, gpointer data) {
    (void)p;
    bn_push((BnEvent){.kind = BN_EV_TOGGLE, .id = ((BnView *)data)->id, .a = gtk_switch_get_active(GTK_SWITCH(s))});
}
static void on_slide(GtkRange *r, gpointer data) {
    bn_push((BnEvent){.kind = BN_EV_NUMBER, .id = ((BnView *)data)->id, .a = gtk_range_get_value(r)});
}

static void set_control(BnView *v, BnIn *in) {
    BnControl c = bn_control(in);
    GtkWidget *w = v->inner;
    static const char *key = "bn-control";
    if (!w || GPOINTER_TO_UINT(g_object_get_data(G_OBJECT(w), key)) != c.kind + 1u) {
        w = make_control(c.kind);
        g_object_set_data(G_OBJECT(w), key, GUINT_TO_POINTER(c.kind + 1u));
        set_inner(v, w);
        v->source = G_OBJECT(w);
        if (c.kind == BN_BUTTON) g_signal_connect(w, "clicked", G_CALLBACK(on_clicked), v);
        if (c.kind == BN_CHECKBOX) v->changed = g_signal_connect(w, "toggled", G_CALLBACK(on_check), v);
        if (c.kind == BN_SWITCH) v->changed = g_signal_connect(w, "notify::active", G_CALLBACK(on_switch), v);
        if (c.kind == BN_SLIDER) v->changed = g_signal_connect(w, "value-changed", G_CALLBACK(on_slide), v);
        g_signal_connect(w, "notify::has-focus", G_CALLBACK(on_inner_focus), v);
    }
    char *label = bn_dup(c.label);
    bn_silence(v, TRUE);
    switch (c.kind) {
    case BN_BUTTON: gtk_button_set_label(GTK_BUTTON(w), label); break;
    case BN_CHECKBOX:
        gtk_check_button_set_label(GTK_CHECK_BUTTON(w), label);
        gtk_check_button_set_active(GTK_CHECK_BUTTON(w), c.value != 0);
        break;
    case BN_SWITCH: gtk_switch_set_active(GTK_SWITCH(w), c.value != 0); break;
    case BN_SLIDER:
        gtk_range_set_range(GTK_RANGE(w), c.lo, MAX(c.hi, c.lo));
        gtk_range_set_increments(GTK_RANGE(w), (c.hi - c.lo) / 100, (c.hi - c.lo) / 10);
        gtk_scale_set_digits(GTK_SCALE(w), 6); /* also what GTK rounds the value to */
        gtk_range_set_value(GTK_RANGE(w), c.value);
        break;
    case BN_PROGRESS:
        if (c.value < 0) gtk_progress_bar_pulse(GTK_PROGRESS_BAR(w));
        else gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(w), CLAMP(c.value, 0, 1));
        break;
    default: break;
    }
    bn_silence(v, FALSE);
    g_free(label);
}

static void on_scrolled(GtkAdjustment *a, gpointer data) {
    (void)a;
    BnView *v = data;
    GtkScrolledWindow *s = GTK_SCROLLED_WINDOW(v->inner);
    if (v->wants & BN_WANTS_SCROLL) {
        bn_push((BnEvent){.kind = BN_EV_SCROLL, .id = v->id, .a = gtk_adjustment_get_value(gtk_scrolled_window_get_hadjustment(s)), .b = gtk_adjustment_get_value(gtk_scrolled_window_get_vadjustment(s))});
    }
}

static void set_scroll(BnView *v, BnIn *in) {
    v->scroll_x = bn_u8(in);
    v->scroll_y = bn_u8(in);
    v->bars = bn_u8(in);
    update_bars(v);
    gtk_widget_queue_resize(GTK_WIDGET(v->holder));
}

static void set_text(BnView *v, BnIn *in) {
    BnText t;
    g_clear_object(&v->layout);
    v->layout = bn_text_layout(bn_pango(), in, &t, 0);
    if (!t.wrap && t.lines != 1) pango_layout_set_width(v->layout, -1);
    if (t.selectable) {
        /* GTK's label brings selecting and copying with it. */
        if (!v->inner) set_inner(v, gtk_label_new(NULL));
        GtkLabel *l = GTK_LABEL(v->inner);
        gtk_label_set_text(l, pango_layout_get_text(v->layout));
        gtk_label_set_attributes(l, pango_layout_get_attributes(v->layout));
        gtk_label_set_selectable(l, TRUE);
        gtk_label_set_wrap(l, t.wrap);
        gtk_label_set_wrap_mode(l, PANGO_WRAP_WORD_CHAR);
        gtk_label_set_lines(l, t.lines ? (int)t.lines : -1);
        gtk_label_set_ellipsize(l, t.lines ? PANGO_ELLIPSIZE_END : PANGO_ELLIPSIZE_NONE);
        gtk_label_set_xalign(l, t.align == BN_ALIGN_CENTER ? 0.5f : t.align == BN_ALIGN_END ? 1 : 0);
        gtk_label_set_yalign(l, 0);
        gtk_label_set_justify(l, t.align == BN_ALIGN_CENTER ? GTK_JUSTIFY_CENTER : t.align == BN_ALIGN_END ? GTK_JUSTIFY_RIGHT : GTK_JUSTIFY_LEFT);
    } else if (v->inner) {
        set_inner(v, NULL);
    }
    gtk_accessible_update_property(GTK_ACCESSIBLE(v), GTK_ACCESSIBLE_PROPERTY_LABEL, pango_layout_get_text(v->layout), -1);
}

static void set_image(BnView *v, BnIn *in) {
    BnImage i = bn_image(in);
    char *uri = bn_dup(i.uri);
    if (g_strcmp0(uri, v->uri) != 0) {
        g_clear_object(&v->image);
        GdkTexture *t = gdk_texture_new_from_filename(uri, NULL);
        v->image = t ? GDK_PAINTABLE(t) : NULL;
        g_free(v->uri);
        v->uri = g_strdup(uri);
    }
    g_free(uri);
}

void bn_view_set_content(BnView *v, const uint8_t *bytes, size_t len) {
    g_free(v->content);
    v->content = g_memdup2(bytes, len);
    v->content_len = len;
    BnIn in = {v->content, v->content + len, 0};
    switch (v->kind) {
    case BN_KIND_TEXT: set_text(v, &in); break;
    case BN_KIND_IMAGE: set_image(v, &in); break;
    case BN_KIND_INPUT: set_field(v, &in); break;
    case BN_KIND_CONTROL: set_control(v, &in); break;
    case BN_KIND_SCROLL: set_scroll(v, &in); break;
    default: break;
    }
    gtk_widget_queue_draw(GTK_WIDGET(v));
}

/* ---- accessibility ---- */

static GtkAccessibleRole role_of(uint8_t role, uint32_t kind) {
    static const GtkAccessibleRole roles[] = {
        [BN_ROLE_BUTTON] = GTK_ACCESSIBLE_ROLE_BUTTON, [BN_ROLE_LINK] = GTK_ACCESSIBLE_ROLE_LINK,
        [BN_ROLE_CHECKBOX] = GTK_ACCESSIBLE_ROLE_CHECKBOX, [BN_ROLE_SWITCH] = GTK_ACCESSIBLE_ROLE_SWITCH,
        [BN_ROLE_RADIO] = GTK_ACCESSIBLE_ROLE_RADIO, [BN_ROLE_RADIO_GROUP] = GTK_ACCESSIBLE_ROLE_RADIO_GROUP,
        [BN_ROLE_SLIDER] = GTK_ACCESSIBLE_ROLE_SLIDER, [BN_ROLE_PROGRESS] = GTK_ACCESSIBLE_ROLE_PROGRESS_BAR,
        [BN_ROLE_IMAGE] = GTK_ACCESSIBLE_ROLE_IMG, [BN_ROLE_HEADING] = GTK_ACCESSIBLE_ROLE_HEADING,
        [BN_ROLE_LIST] = GTK_ACCESSIBLE_ROLE_LIST, [BN_ROLE_LIST_ITEM] = GTK_ACCESSIBLE_ROLE_LIST_ITEM,
        [BN_ROLE_LISTBOX] = GTK_ACCESSIBLE_ROLE_LIST_BOX, [BN_ROLE_OPTION] = GTK_ACCESSIBLE_ROLE_OPTION,
        [BN_ROLE_COMBOBOX] = GTK_ACCESSIBLE_ROLE_COMBO_BOX, [BN_ROLE_MENU] = GTK_ACCESSIBLE_ROLE_MENU,
        [BN_ROLE_MENU_BAR] = GTK_ACCESSIBLE_ROLE_MENU_BAR, [BN_ROLE_MENU_ITEM] = GTK_ACCESSIBLE_ROLE_MENU_ITEM,
        [BN_ROLE_MENU_ITEM_CHECKBOX] = GTK_ACCESSIBLE_ROLE_MENU_ITEM_CHECKBOX, [BN_ROLE_MENU_ITEM_RADIO] = GTK_ACCESSIBLE_ROLE_MENU_ITEM_RADIO,
        [BN_ROLE_TAB] = GTK_ACCESSIBLE_ROLE_TAB, [BN_ROLE_TAB_LIST] = GTK_ACCESSIBLE_ROLE_TAB_LIST,
        [BN_ROLE_TAB_PANEL] = GTK_ACCESSIBLE_ROLE_TAB_PANEL, [BN_ROLE_DIALOG] = GTK_ACCESSIBLE_ROLE_DIALOG,
        [BN_ROLE_ALERT_DIALOG] = GTK_ACCESSIBLE_ROLE_ALERT_DIALOG, [BN_ROLE_TOOLTIP] = GTK_ACCESSIBLE_ROLE_TOOLTIP,
        [BN_ROLE_STATUS] = GTK_ACCESSIBLE_ROLE_STATUS, [BN_ROLE_ALERT] = GTK_ACCESSIBLE_ROLE_ALERT,
        [BN_ROLE_TABLE] = GTK_ACCESSIBLE_ROLE_TABLE, [BN_ROLE_ROW] = GTK_ACCESSIBLE_ROLE_ROW, [BN_ROLE_CELL] = GTK_ACCESSIBLE_ROLE_CELL,
        [BN_ROLE_COLUMN_HEADER] = GTK_ACCESSIBLE_ROLE_COLUMN_HEADER, [BN_ROLE_ROW_HEADER] = GTK_ACCESSIBLE_ROLE_ROW_HEADER,
        [BN_ROLE_GRID] = GTK_ACCESSIBLE_ROLE_GRID, [BN_ROLE_TREE] = GTK_ACCESSIBLE_ROLE_TREE,
        [BN_ROLE_TREE_ITEM] = GTK_ACCESSIBLE_ROLE_TREE_ITEM, [BN_ROLE_TOOLBAR] = GTK_ACCESSIBLE_ROLE_TOOLBAR,
        [BN_ROLE_SEPARATOR] = GTK_ACCESSIBLE_ROLE_SEPARATOR, [BN_ROLE_GROUP] = GTK_ACCESSIBLE_ROLE_GROUP,
        [BN_ROLE_REGION] = GTK_ACCESSIBLE_ROLE_REGION, [BN_ROLE_NAVIGATION] = GTK_ACCESSIBLE_ROLE_NAVIGATION,
        [BN_ROLE_SEARCH] = GTK_ACCESSIBLE_ROLE_SEARCH, [BN_ROLE_FORM] = GTK_ACCESSIBLE_ROLE_FORM,
        [BN_ROLE_DOCUMENT] = GTK_ACCESSIBLE_ROLE_DOCUMENT};
    if (kind == BN_KIND_TEXT && role != BN_ROLE_HEADING) return GTK_ACCESSIBLE_ROLE_LABEL;
    GtkAccessibleRole r = role < G_N_ELEMENTS(roles) ? roles[role] : GTK_ACCESSIBLE_ROLE_ALERT;
    /* Entries that are not in the table are 0, which GTK uses for alerts. */
    if (r == GTK_ACCESSIBLE_ROLE_ALERT && role != BN_ROLE_ALERT) return GTK_ACCESSIBLE_ROLE_GENERIC;
    return r;
}

static void tri_state(GtkAccessible *a, GtkAccessibleState s, uint8_t v) {
    if (!v) { gtk_accessible_reset_state(a, s); return; }
    if (s == GTK_ACCESSIBLE_STATE_CHECKED) gtk_accessible_update_state(a, s, v == 3 ? GTK_ACCESSIBLE_TRISTATE_MIXED : v == 2 ? GTK_ACCESSIBLE_TRISTATE_TRUE : GTK_ACCESSIBLE_TRISTATE_FALSE, -1);
    else gtk_accessible_update_state(a, s, v == 2, -1);
}

void bn_view_set_access(BnView *v, BnAccess x) {
    GtkAccessible *a = GTK_ACCESSIBLE(v->edit ? v->edit : v->kind == BN_KIND_CONTROL && v->inner ? v->inner : GTK_WIDGET(v));
    char *label = bn_dup(x.label), *hint = bn_dup(x.hint), *value = bn_dup(x.value);
    if (*label) gtk_accessible_update_property(a, GTK_ACCESSIBLE_PROPERTY_LABEL, label, -1);
    if (*hint) gtk_accessible_update_property(a, GTK_ACCESSIBLE_PROPERTY_DESCRIPTION, hint, -1);
    if (*value) gtk_accessible_update_property(a, GTK_ACCESSIBLE_PROPERTY_VALUE_TEXT, value, -1);
    if (x.level) gtk_accessible_update_property(a, GTK_ACCESSIBLE_PROPERTY_LEVEL, (int)x.level, -1);
    if (GTK_WIDGET(a) == GTK_WIDGET(v)) {
        tri_state(a, GTK_ACCESSIBLE_STATE_CHECKED, x.checked);
        tri_state(a, GTK_ACCESSIBLE_STATE_SELECTED, x.selected);
        tri_state(a, GTK_ACCESSIBLE_STATE_EXPANDED, x.expanded);
    }
    gtk_accessible_update_state(a, GTK_ACCESSIBLE_STATE_DISABLED, x.disabled != 0, GTK_ACCESSIBLE_STATE_HIDDEN, x.hidden != 0, -1);
    g_free(label);
    g_free(hint);
    g_free(value);
}

/* ---- life ---- */

static void dispose(GObject *o) {
    BnView *v = BN_VIEW(o);
    /* Losing focus or its text while it is torn down must not reach the app as an edit. */
    if (v->edit) g_signal_handlers_disconnect_by_data(v->edit, v);
    if (v->source && v->changed && v->source != (GObject *)v->edit) g_signal_handlers_disconnect_by_data(v->source, v);
    if (v->inner) g_signal_handlers_disconnect_by_data(v->inner, v);
    if (v->holder && v->inner) {
        g_signal_handlers_disconnect_by_data(gtk_scrolled_window_get_hadjustment(GTK_SCROLLED_WINDOW(v->inner)), v);
        g_signal_handlers_disconnect_by_data(gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(v->inner)), v);
    }
    v->changed = 0;
    v->source = NULL;
    v->edit = NULL;
    v->holder = NULL;
    rest(v);
    GtkWidget *c;
    while ((c = gtk_widget_get_first_child(GTK_WIDGET(o)))) gtk_widget_unparent(c);
    v->inner = NULL;
    G_OBJECT_CLASS(bn_view_parent_class)->dispose(o);
}

static void finalize(GObject *o) {
    BnView *v = BN_VIEW(o);
    bn_look_free(&v->look);
    bn_look_free(&v->from);
    g_free(v->content);
    g_free(v->uri);
    g_clear_object(&v->layout);
    g_clear_object(&v->hint);
    g_clear_object(&v->image);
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

static void bn_view_init(BnView *v) {
    bn_look_plain(&v->look);
    bn_look_plain(&v->from);
}

BnView *bn_view_make(uint64_t id, uint32_t kind, uint8_t role) {
    BnView *v = g_object_new(BN_TYPE_VIEW, "accessible-role", role_of(role, kind), NULL);
    v->id = id;
    v->kind = kind;
    if (kind == BN_KIND_SCROLL) {
        v->holder = g_object_new(BN_TYPE_VIEW, NULL);
        v->holder->is_holder = TRUE;
        GtkWidget *s = gtk_scrolled_window_new();
        gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(s), GTK_WIDGET(v->holder));
        set_inner(v, s);
        g_signal_connect(gtk_scrolled_window_get_hadjustment(GTK_SCROLLED_WINDOW(s)), "value-changed", G_CALLBACK(on_scrolled), v);
        g_signal_connect(gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(s)), "value-changed", G_CALLBACK(on_scrolled), v);
    }
    return v;
}

BnView *bn_holder(BnView *v) { return v->holder ? v->holder : v; }
