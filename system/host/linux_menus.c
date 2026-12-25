/* Ported from nsh crates/nsh-platform-linux/src/tray.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
 * Icons in the panel (org.kde.StatusNotifierItem) and menus outside the window: those of the icons and
 * the app's menu bar, both as com.canonical.dbusmenu. */
#include "linux.h"
#ifdef GDK_WINDOWING_X11
#include <gdk/x11/gdkx.h>
#endif
#include <unistd.h>

#define WATCHER "org.kde.StatusNotifierWatcher"
#define ITEM "org.kde.StatusNotifierItem"
#define ITEM_PATH "/StatusNotifierItem"
#define MENU "com.canonical.dbusmenu"
#define MENU_PATH "/MenuBar"
#define REGISTRAR "com.canonical.AppMenu.Registrar"
#define REGISTRAR_PATH "/com/canonical/AppMenu/Registrar"

static const char xml[] =
    "<node><interface name='" ITEM "'>"
    "<property name='Category' type='s' access='read'/><property name='Id' type='s' access='read'/>"
    "<property name='Title' type='s' access='read'/><property name='Status' type='s' access='read'/>"
    "<property name='IconName' type='s' access='read'/><property name='IconPixmap' type='a(iiay)' access='read'/>"
    "<property name='ToolTip' type='(sa(iiay)ss)' access='read'/><property name='ItemIsMenu' type='b' access='read'/>"
    "<property name='XAyatanaLabel' type='s' access='read'/><property name='XAyatanaLabelGuide' type='s' access='read'/>"
    "<property name='Menu' type='o' access='read'/>"
    "<method name='ContextMenu'><arg name='x' type='i' direction='in'/><arg name='y' type='i' direction='in'/></method>"
    "<method name='Activate'><arg name='x' type='i' direction='in'/><arg name='y' type='i' direction='in'/></method>"
    "<method name='SecondaryActivate'><arg name='x' type='i' direction='in'/><arg name='y' type='i' direction='in'/></method>"
    "<method name='Scroll'><arg name='delta' type='i' direction='in'/><arg name='orientation' type='s' direction='in'/></method>"
    "<method name='ProvideXdgActivationToken'><arg name='token' type='s' direction='in'/></method>"
    "<signal name='NewTitle'/><signal name='NewIcon'/><signal name='NewToolTip'/><signal name='NewMenu'/>"
    "<signal name='NewStatus'><arg name='status' type='s'/></signal>"
    "<signal name='XAyatanaNewLabel'><arg name='label' type='s'/><arg name='guide' type='s'/></signal>"
    "</interface><interface name='" MENU "'>"
    "<property name='Version' type='u' access='read'/><property name='TextDirection' type='s' access='read'/>"
    "<property name='Status' type='s' access='read'/><property name='IconThemePath' type='as' access='read'/>"
    "<method name='GetLayout'><arg name='parentId' type='i' direction='in'/><arg name='recursionDepth' type='i' direction='in'/>"
    "<arg name='propertyNames' type='as' direction='in'/><arg name='revision' type='u' direction='out'/>"
    "<arg name='layout' type='(ia{sv}av)' direction='out'/></method>"
    "<method name='GetGroupProperties'><arg name='ids' type='ai' direction='in'/><arg name='propertyNames' type='as' direction='in'/>"
    "<arg name='properties' type='a(ia{sv})' direction='out'/></method>"
    "<method name='GetProperty'><arg name='id' type='i' direction='in'/><arg name='name' type='s' direction='in'/>"
    "<arg name='value' type='v' direction='out'/></method>"
    "<method name='Event'><arg name='id' type='i' direction='in'/><arg name='eventId' type='s' direction='in'/>"
    "<arg name='data' type='v' direction='in'/><arg name='timestamp' type='u' direction='in'/></method>"
    "<method name='EventGroup'><arg name='events' type='a(isvu)' direction='in'/><arg name='idErrors' type='ai' direction='out'/></method>"
    "<method name='AboutToShow'><arg name='id' type='i' direction='in'/><arg name='needUpdate' type='b' direction='out'/></method>"
    "<method name='AboutToShowGroup'><arg name='ids' type='ai' direction='in'/><arg name='updatesNeeded' type='ai' direction='out'/>"
    "<arg name='idErrors' type='ai' direction='out'/></method>"
    "<signal name='ItemsPropertiesUpdated'><arg name='updatedProps' type='a(ia{sv})'/><arg name='removedProps' type='a(ias)'/></signal>"
    "<signal name='LayoutUpdated'><arg name='revision' type='u'/><arg name='parent' type='i'/></signal>"
    "</interface></node>";

static GDBusInterfaceInfo *interface(const char *name) {
    static GDBusNodeInfo *node;
    if (!node) node = g_dbus_node_info_new_for_xml(xml, NULL);
    return g_dbus_node_info_lookup_interface(node, name);
}

/* --- Menus --- */

typedef enum { ACTION, SUBMENU, SEPARATOR, HEADING } Kind;

typedef struct {
    uint32_t number, parent;
    Kind kind;
    char *label, *id, *role, *icon, *key;
    gboolean disabled, radio;
    uint8_t check, mods;
} Entry;

