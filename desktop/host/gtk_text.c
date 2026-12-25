// Ported in part from nsh crates/nsh-platform-linux/src/text.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
/* Text and pictures for the GTK host: fonts, attributes, layouts, sizes, and the style sheet of
 * text fields. */
#include "gtk_host.h"
#include <math.h>
#include <glib/gstdio.h>
#include <pango/pangofc-fontmap.h>

GdkRGBA bn_rgba(uint32_t c) {
    return (GdkRGBA){(float)(c >> 24) / 255, (float)((c >> 16) & 0xff) / 255, (float)((c >> 8) & 0xff) / 255, (float)(c & 0xff) / 255};
}

char *bn_dup(BnStr s) { return g_utf8_make_valid(s.p ? s.p : "", s.p ? s.len : 0); }

int bn_units(double x) { return (int)ceil(CLAMP(x, -2e6, 2e6) * PANGO_SCALE); }

static PangoContext *pango, *pango_ways[2];

PangoContext *bn_pango(void) {
    if (!pango) {
        /* A widget knows the font and rendering settings of the desktop. */
        GtkWidget *source = g_object_ref_sink(gtk_label_new(NULL));
        pango = gtk_widget_create_pango_context(source);
        pango_context_set_round_glyph_positions(pango, FALSE);
        pango_context_set_language(pango, bn_language());
        g_object_unref(source);
    }
    return pango;
}

void bn_pango_reset(void) { g_clear_object(&pango); g_clear_object(&pango_ways[0]); g_clear_object(&pango_ways[1]); }

static GPtrArray *own_fonts; /* the files that the app added, in order */

/* Gives GTK the system's fonts of now and the app's. The set of fonts in use is never changed, as Pango looks for fonts
 * in it on threads of its own; and GTK starts over with a new one when a font is installed, without the app's. */
gboolean bn_load_fonts(void) {
    PangoFontMap *all = pango_cairo_font_map_get_default();
    if (!own_fonts || !own_fonts->len || !PANGO_IS_FC_FONT_MAP(all)) return FALSE;
    FcConfig *now = FcInitLoadConfigAndFonts();
    if (!now) return FALSE;
    for (guint i = 0; i < own_fonts->len; i++) FcConfigAppFontAddFile(now, own_fonts->pdata[i]);
    pango_fc_font_map_set_config(PANGO_FC_FONT_MAP(all), now);
    FcConfigDestroy(now);
    return TRUE;
}

gboolean bn_add_font(const char *path) {
    char *whole = g_canonicalize_filename(path, NULL);
    if (!own_fonts) own_fonts = g_ptr_array_new_with_free_func(g_free);
    gboolean known = g_ptr_array_find_with_equal_func(own_fonts, whole, g_str_equal, NULL), good = FALSE;
    if (!known && g_file_test(whole, G_FILE_TEST_IS_REGULAR)) {
        FcFontSet *in = FcFontSetCreate();
        good = in && FcFileScan(in, NULL, NULL, NULL, (const FcChar8 *)whole, FcFalse) && in->nfont > 0;
        if (in) FcFontSetDestroy(in);
    }
    if (good) { g_ptr_array_add(own_fonts, whole); return TRUE; }
    if (!known) g_warning("there is no font in %s", path);
    g_free(whole);
    return FALSE;
}

static void add(PangoAttrList *list, PangoAttribute *a, guint from, guint to) {
    a->start_index = from;
    a->end_index = to;
    pango_attr_list_insert(list, a);
}

/* One without a size has the desktop's. How much larger the user wants it is for the core to say: it knows which texts
 * follow that, and what the app has set itself. */
static float size_of(BnTextStyle t) {
    if (t.size > 0) return t.size;
    const PangoFontDescription *font = pango_context_get_font_description(bn_pango());
    double size = (double)pango_font_description_get_size(font) / PANGO_SCALE;
    return (float)(pango_font_description_get_size_is_absolute(font) ? size / bn_text_scale() : size * 96 / 72);
}

static PangoFontDescription *font_of(BnTextStyle t) {
    PangoFontDescription *font = pango_font_description_new();
    int weight = t.weight;
    gboolean italic = t.italic;
    if (t.family.len) {
        char *family = bn_dup(t.family), *real = bn_real_families(family, &weight, &italic);
        pango_font_description_set_family(font, real ? real : family);
        g_free(real);
        g_free(family);
    }
    if (t.size > 0) pango_font_description_set_absolute_size(font, bn_units(CLAMP(t.size, BN_LEAST_LETTERS, BN_MOST_LETTERS)));
    else if (bn_text_scale() != 1) pango_font_description_set_absolute_size(font, bn_units((double)size_of(t)));
    if (weight) pango_font_description_set_weight(font, (PangoWeight)CLAMP(weight, 1, 1000));
    if (italic) pango_font_description_set_style(font, PANGO_STYLE_ITALIC);
    return font;
}

PangoAttrList *bn_text_attrs(BnTextStyle t, guint from, guint to, PangoAttrList *into) {
    PangoFontDescription *font = font_of(t);
    if (pango_font_description_get_set_fields(font)) add(into, pango_attr_font_desc_new(font), from, to);
    pango_font_description_free(font);
    if (t.color) {
        GdkRGBA c = bn_rgba(t.color);
        add(into, pango_attr_foreground_new((guint16)(c.red * 65535), (guint16)(c.green * 65535), (guint16)(c.blue * 65535)), from, to);
        if (c.alpha < 1) add(into, pango_attr_foreground_alpha_new((guint16)(c.alpha * 65535)), from, to);
    }
    if (t.bg) {
        GdkRGBA c = bn_rgba(t.bg);
        add(into, pango_attr_background_new((guint16)(c.red * 65535), (guint16)(c.green * 65535), (guint16)(c.blue * 65535)), from, to);
        if (c.alpha < 1) add(into, pango_attr_background_alpha_new((guint16)(c.alpha * 65535)), from, to);
    }
    if (t.line_height > 0) add(into, pango_attr_line_height_new_absolute(bn_units(MIN(t.line_height, 100000))), from, to);
    if (t.spacing != 0) add(into, pango_attr_letter_spacing_new(bn_units(CLAMP(t.spacing, -1000, 1000))), from, to);
    if (t.decoration & 1) add(into, pango_attr_underline_new(PANGO_UNDERLINE_SINGLE), from, to);
    if (t.decoration & 2) add(into, pango_attr_strikethrough_new(TRUE), from, to);
    if (t.text_case) {
        static const PangoTextTransform cases[] = {PANGO_TEXT_TRANSFORM_NONE, PANGO_TEXT_TRANSFORM_UPPERCASE, PANGO_TEXT_TRANSFORM_LOWERCASE, PANGO_TEXT_TRANSFORM_CAPITALIZE};
        add(into, pango_attr_text_transform_new(cases[t.text_case & 3]), from, to);
    }
    return into;
}

