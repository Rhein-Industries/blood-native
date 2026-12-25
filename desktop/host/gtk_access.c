/* What screen readers are told about a view. GTK hands it on to AT-SPI. Moving a screen reader's focus is ported from
 * nsh crates/nsh-platform-linux/src/access.rs (Apache-2.0, Copyright 2026 Longbridge), changed. */
#define _GNU_SOURCE
#include "gtk_host.h"
#include <dlfcn.h>
#include <math.h>

typedef struct { char *name, *label; } BnAct; /* one of the app's own actions, in `acts` of a view */

static gboolean is_more(uint8_t role) { return role == BN_ROLE_SPIN_BUTTON || role == BN_ROLE_COMBOBOX; }

GtkAccessibleRole bn_role_of(uint8_t role, uint32_t kind) {
    static const GtkAccessibleRole roles[] = {
        [BN_ROLE_BUTTON] = GTK_ACCESSIBLE_ROLE_BUTTON, [BN_ROLE_LINK] = GTK_ACCESSIBLE_ROLE_LINK,
        [BN_ROLE_CHECKBOX] = GTK_ACCESSIBLE_ROLE_CHECKBOX, [BN_ROLE_SWITCH] = GTK_ACCESSIBLE_ROLE_SWITCH,
        [BN_ROLE_RADIO] = GTK_ACCESSIBLE_ROLE_RADIO, [BN_ROLE_RADIO_GROUP] = GTK_ACCESSIBLE_ROLE_RADIO_GROUP,
        [BN_ROLE_SLIDER] = GTK_ACCESSIBLE_ROLE_SLIDER, [BN_ROLE_PROGRESS] = GTK_ACCESSIBLE_ROLE_PROGRESS_BAR,
        [BN_ROLE_IMAGE] = GTK_ACCESSIBLE_ROLE_IMG, [BN_ROLE_HEADING] = GTK_ACCESSIBLE_ROLE_HEADING,
        [BN_ROLE_LIST] = GTK_ACCESSIBLE_ROLE_LIST, [BN_ROLE_LIST_ITEM] = GTK_ACCESSIBLE_ROLE_LIST_ITEM,
        [BN_ROLE_LISTBOX] = GTK_ACCESSIBLE_ROLE_LIST_BOX, [BN_ROLE_OPTION] = GTK_ACCESSIBLE_ROLE_OPTION,
        [BN_ROLE_COMBOBOX] = GTK_ACCESSIBLE_ROLE_COMBO_BOX, [BN_ROLE_MENU] = GTK_ACCESSIBLE_ROLE_MENU,
        [BN_ROLE_MENU_BAR] = GTK_ACCESSIBLE_ROLE_MENU_BAR, [BN_ROLE_MENU_ITEM] = GTK_ACCESSIBLE_ROLE_MENU_ITEM,
        [BN_ROLE_MENU_ITEM_CHECKBOX] = GTK_ACCESSIBLE_ROLE_MENU_ITEM_CHECKBOX, [BN_ROLE_MENU_ITEM_RADIO] = GTK_ACCESSIBLE_ROLE_MENU_ITEM_RADIO,
        [BN_ROLE_TAB] = GTK_ACCESSIBLE_ROLE_TAB, [BN_ROLE_TAB_LIST] = GTK_ACCESSIBLE_ROLE_TAB_LIST,
        [BN_ROLE_TAB_PANEL] = GTK_ACCESSIBLE_ROLE_TAB_PANEL, [BN_ROLE_DIALOG] = GTK_ACCESSIBLE_ROLE_DIALOG,
        [BN_ROLE_ALERT_DIALOG] = GTK_ACCESSIBLE_ROLE_ALERT_DIALOG, [BN_ROLE_TOOLTIP] = GTK_ACCESSIBLE_ROLE_TOOLTIP,
        [BN_ROLE_STATUS] = GTK_ACCESSIBLE_ROLE_STATUS, [BN_ROLE_ALERT] = GTK_ACCESSIBLE_ROLE_ALERT,
        [BN_ROLE_TABLE] = GTK_ACCESSIBLE_ROLE_TABLE, [BN_ROLE_ROW] = GTK_ACCESSIBLE_ROLE_ROW, [BN_ROLE_CELL] = GTK_ACCESSIBLE_ROLE_CELL,
        [BN_ROLE_COLUMN_HEADER] = GTK_ACCESSIBLE_ROLE_COLUMN_HEADER, [BN_ROLE_ROW_HEADER] = GTK_ACCESSIBLE_ROLE_ROW_HEADER,
        [BN_ROLE_GRID] = GTK_ACCESSIBLE_ROLE_GRID, [BN_ROLE_TREE] = GTK_ACCESSIBLE_ROLE_TREE,
        [BN_ROLE_TREE_ITEM] = GTK_ACCESSIBLE_ROLE_TREE_ITEM, [BN_ROLE_TOOLBAR] = GTK_ACCESSIBLE_ROLE_TOOLBAR,
        [BN_ROLE_SEPARATOR] = GTK_ACCESSIBLE_ROLE_SEPARATOR, [BN_ROLE_GROUP] = GTK_ACCESSIBLE_ROLE_GROUP,
        [BN_ROLE_REGION] = GTK_ACCESSIBLE_ROLE_REGION, [BN_ROLE_NAVIGATION] = GTK_ACCESSIBLE_ROLE_NAVIGATION,
        [BN_ROLE_SEARCH] = GTK_ACCESSIBLE_ROLE_SEARCH, [BN_ROLE_FORM] = GTK_ACCESSIBLE_ROLE_FORM,
        [BN_ROLE_DOCUMENT] = GTK_ACCESSIBLE_ROLE_DOCUMENT, [BN_ROLE_METER] = GTK_ACCESSIBLE_ROLE_METER,
        [BN_ROLE_SPIN_BUTTON] = GTK_ACCESSIBLE_ROLE_SPIN_BUTTON, [BN_ROLE_TEXT_FIELD] = GTK_ACCESSIBLE_ROLE_TEXT_BOX,
        [BN_ROLE_IMAGE_BUTTON] = GTK_ACCESSIBLE_ROLE_BUTTON, [BN_ROLE_KEYBOARD_KEY] = GTK_ACCESSIBLE_ROLE_BUTTON,
        [BN_ROLE_STATIC_TEXT] = GTK_ACCESSIBLE_ROLE_LABEL, [BN_ROLE_SUMMARY] = GTK_ACCESSIBLE_ROLE_STATUS,
        [BN_ROLE_SCROLL_BAR] = GTK_ACCESSIBLE_ROLE_SCROLLBAR, [BN_ROLE_TIMER] = GTK_ACCESSIBLE_ROLE_TIMER,
        [BN_ROLE_ROW_GROUP] = GTK_ACCESSIBLE_ROLE_ROW_GROUP,
        /* GTK has no word for these two, but reads the name of a group. */
        [BN_ROLE_CODE] = GTK_ACCESSIBLE_ROLE_GROUP, [BN_ROLE_FIGURE] = GTK_ACCESSIBLE_ROLE_GROUP,
    };
    /* GTK's own widget inside a field or a control has the role. A field that is more than one says so around it. */
    if (kind == BN_KIND_CONTROL || (kind == BN_KIND_INPUT && !is_more(role))) return GTK_ACCESSIBLE_ROLE_GENERIC;
    if (role == BN_ROLE_NONE && kind == BN_KIND_TEXT) return GTK_ACCESSIBLE_ROLE_LABEL;
    GtkAccessibleRole r = role < G_N_ELEMENTS(roles) ? roles[role] : GTK_ACCESSIBLE_ROLE_ALERT;
    /* Entries that are not in the table are 0, which GTK uses for alerts. */
    if (r == GTK_ACCESSIBLE_ROLE_ALERT && role != BN_ROLE_ALERT) return GTK_ACCESSIBLE_ROLE_GENERIC;
    return r;
}

