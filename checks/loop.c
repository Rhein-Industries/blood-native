/* A loop of the system inside bn_next, as one runs while the user sizes the window: for `checks work`. */
#include "../desktop/host/native_host.h"

uint32_t ck_loop(double ms);
uint32_t ck_inside(void);

#ifdef __linux__
#include <glib.h>

static gboolean inside;

static gboolean on_tick(gpointer data) {
    (void)data;
    bn_step();
    return G_SOURCE_CONTINUE;
}

static gboolean run_loop(gpointer ms) {
    GMainLoop *loop = g_main_loop_new(NULL, FALSE);
    guint ticks = g_timeout_add(10, on_tick, NULL);
    g_timeout_add_once(GPOINTER_TO_UINT(ms), (GSourceOnceFunc)g_main_loop_quit, loop);
    inside = TRUE;
    g_main_loop_run(loop);
    inside = FALSE;
    g_source_remove(ticks);
    g_main_loop_unref(loop);
    return G_SOURCE_REMOVE;
}

/* Begins one as soon as the app waits, for `ms` milliseconds. */
uint32_t ck_loop(double ms) {
    g_idle_add(run_loop, GUINT_TO_POINTER((guint)ms));
    return 1;
}
uint32_t ck_inside(void) { return inside; }
#else
/* Not tried on this platform. */
uint32_t ck_loop(double ms) { (void)ms; return 0; }
uint32_t ck_inside(void) { return 0; }
#endif
