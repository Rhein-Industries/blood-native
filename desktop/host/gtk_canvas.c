/* Replays a drawing on Cairo. The operations are listed in native/wire.blood. */
#include "gtk_host.h"
#include <math.h>

typedef struct {
    cairo_pattern_t *fill, *stroke;
    double alpha;
    uint8_t align_x, base_y;
    BnTextStyle font;
    float shadow_x, shadow_y, shadow_blur;
    uint32_t shadow;
} State;

static cairo_pattern_t *solid(uint32_t c) {
    GdkRGBA k = bn_rgba(c);
    return cairo_pattern_create_rgba(k.red, k.green, k.blue, k.alpha);
}

static void add_stops(cairo_pattern_t *p, BnIn *in) {
    uint16_t n;
    BnStop *s = bn_stops(in, &n);
    for (int i = 0; i < n; i++) {
        GdkRGBA c = bn_rgba(s[i].color);
        cairo_pattern_add_color_stop_rgba(p, s[i].at, c.red, c.green, c.blue, c.alpha);
    }
    free(s);
}

static uint32_t color_at(const BnStop *s, int n, float t) {
    if (n == 0) return 0;
    if (t <= s[0].at) return s[0].color;
    for (int i = 1; i < n; i++) {
        if (t <= s[i].at) return bn_mix_color(s[i - 1].color, s[i].color, s[i].at > s[i - 1].at ? (t - s[i - 1].at) / (s[i].at - s[i - 1].at) : 1);
    }
    return s[n - 1].color;
}

/* Cairo has no conic gradient: a fan of narrow, evenly colored triangles stands for it. */
static cairo_pattern_t *conic(BnIn *in) {
    float from = bn_f32(in), x = bn_f32(in), y = bn_f32(in);
    uint16_t n;
    BnStop *s = bn_stops(in, &n);
    cairo_pattern_t *p = cairo_pattern_create_mesh();
    const int parts = 180;
    const double far = 1e4;
    for (int i = 0; i < parts; i++) {
        double a = from + 2 * G_PI * i / parts, b = from + 2 * G_PI * (i + 1) / parts;
        GdkRGBA ca = bn_rgba(color_at(s, n, (float)i / parts)), cb = bn_rgba(color_at(s, n, (float)(i + 1) / parts));
        cairo_mesh_pattern_begin_patch(p);
        cairo_mesh_pattern_move_to(p, x, y);
        cairo_mesh_pattern_line_to(p, x + far * cos(a), y + far * sin(a));
        cairo_mesh_pattern_line_to(p, x + far * cos(b), y + far * sin(b));
        cairo_mesh_pattern_set_corner_color_rgba(p, 0, ca.red, ca.green, ca.blue, ca.alpha);
        cairo_mesh_pattern_set_corner_color_rgba(p, 1, ca.red, ca.green, ca.blue, ca.alpha);
        cairo_mesh_pattern_set_corner_color_rgba(p, 2, cb.red, cb.green, cb.blue, cb.alpha);
        cairo_mesh_pattern_end_patch(p);
    }
    free(s);
    return p;
}

static cairo_pattern_t *paint(BnIn *in) {
    uint8_t kind = bn_u8(in);
    if (kind == 1) {
        float x0 = bn_f32(in), y0 = bn_f32(in), x1 = bn_f32(in), y1 = bn_f32(in);
        cairo_pattern_t *p = cairo_pattern_create_linear(x0, y0, x1, y1);
        add_stops(p, in);
        return p;
    }
    if (kind == 2) {
        float x0 = bn_f32(in), y0 = bn_f32(in), r0 = bn_f32(in), x1 = bn_f32(in), y1 = bn_f32(in), r1 = bn_f32(in);
        cairo_pattern_t *p = cairo_pattern_create_radial(x0, y0, r0, x1, y1, r1);
        add_stops(p, in);
        return p;
    }
    if (kind == 3) return conic(in);
    return solid(bn_u32(in));
}

static void set_source(cairo_t *cr, cairo_pattern_t *p, double alpha, void (*draw)(cairo_t *)) {
    cairo_set_source(cr, p);
    if (alpha >= 1) { draw(cr); return; }
    cairo_push_group(cr);
    draw(cr);
    cairo_pop_group_to_source(cr);
    cairo_paint_with_alpha(cr, alpha);
}