/* The next view outwards. */
static BnView *around(BnView *v) { return bn_owner(v->awaits ? v->awaits : gtk_widget_get_parent(GTK_WIDGET(v))); }

static void put(GtkAccessible *a, GtkAccessibleProperty p, const char *text) {
    if (text && *text) gtk_accessible_update_property(a, p, text, -1);
    else gtk_accessible_reset_property(a, p);
}

static void tri_state(GtkAccessible *a, GtkAccessibleState s, uint8_t v) {
    gboolean three = s == GTK_ACCESSIBLE_STATE_CHECKED || s == GTK_ACCESSIBLE_STATE_PRESSED;
    if (!v) gtk_accessible_reset_state(a, s);
    else if (three) gtk_accessible_update_state(a, s, v == 3 ? GTK_ACCESSIBLE_TRISTATE_MIXED : v == 2 ? GTK_ACCESSIBLE_TRISTATE_TRUE : GTK_ACCESSIBLE_TRISTATE_FALSE, -1);
    else gtk_accessible_update_state(a, s, v == 2, -1);
}

static gboolean is_range(uint8_t role) { return role == BN_ROLE_SLIDER || role == BN_ROLE_PROGRESS || role == BN_ROLE_METER || role == BN_ROLE_SPIN_BUTTON || role == BN_ROLE_SCROLL_BAR; }

static void number(GtkAccessible *a, GtkAccessibleProperty p, gboolean set, double x) {
    if (set && isfinite(x)) gtk_accessible_update_property(a, p, x, -1);
    else gtk_accessible_reset_property(a, p);
}

static void flag(GtkAccessible *a, GtkAccessibleProperty p, gboolean on) {
    if (on) gtk_accessible_update_property(a, p, TRUE, -1);
    else gtk_accessible_reset_property(a, p);
}

/* The nodes that name others, whose views may only come later in the same update, and those that are read as one by the
 * texts that are in them. */
static GArray *joined; /* of uint64_t */

static void look_later(BnView *v) {
    if (!joined) joined = g_array_new(FALSE, FALSE, sizeof(uint64_t));
    g_array_append_val(joined, v->id);
}

static gboolean says_whole(BnView *v) { return v->said.one && !(v->label && *v->label); }

