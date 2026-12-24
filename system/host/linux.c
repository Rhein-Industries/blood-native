/* Ported from nsh crates/nsh-platform-linux/src/{app,window,system}.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
 * Bytes, buses and keys, starting once, and who answers what. */
#include "linux.h"
/* For `bn_push`: the role `quit` asks the app what its own window asks. */
#include "../../desktop/host/gtk_host.h"
#include <gio/gdesktopappinfo.h>

char *app_id, *app_name;
static GApplication *application;

/* --- Bytes --- */

uint8_t in_u8(In *in) { return in->at < in->end ? *in->at++ : 0; }

uint32_t in_u32(In *in) {
    uint32_t x = 0;
    if (in->end - in->at < 4) {
        in->at = in->end;
        return 0;
    }
    for (int i = 0; i < 4; i++) x |= (uint32_t)in->at[i] << (8 * i);
    in->at += 4;
    return x;
}

double in_f64(In *in) {
    uint64_t bits = in_u32(in);
    bits |= (uint64_t)in_u32(in) << 32;
    double x;
    memcpy(&x, &bits, 8);
    return x;
}

static const uint8_t *in_part(In *in, size_t *len) {
    *len = in_u32(in);
    if (*len > (size_t)(in->end - in->at)) *len = (size_t)(in->end - in->at);
    const uint8_t *from = in->at;
    in->at += *len;
    return from;
}

char *in_text(In *in) {
    size_t len;
    const char *from = (const char *)in_part(in, &len);
    if (!len || !memchr(from, 0, len)) return g_strndup(from, len);
    /* C texts end at a zero byte. A path that was cut there would name another file. */
    GString *whole = g_string_sized_new(len);
    for (size_t i = 0; i < len; i++)
        if (from[i]) g_string_append_c(whole, from[i]);
        else g_string_append(whole, "\xef\xbf\xbd");
    return g_string_free(whole, FALSE);
}

char **in_texts(In *in) {
    GPtrArray *all = g_ptr_array_new();
    for (uint32_t n = in_u32(in); n > 0 && in->at < in->end; n--) g_ptr_array_add(all, in_text(in));
    g_ptr_array_add(all, NULL);
    return (char **)g_ptr_array_free(all, FALSE);
}

GBytes *in_bytes(In *in) {
    size_t len;
    const uint8_t *from = in_part(in, &len);
    return g_bytes_new(from, len);
}

Out *event(uint8_t kind, const char *tag) {
    Out *o = g_byte_array_new();
    out_u8(o, kind);
    out_text(o, tag);
    return o;
}
void out_u8(Out *o, uint8_t x) { g_byte_array_append(o, &x, 1); }
void out_u32(Out *o, uint32_t x) {
    x = GUINT32_TO_LE(x);
    g_byte_array_append(o, (const uint8_t *)&x, 4);
}
void out_f64(Out *o, double x) {
    uint64_t bits;
    memcpy(&bits, &x, 8);
    bits = GUINT64_TO_LE(bits);
    g_byte_array_append(o, (const uint8_t *)&bits, 8);
}
void out_bytes(Out *o, const void *bytes, size_t len) {
    out_u32(o, (uint32_t)len);
    g_byte_array_append(o, bytes, (guint)len);
}
void out_text(Out *o, const char *text) { out_bytes(o, text ? text : "", text ? strlen(text) : 0); }

void tell(Out *o) {
    bn_post((const uint8_t *)"system", 6, o->data, o->len);
    g_byte_array_unref(o);
}

void done(const char *tag) { tell(event(BN_TELL_DONE, tag)); }

void failed(const char *tag, uint8_t reason, const char *format, ...) {
    va_list args;
    va_start(args, format);
    g_autofree char *why = g_strdup_vprintf(format, args);
    va_end(args);
    Out *o = event(BN_TELL_FAILED, tag);
    out_u8(o, reason);
    out_text(o, why);
    tell(o);
}

uint8_t why_error(const GError *error) {
    static const struct {
        int code;
        uint8_t reason;
    } io[] = {{G_IO_ERROR_NOT_FOUND, BN_NO_MISSING}, {G_IO_ERROR_PERMISSION_DENIED, BN_NO_DENIED}, {G_IO_ERROR_CANCELLED, BN_NO_DENIED},
              {G_IO_ERROR_NOT_SUPPORTED, BN_NO_UNAVAILABLE}, {G_IO_ERROR_INVALID_FILENAME, BN_NO_INVALID}};
    if (is_absent(error)) return BN_NO_UNAVAILABLE;
    if (g_error_matches(error, G_DBUS_ERROR, G_DBUS_ERROR_ACCESS_DENIED)) return BN_NO_DENIED;
    for (size_t i = 0; i < G_N_ELEMENTS(io); i++)
        if (g_error_matches(error, G_IO_ERROR, io[i].code)) return io[i].reason;
    return BN_NO_BROKEN;
}

