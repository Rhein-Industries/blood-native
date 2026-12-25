/* What a view holds besides other views: text, pictures, and GTK's own widgets for editing,
 * scrolling and controls. */
#include "gtk_host.h"

/* ---- GTK's widget inside ---- */

static void on_scrolled(GtkAdjustment *a, gpointer data) {
    (void)a;
    BnView *v = data;
    GtkScrolledWindow *s = GTK_SCROLLED_WINDOW(v->inner);
    /* Other children show now. */
    gtk_widget_queue_draw(GTK_WIDGET(v->holder));
    bn_view_look_again(v->holder);
    bn_view_hold(v->holder);
    if (v->wants & BN_WANTS_SCROLL) {
        bn_push((BnEvent){.kind = BN_EV_SCROLL, .id = v->id, .a = gtk_adjustment_get_value(gtk_scrolled_window_get_hadjustment(s)), .b = gtk_adjustment_get_value(gtk_scrolled_window_get_vadjustment(s))});
    }
}

/* So may they when there is more or less room, which moves nothing. */
static void on_room(GtkAdjustment *a, gpointer data) {
    (void)a;
    gtk_widget_queue_draw(GTK_WIDGET(((BnView *)data)->holder));
    bn_view_hold(((BnView *)data)->holder);
}

static void release_inner(BnView *v) {
    if (v->settling) g_source_remove(v->settling);
    v->settling = 0;
    if (v->pulse && v->inner) gtk_widget_remove_tick_callback(v->inner, v->pulse);
    v->pulse = 0;
    if (v->rule) bn_rule_drop(v->rule, v->edit ? v->edit : v->inner);
    v->rule = NULL;
    if (GTK_IS_TEXT_VIEW(v->edit)) g_signal_handlers_disconnect_by_data(gtk_text_view_get_buffer(GTK_TEXT_VIEW(v->edit)), v);
    if (v->edit) g_signal_handlers_disconnect_by_data(v->edit, v);
    if (v->holder && v->inner) {
        g_signal_handlers_disconnect_by_data(gtk_scrolled_window_get_hadjustment(GTK_SCROLLED_WINDOW(v->inner)), v);
        g_signal_handlers_disconnect_by_data(gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(v->inner)), v);
    }
    if (v->inner) g_signal_handlers_disconnect_by_data(v->inner, v);
    v->edit = NULL;
    if (v->kind == BN_KIND_CONTROL) v->press = NULL; /* it went with the widget */
    v->composing = FALSE;
    g_clear_pointer(&v->held, g_free);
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
    if (v->holder) {
        g_signal_connect(gtk_scrolled_window_get_hadjustment(GTK_SCROLLED_WINDOW(inner)), "value-changed", G_CALLBACK(on_scrolled), v);
        g_signal_connect(gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(inner)), "value-changed", G_CALLBACK(on_scrolled), v);
        g_signal_connect(gtk_scrolled_window_get_hadjustment(GTK_SCROLLED_WINDOW(inner)), "changed", G_CALLBACK(on_room), v);
        g_signal_connect(gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(inner)), "changed", G_CALLBACK(on_room), v);
    }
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
        GtkPolicyType bars = v->bars && large ? GTK_POLICY_AUTOMATIC : GTK_POLICY_EXTERNAL;
        gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(v->inner), v->scroll_x ? bars : GTK_POLICY_NEVER, v->scroll_y ? bars : GTK_POLICY_NEVER);
    } else if (GTK_IS_TEXT_VIEW(v->edit)) {
        gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(v->inner), GTK_POLICY_NEVER, large ? GTK_POLICY_AUTOMATIC : GTK_POLICY_EXTERNAL);
    }
}

/* `rule` may be NULL. */
static void set_rule(BnView *v, BnRule *rule) {
    if (v->rule == rule) return;
    GtkWidget *on = v->edit ? v->edit : v->inner;
    if (v->rule) bn_rule_drop(v->rule, on);
    v->rule = rule;
    if (rule) bn_rule_apply(rule, on);
}

/* ---- fields ---- */

static char *text_of(GtkWidget *edit) {
    if (GTK_IS_EDITABLE(edit)) return g_strdup(gtk_editable_get_text(GTK_EDITABLE(edit)));
    GtkTextBuffer *b = gtk_text_view_get_buffer(GTK_TEXT_VIEW(edit));
    GtkTextIter from, to;
    gtk_text_buffer_get_bounds(b, &from, &to);
    return gtk_text_buffer_get_text(b, &from, &to, TRUE);
}