/* Draws the shadow of the current path: the shape once for each of a few growing outlines. */
static void drop_shadow(cairo_t *cr, const State *s, gboolean stroke) {
    if (!(s->shadow & 0xff)) return;
    GdkRGBA c = bn_rgba(s->shadow);
    int steps = s->shadow_blur > 0 ? 8 : 1;
    cairo_path_t *path = cairo_copy_path(cr);
    cairo_save(cr);
    cairo_translate(cr, s->shadow_x, s->shadow_y);
    cairo_new_path(cr);
    cairo_append_path(cr, path);
    double line = cairo_get_line_width(cr);
    cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
    for (int i = 0; i < steps; i++) {
        cairo_set_source_rgba(cr, c.red, c.green, c.blue, c.alpha * s->alpha / steps);
        double grow = steps > 1 ? s->shadow_blur * (double)i / steps : 0;
        if (!stroke) cairo_fill_preserve(cr);
        if (stroke || grow > 0) {
            cairo_set_line_width(cr, (stroke ? line : 0) + grow);
            cairo_stroke_preserve(cr);
        }
    }
    cairo_restore(cr);
    cairo_new_path(cr);
    cairo_append_path(cr, path);
    cairo_path_destroy(path);
}

static void round_rect(cairo_t *cr, float x, float y, float w, float h, const float r[4]) {
    float m = MIN(w, h) / 2;
    float tl = MIN(r[0], m), tr = MIN(r[1], m), br = MIN(r[2], m), bl = MIN(r[3], m);
    cairo_new_sub_path(cr);
    cairo_arc(cr, x + w - tr, y + tr, tr, -G_PI / 2, 0);
    cairo_arc(cr, x + w - br, y + h - br, br, 0, G_PI / 2);
    cairo_arc(cr, x + bl, y + h - bl, bl, G_PI / 2, G_PI);
    cairo_arc(cr, x + tl, y + tl, tl, G_PI, 3 * G_PI / 2);
    cairo_close_path(cr);
}

/* As `arcTo` on the web: a line and an arc that touches both given lines. */
static void arc_to(cairo_t *cr, double x1, double y1, double x2, double y2, double r) {
    double x0 = x1, y0 = y1;
    if (cairo_has_current_point(cr)) cairo_get_current_point(cr, &x0, &y0);
    double ax = x0 - x1, ay = y0 - y1, bx = x2 - x1, by = y2 - y1;
    double la = hypot(ax, ay), lb = hypot(bx, by), cross = ax * by - ay * bx;
    if (r <= 0 || la == 0 || lb == 0 || fabs(cross) < 1e-9 * la * lb) { cairo_line_to(cr, x1, y1); return; }
    double half = acos(CLAMP((ax * bx + ay * by) / (la * lb), -1, 1)) / 2;
    double t = r / tan(half), k = r / sin(half);
    double mx = ax / la + bx / lb, my = ay / la + by / lb, lm = hypot(mx, my);
    double cx = x1 + mx / lm * k, cy = y1 + my / lm * k;
    double sx = x1 + ax / la * t, sy = y1 + ay / la * t, ex = x1 + bx / lb * t, ey = y1 + by / lb * t;
    double a0 = atan2(sy - cy, sx - cx), a1 = atan2(ey - cy, ex - cx);
    if (cross < 0) cairo_arc(cr, cx, cy, r, a0, a1);
    else cairo_arc_negative(cr, cx, cy, r, a0, a1);
}

