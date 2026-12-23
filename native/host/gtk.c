/* GTK 4 host. See native_host.h for the interface. */
#include "native_host.h"

#include <gtk/gtk.h>
#include <string.h>

typedef struct {
    uint64_t id;
    uint64_t parent;
    uint32_t kind;
    gboolean grow;
    GtkWidget *widget;
    gulong changed; /* handler to silence while the app itself changes the widget */
} Entry;

typedef struct {
    uint32_t kind;
    uint64_t id;
    double number;
    char *text;
} Event;

static GtkWidget *window;
static GHashTable *entries; /* id -> Entry */
static GQueue events = G_QUEUE_INIT;
static Event current;

static Entry *entry_of(uint64_t id) {
    return entries ? g_hash_table_lookup(entries, &id) : NULL;
}

static char *copy_text(const uint8_t *text, size_t len) {
    return g_strndup((const char *)text, len);
}

/* ---- events ---- */

static void push(uint32_t kind, uint64_t id, double number, const char *text) {
    Event *ev = g_new0(Event, 1);
    ev->kind = kind;
    ev->id = id;
    ev->number = number;
    ev->text = g_strdup(text);
    g_queue_push_tail(&events, ev);
}

static void on_press(GtkButton *button, gpointer data) {
    (void)button;
    push(BN_EV_PRESS, ((Entry *)data)->id, 0, NULL);
}

static void on_toggle(GtkCheckButton *check, gpointer data) {
    push(BN_EV_TOGGLE, ((Entry *)data)->id, gtk_check_button_get_active(check), NULL);
}

static void on_text(GtkEditable *field, gpointer data) {
    push(BN_EV_TEXT, ((Entry *)data)->id, 0, gtk_editable_get_text(field));
}

static void on_slide(GtkRange *range, gpointer data) {
    push(BN_EV_NUMBER, ((Entry *)data)->id, gtk_range_get_value(range), NULL);
}

static gboolean on_close(GtkWindow *w, gpointer data) {
    (void)w, (void)data;
    push(BN_EV_CLOSE, 0, 0, NULL);
    return TRUE; /* the app closes the window with bn_close */
}

static void take_event(void) {
    Event *ev = g_queue_pop_head(&events);
    g_free(current.text);
    current = (Event){0};
    if (ev) {
        current = *ev;
        g_free(ev);
    }
}

uint32_t bn_next(uint32_t block) {
    while (g_queue_is_empty(&events)) {
        if (!g_main_context_iteration(NULL, block != 0) && !block) break;
    }
    take_event();
    return current.kind;
}

uint64_t bn_event_id(void) { return current.id; }
double bn_event_number(void) { return current.number; }
size_t bn_event_text_len(void) { return current.text ? strlen(current.text) : 0; }

void bn_event_text(uint8_t *out, size_t cap) {
    size_t len = bn_event_text_len();
    if (len) memcpy(out, current.text, MIN(len, cap));
}

/* ---- window ---- */

uint32_t bn_open(const uint8_t *title, size_t title_len, uint32_t width, uint32_t height) {
    if (window || !gtk_init_check()) return 0;
    entries = g_hash_table_new_full(g_int64_hash, g_int64_equal, NULL, g_free);
    window = gtk_window_new();
    char *t = copy_text(title, title_len);
    gtk_window_set_title(GTK_WINDOW(window), t);
    g_free(t);
    gtk_window_set_default_size(GTK_WINDOW(window), (int)width, (int)height);
    g_signal_connect(window, "close-request", G_CALLBACK(on_close), NULL);
    /* The window's own column holds whatever is declared at the top of the tree. */
    gtk_window_set_child(GTK_WINDOW(window), gtk_box_new(GTK_ORIENTATION_VERTICAL, 0));
    gtk_window_present(GTK_WINDOW(window));
    return 1;
}

void bn_close(void) {
    if (!window) return;
    gtk_window_destroy(GTK_WINDOW(window));
    window = NULL;
    g_clear_pointer(&entries, g_hash_table_destroy);
    while (!g_queue_is_empty(&events)) take_event();
    take_event();
    while (g_main_context_iteration(NULL, FALSE)) {}
}

/* ---- widgets ---- */

static GtkBox *box_of(uint64_t id) {
    if (id == 0) return window ? GTK_BOX(gtk_window_get_child(GTK_WINDOW(window))) : NULL;
    Entry *e = entry_of(id);
    return e && GTK_IS_BOX(e->widget) ? GTK_BOX(e->widget) : NULL;
}

static void place(Entry *e) {
    /* `grow` works along the parent. Across it, text and buttons keep their own size. */
    GtkBox *box = box_of(e->parent);
    gboolean in_row = gtk_orientable_get_orientation(GTK_ORIENTABLE(box)) == GTK_ORIENTATION_HORIZONTAL;
    gboolean wide = e->kind == BN_FIELD || e->kind == BN_SLIDER;
    gboolean compact = e->kind == BN_LABEL || e->kind == BN_BUTTON || e->kind == BN_CHECKBOX;
    gtk_widget_set_hexpand(e->widget, in_row && e->grow);
    gtk_widget_set_vexpand(e->widget, !in_row && e->grow && !wide);
    if (in_row) gtk_widget_set_valign(e->widget, GTK_ALIGN_CENTER);
    else if (compact) gtk_widget_set_halign(e->widget, GTK_ALIGN_START);
}

