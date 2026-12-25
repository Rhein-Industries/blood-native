// Ported from nsh crates/nsh-platform-linux/src/system.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
/* What surrounds the window: light or dark, colors, the size of texts, languages and customs that the user set,
 * whether anybody can see the window, a screen reader, sleep and the clock. Most goes to the app as BN_EV_FACTS,
 * once at the start and then whatever changed. Nothing is asked again and again: the desktop says when. */
#define _GNU_SOURCE
#include "gtk_host.h"
#include <errno.h>
#include <glib-unix.h>
#include <langinfo.h>
#include <locale.h>
#include <math.h>
#include <sys/timerfd.h>
#include <sys/utsname.h>
#include <unistd.h>
#ifdef __GLIBC__
#include <malloc.h>
#endif

/* ---- telling ---- */

static GHashTable *known; /* what the app was told, by name */
static GString *news;     /* the changes, on their way */

static void add_news(const char *name, const char *value) {
    if (!news) news = g_string_new(NULL);
    g_string_append_printf(news, "%s%s\x1f%s", news->len ? "\x1f" : "", name, value);
}

static void fact(const char *name, const char *value) {
    if (!known || g_strcmp0(g_hash_table_lookup(known, name), value) == 0) return;
    g_hash_table_insert(known, (gpointer)name, g_strdup(value));
    add_news(name, value);
}
static void fact_if(const char *name, gboolean on) { fact(name, on ? "1" : "0"); }

static void tell(void) {
    if (!news || !news->len) return;
    bn_push((BnEvent){.kind = BN_EV_FACTS, .text = news->str});
    g_string_truncate(news, 0);
}

static GCancellable *going;  /* ends what is asked when the window closes */
static GDBusConnection *session, *machine;
static GArray *session_ears, *machine_ears; /* of the subscriptions */

static void listen_to(GDBusConnection *bus, const char *from, const char *path, const char *iface, const char *signal, const char *first, GDBusSignalCallback heard) {
    guint ear = g_dbus_connection_signal_subscribe(bus, from, iface, signal, path, first, G_DBUS_SIGNAL_FLAGS_NONE, heard, NULL, NULL);
    g_array_append_val(bus == session ? session_ears : machine_ears, ear);
}

/* What is inside of the boxes that values travel in. The caller lets go of it. */
static GVariant *unboxed(GVariant *value) {
    GVariant *v = g_variant_ref(value);
    while (g_variant_is_of_type(v, G_VARIANT_TYPE_VARIANT)) {
        GVariant *in = g_variant_get_variant(v);
        g_variant_unref(v);
        v = in;
    }
    return v;
}

/* ---- light and dark ---- */

#define APPEARANCE "org.freedesktop.appearance"
#define DARK_SETTING "gtk-application-prefer-dark-theme"

static int portal_dark = -1; /* -1 without a preference */
static gboolean own_dark, own_theme_dark; /* what GTK's settings say without the host */
static gboolean contrasts, plain_contrasts, theme_contrasts, less_motion;
static uint8_t forced;       /* by the app: 0 nothing, 1 light, 2 dark */
static gboolean light_theme; /* the theme had to make way for a light one */
static int setting;          /* above 0 while the host changes GTK's settings itself */

gboolean bn_system_dark(void) { return (portal_dark < 0 ? own_dark : portal_dark) || own_theme_dark; }
gboolean bn_system_contrast(void) { return contrasts || plain_contrasts || theme_contrasts; }
gboolean bn_system_less_motion(void) { return less_motion; }

static void read_theme(GtkSettings *s) {
    char *theme = NULL;
    g_object_get(s, "gtk-theme-name", &theme, NULL);
    char *lower = g_ascii_strdown(theme ? theme : "", -1);
    own_theme_dark = strstr(lower, "dark") != NULL;
    theme_contrasts = strstr(lower, "contrast") != NULL;
    g_free(lower);
    g_free(theme);
}

/* From GTK 4.20 on themes go by a setting of its own, which follows the portal until somebody sets it. */
static void set_scheme(GtkSettings *s, const char *to) {
    GParamSpec *p = g_object_class_find_property(G_OBJECT_GET_CLASS(s), "gtk-interface-color-scheme");
    if (!p || !G_IS_PARAM_SPEC_ENUM(p)) return;
    GEnumValue *want = g_enum_get_value_by_nick(G_PARAM_SPEC_ENUM(p)->enum_class, to);
    GEnumValue *unknown = g_enum_get_value_by_nick(G_PARAM_SPEC_ENUM(p)->enum_class, "unsupported");
    int now = -1;
    g_object_get(s, "gtk-interface-color-scheme", &now, NULL);
    /* Without a portal it is light already, and saying so would only load the theme again. */
    if (unknown && unknown->value == now && strcmp(to, "light") == 0) return;
    if (want && want->value != now) g_object_set(s, "gtk-interface-color-scheme", want->value, NULL);
}

