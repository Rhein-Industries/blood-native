// Ported from nsh crates/nsh-platform-linux/src/{session,quit_request}.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
/* The end of the user's session, and of the app by another program. None of these closes the window.
 *
 * GNOME's session manager, and the ones that speak like it, or else the desktop portal, first ask every app whether the
 * session may end. That is before the user has confirmed it, so an app that has nothing against it only hears that it is
 * in the background. One that asks its user holds the end up and is shown as the one that does. Then they say that it
 * does end. Where neither is there, and for all that is left at the end, systemd sends SIGTERM. */
#define _GNU_SOURCE
#include "gtk_host.h"
#include <glib-unix.h>
#include <signal.h>

#define PORTAL "org.freedesktop.portal.Desktop"
#define PORTAL_PATH "/org/freedesktop/portal/desktop"
#define PORTAL_INHIBIT "org.freedesktop.portal.Inhibit"
#define MANAGER "org.gnome.SessionManager"
#define MANAGER_PATH "/org/gnome/SessionManager"
#define MANAGER_CLIENT "org.gnome.SessionManager.ClientPrivate"
/* What the desktop shows beside the name of the app. */
#define REASON "Finishing before it quits"
enum { NO_LOGOUT = 1 };

static GDBusConnection *bus;
static GCancellable *going;
static char *client;  /* the app at the session manager */
static char *monitor; /* or at the portal */
static guint ears[2]; /* what these two say */

/* The question that is open: the app has still to hear it, has heard it, holds the end up because of it. The last is
 * the end itself, which waits for the app to be done. */
static enum { NONE, ASKED, HEARD, ANSWERED, OVER } question;
static gboolean ending;  /* the session may end */
static gboolean refused; /* the app said no */

/* What holds the end up. */
static enum { FREE, WAITED_FOR, HELD } hold;
static gboolean let_go_then; /* it has to go as soon as it is there */
static guint32 cookie;       /* the manager's */
static char *request;        /* the portal's */

static void call(const char *name, const char *path, const char *iface, const char *method, GVariant *args) {
    if (bus) g_dbus_connection_call(bus, name, path, iface, method, args, NULL, G_DBUS_CALL_FLAGS_NONE, -1, NULL, NULL, NULL);
    else g_variant_unref(g_variant_ref_sink(args));
}

/* Tells whoever asked that the end may go on, as far as this answer goes. */
static void reply(gboolean may) {
    if (question == NONE) return;
    question = NONE;
    if (client) call(MANAGER, client, MANAGER_CLIENT, "EndSessionResponse", g_variant_new("(bs)", may, may ? "" : REASON));
    else if (monitor) call(PORTAL, PORTAL_PATH, PORTAL_INHIBIT, "QueryEndResponse", g_variant_new("(o)", monitor));
}

/* ---- holding it up ---- */

static void let_go(void) {
    if (hold == WAITED_FOR) { let_go_then = TRUE; return; }
    if (hold == HELD && request) call(PORTAL, request, "org.freedesktop.portal.Request", "Close", g_variant_new("()"));
    else if (hold == HELD) call(MANAGER, MANAGER_PATH, MANAGER, "Uninhibit", g_variant_new("(u)", cookie));
    g_clear_pointer(&request, g_free);
    hold = FREE;
}

static void on_held(GObject *o, GAsyncResult *r, gpointer data) {
    (void)data;
    GError *e = NULL;
    GVariant *v = g_dbus_connection_call_finish(G_DBUS_CONNECTION(o), r, &e);
    if (g_error_matches(e, G_IO_ERROR, G_IO_ERROR_CANCELLED)) { g_error_free(e); return; }
    hold = v ? HELD : FREE;
    if (v && client) g_variant_get(v, "(u)", &cookie);
    else if (v) g_variant_get(v, "(o)", &request);
    else g_warning("the session does not wait for this app: %s", e->message);
    if (let_go_then) let_go();
    let_go_then = FALSE;
    /* The manager takes this no for the same thing. */
    if (question != OVER) reply(v != NULL);
    if (v) g_variant_unref(v);
    g_clear_error(&e);
}

