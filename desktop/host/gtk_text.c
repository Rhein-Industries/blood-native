/* Text and pictures for the GTK host: fonts, attributes, layouts, sizes, and the style sheet of
 * text fields. */
#include "gtk_host.h"
#include <math.h>
#include <glib/gstdio.h>

GdkRGBA bn_rgba(uint32_t c) {
    return (GdkRGBA){(float)(c >> 24) / 255, (float)((c >> 16) & 0xff) / 255, (float)((c >> 8) & 0xff) / 255, (float)(c & 0xff) / 255};
}

char *bn_dup(BnStr s) { return g_utf8_make_valid(s.p, s.len); }

int bn_units(double x) { return (int)ceil(CLAMP(x, -2e6, 2e6) * PANGO_SCALE); }

static PangoContext *pango;

PangoContext *bn_pango(void) {
    if (!pango) {
        /* A widget knows the font and rendering settings of the desktop. */
        GtkWidget *source = g_object_ref_sink(gtk_label_new(NULL));
        pango = gtk_widget_create_pango_context(source);
        pango_context_set_round_glyph_positions(pango, FALSE);
        g_object_unref(source);
    }
    return pango;
}

void bn_pango_reset(void) { g_clear_object(&pango); }

static void add(PangoAttrList *list, PangoAttribute *a, guint from, guint to) {
    a->start_index = from;
    a->end_index = to;
    pango_attr_list_insert(list, a);
}