/* Has GTK's own widgets follow. */
static void apply_look(void) {
    GtkSettings *s = gtk_settings_get_default();
    gboolean dark = forced ? forced == 2 : portal_dark < 0 ? own_dark : portal_dark, is;
    setting++;
    /* A theme that is dark by itself knows nothing of light. */
    if (forced == 1 && own_theme_dark) {
        if (!light_theme) g_object_set(s, "gtk-theme-name", "Default", NULL);
        light_theme = TRUE;
    } else if (light_theme) {
        gtk_settings_reset_property(s, "gtk-theme-name");
        light_theme = FALSE;
        /* The desktop may have another one by now. */
        read_theme(s);
    }
    g_object_get(s, DARK_SETTING, &is, NULL);
    if (is != dark) g_object_set(s, DARK_SETTING, dark, NULL);
    set_scheme(s, dark ? "dark" : "light");
    setting--;
}

static struct { gboolean dark, contrast, still; } told_look;

static void note_look(void) {
    told_look.dark = bn_system_dark();
    told_look.contrast = bn_system_contrast();
    told_look.still = less_motion;
}

/* What the environment says of it goes to the app if it is another now. */
static void look_changed(void) {
    apply_look();
    if (told_look.dark == bn_system_dark() && told_look.contrast == bn_system_contrast() && told_look.still == less_motion) return;
    note_look();
    bn_push_env();
}

void bn_force_look(uint8_t look) {
    if (look == forced || look > 2) return;
    forced = look;
    look_changed();
}

static void on_look(GObject *o, GParamSpec *p, gpointer data) {
    (void)data;
    if (setting) return;
    if (strcmp(p->name, DARK_SETTING) == 0) g_object_get(o, DARK_SETTING, &own_dark, NULL);
    else read_theme(GTK_SETTINGS(o));
    look_changed();
}

/* ---- what the settings portal says ---- */

static void accent(GVariant *v) {
    char s[9] = "";
    double r, g, b;
    if (g_variant_is_of_type(v, G_VARIANT_TYPE("(ddd)"))) {
        g_variant_get(v, "(ddd)", &r, &g, &b);
        /* Anything outside of 0 to 1 says that there is none. */
        if (r >= 0 && r <= 1 && g >= 0 && g <= 1 && b >= 0 && b <= 1) g_snprintf(s, sizeof s, "%02x%02x%02xff", (guint)lround(r * 255), (guint)lround(g * 255), (guint)lround(b * 255));
    }
    fact("accent", s);
}

static char *hours; /* what the desktop has for the clock: 12, 24 or nothing */
static void tell_customs(void);

/* Takes in one setting. Whoever calls this lets the app know. */
static void portal_says(const char *space, const char *key, GVariant *boxed) {
    GVariant *v = unboxed(boxed);
    guint32 n = g_variant_is_of_type(v, G_VARIANT_TYPE_UINT32) ? g_variant_get_uint32(v) : 0;
    if (strcmp(space, APPEARANCE) == 0) {
        /* 1 is dark, 2 light, and anything else no preference. */
        if (strcmp(key, "color-scheme") == 0) portal_dark = n == 1 ? 1 : n == 2 ? 0 : -1;
        else if (strcmp(key, "contrast") == 0) contrasts = n == 1;
        else if (strcmp(key, "reduced-motion") == 0) less_motion = n == 1;
        else if (strcmp(key, "accent-color") == 0) accent(v);
    } else if (strcmp(space, "org.gnome.desktop.interface") == 0 && strcmp(key, "clock-format") == 0 && g_variant_is_of_type(v, G_VARIANT_TYPE_STRING)) {
        const char *s = g_variant_get_string(v, NULL);
        g_free(hours);
        hours = g_strdup(strcmp(s, "12h") == 0 ? "12" : strcmp(s, "24h") == 0 ? "24" : "");
        tell_customs();
    } else if (strcmp(space, "org.gnome.desktop.a11y.interface") == 0 && strcmp(key, "high-contrast") == 0 && g_variant_is_of_type(v, G_VARIANT_TYPE_BOOLEAN)) {
        plain_contrasts = g_variant_get_boolean(v);
    }
    g_variant_unref(v);
}