static void hold_up(void) {
    if (hold == WAITED_FOR) { let_go_then = FALSE; return; }
    if (hold == HELD) { reply(TRUE); return; }
    if (!bus || (!client && !monitor)) return;
    hold = WAITED_FOR;
    let_go_then = FALSE;
    if (client) {
        const char *name = g_get_prgname();
        g_dbus_connection_call(bus, MANAGER, MANAGER_PATH, MANAGER, "Inhibit", g_variant_new("(susu)", name ? name : "", 0, REASON, NO_LOGOUT), G_VARIANT_TYPE("(u)"), G_DBUS_CALL_FLAGS_NONE, -1, going, on_held, NULL);
        return;
    }
    GVariantBuilder options;
    g_variant_builder_init(&options, G_VARIANT_TYPE_VARDICT);
    g_variant_builder_add(&options, "{sv}", "reason", g_variant_new_string(REASON));
    g_dbus_connection_call(bus, PORTAL, PORTAL_PATH, PORTAL_INHIBIT, "Inhibit", g_variant_new("(sua{sv})", "", NO_LOGOUT, &options), G_VARIANT_TYPE("(o)"), G_DBUS_CALL_FLAGS_NONE, -1, going, on_held, NULL);
}

/* ---- what the session says ---- */

static void push(double how) { bn_push((BnEvent){.kind = BN_EV_CLOSE, .a = how, .code = BN_CLOSE_LOGOUT}); }

static void may_end(void) {
    if (question == OVER) return;
    question = ASKED;
    ending = TRUE;
    refused = FALSE;
    /* Whoever saves when nobody looks does so now. */
    bn_session_ends(TRUE);
    push(1);
}

static void goes_on(void) {
    if (question == OVER) return;
    question = NONE;
    ending = refused = FALSE;
    let_go();
    bn_session_ends(FALSE);
}

static void ends(void) {
    if (question == OVER) return;
    question = OVER;
    bn_session_ends(TRUE);
    push(2);
}

void bn_session_waits(void) {
    if (question != HEARD) return;
    /* It heard the question and has nothing against it, whatever it said the last time. */
    let_go();
    reply(TRUE);
}

void bn_session_taken(const BnEvent *e) { if (e->kind == BN_EV_CLOSE && e->a == 1 && question == ASKED) question = HEARD; }

void bn_session_answer(uint8_t what) {
    if (question == OVER) return;
    refused = what == BN_STAY;
    if (question == HEARD) { question = ANSWERED; hold_up(); }
    /* The user came back to the app to say no, and nobody asks any more. */
    else if (refused && !ending) let_go();
}

/* The user is back in the app, so the session goes on. A no holds until then: without it the end that is still being
 * asked for would go on. While the app has not answered it stays held up, as the user may be about to. */
void bn_session_active(void) {
    if (!ending || question != NONE) return;
    ending = FALSE;
    if (refused) let_go();
    bn_session_ends(FALSE);
}

static void on_client(GDBusConnection *c, const char *from, const char *path, const char *iface, const char *signal, GVariant *args, gpointer data) {
    (void)c, (void)from, (void)path, (void)iface, (void)args, (void)data;
    if (strcmp(signal, "QueryEndSession") == 0) may_end();
    else if (strcmp(signal, "CancelEndSession") == 0) goes_on();
    else if (strcmp(signal, "EndSession") == 0 || strcmp(signal, "Stop") == 0) ends();
}

static void on_state(GDBusConnection *c, const char *from, const char *path, const char *iface, const char *signal, GVariant *args, gpointer data) {
    (void)c, (void)from, (void)path, (void)iface, (void)signal, (void)data;
    if (!g_variant_is_of_type(args, G_VARIANT_TYPE("(oa{sv})"))) return;
    enum { RUNS = 1, ASKS, ENDS };
    guint32 state = 0;
    GVariant *all = g_variant_get_child_value(args, 1);
    g_variant_lookup(all, "session-state", "u", &state);
    g_variant_unref(all);
    if (state == ASKS) may_end();
    else if (state == ENDS) ends();
    else if (state == RUNS && ending) goes_on();
}

/* ---- joining it ---- */

static void on_monitor(GObject *o, GAsyncResult *r, gpointer data) {
    (void)data;
    GVariant *v = g_dbus_connection_call_finish(G_DBUS_CONNECTION(o), r, NULL);
    if (v) g_variant_unref(v);
}

