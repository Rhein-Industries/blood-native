/* Keeping the computer awake and its screen on: through the desktop's portal, and where there is none
 * through the screen saver's service and systemd-logind. */
#include "linux.h"
#include <gio/gunixfdlist.h>
#include <glib/gstdio.h>

/* What the portal calls it: no sleep, and no dark screen. */
#define NO_SLEEP 4u
#define NO_IDLE 8u

typedef struct {
    char *tag, *why;
    gboolean computer, screen;
    gboolean there; /* everything that was asked for is */
    guint asked;    /* requests that wait for that */
    gboolean gone;  /* the app let it go before it was there */
    char *request; /* the portal's */
    guint32 cookie; /* the screen saver's, if `saver` */
    gboolean saver;
    int lock; /* logind's, or -1 */
} Hold;

static GHashTable *holds; /* by their tags */

static void let_go(Hold *h) {
    GDBusConnection *bus = session_bus(NULL);
    if (bus && h->request)
        g_dbus_connection_call(bus, PORTAL, h->request, "org.freedesktop.portal.Request", "Close", NULL, NULL,
                               G_DBUS_CALL_FLAGS_NONE, -1, NULL, NULL, NULL);
    if (bus && h->saver)
        g_dbus_connection_call(bus, "org.freedesktop.ScreenSaver", "/org/freedesktop/ScreenSaver", "org.freedesktop.ScreenSaver",
                               "UnInhibit", g_variant_new("(u)", h->cookie), NULL, G_DBUS_CALL_FLAGS_NONE, -1, NULL, NULL, NULL);
    if (h->lock >= 0) g_close(h->lock, NULL);
    g_free(h->tag);
    g_free(h->why);
    g_free(h->request);
    g_free(h);
}

static void held(Hold *h) {
    h->there = TRUE;
    if (h->gone) let_go(h);
    else for (; h->asked; h->asked--) done(h->tag);
}

/* A part of it is not, so none is. */
static void not_held(Hold *h, const char *what, GError *error) {
    if (!h->gone) {
        g_dbus_error_strip_remote_error(error);
        for (; h->asked; h->asked--) {
            if (is_absent(error)) failed(h->tag, BN_NO_UNAVAILABLE, "%s", what);
            else failed(h->tag, why_error(error), "%s: %s", what, error->message);
        }
        g_hash_table_steal(holds, h->tag);
    }
    g_error_free(error);
    let_go(h);
}

static void on_lock(GObject *bus, GAsyncResult *result, gpointer data) {
    Hold *h = data;
    GError *error = NULL;
    g_autoptr(GUnixFDList) files = NULL;
    g_autoptr(GVariant) answer = g_dbus_connection_call_with_unix_fd_list_finish(G_DBUS_CONNECTION(bus), &files, result, &error);
    if (answer && files) {
        gint32 at;
        g_variant_get(answer, "(h)", &at);
        h->lock = g_unix_fd_list_get(files, at, &error);
    }
    if (h->lock < 0) not_held(h, "nothing on this computer can keep it from sleeping", error ? error : g_error_new_literal(G_IO_ERROR, G_IO_ERROR_FAILED, "no lock came"));
    else held(h);
}

static void on_system_bus(GObject *source, GAsyncResult *result, gpointer data) {
    (void)source;
    Hold *h = data;
    GError *error = NULL;
    GDBusConnection *bus = g_bus_get_finish(result, &error);
    if (!bus) {
        not_held(h, "nothing on this computer can keep it from sleeping", error);
        return;
    }
    g_dbus_connection_set_exit_on_close(bus, FALSE);
    g_dbus_connection_call_with_unix_fd_list(bus, "org.freedesktop.login1", "/org/freedesktop/login1",
                                             "org.freedesktop.login1.Manager", "Inhibit",
                                             g_variant_new("(ssss)", "sleep", app_name, h->why, "block"), G_VARIANT_TYPE("(h)"),
                                             G_DBUS_CALL_FLAGS_NONE, -1, NULL, NULL, on_lock, h);
    g_object_unref(bus);
}

