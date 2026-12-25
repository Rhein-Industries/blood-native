/* What a view holds besides other views: text, pictures, and GTK's own widgets for editing,
 * scrolling and controls. */
#include "gtk_host.h"

/* ---- GTK's widget inside ---- */

static void release_inner(BnView *v) {
    if (v->pulse && v->inner) gtk_widget_remove_tick_callback(v->inner, v->pulse);
    v->pulse = 0;
    if (v->rule) bn_rule_drop(v->rule, v->edit ? v->edit : v->inner);
    v->rule = NULL;
    bn_scroll_goes(v);
    bn_field_release(v);
    if (v->inner) g_signal_handlers_disconnect_by_data(v->inner, v);
    if (v->kind == BN_KIND_CONTROL) v->press = NULL; /* it went with the widget */
}

void bn_view_set_inner(BnView *v, GtkWidget *inner) {
    GtkWidget *old = v->inner;
    release_inner(v);
    if (old) {
        bn_drop_focus(old);
        gtk_widget_unparent(old);
    }
    v->inner = inner;
    if (inner) gtk_widget_insert_before(inner, GTK_WIDGET(v), gtk_widget_get_first_child(GTK_WIDGET(v)));
}

/* ---- views that the app or a library makes ---- */

static GPtrArray *elements; /* the BnViews with one */
static GdkFrameClock *painted;

/* Where they are comes from layouts, scrolling, transforms and all that is on its way, so a look after each frame is the
 * simplest. What did not change is not told again. */
static void on_painted(GdkFrameClock *clock, gpointer data) {
    (void)clock, (void)data;
    for (guint i = 0; i < elements->len; i++) {
        BnView *v = g_ptr_array_index(elements, i);
        graphene_rect_t r;
        if (!v->inner || !gtk_widget_compute_bounds(v->inner, bn_window, &r)) continue;
        graphene_rect_t seen = r, in;
        gboolean any = gtk_widget_get_mapped(v->inner);
        for (GtkWidget *w = GTK_WIDGET(v); w && any; w = gtk_widget_get_parent(w)) {
            if (w != bn_window && gtk_widget_get_overflow(w) != GTK_OVERFLOW_HIDDEN) continue;
            any = gtk_widget_compute_bounds(w, bn_window, &in) && graphene_rect_intersection(&seen, &in, &seen);
        }
        BnPlace at = {.x = r.origin.x, .y = r.origin.y, .w = r.size.width, .h = r.size.height, .scale = gtk_widget_get_scale_factor(v->inner)};
        if (any) at.seen_x = seen.origin.x, at.seen_y = seen.origin.y, at.seen_w = seen.size.width, at.seen_h = seen.size.height;
        bn_element_place(v->element, &at);
    }
}

void bn_watch_elements(void) {
    GdkFrameClock *clock = elements && bn_window ? gtk_widget_get_frame_clock(bn_window) : NULL;
    if (clock == painted) return;
    if (painted) { g_signal_handlers_disconnect_by_func(painted, on_painted, NULL); g_object_unref(painted); }
    painted = clock ? g_object_ref(clock) : NULL;
    if (painted) g_signal_connect(painted, "after-paint", G_CALLBACK(on_painted), NULL);
}

static void on_element(uint64_t id, uint32_t kind, double a, double b, const char *text) { bn_push((BnEvent){.kind = kind, .id = id, .a = a, .b = b, .text = text}); }

static void set_element(BnView *v, BnIn *in) {
    if (v->element) return; /* the name of a node stays */
    bn_element_host(on_element);
    v->element = bn_element_make(v->id, bn_str(in), v);
    if (!v->element) return;
    GtkWidget *w = bn_element_view(v->element);
    if (w) bn_view_set_inner(v, w);
    if (!elements) elements = g_ptr_array_new();
    g_ptr_array_add(elements, v);
}

void bn_view_end_element(BnView *v) {
    BnElement *e = v->element;
    if (!e) return;
    v->element = NULL;
    g_ptr_array_remove(elements, v);
    if (!elements->len) g_clear_pointer(&elements, g_ptr_array_unref);
    bn_watch_elements();
    bn_element_end(e);
}

/* ---- all of it ---- */

