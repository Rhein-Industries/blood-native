// Ported in part from nsh crates/nsh-platform-linux/src/{text,locale}.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
/* Languages for the GTK host: what the user reads and whose customs they follow, the language that the app is
 * in, and texts that its author changes while it runs. */
#include "gtk_host.h"
#include <langinfo.h>
#include <locale.h>

/* ---- the user's ---- */

/* "de_AT.UTF-8" is written "de-AT", and "sr_RS@latin" "sr-Latn-RS". NULL for a language that is none, as C is. */
static char *tag_of(const char *name) {
    size_t n = name ? strcspn(name, ".@") : 0;
    if (!n || strncmp(name, "C", n) == 0 || strncmp(name, "POSIX", n) == 0) return NULL;
    char *tag = g_strndup(name, n);
    g_strdelimit(tag, "_", '-');
    const char *at = strchr(name, '@'), *script = !at ? NULL : strcmp(at, "@latin") == 0 ? "Latn" : strcmp(at, "@cyrillic") == 0 ? "Cyrl" : NULL;
    if (script) {
        char *rest = strchr(tag, '-'), *with = NULL;
        if (rest) *rest++ = 0;
        with = rest ? g_strjoin("-", tag, script, rest, NULL) : g_strjoin("-", tag, script, NULL);
        g_free(tag);
        tag = with;
    }
    return tag;
}

/* The locale of a category. The variables say what the user wants even if it is not installed here. */
static char *own_locale(const char *category) {
    const char *all = g_getenv("LC_ALL"), *one = g_getenv(category);
    return tag_of(all && *all ? all : one && *one ? one : g_getenv("LANG"));
}

/* A fact is a name and its value. */
static void add_fact(GString *to, const char *name, const char *value) {
    if (to->len) g_string_append_c(to, '\x1f');
    g_string_append_printf(to, "%s\x1f%s", name, value);
}

/* The settings of the desktop that no locale has. NULL if this desktop has none, or the user left it alone. */
static char *own_clock(void) {
    GSettingsSchemaSource *all = g_settings_schema_source_get_default();
    GSettingsSchema *schema = all ? g_settings_schema_source_lookup(all, "org.gnome.desktop.interface", TRUE) : NULL;
    char *out = NULL;
    if (schema && g_settings_schema_has_key(schema, "clock-format")) {
        GSettings *s = g_settings_new_full(schema, NULL, NULL);
        GVariant *v = g_settings_get_user_value(s, "clock-format");
        if (v && g_variant_is_of_type(v, G_VARIANT_TYPE_STRING)) out = g_str_has_prefix(g_variant_get_string(v, NULL), "12") ? g_strdup("12") : g_strdup("24");
        if (v) g_variant_unref(v);
        g_object_unref(s);
    }
    if (schema) g_settings_schema_unref(schema);
    return out;
}

void bn_push_languages(void) {
    GString *list = g_string_new(NULL), *facts = g_string_new(NULL);
    const char *const *names = g_get_language_names();
    char *first = NULL;
    for (gsize i = 0; names[i]; i++) {
        /* The same language comes with its encoding and without. */
        char *tag = tag_of(names[i]), *hay = g_strdup_printf(",%s,", list->str), *needle = tag ? g_strdup_printf(",%s,", tag) : NULL;
        if (tag && !strstr(hay, needle)) {
            if (list->len) g_string_append_c(list, ',');
            g_string_append(list, tag);
            if (!first) first = g_strdup(tag);
        }
        g_free(tag); g_free(hay); g_free(needle);
    }
    bn_push((BnEvent){.kind = BN_EV_LOCALE, .text = first ? first : "en"});
    if (list->len) add_fact(facts, "languages", list->str);

    /* Dates and numbers go by categories of their own. The marks and units come from the C library, which has to know them. */
    char *dates = own_locale("LC_TIME"), *numbers = tag_of(setlocale(LC_NUMERIC, NULL)), *measures = tag_of(setlocale(LC_MEASUREMENT, NULL));
    if (dates && g_strcmp0(dates, first) != 0) add_fact(facts, "formats", dates);
    if (numbers && g_strcmp0(numbers, dates ? dates : first) != 0) {
        const struct lconv *c = localeconv();
        char *marks = g_strconcat(c->decimal_point, c->thousands_sep, NULL);
        if (g_utf8_validate(marks, -1, NULL)) add_fact(facts, "separators", marks);
        g_free(marks);
    }
    if (measures && g_strcmp0(measures, dates ? dates : first) != 0) {
        const char *system = nl_langinfo(_NL_MEASUREMENT_MEASUREMENT);
        add_fact(facts, "units", system && *system == 2 ? "us" : "metric");
    }
    char *clock = own_clock();
    if (clock) add_fact(facts, "hours", clock);
    GTimeZone *here = g_time_zone_new_local();
    const char *zone = g_time_zone_get_identifier(here);
    if (zone && *zone && *zone != '/') add_fact(facts, "time_zone", zone);
    g_time_zone_unref(here);
    if (facts->len) bn_push((BnEvent){.kind = BN_EV_FACTS, .text = facts->str});
    g_free(clock); g_free(dates); g_free(numbers); g_free(measures); g_free(first);
    g_string_free(list, TRUE);
    g_string_free(facts, TRUE);
}

/* ---- the app's ---- */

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
