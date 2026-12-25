// Ported in part from nsh crates/nsh-platform-linux/src/{view,decor}.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
/* The widget behind every node: drawing its look, placing what it holds, and easing from one look
 * to the next. */
#include "gtk_host.h"
#include <math.h>

static void speaks_init(GtkAccessibleInterface *a);
G_DEFINE_TYPE_WITH_CODE(BnView, bn_view, GTK_TYPE_WIDGET, G_IMPLEMENT_INTERFACE(GTK_TYPE_ACCESSIBLE, speaks_init))

/* Larger views are drawn up to here only, and one that lies farther away than BN_FAR from the window is not
 * drawn. */
#define MOST_SIZE 4e6f
/* The longest side of a picture that every graphics card takes, on a screen with a scale of 2. */
#define MOST_PICTURE 8000.f

/* ---- drawing ---- */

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
    double x = i.x.px + i.x.share * (box.size.width - w), y = i.y.px + i.y.share * (box.size.height - h);
    /* Cairo gives up on one that is far beside the box, and draws nothing of the window from there on. */
    if (!(x < box.size.width && y < box.size.height && x + w > 0 && y + h > 0) || w > MOST_SIZE || h > MOST_SIZE) return;
    gtk_snapshot_push_clip(snap, &box);
    if (i.tint) gtk_snapshot_push_mask(snap, GSK_MASK_MODE_ALPHA);
    gtk_snapshot_save(snap);
    gtk_snapshot_translate(snap, &GRAPHENE_POINT_INIT(box.origin.x + (float)x, box.origin.y + (float)y));
    if (i.hard && GDK_IS_TEXTURE(v->image)) gtk_snapshot_append_scaled_texture(snap, GDK_TEXTURE(v->image), GSK_SCALING_FILTER_NEAREST, &GRAPHENE_RECT_INIT(0, 0, (float)w, (float)h));
    else gdk_paintable_snapshot(v->image, snap, w, h);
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

static float mix(float a, float b, float t) { return a + (b - a) * t; }

/* The look at this moment, on the way from `from` to `look`. Its lists belong to the view. */
static BnLook current_look(BnView *v) {
    BnLook l = v->look;
    if (!v->since) return l;
    const BnLook *a = &v->from;
    gboolean moves;
#define WAY(group) bn_progress(&v->look, group, v->ms, &moves)
    if (bn_eases(&l, BN_ANIMATE_COLORS)) {
        float t = WAY(BN_ANIMATE_COLORS);
        l.bg = bn_mix_color(a->bg, l.bg, t);
        for (int i = 0; i < 4; i++) l.border_color[i] = bn_mix_color(a->border_color[i], l.border_color[i], t);
        l.outline_color = bn_mix_color(a->outline_color, l.outline_color, t);
    }
    if (bn_eases(&l, BN_ANIMATE_SHADOW) && (a->n_shadows || l.n_shadows)) mix_shadows(v, &l, WAY(BN_ANIMATE_SHADOW));
    if (bn_eases(&l, BN_ANIMATE_OPACITY)) l.opacity = mix(a->opacity, l.opacity, WAY(BN_ANIMATE_OPACITY));
    if (bn_eases(&l, BN_ANIMATE_FILTER)) l.blur = MAX(mix(a->blur, l.blur, WAY(BN_ANIMATE_FILTER)), 0);
    if (bn_eases(&l, BN_ANIMATE_TRANSFORM)) {
        const float *x = (const float *)&a->transform;
        float *y = (float *)&l.transform, t = WAY(BN_ANIMATE_TRANSFORM);
        for (size_t i = 0; i < sizeof l.transform / sizeof(float); i++) y[i] = mix(x[i], y[i], t);
        l.transformed = a->transformed || l.transformed;
    }
#undef WAY
    l.rare = v->mixed_rare;
    return l;
}

/* Where what goes on by itself is. FALSE if nothing does. */
static gboolean current_play(BnView *v, BnPlay *p) { return v->play && v->look.rare && bn_play(v->look.rare, v->played_ms, p); }

static BnRect current_frame(BnView *v) {
    BnRect f = v->frame, a = v->from_frame;
    gboolean moves;
    if (!v->since || !bn_eases(&v->look, BN_ANIMATE_FRAME)) return f;
    float t = bn_progress(&v->look, BN_ANIMATE_FRAME, v->ms, &moves);
    return (BnRect){a.x + (f.x - a.x) * t, a.y + (f.y - a.y) * t, MAX(a.w + (f.w - a.w) * t, 0), MAX(a.h + (f.h - a.h) * t, 0)};
}

graphene_rect_t bn_inside(BnView *v, const BnLook *l, float w, float h) {
    float left = v->pad.left + l->border.left, top = v->pad.top + l->border.top;
    return GRAPHENE_RECT_INIT(left, top, MAX(w - left - v->pad.right - l->border.right, 0), MAX(h - top - v->pad.bottom - l->border.bottom, 0));
}

/* Whatever a scrolling view does not show is left out: long lists are slow to draw otherwise. */
static gboolean is_shown(BnView *holder, GskRenderNode *node) {
    GtkScrolledWindow *s = GTK_SCROLLED_WINDOW(gtk_widget_get_ancestor(GTK_WIDGET(holder), GTK_TYPE_SCROLLED_WINDOW));
    GtkAdjustment *x = gtk_scrolled_window_get_hadjustment(s), *y = gtk_scrolled_window_get_vadjustment(s);
    graphene_rect_t page = GRAPHENE_RECT_INIT((float)gtk_adjustment_get_value(x), (float)gtk_adjustment_get_value(y), (float)gtk_adjustment_get_page_size(x), (float)gtk_adjustment_get_page_size(y)), at;
    gsk_render_node_get_bounds(node, &at);
    return graphene_rect_intersection(&page, &at, NULL);
}

/* Whether a child of `v` at `f` is too far away from the window. One far down in a long list is not
 * once the list is scrolled there. */