void bn_view_drop_content(BnView *v) {
    bn_view_end_element(v);
    release_inner(v);
    v->inner = NULL;
    v->holder = NULL;
    g_clear_object(&v->layout);
    g_clear_object(&v->hint);
    g_clear_object(&v->image);
    g_clear_pointer(&v->links, g_array_unref);
}

/* A scroll bar has a least length, and GTK would make the whole area that large. */
void bn_update_bars(BnView *v) {
    gboolean large = v->frame.w >= 60 && v->frame.h >= 60;
    if (v->holder) {
        GtkPolicyType bars = v->how.bars && large ? GTK_POLICY_AUTOMATIC : GTK_POLICY_EXTERNAL;
        gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(v->inner), bn_scrolls(v, TRUE) ? bars : GTK_POLICY_NEVER, bn_scrolls(v, FALSE) ? bars : GTK_POLICY_NEVER);
    } else if (GTK_IS_TEXT_VIEW(v->edit)) {
        gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(v->inner), GTK_POLICY_NEVER, large ? GTK_POLICY_AUTOMATIC : GTK_POLICY_EXTERNAL);
    }
}

/* `rule` may be NULL. */
void bn_view_rule(BnView *v, BnRule *rule) {
    if (v->rule == rule) return;
    GtkWidget *on = v->edit ? v->edit : v->inner;
    if (v->rule) bn_rule_drop(v->rule, on);
    v->rule = rule;
    if (rule) bn_rule_apply(rule, on);
}

/* ---- controls ---- */

static GtkWidget *make_control(uint8_t kind) {
    switch (kind) {
    case BN_CHECKBOX: return gtk_check_button_new_with_label("");
    case BN_SWITCH: return gtk_switch_new();
    case BN_SLIDER: {
        GtkWidget *s = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0, 1, 0.01);
        gtk_scale_set_draw_value(GTK_SCALE(s), FALSE);
        gtk_scale_set_digits(GTK_SCALE(s), 6); /* also what GTK rounds the value to */
        return s;
    }
    case BN_PROGRESS: { GtkWidget *p = gtk_progress_bar_new(); gtk_widget_set_valign(p, GTK_ALIGN_CENTER); return p; }
    case BN_SPINNER: { GtkWidget *s = gtk_spinner_new(); gtk_spinner_start(GTK_SPINNER(s)); return s; }
    default: return gtk_button_new_with_label("");
    }
}

static void set_control_label(GtkWidget *w, const char *label) {
    if (GTK_IS_BUTTON(w) && g_strcmp0(gtk_button_get_label(GTK_BUTTON(w)), label) != 0) gtk_button_set_label(GTK_BUTTON(w), label);
    if (GTK_IS_CHECK_BUTTON(w) && g_strcmp0(gtk_check_button_get_label(GTK_CHECK_BUTTON(w)), label) != 0) gtk_check_button_set_label(GTK_CHECK_BUTTON(w), label);
}

