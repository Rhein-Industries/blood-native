/* A color from anywhere on the screen, through the desktop's portal: no app may look at the windows of
 * others itself. */
#include "linux.h"
#ifdef GDK_WINDOWING_X11
#include <gdk/x11/gdkx.h>
#endif

static uint32_t part(double x) { return (uint32_t)(CLAMP(x, 0, 1) * 255 + 0.5); }

static void on_color(uint32_t code, GVariant *results, GError *error, gpointer data) {
    g_autofree char *tag = data;
    double r, g, b;
    if (error) {
        if (is_absent(error)) {
            failed(tag, BN_NO_UNAVAILABLE, "this desktop has no way to pick a color from the screen");
            g_error_free(error);
        } else {
            failed_with(tag, error);
        }
        return;
    }
    gboolean found = code == 0 && g_variant_lookup(results, "color", "(ddd)", &r, &g, &b);
    /* 1 is the person, who changed their mind. */
    if (!found && code != 1) {
        failed(tag, BN_NO_BROKEN, "the desktop gave no color");
        return;
    }
    Out *o = event(BN_TELL_COLOR, tag);
    out_u8(o, found);
    if (found) out_u32(o, part(r) << 24 | part(g) << 16 | part(b) << 8 | 0xff);
    tell(o);
}

void color_ask(const char *tag) {
    GError *error = NULL;
    GDBusConnection *bus = session_bus(&error);
    if (!bus) {
        failed_with(tag, error);
        return;
    }
    /* The window that asks, as portals write it. */
    char parent[32] = "";
#ifdef GDK_WINDOWING_X11
    G_GNUC_BEGIN_IGNORE_DEPRECATIONS
    if (x11_surface()) g_snprintf(parent, sizeof parent, "x11:%lx", (unsigned long)gdk_x11_surface_get_xid(x11_surface()));
    G_GNUC_END_IGNORE_DEPRECATIONS
#endif
    portal_call(bus, "org.freedesktop.portal.Screenshot", "PickColor", g_variant_new("(s)", parent), on_color, g_strdup(tag));
}