static void join(GtkAccessible *a, GtkAccessibleRelation r, uint64_t id) {
    BnView *to = id ? bn_find(id) : NULL;
    if (!to) { gtk_accessible_reset_relation(a, r); return; }
    GtkAccessible *w = GTK_ACCESSIBLE(to->edit ? to->edit : GTK_WIDGET(to));
    if (r == GTK_ACCESSIBLE_RELATION_ACTIVE_DESCENDANT) gtk_accessible_update_relation(a, r, w, -1);
    else gtk_accessible_update_relation(a, r, w, NULL, -1);
}

void bn_link_views(void) {
    for (guint i = 0; joined && i < joined->len; i++) {
        BnView *v = bn_find(g_array_index(joined, uint64_t, i));
        if (!v) continue;
        GtkAccessible *a = GTK_ACCESSIBLE(v->edit ? v->edit : GTK_WIDGET(v));
        if (says_whole(v)) bn_view_speak(v);
        join(a, GTK_ACCESSIBLE_RELATION_DESCRIBED_BY, v->said.described_by);
        join(a, GTK_ACCESSIBLE_RELATION_CONTROLS, v->said.controls);
        join(a, GTK_ACCESSIBLE_RELATION_ACTIVE_DESCENDANT, v->said.active);
    }
    if (joined) g_array_set_size(joined, 0);
}

/* Each part is a sentence of its own, so that a reader pauses between them. A part that ends its sentence keeps its
 * mark: after a full-width one no space follows. As `help_text` in nsh crates/nsh-core/src/props.rs. */
static void add_sentence(GString *all, const char *part) {
    if (all->len) {
        gunichar last = g_utf8_get_char(g_utf8_prev_char(all->str + all->len));
        if (last == '.' || last == '!' || last == '?' || last == 0x2026) g_string_append_c(all, ' ');
        else if (last != 0x3002 && last != 0xff01 && last != 0xff1f) g_string_append(all, ". ");
    }
    g_string_append(all, part);
}

/* What GTK has no word for is read as a part of the description. */
static char *described(BnView *v, gboolean ranged) {
    static const char *const current[] = {NULL, "current", "current page", "current step", "current location", "current date", "current time"};
    const char *parts[] = {ranged || v->told ? NULL : v->value, v->more, v->help, v->said.current < G_N_ELEMENTS(current) ? current[v->said.current] : NULL};
    GString *all = g_string_new(NULL);
    for (size_t i = 0; i < G_N_ELEMENTS(parts); i++) if (parts[i] && *parts[i]) add_sentence(all, parts[i]);
    return g_string_free(all, FALSE);
}

static void collect(GtkWidget *w, GString *out);

static void say_numbers(BnView *v) {
    GtkAccessible *a = GTK_ACCESSIBLE(v);
    number(a, GTK_ACCESSIBLE_PROPERTY_VALUE_MIN, v->said.ranged, v->said.min);
    number(a, GTK_ACCESSIBLE_PROPERTY_VALUE_MAX, v->said.ranged, v->said.max);
    number(a, GTK_ACCESSIBLE_PROPERTY_VALUE_NOW, v->said.ranged, v->said.now);
}