/* ---- letters that few texts have ---- */

/* A line that the host draws itself, since Pango knows neither its thickness nor its place: under the bytes
 * from `from` to `to` or through them. */
typedef struct { guint from, to; uint8_t decoration, form, offset; uint32_t color; float width, line_offset, size; } Rule;
/* The part of a text with the same shadows, drawn for itself: the letters of the others are clear in it. Without a
 * layout it is all of the text, which owns this and so cannot be held here. */
typedef struct { PangoLayout *layout; GskShadow *shadows; guint n; } Shade;
/* What a layout has that Pango knows nothing of. */
typedef struct {
    GArray *rules;      /* of Rule */
    GArray *shades;     /* of Shade; NULL if nothing has a shadow */
    PangoLayout *solid; /* the letters without colors, as a mask; made when it is asked for */
    int most;           /* only so many lines show; 0 for all */
    gboolean whole;     /* one line whatever the room, cut off where the box ends */
    float at;           /* where the lines are in a higher box */
    uint32_t selection; /* behind what is selected; 0 for the system's color */
    gboolean pretty;
    int fits, slack;    /* the width that `pretty` was worked out for, and by how much it is narrower */
} Extras;

static GQuark extras_key(void) { static GQuark q; if (!q) q = g_quark_from_static_string("bn-extras"); return q; }
static Extras *extras_of(PangoLayout *l) { return g_object_get_qdata(G_OBJECT(l), extras_key()); }

static void drop_shade(gpointer p) { Shade *s = p; g_clear_object(&s->layout); g_free(s->shadows); }

static void drop_extras(gpointer p) {
    Extras *e = p;
    g_array_unref(e->rules);
    if (e->shades) g_array_unref(e->shades);
    g_clear_object(&e->solid);
    g_free(e);
}

static Extras *need_extras(PangoLayout *l) {
    Extras *e = extras_of(l);
    if (e) return e;
    e = g_new0(Extras, 1);
    e->rules = g_array_new(FALSE, FALSE, sizeof(Rule));
    e->fits = -1;
    g_object_set_qdata_full(G_OBJECT(l), extras_key(), e, drop_extras);
    return e;
}

/* The features and axes as Pango and CSS write them: `"tnum" 1, "ss01" 1` for a style sheet, else `tnum=1`. A tag
 * has four letters, and nothing else gets through. */
static char *settings_of(BnIn list, int n, gboolean axes, gboolean css) {
    GString *s = g_string_new(NULL);
    for (int i = 0; i < n; i++) {
        BnFeature f = {0};
        BnAxis a = {0};
        if (axes) a = bn_axis(&list); else f = bn_feature(&list);
        BnStr tag = axes ? a.tag : f.tag;
        gboolean good = tag.len == 4;
        for (uint32_t k = 0; k < tag.len && good; k++) good = g_ascii_isalnum(tag.p[k]) || tag.p[k] == ' ';
        if (!good) continue;
        char number[G_ASCII_DTOSTR_BUF_SIZE];
        if (axes) g_ascii_formatd(number, sizeof number, "%.3f", a.value); else g_snprintf(number, sizeof number, "%u", f.value);
        if (css) g_string_append_printf(s, "%s\"%.4s\" %s", s->len ? ", " : "", tag.p, number);
        else g_string_append_printf(s, "%s%.4s=%s", s->len ? "," : "", tag.p, number);
    }
    return g_string_free(s, FALSE);
}

/* How high letters stand, in points, among others in the style `around`. */
static double raised(PangoContext *cx, const BnLetters *l, BnTextStyle own, BnTextStyle around) {
    double size = (double)size_of(around);
    switch (l->raise) {
    /* As browsers do it, in whole points. */
    case BN_RAISE_SUPER: return floor(size / 3) + 1;
    case BN_RAISE_SUB: return -(floor(size / 5) + 1);
    case BN_RAISE_POINTS: return (double)l->raise_by;
    case BN_RAISE_SHARE: return (double)(l->raise_by * (own.line_height > 0 ? own.line_height : 1.2f * size_of(own)));
    case BN_RAISE_TOP: case BN_RAISE_BOTTOM: case BN_RAISE_MIDDLE: {
        PangoFontDescription *a = font_of(own), *b = font_of(around);
        PangoFontMetrics *mine = pango_context_get_metrics(cx, a, NULL), *others = pango_context_get_metrics(cx, b, NULL);
        double up = pango_font_metrics_get_ascent(mine), down = pango_font_metrics_get_descent(mine), up_there = pango_font_metrics_get_ascent(others), down_there = pango_font_metrics_get_descent(others);
        pango_font_metrics_unref(mine);
        pango_font_metrics_unref(others);
        pango_font_description_free(a);
        pango_font_description_free(b);
        /* Half of an x is about a quarter of the size. */
        return l->raise == BN_RAISE_TOP ? (up_there - up) / PANGO_SCALE : l->raise == BN_RAISE_BOTTOM ? (down - down_there) / PANGO_SCALE : size / 4 - (up - down) / 2 / PANGO_SCALE;
    }
    default: return 0;
    }
}

/* What Pango can do of the letters. */
static void add_letters(PangoContext *cx, PangoAttrList *into, const BnLetters *l, BnTextStyle own, BnTextStyle around, guint from, guint to) {
    if (l->lang.len) {
        char *tag = bn_dup(l->lang);
        add(into, pango_attr_language_new(bn_language_of(tag)), from, to);
        g_free(tag);
    }
    if (l->n_features) {
        char *f = settings_of(l->features, l->n_features, FALSE, FALSE);
        if (*f) add(into, pango_attr_font_features_new(f), from, to);
        g_free(f);
    }
    if (l->n_axes) {
        char *v = settings_of(l->axes, l->n_axes, TRUE, FALSE);
        PangoFontDescription *font = font_of(own);
        pango_font_description_set_variations(font, v);
        if (*v) add(into, pango_attr_font_desc_new(font), from, to);
        pango_font_description_free(font);
        g_free(v);
    }
    double rise = raised(cx, l, own, around);
    if (rise != 0) add(into, pango_attr_rise_new(bn_units(CLAMP(rise, -1000, 1000))), from, to);
    /* No opacity at all would mean that nothing is said. */
    if (l->clear) add(into, pango_attr_foreground_alpha_new(1), from, to);
}