typedef struct {
    char *tag;
    GDBusConnection *bus;
    guint object;
    GPtrArray *entries;
    uint32_t revision, told; /* `told` is the one the panel knows of */
    gboolean tells_opening;
    GPtrArray *openings; /* calls of AboutToShow that wait for the app */
} Menu;

/* Every menu that is out there, for `menus_settled`. */
static GPtrArray *menus;

static void free_entry(gpointer data) {
    Entry *e = data;
    g_free(e->label);
    g_free(e->id);
    g_free(e->role);
    g_free(e->icon);
    g_free(e->key);
    g_free(e);
}

static GPtrArray *read_entries(In *in) {
    GPtrArray *all = g_ptr_array_new_with_free_func(free_entry);
    for (uint32_t n = in_u32(in); n > 0 && in->at < in->end; n--) {
        Entry *e = g_new0(Entry, 1);
        e->number = in_u32(in);
        e->parent = in_u32(in);
        e->kind = in_u8(in);
        e->label = in_text(in);
        e->id = in_text(in);
        e->role = in_text(in);
        e->disabled = in_u8(in);
        e->check = in_u8(in);
        e->radio = in_u8(in);
        e->icon = in_text(in);
        /* A symbol of Apple's and a second line, which panels here do not show. */
        for (int i = 0; i < 2; i++) g_free(in_text(in));
        e->mods = in_u8(in);
        e->key = in_text(in);
        g_ptr_array_add(all, e);
    }
    return all;
}

static gboolean is_same(const Entry *a, const Entry *b) {
    return a->number == b->number && a->parent == b->parent && a->kind == b->kind && !strcmp(a->label, b->label) &&
           !strcmp(a->icon, b->icon) && !strcmp(a->key, b->key) && a->disabled == b->disabled && a->radio == b->radio &&
           a->check == b->check && a->mods == b->mods;
}

static Entry *entry_at(Menu *m, int number) {
    for (guint i = 0; i < m->entries->len; i++) {
        Entry *e = m->entries->pdata[i];
        if (e->number == (uint32_t)number) return e;
    }
    return NULL;
}

static GVariant *shortcut_of(const Entry *e) {
    GVariantBuilder keys;
    g_variant_builder_init(&keys, G_VARIANT_TYPE("aas"));
    g_variant_builder_open(&keys, G_VARIANT_TYPE("as"));
    if (e->mods & 1) g_variant_builder_add(&keys, "s", "Control");
    if (e->mods & 2) g_variant_builder_add(&keys, "s", "Alt");
    if (e->mods & 4) g_variant_builder_add(&keys, "s", "Shift");
    if (e->mods & 8) g_variant_builder_add(&keys, "s", "Super");
    g_variant_builder_add(&keys, "s", key_name(e->key));
    g_variant_builder_close(&keys);
    return g_variant_builder_end(&keys);
}

/* What the panel shows of an entry, or of the menu itself for NULL. */
static GVariant *properties_of(const Entry *e) {
    GVariantBuilder p;
    g_variant_builder_init(&p, G_VARIANT_TYPE("a{sv}"));
    if (!e || e->kind == SUBMENU) g_variant_builder_add(&p, "{sv}", "children-display", g_variant_new_string("submenu"));
    if (!e) return g_variant_builder_end(&p);
    if (e->kind == SEPARATOR) {
        g_variant_builder_add(&p, "{sv}", "type", g_variant_new_string("separator"));
        return g_variant_builder_end(&p);
    }
    g_variant_builder_add(&p, "{sv}", "label", g_variant_new_take_string(plain_label(e->label)));
    if (e->disabled || e->kind == HEADING) g_variant_builder_add(&p, "{sv}", "enabled", g_variant_new_boolean(FALSE));
    if (e->check) {
        g_variant_builder_add(&p, "{sv}", "toggle-type", g_variant_new_string(e->radio ? "radio" : "checkmark"));
        g_variant_builder_add(&p, "{sv}", "toggle-state", g_variant_new_int32(e->check == 2));
    }
    if (*e->key) g_variant_builder_add(&p, "{sv}", "shortcut", shortcut_of(e));
    if (g_path_is_absolute(e->icon)) {
        /* Twice as large as it shows, for screens with small pixels. */
        g_autoptr(GdkPixbuf) image = gdk_pixbuf_new_from_file_at_scale(e->icon, 32, 32, TRUE, NULL);
        char *png;
        gsize len;
        if (image && gdk_pixbuf_save_to_buffer(image, &png, &len, "png", NULL, NULL)) {
            g_autoptr(GBytes) bytes = g_bytes_new_take(png, len);
            g_variant_builder_add(&p, "{sv}", "icon-data", g_variant_new_from_bytes(G_VARIANT_TYPE_BYTESTRING, bytes, TRUE));
        }
    } else if (*e->icon) {
        g_variant_builder_add(&p, "{sv}", "icon-name", g_variant_new_string(e->icon));
    }
    return g_variant_builder_end(&p);
}