void bn_view_speak(BnView *v) {
    gboolean own = v->kind == BN_KIND_CONTROL;
    GtkWidget *w = v->edit ? v->edit : own && v->inner ? v->inner : GTK_WIDGET(v);
    GtkAccessible *a = GTK_ACCESSIBLE(w);
    const char *label = v->label;
    if (!(label && *label)) label = v->layout ? pango_layout_get_text(v->layout) : NULL;
    /* A field that has nothing else is known by its hint, as on the web. */
    if (!(label && *label) && GTK_IS_TEXT(v->edit)) label = gtk_text_get_placeholder_text(GTK_TEXT(v->edit));
    if (!(label && *label) && v->hint) label = pango_layout_get_text(v->hint);
    /* One that is left out has nothing to say, while what is inside it is read. */
    if (v->said.skipped) label = NULL;
    GString *whole = says_whole(v) ? g_string_new(NULL) : NULL;
    if (whole) { collect(w, whole); label = whole->str; }
    /* GTK's buttons and boxes read out what is written on them. */
    if (!own || (label && *label)) put(a, GTK_ACCESSIBLE_PROPERTY_LABEL, label);
    /* What says around a field that it is more than one is a control as well, and needs a name. */
    if (v->edit && is_more(v->said.role)) put(GTK_ACCESSIBLE(v), GTK_ACCESSIBLE_PROPERTY_LABEL, label);
    if (whole) g_string_free(whole, TRUE);
    /* Only ranges have a value of their own; elsewhere it is part of the description. */
    gboolean ranged = is_range(v->said.role);
    char *all = v->said.skipped ? g_strdup("") : described(v, ranged);
    put(a, GTK_ACCESSIBLE_PROPERTY_DESCRIPTION, all);
    g_free(all);
    put(ranged && v->edit ? GTK_ACCESSIBLE(v) : a, GTK_ACCESSIBLE_PROPERTY_VALUE_TEXT, ranged ? v->value : NULL);
    if (ranged && v->edit) say_numbers(v);
    if (v->said.level) gtk_accessible_update_property(a, GTK_ACCESSIBLE_PROPERTY_LEVEL, (int)MIN(v->said.level, 100), -1);
    else gtk_accessible_reset_property(a, GTK_ACCESSIBLE_PROPERTY_LEVEL);
    if (GTK_IS_CHECK_BUTTON(w)) {
        gtk_check_button_set_inconsistent(GTK_CHECK_BUTTON(w), v->said.checked == 3);
    } else if (v->edit) {
        tri_state(a, GTK_ACCESSIBLE_STATE_SELECTED, v->said.selected);
        tri_state(a, GTK_ACCESSIBLE_STATE_EXPANDED, v->said.expanded);
    } else if (w == GTK_WIDGET(v)) {
        /* A button that is on is pressed; other things are checked. */
        gboolean button = v->role == BN_ROLE_BUTTON;
        tri_state(a, GTK_ACCESSIBLE_STATE_PRESSED, v->said.pressed ? v->said.pressed : button ? v->said.checked : 0);
        if (!button) tri_state(a, GTK_ACCESSIBLE_STATE_CHECKED, v->said.checked);
        tri_state(a, GTK_ACCESSIBLE_STATE_SELECTED, v->said.selected);
        tri_state(a, GTK_ACCESSIBLE_STATE_EXPANDED, v->said.expanded);
        say_numbers(v);
        /* GTK reads one that was reset as if it was there, so it stays. */
        if (v->said.orientation) gtk_accessible_update_property(a, GTK_ACCESSIBLE_PROPERTY_ORIENTATION, v->said.orientation == 2 ? GTK_ORIENTATION_VERTICAL : GTK_ORIENTATION_HORIZONTAL, -1);
    }
    flag(a, GTK_ACCESSIBLE_PROPERTY_REQUIRED, v->said.required);
    flag(a, GTK_ACCESSIBLE_PROPERTY_HAS_POPUP, v->said.popup != 0);
    if (v->told) {
        /* Without this GTK does not say that a text can be changed. */
        gtk_accessible_update_property(a, GTK_ACCESSIBLE_PROPERTY_READ_ONLY, v->said.read_only != 0, GTK_ACCESSIBLE_PROPERTY_MULTI_LINE, v->told_lines->len != 1, -1);
    } else if (!v->edit) flag(a, GTK_ACCESSIBLE_PROPERTY_READ_ONLY, v->said.read_only);
    if (v->said.invalid) gtk_accessible_update_state(a, GTK_ACCESSIBLE_STATE_INVALID, GTK_ACCESSIBLE_INVALID_TRUE, -1);
    else gtk_accessible_reset_state(a, GTK_ACCESSIBLE_STATE_INVALID);
    if (v->said.busy) gtk_accessible_update_state(a, GTK_ACCESSIBLE_STATE_BUSY, TRUE, -1);
    else gtk_accessible_reset_state(a, GTK_ACCESSIBLE_STATE_BUSY);
    if (v->said.position) gtk_accessible_update_relation(a, GTK_ACCESSIBLE_RELATION_POS_IN_SET, (int)MIN(v->said.position, G_MAXINT), -1);
    else gtk_accessible_reset_relation(a, GTK_ACCESSIBLE_RELATION_POS_IN_SET);
    if (v->said.count) gtk_accessible_update_relation(a, GTK_ACCESSIBLE_RELATION_SET_SIZE, (int)MIN(v->said.count, G_MAXINT), -1);
    else gtk_accessible_reset_relation(a, GTK_ACCESSIBLE_RELATION_SET_SIZE);
    if (v->role == BN_ROLE_DIALOG || v->role == BN_ROLE_ALERT_DIALOG) {
        gboolean modal = FALSE;
        for (BnView *o = v; o && !modal; o = around(o)) modal = (o->wants & BN_MODAL) != 0;
        gtk_accessible_update_property(a, GTK_ACCESSIBLE_PROPERTY_MODAL, modal, -1);
    }
    gtk_accessible_update_state(a, GTK_ACCESSIBLE_STATE_DISABLED, v->said.disabled != 0 || (v->wants & BN_DISABLED) != 0, GTK_ACCESSIBLE_STATE_HIDDEN, v->said.hidden != 0, -1);
}

/* ---- a text that the app draws ---- */

static guint letters_in(const char *text, uint64_t bytes) { return (guint)g_utf8_strlen(text, (gssize)MIN(bytes, strlen(text))); }

