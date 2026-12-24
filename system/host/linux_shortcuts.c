/* Ported from nsh crates/nsh-platform-linux/src/global_shortcut.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
 * Shortcuts that work in every app, through the portal org.freedesktop.portal.GlobalShortcuts. A desktop
 * without it gives no app such keys, and then the app hears so.
 *
 * The portal binds the shortcuts of a session once. So each change makes a new session with all of them,
 * and the one before stays until that one is there. */
#include "linux.h"

#define SHORTCUTS "org.freedesktop.portal.GlobalShortcuts"

typedef struct {
    char *tag, *key, *what;
    uint8_t mods;
    guint asked;   /* requests that wait for the answer */
    gboolean sent; /* the session on its way has it, so its answer counts */
} Shortcut;

/* What happens with a new session until its shortcuts are bound. */
typedef struct {
    char *session;
    guint response; /* the signal that answers the call on its way */
} Binding;

static GDBusConnection *bus;
static GPtrArray *shortcuts;
static char *bound;      /* the session whose presses count */
static Binding *binding; /* the one on its way */
static guint soon;
static gboolean again;    /* something changed since the one on its way began */
static guint registering; /* the portal has yet to hear who the app is */
static gboolean held;     /* a change waits for that */
static gboolean is_there; /* the portal runs */

static void free_shortcut(gpointer data) {
    Shortcut *s = data;
    g_free(s->tag);
    g_free(s->key);
    g_free(s->what);
    g_free(s);
}

static void close_session(char *path) {
    if (!path) return;
    g_dbus_connection_call(bus, PORTAL, path, "org.freedesktop.portal.Session", "Close", NULL, NULL, G_DBUS_CALL_FLAGS_NONE, -1,
                           NULL, NULL, NULL);
    g_free(path);
}

static void refuse_one(Shortcut *s, uint8_t reason, const char *why) {
    for (; s->asked; s->asked--) failed(s->tag, reason, "%s", why);
}

/* Tells the requests that the session on its way was for that it did not work, and forgets their
 * shortcuts. Those that came later get a session of their own. */
static void refuse(uint8_t reason, const char *why) {
    for (guint i = shortcuts->len; i > 0; i--) {
        Shortcut *s = shortcuts->pdata[i - 1];
        if (!s->asked || !s->sent) continue;
        refuse_one(s, reason, why);
        g_ptr_array_remove_index(shortcuts, i - 1);
    }
}

static void bind_soon(void);

static void binding_end(void) {
    if (binding->response) g_dbus_connection_signal_unsubscribe(bus, binding->response);
    g_free(binding->session);
    g_clear_pointer(&binding, g_free);
    if (again) bind_soon();
}

static void binding_failed(uint8_t reason, const char *why) {
    close_session(g_steal_pointer(&binding->session));
    refuse(reason, why);
    binding_end();
}

static const char *why_not(GError *error) {
    if (is_absent(error)) return "this desktop gives no app shortcuts that work everywhere";
    g_dbus_error_strip_remote_error(error);
    return error->message;
}

/* The portal answers with a signal of a request, so listen before asking. The options for the call name
 * the request. */
static GVariant *listen(GDBusSignalCallback then, const char *extra) {
    g_autofree char *token = portal_token(), *path = portal_request(bus, token);
    if (binding->response) g_dbus_connection_signal_unsubscribe(bus, binding->response);
    binding->response = g_dbus_connection_signal_subscribe(bus, PORTAL, "org.freedesktop.portal.Request", "Response", path, NULL,
                                                           G_DBUS_SIGNAL_FLAGS_NONE, then, NULL, NULL);
    GVariantBuilder options;
    g_variant_builder_init(&options, G_VARIANT_TYPE("a{sv}"));
    g_variant_builder_add(&options, "{sv}", "handle_token", g_variant_new_string(token));
    if (extra) g_variant_builder_add(&options, "{sv}", extra, g_variant_new_take_string(portal_token()));
    return g_variant_builder_end(&options);
}

static void on_called(GObject *source, GAsyncResult *result, gpointer data) {
    (void)source, (void)data;
    g_autoptr(GError) error = NULL;
    g_autoptr(GVariant) answer = g_dbus_connection_call_finish(bus, result, &error);
    /* The answer itself comes as a signal. */
    if (!answer && binding) binding_failed(why_error(error), why_not(error));
}

