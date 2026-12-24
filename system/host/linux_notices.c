/* Ported from nsh crates/nsh-platform-linux/src/notifications.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
 * Notifications through org.freedesktop.Notifications. */
#include "linux.h"

#define NAME "org.freedesktop.Notifications"
#define PATH "/org/freedesktop/Notifications"
#define WAIT 5000 /* milliseconds for an answer */

typedef struct {
    uint8_t kind;
    char *tag, *title, *body, *sound, *picture;
    gboolean silent;
    char **buttons; /* id, label, id, label, ... */
} Request;

/* One request after the other: a notification that takes the place of another needs its number. */
static GQueue waiting = G_QUEUE_INIT;
static Request *current;
/* The number the service gave to the notification of each tag. */
static GHashTable *numbers;
static gboolean knows_service, takes_markup, takes_buttons;

static void go_on(void);

static void free_request(Request *r) {
    g_free(r->tag);
    g_free(r->title);
    g_free(r->body);
    g_free(r->sound);
    g_free(r->picture);
    g_strfreev(r->buttons);
    g_free(r);
}

static void finish(void) {
    g_clear_pointer(&current, free_request);
    go_on();
}

static void fail_current(GError *error) {
    if (is_absent(error)) {
        failed(current->tag, BN_NO_UNAVAILABLE, "this desktop shows no notifications");
        g_error_free(error);
    } else {
        failed_with(current->tag, error);
    }
    finish();
}

/* --- What the service tells --- */

static const char *tag_of(guint32 number) {
    GHashTableIter all;
    gpointer tag, value;
    g_hash_table_iter_init(&all, numbers);
    while (g_hash_table_iter_next(&all, &tag, &value))
        if (GPOINTER_TO_UINT(value) == number) return tag;
    return NULL;
}

static void on_signal(GDBusConnection *bus, const char *sender, const char *path, const char *interface, const char *name,
                      GVariant *args, gpointer data) {
    (void)bus, (void)sender, (void)path, (void)interface, (void)data;
    guint32 number;
    if (!strcmp(name, "NotificationClosed") && g_variant_is_of_type(args, G_VARIANT_TYPE("(uu)"))) {
        guint32 reason;
        g_variant_get(args, "(uu)", &number, &reason);
        const char *tag = tag_of(number);
        if (!tag) return;
        /* 3: the app took it back itself. */
        if (reason != 3) tell(event(BN_TELL_NOTICE_CLOSED, tag));
        g_hash_table_remove(numbers, tag);
        return;
    }
    if (!g_variant_is_of_type(args, G_VARIANT_TYPE("(us)"))) return;
    const char *text;
    g_variant_get(args, "(u&s)", &number, &text);
    const char *tag = tag_of(number);
    /* The signals go to every app. */
    if (!tag) return;
    if (!strcmp(name, "ActivationToken")) {
        keep_token(text);
    } else if (!strcmp(name, "ActionInvoked")) {
        gboolean whole = !strcmp(text, "default");
        if (whole) present();
        Out *o = event(BN_TELL_NOTICE_PRESSED, tag);
        /* The buttons go out with a letter before their ids, so that none can be `default`. */
        out_text(o, whole || !*text ? "" : text + 1);
        tell(o);
    }
}

static void on_vanished(GDBusConnection *bus, const char *name, gpointer data) {
    (void)bus, (void)name, (void)data;
    /* The next service numbers from the start and may be able to do other things. */
    g_hash_table_remove_all(numbers);
    knows_service = FALSE;
}

static void listen_to(GDBusConnection *bus) {
    if (numbers) return;
    numbers = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    g_dbus_connection_signal_subscribe(bus, NAME, NAME, NULL, PATH, NULL, G_DBUS_SIGNAL_FLAGS_NONE, on_signal, NULL, NULL);
    g_bus_watch_name_on_connection(bus, NAME, G_BUS_NAME_WATCHER_FLAGS_NONE, NULL, on_vanished, NULL, NULL);
}

/* --- Requests --- */

static void on_shown(GObject *bus, GAsyncResult *result, gpointer data) {
    (void)data;
    GError *error = NULL;
    g_autoptr(GVariant) answer = g_dbus_connection_call_finish(G_DBUS_CONNECTION(bus), result, &error);
    if (!answer) {
        fail_current(error);
        return;
    }
    guint32 number;
    g_variant_get(answer, "(u)", &number);
    g_hash_table_insert(numbers, g_strdup(current->tag), GUINT_TO_POINTER(number));
    done(current->tag);
    finish();
}

static void show(GDBusConnection *bus) {
    GVariantBuilder actions, hints;
    g_variant_builder_init(&actions, G_VARIANT_TYPE("as"));
    g_variant_builder_init(&hints, G_VARIANT_TYPE("a{sv}"));
    if (takes_buttons) {
        g_variant_builder_add(&actions, "s", "default");
        g_variant_builder_add(&actions, "s", "");
        for (int i = 0; current->buttons[i]; i += 2) {
            g_autofree char *id = g_strconcat("-", current->buttons[i], NULL);
            g_variant_builder_add(&actions, "s", id);
            g_variant_builder_add(&actions, "s", current->buttons[i + 1]);
        }
    }
    g_variant_builder_add(&hints, "{sv}", "desktop-entry", g_variant_new_string(app_id));
    if (current->silent) g_variant_builder_add(&hints, "{sv}", "suppress-sound", g_variant_new_boolean(TRUE));
    else if (*current->sound)
        g_variant_builder_add(&hints, "{sv}", g_path_is_absolute(current->sound) ? "sound-file" : "sound-name",
                              g_variant_new_string(current->sound));
    if (*current->picture) g_variant_builder_add(&hints, "{sv}", "image-path", g_variant_new_string(current->picture));
    g_autofree char *body = takes_markup ? g_markup_escape_text(current->body, -1) : g_strdup(current->body);
    guint32 old = GPOINTER_TO_UINT(g_hash_table_lookup(numbers, current->tag));
    GVariant *args = g_variant_new("(susssasa{sv}i)", app_name, old, "", current->title, body, &actions, &hints, -1);
    g_dbus_connection_call(bus, NAME, PATH, NAME, "Notify", args, G_VARIANT_TYPE("(u)"), G_DBUS_CALL_FLAGS_NONE, WAIT, NULL,
                           on_shown, NULL);
}