/* Says what is another text now, as little of it as possible, and where the caret went. */
static void set_told(BnView *v, BnAccess *x) {
    GtkAccessibleText *t = GTK_ACCESSIBLE_TEXT(v);
    /* One that does not say it as a text has it as its value. */
    char *text = bn_dup(x->has_text ? x->text : x->value);
    const char *was = v->told ? v->told : "", *a = was, *b = text;
    guint from = 0, to = 0, same = 0;
    while (*a && g_utf8_get_char(a) == g_utf8_get_char(b)) { a = g_utf8_next_char(a); b = g_utf8_next_char(b); same++; }
    const char *a_end = a + strlen(a), *b_end = b + strlen(b);
    while (a_end > a && b_end > b) {
        const char *p = g_utf8_prev_char(a_end), *q = g_utf8_prev_char(b_end);
        if (g_utf8_get_char(p) != g_utf8_get_char(q)) break;
        a_end = p;
        b_end = q;
    }
    guint gone = (guint)g_utf8_strlen(a, a_end - a), come = (guint)g_utf8_strlen(b, b_end - b);
    gboolean other = !v->told || gone || come;
    /* GTK reads the old text for this. */
    if (v->told && gone) gtk_accessible_text_update_contents(t, GTK_ACCESSIBLE_TEXT_CONTENT_CHANGE_REMOVE, same, same + gone);
    if (x->has_text) { from = letters_in(text, x->text_from); to = letters_in(text, x->text_to); }
    gboolean first = !v->told, moved = to != v->told_to, selected = from != v->told_from || moved;
    if (other) {
        g_free(v->told);
        v->told = text;
    } else g_free(text);
    v->told_from = from;
    v->told_to = to;
    if (!v->told_lines) v->told_lines = g_array_new(FALSE, FALSE, sizeof(BnLine));
    g_array_set_size(v->told_lines, 0);
    BnIn lines = x->lines;
    for (uint32_t i = 0; i < x->n_lines; i++) { BnLine l = bn_line(&lines); g_array_append_val(v->told_lines, l); }
    if (first) return;
    if (come) gtk_accessible_text_update_contents(t, GTK_ACCESSIBLE_TEXT_CONTENT_CHANGE_INSERT, same, same + come);
    if (moved) gtk_accessible_text_update_caret_position(t);
    if (selected) gtk_accessible_text_update_selection_bound(t);
}

static BnView *drawn(GtkAccessibleText *t) { return BN_VIEW(t); }

/* The characters from `from` to `to`, with a 0 behind them as GTK does it. */
static GBytes *part(BnView *v, guint from, guint to) {
    const char *text = v->told ? v->told : "";
    guint all = (guint)g_utf8_strlen(text, -1);
    to = MIN(to, all);
    from = MIN(from, to);
    const char *a = g_utf8_offset_to_pointer(text, from), *b = g_utf8_offset_to_pointer(a, to - from);
    char *copy = g_strndup(a, (gsize)(b - a));
    return g_bytes_new_take(copy, (gsize)(b - a) + 1);
}

static GBytes *told_part(GtkAccessibleText *t, unsigned int from, unsigned int to) { return part(drawn(t), from, to); }

static GBytes *told_around(GtkAccessibleText *t, unsigned int at, GtkAccessibleTextGranularity what, unsigned int *start, unsigned int *end) {
    BnView *v = drawn(t);
    const char *text = v->told ? v->told : "";
    guint all = (guint)g_utf8_strlen(text, -1);
    guint from = MIN(at, all), to = MIN(from + 1, all);
    if (what == GTK_ACCESSIBLE_TEXT_GRANULARITY_LINE && v->told_lines && v->told_lines->len) {
        /* As the app draws them. What lies between two belongs to the first. */
        uint64_t byte = (uint64_t)(g_utf8_offset_to_pointer(text, from) - text);
        for (guint i = v->told_lines->len; i--;) {
            BnLine l = g_array_index(v->told_lines, BnLine, i);
            if (byte < l.from && i) continue;
            from = letters_in(text, l.from);
            to = letters_in(text, l.to);
            break;
        }
    } else if (what == GTK_ACCESSIBLE_TEXT_GRANULARITY_LINE || what == GTK_ACCESSIBLE_TEXT_GRANULARITY_PARAGRAPH) {
        const char *p = g_utf8_offset_to_pointer(text, from), *a = p, *b = strchr(p, '\n');
        while (a > text && a[-1] != '\n') a--;
        from = (guint)g_utf8_strlen(text, a - text);
        to = b ? (guint)g_utf8_strlen(text, b - text) + 1 : all;
    } else if (what != GTK_ACCESSIBLE_TEXT_GRANULARITY_CHARACTER && all) {
        PangoLogAttr *attrs = g_new0(PangoLogAttr, all + 1);
        gboolean word = what == GTK_ACCESSIBLE_TEXT_GRANULARITY_WORD;
        pango_get_log_attrs(text, -1, -1, pango_language_get_default(), attrs, (int)all + 1);
        while (from > 0 && !(word ? attrs[from].is_word_start : attrs[from].is_sentence_start)) from--;
        to = MIN(MAX(at, from) + 1, all);
        while (to < all && !(word ? attrs[to].is_word_start : attrs[to].is_sentence_start)) to++;
        g_free(attrs);
    }
    *start = from;
    *end = to;
    return part(v, from, to);
}

static unsigned int told_caret(GtkAccessibleText *t) { return drawn(t)->told_to; }