/* The portal names its session after what it is given, so there is nothing to wait for. */
static void watch_portal(void) {
    static guint count;
    char *own = g_strdup(g_dbus_connection_get_unique_name(bus) + 1), *token = g_strdup_printf("bn%u_%u", (guint)getpid(), ++count);
    g_strdelimit(own, ".", '_');
    monitor = g_strdup_printf(PORTAL_PATH "/session/%s/%s", own, token);
    ears[1] = g_dbus_connection_signal_subscribe(bus, PORTAL, PORTAL_INHIBIT, "StateChanged", PORTAL_PATH, monitor, G_DBUS_SIGNAL_FLAGS_MATCH_ARG0_PATH, on_state, NULL, NULL);
    GVariantBuilder options;
    g_variant_builder_init(&options, G_VARIANT_TYPE_VARDICT);
    g_variant_builder_add(&options, "{sv}", "handle_token", g_variant_new_string(token));
    g_variant_builder_add(&options, "{sv}", "session_handle_token", g_variant_new_string(token));
    g_dbus_connection_call(bus, PORTAL, PORTAL_PATH, PORTAL_INHIBIT, "CreateMonitor", g_variant_new("(sa{sv})", "", &options), NULL, G_DBUS_CALL_FLAGS_NONE, -1, going, on_monitor, NULL);
    g_free(own);
    g_free(token);
}

static void on_registered(GObject *o, GAsyncResult *r, gpointer data) {
    (void)data;
    GError *e = NULL;
    GVariant *v = g_dbus_connection_call_finish(G_DBUS_CONNECTION(o), r, &e);
    gboolean gone = g_error_matches(e, G_IO_ERROR, G_IO_ERROR_CANCELLED);
    g_clear_error(&e);
    if (gone) return;
    if (!v) { watch_portal(); return; }
    g_variant_get(v, "(o)", &client);
    g_variant_unref(v);
    ears[0] = g_dbus_connection_signal_subscribe(bus, MANAGER, MANAGER_CLIENT, NULL, client, NULL, G_DBUS_SIGNAL_FLAGS_NONE, on_client, NULL, NULL);
}

static guint term;

/* It does not come out of the blue any more: the app hears it as an event. A second one ends the program at once. */
static gboolean on_term(gpointer data) {
    (void)data;
    term = 0;
    bn_push((BnEvent){.kind = BN_EV_CLOSE, .code = BN_CLOSE_TERMINATE});
    return G_SOURCE_REMOVE;
}

void bn_session_signals(void) {
    struct sigaction now;
    /* A program that does something of its own with it goes on doing so. */
    if (!term && sigaction(SIGTERM, NULL, &now) == 0 && !(now.sa_flags & SA_SIGINFO) && now.sa_handler == SIG_DFL) term = g_unix_signal_add(SIGTERM, on_term, NULL);
}

void bn_session_open(GDBusConnection *to) {
    bus = g_object_ref(to);
    going = g_cancellable_new();
    question = NONE;
    hold = FREE;
    ending = refused = let_go_then = FALSE;
    /* An app in a box of its own may only speak with the portal. */
    if (g_file_test("/.flatpak-info", G_FILE_TEST_EXISTS)) { watch_portal(); return; }
    const char *name = g_get_prgname(), *start = g_getenv("DESKTOP_AUTOSTART_ID");
    g_dbus_connection_call(bus, MANAGER, MANAGER_PATH, MANAGER, "RegisterClient", g_variant_new("(ss)", name ? name : "", start ? start : ""), G_VARIANT_TYPE("(o)"), G_DBUS_CALL_FLAGS_NO_AUTO_START, -1, going, on_registered, NULL);
    /* Programs that this one starts are others. */
    g_unsetenv("DESKTOP_AUTOSTART_ID");
}

void bn_session_close(void) {
    if (term) g_source_remove(term);
    term = 0;
    if (!bus) return;
    g_cancellable_cancel(going);
    g_clear_object(&going);
    /* Whatever was asked, the app is over now. */
    reply(TRUE);
    let_go();
    for (size_t i = 0; i < G_N_ELEMENTS(ears); i++) {
        if (ears[i]) g_dbus_connection_signal_unsubscribe(bus, ears[i]);
        ears[i] = 0;
    }
    if (client) call(MANAGER, MANAGER_PATH, MANAGER, "UnregisterClient", g_variant_new("(o)", client));
    if (monitor) call(PORTAL, monitor, "org.freedesktop.portal.Session", "Close", g_variant_new("()"));
    g_dbus_connection_flush_sync(bus, NULL, NULL);
    g_clear_pointer(&client, g_free);
    g_clear_pointer(&monitor, g_free);
    g_clear_object(&bus);
    hold = FREE;
}
