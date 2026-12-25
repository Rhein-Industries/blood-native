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

/* Cairo counts in 1/256 points with 32 bits, and what does not fit makes it crash or take a curve
 * apart without end. So points are kept this near, where they still lie far outside of any screen. */
#define FAR 1e6

static void keep_near(cairo_t *cr, double *x, double *y) {
    double at_x = *x, at_y = *y;
    cairo_user_to_device(cr, &at_x, &at_y);
    if (fabs(at_x) <= FAR && fabs(at_y) <= FAR) return;
    at_x = CLAMP(at_x, -FAR, FAR);
    at_y = CLAMP(at_y, -FAR, FAR);
    cairo_device_to_user(cr, &at_x, &at_y);
    *x = isfinite(at_x) ? at_x : 0;
    *y = isfinite(at_y) ? at_y : 0;
}

/* How large a length is on the screen, along the axis where it is largest. */
static double on_screen(cairo_t *cr, double length) {
    cairo_matrix_t m;
    cairo_get_matrix(cr, &m);
    return fabs(length) * MAX(hypot(m.xx, m.yx), hypot(m.xy, m.yy));
}

/* Text of a size that nobody can read makes the font library fail, and with it the whole drawing. */
static gboolean is_legible(cairo_t *cr, double size, double squeeze) {
    cairo_matrix_t m;
    cairo_get_matrix(cr, &m);
    size *= (double)bn_zoomed;
    double most = on_screen(cr, size), area = fabs(m.xx * m.yy - m.xy * m.yx) * size * size * squeeze;
    double least = area / MAX(most, 1e-9);
    return most <= (double)BN_MOST_LETTERS && least >= (double)BN_LEAST_LETTERS && most <= least * (double)BN_MOST_FLAT;
}

static void line_to(cairo_t *cr, double x, double y) { keep_near(cr, &x, &y); cairo_line_to(cr, x, y); }

static void curve_to(cairo_t *cr, double x1, double y1, double x2, double y2, double x, double y) {
    keep_near(cr, &x1, &y1);
    keep_near(cr, &x2, &y2);
    keep_near(cr, &x, &y);
    cairo_curve_to(cr, x1, y1, x2, y2, x, y);
}

static void add_rect(cairo_t *cr, BnRect r) {
    double x = r.x, y = r.y, x2 = (double)r.x + r.w, y2 = (double)r.y + r.h;
    keep_near(cr, &x, &y);
    keep_near(cr, &x2, &y2);
    cairo_rectangle(cr, x, y, x2 - x, y2 - y);
}

/* As on the web: more than a turn is one turn. */
static void add_arc(cairo_t *cr, double x, double y, double r, double a, double b, gboolean back) {
    const double turn = 2 * G_PI;
    double at_x = x, at_y = y;
    cairo_user_to_device(cr, &at_x, &at_y);
    if (r < 0) return;
    if (on_screen(cr, r) > FAR || fabs(at_x) > FAR || fabs(at_y) > FAR) { line_to(cr, x + r * cos(b), y + r * sin(b)); return; }
    double sweep = back ? a - b : b - a;
    sweep = sweep >= turn ? turn : fmod(fmod(sweep, turn) + turn, turn);
    if (back) cairo_arc_negative(cr, x, y, r, a, a - sweep); else cairo_arc(cr, x, y, r, a, a + sweep);
}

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

/* Cairo has no conic gradient: a fan of narrow, evenly colored triangles stands for it. How long
 * they have to be shows when it is used, so until then the pattern only carries what it is. */
typedef struct { float from, x, y; uint16_t n; BnStop *stops; } Conic;
static const cairo_user_data_key_t conic_key;

static void free_conic(void *c) { free(((Conic *)c)->stops); g_free(c); }

static cairo_pattern_t *conic(BnIn *in) {
    Conic *c = g_new0(Conic, 1);
    c->from = bn_f32(in); c->x = bn_f32(in); c->y = bn_f32(in);
    c->stops = bn_stops(in, &c->n);
    cairo_pattern_t *p = solid(c->n ? c->stops[0].color : 0);
    if (cairo_pattern_set_user_data(p, &conic_key, c, free_conic) != CAIRO_STATUS_SUCCESS) free_conic(c);
    return p;
}

