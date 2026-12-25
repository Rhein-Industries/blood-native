// Ported in part from nsh crates/nsh-platform-linux/src/text_input.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
/* Fields: GTK's own widgets for a line and for several, what the app says of typing into them, and what they tell. */
#include "gtk_host.h"
#include <math.h>
#include <string.h>

/* ---- the text ---- */

static GtkTextBuffer *buffer_of(BnView *v) { return gtk_text_view_get_buffer(GTK_TEXT_VIEW(v->edit)); }
static gboolean is_line(BnView *v) { return GTK_IS_TEXT(v->edit); }

static char *text_of(BnView *v) {
    if (is_line(v)) return g_strdup(gtk_editable_get_text(GTK_EDITABLE(v->edit)));
    GtkTextIter from, to;
    gtk_text_buffer_get_bounds(buffer_of(v), &from, &to);
    return gtk_text_buffer_get_text(buffer_of(v), &from, &to, TRUE);
}

/* What is selected, in characters. Without a selection both are where the caret stands. */
static gboolean selection_of(BnView *v, int *from, int *to) {
    if (is_line(v)) {
        if (gtk_editable_get_selection_bounds(GTK_EDITABLE(v->edit), from, to)) return TRUE;
        *from = *to = gtk_editable_get_position(GTK_EDITABLE(v->edit));
        return FALSE;
    }
    GtkTextIter a, z;
    gboolean some = gtk_text_buffer_get_selection_bounds(buffer_of(v), &a, &z);
    *from = gtk_text_iter_get_offset(&a);
    *to = gtk_text_iter_get_offset(&z);
    return some;
}

gboolean bn_field_has_selection(BnView *v) { int from, to; return v->edit && selection_of(v, &from, &to); }

gboolean bn_field_writes(BnView *v) {
    return v->edit && gtk_widget_is_sensitive(v->edit) && (is_line(v) ? gtk_editable_get_editable(GTK_EDITABLE(v->edit)) : gtk_text_view_get_editable(GTK_TEXT_VIEW(v->edit)));
}

gboolean bn_field_at_start(BnView *v) {
    int from, to;
    return v->edit && !selection_of(v, &from, &to) && from == 0;
}

/* ---- what it tells ---- */

static gboolean on_caret_due(gpointer data) {
    BnView *v = data;
    v->caret_due = 0;
    if (!v->edit || !gtk_widget_is_focus(v->edit)) return G_SOURCE_REMOVE;
    graphene_rect_t r;
    if (is_line(v)) {
        gtk_text_compute_cursor_extents(GTK_TEXT(v->edit), (gsize)gtk_editable_get_position(GTK_EDITABLE(v->edit)), &r, NULL);
    } else {
        GtkTextIter at;
        GdkRectangle box;
        int x, y;
        gtk_text_buffer_get_iter_at_mark(buffer_of(v), &at, gtk_text_buffer_get_insert(buffer_of(v)));
        gtk_text_view_get_iter_location(GTK_TEXT_VIEW(v->edit), &at, &box);
        gtk_text_view_buffer_to_window_coords(GTK_TEXT_VIEW(v->edit), GTK_TEXT_WINDOW_WIDGET, box.x, box.y, &x, &y);
        r = GRAPHENE_RECT_INIT((float)x, (float)y, (float)box.width, (float)box.height);
    }
    graphene_point_t p;
    if (!gtk_widget_compute_point(v->edit, GTK_WIDGET(v), &r.origin, &p)) return G_SOURCE_REMOVE;
    r.origin = p;
    if (graphene_rect_equal(&r, &v->told_caret)) return G_SOURCE_REMOVE;
    v->told_caret = r;
    bn_push((BnEvent){.kind = BN_EV_CARET, .id = v->id, .a = (double)p.x, .b = (double)p.y, .c = (double)r.size.width, .d = (double)r.size.height});
    return G_SOURCE_REMOVE;
}

/* The place is known once GTK has laid the text out. */
void bn_field_caret(BnView *v) {
    if (v->edit && v->typing.tells & BN_TELLS_CARET && !v->caret_due) v->caret_due = g_idle_add_full(GDK_PRIORITY_REDRAW + 5, on_caret_due, v, NULL);
}

void bn_field_caret_anew(BnView *v) {
    v->told_caret = GRAPHENE_RECT_INIT(-1, -1, -1, -1);
    bn_field_caret(v);
}