static void draw_text(cairo_t *cr, BnIn *in, const State *s, PangoContext *cx) {
    float x = bn_f32(in), y = bn_f32(in), max = bn_f32(in);
    uint8_t stroke = bn_u8(in);
    BnStr t = bn_str(in);
    PangoLayout *l = pango_layout_new(cx);
    PangoAttrList *attrs = bn_text_attrs(s->font, 0, G_MAXUINT, pango_attr_list_new());
    pango_layout_set_attributes(l, attrs);
    pango_attr_list_unref(attrs);
    pango_layout_set_text(l, t.p, (int)t.len);
    int w, h;
    pango_layout_get_size(l, &w, &h);
    double pw = (double)w / PANGO_SCALE, ph = (double)h / PANGO_SCALE, base = (double)pango_layout_get_baseline(l) / PANGO_SCALE;
    double squeeze = max > 0 && pw > max ? max / pw : 1;
    double dx = s->align_x == 1 ? -pw * squeeze / 2 : s->align_x == 2 ? -pw * squeeze : 0;
    double dy = s->base_y == 0 ? -base : s->base_y == 2 ? -ph / 2 : s->base_y == 3 ? -ph : 0;
    cairo_save(cr);
    cairo_new_path(cr);
    cairo_translate(cr, x + dx, y + dy);
    cairo_scale(cr, squeeze, 1);
    if (stroke) {
        pango_cairo_layout_path(cr, l);
        set_source(cr, s->stroke, s->alpha, cairo_stroke);
    } else {
        cairo_set_source(cr, s->fill);
        if (s->alpha < 1) cairo_push_group(cr);
        cairo_set_source(cr, s->fill);
        pango_cairo_show_layout(cr, l);
        if (s->alpha < 1) { cairo_pop_group_to_source(cr); cairo_paint_with_alpha(cr, s->alpha); }
    }
    cairo_restore(cr);
    g_object_unref(l);
}

static BnRect rect(BnIn *in) {
    BnRect r;
    r.x = bn_f32(in); r.y = bn_f32(in); r.w = bn_f32(in); r.h = bn_f32(in);
    return r;
}

static void draw_image(cairo_t *cr, BnIn *in, double alpha) {
    BnRect src = rect(in), dst = rect(in);
    char *path = bn_dup(bn_str(in));
    GdkPixbuf *b = gdk_pixbuf_new_from_file(path, NULL);
    g_free(path);
    if (!b) return;
    if (src.w <= 0 || src.h <= 0) src = (BnRect){0, 0, (float)gdk_pixbuf_get_width(b), (float)gdk_pixbuf_get_height(b)};
    int stride = cairo_format_stride_for_width(CAIRO_FORMAT_ARGB32, gdk_pixbuf_get_width(b));
    GdkTexture *t = gdk_texture_new_for_pixbuf(b);
    guchar *data = g_malloc((gsize)stride * (gsize)gdk_pixbuf_get_height(b));
    gdk_texture_download(t, data, (gsize)stride);
    cairo_surface_t *s = cairo_image_surface_create_for_data(data, CAIRO_FORMAT_ARGB32, gdk_pixbuf_get_width(b), gdk_pixbuf_get_height(b), stride);
    cairo_save(cr);
    cairo_rectangle(cr, dst.x, dst.y, dst.w, dst.h);
    cairo_clip(cr);
    cairo_translate(cr, dst.x, dst.y);
    cairo_scale(cr, dst.w / src.w, dst.h / src.h);
    cairo_set_source_surface(cr, s, -src.x, -src.y);
    cairo_paint_with_alpha(cr, alpha);
    cairo_restore(cr);
    cairo_surface_destroy(s);
    g_free(data);
    g_object_unref(t);
    g_object_unref(b);
}

static const cairo_operator_t blends[] = {
    CAIRO_OPERATOR_OVER, CAIRO_OPERATOR_IN, CAIRO_OPERATOR_OUT, CAIRO_OPERATOR_ATOP, CAIRO_OPERATOR_DEST_OVER, CAIRO_OPERATOR_DEST_IN,
    CAIRO_OPERATOR_DEST_OUT, CAIRO_OPERATOR_DEST_ATOP, CAIRO_OPERATOR_ADD, CAIRO_OPERATOR_SOURCE, CAIRO_OPERATOR_XOR, CAIRO_OPERATOR_MULTIPLY,
    CAIRO_OPERATOR_SCREEN, CAIRO_OPERATOR_OVERLAY, CAIRO_OPERATOR_DARKEN, CAIRO_OPERATOR_LIGHTEN, CAIRO_OPERATOR_COLOR_DODGE,
    CAIRO_OPERATOR_COLOR_BURN, CAIRO_OPERATOR_HARD_LIGHT, CAIRO_OPERATOR_SOFT_LIGHT, CAIRO_OPERATOR_DIFFERENCE, CAIRO_OPERATOR_EXCLUSION,
    CAIRO_OPERATOR_HSL_HUE, CAIRO_OPERATOR_HSL_SATURATION, CAIRO_OPERATOR_HSL_COLOR, CAIRO_OPERATOR_HSL_LUMINOSITY};