static void on_text(gpointer source, gpointer data) {
    (void)source;
    BnView *v = data;
    char *t = text_of(v->edit);
    /* What the app wanted before it heard of this is out of date. */
    if (!bn_applying) g_clear_pointer(&v->held, g_free);
    if (v->hint) gtk_widget_queue_draw(GTK_WIDGET(v)); /* the hint comes and goes */
    bn_push((BnEvent){.kind = BN_EV_TEXT, .id = v->id, .text = t});
    g_free(t);
}

static void on_select(GObject *o, GParamSpec *p, gpointer data) {
    (void)o, (void)p;
    BnView *v = data;
    if (bn_applying || !(v->wants & BN_WANTS_SELECT)) return;
    int from = 0, to = 0;
    if (GTK_IS_EDITABLE(v->edit)) {
        if (!gtk_editable_get_selection_bounds(GTK_EDITABLE(v->edit), &from, &to)) from = to = gtk_editable_get_position(GTK_EDITABLE(v->edit));
    } else {
        GtkTextIter a, z;
        gtk_text_buffer_get_selection_bounds(gtk_text_view_get_buffer(GTK_TEXT_VIEW(v->edit)), &a, &z);
        from = gtk_text_iter_get_offset(&a);
        to = gtk_text_iter_get_offset(&z);
    }
    char *t = text_of(v->edit);
    bn_push((BnEvent){.kind = BN_EV_SELECT, .id = v->id, .a = (double)(g_utf8_offset_to_pointer(t, from) - t), .b = (double)(g_utf8_offset_to_pointer(t, to) - t)});
    g_free(t);
}

static void on_submit(GtkText *t, gpointer data) {
    (void)t;
    bn_push((BnEvent){.kind = BN_EV_SUBMIT, .id = ((BnView *)data)->id});
}

/* GTK's text area has no largest length of its own. */
static void on_insert(GtkTextBuffer *b, GtkTextIter *at, char *text, int len, gpointer data) {
    BnView *v = data;
    if (!v->max_len || bn_applying) return;
    long room = (long)v->max_len - gtk_text_buffer_get_char_count(b);
    if (g_utf8_strlen(text, len) <= room) return;
    g_signal_stop_emission_by_name(b, "insert-text");
    if (room > 0) gtk_text_buffer_insert(b, at, text, (int)(g_utf8_offset_to_pointer(text, room) - text));
}

/* Puts `text` in place of what is there and leaves the cursor where it was. */
static void replace_text(BnView *v, const char *text) {
    char *was = text_of(v->edit);
    gboolean same = strcmp(was, text) == 0;
    g_free(was);
    if (same) return;
    int len = (int)g_utf8_strlen(text, -1);
    bn_applying++;
    if (GTK_IS_EDITABLE(v->edit)) {
        GtkEditable *e = GTK_EDITABLE(v->edit);
        int at = gtk_editable_get_position(e);
        gtk_editable_set_text(e, text);
        gtk_editable_set_position(e, MIN(at, len));
    } else {
        GtkTextBuffer *b = gtk_text_view_get_buffer(GTK_TEXT_VIEW(v->edit));
        GtkTextIter i;
        gtk_text_buffer_get_iter_at_mark(b, &i, gtk_text_buffer_get_insert(b));
        int at = gtk_text_iter_get_offset(&i);
        gtk_text_buffer_set_text(b, text, -1);
        gtk_text_buffer_get_iter_at_offset(b, &i, MIN(at, len));
        gtk_text_buffer_place_cursor(b, &i);
    }
    bn_applying--;
}

/* The app's text, unless the user is ahead of it: then the app answers that next. While an input
 * method is at work, a new text would end that. */
static void put_text(BnView *v, const char *text) {
    if (bn_is_waiting(v, BN_EV_TEXT)) return;
    g_clear_pointer(&v->held, g_free);
    if (v->composing) v->held = g_strdup(text);
    else replace_text(v, text);
}

static gboolean settle(gpointer data) {
    BnView *v = data;
    v->settling = 0;
    if (v->held && !v->composing) {
        char *text = g_steal_pointer(&v->held);
        put_text(v, text);
        g_free(text);
    }
    return G_SOURCE_REMOVE;
}