/* The part of the menu below `number`, `depth` levels of it or all if that is negative. */
static GVariant *layout_of(Menu *m, uint32_t number, const Entry *e, int depth) {
    GVariantBuilder children;
    g_variant_builder_init(&children, G_VARIANT_TYPE("av"));
    if (depth != 0)
        for (guint i = 0; i < m->entries->len; i++) {
            const Entry *child = m->entries->pdata[i];
            /* A number that is its own parent would never end. */
            if (child->parent == number && child->number != number)
                g_variant_builder_add(&children, "v", layout_of(m, child->number, child, depth - 1));
        }
    return g_variant_new("(i@a{sv}av)", (gint32)number, properties_of(e), &children);
}

static gboolean role_later(gpointer role) {
    carry_out_role(role);
    return G_SOURCE_REMOVE;
}

static void on_choice(Menu *m, int number, const char *what) {
    Entry *e = entry_at(m, number);
    if (strcmp(what, "clicked") || !e || e->kind != ACTION || e->disabled) return;
    Out *o = event(BN_TELL_MENU_CHOSEN, m->tag);
    out_text(o, e->id);
    out_text(o, e->role);
    tell(o);
    /* The system does what the role says, as AppKit does on macOS. The app hears of the choice before that. */
    if (*e->role) g_timeout_add_full(G_PRIORITY_DEFAULT_IDLE, 20, role_later, g_strdup(e->role), g_free);
}

/* Says to a panel that is about to open a menu whether it has to ask for it again. */
static void answer_opening(Menu *m, GDBusMethodInvocation *call) {
    gboolean changed = m->told != m->revision;
    if (!strcmp(g_dbus_method_invocation_get_method_name(call), "AboutToShow")) {
        g_dbus_method_invocation_return_value(call, g_variant_new("(b)", changed));
        return;
    }
    GVariantBuilder updated, unknown;
    g_variant_builder_init(&updated, G_VARIANT_TYPE("ai"));
    g_variant_builder_init(&unknown, G_VARIANT_TYPE("ai"));
    if (changed) g_variant_builder_add(&updated, "i", 0);
    g_dbus_method_invocation_return_value(call, g_variant_new("(aiai)", &updated, &unknown));
}

static void on_menu_call(GDBusConnection *bus, const char *sender, const char *path, const char *name, const char *method,
                         GVariant *args, GDBusMethodInvocation *call, gpointer data) {
    (void)bus, (void)sender, (void)path, (void)name;
    Menu *m = data;
    if (!strcmp(method, "GetLayout")) {
        int number, depth;
        g_variant_get(args, "(ii@as)", &number, &depth, NULL);
        Entry *e = entry_at(m, number);
        if (number && !e) {
            g_dbus_method_invocation_return_error(call, G_DBUS_ERROR, G_DBUS_ERROR_INVALID_ARGS, "there is no item %d", number);
            return;
        }
        m->told = m->revision;
        g_dbus_method_invocation_return_value(call, g_variant_new("(u@(ia{sv}av))", m->revision, layout_of(m, (uint32_t)number, e, depth)));
    } else if (!strcmp(method, "GetGroupProperties")) {
        g_autoptr(GVariantIter) numbers = NULL;
        g_variant_get(args, "(ai@as)", &numbers, NULL);
        GVariantBuilder all;
        g_variant_builder_init(&all, G_VARIANT_TYPE("a(ia{sv})"));
        int number;
        /* No numbers mean every item. */
        if (g_variant_iter_n_children(numbers) == 0)
            for (guint i = 0; i < m->entries->len; i++) {
                const Entry *e = m->entries->pdata[i];
                g_variant_builder_add(&all, "(i@a{sv})", (gint32)e->number, properties_of(e));
            }
        while (g_variant_iter_next(numbers, "i", &number)) {
            Entry *e = entry_at(m, number);
            if (e || !number) g_variant_builder_add(&all, "(i@a{sv})", number, properties_of(e));
        }
        g_dbus_method_invocation_return_value(call, g_variant_new("(a(ia{sv}))", &all));
    } else if (!strcmp(method, "GetProperty")) {
        int number;
        const char *property;
        g_variant_get(args, "(i&s)", &number, &property);
        g_autoptr(GVariant) all = g_variant_ref_sink(properties_of(entry_at(m, number)));
        g_autoptr(GVariant) value = g_variant_lookup_value(all, property, NULL);
        if (value) g_dbus_method_invocation_return_value(call, g_variant_new("(v)", value));
        else g_dbus_method_invocation_return_error(call, G_DBUS_ERROR, G_DBUS_ERROR_INVALID_ARGS, "item %d has no %s", number, property);
    } else if (!strcmp(method, "Event")) {
        int number;
        const char *what;
        g_variant_get(args, "(i&s@vu)", &number, &what, NULL, NULL);
        on_choice(m, number, what);
        g_dbus_method_invocation_return_value(call, NULL);
    } else if (!strcmp(method, "EventGroup")) {
        g_autoptr(GVariantIter) events = NULL;
        g_variant_get(args, "(a(isvu))", &events);
        int number;
        const char *what;
        GVariantBuilder unknown;
        g_variant_builder_init(&unknown, G_VARIANT_TYPE("ai"));
        while (g_variant_iter_next(events, "(i&s@vu)", &number, &what, NULL, NULL)) {
            if (number && !entry_at(m, number)) g_variant_builder_add(&unknown, "i", number);
            on_choice(m, number, what);
        }
        g_dbus_method_invocation_return_value(call, g_variant_new("(ai)", &unknown));
    } else {
        /* A panel may ask while the app is still at work on another menu, or on this one. */
        gboolean one = !strcmp(method, "AboutToShow"), root = FALSE;
        if (one) {
            int number;
            g_variant_get(args, "(i)", &number);
            root = number == 0;
        } else {
            g_autoptr(GVariantIter) numbers = NULL;
            g_variant_get(args, "(ai)", &numbers);
            int number;
            while (g_variant_iter_next(numbers, "i", &number)) root = root || number == 0;
        }
        if (!root || !m->tells_opening) {
            answer_opening(m, call);
            return;
        }
        g_ptr_array_add(m->openings, call);
        if (m->openings->len == 1) tell(event(BN_TELL_TRAY_OPENS, m->tag)); /* `menus_settled` answers */
    }
}

