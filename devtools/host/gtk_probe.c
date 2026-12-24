/* Ported from nsh crates/nsh-platform-linux/src/agent.rs and synth.rs (Apache-2.0, Copyright 2026 Longbridge), changed. */
/* For tools that drive a running app: what only the real widgets know, what they do by themselves
 * with a key, and pictures of the window. Built into programs that use `devtools`, never into others.
 * Everything here is for the main thread, like the rest of the host. */
/* Belongs next to this header: a package cannot compile files of another one. */
#include "../../desktop/host/gtk_host.h"
#include <glib-unix.h>

/* The window, or NULL before the app has drawn anything. The node of the page has the id 1. */
static GtkWindow *shown_window(void) {
    BnView *page = bn_find(1);
    GtkRoot *root = page ? gtk_widget_get_root(GTK_WIDGET(page)) : NULL;
    return root && GTK_IS_WINDOW(root) ? GTK_WINDOW(root) : NULL;
}

/* The view with the keyboard focus. */
static BnView *focused_view(void) {
    GtkWindow *w = shown_window();
    GtkWidget *f = w ? gtk_window_get_focus(w) : NULL;
    return f ? bn_owner(f) : NULL;
}

/* ---- what the widgets know ---- */

static void put_scrolls(GtkWidget *w, GString *out) {
    if (BN_IS_VIEW(w) && BN_VIEW(w)->holder) {
        GtkScrolledWindow *s = GTK_SCROLLED_WINDOW(BN_VIEW(w)->inner);
        g_string_append_printf(out, "scroll %" G_GUINT64_FORMAT " %g %g\n", BN_VIEW(w)->id,
            gtk_adjustment_get_value(gtk_scrolled_window_get_hadjustment(s)), gtk_adjustment_get_value(gtk_scrolled_window_get_vadjustment(s)));
    }
    for (GtkWidget *c = gtk_widget_get_first_child(w); c; c = gtk_widget_get_next_sibling(c)) put_scrolls(c, out);
}

static void put_field(GtkWidget *edit, GString *out) {
    char *text;
    int from, to, cursor;
    if (GTK_IS_EDITABLE(edit)) {
        text = g_strdup(gtk_editable_get_text(GTK_EDITABLE(edit)));
        cursor = gtk_editable_get_position(GTK_EDITABLE(edit));
        if (!gtk_editable_get_selection_bounds(GTK_EDITABLE(edit), &from, &to)) from = to = cursor;
    } else {
        GtkTextBuffer *b = gtk_text_view_get_buffer(GTK_TEXT_VIEW(edit));
        GtkTextIter a, z, at;
        gtk_text_buffer_get_bounds(b, &a, &z);
        text = gtk_text_buffer_get_text(b, &a, &z, TRUE);
        gtk_text_buffer_get_iter_at_mark(b, &at, gtk_text_buffer_get_insert(b));
        cursor = gtk_text_iter_get_offset(&at);
        gtk_text_buffer_get_selection_bounds(b, &a, &z);
        from = gtk_text_iter_get_offset(&a);
        to = gtk_text_iter_get_offset(&z);
    }
    int anchor = cursor == from ? to : from;
    g_string_append_printf(out, "field %zu %zu\n%s", (size_t)(g_utf8_offset_to_pointer(text, anchor) - text), (size_t)(g_utf8_offset_to_pointer(text, cursor) - text), text);
    g_free(text);
}

/* Lines: `focus` with the id of the focused node or 0, a `scroll` with an id and how far it is
 * scrolled for each scrolling node, and at last, if a field has the focus, `field` with both ends of
 * its selection in bytes, then its text up to the end. Returns the length, whatever `cap` is. */
size_t bn_sight(uint8_t *out, size_t cap) {
    GtkWindow *w = shown_window();
    if (!w) return 0;
    GString *s = g_string_new(NULL);
    BnView *f = focused_view();
    g_string_append_printf(s, "focus %" G_GUINT64_FORMAT "\n", f ? f->id : (guint64)0);
    put_scrolls(GTK_WIDGET(w), s);
    if (f && f->edit) put_field(f->edit, s);
    size_t len = s->len;
    memcpy(out, s->str, MIN(len, cap));
    g_string_free(s, TRUE);
    return len;
}