static gboolean told_selection(GtkAccessibleText *t, gsize *n, GtkAccessibleTextRange **ranges) {
    BnView *v = drawn(t);
    guint from = MIN(v->told_from, v->told_to), to = MAX(v->told_from, v->told_to);
    *n = from < to;
    if (!*n) return FALSE;
    if (ranges) { *ranges = g_new(GtkAccessibleTextRange, 1); (*ranges)->start = from; (*ranges)->length = to - from; }
    return TRUE;
}

static gboolean told_attributes(GtkAccessibleText *t, unsigned int at, gsize *n, GtkAccessibleTextRange **ranges, char ***names, char ***values) {
    (void)t, (void)at;
    *n = 0;
    if (ranges) *ranges = NULL;
    if (names) *names = g_new0(char *, 1);
    if (values) *values = g_new0(char *, 1);
    return FALSE;
}
static void told_defaults(GtkAccessibleText *t, char ***names, char ***values) {
    (void)t;
    if (names) *names = g_new0(char *, 1);
    if (values) *values = g_new0(char *, 1);
}

#if GTK_CHECK_VERSION(4, 22, 0)
/* The user of a screen reader moves the caret or selects, which the app hears as from a field. */
static gboolean ask_selection(GtkAccessibleText *t, guint from, guint to) {
    BnView *v = drawn(t);
    const char *text = v->told ? v->told : "";
    guint all = (guint)g_utf8_strlen(text, -1);
    if (from > all || to > all || v->said.disabled || v->wants & BN_DISABLED || !bn_is_reached(v)) return FALSE;
    bn_push((BnEvent){.kind = BN_EV_SELECT, .id = v->id, .a = (double)(g_utf8_offset_to_pointer(text, from) - text), .b = (double)(g_utf8_offset_to_pointer(text, to) - text)});
    return TRUE;
}
static gboolean set_told_caret(GtkAccessibleText *t, unsigned int at) { return ask_selection(t, at, at); }
static gboolean set_told_selection(GtkAccessibleText *t, gsize i, GtkAccessibleTextRange *r) {
    return i == 0 && r->start <= G_MAXINT && r->length <= G_MAXINT && ask_selection(t, (guint)r->start, (guint)(r->start + r->length));
}
#endif

static void tells_text(GtkAccessibleTextInterface *i) {
#if GTK_CHECK_VERSION(4, 22, 0)
    i->set_caret_position = set_told_caret;
    i->set_selection = set_told_selection;
#endif
    i->get_contents = told_part;
    i->get_contents_at = told_around;
    i->get_caret_position = told_caret;
    i->get_selection = told_selection;
    i->get_attributes = told_attributes;
    i->get_default_attributes = told_defaults;
}

static gboolean has_act(BnView *v, const char *name) {
    for (guint i = 0; v->acts && i < v->acts->len; i++) if (strcmp(g_array_index(v->acts, BnAct, i).name, name) == 0) return TRUE;
    return FALSE;
}

/* A screen reader that sets a number asks for more or less, which goes to the app as the keys do, or as the action that
 * it has for that. */
static gboolean set_number(GtkAccessibleRange *r, double to) {
    BnView *v = BN_VIEW(r);
    if (!v->said.ranged || to == v->said.now || v->said.disabled || v->wants & BN_DISABLED || !bn_is_reached(v)) return FALSE;
    const char *key = to > v->said.now ? "ArrowUp" : "ArrowDown", *act = to > v->said.now ? "increment" : "decrement";
    if (has_act(v, act)) { bn_push((BnEvent){.kind = BN_EV_ACTION, .id = v->id, .text = act}); return TRUE; }
    for (int down = 1; down >= 0; down--) bn_push((BnEvent){.kind = BN_EV_KEY, .id = v->id, .a = down, .text = key});
    return TRUE;
}
static void takes_numbers(GtkAccessibleRangeInterface *i) { i->set_current_value = set_number; }

/* GTK looks at the type of a widget to see what there is to ask. */
typedef struct { BnView view; } BnDrawnText;
typedef struct { BnViewClass view; } BnDrawnTextClass;
typedef struct { BnView view; } BnRanged;
typedef struct { BnViewClass view; } BnRangedClass;
G_DEFINE_FINAL_TYPE_WITH_CODE(BnDrawnText, bn_drawn_text, BN_TYPE_VIEW, G_IMPLEMENT_INTERFACE(GTK_TYPE_ACCESSIBLE_TEXT, tells_text))
G_DEFINE_FINAL_TYPE_WITH_CODE(BnRanged, bn_ranged, BN_TYPE_VIEW, G_IMPLEMENT_INTERFACE(GTK_TYPE_ACCESSIBLE_RANGE, takes_numbers))
static void bn_drawn_text_class_init(BnDrawnTextClass *k) { (void)k; }
static void bn_drawn_text_init(BnDrawnText *t) { (void)t; }
static void bn_ranged_class_init(BnRangedClass *k) { (void)k; }
static void bn_ranged_init(BnRanged *r) { (void)r; }