static void lock_sleep(Hold *h) {
    if (h->computer) g_bus_get(G_BUS_TYPE_SYSTEM, NULL, on_system_bus, h);
    else held(h);
}

static void on_saver(GObject *bus, GAsyncResult *result, gpointer data) {
    Hold *h = data;
    GError *error = NULL;
    g_autoptr(GVariant) answer = g_dbus_connection_call_finish(G_DBUS_CONNECTION(bus), result, &error);
    if (!answer) {
        not_held(h, "nothing on this desktop can keep the screen on", error);
        return;
    }
    g_variant_get(answer, "(u)", &h->cookie);
    h->saver = TRUE;
    lock_sleep(h);
}

static void on_portal(GObject *source, GAsyncResult *result, gpointer data) {
    Hold *h = data;
    GDBusConnection *bus = G_DBUS_CONNECTION(source);
    GError *error = NULL;
    g_autoptr(GVariant) answer = g_dbus_connection_call_finish(bus, result, &error);
    if (answer) {
        g_variant_get(answer, "(o)", &h->request);
        held(h);
        return;
    }
    g_error_free(error);
    if (!h->screen) {
        lock_sleep(h);
        return;
    }
    g_dbus_connection_call(bus, "org.freedesktop.ScreenSaver", "/org/freedesktop/ScreenSaver", "org.freedesktop.ScreenSaver",
                           "Inhibit", g_variant_new("(ss)", app_name, h->why), G_VARIANT_TYPE("(u)"), G_DBUS_CALL_FLAGS_NONE, -1,
                           NULL, on_saver, h);
}

/* Takes away what `tag` holds. One that is still on its way is let go when it arrives. Returns how many
 * requests wait for that one. */
static guint drop(const char *tag) {
    Hold *h = holds ? g_hash_table_lookup(holds, tag) : NULL;
    if (!h) return 0;
    guint asked = h->asked;
    g_hash_table_steal(holds, tag);
    if (h->there) let_go(h);
    else h->gone = TRUE;
    return asked;
}

void awake_ask(uint8_t kind, const char *tag, In *in) {
    guint asked = drop(tag);
    if (kind == BN_ASK_LET_SLEEP) {
        for (; asked; asked--) failed(tag, BN_NO_WITHDRAWN, "the app no longer wants it");
        done(tag);
        return;
    }
    asked++;
    g_autofree char *why = in_text(in);
    gboolean computer = in_u8(in), screen = in_u8(in);
    if (!computer && !screen) {
        for (; asked; asked--) done(tag);
        return;
    }
    g_autoptr(GError) error = NULL;
    GDBusConnection *bus = session_bus(&error);
    if (!bus) {
        for (; asked; asked--) failed(tag, BN_NO_UNAVAILABLE, "%s", error->message);
        return;
    }
    if (!holds) holds = g_hash_table_new(g_str_hash, g_str_equal);
    Hold *h = g_new0(Hold, 1);
    h->tag = g_strdup(tag);
    h->why = g_strdup(why);
    h->computer = computer;
    h->screen = screen;
    h->lock = -1;
    h->asked = asked;
    g_hash_table_insert(holds, h->tag, h);
    GVariantBuilder options;
    g_variant_builder_init(&options, G_VARIANT_TYPE("a{sv}"));
    g_variant_builder_add(&options, "{sv}", "reason", g_variant_new_string(why));
    g_dbus_connection_call(bus, PORTAL, PORTAL_PATH, "org.freedesktop.portal.Inhibit", "Inhibit",
                           g_variant_new("(sua{sv})", "", (computer ? NO_SLEEP : 0) | (screen ? NO_IDLE : 0), &options),
                           G_VARIANT_TYPE("(o)"), G_DBUS_CALL_FLAGS_NONE, -1, NULL, on_portal, h);
}

void awake_stop(void) {
    if (!holds) return;
    g_autoptr(GList) tags = g_hash_table_get_keys(holds);
    for (GList *l = tags; l; l = l->next) drop(l->data);
}