static gboolean is_paint(PangoAttribute *a, gpointer data) {
    (void)data;
    switch ((int)a->klass->type) {
    case PANGO_ATTR_FOREGROUND: case PANGO_ATTR_FOREGROUND_ALPHA: case PANGO_ATTR_BACKGROUND: case PANGO_ATTR_BACKGROUND_ALPHA:
    case PANGO_ATTR_UNDERLINE: case PANGO_ATTR_STRIKETHROUGH: return TRUE;
    default: return FALSE;
    }
}

/* A copy in which the letters outside of `from` to `to` are clear. */
static PangoLayout *only(PangoLayout *l, guint from, guint to) {
    PangoLayout *copy = pango_layout_copy(l);
    PangoAttrList *attrs = pango_attr_list_copy(pango_layout_get_attributes(l));
    if (from) { add(attrs, pango_attr_foreground_alpha_new(1), 0, from); add(attrs, pango_attr_background_alpha_new(1), 0, from); }
    add(attrs, pango_attr_foreground_alpha_new(1), to, G_MAXUINT);
    add(attrs, pango_attr_background_alpha_new(1), to, G_MAXUINT);
    pango_layout_set_attributes(copy, attrs);
    pango_attr_list_unref(attrs);
    return copy;
}

/* The shadows of a part of the text. Parts with none are together in the first shade. */
typedef struct { guint from, to; BnIn list; int n; } Cast;

static void make_shades(PangoLayout *l, Extras *e, GArray *casts, guint end) {
    e->shades = g_array_new(FALSE, FALSE, sizeof(Shade));
    g_array_set_clear_func(e->shades, drop_shade);
    Shade rest = {pango_layout_copy(l), NULL, 0};
    PangoAttrList *attrs = pango_attr_list_copy(pango_layout_get_attributes(l));
    for (guint i = 0; i < casts->len; i++) {
        Cast *c = &g_array_index(casts, Cast, i);
        guint from = c->from, to = c->to;
        /* Neighbors with the same shadows make one. */
        while (i + 1 < casts->len) {
            Cast *next = &g_array_index(casts, Cast, i + 1);
            size_t bytes = (size_t)c->n * 16;
            if (next->from != to || next->n != c->n || memcmp(next->list.p, c->list.p, bytes) != 0) break;
            to = next->to;
            i++;
        }
        Shade s = {from == 0 && to == end ? NULL : only(l, from, to), g_new(GskShadow, c->n), (guint)c->n};
        BnIn in = c->list;
        /* The first is on top, and GSK draws the last on top. Its blur is twice the deviation, as here. */
        for (int k = c->n - 1; k >= 0; k--) { BnShadow x = bn_letter_shadow(&in); s.shadows[k] = (GskShadow){bn_rgba(x.color), CLAMP(x.x, -1000, 1000), CLAMP(x.y, -1000, 1000), CLAMP(x.blur, 0, 200)}; }
        g_array_append_val(e->shades, s);
        add(attrs, pango_attr_foreground_alpha_new(1), from, to);
        add(attrs, pango_attr_background_alpha_new(1), from, to);
        if (from == 0 && to == end) g_clear_object(&rest.layout);
    }
    if (rest.layout) { pango_layout_set_attributes(rest.layout, attrs); g_array_prepend_val(e->shades, rest); }
    pango_attr_list_unref(attrs);
}

/* ---- layouts ---- */

static void drop_link(gpointer l) { g_free(((BnLink *)l)->url); }

/* A context for texts that run to one side whatever is in them. */
static PangoContext *one_way(uint8_t runs) {
    if (!pango_ways[runs - 1]) {
        GtkWidget *source = g_object_ref_sink(gtk_label_new(NULL));
        PangoContext *cx = gtk_widget_create_pango_context(source);
        pango_context_set_round_glyph_positions(cx, FALSE);
        pango_context_set_language(cx, bn_language());
        pango_context_set_base_dir(cx, runs == 2 ? PANGO_DIRECTION_RTL : PANGO_DIRECTION_LTR);
        g_object_unref(source);
        pango_ways[runs - 1] = cx;
    }
    return pango_ways[runs - 1];
}

typedef struct { guint from, to; BnTextStyle style; } Span;

/* Reads what stands behind the spans. */
static void read_more(PangoLayout *l, PangoAttrList *attrs, BnIn *in, const BnText *t, const Span *spans) {
    BnTextMore m = bn_text_more(in);
    PangoContext *cx = pango_layout_get_context(l);
    if (!t->wrap || t->lines) {
        if (m.cut == BN_CUT_START) pango_layout_set_ellipsize(l, PANGO_ELLIPSIZE_START);
        if (m.cut == BN_CUT_MIDDLE) pango_layout_set_ellipsize(l, PANGO_ELLIPSIZE_MIDDLE);
        if (m.cut == BN_CUT_CLIP) {
            pango_layout_set_ellipsize(l, PANGO_ELLIPSIZE_NONE);
            pango_layout_set_height(l, -1);
            need_extras(l)->most = t->wrap ? (int)MIN(t->lines, 1000000) : 1;
            need_extras(l)->whole = !t->wrap;
        }
    }
    if (m.at != 0) need_extras(l)->at = CLAMP(m.at, 0, 1);
    GArray *casts = g_array_new(FALSE, FALSE, sizeof(Cast));
    for (int i = 0; i < m.n && !in->bad; i++) {
        uint32_t k = bn_u32(in);
        BnLetters x = bn_letters(in);
        if (in->bad || k >= t->spans) break;
        Span s = spans[k];
        /* Letters are raised over those that are not. */
        BnTextStyle around = spans[0].style;
        for (uint32_t j = 0; j < t->spans && k == 0; j++) if (spans[j].style.size > s.style.size) { around = spans[j].style; break; }
        add_letters(cx, attrs, &x, s.style, around, s.from, s.to);
        if (x.lined && s.style.decoration & 3) {
            Rule r = {s.from, s.to, s.style.decoration & 3, x.line_form, x.offset, x.line_color, MIN(x.line_width, 1000), CLAMP(x.line_offset, -1000, 1000), size_of(s.style)};
            g_array_append_val(need_extras(l)->rules, r);
            /* The host draws them. */
            add(attrs, pango_attr_underline_new(PANGO_UNDERLINE_NONE), s.from, s.to);
            add(attrs, pango_attr_strikethrough_new(FALSE), s.from, s.to);
        }
        if (x.n_shadows && s.to > s.from) { Cast c = {s.from, s.to, x.shadows, x.n_shadows}; g_array_append_val(casts, c); }
        if (x.indent != 0 && s.from == 0) pango_layout_set_indent(l, bn_units(CLAMP(x.indent, -10000, 10000)));
        if (x.selection) need_extras(l)->selection = x.selection;
        if (x.pretty) need_extras(l)->pretty = TRUE;
    }
    for (int n = bn_more(in) ? bn_u16(in) : 0; n > 0 && !in->bad; n--) {
        BnHole h = bn_hole(in);
        if (in->bad || h.span >= t->spans) break;
        /* Its middle goes where the middle of the letters is. */
        PangoFontDescription *font = font_of(spans[h.span].style);
        PangoFontMetrics *m = pango_context_get_metrics(cx, font, NULL);
        double high = CLAMP((double)h.h, 0, 1e5), up = high / 2 + (double)(pango_font_metrics_get_ascent(m) - pango_font_metrics_get_descent(m)) / 2 / PANGO_SCALE;
        PangoRectangle r = {0, -bn_units(up), bn_units(CLAMP((double)h.w, 0, 1e5)), bn_units(high)};
        add(attrs, pango_attr_shape_new(&r, &r), spans[h.span].from, spans[h.span].to);
        pango_font_metrics_unref(m);
        pango_font_description_free(font);
    }
    pango_layout_set_attributes(l, attrs);
    if (casts->len && !in->bad) make_shades(l, need_extras(l), casts, (guint)strlen(pango_layout_get_text(l)));
    g_array_unref(casts);
}