static void on_setting(GDBusConnection *c, const char *from, const char *path, const char *iface, const char *signal, GVariant *args, gpointer data) {
    (void)c, (void)from, (void)path, (void)iface, (void)signal, (void)data;
    if (!g_variant_is_of_type(args, G_VARIANT_TYPE("(ssv)"))) return;
    const char *space, *key;
    GVariant *value;
    g_variant_get(args, "(&s&sv)", &space, &key, &value);
    portal_says(space, key, value);
    g_variant_unref(value);
    tell();
    look_changed();
}

static gboolean portal_answered;

static void on_settings(GObject *o, GAsyncResult *r, gpointer data) {
    (void)data;
    GError *e = NULL;
    GVariant *v = g_dbus_connection_call_finish(G_DBUS_CONNECTION(o), r, &e);
    gboolean gone = g_error_matches(e, G_IO_ERROR, G_IO_ERROR_CANCELLED);
    g_clear_error(&e);
    if (gone) return;
    portal_answered = TRUE;
    if (!v) return;
    GVariantIter *spaces, *keys;
    const char *space, *key;
    GVariant *value;
    g_variant_get(v, "(a{sa{sv}})", &spaces);
    while (g_variant_iter_next(spaces, "{&sa{sv}}", &space, &keys)) {
        while (g_variant_iter_next(keys, "{&sv}", &key, &value)) { portal_says(space, key, value); g_variant_unref(value); }
        g_variant_iter_free(keys);
    }
    g_variant_iter_free(spaces);
    g_variant_unref(v);
    tell();
    look_changed();
}

/* ---- the size of texts ---- */

static double text_scale;

double bn_text_scale(void) {
    int dpi = -1;
    if (text_scale > 0) return text_scale;
    /* In 1024 parts of a dot for an inch, of which there are 96 when nobody wants anything else. */
    g_object_get(gtk_settings_get_default(), "gtk-xft-dpi", &dpi, NULL);
    return text_scale = dpi > 0 ? (double)dpi / 1024 / 96 : 1;
}

void bn_tell_text_scale(void) {
    char s[G_ASCII_DTOSTR_BUF_SIZE];
    text_scale = 0;
    fact("text_scale", g_ascii_formatd(s, sizeof s, "%.4g", bn_text_scale()));
    tell();
}

/* ---- languages and customs ---- */

/* "de_AT.UTF-8" is written "de-AT", and "sr_RS@latin" "sr-Latn-RS". NULL for what is no language. */
static char *tag_of(const char *name) {
    char *own = g_strdup(name), *at = strchr(own, '@');
    const char *script = at && strcmp(at, "@latin") == 0 ? "-Latn" : at && strcmp(at, "@cyrillic") == 0 ? "-Cyrl" : "";
    own[strcspn(own, ".@")] = 0;
    if (!*own || strcmp(own, "C") == 0 || strcmp(own, "POSIX") == 0) { g_free(own); return NULL; }
    char *land = strchr(own, '_');
    if (land) *land++ = 0;
    char *tag = g_strconcat(own, script, land ? "-" : "", land ? land : "", NULL);
    g_free(own);
    return tag;
}

char *bn_languages(void) {
    GString *all = g_string_new(NULL);
    GHashTable *seen = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    for (const char *const *l = g_get_language_names(); *l; l++) {
        /* What stands with a code of letters comes again without it. */
        char *tag = strchr(*l, '.') ? NULL : tag_of(*l);
        if (!tag || !g_hash_table_add(seen, tag)) continue;
        g_string_append_printf(all, "%s%s", all->len ? "," : "", tag);
    }
    g_hash_table_unref(seen);
    if (!all->len) g_string_append(all, "en");
    return g_string_free(all, FALSE);
}

/* Whether a group of customs has another setting than `than`. */
static gboolean is_apart(const char *own, int than) {
    const char *other = setlocale(than, NULL);
    char *a = own ? tag_of(own) : NULL, *b = other ? tag_of(other) : NULL;
    gboolean apart = a && g_strcmp0(a, b) != 0;
    g_free(a);
    g_free(b);
    return apart;
}

/* The setting for a group of customs if it is another one than that of the language, or than that of dates, by which the app
 * goes in all of them. Without one those say it all, and the app knows more of that than the C library. */
static const char *custom_of(int group) {
    const char *own = setlocale(group, NULL);
    return is_apart(own, LC_MESSAGES) || is_apart(own, LC_TIME) ? own : NULL;
}

/* Whose dates and numbers the user wants, if that is not their first language. The variables say so even where the C library
 * lacks the data. */