static void on_text(gpointer source, gpointer data) {
    (void)source;
    BnView *v = data;
    char *t = text_of(v);
    /* What the app wanted before it heard of this is out of date. */
    if (!bn_applying) g_clear_pointer(&v->held, g_free);
    if (v->hint) gtk_widget_queue_draw(GTK_WIDGET(v)); /* the hint comes and goes */
    v->edits++;
    bn_push((BnEvent){.kind = BN_EV_TEXT, .id = v->id, .text = t});
    g_free(t);
}

/* A line that is pressed on what is selected in it is about to drag that, and GTK ends the program if nothing is
 * selected any more when the pointer moves. A key or the app can have taken it away since. */
static void end_drag(GtkWidget *line) {
    GListModel *all = gtk_widget_observe_controllers(line);
    GtkEventController *drag = NULL;
    gboolean by_pointer = FALSE;
    for (guint i = 0; i < g_list_model_get_n_items(all); i++) {
        GtkEventController *c = g_list_model_get_item(all, i);
        if (GTK_IS_GESTURE(c) && gtk_event_controller_get_current_event(c)) by_pointer = TRUE;
        if (GTK_IS_GESTURE_DRAG(c)) drag = c;
        g_object_unref(c); /* the line has it */
    }
    g_object_unref(all);
    if (drag && !by_pointer && gtk_gesture_is_active(GTK_GESTURE(drag))) gtk_event_controller_reset(drag);
}

static void on_select(GObject *o, GParamSpec *p, gpointer data) {
    (void)o, (void)p;
    BnView *v = data;
    bn_field_caret(v);
    int from = 0, to = 0;
    gboolean some = selection_of(v, &from, &to);
    if (!some && is_line(v)) end_drag(v->edit);
    if (bn_applying || !(v->wants & BN_WANTS_SELECT)) return;
    char *t = text_of(v);
    bn_push((BnEvent){.kind = BN_EV_SELECT, .id = v->id, .a = (double)(g_utf8_offset_to_pointer(t, from) - t), .b = (double)(g_utf8_offset_to_pointer(t, to) - t)});
    g_free(t);
}

static void on_submit(GtkText *t, gpointer data) {
    (void)t;
    bn_push((BnEvent){.kind = BN_EV_SUBMIT, .id = ((BnView *)data)->id});
}

/* Whether return sends what is in a field of several lines, with these modifiers. */
gboolean bn_field_sends(BnView *v, uint32_t mods) {
    uint8_t does = v->typing.on_return;
    return v->edit && !is_line(v) && !mods && (does == BN_DOES_SEND || does == BN_DOES_SEND_AND_LEAVE);
}
void bn_field_submit(BnView *v) { on_submit(NULL, v); }

void bn_field_typed(BnView *v, const char *key) { if (v->typing.tells & BN_TELLS_TYPING) bn_push((BnEvent){.kind = BN_EV_TYPING, .id = v->id, .text = key}); }

static void on_scrolled(GtkAdjustment *a, gpointer data) {
    BnView *v = data;
    bn_field_caret(v);
    if (v->wants & BN_WANTS_SCROLL) bn_push((BnEvent){.kind = BN_EV_SCROLL, .id = v->id, .b = gtk_adjustment_get_value(a)});
}

static GtkAdjustment *scroll_of(BnView *v) { return v->edit && !is_line(v) ? gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(v->inner)) : NULL; }

void bn_field_scroll_to(BnView *v, double y) { if (scroll_of(v)) gtk_adjustment_set_value(scroll_of(v), y); }