void bn_canvas_paint(cairo_t *cr, BnIn *in, PangoContext *text, GdkRGBA ink) {
    State now = {.alpha = 1};
    now.fill = cairo_pattern_create_rgba(ink.red, ink.green, ink.blue, ink.alpha);
    now.stroke = cairo_pattern_reference(now.fill);
    GArray *saved = g_array_new(FALSE, FALSE, sizeof(State));
    cairo_set_line_width(cr, 1);
    uint32_t n = bn_u32(in);
    for (uint32_t i = 0; i < n && !in->bad; i++) {
        uint8_t op = bn_u8(in);
        switch (op) {
        case 1:
            cairo_save(cr);
            g_array_append_val(saved, now);
            cairo_pattern_reference(now.fill);
            cairo_pattern_reference(now.stroke);
            break;
        case 2:
            if (!saved->len) break;
            cairo_restore(cr);
            cairo_pattern_destroy(now.fill);
            cairo_pattern_destroy(now.stroke);
            now = g_array_index(saved, State, saved->len - 1);
            g_array_set_size(saved, saved->len - 1);
            break;
        case 3: { float x = bn_f32(in), y = bn_f32(in); cairo_translate(cr, x, y); break; }
        case 4: { float x = bn_f32(in), y = bn_f32(in); if (x != 0 && y != 0) cairo_scale(cr, x, y); break; }
        case 5: cairo_rotate(cr, bn_f32(in)); break;
        case 6: {
            cairo_matrix_t m;
            m.xx = bn_f32(in); m.yx = bn_f32(in); m.xy = bn_f32(in); m.yy = bn_f32(in); m.x0 = bn_f32(in); m.y0 = bn_f32(in);
            if (m.xx * m.yy - m.xy * m.yx != 0) cairo_transform(cr, &m);
            break;
        }
        case 7: cairo_new_path(cr); break;
        case 8:
            cairo_set_fill_rule(cr, bn_u8(in) ? CAIRO_FILL_RULE_EVEN_ODD : CAIRO_FILL_RULE_WINDING);
            drop_shadow(cr, &now, FALSE);
            set_source(cr, now.fill, now.alpha, cairo_fill_preserve);
            break;
        case 9:
            drop_shadow(cr, &now, TRUE);
            set_source(cr, now.stroke, now.alpha, cairo_stroke_preserve);
            break;
        case 10: cairo_set_fill_rule(cr, bn_u8(in) ? CAIRO_FILL_RULE_EVEN_ODD : CAIRO_FILL_RULE_WINDING); cairo_clip_preserve(cr); break;
        case 11: case 12: case 13: {
            /* These leave the current path as it is. */
            BnRect r = rect(in);
            cairo_path_t *path = cairo_copy_path(cr);
            cairo_new_path(cr);
            cairo_rectangle(cr, r.x, r.y, r.w, r.h);
            if (op == 11) { drop_shadow(cr, &now, FALSE); set_source(cr, now.fill, now.alpha, cairo_fill); }
            else if (op == 12) { drop_shadow(cr, &now, TRUE); set_source(cr, now.stroke, now.alpha, cairo_stroke); }
            else { cairo_save(cr); cairo_set_operator(cr, CAIRO_OPERATOR_CLEAR); cairo_fill(cr); cairo_restore(cr); }
            cairo_new_path(cr);
            cairo_append_path(cr, path);
            cairo_path_destroy(path);
            break;
        }
        case 14: cairo_pattern_destroy(now.fill); now.fill = paint(in); break;
        case 15: cairo_pattern_destroy(now.stroke); now.stroke = paint(in); break;
        case 16: cairo_set_line_width(cr, bn_f32(in)); break;
        case 17: { uint8_t c = bn_u8(in); cairo_set_line_cap(cr, c == 1 ? CAIRO_LINE_CAP_ROUND : c == 2 ? CAIRO_LINE_CAP_SQUARE : CAIRO_LINE_CAP_BUTT); break; }
        case 18: { uint8_t j = bn_u8(in); cairo_set_line_join(cr, j == 1 ? CAIRO_LINE_JOIN_ROUND : j == 2 ? CAIRO_LINE_JOIN_BEVEL : CAIRO_LINE_JOIN_MITER); break; }
        case 19: cairo_set_miter_limit(cr, bn_f32(in)); break;
        case 20: {
            float offset = bn_f32(in);
            uint16_t count = bn_u16(in);
            double *d = g_new0(double, count + 1), sum = 0;
            for (int k = 0; k < count; k++) { d[k] = MAX(bn_f32(in), 0); sum += d[k]; }
            cairo_set_dash(cr, d, sum > 0 ? count : 0, offset);
            g_free(d);
            break;
        }
        case 21: now.alpha = CLAMP(bn_f32(in), 0, 1); break;
        case 22: { uint8_t b = bn_u8(in); if (b < G_N_ELEMENTS(blends)) cairo_set_operator(cr, blends[b]); break; }
        case 23: now.shadow_x = bn_f32(in); now.shadow_y = bn_f32(in); now.shadow_blur = bn_f32(in); now.shadow = bn_u32(in); break;
        case 24: now.font = bn_text_style(in); break;
        case 25: now.align_x = bn_u8(in); now.base_y = bn_u8(in); break;
        case 26: draw_text(cr, in, &now, text); break;
        case 27: draw_image(cr, in, now.alpha); break;
        case 40: { float x = bn_f32(in), y = bn_f32(in); cairo_move_to(cr, x, y); break; }
        case 41: { float x = bn_f32(in), y = bn_f32(in); cairo_line_to(cr, x, y); break; }
        case 42: {
            float cx = bn_f32(in), cy = bn_f32(in), x = bn_f32(in), y = bn_f32(in);
            double x0 = cx, y0 = cy;
            if (cairo_has_current_point(cr)) cairo_get_current_point(cr, &x0, &y0);
            cairo_curve_to(cr, x0 + 2.0 / 3 * (cx - x0), y0 + 2.0 / 3 * (cy - y0), x + 2.0 / 3 * (cx - x), y + 2.0 / 3 * (cy - y), x, y);
            break;
        }
        case 43: { float v[6]; for (int k = 0; k < 6; k++) v[k] = bn_f32(in); cairo_curve_to(cr, v[0], v[1], v[2], v[3], v[4], v[5]); break; }
        case 44: {
            float x = bn_f32(in), y = bn_f32(in), r = bn_f32(in), a = bn_f32(in), b = bn_f32(in);
            if (bn_u8(in)) cairo_arc_negative(cr, x, y, r, a, b); else cairo_arc(cr, x, y, r, a, b);
            break;
        }
        case 45: { float v[5]; for (int k = 0; k < 5; k++) v[k] = bn_f32(in); arc_to(cr, v[0], v[1], v[2], v[3], v[4]); break; }
        case 46: {
            float x = bn_f32(in), y = bn_f32(in), rx = bn_f32(in), ry = bn_f32(in), turn = bn_f32(in), a = bn_f32(in), b = bn_f32(in);
            uint8_t ccw = bn_u8(in);
            if (rx <= 0 || ry <= 0) break;
            cairo_matrix_t was;
            cairo_get_matrix(cr, &was);
            cairo_translate(cr, x, y);
            cairo_rotate(cr, turn);
            cairo_scale(cr, rx, ry);
            if (ccw) cairo_arc_negative(cr, 0, 0, 1, a, b); else cairo_arc(cr, 0, 0, 1, a, b);
            cairo_set_matrix(cr, &was);
            break;
        }
        case 47: { BnRect r = rect(in); cairo_rectangle(cr, r.x, r.y, r.w, r.h); break; }
        case 48: { BnRect r = rect(in); float c[4]; for (int k = 0; k < 4; k++) c[k] = bn_f32(in); round_rect(cr, r.x, r.y, r.w, r.h, c); break; }
        case 49: cairo_close_path(cr); break;
        default: in->bad = 1;
        }
    }
    while (saved->len) {
        State *s = &g_array_index(saved, State, saved->len - 1);
        cairo_pattern_destroy(s->fill);
        cairo_pattern_destroy(s->stroke);
        g_array_set_size(saved, saved->len - 1);
        cairo_restore(cr);
    }
    g_array_free(saved, TRUE);
    cairo_pattern_destroy(now.fill);
    cairo_pattern_destroy(now.stroke);
}
