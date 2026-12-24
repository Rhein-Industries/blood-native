/* Ported from nsh crates/nsh-platform-linux/src/{notifications,window}.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
 * What the app's icon in a dock or a taskbar shows: a number, progress, and that it wants attention. Docks
 * share the signal com.canonical.Unity.LauncherEntry for all three. Nobody has to listen. */
#include "linux.h"
#ifdef GDK_WINDOWING_X11
#include <gdk/x11/gdkx.h>
#endif

/* Says to every dock what `changes`, an a{sv}, says of the icon. The rest stays as it was. */
static gboolean update(GVariantBuilder *changes, GError **error) {
    GDBusConnection *bus = session_bus(error);
    if (!bus) {
        g_variant_builder_clear(changes);
        return FALSE;
    }
    g_autofree char *path = g_strdup_printf("/com/canonical/unity/launcherentry/%u", g_str_hash(app_id));
    g_autofree char *app = g_strdup_printf("application://%s.desktop", app_id);
    return g_dbus_connection_emit_signal(bus, NULL, path, "com.canonical.Unity.LauncherEntry", "Update",
                                         g_variant_new("(sa{sv})", app, changes), error);
}

static gboolean set_attention(gboolean on, GError **error) {
#ifdef GDK_WINDOWING_X11
    GtkWindow *window = app_window();
    GdkSurface *surface = window ? gtk_native_get_surface(GTK_NATIVE(window)) : NULL;
    G_GNUC_BEGIN_IGNORE_DEPRECATIONS
    if (surface && GDK_IS_X11_SURFACE(surface)) gdk_x11_surface_set_urgency_hint(surface, on);
    G_GNUC_END_IGNORE_DEPRECATIONS
#endif
    GVariantBuilder changes;
    g_variant_builder_init(&changes, G_VARIANT_TYPE("a{sv}"));
    g_variant_builder_add(&changes, "{sv}", "urgent", g_variant_new_boolean(on));
    return update(&changes, error);
}

static gulong seen; /* waits for the person to come to the window */

static void on_active(GtkWindow *window, GParamSpec *what, gpointer data) {
    (void)what, (void)data;
    if (!gtk_window_is_active(window)) return;
    g_clear_signal_handler(&seen, window);
    set_attention(FALSE, NULL);
}

void launcher_ask(uint8_t kind, const char *tag, In *in) {
    GError *error = NULL;
    gboolean ok;
    if (kind == BN_ASK_ATTENTION) {
        GtkWindow *window = app_window();
        /* Whoever looks at the window needs no call. */
        gboolean on = in_u8(in) && !(window && gtk_window_is_active(window));
        if (on && window && !seen) seen = g_signal_connect(window, "notify::is-active", G_CALLBACK(on_active), NULL);
        if (!on && window) g_clear_signal_handler(&seen, window);
        ok = set_attention(on, &error);
    } else {
        GVariantBuilder changes;
        g_variant_builder_init(&changes, G_VARIANT_TYPE("a{sv}"));
        if (kind == BN_ASK_BADGE) {
            guint32 count = in_u32(in);
            g_variant_builder_add(&changes, "{sv}", "count", g_variant_new_int64(count));
            g_variant_builder_add(&changes, "{sv}", "count-visible", g_variant_new_boolean(count > 0));
        } else {
            /* Docks know a share and nothing else. */
            gboolean runs = in_u8(in) != 0, known = in_u8(in);
            double share = in_f64(in);
            g_variant_builder_add(&changes, "{sv}", "progress", g_variant_new_double(known && share > 0 ? MIN(share, 1) : 0));
            g_variant_builder_add(&changes, "{sv}", "progress-visible", g_variant_new_boolean(runs));
        }
        ok = update(&changes, &error);
    }
    if (ok) done(tag);
    else failed_with(tag, error);
}