static cairo_pattern_t *fan(cairo_t *cr, const Conic *c) {
    cairo_matrix_t m;
    cairo_get_matrix(cr, &m);
    double most = on_screen(cr, 1), least = most > 0 ? fabs(m.xx * m.yy - m.xy * m.yx) / most : 0;
    double x = c->x, y = c->y, from = c->from, far = least > 0 ? MIN(2e4 / least, FAR / most) : 0;
    const BnStop *s = c->stops;
    int n = c->n;
    keep_near(cr, &x, &y);
    cairo_pattern_t *p = cairo_pattern_create_mesh();
    const int parts = 180;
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
    return p;
}

/* Pixman counts in 16 bits before and 16 after the point when it places a gradient. One that does
 * not fit ends the whole drawing, so its first color stands for it. */
static gboolean fits(cairo_t *cr) {
    cairo_matrix_t m;
    cairo_get_matrix(cr, &m);
    if (cairo_matrix_invert(&m) != CAIRO_STATUS_SUCCESS) return FALSE;
    double most = MAX(MAX(fabs(m.xx), fabs(m.xy)), MAX(fabs(m.yx), fabs(m.yy)));
    return most < 3e4 && fabs(m.xx * m.yy - m.xy * m.yx) > 1e-8 && fabs(m.x0) < 3e4 && fabs(m.y0) < 3e4;
}