/* The width that keeps a word from being alone on the last line, or `width`. */
static int pretty_width(PangoLayout *l, int width) {
    pango_layout_set_width(l, width);
    int lines = pango_layout_get_line_count(l);
    if (lines < 2 || pango_layout_is_ellipsized(l)) return width;
    for (int k = 0; k <= 12; k++) {
        int w = width - width / 32 * k;
        pango_layout_set_width(l, w);
        if (pango_layout_get_line_count(l) != lines) break;
        PangoLayoutLine *last = pango_layout_get_line_readonly(l, lines - 1);
        const char *text = pango_layout_get_text(l) + pango_layout_line_get_start_index(last);
        int n = pango_layout_line_get_length(last);
        while (n > 0 && text[n - 1] == ' ') n--;
        /* A last line that starts a paragraph is one word by itself. */
        if (memchr(text, ' ', (size_t)n) || (text > pango_layout_get_text(l) && text[-1] == '\n')) return w;
    }
    return width;
}

static void set_width(PangoLayout *l, int width) {
    Extras *e = extras_of(l);
    if (e && e->whole) return;
    if (!e) { pango_layout_set_width(l, width); return; }
    if (e->pretty && e->fits != width) {
        int narrow = pretty_width(l, width);
        e->slack = width - narrow;
        e->fits = width;
        width = narrow;
    } else if (e->pretty) width -= e->slack;
    pango_layout_set_width(l, width);
    if (e->solid) pango_layout_set_width(e->solid, width);
    for (guint i = 0; e->shades && i < e->shades->len; i++) {
        PangoLayout *part = g_array_index(e->shades, Shade, i).layout;
        if (part) pango_layout_set_width(part, width);
    }
}

float bn_largest_letters(const uint8_t *bytes, size_t len, uint32_t kind) {
    BnIn in = {bytes, bytes + len, 0};
    float most = 0;
    if (kind == BN_KIND_CONTROL) most = size_of((BnTextStyle){0});
    if (kind == BN_KIND_INPUT) most = size_of(bn_field(&in).style);
    BnText t = {0};
    if (kind == BN_KIND_TEXT) t = bn_text(&in);
    for (uint32_t i = 0; i < t.spans && !in.bad; i++) { float one = size_of(bn_span(&in).style); most = MAX(most, one); }
    return MIN(most, BN_MOST_LETTERS);
}

PangoLayout *bn_text_layout(BnIn *in, BnText *head, double width, GArray **links) {
    BnText t = bn_text(in);
    if (head) *head = t;
    PangoAttrList *attrs = pango_attr_list_new();
    GString *all = g_string_new(NULL);
    GArray *spans = g_array_new(FALSE, TRUE, sizeof(Span));
    for (uint32_t i = 0; i < t.spans && !in->bad; i++) {
        BnSpan s = bn_span(in);
        guint from = (guint)all->len;
        char *text = bn_dup(s.text);
        g_string_append(all, text);
        g_free(text);
        bn_text_attrs(s.style, from, (guint)all->len, attrs);
        Span at = {from, (guint)all->len, s.style};
        g_array_append_val(spans, at);
        if (links && s.link.len) {
            if (!*links) {
                *links = g_array_new(FALSE, FALSE, sizeof(BnLink));
                g_array_set_clear_func(*links, drop_link);
            }
            BnLink k = {from, (guint)all->len, bn_dup(s.link)};
            g_array_append_val(*links, k);
        }
    }
    PangoLayout *l = pango_layout_new(bn_pango());
    pango_layout_set_text(l, all->str, (int)all->len);
    pango_layout_set_attributes(l, attrs);
    pango_layout_set_wrap(l, PANGO_WRAP_WORD_CHAR);
    if (!t.wrap || t.lines) {
        pango_layout_set_ellipsize(l, PANGO_ELLIPSIZE_END);
        /* A negative height counts lines. */
        pango_layout_set_height(l, t.wrap ? -(int)MIN(t.lines, 1000000) : -1);
    }
    uint8_t runs = 0;
    /* The sides are those of the window. Pango turns them around itself where the text runs the other way,
     * so they are given the wrong way round then. The first paragraph decides. */
    gboolean rtl = gtk_widget_get_default_direction() == GTK_TEXT_DIR_RTL;
    if (bn_more(in) && spans->len == t.spans) {
        BnIn look = *in;
        BnTextMore m = bn_text_more(&look);
        for (int i = 0; i < m.n && !look.bad; i++) { bn_u32(&look); BnLetters x = bn_letters(&look); if (x.runs) runs = x.runs; }
    }
    if (runs) {
        PangoLayout *other = pango_layout_new(one_way(runs));
        pango_layout_set_text(other, all->str, (int)all->len);
        pango_layout_set_wrap(other, PANGO_WRAP_WORD_CHAR);
        pango_layout_set_ellipsize(other, pango_layout_get_ellipsize(l));
        pango_layout_set_height(other, pango_layout_get_height(l));
        pango_layout_set_auto_dir(other, FALSE);
        g_object_unref(l);
        l = other;
    }
G_GNUC_BEGIN_IGNORE_DEPRECATIONS /* the only one that needs no layout for it */
    PangoDirection way = runs == 1 ? PANGO_DIRECTION_LTR : runs == 2 ? PANGO_DIRECTION_RTL : pango_find_base_dir(all->str, -1);
G_GNUC_END_IGNORE_DEPRECATIONS
    if (way == (rtl ? PANGO_DIRECTION_LTR : PANGO_DIRECTION_RTL)) rtl = !rtl;
    PangoAlignment start = rtl ? PANGO_ALIGN_RIGHT : PANGO_ALIGN_LEFT, end = rtl ? PANGO_ALIGN_LEFT : PANGO_ALIGN_RIGHT;
    pango_layout_set_alignment(l, t.align == BN_ALIGN_CENTER ? PANGO_ALIGN_CENTER : t.align == BN_ALIGN_END ? end : start);
    pango_layout_set_justify(l, t.align == BN_ALIGN_JUSTIFY);
    /* Last, as parts of the text are copies of the whole. */
    if (bn_more(in) && spans->len == t.spans) read_more(l, attrs, in, &t, (const Span *)(void *)spans->data);
    else pango_layout_set_attributes(l, attrs);
    g_array_unref(spans);
    pango_attr_list_unref(attrs);
    g_string_free(all, TRUE);
    if (width >= 0 && width < 1e6) set_width(l, bn_units(width));
    return l;
}