void bn_measure_control(BnControl c, double *w, double *h, double *baseline) {
    static GtkWidget *samples[6];
    if (c.kind >= G_N_ELEMENTS(samples)) return;
    if (!samples[c.kind]) samples[c.kind] = g_object_ref_sink(make_control(c.kind));
    GtkWidget *s = samples[c.kind];
    char *label = bn_dup(c.label);
    set_control_label(s, label);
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

/* A progress bar without an end goes back and forth. */
static gboolean pulse(GtkWidget *w, GdkFrameClock *clock, gpointer data) {
    (void)clock, (void)data;
    gtk_progress_bar_pulse(GTK_PROGRESS_BAR(w));
    return G_SOURCE_CONTINUE;
}

static void set_control(BnView *v, BnIn *in) {
    BnControl c = bn_control(in);
    if (in->bad || c.kind > BN_SPINNER) return;
    GtkWidget *w = v->inner;
    static const char *const key = "bn-control";
    if (!w || GPOINTER_TO_UINT(g_object_get_data(G_OBJECT(w), key)) != c.kind + 1u) {
        w = make_control(c.kind);
        g_object_set_data(G_OBJECT(w), key, GUINT_TO_POINTER(c.kind + 1u));
        bn_view_set_inner(v, w);
        if (c.kind == BN_BUTTON) g_signal_connect(w, "clicked", G_CALLBACK(on_clicked), v);
        if (c.kind == BN_CHECKBOX) g_signal_connect(w, "toggled", G_CALLBACK(on_check), v);
        if (c.kind == BN_SWITCH) g_signal_connect(w, "notify::active", G_CALLBACK(on_switch), v);
        if (c.kind == BN_SLIDER) g_signal_connect(w, "value-changed", G_CALLBACK(on_slide), v);
        bn_view_accent(v);
        bn_offer_press(v);
        bn_view_speak(v);
    }
    char *label = bn_dup(c.label);
    set_control_label(w, label);
    g_free(label);
    /* If the user moved on, the app answers that next. */
    gboolean ahead = bn_is_waiting(v, c.kind == BN_SLIDER ? BN_EV_NUMBER : BN_EV_TOGGLE);
    switch (c.kind) {
    case BN_CHECKBOX: if (!ahead) gtk_check_button_set_active(GTK_CHECK_BUTTON(w), c.value != 0); break;
    case BN_SWITCH: if (!ahead) gtk_switch_set_active(GTK_SWITCH(w), c.value != 0); break;
    case BN_SLIDER: {
        double hi = MAX(c.hi, c.lo);
        gtk_range_set_range(GTK_RANGE(w), c.lo, hi);
        gtk_range_set_increments(GTK_RANGE(w), (hi - c.lo) / 100, (hi - c.lo) / 10);
        if (!ahead) gtk_range_set_value(GTK_RANGE(w), c.value);
        break;
    }
    case BN_PROGRESS: {
        gboolean on = c.value < 0 && bn_moves();
        if (c.value >= 0) gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(w), MIN(c.value, 1));
        else gtk_progress_bar_pulse(GTK_PROGRESS_BAR(w));
        gtk_progress_bar_set_pulse_step(GTK_PROGRESS_BAR(w), 0.02);
        if (on && !v->pulse) v->pulse = gtk_widget_add_tick_callback(w, pulse, NULL, NULL);
        if (!on && v->pulse) { gtk_widget_remove_tick_callback(w, v->pulse); v->pulse = 0; }
        break;
    }
    default: break;
    }
}

void bn_view_accent(BnView *v) {
    uint32_t color = v->look.rare ? v->look.rare->accent : 0;
    if (v->inner) bn_view_rule(v, color ? bn_accent_rule(color) : NULL);
}

/* ---- scrolling, text and pictures ---- */

static void set_text(BnView *v, BnIn *in) {
    BnText t;
    GArray *links = NULL;
    PangoLayout *was = v->layout;
    v->layout = bn_text_layout(in, &t, 0, &links);
    if (!t.wrap && t.lines != 1) pango_layout_set_width(v->layout, -1);
    gboolean relink = (links != NULL) != (v->links != NULL) || (t.selectable != 0) != (v->inner != NULL);
    g_clear_pointer(&v->links, g_array_unref);
    v->links = links;
    if (t.selectable) {
        /* GTK's label brings selecting and copying with it. */
        /* The view around it has the words already. */
        if (!v->inner) {
            bn_view_set_inner(v, g_object_new(GTK_TYPE_LABEL, "accessible-role", GTK_ACCESSIBLE_ROLE_NONE, NULL));
            bn_need_sheet();
            gtk_widget_add_css_class(v->inner, "bn-read");
            bn_view_items(v);
        }
        GtkLabel *l = GTK_LABEL(v->inner);
        gboolean rtl = gtk_widget_get_default_direction() == GTK_TEXT_DIR_RTL;
        /* A new text would end what the user has selected. */
        if (strcmp(gtk_label_get_text(l), pango_layout_get_text(v->layout)) != 0) gtk_label_set_text(l, pango_layout_get_text(v->layout));
        v->drawn_over = bn_is_drawn_over(v->layout);
        if (v->drawn_over) {
            PangoAttrList *clear = bn_clear_attrs(v->layout);
            gtk_label_set_attributes(l, clear);
            pango_attr_list_unref(clear);
        } else gtk_label_set_attributes(l, pango_layout_get_attributes(v->layout));
        gtk_label_set_selectable(l, TRUE);
        gtk_label_set_wrap(l, t.wrap);
        gtk_label_set_wrap_mode(l, PANGO_WRAP_WORD_CHAR);
        gtk_label_set_lines(l, t.lines ? (int)MIN(t.lines, 1000000) : -1);
        gtk_label_set_ellipsize(l, t.lines || !t.wrap ? pango_layout_get_ellipsize(v->layout) : PANGO_ELLIPSIZE_NONE);
        gtk_label_set_xalign(l, t.align == BN_ALIGN_CENTER ? 0.5f : t.align == BN_ALIGN_END ? 1 : 0);
        gtk_label_set_yalign(l, bn_text_at(v->layout));
        uint32_t selected = bn_selection_of(v->layout);
        bn_view_rule(v, selected ? bn_selection_rule(selected) : NULL);
        gtk_label_set_justify(l, t.align == BN_ALIGN_CENTER ? GTK_JUSTIFY_CENTER : t.align == BN_ALIGN_JUSTIFY ? GTK_JUSTIFY_FILL : (t.align == BN_ALIGN_END) != rtl ? GTK_JUSTIFY_RIGHT : GTK_JUSTIFY_LEFT);
    } else {
        v->drawn_over = FALSE;
        if (v->inner) bn_view_set_inner(v, NULL);
    }
    if (relink) bn_view_wants(v, v->wants);
    if (!was || strcmp(pango_layout_get_text(was), pango_layout_get_text(v->layout)) != 0) {
        bn_view_speak(v);
        bn_text_changed(v);
    }
    g_clear_object(&was);
}

