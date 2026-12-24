/* What screen readers are told about a view. GTK hands it on to AT-SPI. */
#include "gtk_host.h"
#include <math.h>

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
        [BN_ROLE_SPIN_BUTTON] = GTK_ACCESSIBLE_ROLE_SPIN_BUTTON,
    };
    /* GTK's own widget inside a field or a control has the role. */
    if (kind == BN_KIND_INPUT || kind == BN_KIND_CONTROL) return GTK_ACCESSIBLE_ROLE_GENERIC;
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

static gboolean is_range(uint8_t role) { return role == BN_ROLE_SLIDER || role == BN_ROLE_PROGRESS || role == BN_ROLE_METER || role == BN_ROLE_SPIN_BUTTON; }

static void number(GtkAccessible *a, GtkAccessibleProperty p, gboolean set, double x) {
    if (set && isfinite(x)) gtk_accessible_update_property(a, p, x, -1);
    else gtk_accessible_reset_property(a, p);
}

static void flag(GtkAccessible *a, GtkAccessibleProperty p, gboolean on) {
    if (on) gtk_accessible_update_property(a, p, TRUE, -1);
    else gtk_accessible_reset_property(a, p);
}

/* The nodes that name others, whose views may only come later in the same update. */
static GArray *joined; /* of uint64_t */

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
        join(a, GTK_ACCESSIBLE_RELATION_DESCRIBED_BY, v->said.described_by);
        join(a, GTK_ACCESSIBLE_RELATION_CONTROLS, v->said.controls);
        join(a, GTK_ACCESSIBLE_RELATION_ACTIVE_DESCENDANT, v->said.active);
    }
    if (joined) g_array_set_size(joined, 0);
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
    /* GTK's buttons and boxes read out what is written on them. */
    if (!own || (label && *label)) put(a, GTK_ACCESSIBLE_PROPERTY_LABEL, label);
    /* Only ranges have a value of their own; elsewhere it is part of the description. */
    gboolean ranged = is_range(v->said.role);
    char *both = v->help && *v->help && v->value && *v->value && !ranged ? g_strdup_printf("%s, %s", v->value, v->help) : NULL;
    put(a, GTK_ACCESSIBLE_PROPERTY_DESCRIPTION, both ? both : v->help && *v->help ? v->help : ranged ? NULL : v->value);
    g_free(both);
    put(a, GTK_ACCESSIBLE_PROPERTY_VALUE_TEXT, ranged ? v->value : NULL);
    if (v->said.level) gtk_accessible_update_property(a, GTK_ACCESSIBLE_PROPERTY_LEVEL, (int)MIN(v->said.level, 100), -1);
    else gtk_accessible_reset_property(a, GTK_ACCESSIBLE_PROPERTY_LEVEL);
    if (GTK_IS_CHECK_BUTTON(w)) {
        gtk_check_button_set_inconsistent(GTK_CHECK_BUTTON(w), v->said.checked == 3);
    } else if (w == GTK_WIDGET(v)) {
        /* A button that is on is pressed; other things are checked. */
        gboolean button = v->role == BN_ROLE_BUTTON;
        tri_state(a, GTK_ACCESSIBLE_STATE_PRESSED, v->said.pressed ? v->said.pressed : button ? v->said.checked : 0);
        if (!button) tri_state(a, GTK_ACCESSIBLE_STATE_CHECKED, v->said.checked);
        tri_state(a, GTK_ACCESSIBLE_STATE_SELECTED, v->said.selected);
        tri_state(a, GTK_ACCESSIBLE_STATE_EXPANDED, v->said.expanded);
        number(a, GTK_ACCESSIBLE_PROPERTY_VALUE_MIN, v->said.ranged, v->said.min);
        number(a, GTK_ACCESSIBLE_PROPERTY_VALUE_MAX, v->said.ranged, v->said.max);
        number(a, GTK_ACCESSIBLE_PROPERTY_VALUE_NOW, v->said.ranged, v->said.now);
        /* GTK reads one that was reset as if it was there, so it stays. */
        if (v->said.orientation) gtk_accessible_update_property(a, GTK_ACCESSIBLE_PROPERTY_ORIENTATION, v->said.orientation == 2 ? GTK_ORIENTATION_VERTICAL : GTK_ORIENTATION_HORIZONTAL, -1);
    }
    flag(a, GTK_ACCESSIBLE_PROPERTY_REQUIRED, v->said.required);
    if (!v->edit) flag(a, GTK_ACCESSIBLE_PROPERTY_READ_ONLY, v->said.read_only);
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

void bn_view_set_access(BnView *v, BnAccess x) {
    if (x.described_by || x.controls || x.active || v->said.described_by || v->said.controls || v->said.active) {
        if (!joined) joined = g_array_new(FALSE, FALSE, sizeof(uint64_t));
        g_array_append_val(joined, v->id);
    }
    g_free(v->label);
    g_free(v->help);
    g_free(v->value);
    v->label = bn_dup(x.label);
    v->help = bn_dup(x.hint);
    v->value = bn_dup(x.value);
    v->said = x;
    /* These pointed into the buffer. */
    v->said.label = v->said.hint = v->said.value = (BnStr){"", 0};
    bn_view_speak(v);
}

/* ---- changes that are read out ---- */

static GPtrArray *changed; /* texts */

/* The status or alert that a text is in, if it is in one. */
static BnView *region_of(BnView *v) {
    while (v && v->role != BN_ROLE_STATUS && v->role != BN_ROLE_ALERT) v = around(v);
    return v;
}

void bn_text_changed(BnView *v) {
    if (!changed) changed = g_ptr_array_new_with_free_func(g_object_unref);
    if (region_of(v)) g_ptr_array_add(changed, g_object_ref(v));
}

static void collect(GtkWidget *w, GString *out) {
    if (!gtk_widget_get_visible(w)) return;
    if (BN_IS_VIEW(w) && BN_VIEW(w)->layout) g_string_append_printf(out, "%s%s", out->len ? " " : "", pango_layout_get_text(BN_VIEW(w)->layout));
    for (GtkWidget *c = gtk_widget_get_first_child(w); c; c = gtk_widget_get_next_sibling(c)) collect(c, out);
}

/* What was there from the start is not news, but an alert is, whenever it appears. */
void bn_read_out(guint64 since) {
    BnView *last = NULL;
    for (guint i = 0; changed && i < changed->len; i++) {
        BnView *v = changed->pdata[i], *in = region_of(v);
        if (!in || in == last || !gtk_widget_get_root(GTK_WIDGET(in)) || (in->role == BN_ROLE_STATUS && in->born > since)) continue;
        last = in;
        GString *all = g_string_new(NULL);
        collect(GTK_WIDGET(in), all);
        /* GTK drops without a word what a view announces that no screen reader has looked at yet. It
         * always knows the window. */
        if (all->len) gtk_accessible_announce(GTK_ACCESSIBLE(bn_window), all->str, in->role == BN_ROLE_ALERT ? GTK_ACCESSIBLE_ANNOUNCEMENT_PRIORITY_HIGH : GTK_ACCESSIBLE_ANNOUNCEMENT_PRIORITY_MEDIUM);
        g_string_free(all, TRUE);
    }
    if (changed) g_ptr_array_set_size(changed, 0);
}
