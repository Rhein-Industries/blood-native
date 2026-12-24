/* Ported from nsh crates/nsh-platform-linux/src/media_session.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
 * What the app plays, for the desktop's player controls and media keys: the object that MPRIS 2.2
 * describes, on the bus while there is something to say. */
#include "linux.h"
#include <unistd.h>

#define PLAYER_PATH "/org/mpris/MediaPlayer2"
#define ROOT "org.mpris.MediaPlayer2"
#define PLAYER "org.mpris.MediaPlayer2.Player"
#define PROPERTY(name, type) "<property name='" name "' type='" type "' access='read'/>"

static const char xml[] =
    "<node><interface name='" ROOT "'><method name='Raise'/><method name='Quit'/>"
    PROPERTY("CanQuit", "b") PROPERTY("CanRaise", "b") PROPERTY("HasTrackList", "b") PROPERTY("Identity", "s")
    PROPERTY("DesktopEntry", "s") PROPERTY("SupportedUriSchemes", "as") PROPERTY("SupportedMimeTypes", "as")
    "</interface><interface name='" PLAYER "'>"
    "<method name='Next'/><method name='Previous'/><method name='Pause'/><method name='PlayPause'/><method name='Stop'/><method name='Play'/>"
    "<method name='Seek'><arg name='Offset' type='x' direction='in'/></method>"
    "<method name='SetPosition'><arg name='TrackId' type='o' direction='in'/><arg name='Position' type='x' direction='in'/></method>"
    "<method name='OpenUri'><arg name='Uri' type='s' direction='in'/></method>"
    "<signal name='Seeked'><arg name='Position' type='x'/></signal>"
    PROPERTY("PlaybackStatus", "s") PROPERTY("Metadata", "a{sv}") PROPERTY("Position", "x")
    "<property name='Rate' type='d' access='readwrite'/><property name='Volume' type='d' access='readwrite'/>"
    PROPERTY("MinimumRate", "d") PROPERTY("MaximumRate", "d") PROPERTY("CanGoNext", "b") PROPERTY("CanGoPrevious", "b")
    PROPERTY("CanPlay", "b") PROPERTY("CanPause", "b") PROPERTY("CanSeek", "b") PROPERTY("CanControl", "b")
    "</interface></node>";

enum { PLAY = 1, PAUSE = 2, STOP = 4 };
enum { STOPPED, PLAYING, PAUSED };

typedef struct {
    char *title, *artist, *album; /* no title: nothing plays */
    uint8_t playback, actions;
} Track;

static Track now;
static GDBusConnection *bus; /* set while the object is there */
static guint objects[2], owner;
static gboolean named;
static GPtrArray *asked; /* the tags of requests that wait for the name */

static void clear_track(Track *t) {
    g_free(t->title);
    g_free(t->artist);
    g_free(t->album);
    *t = (Track){0};
}

/* --- What the desktop reads --- */

static GVariant *metadata(void) {
    GVariantBuilder all;
    g_variant_builder_init(&all, G_VARIANT_TYPE("a{sv}"));
    g_variant_builder_add(&all, "{sv}", "mpris:trackid",
                          g_variant_new_object_path(now.title ? PLAYER_PATH "/Track/current" : PLAYER_PATH "/TrackList/NoTrack"));
    if (now.title) g_variant_builder_add(&all, "{sv}", "xesam:title", g_variant_new_string(now.title));
    if (now.artist) g_variant_builder_add(&all, "{sv}", "xesam:artist", g_variant_new_strv((const char *const *)&now.artist, 1));
    if (now.album) g_variant_builder_add(&all, "{sv}", "xesam:album", g_variant_new_string(now.album));
    return g_variant_builder_end(&all);
}

static GVariant *playback(void) {
    return g_variant_new_string(now.playback == PLAYING ? "Playing" : now.playback == PAUSED ? "Paused" : "Stopped");
}