PangoAttrList *bn_text_attrs(BnTextStyle t, guint from, guint to, PangoAttrList *into) {
    PangoFontDescription *font = pango_font_description_new();
    if (t.family.len) {
        char *family = bn_dup(t.family);
        pango_font_description_set_family(font, family);
        g_free(family);
    }
    if (t.size > 0) pango_font_description_set_absolute_size(font, bn_units(MIN(t.size, 10000)));
    if (t.weight) pango_font_description_set_weight(font, (PangoWeight)CLAMP(t.weight, 1, 1000));
    if (t.italic) pango_font_description_set_style(font, PANGO_STYLE_ITALIC);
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

static void drop_link(gpointer l) { g_free(((BnLink *)l)->url); }

PangoLayout *bn_text_layout(PangoContext *cx, BnIn *in, BnText *head, double width, GArray **links) {
    BnText t = bn_text(in);
    if (head) *head = t;
    PangoLayout *l = pango_layout_new(cx);
    PangoAttrList *attrs = pango_attr_list_new();
    GString *all = g_string_new(NULL);
    for (uint32_t i = 0; i < t.spans && !in->bad; i++) {
        BnSpan s = bn_span(in);
        guint from = (guint)all->len;
        char *text = bn_dup(s.text);
        g_string_append(all, text);
        g_free(text);
        bn_text_attrs(s.style, from, (guint)all->len, attrs);
        if (links && s.link.len) {
            if (!*links) {
                *links = g_array_new(FALSE, FALSE, sizeof(BnLink));
                g_array_set_clear_func(*links, drop_link);
            }
            BnLink k = {from, (guint)all->len, bn_dup(s.link)};
            g_array_append_val(*links, k);
        }
    }
    pango_layout_set_text(l, all->str, (int)all->len);
    pango_layout_set_attributes(l, attrs);
    pango_attr_list_unref(attrs);
    g_string_free(all, TRUE);
    pango_layout_set_wrap(l, PANGO_WRAP_WORD_CHAR);
    if (width >= 0 && width < 1e6) pango_layout_set_width(l, bn_units(width));
    if (!t.wrap || t.lines) {
        pango_layout_set_ellipsize(l, PANGO_ELLIPSIZE_END);
        /* A negative height counts lines. */
        pango_layout_set_height(l, t.wrap ? -(int)MIN(t.lines, 1000000) : -1);
    }
    /* The sides are those of the window. Pango turns them around itself where the text runs the other way,
     * so they are given the wrong way round then. The first paragraph decides. */
    gboolean rtl = gtk_widget_get_default_direction() == GTK_TEXT_DIR_RTL;
G_GNUC_BEGIN_IGNORE_DEPRECATIONS /* the only one that needs no layout for it */
    if (pango_find_base_dir(pango_layout_get_text(l), -1) == (rtl ? PANGO_DIRECTION_LTR : PANGO_DIRECTION_RTL)) rtl = !rtl;
G_GNUC_END_IGNORE_DEPRECATIONS
    PangoAlignment start = rtl ? PANGO_ALIGN_RIGHT : PANGO_ALIGN_LEFT, end = rtl ? PANGO_ALIGN_LEFT : PANGO_ALIGN_RIGHT;
    pango_layout_set_alignment(l, t.align == BN_ALIGN_CENTER ? PANGO_ALIGN_CENTER : t.align == BN_ALIGN_END ? end : start);
    pango_layout_set_justify(l, t.align == BN_ALIGN_JUSTIFY);
    return l;
}

float bn_text_shift(PangoLayout *l, float room) {
    if (pango_layout_get_width(l) >= 0) return 0; /* Pango has it in place */
    PangoAlignment side = pango_layout_get_alignment(l);
    gboolean rtl = pango_layout_line_get_resolved_direction(pango_layout_get_line_readonly(l, 0)) == PANGO_DIRECTION_RTL;
    if (side != PANGO_ALIGN_CENTER && rtl != (gtk_widget_get_default_direction() == GTK_TEXT_DIR_RTL)) side = side == PANGO_ALIGN_LEFT ? PANGO_ALIGN_RIGHT : PANGO_ALIGN_LEFT;
    PangoRectangle r;
    pango_layout_get_extents(l, NULL, &r);
    float spare = room - (float)r.width / PANGO_SCALE;
    /* A text that is too long runs over at its end. */
    if (spare < 0) return rtl ? spare : 0;
    return side == PANGO_ALIGN_LEFT ? 0 : side == PANGO_ALIGN_CENTER ? spare / 2 : spare;
}

/* ---- sizes ---- */

static void sizes_of(PangoLayout *l, double *w, double *h, double *baseline) {
    PangoRectangle r;
    pango_layout_get_extents(l, NULL, &r);
    *w = ceil((double)r.width / PANGO_SCALE);
    *h = ceil((double)r.height / PANGO_SCALE);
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
        PangoLayout *l = bn_text_layout(bn_pango(), &in, NULL, width, NULL);
        sizes_of(l, &mw, &mh, &baseline);
        double wide = ceil(mw + letter_spacing(l));
        mw = width >= 0 ? MAX(mw, MIN(wide, width)) : wide;
        g_object_unref(l);
    } else if (kind == BN_KIND_INPUT) {
        BnField f = bn_field(&in);
        PangoLayout *l = pango_layout_new(bn_pango());
        PangoAttrList *attrs = bn_text_attrs(f.style, 0, G_MAXUINT, pango_attr_list_new());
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

static char *css_of(BnTextStyle t, uint32_t hint) {
    GString *css = g_string_new(NULL);
    if (t.color) g_string_append_printf(css, "color: #%08x; caret-color: #%08x; ", t.color, t.color | 0xff);
    if (t.family.len) add_families(css, t.family);
    if (t.size > 0) add_px(css, "font-size", MIN(t.size, 10000));
    if (t.weight) g_string_append_printf(css, "font-weight: %d; ", CLAMP(t.weight, 1, 1000));
    if (t.italic) g_string_append(css, "font-style: italic; ");
    if (t.line_height > 0) add_px(css, "line-height", MIN(t.line_height, 100000));
    if (t.spacing != 0) add_px(css, "letter-spacing", CLAMP(t.spacing, -1000, 1000));
    if (t.decoration & 3) g_string_append_printf(css, "text-decoration-line:%s%s; ", t.decoration & 1 ? " underline" : "", t.decoration & 2 ? " line-through" : "");
    if (t.text_case) g_string_append_printf(css, "text-transform: %s; ", t.text_case == 1 ? "uppercase" : t.text_case == 2 ? "lowercase" : "capitalize");
    g_string_append_printf(css, "} hint { color: #%08x; ", hint);
    return g_string_free(css, FALSE);
}

static void load_sheet(void) {
    GString *all = g_string_new(".bn-plain, .bn-plain text { background: none; } .bn-plain { padding: 0; min-height: 0; }\n"
        /* Themes show what is selected in a line only inside an entry of GTK's. */
        ".bn-plain > selection { background-color: rgba(141, 141, 141, 0.5); } .bn-plain > selection:focus-within { background-color: alpha(@theme_selected_bg_color, 0.3); }\n");
    GHashTableIter i;
    gpointer r;
    g_hash_table_iter_init(&i, rules);
    while (g_hash_table_iter_next(&i, NULL, &r)) {
        BnRule *rule = r;
        const char *hint = strstr(rule->css, "} hint {");
        g_string_append_printf(all, ".%s, .%s text { %.*s}\n.%s > placeholder {%s opacity: 1; }\n", rule->name, rule->name, (int)(hint - rule->css), rule->css, rule->name, hint + strlen("} hint {"));
    }
    if (!sheet) {
        sheet = gtk_css_provider_new();
        gtk_style_context_add_provider_for_display(gdk_display_get_default(), GTK_STYLE_PROVIDER(sheet), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    }
    gtk_css_provider_load_from_string(sheet, all->str);
    g_string_free(all, TRUE);
}

BnRule *bn_rule(BnTextStyle t, uint32_t hint) {
    static guint count;
    if (!rules) {
        rules = g_hash_table_new_full(g_str_hash, g_str_equal, NULL, drop_rule);
        free_names = g_ptr_array_new();
    }
    char *css = css_of(t, hint);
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
    GdkTexture *t = len ? gdk_texture_new_from_bytes(bytes, NULL) : NULL;
    g_bytes_unref(bytes);
    return t;
}

GdkTexture *bn_texture(const char *uri) {
    if (!*uri) return NULL;
    gboolean data = g_str_has_prefix(uri, "data:");
    char *path = data ? NULL : g_str_has_prefix(uri, "file:") ? g_filename_from_uri(uri, NULL, NULL) : g_strdup(uri);
    GStatBuf at;
    if (!data && (!path || g_stat(path, &at) != 0)) { g_free(path); return NULL; }
    char *key = data ? g_strdup(uri) : g_strdup_printf("%s\n%" G_GINT64_FORMAT " %" G_GINT64_FORMAT, path, (gint64)at.st_mtime, (gint64)at.st_size);
    if (!pictures) pictures = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_object_unref);
    GdkTexture *t = g_hash_table_lookup(pictures, key);
    if (t) {
        g_free(key);
    } else {
        t = data ? read_data(uri) : gdk_texture_new_from_filename(path, NULL);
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