static void tell_formats(void) {
    const char *all = g_getenv("LC_ALL"), *dates = g_getenv("LC_TIME");
    char *first = bn_languages(), *tag = !(all && *all) && dates && *dates ? tag_of(dates) : NULL;
    first[strcspn(first, ",")] = 0;
    fact("formats", tag && strcmp(tag, first) != 0 ? tag : "");
    g_free(tag);
    g_free(first);
    char *marks = NULL;
    if (custom_of(LC_NUMERIC)) {
        const struct lconv *c = localeconv();
        marks = g_strconcat(c->decimal_point, c->thousands_sep, NULL);
    }
    fact("separators", marks && g_utf8_validate(marks, -1, NULL) ? marks : "");
    g_free(marks);
}

/* A date as the C library writes it, `%d.%m.%Y`, in the way of the CLDR: `dd.MM.y`. Nothing if it has something else
 * in it. */
static char *date_pattern(const char *p) {
    static const struct { char c; const char *is; } fields[] = {{'d', "dd"}, {'e', "d"}, {'m', "MM"}, {'y', "yy"}, {'Y', "y"}, {'b', "MMM"}, {'h', "MMM"}, {'B', "MMMM"}, {'a', "EEE"}, {'A', "EEEE"}, {'F', "y-MM-dd"}, {'D', "MM/dd/yy"}};
    GString *out = g_string_new(NULL);
    for (; *p; p++) {
        if (*p != '%') {
            if (g_ascii_isalpha(*p) || *p == '\'') g_string_append_printf(out, *p == '\'' ? "''" : "'%c'", *p); else g_string_append_c(out, *p);
            continue;
        }
        /* How it is filled up. */
        gboolean bare = p[1] == '-';
        if (bare) p++;
        p++;
        size_t i = 0;
        while (i < G_N_ELEMENTS(fields) && fields[i].c != *p) i++;
        if (!*p || i == G_N_ELEMENTS(fields)) { g_string_truncate(out, 0); break; }
        g_string_append(out, bare && (*p == 'd' || *p == 'm') ? fields[i].is + 1 : fields[i].is);
    }
    return g_string_free(out, FALSE);
}

static gboolean has_region(const char *name, const char *const *regions) {
    const char *land = strchr(name, '_');
    for (; land && *regions; regions++) if (strncmp(land + 1, *regions, 2) == 0) return TRUE;
    return FALSE;
}

static void tell_customs(void) {
    const char *own = hours ? hours : "", *day = "", *units = "", *heat = "";
    char *date = NULL;
#ifdef __GLIBC__
    static const char *const days[] = {"sun", "mon", "tue", "wed", "thu", "fri", "sat"};
    static const char *const uk[] = {"GB", NULL}, *const fahrenheit[] = {"US", "BS", "BZ", "KY", "PR", "PW", NULL};
    const char *measures = custom_of(LC_MEASUREMENT);
    if (custom_of(LC_TIME)) {
        /* An hour of 12 is written with one of these. */
        const char *t = nl_langinfo(T_FMT);
        if (!*own) own = strstr(t, "%I") || strstr(t, "%l") || strstr(t, "%r") || strstr(t, "%p") ? "12" : "24";
        /* The first day of the week counts from this date on, which is a Sunday or the Monday behind it. */
        int from = (int)(intptr_t)nl_langinfo(_NL_TIME_WEEK_1STDAY) == 19971201 ? 1 : 0, first = *nl_langinfo(_NL_TIME_FIRST_WEEKDAY);
        if (first >= 1 && first <= 7) day = days[(from + first - 1) % 7];
        date = date_pattern(nl_langinfo(D_FMT));
    }
    if (measures) {
        units = *nl_langinfo(_NL_MEASUREMENT_MEASUREMENT) == 2 ? "us" : has_region(measures, uk) ? "uk" : "metric";
        heat = has_region(measures, fahrenheit) ? "fahrenheit" : "celsius";
    }
#else
    (void)custom_of, (void)date_pattern, (void)has_region;
#endif
    fact("hours", own);
    fact("first_weekday", day);
    fact("units", units);
    fact("temperature", heat);
    fact("short_date", date ? date : "");
    g_free(date);
}

/* ---- the clock ---- */

static char *zone;     /* the computer's, as the desktop said last; NULL to look for it */
static int alarm_fd = -1;
static guint alarm_source;

/* The name of a time zone, out of a path to its file if it is one. NULL for a rule such as CET-1CEST, but some names
 * read like one. */