static GVariant *on_property(GDBusConnection *from, const char *sender, const char *path, const char *interface, const char *name,
                             GError **error, gpointer data) {
    (void)from, (void)sender, (void)path, (void)interface, (void)error, (void)data;
    if (!strcmp(name, "Metadata")) return metadata();
    if (!strcmp(name, "PlaybackStatus")) return playback();
    if (!strcmp(name, "CanPlay")) return g_variant_new_boolean((now.actions & PLAY) != 0);
    if (!strcmp(name, "CanPause")) return g_variant_new_boolean((now.actions & PAUSE) != 0);
    if (!strcmp(name, "Identity")) return g_variant_new_string(app_name);
    if (!strcmp(name, "DesktopEntry")) return g_variant_new_string(app_id);
    if (!strcmp(name, "Position")) return g_variant_new_int64(0);
    if (strstr(name, "Rate") || !strcmp(name, "Volume")) return g_variant_new_double(1);
    if (g_str_has_prefix(name, "Supported")) return g_variant_new_strv(NULL, 0);
    return g_variant_new_boolean(!strcmp(name, "CanRaise") || !strcmp(name, "CanControl"));
}

/* Players have one speed and no volume of their own here. What is set is ignored, as MPRIS allows. */
static gboolean on_set(GDBusConnection *from, const char *sender, const char *path, const char *interface, const char *name,
                       GVariant *value, GError **error, gpointer data) {
    (void)from, (void)sender, (void)path, (void)interface, (void)name, (void)value, (void)error, (void)data;
    return TRUE;
}

/* --- What the desktop presses --- */

static uint8_t meant(const char *method) {
    if (!strcmp(method, "Play")) return PLAY;
    if (!strcmp(method, "Pause")) return PAUSE;
    if (!strcmp(method, "Stop")) return STOP;
    if (strcmp(method, "PlayPause")) return 0;
    /* As appdata's MediaActions.toggle. */
    if (now.actions & PAUSE && (now.playback == PLAYING || !(now.actions & PLAY))) return PAUSE;
    return PLAY;
}

static void on_call(GDBusConnection *from, const char *sender, const char *path, const char *interface, const char *method,
                    GVariant *args, GDBusMethodInvocation *call, gpointer data) {
    (void)from, (void)sender, (void)path, (void)args, (void)data;
    if (!strcmp(interface, ROOT)) {
        if (!strcmp(method, "Raise")) present();
    } else {
        uint8_t action = meant(method) & now.actions;
        if (action) {
            Out *o = event(BN_TELL_MEDIA, "");
            out_u8(o, action == PLAY ? 0 : action == PAUSE ? 1 : 2);
            tell(o);
        }
    }
    g_dbus_method_invocation_return_value(call, NULL);
}

/* --- Coming and going --- */

static void answer(uint8_t reason, const char *why) {
    for (guint i = 0; i < asked->len; i++) {
        if (why) failed(asked->pdata[i], reason, "%s", why);
        else done(asked->pdata[i]);
    }
    g_ptr_array_set_size(asked, 0);
}

static void take_away(void) {
    if (!bus) return;
    g_bus_unown_name(owner);
    for (size_t i = 0; i < G_N_ELEMENTS(objects); i++) {
        if (objects[i]) g_dbus_connection_unregister_object(bus, objects[i]);
        objects[i] = 0;
    }
    owner = 0;
    named = FALSE;
    bus = NULL;
}

static void on_named(GDBusConnection *from, const char *name, gpointer data) {
    (void)from, (void)name, (void)data;
    named = TRUE;
    answer(0, NULL);
}

static void on_name_lost(GDBusConnection *from, const char *name, gpointer data) {
    (void)from, (void)name, (void)data;
    take_away();
    answer(BN_NO_BROKEN, "the desktop gave this app no name as a player");
}