static void use(cairo_t *cr, cairo_pattern_t *p) {
    const Conic *c = cairo_pattern_get_user_data(p, &conic_key);
    int n = 0;
    double red, green, blue, alpha, at;
    gboolean blend = cairo_pattern_get_color_stop_count(p, &n) == CAIRO_STATUS_SUCCESS && n > 0;
    if (blend && !fits(cr)) {
        cairo_pattern_get_color_stop_rgba(p, 0, &at, &red, &green, &blue, &alpha);
        cairo_set_source_rgba(cr, red, green, blue, alpha);
        return;
    }
    if (!c) { cairo_set_source(cr, p); return; }
    cairo_pattern_t *now = fan(cr, c);
    cairo_set_source(cr, now);
    cairo_pattern_destroy(now);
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

/* Turns, moves or scales what follows, unless hardly anything would fit on a screen after that. */
static void transform(cairo_t *cr, cairo_matrix_t by) {
    cairo_matrix_t was;
    cairo_get_matrix(cr, &was);
    cairo_matrix_multiply(&by, &by, &was);
    double most = MAX(hypot(by.xx, by.yx), hypot(by.xy, by.yy)), least = fabs(by.xx * by.yy - by.xy * by.yx);
    if (most <= 1e6 && least >= 1e-12 && fabs(by.x0) <= 1e12 && fabs(by.y0) <= 1e12) cairo_set_matrix(cr, &by);
}

/* Strokes the path and keeps it. More dashes than anybody can see are left out: each takes memory. */
static void stroke_path(cairo_t *cr) {
    /* With its corners the line has to stay in the numbers that Cairo has as well. */
    double width = cairo_get_line_width(cr), seen = on_screen(cr, width);
    if (seen > 1e4) cairo_set_line_width(cr, width / seen * 1e4);
    int n = cairo_get_dash_count(cr);
    double *d = g_new0(double, n + 1), offset = 0, sum = 0, x1, y1, x2, y2;
    cairo_get_dash(cr, d, &offset);
    for (int i = 0; i < n; i++) sum += d[i];
    cairo_path_extents(cr, &x1, &y1, &x2, &y2);
    gboolean too_many = n && (x2 - x1 + y2 - y1) / 10000 > sum;
    if (too_many) cairo_set_dash(cr, NULL, 0, 0);
    cairo_stroke_preserve(cr);
    if (too_many) cairo_set_dash(cr, d, n, offset);
    cairo_set_line_width(cr, width);
    g_free(d);
}

/* What is drawn between these two becomes a picture, which is then blended in at `alpha`. */
static void begin_faint(cairo_t *cr, double alpha) {
    if (alpha >= 1) return;
    cairo_push_group(cr);
    cairo_set_operator(cr, CAIRO_OPERATOR_OVER);
}

static void end_faint(cairo_t *cr, double alpha) {
    if (alpha >= 1) return;
    cairo_pop_group_to_source(cr);
    cairo_paint_with_alpha(cr, alpha);
}

static void draw_with(cairo_t *cr, cairo_pattern_t *p, double alpha, void (*draw)(cairo_t *)) {
    begin_faint(cr, alpha);
    use(cr, p);
    draw(cr);
    end_faint(cr, alpha);
}

/* Draws the shadow of the current path: the shape once for each of a few growing outlines. */
static gboolean casts(const State *s) {
    /* One that neither falls aside nor blurs lies under what casts it, and there is none. */
    return (s->shadow & 0xff) && (s->shadow_blur > 0 || s->shadow_x != 0 || s->shadow_y != 0);
}

static void drop_shadow(cairo_t *cr, const State *s, gboolean stroke) {
    if (!casts(s)) return;
    GdkRGBA c = bn_rgba(s->shadow);
    int steps = s->shadow_blur > 0 ? 8 : 1;
    cairo_path_t *path = cairo_copy_path(cr);
    cairo_save(cr);
    /* A shadow falls the same way however the drawing is turned. */
    double dx = s->shadow_x, dy = s->shadow_y;
    cairo_device_to_user_distance(cr, &dx, &dy);
    cairo_translate(cr, dx, dy);
    cairo_new_path(cr);
    cairo_append_path(cr, path);
    double line = cairo_get_line_width(cr), blur = CLAMP(s->shadow_blur, 0, 1000);
    cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
    for (int i = 0; i < steps; i++) {
        cairo_set_source_rgba(cr, c.red, c.green, c.blue, c.alpha * s->alpha / steps);
        double grow = blur * i / steps;
        if (!stroke) cairo_fill_preserve(cr);
        if (stroke || grow > 0) {
            cairo_set_line_width(cr, (stroke ? line : 0) + grow);
            stroke_path(cr);
        }
    }
    cairo_restore(cr);
    cairo_new_path(cr);
    cairo_append_path(cr, path);
    cairo_path_destroy(path);
}

static void round_rect(cairo_t *cr, float x, float y, float w, float h, const float r[4]) {
    /* As the canvas does it: all radii shrink by one share until no two of them overlap on a side. */
    double tl = MAX(r[0], 0), tr = MAX(r[1], 0), br = MAX(r[2], 0), bl = MAX(r[3], 0), wide = fabs((double)w), high = fabs((double)h), share = 1;
    const double sides[4] = {tl + tr, br + bl, tl + bl, tr + br}, room[4] = {wide, wide, high, high};
    for (int i = 0; i < 4; i++) if (sides[i] > 0) share = MIN(share, room[i] / sides[i]);
    tl *= share; tr *= share; br *= share; bl *= share;
    /* A negative width or height mirrors the box, with its corners. */
    cairo_matrix_t was;
    cairo_get_matrix(cr, &was);
    cairo_translate(cr, x, y);
    cairo_scale(cr, w < 0 ? -1 : 1, h < 0 ? -1 : 1);
    cairo_new_sub_path(cr);
    add_arc(cr, wide - tr, tr, tr, -G_PI / 2, 0, FALSE);
    add_arc(cr, wide - br, high - br, br, 0, G_PI / 2, FALSE);
    add_arc(cr, bl, high - bl, bl, G_PI / 2, G_PI, FALSE);
    add_arc(cr, tl, tl, tl, G_PI, 3 * G_PI / 2, FALSE);
    cairo_close_path(cr);
    cairo_set_matrix(cr, &was);
}

/* As `arcTo` on the web: a line and an arc that touches both given lines. */
static void arc_to(cairo_t *cr, double x1, double y1, double x2, double y2, double r) {
    double x0 = x1, y0 = y1;
    if (cairo_has_current_point(cr)) cairo_get_current_point(cr, &x0, &y0);
    double ax = x0 - x1, ay = y0 - y1, bx = x2 - x1, by = y2 - y1;
    double la = hypot(ax, ay), lb = hypot(bx, by), cross = ax * by - ay * bx;
    if (r <= 0 || la == 0 || lb == 0 || fabs(cross) < 1e-9 * la * lb) { line_to(cr, x1, y1); return; }
    double half = acos(CLAMP((ax * bx + ay * by) / (la * lb), -1, 1)) / 2;
    double t = r / tan(half), k = r / sin(half);
    double mx = ax / la + bx / lb, my = ay / la + by / lb, lm = hypot(mx, my);
    double cx = x1 + mx / lm * k, cy = y1 + my / lm * k;
    double sx = x1 + ax / la * t, sy = y1 + ay / la * t, ex = x1 + bx / lb * t, ey = y1 + by / lb * t;
    double a0 = atan2(sy - cy, sx - cx), a1 = atan2(ey - cy, ex - cx);
    add_arc(cr, cx, cy, r, a0, a1, cross >= 0);
}

static void draw_text(cairo_t *cr, BnIn *in, const State *s, PangoContext *cx) {
    float x = bn_f32(in), y = bn_f32(in), max = bn_f32(in);
    uint8_t stroke = bn_u8(in);
    BnStr t = bn_str(in);
    PangoLayout *l = pango_layout_new(cx);
    PangoAttrList *attrs = bn_text_attrs(s->font, 0, G_MAXUINT, pango_attr_list_new());
    pango_layout_set_attributes(l, attrs);
    pango_attr_list_unref(attrs);
    char *text = bn_dup(t);
    pango_layout_set_text(l, text, -1);
    g_free(text);
    int w, h;
    pango_layout_get_size(l, &w, &h);
    double pw = (double)w / PANGO_SCALE, ph = (double)h / PANGO_SCALE, base = (double)pango_layout_get_baseline(l) / PANGO_SCALE;
    double squeeze = max > 0 && pw > max ? max / pw : 1;
    if (!is_legible(cr, s->font.size > 0 ? s->font.size : 16, squeeze)) { g_object_unref(l); return; }
    double dx = s->align_x == 1 ? -pw * squeeze / 2 : s->align_x == 2 ? -pw * squeeze : 0;
    double dy = s->base_y == 0 ? -base : s->base_y == 2 ? -ph / 2 : s->base_y == 3 ? -ph : 0;
    cairo_save(cr);
    cairo_path_t *path = cairo_copy_path(cr);
    cairo_new_path(cr);
    cairo_matrix_t canvas;
    cairo_get_matrix(cr, &canvas);
    /* The letters as a path, where they go: what the line around them and the shadow are made of. */
    if (stroke || casts(s)) {
        cairo_translate(cr, x + dx, y + dy);
        cairo_scale(cr, squeeze, 1);
        pango_cairo_layout_path(cr, l);
        cairo_set_matrix(cr, &canvas);
        cairo_set_fill_rule(cr, CAIRO_FILL_RULE_WINDING);
        drop_shadow(cr, s, stroke != 0);
    }
    if (stroke) {
        draw_with(cr, s->stroke, s->alpha, stroke_path);
    } else {
        cairo_new_path(cr);
        begin_faint(cr, s->alpha);
        /* A gradient lies on the canvas and not on the text, so it is set before the text is moved to its place. */
        use(cr, s->fill);
        cairo_translate(cr, x + dx, y + dy);
        cairo_scale(cr, squeeze, 1);
        pango_cairo_show_layout(cr, l);
        end_faint(cr, s->alpha);
    }
    cairo_restore(cr);
    cairo_new_path(cr);
    cairo_append_path(cr, path);
    cairo_path_destroy(path);
    g_object_unref(l);
}

/* A number as it was written. `bn_f32` reads what is no number as 0, which here is one. */
static float stated(BnIn *in) {
    float raw = 0;
    if (in->end - in->p >= 4) memcpy(&raw, in->p, 4);
    float read = bn_f32(in);
    return raw != raw ? raw : read;
}

static BnRect rect(BnIn *in) {
    BnRect r;
    r.x = bn_f32(in); r.y = bn_f32(in); r.w = bn_f32(in); r.h = bn_f32(in);
    return r;
}

/* A picture as Cairo needs it, kept with the texture, which is kept while it is in use. NULL if it is too large for
 * Cairo, where one side may have 32767 points. */
static cairo_surface_t *surface_of(GdkTexture *t) {
    static const char *const key = "bn-surface";
    cairo_surface_t *s = g_object_get_data(G_OBJECT(t), key);
    if (s) return s;
    s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, gdk_texture_get_width(t), gdk_texture_get_height(t));
    if (cairo_surface_status(s) != CAIRO_STATUS_SUCCESS) { cairo_surface_destroy(s); return NULL; }
    gdk_texture_download(t, cairo_image_surface_get_data(s), (gsize)cairo_image_surface_get_stride(s));
    cairo_surface_mark_dirty(s);
    g_object_set_data_full(G_OBJECT(t), key, s, (GDestroyNotify)cairo_surface_destroy);
    return s;
}