static const char *zone_name(const char *s) {
    static const char *const like_rules[] = {"EST5EDT", "CST6CDT", "MST7MDT", "PST8PDT", "GMT0", "GMT+0", "GMT-0", NULL};
    if (*s == ':') s++;
    const char *in = strstr(s, "zoneinfo/");
    if (in) s = in + strlen("zoneinfo/");
    if (g_str_has_prefix(s, "posix/") || g_str_has_prefix(s, "right/")) s += 6;
    if (!g_ascii_isalpha(*s)) return NULL;
    gboolean digits = FALSE;
    for (const char *c = s; *c; c++) {
        if (!g_ascii_isalnum(*c) && !strchr("/_+-", *c)) return NULL;
        digits |= g_ascii_isdigit(*c);
    }
    return digits && !strchr(s, '/') && !g_strv_contains(like_rules, s) ? NULL : s;
}

static char *current_zone(void) {
    const char *tz = g_getenv("TZ"), *name = tz ? zone_name(tz) : NULL;
    if (tz && !*tz) return g_strdup("UTC");
    if (name) return g_strdup(name);
    if (zone) return g_strdup(zone);
    char *link = g_file_read_link("/etc/localtime", NULL), *text = NULL, *found = NULL;
    if (link && strstr(link, "zoneinfo/") && zone_name(link)) found = g_strdup(zone_name(link));
    if (!found && g_file_get_contents("/etc/timezone", &text, NULL, NULL) && zone_name(g_strstrip(text))) found = g_strdup(zone_name(text));
    g_free(link);
    g_free(text);
    return found ? found : g_strdup("");
}

static gboolean on_alarm(int fd, GIOCondition why, gpointer data);

/* Wakes the host when the offset changes next, as when summer time ends, and at once when somebody sets the clock. */
static void set_alarm(GTimeZone *z, gint64 now, gint32 offset) {
    gint64 day = 86400, from = now, to = now;
    int days = 0;
    while (days < 400 && g_time_zone_get_offset(z, g_time_zone_find_interval(z, G_TIME_TYPE_UNIVERSAL, to)) == offset) { from = to; to += day; days++; }
    while (days < 400 && to - from > 1) {
        gint64 mid = from + (to - from) / 2;
        if (g_time_zone_get_offset(z, g_time_zone_find_interval(z, G_TIME_TYPE_UNIVERSAL, mid)) == offset) from = mid; else to = mid;
    }
    if (alarm_fd < 0) {
        alarm_fd = timerfd_create(CLOCK_REALTIME, TFD_NONBLOCK | TFD_CLOEXEC);
        if (alarm_fd < 0) return;
        alarm_source = g_unix_fd_add(alarm_fd, G_IO_IN, on_alarm, NULL);
    }
    struct itimerspec at = {.it_value = {.tv_sec = to}};
    timerfd_settime(alarm_fd, TFD_TIMER_ABSTIME | TFD_TIMER_CANCEL_ON_SET, &at, NULL);
}

/* The clock of a process whose TZ is a rule goes by that, though there is no name to tell. */
static GTimeZone *rule_zone(void) {
    const char *tz = g_getenv("TZ");
    if (!tz || !*tz || strchr(tz, '/') || zone_name(tz)) return NULL;
    GTimeZone *z = g_time_zone_new_identifier(tz);
    if (z) return z;
    /* GLib does not read all of them. */
    time_t now = time(NULL);
    struct tm t;
    return localtime_r(&now, &t) ? g_time_zone_new_offset((gint32)t.tm_gmtoff) : NULL;
}

static void tell_clock(void) {
    char *name = current_zone(), s[64];
    GTimeZone *z = rule_zone();
    if (!z && *name) z = g_time_zone_new_identifier(name);
    if (!z) z = g_time_zone_new_local();
    gint64 now = g_get_real_time();
    gint32 offset = g_time_zone_get_offset(z, g_time_zone_find_interval(z, G_TIME_TYPE_UNIVERSAL, now / G_USEC_PER_SEC));
    fact("time_zone", name);
    g_snprintf(s, sizeof s, "%" G_GINT64_FORMAT " %d", now / 1000, offset / 60);
    fact("clock", s);
    set_alarm(z, now / G_USEC_PER_SEC, offset);
    g_time_zone_unref(z);
    g_free(name);
}

static gboolean on_alarm(int fd, GIOCondition why, gpointer data) {
    (void)why, (void)data;
    guint64 times;
    /* It fails with ECANCELED if the clock was set. */
    if (read(fd, &times, sizeof times) < 0 && errno == EAGAIN) return G_SOURCE_CONTINUE;
    tell_clock();
    tell();
    return G_SOURCE_CONTINUE;
}