gboolean bn_field_way(BnView *v, double dy) {
    GtkAdjustment *a = scroll_of(v);
    if (!a) return FALSE;
    double at = gtk_adjustment_get_value(a);
    return (dy < 0 && at > gtk_adjustment_get_lower(a) + 0.5) || (dy > 0 && at + gtk_adjustment_get_page_size(a) < gtk_adjustment_get_upper(a) - 0.5);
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

/* ---- the app's text ---- */

/* Puts `text` in place of what is there and leaves the cursor where it was. */
static void replace_text(BnView *v, const char *text) {
    char *was = text_of(v);
    gboolean same = strcmp(was, text) == 0;
    g_free(was);
    if (same) return;
    int len = (int)g_utf8_strlen(text, -1);
    bn_applying++;
    if (is_line(v)) {
        GtkEditable *e = GTK_EDITABLE(v->edit);
        int at = gtk_editable_get_position(e);
        gtk_editable_set_text(e, text);
        gtk_editable_set_position(e, MIN(at, len));
    } else {
        GtkTextBuffer *b = buffer_of(v);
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
    gboolean was = v->composing;
    v->composing = text && *text;
    g_free(v->preedit);
    v->preedit = v->composing ? g_strdup(text) : NULL;
    if (v->hint) gtk_widget_queue_draw(GTK_WIDGET(v));
    if ((was || v->composing) && v->typing.tells & BN_TELLS_COMPOSING) bn_push((BnEvent){.kind = BN_EV_COMPOSING, .id = v->id, .text = v->preedit ? v->preedit : ""});
    bn_field_caret(v);
    /* The input method may still have a text to hand over. */
    if (!v->composing && v->held && !v->settling) v->settling = g_idle_add(settle, v);
}

/* ---- what the app does in it ---- */

static int chars_at(const char *text, uint64_t byte) { return (int)g_utf8_strlen(text, (gssize)MIN(byte, strlen(text))); }

void bn_field_select(BnView *v, uint64_t from, uint64_t to) {
    if (!v->edit) return;
    char *t = text_of(v);
    int a = chars_at(t, from), z = chars_at(t, to);
    g_free(t);
    if (is_line(v)) { gtk_editable_select_region(GTK_EDITABLE(v->edit), a, z); return; }
    GtkTextIter start, end;
    gtk_text_buffer_get_iter_at_offset(buffer_of(v), &start, a);
    gtk_text_buffer_get_iter_at_offset(buffer_of(v), &end, z);
    gtk_text_buffer_select_range(buffer_of(v), &end, &start);
    gtk_text_view_scroll_mark_onscreen(GTK_TEXT_VIEW(v->edit), gtk_text_buffer_get_insert(buffer_of(v)));
}

/* GTK's widget is as large as the text may be, without the room around it. */
void bn_field_press(BnView *v, double x, double y, gboolean on) {
    graphene_point_t p;
    if (!gtk_widget_compute_point(GTK_WIDGET(v), v->edit, &GRAPHENE_POINT_INIT((float)x, (float)y), &p)) return;
    if (is_line(v)) {
        GtkEditable *e = GTK_EDITABLE(v->edit);
        int len = gtk_text_get_text_length(GTK_TEXT(v->edit)), best = 0;
        double least = G_MAXDOUBLE;
        /* Letters that run the other way stand in no order. A line as long as that is no line to look at. */
        for (int i = 0; i <= MIN(len, 5000); i++) {
            graphene_rect_t r;
            gtk_text_compute_cursor_extents(GTK_TEXT(v->edit), (gsize)i, &r, NULL);
            double far = fabs((double)(r.origin.x + r.size.width / 2 - p.x));
            if (far < least) { least = far; best = i; }
        }
        int from = 0, to = 0, at = gtk_editable_get_position(e);
        if (on) gtk_editable_select_region(e, gtk_editable_get_selection_bounds(e, &from, &to) && at == from ? to : from == to ? at : from, best);
        else gtk_editable_set_position(e, best);
        return;
    }
    GtkTextIter at;
    int bx, by;
    gtk_text_view_window_to_buffer_coords(GTK_TEXT_VIEW(v->edit), GTK_TEXT_WINDOW_WIDGET, (int)p.x, (int)p.y, &bx, &by);
    gtk_text_view_get_iter_at_location(GTK_TEXT_VIEW(v->edit), &at, MAX(bx, 0), MAX(by, 0));
    if (on) gtk_text_buffer_move_mark(buffer_of(v), gtk_text_buffer_get_insert(buffer_of(v)), &at);
    else gtk_text_buffer_place_cursor(buffer_of(v), &at);
}

/* GTK keeps the input method of its widgets to itself, but hands it to the controller of their keys. */
static GtkIMContext *im_of(GtkWidget *edit) {
    GListModel *all = gtk_widget_observe_controllers(edit);
    GtkIMContext *found = NULL;
    for (guint i = 0; i < g_list_model_get_n_items(all) && !found; i++) {
        GObject *c = g_list_model_get_item(all, i);
        if (GTK_IS_EVENT_CONTROLLER_KEY(c)) found = gtk_event_controller_key_get_im_context(GTK_EVENT_CONTROLLER_KEY(c));
        g_object_unref(c);
    }
    g_object_unref(all);
    return found;
}

/* As the user would, over what is selected. What GTK is told in another way empties the list of steps to undo. In a line
 * what was selected is a step of its own, as it is when GTK pastes there. */
static void insert(BnView *v, const char *text) {
    if (!bn_field_writes(v)) return;
    if (is_line(v)) {
        /* A line has no breaks. */
        char *line = g_strdup(text);
        size_t n = strlen(line);
        while (n && (line[n - 1] == '\n' || line[n - 1] == '\r')) line[--n] = 0;
        char *to = line;
        for (char *p = line; *p; p++) { if (*p == '\r' && p[1] == '\n') continue; *to++ = *p == '\n' || *p == '\r' ? ' ' : *p; }
        *to = 0;
        int from, end;
        if (selection_of(v, &from, &end)) g_signal_emit_by_name(v->edit, "delete-from-cursor", GTK_DELETE_CHARS, 1);
        if (*line) g_signal_emit_by_name(v->edit, "insert-at-cursor", line);
        g_free(line);
        return;
    }
    GtkTextBuffer *b = buffer_of(v);
    gtk_text_buffer_begin_user_action(b);
    gtk_text_buffer_delete_selection(b, TRUE, TRUE);
    if (*text) gtk_text_buffer_insert_interactive_at_cursor(b, text, -1, TRUE);
    gtk_text_buffer_end_user_action(b);
    gtk_text_view_scroll_mark_onscreen(GTK_TEXT_VIEW(v->edit), gtk_text_buffer_get_insert(b));
}

void bn_field_end_composing(BnView *v) {
    if (!v->edit || !v->composing) return;
    char *text = g_strdup(v->preedit);
    guint edits = v->edits;
    GtkIMContext *im = im_of(v->edit);
    if (im) gtk_im_context_reset(im);
    /* Some take it back instead of handing it over. */
    if (v->composing) on_compose(NULL, "", v);
    if (v->edits == edits && text) insert(v, text);
    g_free(text);
}

void bn_field_insert(BnView *v, const char *text) {
    if (!v->edit) return;
    bn_field_end_composing(v);
    insert(v, text);
}

void bn_field_edit(BnView *v, uint8_t what) {
    /* What GTK's own menu does. */
    static const char *const actions[] = {"text.undo", "text.redo", "clipboard.cut", "clipboard.copy", "clipboard.paste", "selection.select-all"};
    if (v->edit && what < G_N_ELEMENTS(actions)) gtk_widget_activate_action(v->edit, actions[what], NULL);
}

void bn_field_select_all(BnView *v) { bn_field_select(v, 0, UINT64_MAX); }

/* ---- pasting ---- */

static void on_goods(const char *goods, gpointer data) {
    struct { uint64_t id; guint64 born; } *to = data;
    BnView *v = bn_find(to->id);
    if (!v || v->born != to->born || !v->edit) return;
    if (*goods) bn_push((BnEvent){.kind = BN_EV_PASTED, .id = v->id, .text = goods});
    char *text = v->typing.tells & BN_HOLDS_PASTE ? NULL : bn_text_in(goods);
    if (text) insert(v, text);
    g_free(text);
}

/* The app hears of all that is pasted, and may keep the field from taking the text. */
static void on_paste(GtkWidget *w, gpointer data) {
    BnView *v = data;
    if (!(v->typing.tells & (BN_TELLS_PASTE | BN_HOLDS_PASTE)) || !bn_field_writes(v)) return;
    g_signal_stop_emission_by_name(w, "paste-clipboard");
    struct { uint64_t id; guint64 born; } to = {v->id, v->born};
    bn_read_goods(G_OBJECT(gtk_widget_get_clipboard(w)), v->typing.paste_most, on_goods, g_memdup2(&to, sizeof to));
}

/* ---- own items in the menu ---- */

static void on_item(GSimpleAction *a, GVariant *which, gpointer data) {
    (void)a;
    BnView *v = data;
    int from = 0, to = 0;
    char *all = NULL;
    if (v->edit) { selection_of(v, &from, &to); all = text_of(v); }
    else if (GTK_IS_LABEL(v->inner)) {
        if (!gtk_label_get_selection_bounds(GTK_LABEL(v->inner), &from, &to)) from = to = 0;
        all = g_strdup(gtk_label_get_text(GTK_LABEL(v->inner)));
    } else return;
    char *some = g_utf8_substring(all, from, to), *text = g_strdup_printf("%s\x1f%s", g_variant_get_string(which, NULL), some);
    bn_push((BnEvent){.kind = BN_EV_MENU_ITEM, .id = v->id, .text = text});
    g_free(text);
    g_free(some);
    g_free(all);
}

/* Hands the items to GTK's widget, which puts them behind its own. */
void bn_view_items(BnView *v) {
    GtkWidget *w = v->edit ? v->edit : GTK_IS_LABEL(v->inner) ? v->inner : NULL;
    if (!w || (!v->items && !g_object_get_data(G_OBJECT(w), "bn-items"))) return;
    if (v->items) {
        GSimpleActionGroup *group = g_simple_action_group_new();
        GSimpleAction *a = g_simple_action_new("item", G_VARIANT_TYPE_STRING);
        g_signal_connect_object(a, "activate", G_CALLBACK(on_item), v, 0);
        g_action_map_add_action(G_ACTION_MAP(group), G_ACTION(a));
        gtk_widget_insert_action_group(w, "items", G_ACTION_GROUP(group));
        g_object_unref(a);
        g_object_unref(group);
    }
    g_object_set_data(G_OBJECT(w), "bn-items", v->items);
    if (GTK_IS_TEXT(w)) gtk_text_set_extra_menu(GTK_TEXT(w), v->items);
    else if (GTK_IS_TEXT_VIEW(w)) gtk_text_view_set_extra_menu(GTK_TEXT_VIEW(w), v->items);
    else gtk_label_set_extra_menu(GTK_LABEL(w), v->items);
}

void bn_view_set_items(BnView *v, BnIn *in) {
    uint16_t n = bn_u16(in);
    GMenu *all = n ? g_menu_new() : NULL;
    for (; n && !in->bad; n--) {
        BnAction a = bn_action(in);
        char *name = bn_dup(a.name), *label = bn_dup(a.label);
        /* GTK takes a single _ for the sign of a letter to press. */
        GString *shown = g_string_new(*label ? label : name);
        g_string_replace(shown, "_", "__", 0);
        GMenuItem *one = g_menu_item_new(shown->str, NULL);
        g_string_free(shown, TRUE);
        g_menu_item_set_action_and_target(one, "items.item", "s", name);
        g_menu_append_item(all, one);
        g_object_unref(one);
        g_free(name);
        g_free(label);
    }
    GMenuModel *was = v->items;
    v->items = all ? G_MENU_MODEL(all) : NULL;
    bn_view_items(v);
    g_clear_object(&was);
}

/* ---- GTK's widget ---- */

void bn_field_release(BnView *v) {
    if (v->settling) g_source_remove(v->settling);
    v->settling = 0;
    if (v->caret_due) g_source_remove(v->caret_due);
    v->caret_due = 0;
    if (v->edit && !is_line(v)) {
        g_signal_handlers_disconnect_by_data(buffer_of(v), v);
        if (v->inner) g_signal_handlers_disconnect_by_data(scroll_of(v), v);
    }
    if (v->edit) g_signal_handlers_disconnect_by_data(v->edit, v);
    v->edit = NULL;
    v->composing = FALSE;
    g_clear_pointer(&v->preedit, g_free);
    g_clear_pointer(&v->held, g_free);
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
        g_signal_connect(gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(scroller)), "value-changed", G_CALLBACK(on_scrolled), v);
    } else {
        /* GTK hides a bare text widget from screen readers, as it is a part of an entry elsewhere. One with a list is a
         * text box, too, which says that the list is open: GTK would not say of a combo box that one can write there. */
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
    g_signal_connect(t, "paste-clipboard", G_CALLBACK(on_paste), v);
    bn_update_bars(v);
    bn_view_items(v);
    bn_view_speak(v);
    if (had) bn_grab(v, FALSE);
}

static void set_hint(BnView *v, BnField f, const char *hint) {
    if (is_line(v)) {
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

/* What input methods and keyboards on the screen are told. */
static GtkInputPurpose purpose_of(uint8_t purpose, const BnTyping *t) {
    static const GtkInputPurpose by_content[] = {GTK_INPUT_PURPOSE_FREE_FORM, GTK_INPUT_PURPOSE_PASSWORD, GTK_INPUT_PURPOSE_EMAIL, GTK_INPUT_PURPOSE_NUMBER, GTK_INPUT_PURPOSE_PHONE, GTK_INPUT_PURPOSE_URL, GTK_INPUT_PURPOSE_FREE_FORM};
    if (purpose == 1 || t->secret) return GTK_INPUT_PURPOSE_PASSWORD;
    switch (t->keyboard) {
    case BN_KEYS_EMAIL: return GTK_INPUT_PURPOSE_EMAIL;
    case BN_KEYS_URL: return GTK_INPUT_PURPOSE_URL;
    case BN_KEYS_PHONE: return GTK_INPUT_PURPOSE_PHONE;
    case BN_KEYS_DIGITS: return GTK_INPUT_PURPOSE_DIGITS;
    case BN_KEYS_DECIMAL: case BN_KEYS_SIGNED: return GTK_INPUT_PURPOSE_NUMBER;
    default: return purpose < G_N_ELEMENTS(by_content) ? by_content[purpose] : GTK_INPUT_PURPOSE_FREE_FORM;
    }
}

static GtkInputHints hints_of(GtkInputPurpose purpose, const BnTyping *t) {
    GtkInputHints h = purpose == GTK_INPUT_PURPOSE_FREE_FORM ? GTK_INPUT_HINT_NONE : GTK_INPUT_HINT_NO_EMOJI;
    if (t->spelling == 2) h |= GTK_INPUT_HINT_SPELLCHECK;
    if (t->spelling == 1 || (!t->spelling && purpose != GTK_INPUT_PURPOSE_FREE_FORM)) h |= GTK_INPUT_HINT_NO_SPELLCHECK;
    if (t->correct == 2) h |= GTK_INPUT_HINT_WORD_COMPLETION;
    if (t->capitals == BN_CAPS_NONE) h |= GTK_INPUT_HINT_LOWERCASE;
    if (t->capitals == BN_CAPS_SENTENCES) h |= GTK_INPUT_HINT_UPPERCASE_SENTENCES;
    if (t->capitals == BN_CAPS_WORDS) h |= GTK_INPUT_HINT_UPPERCASE_WORDS;
    if (t->capitals == BN_CAPS_ALL) h |= GTK_INPUT_HINT_UPPERCASE_CHARS;
    if (t->keyboard == BN_KEYS_NONE) h |= GTK_INPUT_HINT_INHIBIT_OSK;
    if (t->secret || purpose == GTK_INPUT_PURPOSE_PASSWORD) h |= GTK_INPUT_HINT_PRIVATE;
    return h;
}

/* All about the field but its text. */
static void set_ways(BnView *v, BnField f) {
    char *hint = bn_dup(f.hint);
    GtkInputPurpose purpose = purpose_of(f.purpose, &v->typing);
    GtkInputHints hints = hints_of(purpose, &v->typing);
    if (v->typing.caret) f.letters.caret = v->typing.caret;
    if (v->typing.selection) f.letters.selection = v->typing.selection;
    /* 0 would be the system's color. This cannot be seen either. */
    if (v->typing.hide_caret) f.letters.caret = 1;
    bn_view_rule(v, bn_rule(f.style, &f.letters, f.hint_color));
    char *spoken = bn_dup(f.letters.lang);
    pango_context_set_language(gtk_widget_get_pango_context(v->edit), *spoken ? bn_language_of(spoken) : bn_language());
    g_free(spoken);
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
    g_free(hint);
    bn_field_caret(v);
}

void bn_field_set(BnView *v, BnIn *in) {
    BnField f = bn_field(in);
    if (in->bad) return;
    if (!v->edit || !!f.multiline == is_line(v)) make_edit(v, f.multiline);
    set_ways(v, f);
    char *text = bn_dup(f.text);
    put_text(v, text);
    g_free(text);
}

/* The text stays, as the user may have written on since the app last said what it is. */
void bn_field_restyle(BnView *v) {
    if (!v->edit || !v->content) return;
    BnIn in = {v->content, v->content + v->content_len, 0};
    BnField f = bn_field(&in);
    if (!in.bad && !!f.multiline != is_line(v)) set_ways(v, f);
}