void failed_with(const char *tag, GError *error) {
    uint8_t reason = why_error(error);
    g_dbus_error_strip_remote_error(error);
    failed(tag, reason, "%s", error->message);
    g_error_free(error);
}

/* --- Buses --- */

GDBusConnection *session_bus(GError **error) {
    /* GLib shares one connection, so asking again costs nothing. */
    static GDBusConnection *bus;
    if (bus && g_dbus_connection_is_closed(bus)) g_clear_object(&bus);
    if (!bus) {
        bus = g_bus_get_sync(G_BUS_TYPE_SESSION, NULL, error);
        if (bus) g_dbus_connection_set_exit_on_close(bus, FALSE);
    }
    return bus;
}

gboolean is_absent(const GError *error) {
    return g_error_matches(error, G_DBUS_ERROR, G_DBUS_ERROR_SERVICE_UNKNOWN) ||
           g_error_matches(error, G_DBUS_ERROR, G_DBUS_ERROR_NAME_HAS_NO_OWNER) ||
           g_error_matches(error, G_DBUS_ERROR, G_DBUS_ERROR_UNKNOWN_METHOD) ||
           g_error_matches(error, G_DBUS_ERROR, G_DBUS_ERROR_UNKNOWN_INTERFACE) ||
           g_error_matches(error, G_DBUS_ERROR, G_DBUS_ERROR_UNKNOWN_OBJECT) ||
           g_error_matches(error, G_DBUS_ERROR, G_DBUS_ERROR_SPAWN_SERVICE_NOT_FOUND);
}

char *portal_token(void) {
    static guint last;
    return g_strdup_printf("blood_%u_%u", g_random_int(), ++last);
}

char *portal_request(GDBusConnection *bus, const char *token) {
    g_autofree char *sender = g_strdup(g_dbus_connection_get_unique_name(bus) + 1);
    return g_strdup_printf(PORTAL_PATH "/request/%s/%s", g_strdelimit(sender, ".", '_'), token);
}

static GHashTable *calls; /* those that wait, by the paths of their requests */

typedef struct {
    char *path;
    GDBusConnection *bus;
    guint signal, watch;
    PortalAnswer then;
    gpointer data;
} Call;

static void portal_end(Call *c, uint32_t code, GVariant *results, GError *error) {
    g_dbus_connection_signal_unsubscribe(c->bus, c->signal);
    if (c->watch) g_bus_unwatch_name(c->watch);
    g_hash_table_remove(calls, c->path);
    c->then(code, results, error, c->data);
    g_free(c->path);
    g_free(c);
}

static void on_portal_response(GDBusConnection *bus, const char *sender, const char *path, const char *interface, const char *name,
                               GVariant *args, gpointer call) {
    (void)bus, (void)sender, (void)path, (void)interface, (void)name;
    guint32 code = 2;
    g_autoptr(GVariant) results = NULL;
    if (g_variant_is_of_type(args, G_VARIANT_TYPE("(ua{sv})"))) g_variant_get(args, "(u@a{sv})", &code, &results);
    portal_end(call, code, results, NULL);
}

static void on_portal_stopped(GDBusConnection *bus, const char *name, gpointer call) {
    (void)bus, (void)name;
    portal_end(call, 2, NULL, g_error_new_literal(G_IO_ERROR, G_IO_ERROR_FAILED, "the desktop's portal stopped"));
}

static void on_portal_called(GObject *bus, GAsyncResult *result, gpointer data) {
    g_autofree char *id = data;
    GError *error = NULL;
    g_autoptr(GVariant) answer = g_dbus_connection_call_finish(G_DBUS_CONNECTION(bus), result, &error);
    /* The response may have come first, and then the call is over. */
    Call *c = g_hash_table_lookup(calls, id);
    if (!c) {
        g_clear_error(&error);
        return;
    }
    if (!answer) portal_end(c, 2, NULL, error);
    else c->watch = g_bus_watch_name_on_connection(c->bus, PORTAL, G_BUS_NAME_WATCHER_FLAGS_NONE, NULL, on_portal_stopped, c, NULL);
}