static void on_bound(GDBusConnection *from, const char *sender, const char *path, const char *interface, const char *name,
                     GVariant *args, gpointer data) {
    (void)from, (void)sender, (void)path, (void)interface, (void)name, (void)data;
    guint32 code;
    g_autoptr(GVariant) results = NULL;
    g_variant_get(args, "(u@a{sv})", &code, &results);
    if (code != 0) {
        binding_failed(code == 1 ? BN_NO_DENIED : BN_NO_BROKEN, code == 1 ? "the person did not allow the shortcut" : "the desktop did not give the shortcut");
        return;
    }
    close_session(bound);
    bound = g_steal_pointer(&binding->session);
    g_autoptr(GVariant) given = g_variant_lookup_value(results, "shortcuts", G_VARIANT_TYPE("a(sa{sv})"));
    for (guint i = shortcuts->len; i > 0; i--) {
        Shortcut *s = shortcuts->pdata[i - 1];
        if (!s->asked || !s->sent) continue;
        g_autofree char *keys = NULL;
        gboolean found = !given;
        GVariantIter all;
        const char *id;
        GVariant *more;
        if (given) g_variant_iter_init(&all, given);
        while (given && g_variant_iter_next(&all, "(&s@a{sv})", &id, &more)) {
            if (!strcmp(id, s->tag)) {
                found = TRUE;
                g_variant_lookup(more, "trigger_description", "s", &keys);
            }
            g_variant_unref(more);
        }
        if (!found) {
            refuse_one(s, BN_NO_DENIED, "the desktop did not give the shortcut");
            g_ptr_array_remove_index(shortcuts, i - 1);
            continue;
        }
        if (!keys || !*keys) {
            g_free(keys);
            keys = keys_label(s->mods, s->key);
        }
        for (; s->asked; s->asked--) {
            Out *o = event(BN_TELL_SHORTCUT_READY, s->tag);
            out_text(o, keys);
            tell(o);
        }
    }
    binding_end();
}

static void on_session(GDBusConnection *from, const char *sender, const char *path, const char *interface, const char *name,
                       GVariant *args, gpointer data) {
    (void)from, (void)sender, (void)path, (void)interface, (void)name, (void)data;
    guint32 code;
    g_autoptr(GVariant) results = NULL;
    g_variant_get(args, "(u@a{sv})", &code, &results);
    if (code != 0 || !g_variant_lookup(results, "session_handle", "s", &binding->session) || !g_variant_is_object_path(binding->session)) {
        g_clear_pointer(&binding->session, g_free);
        binding_failed(BN_NO_BROKEN, "the desktop did not give the shortcut");
        return;
    }
    GVariantBuilder all;
    g_variant_builder_init(&all, G_VARIANT_TYPE("a(sa{sv})"));
    /* All there are now, also what came since the session was asked for. */
    if (!soon) again = FALSE;
    for (guint i = 0; i < shortcuts->len; i++) {
        Shortcut *s = shortcuts->pdata[i];
        s->sent = TRUE;
        g_autofree char *trigger = g_strconcat(s->mods & 1 ? "CTRL+" : "", s->mods & 2 ? "ALT+" : "", s->mods & 4 ? "SHIFT+" : "",
                                               s->mods & 8 ? "LOGO+" : "", key_name(s->key), NULL);
        GVariantBuilder one;
        g_variant_builder_init(&one, G_VARIANT_TYPE("a{sv}"));
        g_variant_builder_add(&one, "{sv}", "description", g_variant_new_string(*s->what ? s->what : app_name));
        g_variant_builder_add(&one, "{sv}", "preferred_trigger", g_variant_new_string(trigger));
        g_variant_builder_add(&all, "(sa{sv})", s->tag, &one);
    }
    /* First `listen`, which makes the options, then the arguments. */
    GVariant *options = listen(on_bound, NULL);
    g_dbus_connection_call(bus, PORTAL, PORTAL_PATH, SHORTCUTS, "BindShortcuts",
                           g_variant_new("(oa(sa{sv})s@a{sv})", binding->session, &all, "", options), NULL, G_DBUS_CALL_FLAGS_NONE,
                           -1, NULL, on_called, NULL);
}

static void on_pressed(GDBusConnection *from, const char *sender, const char *path, const char *interface, const char *name,
                       GVariant *args, gpointer data) {
    (void)from, (void)sender, (void)path, (void)interface, (void)name, (void)data;
    const char *session, *id;
    g_autoptr(GVariant) more = NULL;
    if (!g_variant_is_of_type(args, G_VARIANT_TYPE("(osta{sv})"))) return;
    g_variant_get(args, "(&o&st@a{sv})", &session, &id, NULL, &more);
    if (!bound || strcmp(session, bound)) return;
    for (guint i = 0; i < shortcuts->len; i++) {
        Shortcut *s = shortcuts->pdata[i];
        if (strcmp(s->tag, id)) continue;
        const char *token = NULL;
        if (g_variant_lookup(more, "activation_token", "&s", &token)) keep_token(token);
        tell(event(BN_TELL_SHORTCUT_PRESSED, s->tag));
        return;
    }
}

static void on_app_known(GObject *source, GAsyncResult *result, gpointer data) {
    (void)source, (void)data;
    g_autoptr(GVariant) answer = g_dbus_connection_call_finish(bus, result, NULL);
    registering--;
    if (registering || !(held || (!bound && !binding && shortcuts->len))) return;
    held = FALSE;
    bind_soon();
}

/* An app outside a sandbox has to say who it is before anything else, and be heard. Older portals do not
 * know this and go by other signs, and one that heard it already says so; neither matters. */