static GVariant *on_menu_property(GDBusConnection *bus, const char *sender, const char *path, const char *interface,
                                  const char *name, GError **error, gpointer data) {
    (void)bus, (void)sender, (void)path, (void)interface, (void)error, (void)data;
    if (!strcmp(name, "Version")) return g_variant_new_uint32(3);
    if (!strcmp(name, "TextDirection")) return g_variant_new_string(gtk_widget_get_default_direction() == GTK_TEXT_DIR_RTL ? "rtl" : "ltr");
    if (!strcmp(name, "Status")) return g_variant_new_string("normal");
    return g_variant_new_strv(NULL, 0);
}

static Menu *menu_new(const char *tag, GDBusConnection *bus, GError **error) {
    static const GDBusInterfaceVTable calls = {.method_call = on_menu_call, .get_property = on_menu_property};
    Menu *m = g_new0(Menu, 1);
    guint object = g_dbus_connection_register_object(bus, MENU_PATH, interface(MENU), &calls, m, NULL, error);
    if (!object) {
        g_free(m);
        return NULL;
    }
    m->tag = g_strdup(tag);
    m->bus = g_object_ref(bus);
    m->object = object;
    m->entries = g_ptr_array_new_with_free_func(free_entry);
    m->openings = g_ptr_array_new();
    if (!menus) menus = g_ptr_array_new();
    g_ptr_array_add(menus, m);
    return m;
}

static void answer_openings(Menu *m) {
    for (guint i = 0; i < m->openings->len; i++) answer_opening(m, m->openings->pdata[i]);
    g_ptr_array_set_size(m->openings, 0);
}

static void menu_free(Menu *m) {
    answer_openings(m);
    g_ptr_array_remove(menus, m);
    g_dbus_connection_unregister_object(m->bus, m->object);
    g_object_unref(m->bus);
    g_ptr_array_unref(m->entries);
    g_ptr_array_unref(m->openings);
    g_free(m->tag);
    g_free(m);
}

/* Takes the new entries. The panel asks for them again if they look different. */
static void menu_set(Menu *m, GPtrArray *entries) {
    gboolean same = entries->len == m->entries->len;
    for (guint i = 0; same && i < entries->len; i++) same = is_same(entries->pdata[i], m->entries->pdata[i]);
    g_ptr_array_unref(m->entries);
    m->entries = entries;
    if (same) return;
    m->revision++;
    g_dbus_connection_emit_signal(m->bus, NULL, MENU_PATH, MENU, "LayoutUpdated", g_variant_new("(ui)", m->revision, 0), NULL);
}

void menus_settled(void) {
    for (guint i = 0; menus && i < menus->len; i++) answer_openings(menus->pdata[i]);
}

/* --- Icons in the panel --- */

typedef struct {
    char *tag, *name; /* `name` is the one on the bus */
    GDBusConnection *bus; /* its own, because every icon has the same path */
    guint object, owner, watch;
    Menu *menu;
    char *icon, *tooltip, *title;
    GVariant *pixels;
    gboolean takes_clicks;
    gboolean known, shown; /* whether a panel answered yet, and has it */
    guint asked;           /* requests that wait for that */
} Tray;

static GHashTable *trays; /* by their tags */

/* An SVG is a shape in the color of the panel's text, as on macOS and Windows. Panels do not say their
 * color, so it goes by whether the desktop is dark. */
static gboolean is_shape(const char *path) {
    size_t len = strlen(path);
    return len > 4 && !g_ascii_strcasecmp(path + len - 4, ".svg");
}

static gboolean is_dark(void) {
    gboolean dark = FALSE;
    g_autofree char *theme = NULL;
    g_object_get(gtk_settings_get_default(), "gtk-application-prefer-dark-theme", &dark, "gtk-theme-name", &theme, NULL);
    g_autofree char *lower = theme ? g_ascii_strdown(theme, -1) : NULL;
    return dark || (lower && strstr(lower, "dark"));
}