/* ---- keys and text ---- */

static gboolean can_edit(GtkWidget *edit) {
    return GTK_IS_EDITABLE(edit) ? gtk_editable_get_editable(GTK_EDITABLE(edit)) : gtk_text_view_get_editable(GTK_TEXT_VIEW(edit));
}

static gboolean insert(GtkWidget *edit, const char *text) {
    if (!can_edit(edit)) return FALSE;
    if (GTK_IS_EDITABLE(edit)) {
        g_signal_emit_by_name(edit, "insert-at-cursor", text);
    } else {
        GtkTextBuffer *b = gtk_text_view_get_buffer(GTK_TEXT_VIEW(edit));
        gtk_text_buffer_begin_user_action(b);
        gtk_text_buffer_delete_selection(b, TRUE, TRUE);
        gtk_text_buffer_insert_interactive_at_cursor(b, text, -1, TRUE);
        gtk_text_buffer_end_user_action(b);
    }
    return TRUE;
}

static void move_cursor(GtkWidget *edit, GtkMovementStep step, int count, uint32_t mods) {
    g_signal_emit_by_name(edit, "move-cursor", step, count, (gboolean)((mods & BN_SHIFT) != 0));
}

/* What GTK's own key bindings of a text widget do. */
static gboolean edit_key(GtkWidget *edit, const char *key, uint32_t mods) {
    gboolean ctrl = (mods & BN_CTRL) != 0, lines = !GTK_IS_EDITABLE(edit);
    if (mods & (BN_ALT | BN_SUPER)) return FALSE;
    if (!ctrl && g_utf8_strlen(key, -1) == 1) return insert(edit, key);
    if (ctrl && strlen(key) == 1) {
        const char *action = NULL;
        switch (g_ascii_tolower(key[0])) {
        case 'a': action = "selection.select-all"; break;
        case 'c': action = "clipboard.copy"; break;
        case 'x': action = "clipboard.cut"; break;
        case 'v': action = "clipboard.paste"; break;
        case 'z': action = mods & BN_SHIFT ? "text.redo" : "text.undo"; break;
        case 'y': action = "text.redo"; break;
        }
        if (action) gtk_widget_activate_action(edit, action, NULL);
        return action != NULL;
    }
    if (strcmp(key, "ArrowLeft") == 0) move_cursor(edit, ctrl ? GTK_MOVEMENT_WORDS : GTK_MOVEMENT_VISUAL_POSITIONS, -1, mods);
    else if (strcmp(key, "ArrowRight") == 0) move_cursor(edit, ctrl ? GTK_MOVEMENT_WORDS : GTK_MOVEMENT_VISUAL_POSITIONS, 1, mods);
    else if (strcmp(key, "Home") == 0) move_cursor(edit, ctrl ? GTK_MOVEMENT_BUFFER_ENDS : GTK_MOVEMENT_DISPLAY_LINE_ENDS, -1, mods);
    else if (strcmp(key, "End") == 0) move_cursor(edit, ctrl ? GTK_MOVEMENT_BUFFER_ENDS : GTK_MOVEMENT_DISPLAY_LINE_ENDS, 1, mods);
    else if (lines && strcmp(key, "ArrowUp") == 0) move_cursor(edit, ctrl ? GTK_MOVEMENT_PARAGRAPHS : GTK_MOVEMENT_DISPLAY_LINES, -1, mods);
    else if (lines && strcmp(key, "ArrowDown") == 0) move_cursor(edit, ctrl ? GTK_MOVEMENT_PARAGRAPHS : GTK_MOVEMENT_DISPLAY_LINES, 1, mods);
    else if (lines && strcmp(key, "PageUp") == 0) move_cursor(edit, GTK_MOVEMENT_PAGES, -1, mods);
    else if (lines && strcmp(key, "PageDown") == 0) move_cursor(edit, GTK_MOVEMENT_PAGES, 1, mods);
    else if (strcmp(key, "Enter") == 0 && !ctrl && lines) return insert(edit, "\n");
    else if (strcmp(key, "Enter") == 0 && !mods) g_signal_emit_by_name(edit, "activate");
    else if (!can_edit(edit)) return FALSE;
    else if (strcmp(key, "Backspace") == 0 && ctrl) g_signal_emit_by_name(edit, "delete-from-cursor", GTK_DELETE_WORD_ENDS, -1);
    else if (strcmp(key, "Backspace") == 0) g_signal_emit_by_name(edit, "backspace");
    else if (strcmp(key, "Delete") == 0) g_signal_emit_by_name(edit, "delete-from-cursor", ctrl ? GTK_DELETE_WORD_ENDS : GTK_DELETE_CHARS, 1);
    else return FALSE;
    return TRUE;
}