/* How far a text whose lines are as long as they are starts from the left edge of `room`, or one that was made
 * narrower than that. */
static float shift(PangoLayout *l, float room) {
    PangoAlignment side = pango_layout_get_alignment(l);
    gboolean set = pango_layout_get_width(l) >= 0, rtl = pango_layout_line_get_resolved_direction(pango_layout_get_line_readonly(l, 0)) == PANGO_DIRECTION_RTL;
    if (side != PANGO_ALIGN_CENTER && rtl != (gtk_widget_get_default_direction() == GTK_TEXT_DIR_RTL)) side = side == PANGO_ALIGN_LEFT ? PANGO_ALIGN_RIGHT : PANGO_ALIGN_LEFT;
    Extras *e = extras_of(l);
    if (set && !(e && e->slack)) return 0; /* Pango has it in place */
    PangoRectangle r;
    pango_layout_get_extents(l, NULL, &r);
    float spare = set ? (float)e->slack / PANGO_SCALE : room - (float)r.width / PANGO_SCALE;
    /* A text that is too long runs over at its end. */
    if (spare < 0) return rtl ? spare : 0;
    return side == PANGO_ALIGN_LEFT ? 0 : side == PANGO_ALIGN_CENTER ? spare / 2 : spare;
}

/* How high the lines are that show. */
static double height_of(PangoLayout *l) {
    Extras *e = extras_of(l);
    PangoRectangle r;
    if (e && e->most && pango_layout_get_line_count(l) > e->most) {
        int y0 = 0, y1 = 0;
        PangoLayoutIter *i = pango_layout_get_iter(l);
        for (int k = 1; k < e->most && pango_layout_iter_next_line(i); k++) {}
        pango_layout_iter_get_line_yrange(i, &y0, &y1);
        pango_layout_iter_free(i);
        return (double)y1 / PANGO_SCALE;
    }
    pango_layout_get_extents(l, NULL, &r);
    return (double)r.height / PANGO_SCALE;
}

gboolean bn_is_line_shown(PangoLayout *l, double y) { return y < height_of(l); }

graphene_point_t bn_text_fit(PangoLayout *l, graphene_rect_t inside) {
    if (pango_layout_get_width(l) >= 0) set_width(l, bn_units((double)inside.size.width + BN_HAIR));
    Extras *e = extras_of(l);
    float down = e && e->at > 0 ? MAX(inside.size.height - (float)height_of(l), 0) * e->at : 0;
    return GRAPHENE_POINT_INIT(inside.origin.x + shift(l, inside.size.width), inside.origin.y + down);
}

/* ---- drawing ---- */

/* A line under letters or through them, `t` thick, with its middle at `y`. */
static void add_rule(GtkSnapshot *snap, const Rule *r, float x0, float x1, float y, float t, const GdkRGBA *c) {
    if (x1 <= x0) return;
    GskPathBuilder *b = gsk_path_builder_new();
    int lines = r->form == BN_FORM_DOUBLE ? 2 : 1;
    for (int i = 0; i < lines; i++) {
        float at = y + (float)i * 2 * t;
        gsk_path_builder_move_to(b, x0, at);
        if (r->form != BN_FORM_WAVY) { gsk_path_builder_line_to(b, x1, at); continue; }
        /* Half a wave goes up, the other down. */
        float half = MAX(2 * t, 2), high = MAX(1.5f * t, 1.5f);
        for (float x = x0, up = -1; x < x1; x += half, up = -up) gsk_path_builder_quad_to(b, x + half / 2, at + 2 * up * high / 1.5f, x + half, at);
    }
    GskPath *path = gsk_path_builder_free_to_path(b);
    GskStroke *stroke = gsk_stroke_new(t);
    if (r->form == BN_FORM_DOTTED) { gsk_stroke_set_line_cap(stroke, GSK_LINE_CAP_ROUND); gsk_stroke_set_dash(stroke, (float[]){0, 2 * t}, 2); }
    if (r->form == BN_FORM_DASHED) gsk_stroke_set_dash(stroke, (float[]){3 * t, 2 * t}, 2);
    if (r->form == BN_FORM_WAVY) gtk_snapshot_push_clip(snap, &GRAPHENE_RECT_INIT(x0, y - 100, x1 - x0, 200));
    gtk_snapshot_append_stroke(snap, path, stroke, c);
    if (r->form == BN_FORM_WAVY) gtk_snapshot_pop(snap);
    gsk_stroke_free(stroke);
    gsk_path_unref(path);
}

/* The lines under letters, or those through them, which are over them. */
static void add_rules(GtkSnapshot *snap, PangoLayout *l, const Extras *e, uint8_t which, const GdkRGBA *ink) {
    if (!e->rules->len) return;
    PangoLayoutIter *i = pango_layout_get_iter(l);
    do {
        PangoLayoutLine *in = pango_layout_iter_get_line_readonly(i);
        float baseline = (float)pango_layout_iter_get_baseline(i) / PANGO_SCALE;
        for (guint k = 0; k < e->rules->len; k++) {
            const Rule *r = &g_array_index(e->rules, Rule, k);
            int from = MAX((int)r->from, pango_layout_line_get_start_index(in)), to = MIN((int)r->to, pango_layout_line_get_start_index(in) + pango_layout_line_get_length(in));
            if (!(r->decoration & which) || from >= to) continue;
            GdkRGBA c = r->color ? bn_rgba(r->color) : *ink;
            float t = r->width > 0 ? r->width : r->size / 16, y;
            /* Where browsers put it, whatever the font says. */
            if (which == 1) y = baseline + (r->offset ? r->line_offset : MAX(ceilf(t / 2), 1)) + t / 2;
            else y = baseline - r->size * 0.3f;
            int *ranges, n;
            pango_layout_line_get_x_ranges(in, from, to, &ranges, &n);
            for (int x = 0; x < n; x++) add_rule(snap, r, (float)ranges[2 * x] / PANGO_SCALE, (float)ranges[2 * x + 1] / PANGO_SCALE, y, t, &c);
            g_free(ranges);
        }
    } while (pango_layout_iter_next_line(i));
    pango_layout_iter_free(i);
}