/* ---- the computer ---- */

static void on_sleep(GDBusConnection *c, const char *from, const char *path, const char *iface, const char *signal, GVariant *args, gpointer data) {
    (void)c, (void)from, (void)path, (void)iface, (void)signal, (void)data;
    gboolean falls = TRUE;
    if (g_variant_is_of_type(args, G_VARIANT_TYPE("(b)"))) g_variant_get(args, "(b)", &falls);
    if (falls) return;
    /* The host's own clock stood still meanwhile. */
    add_news("woke", "1");
    tell_clock();
    tell();
}

static void on_zone(GDBusConnection *c, const char *from, const char *path, const char *iface, const char *signal, GVariant *args, gpointer data) {
    (void)c, (void)from, (void)path, (void)iface, (void)signal, (void)data;
    if (!g_variant_is_of_type(args, G_VARIANT_TYPE("(sa{sv}as)"))) return;
    GVariant *changed = g_variant_get_child_value(args, 1);
    const char *name = NULL;
    if (g_variant_lookup(changed, "Timezone", "&s", &name) && zone_name(name)) {
        g_free(zone);
        zone = g_strdup(zone_name(name));
        tell_clock();
        tell();
    }
    g_variant_unref(changed);
}

static void on_machine(GObject *o, GAsyncResult *r, gpointer data) {
    (void)o, (void)data;
    GDBusConnection *c = g_bus_get_finish(r, NULL);
    if (!c || !bn_window || machine) { g_clear_object(&c); return; }
    machine = c;
    /* The app does not end because this bus does. */
    if (machine != session) g_dbus_connection_set_exit_on_close(machine, FALSE);
    listen_to(machine, "org.freedesktop.login1", "/org/freedesktop/login1", "org.freedesktop.login1.Manager", "PrepareForSleep", NULL, on_sleep);
    listen_to(machine, "org.freedesktop.timedate1", "/org/freedesktop/timedate1", "org.freedesktop.DBus.Properties", "PropertiesChanged", "org.freedesktop.timedate1", on_zone);
}

static void tell_version(void) {
    struct utsname u;
    if (uname(&u) == 0) fact("version", u.release);
}

/* ---- a screen reader ---- */

static void on_reader(GDBusConnection *c, const char *from, const char *path, const char *iface, const char *signal, GVariant *args, gpointer data) {
    (void)c, (void)from, (void)path, (void)iface, (void)signal, (void)data;
    if (!g_variant_is_of_type(args, G_VARIANT_TYPE("(sa{sv}as)"))) return;
    GVariant *changed = g_variant_get_child_value(args, 1);
    gboolean on;
    if (g_variant_lookup(changed, "ScreenReaderEnabled", "b", &on)) { fact_if("screen_reader", on); tell(); }
    g_variant_unref(changed);
}

static void on_reader_read(GObject *o, GAsyncResult *r, gpointer data) {
    (void)data;
    GVariant *v = g_dbus_connection_call_finish(G_DBUS_CONNECTION(o), r, NULL);
    if (!v) return;
    GVariant *box = g_variant_get_child_value(v, 0), *value = unboxed(box);
    if (going && g_variant_is_of_type(value, G_VARIANT_TYPE_BOOLEAN)) { fact_if("screen_reader", g_variant_get_boolean(value)); tell(); }
    g_variant_unref(value);
    g_variant_unref(box);
    g_variant_unref(v);
}

/* ---- whether anybody sees the window ---- */

static gboolean ending; /* the session may end: a good moment to save, whatever the window shows */

/* On Wayland a window that nobody sees gets no more frames. If one was on its way by then GTK before 4.18 waits for it
 * without end, and keeps to itself what the desktop says next, such as that the window is suspended. So one that has
 * painted, and that the user is not in, is asked for another frame some seconds later. If none comes it is hidden. */
enum { REST_MS = 4000, FRAME_MS = 1000, MISSED = 2 };
static GdkFrameClock *beat; /* the window's, on Wayland */
static gint64 painted, asked_at; /* when it painted last, and which frame it was at when it was asked */
static guint beat_timer;
static int missed;
static gboolean stands;

static gboolean on_beat(gpointer data);