void portal_call(GDBusConnection *bus, const char *interface, const char *method, GVariant *args, PortalAnswer then, gpointer data) {
    g_autofree char *token = portal_token();
    Call *c = g_new0(Call, 1);
    *c = (Call){.path = portal_request(bus, token), .bus = bus, .then = then, .data = data};
    if (!calls) calls = g_hash_table_new(g_str_hash, g_str_equal);
    g_hash_table_insert(calls, c->path, c);
    /* From any sender, as in linux_shortcuts.c: nobody else knows the path. */
    c->signal = g_dbus_connection_signal_subscribe(bus, NULL, "org.freedesktop.portal.Request", "Response", c->path, NULL,
                                                   G_DBUS_SIGNAL_FLAGS_NONE, on_portal_response, c, NULL);
    GVariantBuilder all;
    g_variant_builder_init(&all, G_VARIANT_TYPE_TUPLE);
    g_autoptr(GVariant) given = g_variant_ref_sink(args);
    for (gsize i = 0; i < g_variant_n_children(given); i++) {
        g_autoptr(GVariant) one = g_variant_get_child_value(given, i);
        g_variant_builder_add_value(&all, one);
    }
    g_variant_builder_open(&all, G_VARIANT_TYPE("a{sv}"));
    g_variant_builder_add(&all, "{sv}", "handle_token", g_variant_new_string(token));
    g_variant_builder_close(&all);
    g_dbus_connection_call(bus, PORTAL, PORTAL_PATH, interface, method, g_variant_builder_end(&all), NULL, G_DBUS_CALL_FLAGS_NONE, -1,
                           NULL, on_portal_called, g_strdup(c->path));
}

/* --- Keys --- */

const char *key_name(const char *key) {
    static const char *const names[][2] = {
        {"enter", "Return"}, {"escape", "Escape"}, {"tab", "Tab"}, {"backspace", "BackSpace"},
        {"delete", "Delete"}, {"insert", "Insert"}, {"space", "space"}, {"up", "Up"}, {"down", "Down"},
        {"left", "Left"}, {"right", "Right"}, {"home", "Home"}, {"end", "End"}, {"pageup", "Page_Up"},
        {"pagedown", "Page_Down"}, {"print", "Print"},
    };
    for (size_t i = 0; i < G_N_ELEMENTS(names); i++)
        if (!strcmp(key, names[i][0])) return names[i][1];
    if (key[0] == 'f' && key[1]) {
        static char function[4];
        g_snprintf(function, sizeof function, "F%s", key + 1);
        return function;
    }
    if (!key[0]) return "";
    const char *name = gdk_keyval_name(gdk_unicode_to_keyval(g_utf8_get_char(key)));
    return name ? name : key;
}

char *keys_label(uint8_t mods, const char *key) {
    g_autofree char *upper = strlen(key) == 1 ? g_ascii_strup(key, -1) : g_strdup(key_name(key));
    return g_strconcat(mods & 1 ? "Ctrl+" : "", mods & 2 ? "Alt+" : "", mods & 4 ? "Shift+" : "", mods & 8 ? "Super+" : "",
                       upper, NULL);
}

char *plain_label(const char *text) {
    g_auto(GStrv) parts = g_strsplit(text, "_", -1);
    return g_strjoinv("__", parts);
}

/* --- Starting --- */

/* In desktop/host/gtk.c: the app hears that the user opened it again. */
void bn_reopen(void);

/* Posts what another start of the app, or the desktop, wants from this one. */
static void launched(char **args, const char *folder) {
    Out *o = event(BN_TELL_LAUNCHED, "");
    out_u32(o, args ? g_strv_length(args) : 0);
    for (int i = 0; args && args[i]; i++) out_text(o, args[i]);
    out_u8(o, folder != NULL);
    if (folder) out_text(o, folder);
    tell(o);
    bn_reopen();
}

static int on_command_line(GApplication *app, GApplicationCommandLine *line, gpointer data) {
    (void)app, (void)data;
    int count;
    g_auto(GStrv) args = g_application_command_line_get_arguments(line, &count);
    /* The first one is the program. */
    launched(count > 0 ? args + 1 : NULL, g_application_command_line_get_cwd(line));
    g_autoptr(GVariant) more = g_application_command_line_get_platform_data(line);
    const char *token = NULL;
    if (more && !g_variant_lookup(more, "activation-token", "&s", &token)) g_variant_lookup(more, "desktop-startup-id", "&s", &token);
    keep_token(token);
    present();
    return 0;
}

/* The desktop can also ask an app that runs to open files, or only to show itself. */
static void on_open(GApplication *app, GFile **files, int count, const char *hint, gpointer data) {
    (void)app, (void)hint, (void)data;
    g_auto(GStrv) args = g_new0(char *, count + 1);
    for (int i = 0; i < count; i++) args[i] = g_file_get_uri(files[i]);
    launched(args, NULL);
    present();
}
static void on_activate(GApplication *app, gpointer data) {
    (void)app, (void)data;
    launched(NULL, NULL);
    present();
}