/* How many pixels of a picture make a point, by the `@2x` at the end of its name. As `images.density` in
 * packages/images. */
static double density_of(const char *uri) {
    if (g_str_has_prefix(uri, "data:")) return 1;
    size_t end = g_str_has_prefix(uri, "http://") || g_str_has_prefix(uri, "https://") ? strcspn(uri, "?#") : strlen(uri);
    size_t start = end;
    while (start > 0 && uri[start - 1] != '/' && uri[start - 1] != '\\') start--;
    size_t stem = end;
    for (size_t i = end; i > start; i--) if (uri[i - 1] == '.') { stem = i - 1; break; }
    size_t at = stem;
    while (at > start && uri[at - 1] != '@') at--;
    if (at == start || stem < at + 2 || uri[stem - 1] != 'x') return 1;
    const char *from = uri + at, *to = uri + stem - 1;
    int points = 0;
    for (const char *c = from; c < to; c++) {
        if (*c == '.') points++;
        else if (!g_ascii_isdigit(*c)) return 1;
    }
    if (points > 1 || *from == '.' || to[-1] == '.') return 1;
    double d = g_ascii_strtod(from, NULL);
    return isfinite((float)d) && (float)d > 0 && isfinite((float)G_MAXUINT32 / (float)d) ? d : 1;
}