GType bn_type_for(uint8_t role, uint32_t kind) {
    if (kind == BN_KIND_CONTROL || (kind == BN_KIND_INPUT && !is_more(role))) return BN_TYPE_VIEW;
    return role == BN_ROLE_TEXT_FIELD ? bn_drawn_text_get_type() : is_range(role) ? bn_ranged_get_type() : BN_TYPE_VIEW;
}

/* ---- all of it ---- */

static void drop_act(gpointer p) { BnAct *a = p; g_free(a->name); g_free(a->label); }

static void on_act(GSimpleAction *a, GVariant *p, gpointer data) {
    (void)p;
    BnView *v = data;
    if (bn_is_reached(v)) bn_push((BnEvent){.kind = BN_EV_ACTION, .id = v->id, .text = g_object_get_data(G_OBJECT(a), "bn-act")});
}

/* Screen readers list the actions of a widget by their names, so the words for the user are these here. */
static void set_acts(BnView *v, BnAccess *x) {
    GArray *acts = x->n_actions ? g_array_new(FALSE, FALSE, sizeof(BnAct)) : NULL;
    if (acts) g_array_set_clear_func(acts, drop_act);
    BnIn all = x->actions;
    for (int i = 0; i < x->n_actions; i++) {
        BnAction a = bn_action(&all);
        BnAct act = {bn_dup(a.name), bn_dup(a.label)};
        g_array_append_val(acts, act);
    }
    gboolean same = (acts ? acts->len : 0) == (v->acts ? v->acts->len : 0);
    for (guint i = 0; same && acts && i < acts->len; i++) {
        BnAct *a = &g_array_index(acts, BnAct, i), *b = &g_array_index(v->acts, BnAct, i);
        same = strcmp(a->name, b->name) == 0 && strcmp(a->label, b->label) == 0;
    }
    if (same) { if (acts) g_array_unref(acts); return; }
    if (v->acts) g_array_unref(v->acts);
    v->acts = acts;
    GSimpleActionGroup *group = acts ? g_simple_action_group_new() : NULL;
    for (guint i = 0; acts && i < acts->len; i++) {
        BnAct *a = &g_array_index(acts, BnAct, i);
        GSimpleAction *one = g_simple_action_new(*a->label ? a->label : *a->name ? a->name : "action", NULL);
        g_object_set_data_full(G_OBJECT(one), "bn-act", g_strdup(a->name), g_free);
        g_signal_connect_object(one, "activate", G_CALLBACK(on_act), v, 0);
        g_action_map_add_action(G_ACTION_MAP(group), G_ACTION(one));
        g_object_unref(one);
    }
    gtk_widget_insert_action_group(v->edit ? v->edit : v->kind == BN_KIND_CONTROL && v->inner ? v->inner : GTK_WIDGET(v), "own", G_ACTION_GROUP(group));
    g_clear_object(&group);
}

void bn_view_set_access(BnView *v, BnAccess x) {
    /* GTK gives a name only to what has a role, which can be set until somebody looks at the view. */
    if (v->awaits && x.skipped && v->kind == BN_KIND_VIEW) {
        g_object_set(v, "accessible-role", GTK_ACCESSIBLE_ROLE_GENERIC, NULL);
    } else if (v->awaits && v->role == BN_ROLE_NONE && x.label.len && (v->kind == BN_KIND_VIEW || v->kind == BN_KIND_IMAGE || v->kind == BN_KIND_CANVAS)) {
        g_object_set(v, "accessible-role", v->kind == BN_KIND_VIEW ? GTK_ACCESSIBLE_ROLE_GROUP : GTK_ACCESSIBLE_ROLE_IMG, NULL);
    }
    char *was = g_strdup(v->label);
    if (x.described_by || x.controls || x.active || v->said.described_by || v->said.controls || v->said.active) {
        look_later(v);
    }
    g_free(v->label);
    g_free(v->help);
    g_free(v->value);
    g_free(v->more);
    v->label = bn_dup(x.label);
    v->help = bn_dup(x.hint);
    v->value = bn_dup(x.value);
    v->more = bn_dup(x.description);
    /* What tests and GTK's inspector call it. Nobody reads it out. */
    char *id = bn_dup(x.test_id);
    if (strcmp(*id ? id : G_OBJECT_TYPE_NAME(v), gtk_widget_get_name(GTK_WIDGET(v))) != 0) gtk_widget_set_name(GTK_WIDGET(v), *id ? id : NULL);
    g_free(id);
    set_acts(v, &x);
    if (GTK_IS_ACCESSIBLE_TEXT(v)) set_told(v, &x);
    v->said = x;
    /* These pointed into the buffer. */
    v->said.label = v->said.hint = v->said.value = v->said.description = v->said.test_id = v->said.text = (BnStr){"", 0};
    v->said.actions = v->said.lines = (BnIn){0};
    v->said.n_actions = 0;
    v->said.n_lines = 0;
    bn_view_speak(v);
    if (says_whole(v)) look_later(v);
    if (was && strcmp(was, v->label) != 0) bn_text_changed(v);
    g_free(was);
}

/* ---- changes that are read out ---- */

static GPtrArray *changed; /* views whose text or name is another one */