void bn_create(uint64_t id, uint32_t kind, uint64_t parent, uint64_t after) {
    GtkBox *box = box_of(parent);
    if (!box || entry_of(id)) return;
    Entry *e = g_new0(Entry, 1);
    *e = (Entry){.id = id, .parent = parent, .kind = kind};
    switch (kind) {
    case BN_COLUMN: e->widget = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0); break;
    case BN_ROW: e->widget = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0); break;
    case BN_LABEL:
        e->widget = gtk_label_new("");
        gtk_label_set_xalign(GTK_LABEL(e->widget), 0);
        break;
    case BN_BUTTON:
        e->widget = gtk_button_new_with_label("");
        g_signal_connect(e->widget, "clicked", G_CALLBACK(on_press), e);
        break;
    case BN_CHECKBOX:
        e->widget = gtk_check_button_new_with_label("");
        e->changed = g_signal_connect(e->widget, "toggled", G_CALLBACK(on_toggle), e);
        break;
    case BN_FIELD:
        e->widget = gtk_entry_new();
        e->changed = g_signal_connect(e->widget, "changed", G_CALLBACK(on_text), e);
        break;
    case BN_SLIDER:
        e->widget = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0, 1, 0.01);
        gtk_scale_set_draw_value(GTK_SCALE(e->widget), FALSE);
        e->changed = g_signal_connect(e->widget, "value-changed", G_CALLBACK(on_slide), e);
        break;
    default: g_free(e); return;
    }
    g_hash_table_insert(entries, &e->id, e);
    Entry *sibling = after ? entry_of(after) : NULL;
    gtk_box_insert_child_after(box, e->widget, sibling ? sibling->widget : NULL);
    place(e);
}

static gboolean is_inside(gpointer key, gpointer value, gpointer ancestor) {
    (void)key;
    GtkWidget *w = ((Entry *)value)->widget;
    return w == ancestor || gtk_widget_is_ancestor(w, ancestor);
}

void bn_remove(uint64_t id) {
    Entry *e = entry_of(id);
    if (!e) return;
    GtkWidget *widget = e->widget;
    GtkBox *box = box_of(e->parent);
    /* Losing focus or its text while it is torn down must not reach the app as an edit. */
    GHashTableIter it;
    gpointer value;
    g_hash_table_iter_init(&it, entries);
    while (g_hash_table_iter_next(&it, NULL, &value)) {
        if (is_inside(NULL, value, widget)) g_signal_handlers_disconnect_by_data(((Entry *)value)->widget, value);
    }
    g_hash_table_foreach_remove(entries, is_inside, widget);
    gtk_box_remove(box, widget);
}

void bn_move(uint64_t id, uint64_t after) {
    Entry *e = entry_of(id);
    if (!e) return;
    Entry *sibling = after ? entry_of(after) : NULL;
    gtk_box_reorder_child_after(box_of(e->parent), e->widget, sibling ? sibling->widget : NULL);
}

/* ---- properties ---- */

static void silence(Entry *e, gboolean on) {
    if (!e->changed) return;
    if (on) g_signal_handler_block(e->widget, e->changed);
    else g_signal_handler_unblock(e->widget, e->changed);
}

void bn_set_text(uint64_t id, const uint8_t *text, size_t len) {
    Entry *e = entry_of(id);
    if (!e) return;
    char *t = copy_text(text, len);
    silence(e, TRUE);
    switch (e->kind) {
    case BN_LABEL: gtk_label_set_text(GTK_LABEL(e->widget), t); break;
    case BN_BUTTON: gtk_button_set_label(GTK_BUTTON(e->widget), t); break;
    case BN_CHECKBOX: gtk_check_button_set_label(GTK_CHECK_BUTTON(e->widget), t); break;
    case BN_FIELD:
        if (strcmp(gtk_editable_get_text(GTK_EDITABLE(e->widget)), t) != 0) {
            /* Replacing the text would send the cursor to the start while the user is typing. */
            int at = gtk_editable_get_position(GTK_EDITABLE(e->widget));
            gtk_editable_set_text(GTK_EDITABLE(e->widget), t);
            gtk_editable_set_position(GTK_EDITABLE(e->widget), MIN(at, (int)g_utf8_strlen(t, -1)));
        }
        break;
    default: break;
    }
    silence(e, FALSE);
    g_free(t);
}

void bn_set_hint(uint64_t id, const uint8_t *text, size_t len) {
    Entry *e = entry_of(id);
    if (!e || e->kind != BN_FIELD) return;
    char *t = copy_text(text, len);
    gtk_entry_set_placeholder_text(GTK_ENTRY(e->widget), t);
    g_free(t);
}