/* The part `src` of a picture over `dst`: its own colors, or with `shadow` its shape in the color of the source. */
static void place(cairo_t *cr, cairo_surface_t *from, BnRect src, BnRect dst, double alpha, gboolean shadow) {
    cairo_save(cr);
    add_rect(cr, dst);
    cairo_clip(cr);
    cairo_translate(cr, dst.x, dst.y);
    cairo_scale(cr, dst.w / src.w, dst.h / src.h);
    if (shadow) {
        cairo_mask_surface(cr, from, -src.x, -src.y);
    } else {
        cairo_set_source_surface(cr, from, -src.x, -src.y);
        cairo_paint_with_alpha(cr, alpha);
    }
    cairo_restore(cr);
}

/* The shadow of a picture has the shape of what is in it: once for each of a few growing sizes. */
static void image_shadow(cairo_t *cr, const State *s, cairo_surface_t *from, BnRect src, BnRect dst) {
    if (!casts(s)) return;
    GdkRGBA c = bn_rgba(s->shadow);
    int steps = s->shadow_blur > 0 ? 8 : 1;
    double dx = s->shadow_x, dy = s->shadow_y, blur = CLAMP(s->shadow_blur, 0, 1000);
    cairo_save(cr);
    cairo_device_to_user_distance(cr, &dx, &dy);
    cairo_translate(cr, dx, dy);
    cairo_set_source_rgba(cr, c.red, c.green, c.blue, c.alpha * s->alpha / steps);
    for (int i = 0; i < steps; i++) {
        float out = (float)(blur * i / steps / 2);
        place(cr, from, src, (BnRect){dst.x - out, dst.y - out, dst.w + 2 * out, dst.h + 2 * out}, 1, TRUE);
    }
    cairo_restore(cr);
}