/* `org.mpris.MediaPlayer2.Notes.instance42` for com.example.Notes. */
static char *bus_name(void) {
    const char *dot = strrchr(app_id, '.');
    const char *last = dot && dot[1] ? dot + 1 : app_id;
    g_autoptr(GString) name = g_string_new(ROOT ".");
    if (g_ascii_isdigit(*last) || *last == '-') g_string_append_c(name, '_');
    for (const char *c = last; *c; c++) g_string_append_c(name, g_ascii_isalnum(*c) || *c == '-' ? *c : '_');
    if (!*last) g_string_append(name, "app");
    return g_strdup_printf("%s.instance%d", name->str, (int)getpid());
}

static gboolean publish(GError **error) {
    static const GDBusInterfaceVTable table = {.method_call = on_call, .get_property = on_property, .set_property = on_set};
    static GDBusNodeInfo *info;
    if (!info) info = g_dbus_node_info_new_for_xml(xml, NULL);
    if (!(bus = session_bus(error))) return FALSE;
    owner = 0;
    for (size_t i = 0; i < G_N_ELEMENTS(objects); i++) {
        objects[i] = g_dbus_connection_register_object(bus, PLAYER_PATH, info->interfaces[i], &table, NULL, NULL, error);
        if (!objects[i]) {
            if (i) g_dbus_connection_unregister_object(bus, objects[0]);
            objects[0] = 0;
            bus = NULL;
            return FALSE;
        }
    }
    g_autofree char *name = bus_name();
    owner = g_bus_own_name_on_connection(bus, name, G_BUS_NAME_OWNER_FLAGS_NONE, on_named, on_name_lost, NULL, NULL);
    return TRUE;
}

/* Says what is different from `was`. */
static void tell_changes(const Track *was) {
    GVariantBuilder changed;
    g_variant_builder_init(&changed, G_VARIANT_TYPE("a{sv}"));
    guint count = 0;
    if (g_strcmp0(was->title, now.title) || g_strcmp0(was->artist, now.artist) || g_strcmp0(was->album, now.album))
        g_variant_builder_add(&changed, "{sv}", "Metadata", metadata()), count++;
    if (was->playback != now.playback) g_variant_builder_add(&changed, "{sv}", "PlaybackStatus", playback()), count++;
    if ((was->actions ^ now.actions) & PLAY)
        g_variant_builder_add(&changed, "{sv}", "CanPlay", g_variant_new_boolean((now.actions & PLAY) != 0)), count++;
    if ((was->actions ^ now.actions) & PAUSE)
        g_variant_builder_add(&changed, "{sv}", "CanPause", g_variant_new_boolean((now.actions & PAUSE) != 0)), count++;
    GVariant *args = g_variant_ref_sink(g_variant_new("(sa{sv}as)", PLAYER, &changed, NULL));
    if (count) g_dbus_connection_emit_signal(bus, NULL, PLAYER_PATH, "org.freedesktop.DBus.Properties", "PropertiesChanged", args, NULL);
    g_variant_unref(args);
}

void media_ask(const char *tag, In *in) {
    if (!asked) asked = g_ptr_array_new_with_free_func(g_free);
    Track was = now;
    now = (Track){0};
    if (in_u8(in)) {
        now.title = in_text(in);
        if (in_u8(in)) now.artist = in_text(in);
        if (in_u8(in)) now.album = in_text(in);
    }
    now.playback = in_u8(in);
    now.actions = in_u8(in);
    GError *error = NULL;
    if (!now.title && !now.playback && !now.actions) {
        take_away();
        answer(BN_NO_WITHDRAWN, "the app plays nothing any more");
        done(tag);
    } else if (bus || publish(&error)) {
        if (named) tell_changes(&was);
        if (named) done(tag);
        else g_ptr_array_add(asked, g_strdup(tag));
    } else {
        failed_with(tag, error);
    }
    clear_track(&was);
}

void media_stop(void) {
    take_away();
    clear_track(&now);
}