static void on_compose(gpointer source, const char *text, gpointer data) {
    (void)source;
    BnView *v = data;
    v->composing = text && *text;
    if (v->hint) gtk_widget_queue_draw(GTK_WIDGET(v));
    /* The input method may still have a text to hand over. */
    if (!v->composing && v->held && !v->settling) v->settling = g_idle_add(settle, v);
}

static void make_edit(BnView *v, gboolean many) {
    gboolean had = v->edit && gtk_widget_is_focus(v->edit);
    GtkWidget *t;
    if (many) {
        GtkWidget *scroller = gtk_scrolled_window_new();
        t = gtk_text_view_new();
        gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroller), t);
        gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(t), GTK_WRAP_WORD_CHAR);
        gtk_text_view_set_accepts_tab(GTK_TEXT_VIEW(t), FALSE);
        bn_watch_scroller(v, scroller);
        bn_view_set_inner(v, scroller);
        GtkTextBuffer *b = gtk_text_view_get_buffer(GTK_TEXT_VIEW(t));
        g_signal_connect(b, "changed", G_CALLBACK(on_text), v);
        g_signal_connect(b, "insert-text", G_CALLBACK(on_insert), v);
        g_signal_connect(b, "notify::cursor-position", G_CALLBACK(on_select), v);
        g_signal_connect(b, "notify::has-selection", G_CALLBACK(on_select), v);
    } else {
        /* GTK hides a bare text widget from screen readers, as it is a part of an entry elsewhere. */
        t = g_object_new(GTK_TYPE_TEXT, "accessible-role", GTK_ACCESSIBLE_ROLE_TEXT_BOX, NULL);
        bn_view_set_inner(v, t);
        g_signal_connect(t, "changed", G_CALLBACK(on_text), v);
        g_signal_connect(t, "activate", G_CALLBACK(on_submit), v);
        g_signal_connect(t, "notify::cursor-position", G_CALLBACK(on_select), v);
        g_signal_connect(t, "notify::selection-bound", G_CALLBACK(on_select), v);
    }
    v->edit = t;
    gtk_widget_add_css_class(t, "bn-plain");
    g_signal_connect(t, "preedit-changed", G_CALLBACK(on_compose), v);
    bn_update_bars(v);
    bn_view_speak(v);
    if (had) bn_grab(v, FALSE);
}

static void set_hint(BnView *v, BnField f, const char *hint) {
    if (GTK_IS_TEXT(v->edit)) {
        if (g_strcmp0(gtk_text_get_placeholder_text(GTK_TEXT(v->edit)), hint) == 0) return;
        gtk_text_set_placeholder_text(GTK_TEXT(v->edit), hint);
        bn_view_speak(v);
        return;
    }
    /* GTK's text area has no hint, so the view around it draws one. */
    gboolean same = v->hint ? strcmp(pango_layout_get_text(v->hint), hint) == 0 : !*hint;
    g_clear_object(&v->hint);
    if (!*hint) { if (!same) bn_view_speak(v); return; }
    v->hint = pango_layout_new(bn_pango());
    pango_layout_set_text(v->hint, hint, -1);
    pango_layout_set_wrap(v->hint, PANGO_WRAP_WORD_CHAR);
    f.style.color = f.hint_color;
    PangoAttrList *attrs = bn_text_attrs(f.style, 0, G_MAXUINT, pango_attr_list_new());
    pango_layout_set_attributes(v->hint, attrs);
    pango_attr_list_unref(attrs);
    if (!same) bn_view_speak(v);
}

static gboolean refonting; /* the content is what the app said last; what was typed since then is not in it */