static gboolean ask_beat(gpointer data) {
    (void)data;
    gint64 rested = (g_get_monotonic_time() - painted) / 1000;
    beat_timer = 0;
    if (gtk_window_is_active(GTK_WINDOW(bn_window)) || !gtk_widget_get_mapped(bn_window)) return G_SOURCE_REMOVE;
    if (rested < REST_MS) { beat_timer = g_timeout_add((guint)(REST_MS - rested + 1), ask_beat, NULL); return G_SOURCE_REMOVE; }
    missed = 0;
    asked_at = gdk_frame_clock_get_frame_counter(beat);
    gdk_frame_clock_request_phase(beat, GDK_FRAME_CLOCK_PHASE_UPDATE);
    beat_timer = g_timeout_add(FRAME_MS, on_beat, NULL);
    return G_SOURCE_REMOVE;
}

/* It has more than one chance, as a program that was busy finds this due together with the frame. */
static gboolean on_beat(gpointer data) {
    (void)data;
    if (gdk_frame_clock_get_frame_counter(beat) == asked_at && ++missed < MISSED) return G_SOURCE_CONTINUE;
    beat_timer = 0;
    stands = missed == MISSED;
    if (stands) bn_life_changed();
    return G_SOURCE_REMOVE;
}

static void on_painted(GdkFrameClock *c, gpointer data) {
    (void)c, (void)data;
    painted = g_get_monotonic_time();
    if (!beat_timer && !gtk_window_is_active(GTK_WINDOW(bn_window))) beat_timer = g_timeout_add(REST_MS, ask_beat, NULL);
}

static void on_frame_begins(GdkFrameClock *c, gpointer data) {
    (void)c, (void)data;
    if (!stands) return;
    stands = FALSE;
    bn_life_changed();
}

static void watch_beat(void) {
    stands = FALSE;
    if (strcmp(G_OBJECT_TYPE_NAME(gtk_widget_get_display(bn_window)), "GdkWaylandDisplay") != 0) return;
    beat = g_object_ref(gtk_widget_get_frame_clock(bn_window));
    g_signal_connect(beat, "before-paint", G_CALLBACK(on_frame_begins), NULL);
    g_signal_connect(beat, "paint", G_CALLBACK(on_painted), NULL);
}

static void leave_beat(void) {
    if (beat_timer) g_source_remove(beat_timer);
    beat_timer = 0;
    if (!beat) return;
    g_signal_handlers_disconnect_by_func(beat, on_frame_begins, NULL);
    g_signal_handlers_disconnect_by_func(beat, on_painted, NULL);
    g_clear_object(&beat);
}

static gboolean is_hidden(void) {
    if (!gtk_widget_get_visible(bn_window)) return bn_is_shown() || bn_starts_hidden();
    if (stands) return TRUE;
    GdkSurface *s = gtk_native_get_surface(GTK_NATIVE(bn_window));
    /* The second is for one that lies behind others or in another workspace, where the desktop says so. */
    return GDK_IS_TOPLEVEL(s) && gdk_toplevel_get_state(GDK_TOPLEVEL(s)) & (GDK_TOPLEVEL_STATE_MINIMIZED | GDK_TOPLEVEL_STATE_SUSPENDED);
}

/* Gives back what is only kept to be quicker. */
static void save_memory(void) {
    bn_forget_pictures();
    bn_pango_reset();
#ifdef __GLIBC__
    malloc_trim(0);
#endif
}

void bn_life_changed(void) {
    if (!bn_window || !known) return;
    gboolean away = ending || is_hidden(), was = g_strcmp0(g_hash_table_lookup(known, "background"), "1") == 0;
    fact_if("background", away);
    tell();
    if (away && !was) save_memory();
}

void bn_session_ends(gboolean on) { ending = on; bn_life_changed(); }

/* ---- finger or mouse ---- */

static gboolean on_hand(GtkEventControllerLegacy *c, GdkEvent *e, gpointer data) {
    (void)c, (void)data;
    GdkEventType t = gdk_event_get_event_type(e);
    /* As long as nobody touched the screen it goes without saying that it is a mouse. */
    if (t == GDK_TOUCH_BEGIN) fact("last_input", "touch");
    else if ((t == GDK_BUTTON_PRESS || t == GDK_SCROLL) && !gdk_event_get_pointer_emulated(e) && g_hash_table_contains(known, "last_input")) fact("last_input", "pointer");
    tell();
    return FALSE;
}

/* ---- begin and end ---- */