static gboolean is_far(BnView *v, BnRect f) {
    if (fabsf(f.x) <= BN_FAR && fabsf(f.y) <= BN_FAR) return FALSE;
    graphene_point_t at;
    if (!bn_stage || !gtk_widget_compute_point(GTK_WIDGET(v), GTK_WIDGET(bn_stage), &GRAPHENE_POINT_INIT(f.x, f.y), &at)) return TRUE;
    /* A large one may start far above and still reach into the window. */
    gboolean near = at.x <= BN_FAR && at.y <= BN_FAR && at.x >= -4 * BN_FAR && at.y >= -4 * BN_FAR && at.x + f.w >= -BN_FAR && at.y + f.h >= -BN_FAR;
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

/* ---- what is behind a view ---- */

/* A view that blurs or mixes with what is behind it has to know what that is. So every view around such a one
 * draws in parts and leaves here what it has drawn so far, with the place of the child that it draws next. GTK
 * knows nothing of this and may show again what it kept of a view, so such children are drawn without asking it.
 * What is in a scrolling view knows only what that has inside: `nodes` is NULL there. */
typedef struct { GPtrArray *nodes; GskTransform *child; } Behind;
static GArray *behind;

static void append_all(GtkSnapshot *snap, GPtrArray *nodes) { for (guint i = 0; i < nodes->len; i++) gtk_snapshot_append_node(snap, nodes->pdata[i]); }

/* Draws all that is behind the view at hand, the farthest first. */
static void append_behind(GtkSnapshot *snap) {
    guint n = behind ? behind->len : 0, from = n;
    while (from > 0 && g_array_index(behind, Behind, from - 1).nodes) from--;
    for (guint i = from; i < n; i++) {
        /* From the view at hand to that one, and back. */
        GskTransform *there = NULL;
        for (guint k = i; k < n; k++) there = gsk_transform_transform(there, g_array_index(behind, Behind, k).child);
        gboolean flat = !there;
        GskTransform *back = gsk_transform_invert(there);
        if (!back && !flat) continue;
        gtk_snapshot_save(snap);
        gtk_snapshot_transform(snap, back);
        append_all(snap, g_array_index(behind, Behind, i).nodes);
        gtk_snapshot_restore(snap);
        gsk_transform_unref(back);
    }
}

static void enter(GPtrArray *nodes, GskTransform *child) {
    if (!behind) behind = g_array_new(FALSE, FALSE, sizeof(Behind));
    Behind b = {nodes, child};
    g_array_append_val(behind, b);
}
static void leave(void) { g_array_set_size(behind, behind->len - 1); }

/* The parts of a drawing: `into` while they are made. */
typedef struct { GtkSnapshot *snap, *into; GPtrArray *nodes; } Parts;

static void next_part(Parts *p) {
    if (!p->nodes) return;
    GskRenderNode *node = p->into ? gtk_snapshot_free_to_node(p->into) : NULL;
    p->into = NULL;
    if (!node) return;
    gtk_snapshot_append_node(p->snap, node);
    g_ptr_array_add(p->nodes, node);
}
static GtkSnapshot *part(Parts *p) {
    if (!p->nodes) return p->snap;
    if (!p->into) p->into = gtk_snapshot_new();
    return p->into;
}

static const GskBlendMode blends[] = {
    [BN_BLEND_MULTIPLY] = GSK_BLEND_MODE_MULTIPLY, [BN_BLEND_SCREEN] = GSK_BLEND_MODE_SCREEN, [BN_BLEND_OVERLAY] = GSK_BLEND_MODE_OVERLAY,
    [BN_BLEND_DARKEN] = GSK_BLEND_MODE_DARKEN, [BN_BLEND_LIGHTEN] = GSK_BLEND_MODE_LIGHTEN, [BN_BLEND_COLOR_DODGE] = GSK_BLEND_MODE_COLOR_DODGE,
    [BN_BLEND_COLOR_BURN] = GSK_BLEND_MODE_COLOR_BURN, [BN_BLEND_HARD_LIGHT] = GSK_BLEND_MODE_HARD_LIGHT, [BN_BLEND_SOFT_LIGHT] = GSK_BLEND_MODE_SOFT_LIGHT,
    [BN_BLEND_DIFFERENCE] = GSK_BLEND_MODE_DIFFERENCE, [BN_BLEND_EXCLUSION] = GSK_BLEND_MODE_EXCLUSION, [BN_BLEND_HUE] = GSK_BLEND_MODE_HUE,
    [BN_BLEND_SATURATION] = GSK_BLEND_MODE_SATURATION, [BN_BLEND_COLOR] = GSK_BLEND_MODE_COLOR, [BN_BLEND_LUMINOSITY] = GSK_BLEND_MODE_LUMINOSITY};

/* GSK has no sums of colors, so the last two of BN_BLEND_* for boxes are drawn as they are. */
static GskBlendMode blend_of(BnView *v) { return v->look.rare && v->look.rare->blend < G_N_ELEMENTS(blends) ? blends[v->look.rare->blend] : GSK_BLEND_MODE_DEFAULT; }

static gboolean needs_behind(const BnLook *l) { return l->rare && (l->rare->n_backdrop || (l->rare->blend && l->rare->blend < G_N_ELEMENTS(blends) && blends[l->rare->blend])); }

static void snapshot(GtkWidget *w, GtkSnapshot *snap);

static gboolean only_noting; /* nothing is drawn now */

/* What GTK does to show a child. */
static void add_child_itself(BnView *v, BnView *c, GtkSnapshot *snap) {
    GtkWidget *w = GTK_WIDGET(c);
    if (!gtk_widget_get_mapped(w)) return;
    double opacity = gtk_widget_get_opacity(w);
    /* GTK passes a wish to draw on to the views around only once, until it has drawn the view. So it has to
     * believe that it did. */
    GtkSnapshot *none = gtk_snapshot_new();
    only_noting = TRUE;
    gtk_widget_snapshot_child(GTK_WIDGET(v), w, none);
    only_noting = FALSE;
    g_object_unref(none);
    if (opacity <= 0) return;
    gboolean cuts = gtk_widget_get_overflow(w) == GTK_OVERFLOW_HIDDEN;
    gtk_snapshot_save(snap);
    gtk_snapshot_transform(snap, c->placed);
    if (opacity < 1) gtk_snapshot_push_opacity(snap, opacity);
    if (cuts) gtk_snapshot_push_clip(snap, &GRAPHENE_RECT_INIT(0, 0, (float)gtk_widget_get_width(w), (float)gtk_widget_get_height(w)));
    snapshot(w, snap);
    if (cuts) gtk_snapshot_pop(snap);
    if (opacity < 1) gtk_snapshot_pop(snap);
    gtk_snapshot_restore(snap);
}

static void add_child(BnView *v, GtkWidget *c, Parts *p) {
    if (!v->is_holder && !p->nodes) { gtk_widget_snapshot_child(GTK_WIDGET(v), c, p->snap); return; }
    GtkSnapshot *own = gtk_snapshot_new();
    BnView *in = BN_IS_VIEW(c) && BN_VIEW(c)->behind && p->nodes ? BN_VIEW(c) : NULL;
    enter(in ? p->nodes : NULL, in ? in->placed : NULL);
    if (in) add_child_itself(v, in, own); else gtk_widget_snapshot_child(GTK_WIDGET(v), c, own);
    leave();
    GskRenderNode *node = gtk_snapshot_free_to_node(own);
    if (!node) return;
    if (v->is_holder && !is_shown(v, node)) { gsk_render_node_unref(node); return; }
    GskBlendMode blend = in ? blend_of(in) : GSK_BLEND_MODE_DEFAULT;
    graphene_rect_t box;
    gsk_render_node_get_bounds(node, &box);
    if (blend != GSK_BLEND_MODE_DEFAULT && !(bn_is_old_renderer() && MAX(box.size.width, box.size.height) * bn_zoomed > MOST_PICTURE)) {
        own = gtk_snapshot_new();
        gtk_snapshot_push_clip(own, &box);
        gtk_snapshot_push_blend(own, blend);
        append_behind(own);
        append_all(own, p->nodes);
        gtk_snapshot_pop(own);
        gtk_snapshot_append_node(own, node);
        gtk_snapshot_pop(own);
        gtk_snapshot_pop(own);
        gsk_render_node_unref(node);
        node = gtk_snapshot_free_to_node(own);
        if (!node) return;
    }
    gtk_snapshot_append_node(p->snap, node);
    if (p->nodes) g_ptr_array_add(p->nodes, node); else gsk_render_node_unref(node);
}

/* How long the shortest and the longest of the lines come out that were one long. */
static void stretch(const graphene_matrix_t *m, float *least, float *most) {
    float a = graphene_matrix_get_value(m, 0, 0), b = graphene_matrix_get_value(m, 0, 1), c = graphene_matrix_get_value(m, 1, 0), d = graphene_matrix_get_value(m, 1, 1);
    float all = hypotf(a + d, b - c), off = hypotf(a - d, b + c);
    *least = fabsf(all - off) / 2;
    *most = (all + off) / 2;
}

float bn_zoomed = 1;
static const graphene_matrix_t *turned; /* what the views around do to what is drawn right now; NULL if that is nothing */

/* Whether a view is so flat or so large that there is nothing to see of it but a line or a color. For its shadows
 * Cairo needs a picture that is larger the flatter it is, and for its letters a font of that size. GTK falls over
 * both if it cannot have them. `m` is what happens to the view on its way to the screen. */
static gboolean is_out_of_scale(BnView *c, const graphene_matrix_t *m, float *most) {
    float least;
    stretch(m, &least, most);
    return least < 0.01f || *most > 200 || c->letters * *most > BN_MOST_LETTERS || (c->letters > 0 && *most > BN_MOST_FLAT * least);
}

/* Whether Cairo draws, and what `m` does is to turn or to slant. */
static gboolean is_tilted(const graphene_matrix_t *m) {
    if (!m || (fabsf(graphene_matrix_get_value(m, 0, 1)) < 1e-5f && fabsf(graphene_matrix_get_value(m, 1, 0)) < 1e-5f)) return FALSE;
    return bn_window && GSK_IS_CAIRO_RENDERER(gtk_native_get_renderer(GTK_NATIVE(bn_window)));
}
static gboolean is_mirrored(void) { return turned && (graphene_matrix_get_value(turned, 0, 0) < 0 || graphene_matrix_get_value(turned, 1, 1) < 0); }

static void add_scaled(BnView *v, BnView *c, Parts *p) {
    const graphene_matrix_t *around = turned;
    float zoomed = bn_zoomed;
    gboolean moves = gsk_transform_get_category(c->placed) < GSK_TRANSFORM_CATEGORY_2D_TRANSLATE;
    graphene_matrix_t m, all;
    if (moves) {
        gsk_transform_to_matrix(c->placed, &m);
        if (around) graphene_matrix_multiply(&m, around, &all); else all = m;
        if (is_out_of_scale(c, &all, &bn_zoomed)) { bn_zoomed = zoomed; return; }
        turned = &all;
    } else if (c->letters * bn_zoomed > BN_MOST_LETTERS) return;
    add_child(v, GTK_WIDGET(c), p);
    turned = around;
    bn_zoomed = zoomed;
}

static void add_children(BnView *v, Parts *p) {
    for (GtkWidget *c = gtk_widget_get_first_child(GTK_WIDGET(v)); c; c = gtk_widget_get_next_sibling(c)) {
        if (!v->is_holder && BN_IS_VIEW(c) && is_far(v, current_frame(BN_VIEW(c)))) {
            for (GtkWidget *w = GTK_WIDGET(v); w; w = gtk_widget_get_parent(w)) if (BN_IS_VIEW(w)) BN_VIEW(w)->leaves_out = TRUE;
            continue;
        }
        if (BN_IS_VIEW(c)) add_scaled(v, BN_VIEW(c), p); else add_child(v, c, p);
    }
}

/* GTK keeps what a view drew. So letters that could be drawn have to look again when what is around them gets much
 * larger, and shadows when it is no longer upright. */
static void redraw_inside(GtkWidget *w, gboolean all) {
    if (BN_IS_VIEW(w) && (all || BN_VIEW(w)->letters > BN_MOST_LETTERS / 200 || BN_VIEW(w)->kind == BN_KIND_CANVAS)) gtk_widget_queue_draw(w);
    for (GtkWidget *c = gtk_widget_get_first_child(w); c; c = gtk_widget_get_next_sibling(c)) redraw_inside(c, all);
}

static void note_place(BnView *c) {
    float least, most = 1, was = c->scaled;
    gboolean tilted = FALSE;
    if (gsk_transform_get_category(c->placed) < GSK_TRANSFORM_CATEGORY_2D_TRANSLATE) {
        graphene_matrix_t m;
        gsk_transform_to_matrix(c->placed, &m);
        stretch(&m, &least, &most);
        tilted = is_tilted(&m);
    }
    c->scaled = most;
    if (tilted != c->tilted || (most != was && MAX(most, was) > 2)) redraw_inside(GTK_WIDGET(c), tilted != c->tilted);
    c->tilted = tilted;
}

/* Counts for the view and all around it. */
static void count(BnView *v, int behind_too, int stuck, int reach) {
    if (!behind_too && !stuck && !reach) return;
    for (GtkWidget *w = GTK_WIDGET(v); w; w = gtk_widget_get_parent(w)) if (BN_IS_VIEW(w)) { BN_VIEW(w)->behind += (guint)behind_too; BN_VIEW(w)->stuck += (guint)stuck; BN_VIEW(w)->reach += (guint)reach; }
}

static void aim_around(BnView *v) {
    for (GtkWidget *w = GTK_WIDGET(v); w; w = gtk_widget_get_parent(w)) if (BN_IS_VIEW(w) && BN_VIEW(w) != bn_stage && !BN_VIEW(w)->is_holder) bn_view_aim(BN_VIEW(w));
}

void bn_view_count(BnView *v) {
    GtkWidget *around = gtk_widget_get_parent(GTK_WIDGET(v));
    if (BN_IS_VIEW(around)) count(BN_VIEW(around), (int)v->behind, (int)v->stuck, (int)v->reach);
    if (v->reach) aim_around(v);
}

void bn_view_uncount(BnView *v) {
    gboolean reach = v->reach > 0;
    count(v, -(int)v->behind, -(int)v->stuck, -(int)v->reach);
    if (reach) aim_around(v);
}

/* ---- a view ---- */

static void add_content(BnView *v, const BnLook *l, GtkSnapshot *snap, GskRoundedRect shape, float width, float height) {
    graphene_rect_t inside = bn_inside(v, l, width, height);
    GdkRGBA ink;
    gtk_widget_get_color(GTK_WIDGET(v), &ink);
    if (v->layout && (!v->inner || v->drawn_over)) {
        graphene_point_t at = bn_text_fit(v->layout, inside);
        if (l->rare && l->rare->bg_in_text) {
            gtk_snapshot_push_mask(snap, GSK_MASK_MODE_ALPHA);
            bn_add_letters(snap, v->layout, at);
            gtk_snapshot_pop(snap);
            bn_add_fill(snap, l, &GRAPHENE_RECT_INIT(0, 0, width, height));
            gtk_snapshot_pop(snap);
        }
        bn_add_text(snap, v->layout, at, inside, &ink);
    }
    if (v->image) {
        gboolean round = l->radius[0] > 0 || l->radius[1] > 0 || l->radius[2] > 0 || l->radius[3] > 0;
        GskRoundedRect frame = bn_inner_outline(l, shape, v->pad);
        if (round) bn_push_outline(snap, l, &frame);
        add_image(snap, v, inside);
        if (round) gtk_snapshot_pop(snap);
    }
    if (v->kind == BN_KIND_CANVAS && v->content && inside.size.width > 0 && inside.size.height > 0) {
        /* This becomes a picture of the whole drawing, which has to fit into memory. */
        inside.size.width = MIN(inside.size.width, 1e5f);
        inside.size.height = MIN(inside.size.height, 4e7f / inside.size.width);
        if (bn_is_old_renderer()) { inside.size.width = MIN(inside.size.width, MOST_PICTURE / bn_zoomed); inside.size.height = MIN(inside.size.height, MOST_PICTURE / bn_zoomed); }
        cairo_t *cr = gtk_snapshot_append_cairo(snap, &inside);
        cairo_translate(cr, inside.origin.x, inside.origin.y);
        BnIn in = {v->content, v->content + v->content_len, 0};
        bn_canvas_paint(cr, &in, bn_pango(), ink);
        cairo_destroy(cr);
    }
}

static void add_hint(BnView *v, const BnLook *l, GtkSnapshot *snap, float width, float height) {
    if (!v->hint || !GTK_IS_TEXT_VIEW(v->edit) || v->composing || gtk_text_buffer_get_char_count(gtk_text_view_get_buffer(GTK_TEXT_VIEW(v->edit))) != 0) return;
    graphene_rect_t inside = bn_inside(v, l, width, height);
    GdkRGBA ink;
    gtk_widget_get_color(GTK_WIDGET(v), &ink);
    pango_layout_set_width(v->hint, bn_units(inside.size.width));
    gtk_snapshot_save(snap);
    gtk_snapshot_translate(snap, &inside.origin);
    gtk_snapshot_append_layout(snap, v->hint, &ink);
    gtk_snapshot_restore(snap);
}

/* What is behind the view, seen through its filters. */
static void add_backdrop(const BnLook *l, GtkSnapshot *snap, const GskRoundedRect *shape, float width, float height) {
    if (bn_rough || !l->rare || !l->rare->n_backdrop || width <= 0 || height <= 0) return;
    float more = 0;
    for (int i = 0; i < l->rare->n_backdrop; i++) if (l->rare->backdrop[i].kind == BN_FILTER_BLUR) more += CLAMP(l->rare->backdrop[i].v[0], 0, 200) * 3;
    bn_push_outline(snap, l, shape);
    int n = bn_push_filters(snap, l->rare->backdrop, l->rare->n_backdrop, width + 2 * more, height + 2 * more);
    /* The whole window would be blurred otherwise. */
    gtk_snapshot_push_clip(snap, &GRAPHENE_RECT_INIT(-more, -more, width + 2 * more, height + 2 * more));
    append_behind(snap);
    gtk_snapshot_pop(snap);
    while (n-- > 0) gtk_snapshot_pop(snap);
    gtk_snapshot_pop(snap);
}

/* How much larger than its box the lines and the shadows around it are. */
static float reach_of(const BnLook *l) {
    const BnSides *b = &l->border;
    float far = MAX(MAX(MAX(b->top, b->bottom), MAX(b->left, b->right)), l->outline_width > 0 ? l->outline_width + l->outline_offset : 0);
    for (int i = 0; i < l->n_shadows; i++) { const BnShadow *s = &l->shadows[i]; far = MAX(far, MAX(fabsf(s->x), fabsf(s->y)) + fabsf(s->spread) + s->blur); }
    return 2 * far;
}

static void snapshot(GtkWidget *w, GtkSnapshot *snap) {
    if (only_noting) return;
    BnView *v = BN_VIEW(w);
    /* GTK knows whole points only, which are too coarse on a screen with a scale such as 1.25. */
    BnRect f = current_frame(v);
    float width = MIN(v->id ? f.w : (float)gtk_widget_get_width(w), MOST_SIZE), height = MIN(v->id ? f.h : (float)gtk_widget_get_height(w), MOST_SIZE);
    BnLook l = current_look(v);
    if (bn_is_turned_away(&l)) return;
    /* It cannot blur in a mirror either. */
    gboolean rough = bn_is_old_renderer() && ((MAX(width, height) + reach_of(&l)) * bn_zoomed > MOST_PICTURE || is_mirrored());
    bn_rough = rough;
    bn_tilted = is_tilted(turned);
    GskRoundedRect shape = bn_outline(&l, width, height, 0);
    graphene_rect_t box = GRAPHENE_RECT_INIT(0, 0, width, height);
    int effects = bn_push_effects(snap, &l, width, height);
    add_backdrop(&l, snap, &shape, width, height);
    Parts p = {snap, NULL, v->behind > (needs_behind(&v->look) ? 1 : 0) ? g_ptr_array_new_with_free_func((GDestroyNotify)gsk_render_node_unref) : NULL};
    GtkSnapshot *into = part(&p);
    bn_add_shadows(into, &l, width, height, FALSE);
    /* Behind letters alone it comes with them. */
    if ((l.bg & 0xff || l.n_gradients) && !(v->layout && l.rare && l.rare->bg_in_text)) {
        bn_push_outline(into, &l, &shape);
        bn_add_fill(into, &l, &box);
        gtk_snapshot_pop(into);
    }
    bn_add_shadows(into, &l, width, height, TRUE);
    bn_add_border(into, &l, width, height);
    next_part(&p);

    gboolean clip = l.clip || v->kind == BN_KIND_SCROLL;
    GskRoundedRect hole = bn_inner_outline(&l, shape, (BnSides){0});
    if (clip) bn_push_outline(snap, &l, &hole);
    /* GTK's label knows nothing of an indent, and makes its layout anew at any time. */
    if (GTK_IS_LABEL(v->inner) && pango_layout_get_indent(v->layout)) pango_layout_set_indent(gtk_label_get_layout(GTK_LABEL(v->inner)), pango_layout_get_indent(v->layout));
    /* What is selected is behind the letters. */
    if (v->drawn_over) { add_children(v, &p); bn_rough = rough; }
    add_content(v, &l, part(&p), shape, width, height);
    next_part(&p);
    if (!v->drawn_over) add_children(v, &p);
    bn_rough = rough; /* the children had their own */
    add_hint(v, &l, snap, width, height);
    if (clip) gtk_snapshot_pop(snap);
    bn_add_ring(snap, &l, width, height);
    if (p.nodes) g_ptr_array_unref(p.nodes);
    while (effects-- > 0) gtk_snapshot_pop(snap);
}

/* ---- layout ---- */

/* Whether what GTK draws with can show a box that is turned in space. Some of its renderers paint a pink one, so a
 * small one is drawn to see. */
static gboolean has_depth(void) {
    static int can = -1;
    GskRenderer *r = can < 0 && bn_window ? gtk_native_get_renderer(GTK_NATIVE(bn_window)) : NULL;
    if (!r) return can > 0;
    graphene_vec3_t axis;
    GdkRGBA green = {0, 1, 0, 1};
    GskRenderNode *box = gsk_color_node_new(&green, &GRAPHENE_RECT_INIT(0, 0, 16, 16));
    GskTransform *t = gsk_transform_rotate_3d(gsk_transform_perspective(NULL, 100), 20, graphene_vec3_init_from_vec3(&axis, graphene_vec3_y_axis()));
    GskRenderNode *turned = gsk_transform_node_new(box, t);
    GdkTexture *shown = gsk_renderer_render_texture(r, turned, &GRAPHENE_RECT_INIT(0, 0, 16, 16));
    guchar dots[16 * 16 * 4] = {0};
    if (gdk_texture_get_width(shown) == 16 && gdk_texture_get_height(shown) == 16) gdk_texture_download(shown, dots, 16 * 4);
    const guchar *dot = dots + 4 * (16 * 8 + 6);
    can = dot[1] > 200 && dot[0] < 50 && dot[2] < 50; /* in every order of the channels GTK has here */
    g_object_unref(shown);
    gsk_render_node_unref(turned);
    gsk_render_node_unref(box);
    gsk_transform_unref(t);
    return can;
}

/* What is left of a look where nothing can be shown in space: boxes that are turned there are narrow. */
static BnLook flattened(BnLook l) {
    static BnRare flat;
    static BnTransformStep steps[32];
    if (!l.rare || (!l.rare->n_steps && l.rare->perspective <= 0) || has_depth()) return l;
    flat = *l.rare;
    flat.perspective = 0;
    flat.steps = steps;
    flat.n_steps = MIN(l.rare->n_steps, G_N_ELEMENTS(steps));
    for (int i = 0; i < flat.n_steps; i++) {
        BnTransformStep s = l.rare->steps[i];
        if (s.kind == BN_STEP_ROTATE_X || s.kind == BN_STEP_ROTATE_Y) s = (BnTransformStep){s.kind == BN_STEP_ROTATE_X ? BN_STEP_SCALE_Y : BN_STEP_SCALE_X, cosf(s.by * (float)G_PI / 180)};
        if (s.kind == BN_STEP_PERSPECTIVE) s.by = 0;
        steps[i] = s;
    }
    l.rare = &flat;
    return l;
}

/* ---- views that are held in sight ---- */

/* How far a view is moved along one direction: it is `size` long at `from`, its parent has room for it from
 * `room_from` to `room_to`, and what shows starts at `start` and is `page` long. native/stick.blood has the same. */
static float held_along(float from, float size, float room_from, float room_to, float start, float page, const float *near, const float *far) {
    if (near) return MIN(MAX(start + *near - from, 0), MAX(room_to - size - from, 0));
    if (far) return MAX(MIN(start + page - *far - size - from, 0), MIN(room_from - from, 0));
    return 0;
}

static graphene_point_t held_by(BnView *v, BnRect f) {
    graphene_point_t by = GRAPHENE_POINT_INIT(0, 0);
    if (!v->stick.sides) return by;
    BnView *p = bn_owner(gtk_widget_get_parent(GTK_WIDGET(v))), *s = p;
    float x = 0, y = 0;
    for (; s && !s->holder; s = bn_owner(gtk_widget_get_parent(GTK_WIDGET(s)))) { x += s->frame.x; y += s->frame.y; }
    if (!s || !s->inner) return by;
    const BnSides *b = &p->look.border, *e = &s->look.border;
    float w = p->frame.w, h = p->frame.h;
    /* What scrolls has room for all that it holds. */
    if (p == s) { w = MAX(s->holder->extent_w + b->left + b->right, w); h = MAX(s->holder->extent_h + b->top + b->bottom, h); }
    const float *at = v->stick.at;
    uint8_t on = v->stick.sides;
    if (s->how.x) by.x = held_along(x + f.x, f.w, x + b->left + p->pad.left, x + w - b->right - p->pad.right, (float)(bn_scroll_at(s, TRUE) + s->past_x) / s->zoom + e->left, (s->frame.w - e->left - e->right) / s->zoom, on & 8 ? &at[3] : NULL, on & 2 ? &at[1] : NULL);
    if (s->how.y) by.y = held_along(y + f.y, f.h, y + b->top + p->pad.top, y + h - b->bottom - p->pad.bottom, (float)(bn_scroll_at(s, FALSE) + s->past_y) / s->zoom + e->top, (s->frame.h - e->top - e->bottom) / s->zoom, on & 1 ? &at[0] : NULL, on & 4 ? &at[2] : NULL);
    return by;
}

void bn_view_hold(BnView *v) {
    if (!v->stuck) return;
    GtkWidget *around = gtk_widget_get_parent(GTK_WIDGET(v)); /* none yet if it is new */
    if (v->stick.sides && around) gtk_widget_queue_allocate(around);
    for (GtkWidget *c = gtk_widget_get_first_child(GTK_WIDGET(v)); c; c = gtk_widget_get_next_sibling(c)) if (BN_IS_VIEW(c)) bn_view_hold(BN_VIEW(c));
}

/* Where a child goes, from the corner of the view around it. */
static GskTransform *child_transform(BnView *c, BnRect f, float dx, float dy, GskTransform *around) {
    BnLook l = flattened(current_look(c));
    BnPlay play;
    graphene_point_t by = held_by(c, f);
    GskTransform *t = gsk_transform_translate(around, &GRAPHENE_POINT_INIT(f.x - dx + by.x, f.y - dy + by.y));
    return bn_transform(t, &l, current_play(c, &play) ? &play : NULL, f.w, f.h);
}

static void measure(GtkWidget *w, GtkOrientation o, int for_size, int *min, int *nat, int *min_base, int *nat_base) {
    (void)for_size;
    BnView *v = BN_VIEW(w);
    gboolean across = o == GTK_ORIENTATION_HORIZONTAL;
    /* Only the content of a scrolling view tells GTK its size; the core decides all others. */
    BnView *s = v->is_holder ? bn_owner(gtk_widget_get_parent(w)) : NULL;
    int size = s && bn_scrolls(s, across) ? (int)MIN(ceilf((across ? v->extent_w : v->extent_h) * s->zoom), 1e9f) : 0;
    *min = *nat = size;
    *min_base = *nat_base = -1;
}

/* The pointer has to find all of a view, so parts of a point count as one. */
static int whole_points(float x) { return (int)ceilf(MAX(x, 0) - 0.01f); }

static void size_allocate(GtkWidget *w, int width, int height, int baseline) {
    (void)baseline;
    BnView *v = BN_VIEW(w);
    float dx = 0, dy = 0;
    GskTransform *moved = NULL; /* what is pulled past an edge or zoomed */
    if (v->is_holder) {
        BnView *s = bn_owner(gtk_widget_get_parent(w));
        if (s) { dx = s->look.border.left; dy = s->look.border.top; }
        if (s && (s->past_x != 0 || s->past_y != 0)) moved = gsk_transform_translate(moved, &GRAPHENE_POINT_INIT(-(float)s->past_x, -(float)s->past_y));
        if (s && s->zoom != 1) moved = gsk_transform_scale(moved, s->zoom, s->zoom);
    }
    /* Only what it does to its children counts here, and that is gone when something is flat. */
    BnLook own = current_look(v);
    if (own.rare && own.rare->perspective > 0 && !has_depth()) own.rare = NULL;
    for (GtkWidget *c = gtk_widget_get_first_child(w); c; c = gtk_widget_get_next_sibling(c)) {
        if (!gtk_widget_should_layout(c)) continue;
        if (BN_IS_VIEW(c)) {
            BnRect f = current_frame(BN_VIEW(c));
            gsk_transform_unref(BN_VIEW(c)->placed);
            BN_VIEW(c)->placed = child_transform(BN_VIEW(c), f, dx, dy, bn_perspective(gsk_transform_ref(moved), &own, (float)width, (float)height));
            note_place(BN_VIEW(c));
            gtk_widget_allocate(c, whole_points(f.w), whole_points(f.h), -1, gsk_transform_ref(BN_VIEW(c)->placed));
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
    gsk_transform_unref(moved);
    if (v == bn_stage) bn_root_resized(width, height);
    /* A line stands in the middle of its field, so its caret may be elsewhere now. */
    if (v->edit) bn_field_caret(v);
}

/* ---- keyboard focus ---- */

static gboolean grab_focus(GtkWidget *w) {
    BnView *v = BN_VIEW(w);
    GtkWidget *to = v->edit ? v->edit : v->kind == BN_KIND_CONTROL ? v->inner : NULL;
    if (to) return gtk_widget_grab_focus(to);
    if (v->element && bn_focus_element(v, BN_FOCUS_HERE)) return TRUE;
    if (!(v->wants & BN_FOCUSABLE)) return FALSE;
    return GTK_WIDGET_CLASS(bn_view_parent_class)->grab_focus(w);
}

/* Where the focus goes from here is the core's to say, for Tab and for the arrow keys. */
static gboolean move_focus(GtkWidget *w, GtkDirectionType d) { (void)w, (void)d; return FALSE; }

/* ---- easing ---- */

static const uint32_t groups[] = {BN_ANIMATE_COLORS, BN_ANIMATE_OPACITY, BN_ANIMATE_TRANSFORM, BN_ANIMATE_FRAME, BN_ANIMATE_SHADOW, BN_ANIMATE_FILTER, BN_ANIMATE_SHAPE, BN_ANIMATE_MASK};

static gboolean eases(const BnLook *l) {
    if (!l->animated && !(l->rare && l->rare->n_timings)) return FALSE;
    for (size_t i = 0; i < G_N_ELEMENTS(groups); i++) if (bn_eases(l, groups[i])) return TRUE;
    return FALSE;
}

static void rest(BnView *v) {
    v->since = 0;
    bn_look_free(&v->from);
    bn_rare_free(v->mixed_rare);
    v->mixed_rare = NULL;
    if (v->tick) gtk_widget_remove_tick_callback(GTK_WIDGET(v), v->tick);
    v->tick = 0;
}

static void refresh(BnView *v) {
    BnLook l = current_look(v);
    BnPlay play;
    GtkWidget *w = GTK_WIDGET(v), *p = gtk_widget_get_parent(w);
    gtk_widget_set_opacity(w, l.opacity * (current_play(v, &play) ? play.opacity : 1));
    if (p) gtk_widget_queue_allocate(p);
    if (l.rare && l.rare->perspective > 0) gtk_widget_queue_allocate(w);
    if (v->look.rare && v->look.rare->back_hidden) bn_view_aim(v);
}

static void redraw(BnView *v) {
    refresh(v);
    gtk_widget_queue_draw(GTK_WIDGET(v));
}

static void go_to(BnView *v, double ms) {
    v->ms = ms;
    BnRare *was = v->mixed_rare;
    v->mixed_rare = bn_mix_rare(&v->from, &v->look, ms);
    bn_rare_free(was);
}

static gboolean step(GtkWidget *w, GdkFrameClock *clock, gpointer data) {
    (void)data;
    BnView *v = BN_VIEW(w);
    gboolean moves = FALSE;
    go_to(v, (double)(gdk_frame_clock_get_frame_time(clock) - v->since) / 1000);
    for (size_t i = 0; i < G_N_ELEMENTS(groups); i++) if (bn_eases(&v->look, groups[i])) bn_progress(&v->look, groups[i], v->ms, &moves);
    if (!moves) {
        v->tick = 0; /* what is returned ends it */
        rest(v);
    }
    redraw(v);
    return moves ? G_SOURCE_CONTINUE : G_SOURCE_REMOVE;
}

static gboolean can_ease(BnView *v) {
    /* A view that has not been shown yet has nothing to start from. */
    return !bn_is_new(v) && bn_moves() && gtk_widget_get_mapped(GTK_WIDGET(v)) && gtk_widget_get_frame_clock(GTK_WIDGET(v)) && v->frame.w > 0;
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
    v->from.rare = bn_copy_rare(look.rare);
    bn_look_free(&was);
    v->from_frame = frame;
    v->since = gdk_frame_clock_get_frame_time(gtk_widget_get_frame_clock(GTK_WIDGET(v)));
    go_to(v, 0);
    if (!v->tick) v->tick = gtk_widget_add_tick_callback(GTK_WIDGET(v), step, NULL, NULL);
}

/* ---- what goes on by itself ---- */

static void stop_play(BnView *v) {
    if (v->play) gtk_widget_remove_tick_callback(GTK_WIDGET(v), v->play);
    v->play = 0;
    v->played = 0;
    v->played_ms = 0;
}

static gboolean play_on(GtkWidget *w, GdkFrameClock *clock, gpointer data) {
    (void)data;
    BnView *v = BN_VIEW(w);
    gint64 now = gdk_frame_clock_get_frame_time(clock);
    if (!v->played) v->played = now;
    double ms = (double)(now - v->played) / 1000;
    float fps = v->look.rare ? v->look.rare->fps : 0;
    if (fps > 0 && ms - v->played_ms < 1000 / (double)fps - 1) return G_SOURCE_CONTINUE;
    v->played_ms = ms;
    BnPlay play;
    if (!v->look.rare || !bn_play(v->look.rare, ms, &play)) {
        v->play = 0;
        refresh(v);
        return G_SOURCE_REMOVE;
    }
    refresh(v);
    return G_SOURCE_CONTINUE;
}

static gboolean plays_alike(const BnRare *a, const BnRare *b) {
    return a && b && a->animation && b->animation && a->keyframes == b->keyframes && a->ms == b->ms && a->delay == b->delay && a->times == b->times
        && memcmp(a->easing, b->easing, sizeof a->easing) == 0;
}

/* Goes on where it is if nothing about it changed. */
static void start_play(BnView *v, gboolean alike) {
    if (alike) return;
    stop_play(v);
    if (!v->look.rare || !v->look.rare->animation) return;
    if (bn_moves()) v->play = gtk_widget_add_tick_callback(GTK_WIDGET(v), play_on, NULL, NULL);
}

void bn_view_replay(BnView *v) {
    if (!v->look.rare || !v->look.rare->animation) return;
    start_play(v, FALSE);
    refresh(v);
}

static const char *const cursor_names[] = {
    NULL, "default", "pointer", "text", "move", "grab", "grabbing", "not-allowed", "wait", "progress", "crosshair", "help",
    "ew-resize", "ns-resize", "nwse-resize", "nesw-resize", "col-resize", "row-resize", "zoom-in", "zoom-out", "none"};

void bn_view_cursor(BnView *v, const char *over) {
    const char *own = v->look.cursor < G_N_ELEMENTS(cursor_names) ? cursor_names[v->look.cursor] : NULL;
    if (!own) own = bn_edge_cursor(v->wants);
    gtk_widget_set_cursor_from_name(GTK_WIDGET(v), over ? over : own);
}

/* Whether the pointer finds nothing of the view for a reason of its own. */
static gboolean is_out(BnView *v) {
    BnLook l = current_look(v);
    return v->look.inert || v->wants & BN_NO_POINTER || bn_is_turned_away(&l);
}
static gboolean finds_only_itself(BnView *v) { return (v->look.rare && v->look.rare->presses == 2) || v->touch.finds == BN_FINDS_ITSELF; }

void bn_view_aim(BnView *v) {
    BnView *around = bn_owner(gtk_widget_get_parent(GTK_WIDGET(v)));
    /* Something inside may be found all the same. Then `contains` says what is not. */
    gtk_widget_set_can_target(GTK_WIDGET(v), v->reach || !(is_out(v) || (around && finds_only_itself(around))));
}

/* The same for a view that something can be found in. */
static gboolean is_blocked(BnView *v) {
    for (BnView *o = v; o; o = bn_owner(gtk_widget_get_parent(GTK_WIDGET(o)))) {
        if (o->touch.finds == BN_FINDS_ALL) return FALSE;
        if (is_out(o) || (o != v && finds_only_itself(o))) return TRUE;
    }
    return FALSE;
}

static guint reaches; /* how many views can be pointed at whatever is around them */

static void aim_children(BnView *v) {
    for (GtkWidget *c = gtk_widget_get_first_child(GTK_WIDGET(bn_holder(v))); c; c = gtk_widget_get_next_sibling(c)) if (BN_IS_VIEW(c)) bn_view_aim(BN_VIEW(c));
}

void bn_view_touch(BnView *v, BnTouch t) {
    gboolean all = t.finds == BN_FINDS_ALL, was = v->touch.finds == BN_FINDS_ALL, only = finds_only_itself(v);
    v->touch = t;
    v->shares = !t.for_good;
    count(v, 0, 0, all - was);
    reaches += (guint)(all - was);
    if (all != was) aim_around(v);
    if (only != finds_only_itself(v)) aim_children(v);
}

static void set_cuts_alone(BnView *v, gboolean on);

void bn_view_set_look(BnView *v, BnLook look) {
    BnLook at = current_look(v);
    BnRect frame = current_frame(v);
    gboolean ease = eases(&look) && can_ease(v);
    BnLook old = v->look;
    if ((old.rare && old.rare->perspective > 0) || (look.rare && look.rare->perspective > 0)) gtk_widget_queue_allocate(GTK_WIDGET(v));
    gboolean alike = plays_alike(old.rare, look.rare);
    int behind_now = needs_behind(&look), presses = look.rare ? look.rare->presses : 0, pressed = old.rare ? old.rare->presses : 0;
    count(v, behind_now - needs_behind(&old), 0, 0);
    v->look = look;
    if (ease) ease_from(v, at, frame);
    else rest(v);
    bn_look_free(&old);
    start_play(v, alike);
    GtkWidget *w = GTK_WIDGET(v);
    if (look.cursor != at.cursor) bn_view_cursor(v, NULL);
    if (look.hidden) bn_drop_focus(w);
    /* This tells GTK that what is cut off is not under the pointer. It cuts what is drawn around the
     * view, too, so one with a shadow or a ring goes without. */
    gboolean cuts = (look.clip || v->kind == BN_KIND_SCROLL) && !(look.outline_width > 0) && presses != 1;
    for (int i = 0; i < look.n_shadows; i++) if (!look.shadows[i].inset) cuts = FALSE;
    cuts = cuts || (look.rare && look.rare->shaped);
    gtk_widget_set_overflow(w, cuts ? GTK_OVERFLOW_HIDDEN : GTK_OVERFLOW_VISIBLE);
    set_cuts_alone(v, look.clip && !cuts);
    gtk_widget_set_visible(w, !look.hidden);
    bn_view_aim(v);
    if ((presses == 2) != (pressed == 2)) aim_children(v);
    if (v->kind == BN_KIND_CONTROL) bn_view_accent(v);
    redraw(v);
}

/* Whether a point of `w` is cut off by a view around it that GTK does not know to cut. */
static guint cutting;
static gboolean is_cut_off(GtkWidget *w, double x, double y) {
    if (!cutting) return FALSE;
    for (GtkWidget *p = gtk_widget_get_parent(w); p; p = gtk_widget_get_parent(p)) {
        if (!BN_IS_VIEW(p) || !BN_VIEW(p)->cuts_alone) continue;
        BnView *v = BN_VIEW(p);
        graphene_point_t at;
        BnRect f = current_frame(v);
        BnLook l = current_look(v);
        GskRoundedRect hole = bn_inner_outline(&l, bn_outline(&l, f.w, f.h, 0), (BnSides){0});
        if (gtk_widget_compute_point(w, p, &GRAPHENE_POINT_INIT((float)x, (float)y), &at) && !gsk_rounded_rect_contains_point(&hole, &at)) return TRUE;
    }
    return FALSE;
}

static void set_cuts_alone(BnView *v, gboolean on) {
    if (v->cuts_alone != on) cutting += on ? 1 : (guint)-1;
    v->cuts_alone = on;
}

/* Whether a point is on the view itself, for the pointer. */
static gboolean contains(GtkWidget *w, double x, double y) {
    BnView *v = BN_VIEW(w);
    if (!v->is_holder && v != bn_stage) {
        /* GTK counts the edge in, so that a view without a size would be found on its line. */
        if (v->frame.w <= 0 || v->frame.h <= 0) return FALSE;
        BnLook l = current_look(v);
        BnRect f = current_frame(v);
        if ((l.rare && l.rare->presses == 1) || v->touch.finds == BN_FINDS_INSIDE || !bn_is_in_shape(&l, f.w, f.h, x, y)) return FALSE;
        if (reaches && is_blocked(v)) return FALSE;
        if (is_cut_off(w, x, y)) return FALSE;
        const BnSides *more = &v->touch.slop;
        if (more->top > 0 || more->right > 0 || more->bottom > 0 || more->left > 0) {
            double left = (double)-more->left, top = (double)-more->top, right = (double)(f.w + more->right), bottom = (double)(f.h + more->bottom);
            if (x >= left && y >= top && x < right && y < bottom && (x < 0 || y < 0 || x > (double)f.w || y > (double)f.h)) return TRUE;
        }
        if (x < 0 || y < 0 || x >= whole_points(f.w) || y >= whole_points(f.h)) return FALSE;
    }
    return GTK_WIDGET_CLASS(bn_view_parent_class)->contains(w, x, y);
}

void bn_view_set_frame(BnView *v, BnRect frame, BnSides pad, BnStick stick) {
    BnRect at = current_frame(v);
    BnLook look = current_look(v);
    gboolean moved = memcmp(&frame, &v->frame, sizeof frame) != 0;
    gboolean ease = moved && bn_eases(&v->look, BN_ANIMATE_FRAME) && can_ease(v);
    v->frame = frame;
    v->pad = pad;
    count(v, 0, (stick.sides != 0) - (v->stick.sides != 0), 0);
    v->stick = stick;
    if (v->stuck) bn_view_hold(v);
    if (v->inner) bn_update_bars(v);
    if (ease) ease_from(v, look, at);
    gtk_widget_queue_allocate(GTK_WIDGET(v));
    redraw(v);
}

/* ---- life ---- */

static void dispose(GObject *o) {
    BnView *v = BN_VIEW(o);
    set_cuts_alone(v, FALSE);
    bn_view_goes(v);
    /* Losing the focus or its text while it is torn down must not reach the app as an edit. */
    bn_view_drop_content(v);
    rest(v);
    stop_play(v);
    g_clear_pointer(&v->placed, gsk_transform_unref);
    if (v->touch.finds == BN_FINDS_ALL) reaches--;
    v->touch.finds = 0;
    v->press = NULL;
    g_clear_object(&v->items);
    g_clear_object(&v->carried);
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
    g_free(v->why_not);
    g_free(v->held);
    g_free(v->label);
    g_free(v->help);
    g_free(v->value);
    g_free(v->more);
    if (v->acts) g_array_unref(v->acts);
    g_free(v->told);
    if (v->told_lines) g_array_unref(v->told_lines);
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
    w->contains = contains;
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
    if ((bn_applying && bn_changes > MANY_CHANGES) || BN_VIEW(a)->said.one) return NULL;
    return first_told(gtk_widget_get_first_child(GTK_WIDGET(a)));
}

static GtkAccessible *next_told(GtkAccessible *a) { return first_told(gtk_widget_get_next_sibling(GTK_WIDGET(a))); }

static GtkAccessibleInterface *plain_speech; /* GTK's for any widget */

static gboolean platform_state(GtkAccessible *a, GtkAccessiblePlatformState state) {
    return bn_is_read(BN_VIEW(a), state) || plain_speech->get_platform_state(a, state);
}

static void speaks_init(GtkAccessibleInterface *a) {
    plain_speech = g_type_interface_peek_parent(a);
    a->get_platform_state = platform_state;
    a->get_first_accessible_child = first_child_told;
    a->get_next_accessible_sibling = next_told;
}

static void bn_view_init(BnView *v) {
    v->zoom = 1;
    bn_look_plain(&v->look);
    bn_look_plain(&v->from);
}

BnView *bn_view_make(uint64_t id, uint32_t kind, uint8_t role) {
    BnView *v = g_object_new(bn_type_for(role, kind), "accessible-role", bn_role_of(role, kind), NULL);
    v->id = id;
    v->kind = kind;
    v->role = role;
    if (kind == BN_KIND_SCROLL) bn_scroll_make(v);
    return v;
}

BnView *bn_holder(BnView *v) { return v->holder ? v->holder : v; }