/* What GTK's own key bindings of a control do. */
static gboolean control_key(GtkWidget *control, const char *key, uint32_t mods) {
    if (mods) return FALSE;
    if (GTK_IS_RANGE(control)) {
        static const struct { const char *key; GtkScrollType to; } moves[] = {
            {"ArrowLeft", GTK_SCROLL_STEP_LEFT}, {"ArrowRight", GTK_SCROLL_STEP_RIGHT}, {"ArrowUp", GTK_SCROLL_STEP_UP}, {"ArrowDown", GTK_SCROLL_STEP_DOWN},
            {"PageUp", GTK_SCROLL_PAGE_UP}, {"PageDown", GTK_SCROLL_PAGE_DOWN}, {"Home", GTK_SCROLL_START}, {"End", GTK_SCROLL_END}};
        for (size_t i = 0; i < G_N_ELEMENTS(moves); i++) {
            if (strcmp(moves[i].key, key) == 0) { g_signal_emit_by_name(control, "move-slider", moves[i].to); return TRUE; }
        }
        return FALSE;
    }
    if (strcmp(key, "Enter") != 0 && strcmp(key, " ") != 0) return FALSE;
    if (GTK_IS_BUTTON(control)) g_signal_emit_by_name(control, "clicked"); else gtk_widget_activate(control);
    return TRUE;
}

/* Gives a key, named as in BN_EV_KEY, to the focused field or control. Returns whether that used it;
 * if not, the key is the app's. */
uint32_t bn_widget_key(const uint8_t *name, size_t len, uint32_t mods) {
    BnView *v = focused_view();
    if (!v || !gtk_widget_is_sensitive(GTK_WIDGET(v))) return 0;
    char *key = g_strndup((const char *)name, len);
    gboolean used = v->edit ? edit_key(v->edit, key, mods) : v->kind == BN_KIND_CONTROL && v->inner ? control_key(v->inner, key, mods) : FALSE;
    g_free(key);
    return (uint32_t)used;
}

/* Puts a text in place of what is selected in the focused field, as pasting does. */
uint32_t bn_insert_text(const uint8_t *text, size_t len) {
    BnView *v = focused_view();
    if (!v || !v->edit || !gtk_widget_is_sensitive(GTK_WIDGET(v))) return 0;
    char *t = g_strndup((const char *)text, len);
    gboolean done = insert(v->edit, t);
    g_free(t);
    return (uint32_t)done;
}

/* Moves the focus as Tab does, or as Shift and Tab do. */
void bn_move_focus(uint32_t back) {
    GtkWindow *w = shown_window();
    if (!w) return;
    gtk_window_set_focus_visible(w, TRUE);
    gtk_widget_child_focus(GTK_WIDGET(w), back ? GTK_DIR_TAB_BACKWARD : GTK_DIR_TAB_FORWARD);
}

