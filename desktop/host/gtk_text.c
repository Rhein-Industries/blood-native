/* Text for the GTK host: fonts, attributes and layouts. */
#include "gtk_host.h"
#include <math.h>

GdkRGBA bn_rgba(uint32_t c) {
    return (GdkRGBA){(float)(c >> 24) / 255, (float)((c >> 16) & 0xff) / 255, (float)((c >> 8) & 0xff) / 255, (float)(c & 0xff) / 255};
}

char *bn_dup(BnStr s) { return g_strndup(s.p, s.len); }

PangoContext *bn_pango(void) {
    static PangoContext *cx;
    static GtkWidget *source;
    if (!cx) {
        /* A widget knows the font and rendering settings of the desktop. */
        source = g_object_ref_sink(gtk_label_new(NULL));
        cx = gtk_widget_create_pango_context(source);
        pango_context_set_round_glyph_positions(cx, FALSE);
    }
    return cx;
}

void bn_font(BnTextStyle t, PangoFontDescription *into) {
    if (t.family.len) {
        char *family = bn_dup(t.family);
        pango_font_description_set_family(into, family);
        g_free(family);
    }
    if (t.size > 0) pango_font_description_set_absolute_size(into, t.size * PANGO_SCALE);
    if (t.weight) pango_font_description_set_weight(into, (PangoWeight)t.weight);
    if (t.italic) pango_font_description_set_style(into, PANGO_STYLE_ITALIC);
}

static void add(PangoAttrList *list, PangoAttribute *a, guint from, guint to) {
    a->start_index = from;
    a->end_index = to;
    pango_attr_list_insert(list, a);
}

PangoAttrList *bn_text_attrs(BnTextStyle t, guint from, guint to, PangoAttrList *into) {
    PangoFontDescription *font = pango_font_description_new();
    bn_font(t, font);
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
    if (t.line_height > 0) add(into, pango_attr_line_height_new_absolute((int)(t.line_height * PANGO_SCALE)), from, to);
    if (t.spacing != 0) add(into, pango_attr_letter_spacing_new((int)(t.spacing * PANGO_SCALE)), from, to);
    if (t.decoration & 1) add(into, pango_attr_underline_new(PANGO_UNDERLINE_SINGLE), from, to);
    if (t.decoration & 2) add(into, pango_attr_strikethrough_new(TRUE), from, to);
    if (t.text_case) {
        static const PangoTextTransform cases[] = {PANGO_TEXT_TRANSFORM_NONE, PANGO_TEXT_TRANSFORM_UPPERCASE, PANGO_TEXT_TRANSFORM_LOWERCASE, PANGO_TEXT_TRANSFORM_CAPITALIZE};
        add(into, pango_attr_text_transform_new(cases[t.text_case & 3]), from, to);
    }
    return into;
}

PangoLayout *bn_text_layout(PangoContext *cx, BnIn *in, BnText *head, double width) {
    BnText t = bn_text(in);
    if (head) *head = t;
    PangoLayout *l = pango_layout_new(cx);
    PangoAttrList *attrs = pango_attr_list_new();
    GString *all = g_string_new(NULL);
    for (uint32_t i = 0; i < t.spans && !in->bad; i++) {
        BnSpan s = bn_span(in);
        guint from = (guint)all->len;
        g_string_append_len(all, s.text.p, s.text.len);
        bn_text_attrs(s.style, from, (guint)all->len, attrs);
    }
    pango_layout_set_text(l, all->str, (int)all->len);
    pango_layout_set_attributes(l, attrs);
    pango_attr_list_unref(attrs);
    g_string_free(all, TRUE);
    pango_layout_set_wrap(l, PANGO_WRAP_WORD_CHAR);
    if (width >= 0 && width < 1e8) pango_layout_set_width(l, (int)ceil(width * PANGO_SCALE));
    if (!t.wrap || t.lines) {
        pango_layout_set_ellipsize(l, PANGO_ELLIPSIZE_END);
        /* A negative height counts lines. */
        pango_layout_set_height(l, t.wrap ? -(int)t.lines : -1);
    }
    pango_layout_set_alignment(l, t.align == BN_ALIGN_CENTER ? PANGO_ALIGN_CENTER : t.align == BN_ALIGN_END ? PANGO_ALIGN_RIGHT : PANGO_ALIGN_LEFT);
    pango_layout_set_justify(l, t.align == BN_ALIGN_JUSTIFY);
    return l;
}

static void sizes_of(PangoLayout *l, double *w, double *h, double *baseline) {
    PangoRectangle r;
    pango_layout_get_extents(l, NULL, &r);
    *w = ceil((double)r.width / PANGO_SCALE);
    *h = ceil((double)r.height / PANGO_SCALE);
    *baseline = (double)pango_layout_get_baseline(l) / PANGO_SCALE;
}

void bn_measure(uint32_t kind, const uint8_t *bytes, size_t len, double w, double h, double room_w, double *out, size_t cap) {
    if (cap < 3) return;
    BnIn in = {bytes, bytes + len, 0};
    double mw = 0, mh = 0, baseline = 0;
    double width = w >= 0 ? w : room_w;
    if (kind == BN_KIND_TEXT) {
        PangoLayout *l = bn_text_layout(bn_pango(), &in, NULL, width);
        sizes_of(l, &mw, &mh, &baseline);
        g_object_unref(l);
    } else if (kind == BN_KIND_INPUT) {
        BnField f = bn_field(&in);
        PangoLayout *l = pango_layout_new(bn_pango());
        PangoAttrList *attrs = bn_text_attrs(f.style, 0, G_MAXUINT, pango_attr_list_new());
        pango_layout_set_attributes(l, attrs);
        pango_attr_list_unref(attrs);
        /* A line that ends in nothing still has the height of its font. */
        if (f.multiline && f.text.len) {
            pango_layout_set_text(l, f.text.p, (int)f.text.len);
            pango_layout_set_wrap(l, PANGO_WRAP_WORD_CHAR);
            if (width < 1e8) pango_layout_set_width(l, (int)ceil(width * PANGO_SCALE));
        } else {
            pango_layout_set_text(l, "X", 1);
        }
        sizes_of(l, &mw, &mh, &baseline);
        mw = 160;
        g_object_unref(l);
    } else if (kind == BN_KIND_IMAGE) {
        BnImage i = bn_image(&in);
        char *path = bn_dup(i.uri);
        int pw = 0, ph = 0;
        if (gdk_pixbuf_get_file_info(path, &pw, &ph)) {
            mw = pw / (i.density > 0 ? i.density : 1);
            mh = ph / (i.density > 0 ? i.density : 1);
            if (w >= 0 && h < 0 && mw > 0) mh = mh * w / mw;
            else if (h >= 0 && w < 0 && mh > 0) mw = mw * h / mh;
        }
        g_free(path);
    } else if (kind == BN_KIND_CONTROL) {
        bn_measure_control(bn_control(&in), &mw, &mh, &baseline);
    }
    out[0] = w >= 0 ? w : mw;
    out[1] = h >= 0 ? h : mh;
    out[2] = baseline;
}