const char *bn_link_at(BnView *v, double x, double y) {
    if (!v->links || !v->layout) return NULL;
    graphene_point_t from = bn_text_fit(v->layout, bn_inside(v, &v->look, v->frame.w, v->frame.h));
    int at, trailing;
    if (!bn_is_line_shown(v->layout, y - (double)from.y)) return NULL;
    if (!pango_layout_xy_to_index(v->layout, bn_units(x - (double)from.x), bn_units(y - (double)from.y), &at, &trailing)) return NULL;
    for (guint i = 0; i < v->links->len; i++) {
        BnLink *l = &g_array_index(v->links, BnLink, i);
        if ((guint)at >= l->from && (guint)at < l->to) return l->url;
    }
    return NULL;
}

void bn_tell_picture(BnView *v) {
    if (!(v->wants & BN_WANTS_LOAD)) return;
    int w = v->image ? gdk_paintable_get_intrinsic_width(v->image) : 0, h = v->image ? gdk_paintable_get_intrinsic_height(v->image) : 0;
    bn_push((BnEvent){.kind = BN_EV_PICTURE, .id = v->id, .a = v->image ? 1 : 2, .b = w, .c = h, .text = v->why_not});
    bn_push((BnEvent){.kind = BN_EV_LOADED, .id = v->id, .a = v->image != NULL});
}

static void set_image(BnView *v, BnIn *in) {
    BnImage i = bn_image(in);
    char *uri = bn_dup(i.uri);
    if (g_strcmp0(uri, v->uri) != 0) {
        g_clear_object(&v->image);
        GdkTexture *t = bn_texture(uri);
        v->image = t ? GDK_PAINTABLE(t) : NULL;
        g_free(v->uri);
        v->uri = g_strdup(uri);
        g_free(v->why_not);
        v->why_not = t ? NULL : g_strdup(bn_picture_error());
        bn_tell_picture(v);
    }
    g_free(uri);
}

static void read_content(BnView *v) {
    BnIn in = {v->content, v->content + v->content_len, 0};
    v->letters = bn_largest_letters(v->content, v->content_len, v->kind);
    switch (v->kind) {
    case BN_KIND_TEXT: set_text(v, &in); break;
    case BN_KIND_IMAGE: set_image(v, &in); break;
    case BN_KIND_INPUT: bn_field_set(v, &in); break;
    case BN_KIND_CONTROL: set_control(v, &in); break;
    case BN_KIND_NATIVE: set_element(v, &in); break;
    case BN_KIND_SCROLL: bn_scroll_set(v, &in); break;
    default: break;
    }
}

void bn_view_set_content(BnView *v, const uint8_t *bytes, size_t len) {
    g_free(v->content);
    v->content = g_malloc(len + 1); /* never NULL */
    memcpy(v->content, bytes, len);
    v->content_len = len;
    read_content(v);
    gtk_widget_queue_draw(GTK_WIDGET(v));
}

void bn_view_refont(BnView *v) {
    if (v->content && v->kind == BN_KIND_TEXT) read_content(v);
    if (v->content && v->kind == BN_KIND_INPUT) bn_field_restyle(v);
    gtk_widget_queue_draw(GTK_WIDGET(v));
}