static void set_field(BnView *v, BnIn *in) {
    static const GtkInputPurpose purposes[] = {GTK_INPUT_PURPOSE_FREE_FORM, GTK_INPUT_PURPOSE_PASSWORD, GTK_INPUT_PURPOSE_EMAIL, GTK_INPUT_PURPOSE_NUMBER, GTK_INPUT_PURPOSE_PHONE, GTK_INPUT_PURPOSE_URL, GTK_INPUT_PURPOSE_FREE_FORM};
    BnField f = bn_field(in);
    if (in->bad) return;
    if (!v->edit || !!f.multiline != GTK_IS_TEXT_VIEW(v->edit)) make_edit(v, f.multiline);
    set_rule(v, bn_rule(f.style, &f.letters, f.hint_color));
    char *spoken = bn_dup(f.letters.lang);
    pango_context_set_language(gtk_widget_get_pango_context(v->edit), *spoken ? bn_language_of(spoken) : bn_language());
    g_free(spoken);
    char *text = bn_dup(f.text), *hint = bn_dup(f.hint);
    GtkInputPurpose purpose = f.purpose < G_N_ELEMENTS(purposes) ? purposes[f.purpose] : GTK_INPUT_PURPOSE_FREE_FORM;
    GtkInputHints hints = purpose == GTK_INPUT_PURPOSE_FREE_FORM ? GTK_INPUT_HINT_NONE : GTK_INPUT_HINT_NO_SPELLCHECK | GTK_INPUT_HINT_NO_EMOJI | (purpose == GTK_INPUT_PURPOSE_PASSWORD ? GTK_INPUT_HINT_PRIVATE : 0);
    v->max_len = f.max_len;
    set_hint(v, f, hint);
    /* GTK itself passes over what stays the same in the rest. */
    if (f.multiline) {
        GtkTextView *t = GTK_TEXT_VIEW(v->edit);
        gboolean rtl = gtk_widget_get_default_direction() == GTK_TEXT_DIR_RTL;
        gtk_text_view_set_editable(t, !f.read_only);
        gtk_text_view_set_justification(t, f.align == BN_ALIGN_CENTER ? GTK_JUSTIFY_CENTER : (f.align == BN_ALIGN_END) != rtl ? GTK_JUSTIFY_RIGHT : GTK_JUSTIFY_LEFT);
        gtk_text_view_set_input_purpose(t, purpose);
        gtk_text_view_set_input_hints(t, hints);
    } else {
        GtkText *t = GTK_TEXT(v->edit);
        gtk_text_set_visibility(t, f.purpose != 1);
        gtk_text_set_max_length(t, (int)MIN(f.max_len, 65535));
        gtk_text_set_input_purpose(t, purpose);
        gtk_text_set_input_hints(t, hints);
        gtk_editable_set_editable(GTK_EDITABLE(t), !f.read_only);
        gtk_editable_set_alignment(GTK_EDITABLE(t), f.align == BN_ALIGN_CENTER ? 0.5f : f.align == BN_ALIGN_END ? 1 : 0);
    }
    if (!refonting) put_text(v, text);
    g_free(text);
    g_free(hint);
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
    if (v->inner) set_rule(v, color ? bn_accent_rule(color) : NULL);
}

/* ---- scrolling, text and pictures ---- */

static void set_scroll(BnView *v, BnIn *in) {
    v->scroll_x = bn_u8(in);
    v->scroll_y = bn_u8(in);
    v->bars = bn_u8(in);
    bn_update_bars(v);
    gtk_widget_queue_resize(GTK_WIDGET(v->holder));
}

static void set_text(BnView *v, BnIn *in) {
    BnText t;
    GArray *links = NULL;
    PangoLayout *was = v->layout;
    v->layout = bn_text_layout(in, &t, 0, &links);
    if (!t.wrap && t.lines != 1) pango_layout_set_width(v->layout, -1);
    gboolean relink = (links != NULL) != (v->links != NULL);
    g_clear_pointer(&v->links, g_array_unref);
    v->links = links;
    if (t.selectable) {
        /* GTK's label brings selecting and copying with it. */
        /* The view around it has the words already. */
        if (!v->inner) bn_view_set_inner(v, g_object_new(GTK_TYPE_LABEL, "accessible-role", GTK_ACCESSIBLE_ROLE_NONE, NULL));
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
        set_rule(v, selected ? bn_selection_rule(selected) : NULL);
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
    case BN_KIND_INPUT: set_field(v, &in); break;
    case BN_KIND_CONTROL: set_control(v, &in); break;
    case BN_KIND_NATIVE: set_element(v, &in); break;
    case BN_KIND_SCROLL: set_scroll(v, &in); break;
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
    refonting = TRUE;
    if (v->content && (v->kind == BN_KIND_TEXT || v->kind == BN_KIND_INPUT)) read_content(v);
    refonting = FALSE;
    gtk_widget_queue_draw(GTK_WIDGET(v));
}