static void on_capabilities(GObject *bus, GAsyncResult *result, gpointer data) {
    (void)data;
    GError *error = NULL;
    g_autoptr(GVariant) answer = g_dbus_connection_call_finish(G_DBUS_CONNECTION(bus), result, &error);
    if (!answer) {
        fail_current(error);
        return;
    }
    g_autofree const char **all = NULL;
    g_variant_get(answer, "(^a&s)", &all);
    takes_markup = g_strv_contains(all, "body-markup");
    takes_buttons = g_strv_contains(all, "actions");
    knows_service = TRUE;
    show(G_DBUS_CONNECTION(bus));
}

static void on_closed(GObject *bus, GAsyncResult *result, gpointer data) {
    (void)data;
    /* One that is gone already gives an error, and gone is what was asked for. */
    g_autoptr(GVariant) answer = g_dbus_connection_call_finish(G_DBUS_CONNECTION(bus), result, NULL);
    done(current->tag);
    finish();
}

static void close_one(GDBusConnection *bus, const char *tag, GAsyncReadyCallback then) {
    guint32 number = GPOINTER_TO_UINT(g_hash_table_lookup(numbers, tag));
    g_dbus_connection_call(bus, NAME, PATH, NAME, "CloseNotification", g_variant_new("(u)", number), NULL,
                           G_DBUS_CALL_FLAGS_NONE, WAIT, NULL, then, NULL);
    g_hash_table_remove(numbers, tag);
}

static void go_on(void) {
    if (current || !(current = g_queue_pop_head(&waiting))) return;
    GError *error = NULL;
    GDBusConnection *bus = session_bus(&error);
    if (!bus) {
        failed_with(current->tag, error);
        finish();
        return;
    }
    listen_to(bus);
    if (current->kind == BN_ASK_NOTIFY) {
        if (knows_service) show(bus);
        else
            g_dbus_connection_call(bus, NAME, PATH, NAME, "GetCapabilities", NULL, G_VARIANT_TYPE("(as)"), G_DBUS_CALL_FLAGS_NONE,
                                   WAIT, NULL, on_capabilities, NULL);
        return;
    }
    if (current->kind == BN_ASK_WITHDRAW && g_hash_table_contains(numbers, current->tag)) {
        close_one(bus, current->tag, on_closed);
        return;
    }
    if (current->kind == BN_ASK_WITHDRAW_ALL) {
        g_autofree gpointer *tags = g_hash_table_get_keys_as_array(numbers, NULL);
        for (int i = 0; tags[i]; i++) close_one(bus, tags[i], NULL);
    }
    done(current->tag);
    finish();
}

/* No desktop asks the person: an app outside a sandbox may, where there is somebody to show them. */
static void tell_whether(const char *tag, gboolean may) {
    Out *o = event(BN_TELL_MAY_NOTIFY, tag);
    out_text(o, may ? "granted" : "unavailable");
    tell(o);
}

static void on_service(GObject *bus, GAsyncResult *result, gpointer data) {
    g_autofree char *tag = data;
    g_autoptr(GVariant) answer = g_dbus_connection_call_finish(G_DBUS_CONNECTION(bus), result, NULL);
    tell_whether(tag, answer != NULL);
}

static void ask_whether(const char *tag) {
    GDBusConnection *bus = session_bus(NULL);
    if (!bus) tell_whether(tag, FALSE);
    else
        g_dbus_connection_call(bus, NAME, PATH, NAME, "GetServerInformation", NULL, NULL, G_DBUS_CALL_FLAGS_NONE, WAIT, NULL, on_service,
                               g_strdup(tag));
}

void notices_ask(uint8_t kind, const char *tag, In *in) {
    if (kind == BN_ASK_MAY_NOTIFY) {
        ask_whether(tag);
        return;
    }
    Request *r = g_new0(Request, 1);
    r->kind = kind;
    r->tag = g_strdup(tag);
    if (kind == BN_ASK_NOTIFY) {
        r->title = in_text(in);
        r->body = in_text(in);
        r->silent = in_u8(in);
        r->sound = in_text(in);
        GPtrArray *buttons = g_ptr_array_new();
        for (uint32_t n = in_u32(in); n > 0 && in->at < in->end; n--) {
            g_ptr_array_add(buttons, in_text(in));
            g_ptr_array_add(buttons, in_text(in));
        }
        g_ptr_array_add(buttons, NULL);
        r->buttons = (char **)g_ptr_array_free(buttons, FALSE);
        r->picture = in_text(in);
    }
    g_queue_push_tail(&waiting, r);
    go_on();
}

static gboolean is_showing(void) { return current != NULL; }

/* What was asked for last still gets out. What is shown stays, as people expect. */
void notices_stop(void) { wait_while(is_showing); }