/* `whole` within a square of `side`, or the file itself for an SVG, which is drawn for each size. */
static GdkPixbuf *fitted(const char *path, GdkPixbuf *whole, int side, GError **error) {
    if (!whole) return gdk_pixbuf_new_from_file_at_scale(path, side, side, TRUE, error);
    double wide = gdk_pixbuf_get_width(whole), high = gdk_pixbuf_get_height(whole), scale = side / MAX(wide, high);
    return gdk_pixbuf_scale_simple(whole, MAX(1, (int)(wide * scale + 0.5)), MAX(1, (int)(high * scale + 0.5)), GDK_INTERP_BILINEAR);
}

/* The icon at the sizes panels use, as they want it: squares of alpha, red, green, blue, each a byte. */
static GVariant *load_pixels(const char *path, GError **error) {
    static const int sides[] = {16, 22, 24, 32, 48};
    gboolean shape = is_shape(path);
    guint8 paint = is_dark() ? 0xff : 0;
    g_autoptr(GdkPixbuf) whole = NULL;
    if (!shape && !(whole = gdk_pixbuf_new_from_file(path, error))) return NULL;
    GVariantBuilder all;
    g_variant_builder_init(&all, G_VARIANT_TYPE("a(iiay)"));
    for (size_t i = 0; i < G_N_ELEMENTS(sides); i++) {
        int side = sides[i];
        g_autoptr(GdkPixbuf) read = fitted(path, whole, side, error);
        if (!read) {
            g_variant_builder_clear(&all);
            return NULL;
        }
        g_autoptr(GdkPixbuf) image = gdk_pixbuf_add_alpha(read, FALSE, 0, 0, 0);
        int wide = MIN(side, gdk_pixbuf_get_width(image)), high = MIN(side, gdk_pixbuf_get_height(image)), stride = gdk_pixbuf_get_rowstride(image);
        int left = (side - wide) / 2, top = (side - high) / 2;
        const guint8 *from = gdk_pixbuf_read_pixels(image);
        gsize len = (gsize)side * (gsize)side * 4;
        guint8 *to = g_malloc0(len);
        for (int y = 0; y < high; y++)
            for (int x = 0; x < wide; x++) {
                const guint8 *p = from + y * stride + x * 4;
                guint8 *q = to + ((top + y) * side + left + x) * 4;
                q[0] = p[3];
                for (int c = 0; c < 3; c++) q[c + 1] = shape ? paint : p[c];
            }
        g_autoptr(GBytes) bytes = g_bytes_new_take(to, len);
        g_variant_builder_add(&all, "(ii@ay)", side, side, g_variant_new_from_bytes(G_VARIANT_TYPE_BYTESTRING, bytes, TRUE));
    }
    return g_variant_ref_sink(g_variant_builder_end(&all));
}

static const char *icon_name(const Tray *t) {
    if (t->pixels) return "";
    if (*t->icon) return t->icon;
    GtkIconTheme *theme = gtk_icon_theme_get_for_display(gdk_display_get_default());
    return gtk_icon_theme_has_icon(theme, app_id) ? app_id : "application-x-executable";
}

static GVariant *no_pixels(void) { return g_variant_new_array(G_VARIANT_TYPE("(iiay)"), NULL, 0); }

static GVariant *on_item_property(GDBusConnection *bus, const char *sender, const char *path, const char *interface,
                                  const char *name, GError **error, gpointer data) {
    (void)bus, (void)sender, (void)path, (void)interface, (void)error;
    Tray *t = data;
    const char *tooltip = *t->tooltip ? t->tooltip : app_name;
    if (!strcmp(name, "Category")) return g_variant_new_string("ApplicationStatus");
    if (!strcmp(name, "Id")) return g_variant_new_string(app_id);
    if (!strcmp(name, "Title")) return g_variant_new_string(app_name);
    if (!strcmp(name, "Status")) return g_variant_new_string("Active");
    if (!strcmp(name, "IconName")) return g_variant_new_string(icon_name(t));
    if (!strcmp(name, "IconPixmap")) return t->pixels ? g_variant_ref(t->pixels) : no_pixels();
    if (!strcmp(name, "ToolTip")) return g_variant_new("(s@a(iiay)ss)", "", no_pixels(), tooltip, "");
    if (!strcmp(name, "ItemIsMenu")) return g_variant_new_boolean(!t->takes_clicks);
    if (!strcmp(name, "XAyatanaLabel")) return g_variant_new_string(t->title);
    /* A guide is the widest the label gets, for its room in the panel. A title has none. */
    if (!strcmp(name, "XAyatanaLabelGuide")) return g_variant_new_string("");
    return g_variant_new_object_path(t->menu->entries->len ? MENU_PATH : "/NO_DBUSMENU");
}