void bn_add_text(GtkSnapshot *snap, PangoLayout *l, graphene_point_t at, graphene_rect_t inside, const GdkRGBA *ink) {
    Extras *e = extras_of(l);
    gboolean cuts = e && e->most;
    if (cuts) gtk_snapshot_push_clip(snap, &GRAPHENE_RECT_INIT(inside.origin.x, at.y, inside.size.width, MIN((float)height_of(l), inside.origin.y + inside.size.height - at.y)));
    gtk_snapshot_save(snap);
    gtk_snapshot_translate(snap, &at);
    if (e) add_rules(snap, l, e, 1, ink);
    if (e && e->shades) {
        PangoRectangle r;
        pango_layout_get_pixel_extents(l, NULL, &r);
        /* A shadow has to know where it ends: see bn_push_filters. */
        gtk_snapshot_push_clip(snap, &GRAPHENE_RECT_INIT((float)r.x - 1000, (float)r.y - 1000, (float)MIN(r.width, 14000) + 2000, (float)MIN(r.height, 14000) + 2000));
        for (guint i = 0; i < e->shades->len; i++) {
            Shade *s = &g_array_index(e->shades, Shade, i);
            if (s->n) gtk_snapshot_push_shadow(snap, s->shadows, s->n);
            gtk_snapshot_append_layout(snap, s->layout ? s->layout : l, ink);
            if (s->n) gtk_snapshot_pop(snap);
        }
        gtk_snapshot_pop(snap);
    } else gtk_snapshot_append_layout(snap, l, ink);
    if (e) add_rules(snap, l, e, 2, ink);
    gtk_snapshot_restore(snap);
    if (cuts) gtk_snapshot_pop(snap);
}

void bn_add_letters(GtkSnapshot *snap, PangoLayout *l, graphene_point_t at) {
    Extras *e = need_extras(l);
    if (!e->solid) {
        e->solid = pango_layout_copy(l);
        PangoAttrList *attrs = pango_attr_list_copy(pango_layout_get_attributes(l)), *paint = pango_attr_list_filter(attrs, is_paint, NULL);
        if (paint) pango_attr_list_unref(paint);
        pango_layout_set_attributes(e->solid, attrs);
        pango_attr_list_unref(attrs);
    }
    GdkRGBA full = {0, 0, 0, 1};
    gtk_snapshot_save(snap);
    gtk_snapshot_translate(snap, &at);
    gtk_snapshot_append_layout(snap, e->solid, &full);
    gtk_snapshot_restore(snap);
}

uint32_t bn_selection_of(PangoLayout *l) { Extras *e = extras_of(l); return e ? e->selection : 0; }
float bn_text_at(PangoLayout *l) { Extras *e = extras_of(l); return e ? e->at : 0; }

gboolean bn_is_drawn_over(PangoLayout *l) { Extras *e = extras_of(l); return e && (e->rules->len || e->shades); }

PangoAttrList *bn_clear_attrs(PangoLayout *l) {
    PangoAttrList *attrs = pango_attr_list_copy(pango_layout_get_attributes(l));
    add(attrs, pango_attr_foreground_alpha_new(1), 0, G_MAXUINT);
    add(attrs, pango_attr_background_alpha_new(1), 0, G_MAXUINT);
    return attrs;
}

/* ---- sizes ---- */

static void sizes_of(PangoLayout *l, double *w, double *h, double *baseline) {
    PangoRectangle r;
    pango_layout_get_extents(l, NULL, &r);
    *w = ceil((double)r.width / PANGO_SCALE);
    *h = ceil(height_of(l));
    *baseline = (double)pango_layout_get_baseline(l) / PANGO_SCALE;
}

/* The widest space that a style puts between letters. Pango breaks a line that has no room for one behind
 * its last letter, too, though it does not count it in the width of the line. */
static double letter_spacing(PangoLayout *l) {
    PangoAttrList *attrs = pango_layout_get_attributes(l);
    GSList *all = attrs ? pango_attr_list_get_attributes(attrs) : NULL;
    int most = 0;
    for (GSList *a = all; a; a = a->next) if (((PangoAttribute *)a->data)->klass->type == PANGO_ATTR_LETTER_SPACING) most = MAX(most, ((PangoAttrInt *)a->data)->value);
    g_slist_free_full(all, (GDestroyNotify)pango_attribute_destroy);
    return (double)most / PANGO_SCALE;
}

void bn_measure(uint32_t kind, const uint8_t *bytes, size_t len, double w, double h, double room_w, double *out, size_t cap) {
    if (cap < 3) return;
    out[0] = out[1] = out[2] = 0;
    if (!gtk_init_check()) return;
    BnIn in = {bytes, bytes + len, 0};
    double mw = 0, mh = 0, baseline = 0;
    double width = w >= 0 ? w : room_w;
    if (kind == BN_KIND_TEXT) {
        PangoLayout *l = bn_text_layout(&in, NULL, width, NULL);
        sizes_of(l, &mw, &mh, &baseline);
        double wide = ceil(mw + letter_spacing(l));
        Extras *e = extras_of(l);
        mw = width < 0 ? wide : e && e->whole ? MIN(wide, width) : MAX(mw, MIN(wide, width));
        g_object_unref(l);
    } else if (kind == BN_KIND_INPUT) {
        BnField f = bn_field(&in);
        PangoLayout *l = pango_layout_new(bn_pango());
        PangoAttrList *attrs = bn_text_attrs(f.style, 0, G_MAXUINT, pango_attr_list_new());
        f.letters.raise = f.letters.clear = 0;
        add_letters(bn_pango(), attrs, &f.letters, f.style, f.style, 0, G_MAXUINT);
        pango_layout_set_attributes(l, attrs);
        pango_attr_list_unref(attrs);
        /* A line that ends in nothing still has the height of its font. */
        char *text = f.multiline && f.text.len ? bn_dup(f.text) : g_strdup("X");
        pango_layout_set_text(l, text, -1);
        g_free(text);
        if (f.multiline) {
            pango_layout_set_wrap(l, PANGO_WRAP_WORD_CHAR);
            if (width >= 0 && width < 1e6) pango_layout_set_width(l, bn_units(width));
        }
        sizes_of(l, &mw, &mh, &baseline);
        mw = 160;
        g_object_unref(l);
    } else if (kind == BN_KIND_IMAGE) {
        BnImage i = bn_image(&in);
        char *uri = bn_dup(i.uri);
        GdkTexture *t = bn_texture(uri);
        if (t) {
            mw = gdk_texture_get_width(t) / (i.density > 0 ? i.density : 1);
            mh = gdk_texture_get_height(t) / (i.density > 0 ? i.density : 1);
            if (w >= 0 && h < 0 && mw > 0) mh = mh * w / mw;
            else if (h >= 0 && w < 0 && mh > 0) mw = mw * h / mh;
            g_object_unref(t);
        }
        g_free(uri);
    } else if (kind == BN_KIND_CONTROL) {
        bn_measure_control(bn_control(&in), &mw, &mh, &baseline);
    }
    out[0] = w >= 0 ? w : mw;
    out[1] = h >= 0 ? h : mh;
    out[2] = baseline;
}

