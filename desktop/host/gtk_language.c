/* The language that the app is in, for the GTK host, and texts that its author changes while it runs. */
#include "gtk_host.h"

static PangoLanguage *own; /* NULL for the system's */
static int system_rtl = -1;

gboolean bn_system_rtl(void) {
    if (system_rtl < 0) system_rtl = gtk_widget_get_default_direction() == GTK_TEXT_DIR_RTL;
    return system_rtl;
}

/* Fonts say which country's letters they have, not which script: "zh-Hant-HK" is "zh-hk" to them. */
PangoLanguage *bn_language_of(const char *tag) {
    char *low = g_ascii_strdown(tag, -1);
    const char *known = low;
    if (g_str_has_prefix(low, "zh-hant")) known = strstr(low, "-hk") ? "zh-hk" : strstr(low, "-mo") ? "zh-mo" : "zh-tw";
    else if (g_str_has_prefix(low, "zh-hans") || strcmp(low, "zh") == 0) known = strstr(low, "-sg") ? "zh-sg" : "zh-cn";
    PangoLanguage *l = pango_language_from_string(known);
    g_free(low);
    return l;
}

PangoLanguage *bn_language(void) { return own ? own : pango_language_get_default(); }

gboolean bn_set_language(const char *tag, gboolean rtl) {
    PangoLanguage *now = *tag ? bn_language_of(tag) : NULL;
    GtkTextDirection way = rtl ? GTK_TEXT_DIR_RTL : GTK_TEXT_DIR_LTR;
    (void)bn_system_rtl();
    /* English says nothing new to a computer in American English, and spares it to measure all texts again. */
    gboolean same = way == gtk_widget_get_default_direction() && (now == own || (!own && pango_language_matches(pango_language_get_default(), pango_language_to_string(now))));
    if (same) return FALSE;
    own = now;
    gtk_widget_set_default_direction(way);
    return TRUE;
}

/* ---- texts during development ---- */

static GFileMonitor *texts;

static void push_texts(GFile *f) {
    char *all = NULL;
    gsize n = 0;
    if (!g_file_load_contents(f, NULL, &all, &n, NULL, NULL)) return;
    if (g_utf8_validate(all, (gssize)n, NULL)) {
        char *fact = g_strconcat("texts\x1f", all, NULL);
        bn_push((BnEvent){.kind = BN_EV_FACTS, .text = fact});
        g_free(fact);
    }
    g_free(all);
}

static void on_texts(GFileMonitor *m, GFile *f, GFile *other, GFileMonitorEvent e, gpointer data) {
    (void)m, (void)f, (void)other;
    /* A file that is moved into its place is a new one, and one that is written into says when it is done. */
    if (e == G_FILE_MONITOR_EVENT_CREATED || e == G_FILE_MONITOR_EVENT_CHANGES_DONE_HINT || e == G_FILE_MONITOR_EVENT_RENAMED) push_texts(data);
}

/* Whoever starts the app for its author names a file, into which the command `texts` writes them whenever a
 * translation changes. */
void bn_watch_texts(void) {
    const char *path = g_getenv("BLOOD_NATIVE_TEXTS");
    if (!path || !*path || texts) return;
    GFile *f = g_file_new_for_path(path);
    push_texts(f);
    texts = g_file_monitor_file(f, G_FILE_MONITOR_WATCH_MOVES, NULL, NULL);
    if (texts) g_signal_connect_data(texts, "changed", G_CALLBACK(on_texts), f, (GClosureNotify)(void (*)(void))g_object_unref, 0);
    else g_object_unref(f);
}

void bn_forget_texts(void) { g_clear_object(&texts); }