static void on_item_call(GDBusConnection *bus, const char *sender, const char *path, const char *interface, const char *method,
                         GVariant *args, GDBusMethodInvocation *call, gpointer data) {
    (void)bus, (void)sender, (void)path, (void)interface;
    Tray *t = data;
    if (!strcmp(method, "ProvideXdgActivationToken")) {
        const char *token;
        g_variant_get(args, "(&s)", &token);
        keep_token(token);
    } else if (!strcmp(method, "Activate")) {
        if (!t->takes_clicks) {
            /* Panels open the menu then. */
            g_dbus_method_invocation_return_error(call, G_DBUS_ERROR, G_DBUS_ERROR_UNKNOWN_METHOD, "this icon only has a menu");
            return;
        }
        gint32 x, y;
        g_variant_get(args, "(ii)", &x, &y);
        /* Only the place of the pointer comes, and zeros from a panel that does not say it. On Wayland it
         * would be of no use: no app can put a window there. */
        double scale = x11_scale();
        gboolean known = scale > 0 && (x || y);
        Out *o = event(BN_TELL_TRAY_CLICKED, t->tag);
        out_u8(o, known);
        if (known) out_f64(o, x / scale), out_f64(o, y / scale), out_f64(o, 0), out_f64(o, 0);
        tell(o);
    }
    g_dbus_method_invocation_return_value(call, NULL);
}

/* Every request gets an answer, also one that came while another waited. */
static void tray_answer(Tray *t, uint8_t reason, const char *why) {
    t->known = TRUE;
    for (; t->asked; t->asked--) {
        if (why) failed(t->tag, reason, "%s", why);
        else done(t->tag);
    }
}

#define NO_PANEL "no panel shows tray icons now; the icon appears when one does"

static Tray *tray_named(const char *name) {
    GHashTableIter all;
    gpointer t;
    if (!trays) return NULL;
    g_hash_table_iter_init(&all, trays);
    while (g_hash_table_iter_next(&all, NULL, &t))
        if (!strcmp(((Tray *)t)->name, name)) return t;
    return NULL;
}

static void on_registered(GObject *bus, GAsyncResult *result, gpointer data) {
    g_autofree char *name = data;
    GError *error = NULL;
    g_autoptr(GVariant) answer = g_dbus_connection_call_finish(G_DBUS_CONNECTION(bus), result, &error);
    /* It may have been taken away meanwhile. */
    Tray *t = tray_named(name);
    if (t && answer) {
        t->shown = TRUE;
        tray_answer(t, 0, NULL);
    } else if (t) {
        g_dbus_error_strip_remote_error(error);
        tray_answer(t, why_error(error), error->message);
    }
    g_clear_error(&error);
}

static void on_watcher(GDBusConnection *bus, const char *name, const char *owner, gpointer data) {
    (void)name, (void)owner;
    Tray *t = data;
    g_dbus_connection_call(bus, WATCHER, "/StatusNotifierWatcher", WATCHER, "RegisterStatusNotifierItem", g_variant_new("(s)", t->name),
                           NULL, G_DBUS_CALL_FLAGS_NONE, -1, NULL, on_registered, g_strdup(t->name));
}

static void on_no_watcher(GDBusConnection *bus, const char *name, gpointer data) {
    (void)bus, (void)name;
    Tray *t = data;
    t->shown = FALSE;
    tray_answer(t, BN_NO_UNAVAILABLE, NO_PANEL);
}

/* The name is ours, so a panel can find the icon by it. */
static void on_name(GDBusConnection *bus, const char *name, gpointer data) {
    (void)name;
    Tray *t = data;
    if (!t->watch) t->watch = g_bus_watch_name_on_connection(bus, WATCHER, G_BUS_NAME_WATCHER_FLAGS_NONE, on_watcher, on_no_watcher, t, NULL);
}

static void tray_free(gpointer data) {
    Tray *t = data;
    tray_answer(t, BN_NO_WITHDRAWN, "the app took the icon away");
    if (t->watch) g_bus_unwatch_name(t->watch);
    if (t->owner) g_bus_unown_name(t->owner);
    if (t->object) g_dbus_connection_unregister_object(t->bus, t->object);
    if (t->menu) menu_free(t->menu);
    if (t->bus) g_dbus_connection_close_sync(t->bus, NULL, NULL);
    g_clear_object(&t->bus);
    g_clear_pointer(&t->pixels, g_variant_unref);
    g_free(t->tag);
    g_free(t->name);
    g_free(t->icon);
    g_free(t->tooltip);
    g_free(t->title);
    g_free(t);
}

static Tray *tray_new(const char *tag, GError **error) {
    static const GDBusInterfaceVTable calls = {.method_call = on_item_call, .get_property = on_item_property};
    static guint last;
    g_autofree char *address = g_dbus_address_get_for_bus_sync(G_BUS_TYPE_SESSION, NULL, error);
    if (!address) return NULL;
    Tray *t = g_new0(Tray, 1);
    t->tag = g_strdup(tag);
    t->icon = g_strdup("");
    t->tooltip = g_strdup("");
    t->title = g_strdup("");
    t->bus = g_dbus_connection_new_for_address_sync(
        address, G_DBUS_CONNECTION_FLAGS_AUTHENTICATION_CLIENT | G_DBUS_CONNECTION_FLAGS_MESSAGE_BUS_CONNECTION, NULL, NULL, error);
    if (t->bus) t->menu = menu_new(tag, t->bus, error);
    if (t->menu) t->object = g_dbus_connection_register_object(t->bus, ITEM_PATH, interface(ITEM), &calls, t, NULL, error);
    if (!t->object) {
        tray_free(t);
        return NULL;
    }
    /* A Flatpak may only own names below its id, and all of them have the same small process ids. */
    if (g_file_test("/.flatpak-info", G_FILE_TEST_EXISTS)) t->name = g_strdup(g_dbus_connection_get_unique_name(t->bus));
    else t->name = g_strdup_printf(ITEM "-%d-%u", (int)getpid(), ++last);
    return t;
}