static void draw_image(cairo_t *cr, BnIn *in, const State *s) {
    BnRect src = rect(in), dst = rect(in);
    char *uri = bn_dup(bn_str(in));
    /* A width and a height of -1 ask for the picture's own size. */
    gboolean own = dst.w == -1 && dst.h == -1;
    double density = own ? density_of(uri) : 1;
    GdkTexture *t = own || (dst.w > 0 && dst.h > 0) ? bn_texture(uri) : NULL;
    g_free(uri);
    if (!t) return;
    cairo_surface_t *from = surface_of(t);
    if (!from) { g_object_unref(t); return; }
    if (src.w <= 0 || src.h <= 0) src = (BnRect){0, 0, (float)gdk_texture_get_width(t), (float)gdk_texture_get_height(t)};
    if (own) { dst.w = (float)(src.w / density); dst.h = (float)(src.h / density); }
    /* What the app has drawn so far of a path stays as it is. */
    cairo_path_t *path = cairo_copy_path(cr);
    cairo_new_path(cr);
    image_shadow(cr, s, from, src, dst);
    place(cr, from, src, dst, s->alpha, FALSE);
    cairo_append_path(cr, path);
    cairo_path_destroy(path);
    g_object_unref(t);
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
        case 3: { float x = bn_f32(in), y = bn_f32(in); transform(cr, (cairo_matrix_t){1, 0, 0, 1, x, y}); break; }
        case 4: { float x = bn_f32(in), y = bn_f32(in); transform(cr, (cairo_matrix_t){x, 0, 0, y, 0, 0}); break; }
        case 5: { double a = bn_f32(in); transform(cr, (cairo_matrix_t){cos(a), sin(a), -sin(a), cos(a), 0, 0}); break; }
        case 6: {
            cairo_matrix_t m;
            m.xx = bn_f32(in); m.yx = bn_f32(in); m.xy = bn_f32(in); m.yy = bn_f32(in); m.x0 = bn_f32(in); m.y0 = bn_f32(in);
            transform(cr, m);
            break;
        }
        case 7: cairo_new_path(cr); break;
        case 8:
            cairo_set_fill_rule(cr, bn_u8(in) ? CAIRO_FILL_RULE_EVEN_ODD : CAIRO_FILL_RULE_WINDING);
            drop_shadow(cr, &now, FALSE);
            draw_with(cr, now.fill, now.alpha, cairo_fill_preserve);
            break;
        case 9:
            drop_shadow(cr, &now, TRUE);
            draw_with(cr, now.stroke, now.alpha, stroke_path);
            break;
        case 10: cairo_set_fill_rule(cr, bn_u8(in) ? CAIRO_FILL_RULE_EVEN_ODD : CAIRO_FILL_RULE_WINDING); cairo_clip_preserve(cr); break;
        case 11: case 12: case 13: {
            /* These leave the current path as it is. */
            BnRect r = rect(in);
            cairo_path_t *path = cairo_copy_path(cr);
            cairo_new_path(cr);
            add_rect(cr, r);
            if (op == 11) { drop_shadow(cr, &now, FALSE); draw_with(cr, now.fill, now.alpha, cairo_fill); }
            else if (op == 12) { drop_shadow(cr, &now, TRUE); draw_with(cr, now.stroke, now.alpha, stroke_path); }
            else { cairo_save(cr); cairo_set_operator(cr, CAIRO_OPERATOR_CLEAR); cairo_fill(cr); cairo_restore(cr); }
            cairo_new_path(cr);
            cairo_append_path(cr, path);
            cairo_path_destroy(path);
            break;
        }
        case 14: cairo_pattern_destroy(now.fill); now.fill = paint(in); break;
        case 15: cairo_pattern_destroy(now.stroke); now.stroke = paint(in); break;
        case 16: { float w = bn_f32(in); if (w > 0) cairo_set_line_width(cr, MIN(w, 1e4)); break; }
        case 17: { uint8_t c = bn_u8(in); cairo_set_line_cap(cr, c == 1 ? CAIRO_LINE_CAP_ROUND : c == 2 ? CAIRO_LINE_CAP_SQUARE : CAIRO_LINE_CAP_BUTT); break; }
        case 18: { uint8_t j = bn_u8(in); cairo_set_line_join(cr, j == 1 ? CAIRO_LINE_JOIN_ROUND : j == 2 ? CAIRO_LINE_JOIN_BEVEL : CAIRO_LINE_JOIN_MITER); break; }
        case 19: { float m = bn_f32(in); cairo_set_miter_limit(cr, CLAMP(m, 1, 100)); break; }
        case 20: {
            float offset = bn_f32(in);
            uint16_t count = bn_u16(in);
            double *d = g_new0(double, count + 1), sum = 0;
            for (int k = 0; k < count; k++) { float part = bn_f32(in); d[k] = MAX(part, 0); sum += d[k]; }
            cairo_set_dash(cr, d, sum > 0 ? count : 0, offset);
            g_free(d);
            break;
        }
        case 21: { float a = stated(in); if (a >= 0 && a <= 1) now.alpha = a; break; }
        case 22: { uint8_t b = bn_u8(in); if (b < G_N_ELEMENTS(blends)) cairo_set_operator(cr, blends[b]); break; }
        case 23: now.shadow_x = bn_f32(in); now.shadow_y = bn_f32(in); now.shadow_blur = bn_f32(in); now.shadow = bn_u32(in); break;
        case 24: now.font = bn_text_style(in); break;
        case 25: now.align_x = bn_u8(in); now.base_y = bn_u8(in); break;
        case 26: draw_text(cr, in, &now, text); break;
        case 27: draw_image(cr, in, &now); break;
        case 40: { double x = bn_f32(in), y = bn_f32(in); keep_near(cr, &x, &y); cairo_move_to(cr, x, y); break; }
        case 41: { float x = bn_f32(in), y = bn_f32(in); line_to(cr, x, y); break; }
        case 42: {
            float cx = bn_f32(in), cy = bn_f32(in), x = bn_f32(in), y = bn_f32(in);
            double x0 = cx, y0 = cy;
            if (cairo_has_current_point(cr)) cairo_get_current_point(cr, &x0, &y0);
            curve_to(cr, x0 + 2.0 / 3 * (cx - x0), y0 + 2.0 / 3 * (cy - y0), x + 2.0 / 3 * (cx - x), y + 2.0 / 3 * (cy - y), x, y);
            break;
        }
        case 43: { float v[6]; for (int k = 0; k < 6; k++) v[k] = bn_f32(in); curve_to(cr, v[0], v[1], v[2], v[3], v[4], v[5]); break; }
        case 44: {
            float x = bn_f32(in), y = bn_f32(in), r = bn_f32(in), a = bn_f32(in), b = bn_f32(in);
            add_arc(cr, x, y, r, a, b, bn_u8(in) != 0);
            break;
        }
        case 45: { float v[5]; for (int k = 0; k < 5; k++) v[k] = bn_f32(in); arc_to(cr, v[0], v[1], v[2], v[3], v[4]); break; }
        case 46: {
            float x = bn_f32(in), y = bn_f32(in), rx = bn_f32(in), ry = bn_f32(in), turn = bn_f32(in), a = bn_f32(in), b = bn_f32(in);
            uint8_t ccw = bn_u8(in);
            if (rx <= 0 || ry <= 0) break;
            cairo_matrix_t was;
            cairo_get_matrix(cr, &was);
            transform(cr, (cairo_matrix_t){rx * cos(turn), rx * sin(turn), -ry * sin(turn), ry * cos(turn), x, y});
            add_arc(cr, 0, 0, 1, a, b, ccw != 0);
            cairo_set_matrix(cr, &was);
            break;
        }
        case 47: add_rect(cr, rect(in)); break;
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