/* ---- the style sheet of text fields ---- */

/* GTK's text widgets take their looks from CSS. Fields that look alike share a rule, and rules that
 * nothing uses are dropped once there are many. */
struct BnRule { char *name, *css; guint uses; };
/* Stands in `css` for the class of the rule. */
#define SELF "\001"

static GHashTable *rules; /* css -> BnRule */
static GtkCssProvider *sheet;
static const guint most_unused = 64;

static gboolean is_unused(gpointer css, gpointer rule, gpointer data) {
    (void)css, (void)data;
    return ((BnRule *)rule)->uses == 0;
}

/* GTK keeps every class name it has ever seen, so the names of rules that are gone are used again. */
static GPtrArray *free_names;

static void drop_rule(gpointer r) {
    BnRule *rule = r;
    g_ptr_array_add(free_names, rule->name);
    g_free(rule->css);
    g_free(rule);
}

/* Family names in quotes, unless they are one of CSS's own. */
static void add_families(GString *css, BnStr family) {
    char *all = bn_dup(family), **names = g_strsplit(all, ",", -1);
    g_string_append(css, "font-family: ");
    for (int i = 0; names[i]; i++) {
        char *name = g_strstrip(names[i]);
        gboolean known = !strcmp(name, "serif") || !strcmp(name, "sans-serif") || !strcmp(name, "monospace") || !strcmp(name, "cursive") || !strcmp(name, "fantasy") || !strcmp(name, "system-ui");
        g_string_append(css, i ? ", " : "");
        if (known) { g_string_append(css, name); continue; }
        g_string_append_c(css, '"');
        for (const char *p = name; *p; p++) if (*p != '"' && *p != '\\' && (guchar)*p >= ' ') g_string_append_c(css, *p);
        g_string_append_c(css, '"');
    }
    g_string_append(css, "; ");
    g_strfreev(names);
    g_free(all);
}

static void add_px(GString *css, const char *name, double x) {
    char n[G_ASCII_DTOSTR_BUF_SIZE]; /* with a point, whatever the locale */
    g_string_append_printf(css, "%s: %spx; ", name, g_ascii_formatd(n, sizeof n, "%.3f", x));
}

/* The name again and again wins over the rules of the theme and of the host. */
static void add_selection(GString *css, uint32_t color) {
    g_string_append_printf(css, "\001\001\001 selection, \001\001\001 selection:focus-within { background-color: #%08x; color: inherit; }\n", color);
}

static char *css_of(BnTextStyle t, const BnLetters *l, uint32_t hint) {
    GString *css = g_string_new(SELF ", " SELF " text { ");
    if (t.color) g_string_append_printf(css, "color: #%08x; ", t.color);
    if (l->caret || t.color) g_string_append_printf(css, "caret-color: #%08x; ", l->caret ? l->caret : t.color | 0xff);
    if (t.family.len) add_families(css, t.family);
    if (t.size > 0 || bn_text_scale() != 1) add_px(css, "font-size", CLAMP(size_of(t), BN_LEAST_LETTERS, BN_MOST_LETTERS));
    if (t.weight) g_string_append_printf(css, "font-weight: %d; ", CLAMP(t.weight, 1, 1000));
    if (t.italic) g_string_append(css, "font-style: italic; ");
    if (t.line_height > 0) add_px(css, "line-height", MIN(t.line_height, 100000));
    if (t.spacing != 0) add_px(css, "letter-spacing", CLAMP(t.spacing, -1000, 1000));
    if (t.decoration & 3) g_string_append_printf(css, "text-decoration-line:%s%s; ", t.decoration & 1 ? " underline" : "", t.decoration & 2 ? " line-through" : "");
    /* GTK has no dots and dashes under letters, and no thickness. */
    if (l->lined && l->line_color) g_string_append_printf(css, "text-decoration-color: #%08x; ", l->line_color);
    if (l->lined && (l->line_form == BN_FORM_DOUBLE || l->line_form == BN_FORM_WAVY)) g_string_append_printf(css, "text-decoration-style: %s; ", l->line_form == BN_FORM_DOUBLE ? "double" : "wavy");
    if (t.text_case) g_string_append_printf(css, "text-transform: %s; ", t.text_case == 1 ? "uppercase" : t.text_case == 2 ? "lowercase" : "capitalize");
    char *features = settings_of(l->features, l->n_features, FALSE, TRUE), *axes = settings_of(l->axes, l->n_axes, TRUE, TRUE);
    if (*features) g_string_append_printf(css, "font-feature-settings: %s; ", features);
    if (*axes) g_string_append_printf(css, "font-variation-settings: %s; ", axes);
    g_free(features);
    g_free(axes);
    BnIn in = l->shadows;
    for (int i = 0; i < l->n_shadows; i++) {
        BnShadow s = bn_letter_shadow(&in);
        g_string_append_printf(css, "%s%dpx %dpx %dpx #%08x", i ? ", " : "text-shadow: ", (int)lroundf(CLAMP(s.x, -1000, 1000)), (int)lroundf(CLAMP(s.y, -1000, 1000)), (int)lroundf(CLAMP(s.blur, 0, 200)), s.color);
    }
    if (l->n_shadows) g_string_append(css, "; ");
    g_string_append_printf(css, "}\n" SELF " > placeholder { color: #%08x; opacity: 1; }\n", hint);
    if (l->selection) add_selection(css, l->selection);
    return g_string_free(css, FALSE);
}

