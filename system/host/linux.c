/* Ported from nsh crates/nsh-platform-linux/src/{app,window,system}.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
 * The desktop around a GTK window: starting once, the window as it was, and who answers what. */
#include "linux.h"
#include <gio/gdesktopappinfo.h>
#include <math.h>

char *app_id, *app_name;
static GApplication *application;
static GtkWindow *watched;
static double placed[3]; /* width, height, mode */
static guint placing;    /* the timer that tells of a change */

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

void failed(const char *tag, const char *format, ...) {
    va_list args;
    va_start(args, format);
    g_autofree char *why = g_strdup_vprintf(format, args);
    va_end(args);
    Out *o = event(BN_TELL_FAILED, tag);
    out_text(o, why);
    tell(o);
}

void failed_with(const char *tag, GError *error) {
    g_dbus_error_strip_remote_error(error);
    failed(tag, "%s", error->message);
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

/* Posts what another start of the app, or the desktop, wants from this one. */
static void launched(char **args, const char *folder) {
    Out *o = event(BN_TELL_LAUNCHED, "");
    out_u32(o, args ? g_strv_length(args) : 0);
    for (int i = 0; args && args[i]; i++) out_text(o, args[i]);
    out_u8(o, folder != NULL);
    if (folder) out_text(o, folder);
    tell(o);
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

uint32_t bn_sys_start(const uint8_t *id, size_t id_len, const uint8_t *name, size_t name_len, uint32_t single,
                      const uint8_t *args, size_t args_len) {
    app_id = g_strndup((const char *)id, id_len);
    app_name = g_strndup((const char *)name, name_len);
    /* The desktop matches the window with the app's entry by this name. */
    g_set_prgname(app_id);
    g_set_application_name(app_name);
    if (single && g_application_id_is_valid(app_id)) {
        application = g_application_new(app_id, G_APPLICATION_HANDLES_COMMAND_LINE | G_APPLICATION_HANDLES_OPEN);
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

void bn_sys_screen(double *size, size_t len) {
    double wide = 0, high = 0;
    GdkDisplay *display = gdk_display_get_default();
    GListModel *monitors = display ? gdk_display_get_monitors(display) : NULL;
    for (guint i = 0; monitors && i < g_list_model_get_n_items(monitors); i++) {
        g_autoptr(GdkMonitor) monitor = g_list_model_get_item(monitors, i);
        GdkRectangle at;
        gdk_monitor_get_geometry(monitor, &at);
        if ((double)at.width * at.height > wide * high) wide = at.width, high = at.height;
    }
    if (len > 0) size[0] = wide;
    if (len > 1) size[1] = high;
}

/* --- The window --- */

GtkWindow *app_window(void) { return watched; }

static char *token;

void keep_token(const char *next) {
    if (!next || !*next) return;
    g_free(token);
    token = g_strdup(next);
}

void present(void) {
    if (!watched) return;
    if (token) gtk_window_set_startup_id(watched, token);
    g_clear_pointer(&token, g_free);
    gtk_window_present(watched);
}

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

static gboolean tell_placed(gpointer data) {
    (void)data;
    placing = 0;
    Out *o = event(BN_TELL_PLACED, "");
    for (int i = 0; i < 3; i++) out_f64(o, placed[i]);
    tell(o);
    return G_SOURCE_REMOVE;
}

static void on_placed(GtkWindow *window, GParamSpec *what, gpointer data) {
    (void)what, (void)data;
    int width, height;
    /* The size the window goes back to, not the one it has while it fills the screen. */
    gtk_window_get_default_size(window, &width, &height);
    double now[3] = {width, height, gtk_window_is_fullscreen(window) ? 2 : gtk_window_is_maximized(window) ? 1 : 0};
    if (width <= 0 || height <= 0 || !memcmp(now, placed, sizeof now)) return;
    memcpy(placed, now, sizeof now);
    /* Dragging an edge changes the size many times a second. */
    g_clear_handle_id(&placing, g_source_remove);
    placing = g_timeout_add(500, tell_placed, NULL);
}

static void on_window_gone(gpointer data, GObject *window) {
    (void)data, (void)window;
    watched = NULL;
}

void bn_sys_opened(uint32_t mode) {
    GListModel *all = gtk_window_get_toplevels();
    g_autoptr(GtkWindow) window = g_list_model_get_item(all, 0);
    if (!window) return;
    watched = window;
    g_object_weak_ref(G_OBJECT(window), on_window_gone, NULL);
    int width, height;
    gtk_window_get_default_size(window, &width, &height);
    placed[0] = width, placed[1] = height, placed[2] = mode;
    if (mode == 1) gtk_window_maximize(window);
    if (mode == 2) gtk_window_fullscreen(window);
    static const char *const changes[] = {"default-width", "default-height", "maximized", "fullscreened"};
    for (size_t i = 0; i < G_N_ELEMENTS(changes); i++) {
        g_autofree char *name = g_strconcat("notify::", changes[i], NULL);
        g_signal_connect(window, name, G_CALLBACK(on_placed), NULL);
    }
}

void bn_sys_window(double *place, size_t len) {
    for (size_t i = 0; i < len; i++) place[i] = i < 3 ? placed[i] : 0;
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
    case BN_ASK_PASTE_FILES: case BN_ASK_HAS_TEXT: case BN_ASK_HAS_IMAGE:
        clipboard_ask(kind, tag, &in);
        break;
    case BN_ASK_NOTIFY: case BN_ASK_WITHDRAW: case BN_ASK_WITHDRAW_ALL: case BN_ASK_MAY_NOTIFY: notices_ask(kind, tag, &in); break;
    case BN_ASK_BADGE: case BN_ASK_PROGRESS: case BN_ASK_ATTENTION: launcher_ask(kind, tag, &in); break;
    case BN_ASK_TRAY: case BN_ASK_NO_TRAY: case BN_ASK_MENU_BAR: menus_ask(kind, tag, &in); break;
    case BN_ASK_SHORTCUT: case BN_ASK_NO_SHORTCUT: shortcuts_ask(kind, tag, &in); break;
    case BN_ASK_KEEP_AWAKE: case BN_ASK_LET_SLEEP: awake_ask(kind, tag, &in); break;
    case BN_ASK_RECENT: recent_ask(tag, &in); break;
    case BN_ASK_WINDOW:
        if (in_u8(&in)) present();
        else if (watched) gtk_widget_set_visible(GTK_WIDGET(watched), FALSE);
        done(tag);
        break;
    default: failed(tag, "this version of the package cannot do that"); break;
    }
}

void bn_sys_settled(uint32_t waiting) {
    if (!waiting) menus_settled();
}

void bn_sys_stop(void) {
    g_clear_handle_id(&placing, g_source_remove);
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