static void tray_signal(Tray *t, const char *name, GVariant *args) {
    g_dbus_connection_emit_signal(t->bus, NULL, ITEM_PATH, ITEM, name, args, NULL);
}

/* Takes the new pixels, which it owns from then on. Returns whether they are others. */
static gboolean tray_paint(Tray *t, GVariant *pixels) {
    gboolean changed = !t->pixels != !pixels || (pixels && !g_variant_equal(pixels, t->pixels));
    g_clear_pointer(&t->pixels, g_variant_unref);
    t->pixels = pixels;
    return changed;
}

/* The desktop turned dark or light. */
static void on_look(GtkSettings *settings, GParamSpec *what, gpointer data) {
    (void)settings, (void)what, (void)data;
    GHashTableIter all;
    gpointer value;
    g_hash_table_iter_init(&all, trays);
    while (g_hash_table_iter_next(&all, NULL, &value)) {
        Tray *t = value;
        if (!t->pixels || !is_shape(t->icon)) continue;
        GVariant *pixels = load_pixels(t->icon, NULL);
        /* The file may be gone by now. The old picture is better than none. */
        if (pixels && tray_paint(t, pixels)) tray_signal(t, "NewIcon", NULL);
    }
}

static gboolean replace(char **old, char *new) {
    gboolean changed = strcmp(*old, new) != 0;
    g_free(*old);
    *old = new;
    return changed;
}

static void tray_ask(const char *tag, In *in) {
    g_autofree char *icon = in_text(in), *tooltip = in_text(in), *title = in_text(in);
    gboolean takes_clicks = in_u8(in), tells_opening = in_u8(in);
    GError *error = NULL;
    g_autoptr(GVariant) pixels = NULL;
    if (g_path_is_absolute(icon) && !(pixels = load_pixels(icon, &error))) {
        failed_with(tag, error);
        return;
    }
    if (!trays) {
        trays = g_hash_table_new_full(g_str_hash, g_str_equal, NULL, tray_free);
        g_signal_connect(gtk_settings_get_default(), "notify::gtk-application-prefer-dark-theme", G_CALLBACK(on_look), NULL);
        g_signal_connect(gtk_settings_get_default(), "notify::gtk-theme-name", G_CALLBACK(on_look), NULL);
    }
    Tray *t = g_hash_table_lookup(trays, tag);
    gboolean is_new = !t;
    if (is_new && !(t = tray_new(tag, &error))) {
        failed_with(tag, error);
        return;
    }
    if (is_new) g_hash_table_insert(trays, t->tag, t);
    t->asked++;
    gboolean had_menu = t->menu->entries->len > 0;
    t->menu->tells_opening = tells_opening;
    menu_set(t->menu, read_entries(in));
    /* A name only counts without a picture. An update with the picture there was changes nothing. */
    gboolean has_picture = pixels != NULL;
    gboolean new_name = replace(&t->icon, g_steal_pointer(&icon)), new_icon = tray_paint(t, g_steal_pointer(&pixels)) || (new_name && !has_picture);
    gboolean new_tooltip = replace(&t->tooltip, g_steal_pointer(&tooltip)), new_title = replace(&t->title, g_steal_pointer(&title));
    gboolean new_clicks = t->takes_clicks != takes_clicks;
    t->takes_clicks = takes_clicks;
    if (is_new) {
        if (*t->name == ':') on_name(t->bus, t->name, t);
        else t->owner = g_bus_own_name_on_connection(t->bus, t->name, G_BUS_NAME_OWNER_FLAGS_NONE, on_name, NULL, t, NULL);
        return;
    }
    if (new_icon) tray_signal(t, "NewIcon", NULL);
    if (new_tooltip) tray_signal(t, "NewToolTip", NULL);
    if (new_title) tray_signal(t, "XAyatanaNewLabel", g_variant_new("(ss)", t->title, ""));
    if (had_menu != (t->menu->entries->len > 0)) tray_signal(t, "NewMenu", NULL);
    if (new_clicks) {
        /* There is no signal of its own for this one. */
        GVariantBuilder changed;
        g_variant_builder_init(&changed, G_VARIANT_TYPE("a{sv}"));
        g_variant_builder_add(&changed, "{sv}", "ItemIsMenu", g_variant_new_boolean(!takes_clicks));
        g_dbus_connection_emit_signal(t->bus, NULL, ITEM_PATH, "org.freedesktop.DBus.Properties", "PropertiesChanged",
                                      g_variant_new("(sa{sv}as)", ITEM, &changed, NULL), NULL);
    }
    /* While the first request waits for its answer, this one gets the same. */
    if (t->known) tray_answer(t, BN_NO_UNAVAILABLE, t->shown ? NULL : NO_PANEL);
}