static void load_sheet(void) {
    GString *all = g_string_new("window.bn-clear { background: none; }\n.bn-plain, .bn-plain text { background: none; } .bn-plain { padding: 0; min-height: 0; }\n"
        /* Words that can only be read have a caret for the keyboard alone. */
        ".bn-read:not(:focus-visible) { caret-color: transparent; }\n"
        /* Themes show what is selected in a line only inside an entry of GTK's. */
        ".bn-plain > selection { background-color: rgba(141, 141, 141, 0.5); } .bn-plain > selection:focus-within { background-color: alpha(@theme_selected_bg_color, 0.3); }\n");
    GHashTableIter i;
    gpointer r;
    g_hash_table_iter_init(&i, rules);
    while (g_hash_table_iter_next(&i, NULL, &r)) {
        BnRule *rule = r;
        for (const char *p = rule->css; *p; p++) {
            if (*p == *SELF) g_string_append_printf(all, ".%s", rule->name);
            else g_string_append_c(all, *p);
        }
    }
    if (!sheet) {
        sheet = gtk_css_provider_new();
        gtk_style_context_add_provider_for_display(gdk_display_get_default(), GTK_STYLE_PROVIDER(sheet), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    }
    gtk_css_provider_load_from_string(sheet, all->str);
    g_string_free(all, TRUE);
}

void bn_need_sheet(void) {
    if (rules) return;
    rules = g_hash_table_new_full(g_str_hash, g_str_equal, NULL, drop_rule);
    free_names = g_ptr_array_new();
    load_sheet();
}

static BnRule *rule_for(char *css) {
    static guint count;
    bn_need_sheet();
    BnRule *rule = g_hash_table_lookup(rules, css);
    if (rule) { g_free(css); return rule; }
    guint unused = 0;
    GHashTableIter i;
    gpointer r;
    g_hash_table_iter_init(&i, rules);
    while (g_hash_table_iter_next(&i, NULL, &r)) unused += ((BnRule *)r)->uses == 0;
    if (unused >= most_unused) g_hash_table_foreach_remove(rules, is_unused, NULL);
    rule = g_new0(BnRule, 1);
    rule->name = free_names->len ? g_ptr_array_steal_index_fast(free_names, free_names->len - 1) : g_strdup_printf("bn-text-%u", count++);
    rule->css = css;
    g_hash_table_insert(rules, css, rule);
    load_sheet();
    return rule;
}

BnRule *bn_rule(BnTextStyle t, const BnLetters *l, uint32_t hint) { return rule_for(css_of(t, l, hint)); }

BnRule *bn_selection_rule(uint32_t color) {
    GString *css = g_string_new(NULL);
    add_selection(css, color);
    return rule_for(g_string_free(css, FALSE));
}

BnRule *bn_accent_rule(uint32_t color) {
    /* What a theme colors of the controls, which are inside of them but for a switch. */
    static const char *const parts[] = {" check:checked", " check:indeterminate", " highlight", " progress", ":checked"};
    GString *css = g_string_new(NULL);
    for (size_t i = 0; i < G_N_ELEMENTS(parts); i++) {
        g_string_append_printf(css, "%s%s", i ? ", " : "", *parts[i] == ':' ? "switch" : "");
        for (int k = 0; k < 3; k++) g_string_append(css, SELF);
        g_string_append(css, parts[i]);
    }
    g_string_append_printf(css, " { background-image: none; background-color: #%08x; border-color: #%08x; }\n", color, color);
    return rule_for(g_string_free(css, FALSE));
}

void bn_rule_apply(BnRule *rule, GtkWidget *to) {
    rule->uses++;
    gtk_widget_add_css_class(to, rule->name);
}

void bn_rule_drop(BnRule *rule, GtkWidget *from) {
    rule->uses--;
    if (from) gtk_widget_remove_css_class(from, rule->name);
}

/* ---- pictures ---- */

/* Pictures by address, with those in use and some more. The time of a file is part of its key, so
 * a file that changed is read again. */
static GHashTable *pictures;
static const guint most_pictures = 64;

static gboolean is_idle(gpointer key, gpointer t, gpointer data) {
    (void)key, (void)data;
    return G_OBJECT(t)->ref_count == 1;
}

void bn_forget_pictures(void) { if (pictures) g_hash_table_foreach_remove(pictures, is_idle, NULL); }

static GdkTexture *read_data(const char *uri) {
    const char *comma = strchr(uri, ',');
    if (!comma) return NULL;
    gsize len = 0;
    guchar *raw;
    if (g_strstr_len(uri, comma - uri, ";base64")) raw = g_base64_decode(comma + 1, &len);
    else {
        GBytes *b = g_uri_unescape_bytes(comma + 1, -1, NULL, NULL);
        raw = b ? g_bytes_unref_to_data(b, &len) : NULL;
    }
    if (!raw) return NULL;
    GBytes *bytes = g_bytes_new_take(raw, len);
    GError *e = NULL;
    GdkTexture *t = len ? gdk_texture_new_from_bytes(bytes, &e) : NULL;
    if (!t) bn_picture_failed(e, "there is nothing in it");
    g_bytes_unref(bytes);
    return t;
}

GdkTexture *bn_texture(const char *uri) {
    if (!*uri) return NULL;
    if (g_str_has_prefix(uri, "kept:")) return bn_kept_picture(uri);
    bn_picture_failed(NULL, "it is not an address of a picture");
    gboolean data = g_str_has_prefix(uri, "data:");
    char *path = data ? NULL : g_str_has_prefix(uri, "file:") ? g_filename_from_uri(uri, NULL, NULL) : g_strdup(uri);
    GStatBuf at;
    if (!data && (!path || g_stat(path, &at) != 0)) { bn_picture_failed(NULL, "there is no such file"); g_free(path); return NULL; }
    char *key = data ? g_strdup(uri) : g_strdup_printf("%s\n%" G_GINT64_FORMAT " %" G_GINT64_FORMAT, path, (gint64)at.st_mtime, (gint64)at.st_size);
    if (!pictures) pictures = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_object_unref);
    GdkTexture *t = g_hash_table_lookup(pictures, key);
    if (t) {
        g_free(key);
    } else {
        GError *e = NULL;
        t = data ? read_data(uri) : gdk_texture_new_from_filename(path, &e);
        if (e) bn_picture_failed(e, "");
        if (t) {
            if (g_hash_table_size(pictures) >= most_pictures) g_hash_table_foreach_remove(pictures, is_idle, NULL);
            g_hash_table_insert(pictures, key, t);
        } else {
            g_free(key);
        }
    }
    g_free(path);
    return t ? g_object_ref(t) : NULL;
}