/* Switches the app to dark colors, or back. */
void bn_set_dark(uint32_t on) {
    GtkWindow *w = shown_window();
    if (w) g_object_set(gtk_widget_get_settings(GTK_WIDGET(w)), "gtk-application-prefer-dark-theme", (gboolean)(on != 0), NULL);
}

/* ---- pictures ---- */

static GBytes *picture;

/* Takes a picture of the node `id`, with what is in front of it and behind it, or of the window for 0,
 * as it was last drawn, in the pixels of the screen. Returns the size of the PNG file, or 0 if there
 * is nothing to see. bn_picture_read copies it. */
size_t bn_picture(uint64_t id) {
    g_clear_pointer(&picture, g_bytes_unref);
    GtkWindow *window = shown_window();
    BnView *v = id ? bn_find(id) : NULL;
    if (!window || (id && !v)) return 0;
    GtkWidget *all = GTK_WIDGET(window);
    GskRenderer *renderer = gtk_native_get_renderer(GTK_NATIVE(window));
    GdkSurface *surface = gtk_native_get_surface(GTK_NATIVE(window));
    int w = gtk_widget_get_width(all), h = gtk_widget_get_height(all);
    if (!renderer || !surface || w <= 0 || h <= 0) return 0;
    graphene_rect_t part = GRAPHENE_RECT_INIT(0, 0, (float)w, (float)h), whole = part;
    if (v && (!gtk_widget_compute_bounds(GTK_WIDGET(v), all, &part) || !graphene_rect_intersection(&part, &whole, &part))) return 0;
    float scale = (float)gdk_surface_get_scale(surface);
    graphene_rect_scale(&part, scale, scale, &part);
    graphene_rect_round_extents(&part, &part);

    GdkPaintable *content = gtk_widget_paintable_new(all);
    GtkSnapshot *s = gtk_snapshot_new();
    gtk_snapshot_scale(s, scale, scale);
    gdk_paintable_snapshot(content, GDK_SNAPSHOT(s), w, h);
    GskRenderNode *node = gtk_snapshot_free_to_node(s);
    g_object_unref(content);
    if (!node) return 0;
    GdkTexture *texture = gsk_renderer_render_texture(renderer, node, &part);
    gsk_render_node_unref(node);
    if (!texture) return 0;
    picture = gdk_texture_save_to_png_bytes(texture);
    g_object_unref(texture);
    return picture ? g_bytes_get_size(picture) : 0;
}

/* Copies the picture last taken and lets go of it. */
void bn_picture_read(uint8_t *out, size_t cap) {
    if (picture) memcpy(out, g_bytes_get_data(picture, NULL), MIN(cap, g_bytes_get_size(picture)));
    g_clear_pointer(&picture, g_bytes_unref);
}

/* ---- waiting for a socket ---- */

static GHashTable *watched; /* descriptor -> source */

static gboolean on_ready(gint fd, GIOCondition condition, gpointer data) {
    (void)condition, (void)data;
    g_hash_table_remove(watched, GINT_TO_POINTER(fd));
    bn_wake();
    return G_SOURCE_REMOVE;
}

/* Forgets a descriptor, as has to be done before it is closed. */
void bn_unwatch(int32_t fd) {
    guint source = watched ? GPOINTER_TO_UINT(g_hash_table_lookup(watched, GINT_TO_POINTER(fd))) : 0;
    if (!source) return;
    g_hash_table_remove(watched, GINT_TO_POINTER(fd));
    g_source_remove(source);
}

/* Makes bn_next return once `fd` can be read, or written too if `write` is not 0. That happens once:
 * ask again for the next time. */
void bn_watch(int32_t fd, uint32_t write) {
    if (!watched) watched = g_hash_table_new(NULL, NULL);
    bn_unwatch(fd);
    GIOCondition until = G_IO_IN | G_IO_HUP | G_IO_ERR | (write ? G_IO_OUT : 0);
    g_hash_table_insert(watched, GINT_TO_POINTER(fd), GUINT_TO_POINTER(g_unix_fd_add(fd, until, on_ready, NULL)));
}