/* --- The menu bar --- */

static Menu *bar;
static guint32 bar_window;
static guint bar_run;        /* counts the bars, to tell the answer for one that is gone */
static guint bar_watch;      /* for a panel that starts again */
static gboolean bar_there;   /* the desktop has it */
static GPtrArray *bar_asked; /* the tags of requests that wait to know that */

static void bar_call(const char *method, GVariant *args, GAsyncReadyCallback then) {
    g_dbus_connection_call(bar->bus, REGISTRAR, REGISTRAR_PATH, REGISTRAR, method, args, NULL, G_DBUS_CALL_FLAGS_NONE, -1, NULL,
                           then, GUINT_TO_POINTER(bar_run));
}

static void bar_answer(uint8_t reason, const char *why) {
    for (guint i = 0; i < bar_asked->len; i++) {
        if (why) failed(bar_asked->pdata[i], reason, "%s", why);
        else done(bar_asked->pdata[i]);
    }
    g_ptr_array_set_size(bar_asked, 0);
}

static void bar_free(void) {
    if (!bar) return;
    bar_answer(BN_NO_WITHDRAWN, "the app took the menus away");
    if (bar_watch) g_bus_unwatch_name(bar_watch);
    bar_watch = 0;
    bar_there = FALSE;
    bar_call("UnregisterWindow", g_variant_new("(u)", bar_window), NULL);
    g_clear_pointer(&bar, menu_free);
}

static void bar_register(GAsyncReadyCallback then) { bar_call("RegisterWindow", g_variant_new("(uo)", bar_window, MENU_PATH), then); }

static void on_registrar(GDBusConnection *bus, const char *name, const char *owner, gpointer data) {
    (void)bus, (void)name, (void)owner, (void)data;
    /* The first time it is told of the one that knows the window already. */
    if (bar_there) bar_register(NULL);
    bar_there = TRUE;
}

static void on_bar(GObject *bus, GAsyncResult *result, gpointer data) {
    g_autoptr(GError) error = NULL;
    g_autoptr(GVariant) answer = g_dbus_connection_call_finish(G_DBUS_CONNECTION(bus), result, &error);
    /* For menus the app took away meanwhile. */
    if (!bar || GPOINTER_TO_UINT(data) != bar_run) return;
    if (answer) {
        bar_answer(0, NULL);
        bar_watch = g_bus_watch_name_on_connection(bar->bus, REGISTRAR, G_BUS_NAME_WATCHER_FLAGS_NONE, on_registrar, NULL, NULL, NULL);
        return;
    }
    g_dbus_error_strip_remote_error(error);
    bar_answer(why_error(error), is_absent(error) ? "this desktop has no menu bar for apps" : error->message);
    bar_free();
}

/* The number by which the desktop knows the window, or 0: only X11 has one. */
static guint32 window_number(void) {
    GdkSurface *surface = x11_surface();
#ifdef GDK_WINDOWING_X11
    G_GNUC_BEGIN_IGNORE_DEPRECATIONS
    if (surface) return (guint32)gdk_x11_surface_get_xid(surface);
    G_GNUC_END_IGNORE_DEPRECATIONS
#endif
    return 0;
}

static void bar_ask(const char *tag, In *in) {
    GPtrArray *entries = read_entries(in);
    if (entries->len == 0) {
        g_ptr_array_unref(entries);
        bar_free();
        done(tag);
        return;
    }
    if (!bar_asked) bar_asked = g_ptr_array_new_with_free_func(g_free);
    if (bar) {
        replace(&bar->tag, g_strdup(tag));
        menu_set(bar, entries);
        if (bar_watch) done(tag);
        else g_ptr_array_add(bar_asked, g_strdup(tag));
        return;
    }
    GError *error = NULL;
    GDBusConnection *bus = session_bus(&error);
    bar_window = window_number();
    if (bus && !bar_window) {
        failed(tag, BN_NO_UNAVAILABLE, "this desktop has no menu bar for apps");
        g_ptr_array_unref(entries);
        return;
    }
    if (!bus || !(bar = menu_new(tag, bus, &error))) {
        failed_with(tag, error);
        g_ptr_array_unref(entries);
        return;
    }
    menu_set(bar, entries);
    bar_run++;
    g_ptr_array_add(bar_asked, g_strdup(tag));
    bar_register(on_bar);
}

void menus_ask(uint8_t kind, const char *tag, In *in) {
    if (kind == BN_ASK_TRAY) tray_ask(tag, in);
    else if (kind == BN_ASK_MENU_BAR) bar_ask(tag, in);
    else {
        if (trays) g_hash_table_remove(trays, tag);
        done(tag);
    }
}

void menus_stop(void) {
    if (trays) g_hash_table_remove_all(trays);
    bar_free();
}