/* The bus takes no part of a name that starts with a digit, so such a part gets a `_` before it. NULL if the id is no
 * name even so. */
static char *bus_name_of(const char *id) {
    g_auto(GStrv) parts = g_strsplit(id, ".", -1);
    for (int i = 0; parts[i]; i++)
        if (g_ascii_isdigit(parts[i][0])) {
            char *was = parts[i];
            parts[i] = g_strconcat("_", was, NULL);
            g_free(was);
        }
    g_autofree char *name = g_strjoinv(".", parts);
    return g_application_id_is_valid(name) ? g_steal_pointer(&name) : NULL;
}

uint32_t bn_sys_start(const uint8_t *id, size_t id_len, const uint8_t *name, size_t name_len, uint32_t single,
                      const uint8_t *args, size_t args_len) {
    app_id = g_strndup((const char *)id, id_len);
    app_name = g_strndup((const char *)name, name_len);
    /* The desktop matches the window with the app's entry by this name. */
    g_set_prgname(app_id);
    g_set_application_name(app_name);
    g_autofree char *bus_name = single ? bus_name_of(app_id) : NULL;
    if (bus_name) {
        application = g_application_new(bus_name, G_APPLICATION_HANDLES_COMMAND_LINE | G_APPLICATION_HANDLES_OPEN);
        g_signal_connect(application, "command-line", G_CALLBACK(on_command_line), NULL);
        g_signal_connect(application, "open", G_CALLBACK(on_open), NULL);
        g_signal_connect(application, "activate", G_CALLBACK(on_activate), NULL);
        g_autoptr(GError) error = NULL;
        /* Without a session bus this is the only one, as far as anybody can tell. */
        if (!g_application_register(application, NULL, &error)) g_clear_object(&application);
        else if (g_application_get_is_remote(application)) {
            In in = {args, args + args_len};
            g_auto(GStrv) given = in_texts(&in);
            g_autoptr(GPtrArray) all = g_ptr_array_new();
            g_ptr_array_add(all, app_id);
            for (int i = 0; given[i]; i++) g_ptr_array_add(all, given[i]);
            g_application_run(application, (int)all->len, (char **)all->pdata);
            g_clear_object(&application);
            return 0;
        }
    }
    return gtk_init_check() ? 1 : 2;
}

/* --- Waiting --- */

static gboolean on_late(gpointer late) {
    *(gboolean *)late = TRUE;
    return G_SOURCE_REMOVE;
}

void wait_while(gboolean (*is_busy)(void)) {
    gboolean late = FALSE;
    guint timer = g_timeout_add(1000, on_late, &late);
    while (!late && is_busy()) g_main_context_iteration(NULL, TRUE);
    if (!late) g_source_remove(timer);
}

/* --- What the desktop knows of apps --- */

uint32_t bn_sys_opens(const uint8_t *kind, size_t len) {
    g_autofree char *type = g_strndup((const char *)kind, len);
    g_autoptr(GAppInfo) info = g_app_info_get_default_for_type(type, FALSE);
    return info != NULL;
}

void bn_sys_refresh(const uint8_t *folder, size_t len) {
    g_autofree char *dir = g_strndup((const char *)folder, len);
    char *command[] = {"update-desktop-database", "-q", dir, NULL};
    /* A desktop without this program has no such cache to keep. */
    g_spawn_async(NULL, command, NULL, G_SPAWN_SEARCH_PATH | G_SPAWN_STDOUT_TO_DEV_NULL | G_SPAWN_STDERR_TO_DEV_NULL, NULL, NULL,
                  NULL, NULL);
}

/* --- What a menu item does by its role --- */

/* Those that a focused field does itself, by GTK's names of its actions. */
static const char *const field_actions[][2] = {{"undo", "text.undo"},     {"redo", "text.redo"},     {"cut", "clipboard.cut"},
                                               {"copy", "clipboard.copy"}, {"paste", "clipboard.paste"}, {"selectAll", "selection.select-all"}};