/* A status and an alert are read as a whole. Anywhere else in what is live only the news is. */
static gboolean is_whole(BnView *v) { return v->role == BN_ROLE_STATUS || v->role == BN_ROLE_ALERT; }

/* What tells of its changes by itself and has the view in it, or is it. */
static BnView *region_of(BnView *v) {
    while (v && !is_whole(v) && !v->said.live) v = around(v);
    return v;
}

void bn_text_changed(BnView *v) {
    if (!changed) changed = g_ptr_array_new_with_free_func(g_object_unref);
    if (region_of(v)) g_ptr_array_add(changed, g_object_ref(v));
    for (BnView *o = v; o; o = around(o)) if (says_whole(o)) look_later(o);
}

static void collect(GtkWidget *w, GString *out) {
    if (!gtk_widget_get_visible(w)) return;
    BnView *v = BN_IS_VIEW(w) ? BN_VIEW(w) : NULL;
    if (v && v->said.hidden) return;
    const char *own = !v || v->said.skipped ? NULL : v->label && *v->label ? v->label : v->layout ? pango_layout_get_text(v->layout) : NULL;
    if (own && *own) g_string_append_printf(out, "%s%s", out->len ? " " : "", own);
    /* A name stands for all that is inside. */
    if (v && !v->said.skipped && v->label && *v->label) return;
    for (GtkWidget *c = gtk_widget_get_first_child(w); c; c = gtk_widget_get_next_sibling(c)) collect(c, out);
}

void bn_announce(const char *text, gboolean at_once) {
    /* GTK drops without a word what a view announces that no screen reader has looked at yet. It always knows the
     * window. */
    if (*text) gtk_accessible_announce(GTK_ACCESSIBLE(bn_window), text, at_once ? GTK_ACCESSIBLE_ANNOUNCEMENT_PRIORITY_HIGH : GTK_ACCESSIBLE_ANNOUNCEMENT_PRIORITY_MEDIUM);
}

/* Whether a view around it, up to `in`, has another name now, which is read for all that is inside. */
static gboolean is_inside_news(BnView *v, BnView *in) {
    for (BnView *o = v == in ? NULL : around(v); o; o = o == in ? NULL : around(o)) if (o->label && *o->label && g_ptr_array_find(changed, o, NULL)) return TRUE;
    return FALSE;
}

/* What was there from the start is not news, but an alert is, whenever it appears. */
void bn_read_out(guint64 since) {
    GHashTable *read = g_hash_table_new(NULL, NULL);
    for (guint i = 0; changed && i < changed->len; i++) {
        BnView *v = changed->pdata[i], *in = region_of(v);
        if (!in || !gtk_widget_get_root(GTK_WIDGET(in)) || (in->role != BN_ROLE_ALERT && in->born > since)) continue;
        BnView *news = is_whole(in) ? in : v;
        if (!g_hash_table_add(read, news) || (news == v && is_inside_news(v, in))) continue;
        GString *all = g_string_new(NULL);
        collect(GTK_WIDGET(news), all);
        bn_announce(all->str, in->said.live ? in->said.live == 2 : in->role == BN_ROLE_ALERT);
        g_string_free(all, TRUE);
    }
    g_hash_table_unref(read);
    if (changed) g_ptr_array_set_size(changed, 0);
}

/* ---- where a screen reader is ---- */

static uint64_t reader; /* the view that has its focus but not that of the keyboard, or 0 */
static guint64 reader_born;

static BnView *read_view(void) {
    BnView *v = reader ? bn_find(reader) : NULL;
    return v && v->born == reader_born ? v : NULL;
}

/* From GTK 4.18 on a view can have the focus for screen readers alone. */
static gboolean say_state(BnView *v) {
    static void (*update)(GtkAccessible *, GtkAccessiblePlatformState);
    if (!update) *(void **)&update = dlsym(RTLD_DEFAULT, "gtk_accessible_update_platform_state");
    if (!update) return FALSE;
    update(GTK_ACCESSIBLE(v), GTK_ACCESSIBLE_PLATFORM_STATE_FOCUSABLE);
    update(GTK_ACCESSIBLE(v), GTK_ACCESSIBLE_PLATFORM_STATE_FOCUSED);
    return TRUE;
}

gboolean bn_is_read(BnView *v, GtkAccessiblePlatformState state) { return reader && v == read_view() && state != GTK_ACCESSIBLE_PLATFORM_STATE_ACTIVE; }

void bn_reader_leaves(void) {
    BnView *v = read_view();
    reader = 0;
    if (v) say_state(v);
}

void bn_reader_focus(BnView *v) {
    bn_reader_leaves();
    /* It follows the keyboard, so what can have that gets it. */
    if (v->edit || v->kind == BN_KIND_CONTROL || gtk_widget_get_focusable(GTK_WIDGET(v))) { bn_command_focus(v); return; }
    reader = v->id;
    reader_born = v->born;
    if (say_state(v)) return;
    /* Older ones can only read it. */
    reader = 0;
    GString *all = g_string_new(NULL);
    collect(GTK_WIDGET(v), all);
    bn_announce(all->str, FALSE);
    g_string_free(all, TRUE);
}