void bn_set_range(uint64_t id, double lo, double hi) {
    Entry *e = entry_of(id);
    if (!e || e->kind != BN_SLIDER) return;
    silence(e, TRUE);
    gtk_range_set_range(GTK_RANGE(e->widget), lo, hi);
    gtk_range_set_increments(GTK_RANGE(e->widget), (hi - lo) / 100, (hi - lo) / 10);
    gtk_scale_set_digits(GTK_SCALE(e->widget), 6); /* also what GTK rounds the value to */
    silence(e, FALSE);
}

void bn_set_value(uint64_t id, double value) {
    Entry *e = entry_of(id);
    if (!e) return;
    silence(e, TRUE);
    if (e->kind == BN_CHECKBOX) gtk_check_button_set_active(GTK_CHECK_BUTTON(e->widget), value != 0);
    else if (e->kind == BN_SLIDER) gtk_range_set_value(GTK_RANGE(e->widget), value);
    silence(e, FALSE);
}

void bn_set_enabled(uint64_t id, uint32_t on) {
    Entry *e = entry_of(id);
    if (e) gtk_widget_set_sensitive(e->widget, on != 0);
}

void bn_set_box(uint64_t id, uint32_t gap, uint32_t pad, uint32_t grow) {
    Entry *e = entry_of(id);
    if (!e) return;
    e->grow = grow != 0;
    if (GTK_IS_BOX(e->widget)) {
        gtk_box_set_spacing(GTK_BOX(e->widget), (int)gap);
        gtk_widget_set_margin_start(e->widget, (int)pad);
        gtk_widget_set_margin_end(e->widget, (int)pad);
        gtk_widget_set_margin_top(e->widget, (int)pad);
        gtk_widget_set_margin_bottom(e->widget, (int)pad);
    }
    place(e);
}

/* ---- tests ---- */

void bn_probe_press(uint64_t id) {
    Entry *e = entry_of(id);
    if (!e || !gtk_widget_is_sensitive(e->widget)) return;
    if (e->kind == BN_BUTTON) g_signal_emit_by_name(e->widget, "clicked");
    else if (e->kind == BN_CHECKBOX) gtk_widget_activate(e->widget);
}

void bn_probe_type(uint64_t id, const uint8_t *text, size_t len) {
    Entry *e = entry_of(id);
    if (!e || e->kind != BN_FIELD) return;
    char *t = copy_text(text, len);
    int at = gtk_editable_get_position(GTK_EDITABLE(e->widget));
    gtk_editable_insert_text(GTK_EDITABLE(e->widget), t, (int)len, &at);
    gtk_editable_set_position(GTK_EDITABLE(e->widget), at);
    g_free(t);
}

void bn_probe_slide(uint64_t id, double value) {
    Entry *e = entry_of(id);
    if (e && e->kind == BN_SLIDER) gtk_range_set_value(GTK_RANGE(e->widget), value);
}

static void dump(GtkWidget *w, GString *out) {
    if (GTK_IS_BOX(w)) {
        gboolean row = gtk_orientable_get_orientation(GTK_ORIENTABLE(w)) == GTK_ORIENTATION_HORIZONTAL;
        g_string_append(out, row ? "row(" : "col(");
        for (GtkWidget *c = gtk_widget_get_first_child(w); c; c = gtk_widget_get_next_sibling(c)) dump(c, out);
        g_string_append_c(out, ')');
    } else if (GTK_IS_LABEL(w)) {
        g_string_append_printf(out, "label[%s]", gtk_label_get_text(GTK_LABEL(w)));
    } else if (GTK_IS_CHECK_BUTTON(w)) {
        GtkCheckButton *c = GTK_CHECK_BUTTON(w);
        g_string_append_printf(out, "check[%s|%d]", gtk_check_button_get_label(c), gtk_check_button_get_active(c));
    } else if (GTK_IS_BUTTON(w)) {
        g_string_append_printf(out, "button[%s]", gtk_button_get_label(GTK_BUTTON(w)));
    } else if (GTK_IS_ENTRY(w)) {
        g_string_append_printf(out, "field[%s|%d]", gtk_editable_get_text(GTK_EDITABLE(w)),
                               gtk_editable_get_position(GTK_EDITABLE(w)));
    } else if (GTK_IS_SCALE(w)) {
        g_string_append_printf(out, "slider[%.2f]", gtk_range_get_value(GTK_RANGE(w)));
    }
    if (!gtk_widget_get_sensitive(w)) g_string_append_c(out, '-');
}

size_t bn_probe_dump(uint8_t *out, size_t cap) {
    GString *s = g_string_new(NULL);
    if (window) dump(gtk_window_get_child(GTK_WINDOW(window)), s);
    size_t len = s->len;
    if (len) memcpy(out, s->str, MIN(len, cap));
    g_string_free(s, TRUE);
    return len;
}