gboolean carry_out_role(const char *role) {
    GtkWindow *window = app_window();
    if (!window) return FALSE;
    for (size_t i = 0; i < G_N_ELEMENTS(field_actions); i++)
        if (!strcmp(role, field_actions[i][0])) {
            GtkWidget *focus = gtk_window_get_focus(window);
            if (focus) gtk_widget_activate_action(focus, field_actions[i][1], NULL);
            return TRUE;
        }
    /* The app is asked before it quits or its window closes, as when its owner does either. */
    if (!strcmp(role, "quit")) bn_push((BnEvent){.kind = BN_EV_CLOSE, .code = BN_CLOSE_QUIT});
    else if (!strcmp(role, "close")) gtk_window_close(window);
    else if (!strcmp(role, "minimize") || !strcmp(role, "hide")) gtk_window_minimize(window);
    else if (!strcmp(role, "zoom")) {
        if (gtk_window_is_maximized(window)) gtk_window_unmaximize(window);
        else gtk_window_maximize(window);
    } else if (!strcmp(role, "toggleFullScreen")) {
        if (gtk_window_is_fullscreen(window)) gtk_window_unfullscreen(window);
        else gtk_window_fullscreen(window);
    } else return FALSE;
    return TRUE;
}

/* --- Requests --- */

void bn_sys_ask(const uint8_t *bytes, size_t len) {
    In in = {bytes, bytes + len};
    uint8_t kind = in_u8(&in);
    g_autofree char *tag = in_text(&in);
    switch (kind) {
    case BN_ASK_OPEN: case BN_ASK_SAVE: case BN_ASK_OPEN_PATH: case BN_ASK_REVEAL: case BN_ASK_TRASH: case BN_ASK_OPEN_URL:
        files_ask(kind, tag, &in);
        break;
    case BN_ASK_ALERT: alert_ask(tag, &in); break;
    case BN_ASK_COPY: case BN_ASK_COPY_IMAGE: case BN_ASK_COPY_FILES: case BN_ASK_PASTE: case BN_ASK_PASTE_IMAGE:
    case BN_ASK_PASTE_FILES: case BN_ASK_HAS_TEXT: case BN_ASK_HAS_IMAGE: case BN_ASK_COPY_DATA: case BN_ASK_PASTE_DATA:
        clipboard_ask(kind, tag, &in);
        break;
    case BN_ASK_NOTIFY: case BN_ASK_WITHDRAW: case BN_ASK_WITHDRAW_ALL: case BN_ASK_MAY_NOTIFY: notices_ask(kind, tag, &in); break;
    case BN_ASK_BADGE: case BN_ASK_PROGRESS: case BN_ASK_ATTENTION: launcher_ask(kind, tag, &in); break;
    case BN_ASK_TRAY: case BN_ASK_NO_TRAY: case BN_ASK_MENU_BAR: menus_ask(kind, tag, &in); break;
    case BN_ASK_SHORTCUT: case BN_ASK_NO_SHORTCUT: shortcuts_ask(kind, tag, &in); break;
    case BN_ASK_KEEP_AWAKE: case BN_ASK_LET_SLEEP: awake_ask(kind, tag, &in); break;
    case BN_ASK_RECENT: recent_ask(tag, &in); break;
    case BN_ASK_WINDOW: case BN_ASK_WINDOW_CHANGE: window_ask(kind, tag, &in); break;
    case BN_ASK_MEDIA: media_ask(tag, &in); break;
    case BN_ASK_COLOR: color_ask(tag); break;
    case BN_ASK_SHARE: failed(tag, BN_NO_UNAVAILABLE, "Linux has no way to share with other apps"); break;
    case BN_ASK_HANDOFF: failed(tag, BN_NO_UNAVAILABLE, "Linux cannot hand an address to another device"); break;
    case BN_ASK_PICTURES: failed(tag, BN_NO_UNAVAILABLE, "Linux has no dialog for pictures: open files instead"); break;
    case BN_ASK_PERFORM: {
        g_autofree char *role = in_text(&in);
        if (carry_out_role(role)) done(tag);
        else failed(tag, BN_NO_UNAVAILABLE, "Linux has nothing that does `%s`", role);
        break;
    }
    case BN_ASK_DOCK_MENU: failed(tag, BN_NO_UNAVAILABLE, "docks on Linux take no menu from an app that runs"); break;
    default: failed(tag, BN_NO_UNAVAILABLE, "this version of the package cannot do that"); break;
    }
}

void bn_sys_settled(uint32_t waiting) {
    if (!waiting) menus_settled();
}

void bn_sys_stop(void) {
    window_stop();
    media_stop();
    clipboard_stop();
    notices_stop();
    menus_stop();
    shortcuts_stop();
    awake_stop();
    if (application) {
        /* Gives the name back, so that the next start opens a window. */
        g_clear_object(&application);
    }
    g_autoptr(GError) error = NULL;
    GDBusConnection *bus = session_bus(&error);
    if (bus) g_dbus_connection_flush_sync(bus, NULL, NULL);
}