static void register_app(void) {
    registering++;
    GVariantBuilder options;
    g_variant_builder_init(&options, G_VARIANT_TYPE("a{sv}"));
    g_dbus_connection_call(bus, PORTAL, PORTAL_PATH, "org.freedesktop.host.portal.Registry", "Register",
                           g_variant_new("(sa{sv})", app_id, &options), NULL, G_DBUS_CALL_FLAGS_NONE, -1, NULL, on_app_known, NULL);
}

/* The portal was restarted, and its sessions are gone with the old one. */
static void on_portal_gone(GDBusConnection *from, const char *name, gpointer data) {
    (void)from, (void)name, (void)data;
    g_clear_pointer(&bound, g_free);
    /* Its answer will not come. The first time this only says that the portal was not started yet. */
    if (is_there && binding) {
        g_clear_pointer(&binding->session, g_free);
        binding_failed(BN_NO_BROKEN, "the desktop's portal stopped");
    }
    is_there = FALSE;
}

static void on_portal_there(GDBusConnection *from, const char *name, const char *owner, gpointer data) {
    (void)from, (void)name, (void)owner, (void)data;
    is_there = TRUE;
    register_app();
}

/* A connection of its own, because GTK may have used the shared one before `register_app`. */
static gboolean connect_to_portal(GError **error) {
    if (bus) return TRUE;
    g_autofree char *address = g_dbus_address_get_for_bus_sync(G_BUS_TYPE_SESSION, NULL, error);
    if (!address) return FALSE;
    bus = g_dbus_connection_new_for_address_sync(
        address, G_DBUS_CONNECTION_FLAGS_AUTHENTICATION_CLIENT | G_DBUS_CONNECTION_FLAGS_MESSAGE_BUS_CONNECTION, NULL, NULL, error);
    if (!bus) return FALSE;
    register_app();
    /* From any sender: with some versions of GLib and the portal the signal is lost if it is asked for by the
     * portal's name. `on_pressed` takes only those of our session, whose path nobody else knows. */
    g_dbus_connection_signal_subscribe(bus, NULL, SHORTCUTS, "Activated", PORTAL_PATH, NULL, G_DBUS_SIGNAL_FLAGS_NONE, on_pressed,
                                       NULL, NULL);
    g_bus_watch_name_on_connection(bus, PORTAL, G_BUS_NAME_WATCHER_FLAGS_NONE, on_portal_there, on_portal_gone, NULL, NULL);
    return TRUE;
}

static gboolean bind_now(gpointer data) {
    (void)data;
    soon = 0;
    if (registering && shortcuts->len) {
        held = TRUE;
        return G_SOURCE_REMOVE;
    }
    if (binding) {
        again = TRUE;
        return G_SOURCE_REMOVE;
    }
    again = FALSE;
    if (shortcuts->len == 0) {
        close_session(g_steal_pointer(&bound));
        return G_SOURCE_REMOVE;
    }
    binding = g_new0(Binding, 1);
    for (guint i = 0; i < shortcuts->len; i++) ((Shortcut *)shortcuts->pdata[i])->sent = TRUE;
    GVariant *options = listen(on_session, "session_handle_token");
    g_dbus_connection_call(bus, PORTAL, PORTAL_PATH, SHORTCUTS, "CreateSession", g_variant_new("(@a{sv})", options), NULL,
                           G_DBUS_CALL_FLAGS_NONE, -1, NULL, on_called, NULL);
    return G_SOURCE_REMOVE;
}

/* Several changes in a row make one session. */
static void bind_soon(void) {
    if (!soon) soon = g_idle_add(bind_now, NULL);
}

void shortcuts_ask(uint8_t kind, const char *tag, In *in) {
    if (!shortcuts) shortcuts = g_ptr_array_new_with_free_func(free_shortcut);
    guint at = 0;
    while (at < shortcuts->len && strcmp(((Shortcut *)shortcuts->pdata[at])->tag, tag)) at++;
    gboolean had = at < shortcuts->len;
    if (kind == BN_ASK_NO_SHORTCUT) {
        if (had) {
            refuse_one(shortcuts->pdata[at], BN_NO_WITHDRAWN, "the app no longer wants it");
            g_ptr_array_remove_index(shortcuts, at);
            bind_soon();
        }
        done(tag);
        return;
    }
    GError *error = NULL;
    if (!connect_to_portal(&error)) {
        failed_with(tag, error);
        return;
    }
    /* A request that still waits gets the answer for the new keys. */
    guint asked = 1;
    if (had) {
        asked += ((Shortcut *)shortcuts->pdata[at])->asked;
        g_ptr_array_remove_index(shortcuts, at);
    }
    Shortcut *s = g_new0(Shortcut, 1);
    s->tag = g_strdup(tag);
    s->mods = in_u8(in);
    s->key = in_text(in);
    s->what = in_text(in);
    s->asked = asked;
    g_ptr_array_add(shortcuts, s);
    bind_soon();
}

void shortcuts_stop(void) {
    g_clear_handle_id(&soon, g_source_remove);
    /* The sessions end with the connection. */
    if (bus) g_dbus_connection_close_sync(bus, NULL, NULL);
}