static void on_session(GObject *o, GAsyncResult *r, gpointer data) {
    (void)o, (void)data;
    GDBusConnection *c = g_bus_get_finish(r, NULL);
    if (!c) { portal_answered = TRUE; return; }
    if (!bn_window || session) { g_object_unref(c); return; }
    session = c;
    static const char *portal = "org.freedesktop.portal.Desktop", *path = "/org/freedesktop/portal/desktop", *settings = "org.freedesktop.portal.Settings";
    static const char *const spaces[] = {APPEARANCE, "org.gnome.desktop.interface", "org.gnome.desktop.a11y.interface", NULL};
    listen_to(session, portal, path, settings, "SettingChanged", NULL, on_setting);
    g_dbus_connection_call(session, portal, path, settings, "ReadAll", g_variant_new("(^as)", spaces), G_VARIANT_TYPE("(a{sa{sv}})"), G_DBUS_CALL_FLAGS_NONE, -1, going, on_settings, NULL);
    listen_to(session, "org.a11y.Bus", "/org/a11y/bus", "org.freedesktop.DBus.Properties", "PropertiesChanged", "org.a11y.Status", on_reader);
    g_dbus_connection_call(session, "org.a11y.Bus", "/org/a11y/bus", "org.freedesktop.DBus.Properties", "Get", g_variant_new("(ss)", "org.a11y.Status", "ScreenReaderEnabled"), G_VARIANT_TYPE("(v)"), G_DBUS_CALL_FLAGS_NONE, -1, going, on_reader_read, NULL);
    bn_session_open(session);
}

static gboolean on_late(gpointer late) { *(gboolean *)late = TRUE; return G_SOURCE_REMOVE; }

void bn_facts_open(void) {
    static const char *const looks[] = {"notify::" DARK_SETTING, "notify::gtk-theme-name"};
    GtkSettings *s = gtk_settings_get_default();
    known = g_hash_table_new_full(g_str_hash, g_str_equal, NULL, g_free);
    /* What an app goes by until it hears otherwise. */
    g_hash_table_insert(known, (gpointer)"screen_reader", g_strdup("0"));
    session_ears = g_array_new(FALSE, FALSE, sizeof(guint));
    machine_ears = g_array_new(FALSE, FALSE, sizeof(guint));
    going = g_cancellable_new();
    portal_answered = ending = FALSE;
    g_object_get(s, DARK_SETTING, &own_dark, NULL);
    read_theme(s);
    for (size_t i = 0; i < G_N_ELEMENTS(looks); i++) g_signal_connect(s, looks[i], G_CALLBACK(on_look), NULL);
    GtkEventController *hand = gtk_event_controller_legacy_new();
    gtk_event_controller_set_propagation_phase(hand, GTK_PHASE_CAPTURE);
    g_signal_connect(hand, "event", G_CALLBACK(on_hand), NULL);
    gtk_widget_add_controller(bn_window, hand);
    fact("can", "stick hide announce language");
    char *languages = bn_languages();
    fact("languages", languages);
    g_free(languages);
    tell_formats();
    tell_customs();
    tell_version();
    tell_clock();
    watch_beat();
    bn_tell_text_scale();
    bn_life_changed();
    g_bus_get(G_BUS_TYPE_SESSION, going, on_session, NULL);
    g_bus_get(G_BUS_TYPE_SYSTEM, going, on_machine, NULL);
    /* The first picture is to have the desktop's colors, so a portal that is there may answer before it. One that has
     * to be started first comes too late for that. */
    gboolean late = FALSE;
    guint timer = g_timeout_add(100, on_late, &late);
    while (!portal_answered && !late) g_main_context_iteration(NULL, TRUE);
    if (!late) g_source_remove(timer);
    note_look();
    tell();
}

static void unlisten(GDBusConnection **bus, GArray **ears) {
    for (guint i = 0; *ears && i < (*ears)->len; i++) g_dbus_connection_signal_unsubscribe(*bus, g_array_index(*ears, guint, i));
    g_clear_pointer(ears, g_array_unref);
    g_clear_object(bus);
}

void bn_facts_close(void) {
    GtkSettings *s = gtk_settings_get_default();
    g_signal_handlers_disconnect_by_func(s, on_look, NULL);
    g_cancellable_cancel(going);
    g_clear_object(&going);
    bn_session_close();
    leave_beat();
    unlisten(&session, &session_ears);
    unlisten(&machine, &machine_ears);
    if (alarm_source) g_source_remove(alarm_source);
    if (alarm_fd >= 0) close(alarm_fd);
    alarm_source = 0;
    alarm_fd = -1;
    /* The next window finds GTK's settings as this one did. */
    forced = 0;
    portal_dark = -1;
    contrasts = plain_contrasts = less_motion = FALSE;
    apply_look();
    g_clear_pointer(&hours, g_free);
    g_clear_pointer(&zone, g_free);
    g_clear_pointer(&known, g_hash_table_unref);
    if (news) g_string_truncate(news, 0);
}
