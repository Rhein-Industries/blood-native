/* Checks what the GTK host tells of its surroundings, and how it takes the end of the session, on a bus of its own with
 * stand-ins for the desktop's services. Every part is a run of its own:
 *   settings  what the user set, at the start and when it changes: colors, languages, customs, clock, sizes of texts
 *   gnome     the end of the session as GNOME's session manager has it
 *   portal    the same as the desktop portal has it
 *   term      SIGTERM once, and twice
 *   unseen    on Wayland under GNOME's compositor: a window that is put away, which is only told as suspended there
 *   reader    shows views for checks/reader.py, which looks at them through AT-SPI
 * checks/host.sh builds this with the sanitizers and runs all of them. */
#define _GNU_SOURCE
#include "drive.h"
#include <locale.h>
#include <signal.h>
#include <sys/syscall.h>
#include <sys/timerfd.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define PORTAL "org.freedesktop.portal.Desktop"
#define PORTAL_AT "/org/freedesktop/portal/desktop"
#define MANAGER "org.gnome.SessionManager"
#define MANAGER_AT "/org/gnome/SessionManager"
#define CLIENT_AT "/org/gnome/SessionManager/Client7"
#define PROPERTIES "org.freedesktop.DBus.Properties"

/* ---- what the app hears ---- */

static GString *news;
static gboolean dark, contrast, still, rtl;

/* Works for so long and notes facts and what may end the app. Every wait is that of an app that is done with what it
 * heard. Returns what came. */
static const char *hear(double ms) {
    if (!news) news = g_string_new(NULL);
    g_string_truncate(news, 0);
    double from = bn_now();
    while (bn_now() - from < ms) {
        Got g = next(10);
        if (g.kind == BN_EV_FACTS) g_string_append_printf(news, "%s\x1f", g.text);
        if (g.kind == BN_EV_ENV) { dark = (g.mods & BN_ENV_DARK) != 0; contrast = (g.mods & BN_ENV_CONTRAST) != 0; still = (g.mods & BN_ENV_LESS_MOTION) != 0; rtl = (g.mods & BN_ENV_RTL) != 0; g_string_append(news, "env\x1f\x1f"); }
        if (g.kind == BN_EV_CLOSE) g_string_append_printf(news, "close\x1f%u %g\x1f", g.code, g.a);
        if (g.kind == BN_EV_LOCALE) g_string_append_printf(news, "locale\x1f%s\x1f", g.text);
        if (g.kind == BN_EV_REOPEN) g_string_append(news, "reopen\x1f\x1f");
        if (g.kind == BN_EV_CLOSE) break;
    }
    return news->str;
}
/* The last value of a fact in what came, or NULL. */
static const char *value(const char *name) {
    static char *found;
    g_clear_pointer(&found, g_free);
    char **all = g_strsplit(news->str, "\x1f", -1);
    for (guint i = 0; all[i] && all[i + 1]; i += 2) if (strcmp(all[i], name) == 0) { g_free(found); found = g_strdup(all[i + 1]); }
    g_strfreev(all);
    return found;
}
static void is(const char *name, const char *want, const char *what) {
    const char *got = value(name);
    if (g_strcmp0(got, want) != 0) fprintf(stderr, "      %s is \"%s\", not \"%s\"\n", name, got ? got : "(untold)", want ? want : "(untold)");
    check(g_strcmp0(got, want) == 0, what);
}

/* ---- the desktop ---- */

static GDBusConnection *desk; /* the connection of the stand-ins, not that of the host */
static GString *calls;        /* what they were asked */
static enum { AT_ONCE, LATER, NEVER } inhibits; /* when the manager answers an app that holds the end up; the last is an error */
static GDBusMethodInvocation *open_call;

static GVariant *settings_now(void) {
    return g_variant_new_parsed("({'org.freedesktop.appearance': {'color-scheme': <uint32 1>, 'accent-color': <(1.0, 0.5, 0.0)>, 'contrast': <uint32 0>},"
        " 'org.gnome.desktop.interface': {'clock-format': <'12h'>}},)");
}

static void on_call(GDBusConnection *c, const char *from, const char *path, const char *iface, const char *method, GVariant *args, GDBusMethodInvocation *call, gpointer data) {
    (void)c, (void)from, (void)path, (void)data;
    GVariant *answer = NULL;
    if (strcmp(method, "ReadAll") == 0) answer = settings_now();
    else {
        char *text = g_variant_print(args, FALSE);
        g_string_append_printf(calls, "%s%s;", method, text);
        g_free(text);
        if (strcmp(method, "RegisterClient") == 0) answer = g_variant_new("(o)", CLIENT_AT);
        else if (strcmp(method, "CreateMonitor") == 0) answer = g_variant_new("(o)", PORTAL_AT "/request/1");
        else if (strcmp(method, "Inhibit") == 0) answer = strcmp(iface, MANAGER) == 0 ? g_variant_new("(u)", 42) : g_variant_new("(o)", PORTAL_AT "/request/2");
    }
    if (inhibits && strcmp(method, "Inhibit") == 0) {
        g_variant_unref(g_variant_ref_sink(answer));
        if (inhibits == LATER) open_call = call; else g_dbus_method_invocation_return_error(call, G_DBUS_ERROR, G_DBUS_ERROR_ACCESS_DENIED, "no");
        return;
    }
    g_dbus_method_invocation_return_value(call, answer);
}

/* The only property there is: whether a screen reader runs. */
static GVariant *on_get(GDBusConnection *c, const char *from, const char *path, const char *iface, const char *property, GError **e, gpointer data) {
    (void)c, (void)from, (void)path, (void)iface, (void)property, (void)e, (void)data;
    return g_variant_new_boolean(TRUE);
}

static void object(const char *path, const char *xml) {
    static const GDBusInterfaceVTable table = {.method_call = on_call, .get_property = on_get};
    char *all = g_strdup_printf("<node>%s</node>", xml);
    GDBusNodeInfo *n = g_dbus_node_info_new_for_xml(all, NULL);
    g_assert(n);
    for (guint i = 0; n->interfaces[i]; i++) g_dbus_connection_register_object(desk, path, n->interfaces[i], &table, NULL, NULL, NULL);
    g_dbus_node_info_unref(n);
    g_free(all);
}
static void name(const char *what) { g_bus_own_name_on_connection(desk, what, G_BUS_NAME_OWNER_FLAGS_NONE, NULL, NULL, NULL, NULL); }

#define IN(t) "<arg type='" t "' direction='in'/>"
#define OUT(t) "<arg type='" t "' direction='out'/>"

/* A bus for the session, which also plays that of the system. */
static void set_up(gboolean manager, gboolean monitor) {
    GTestDBus *own = g_test_dbus_new(G_TEST_DBUS_NONE);
    char *x11 = g_strdup(g_getenv("DISPLAY")); /* which GLib takes away with the bus */
    calls = g_string_new(NULL);
    g_test_dbus_up(own);
    if (x11) g_setenv("DISPLAY", x11, TRUE);
    g_free(x11);
    g_setenv("DBUS_SYSTEM_BUS_ADDRESS", g_test_dbus_get_bus_address(own), TRUE);
    desk = g_dbus_connection_new_for_address_sync(g_test_dbus_get_bus_address(own), G_DBUS_CONNECTION_FLAGS_AUTHENTICATION_CLIENT | G_DBUS_CONNECTION_FLAGS_MESSAGE_BUS_CONNECTION, NULL, NULL, NULL);
    g_assert(desk);
    object(PORTAL_AT, "<interface name='org.freedesktop.portal.Settings'><method name='ReadAll'>" IN("as") OUT("a{sa{sv}}") "</method></interface>");
    if (monitor) {
        object(PORTAL_AT, "<interface name='org.freedesktop.portal.Inhibit'><method name='CreateMonitor'>" IN("s") IN("a{sv}") OUT("o") "</method>"
            "<method name='Inhibit'>" IN("s") IN("u") IN("a{sv}") OUT("o") "</method><method name='QueryEndResponse'>" IN("o") "</method></interface>");
        object(PORTAL_AT "/request/2", "<interface name='org.freedesktop.portal.Request'><method name='Close'/></interface>");
    }
    object("/org/a11y/bus", "<interface name='org.a11y.Status'><property name='ScreenReaderEnabled' type='b' access='read'/></interface>");
    /* The other half of that service, which GTK would look for, is not here. */
    g_setenv("GTK_A11Y", "none", TRUE);
    if (manager) {
        object(MANAGER_AT, "<interface name='" MANAGER "'><method name='RegisterClient'>" IN("s") IN("s") OUT("o") "</method><method name='UnregisterClient'>" IN("o") "</method>"
            "<method name='Inhibit'>" IN("s") IN("u") IN("s") IN("u") OUT("u") "</method><method name='Uninhibit'>" IN("u") "</method></interface>");
        object(CLIENT_AT, "<interface name='" MANAGER ".ClientPrivate'><method name='EndSessionResponse'>" IN("b") IN("s") "</method></interface>");
        name(MANAGER);
    }
    name(PORTAL);
    name("org.a11y.Bus");
    name("org.freedesktop.login1");
    name("org.freedesktop.timedate1");
    for (int i = 0; i < 50; i++) { g_main_context_iteration(NULL, FALSE); g_usleep(2000); }
}

static void emit(const char *path, const char *iface, const char *signal, const char *args) {
    GVariant *v = args ? g_variant_new_parsed(args) : NULL;
    g_dbus_connection_emit_signal(desk, NULL, path, iface, signal, v, NULL);
}
static void setting(const char *space, const char *key, const char *to) {
    char *args = g_strdup_printf("('%s', '%s', <%s>)", space, key, to);
    emit(PORTAL_AT, "org.freedesktop.portal.Settings", "SettingChanged", args);
    g_free(args);
    hear(150);
}

static gboolean open_it(void) {
    if (!bn_open((const uint8_t *)"Around", 6, 500, 400)) { fprintf(stderr, "no display\n"); return FALSE; }
    return TRUE;
}
/* What GTK's own widgets look like, which newer ones have two settings for. */
static gboolean gtk_is_dark(void) {
    GtkSettings *s = gtk_settings_get_default();
    gboolean is;
    g_object_get(s, "gtk-application-prefer-dark-theme", &is, NULL);
    GParamSpec *p = g_object_class_find_property(G_OBJECT_GET_CLASS(s), "gtk-interface-color-scheme");
    if (p) {
        int now;
        g_object_get(s, "gtk-interface-color-scheme", &now, NULL);
        GEnumValue *is_now = g_enum_get_value(G_PARAM_SPEC_ENUM(p)->enum_class, now);
        gboolean too = is_now && strcmp(is_now->value_nick, "dark") == 0;
        if (too != is) check(FALSE, "both settings of GTK agree on light and dark");
        return too;
    }
    return is;
}

/* The clock of this computer is not ours to set. So the alarm for its next change goes off soon when a check wants
 * that, and the time it was set to can be looked at. */
static gint64 alarm_at;
static gboolean alarm_now;
int timerfd_settime(int fd, int flags, const struct itimerspec *to, struct itimerspec *old) {
    struct itimerspec at = *to;
    alarm_at = to->it_value.tv_sec;
    if (alarm_now) at.it_value.tv_sec = time(NULL) + 2;
    alarm_now = FALSE;
    return (int)syscall(SYS_timerfd_settime, fd, flags, &at, old);
}
static void in_zone(const char *tz) {
    g_setenv("TZ", tz, TRUE);
    tzset();
    emit("/org/freedesktop/login1", "org.freedesktop.login1.Manager", "PrepareForSleep", "(false,)");
    hear(150);
}
/* How many minutes the clock that was told is ahead. */
static int ahead_of(void) { int n = -9999; if (value("clock")) sscanf(value("clock"), "%*lf %d", &n); return n; }

/* ---- settings ---- */

/* German dates, British measures, and texts in English, then German. */
static void customs(void) {
    static const char *const all[] = {"de_DE", "en_GB", "en_US"};
    char *home = g_dir_make_tmp("bn-locale-XXXXXX", NULL);
    for (size_t i = 0; i < G_N_ELEMENTS(all); i++) {
        char *to = g_strdup_printf("%s/%s.UTF-8", home, all[i]);
        const char *command[] = {"localedef", "-i", all[i], "-f", "UTF-8", to, NULL};
        g_spawn_sync(NULL, (char **)command, NULL, G_SPAWN_SEARCH_PATH | G_SPAWN_STDOUT_TO_DEV_NULL | G_SPAWN_STDERR_TO_DEV_NULL, NULL, NULL, NULL, NULL, NULL, NULL);
        g_free(to);
    }
    g_setenv("LOCPATH", home, TRUE);
    g_unsetenv("LC_ALL");
    g_setenv("LANG", "en_US.UTF-8", TRUE);
    g_setenv("LANGUAGE", "en_US:de", TRUE);
    g_setenv("LC_TIME", "de_DE.UTF-8", TRUE);
    g_setenv("LC_MEASUREMENT", "en_GB.UTF-8", TRUE);
    g_free(home);
}

static void drop_folder(const char *path) {
    const char *command[] = {"rm", "-rf", path, NULL};
    if (g_str_has_prefix(path, g_get_tmp_dir())) g_spawn_sync(NULL, (char **)command, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, NULL, NULL, NULL);
}

static double height_of(uint32_t kind, float size) {
    double got[3];
    begin();
    guint from = out->len;
    if (kind == BN_KIND_TEXT) {
        u8(0); u32(0); u8(0); u8(0); u32(1); str("Text"); str("");
    } else { u8(0); u8(0); u8(0); u8(0); u32(0); u32(0); }
    u32(0xff); f32(size); u16(0); u8(0); f32(0); f32(0); u8(0); u8(0); u32(0); str("");
    if (kind == BN_KIND_INPUT) { str(""); str("Text"); }
    bn_measure(kind, out->data + from, out->len - from, -1, -1, 1000, got, 3);
    return got[1];
}

/* How high GTK's own widget in a view wants to be. */
static int inner_height(uint64_t id) {
    BnView *v = bn_find(id);
    int least, wants;
    gtk_widget_measure(v->edit ? v->edit : v->inner, GTK_ORIENTATION_VERTICAL, -1, &least, &wants, NULL, NULL);
    return wants;
}

/* What `packages/texts --live` writes while the app runs. */
static void save_texts(const char *path, const char *to) {
    char *next = g_strconcat(path, ".new", NULL);
    g_file_set_contents(next, to, -1, NULL);
    g_rename(next, path);
    g_free(next);
}

/* The app is in a language of its own, whatever the user's is. */
static void language(void) {
    begin(); tell(BN_OP_LANGUAGE); u8(1); str("fa"); end();
    hear(150);
    check(gtk_widget_get_default_direction() == GTK_TEXT_DIR_RTL && value("env") && !rtl, "GTK turns to the side of the app's language, and the app hears of the desktop's");
    begin(); tell(BN_OP_LANGUAGE); u8(1); str("fa"); end();
    hear(150);
    check(!*news->str, "the same once more changes nothing");
    begin(); tell(BN_OP_LANGUAGE); u8(0); str("zh-Hant-HK"); end();
    hear(150);
    check(gtk_widget_get_default_direction() == GTK_TEXT_DIR_LTR && strcmp(pango_language_to_string(bn_language()), "zh-hk") == 0, "letters are those of the place, as fonts know them");
    begin(); tell(BN_OP_LANGUAGE); u8(0); str(""); end();
    hear(150);
    check(bn_language() == pango_language_get_default() && gtk_widget_get_default_direction() == GTK_TEXT_DIR_LTR, "and then those of the desktop again");
}

static int settings(void) {
    customs();
    char *folder = g_dir_make_tmp("bn-texts-XXXXXX", NULL), *texts = g_build_filename(folder, "texts.json", NULL);
    save_texts(texts, "{\"de\":{\"a\":\"one\"}}");
    g_setenv("BLOOD_NATIVE_TEXTS", texts, TRUE);
    g_setenv("TZ", ":Asia/Kolkata", TRUE);
    set_up(FALSE, FALSE);
    if (!open_it()) return 2;
    check(gtk_is_dark(), "GTK is dark before the first picture if the desktop is");
    Got first = {0};
    g_string_truncate(news = g_string_new(NULL), 0);
    while ((first = next(100)).kind != BN_EV_ENV && first.kind) if (first.kind == BN_EV_FACTS) g_string_append_printf(news, "%s\x1f", first.text);
    check(first.kind == BN_EV_ENV && first.mods & BN_ENV_DARK, "and the first the app hears of the window says so");
    is("accent", "ff8000ff", "with the color that stands out");
    is("languages", "en-US,en,de", "the languages come in the user's order");
    is("formats", "de-DE", "dates and numbers are those of LC_TIME");
    is("separators", ".,", "but for the marks, where LC_NUMERIC has others");
    is("hours", "12", "the clock is as the desktop has it");
    is("first_weekday", "mon", "a week begins where LC_TIME has it");
    is("short_date", "dd.MM.y", "and dates are written that way");
    is("units", "uk", "units are those of LC_MEASUREMENT");
    is("temperature", "celsius", "and so is the temperature");
    is("time_zone", "Asia/Kolkata", "the time zone is that of TZ");
    double unix_ms = 0;
    int ahead = 0;
    check(value("clock") && sscanf(value("clock"), "%lf %d", &unix_ms, &ahead) == 2 && ahead == 330 && fabs(unix_ms - (double)g_get_real_time() / 1000) < 60000, "the clock comes with how far it is ahead");
    is("text_scale", "1", "texts have the size they are given");
    is("background", "0", "a window that is about to open is not in the background");
    is("can", "stick hide announce language", "and what the platform can do is told");
    check(value("version") && g_ascii_isdigit(*value("version")), "with its version");
    begin(); create(1, 0, 0, BN_KIND_VIEW, 0); end();
    hear(300);
    is("texts", "{\"de\":{\"a\":\"one\"}}", "the texts that the author of the app has at hand come with it");
    if (!value("screen_reader")) hear(1000);
    is("screen_reader", "1", "a screen reader that runs is told");

    setting("org.freedesktop.appearance", "accent-color", "(2.0, 0.0, 0.0)");
    is("accent", "", "a color that is none is taken back");
    setting("org.freedesktop.appearance", "contrast", "uint32 1");
    check(contrast && value("env"), "more contrast is told");
    setting("org.gnome.desktop.a11y.interface", "high-contrast", "true");
    setting("org.freedesktop.appearance", "contrast", "uint32 0");
    check(contrast && !value("env"), "whichever setting it comes from");
    setting("org.gnome.desktop.a11y.interface", "high-contrast", "false");
    check(!contrast, "until none has it");
    setting("org.freedesktop.appearance", "reduced-motion", "uint32 1");
    check(still, "less motion is told");
    setting("org.gnome.desktop.interface", "clock-format", "'24h'");
    is("hours", "24", "another clock is told");
    setting("org.gnome.desktop.interface", "clock-format", "'24h'");
    check(!*news->str, "once");

    save_texts(texts, "{\"de\":{\"a\":\"two\"}}");
    hear(400);
    is("texts", "{\"de\":{\"a\":\"two\"}}", "those that were changed come again");
    save_texts(texts, "broken \xff");
    hear(400);
    is("texts", NULL, "but not what is no text");
    drop_folder(folder);
    g_free(texts);
    g_free(folder);
    language();

    begin(); tell(BN_OP_APPEARANCE); u8(1); end();
    hear(150);
    check(!gtk_is_dark() && !value("env"), "an app that wants light has GTK draw so and hears nothing of it");
    setting("org.freedesktop.appearance", "color-scheme", "uint32 2");
    check(!dark && !gtk_is_dark(), "it still hears when the desktop turns light");
    begin(); tell(BN_OP_APPEARANCE); u8(2); end();
    hear(150);
    check(!dark && gtk_is_dark(), "dark goes the same way");
    begin(); tell(BN_OP_APPEARANCE); u8(0); end();
    hear(150);
    check(!gtk_is_dark(), "and then it is the desktop's again");
    g_object_set(gtk_settings_get_default(), "gtk-theme-name", "Other-dark", NULL);
    hear(150);
    check(dark, "a theme that is dark by its name counts");
    begin(); tell(BN_OP_APPEARANCE); u8(1); end();
    hear(150);
    char *theme;
    g_object_get(gtk_settings_get_default(), "gtk-theme-name", &theme, NULL);
    check(dark && !strstr(theme, "dark"), "and makes way for an app that wants light");
    g_free(theme);
    begin(); tell(BN_OP_APPEARANCE); u8(0); end();
    g_object_set(gtk_settings_get_default(), "gtk-theme-name", "Default", NULL);
    hear(150);
    setting("org.freedesktop.appearance", "color-scheme", "uint32 0");
    g_object_set(gtk_settings_get_default(), "gtk-application-prefer-dark-theme", TRUE, NULL);
    hear(150);
    check(dark, "GTK's own setting counts where the desktop has none");
    setting("org.freedesktop.appearance", "color-scheme", "uint32 2");
    check(!dark, "and gives way to it");
    g_object_set(gtk_settings_get_default(), "gtk-application-prefer-dark-theme", FALSE, NULL);
    hear(150);

    begin();
    create(2, 1, 0, BN_KIND_INPUT, 0); field(2, FALSE, "Text");
    create(3, 1, 2, BN_KIND_TEXT, 0); letters(3, 0, TRUE, "Text");
    end();
    hear(200);
    double plain = height_of(BN_KIND_TEXT, 0), sized = height_of(BN_KIND_TEXT, 20), field_plain = height_of(BN_KIND_INPUT, 0);
    int edit = inner_height(2), label = inner_height(3);
    g_object_set(gtk_settings_get_default(), "gtk-xft-dpi", 96 * 1024 * 3 / 2, NULL);
    hear(200);
    is("text_scale", "1.5", "larger texts are told");
    check(value("env") != NULL, "and that all have to be measured anew");
    if (height_of(BN_KIND_TEXT, 0) != plain || inner_height(2) != edit) fprintf(stderr, "      %g then %g, a field %d then %d\n", plain, height_of(BN_KIND_TEXT, 0), edit, inner_height(2));
    check(height_of(BN_KIND_TEXT, 0) == plain && height_of(BN_KIND_TEXT, 20) == sized && height_of(BN_KIND_INPUT, 0) == field_plain, "the core makes them larger, so what it asks for is measured as it is");
    check(inner_height(2) == edit && inner_height(3) == label, "and GTK's own fields and labels are drawn that way");
    g_object_set(gtk_settings_get_default(), "gtk-xft-dpi", 96 * 1024, NULL);
    hear(200);

    emit("/org/freedesktop/login1", "org.freedesktop.login1.Manager", "PrepareForSleep", "(true,)");
    hear(150);
    check(!*news->str, "that the computer falls asleep is no news");
    emit("/org/freedesktop/login1", "org.freedesktop.login1.Manager", "PrepareForSleep", "(false,)");
    hear(150);
    check(value("woke") && value("clock"), "that it woke is, with the time by then");
    in_zone("<+08>-8");
    check(ahead_of() == 480, "a rule instead of a zone has its own time");
    in_zone("NPT-5:45");
    check(ahead_of() == 345, "also with minutes");
    in_zone("EST5EDT");
    is("time_zone", "EST5EDT", "a zone may be called like a rule");
    in_zone("Europe/Berlin");
    gboolean summer = ahead_of() == 120;
    GDateTime *change = g_date_time_new_from_unix_utc(alarm_at);
    check((summer || ahead_of() == 60) && alarm_at > time(NULL) && g_date_time_get_hour(change) == 1 && g_date_time_get_day_of_week(change) == 7 && g_date_time_get_month(change) == (summer ? 10 : 3), "the host waits for the hour in which the clock changes next");
    g_date_time_unref(change);
    alarm_now = TRUE;
    in_zone("Asia/Tokyo");
    g_setenv("TZ", "Asia/Kolkata", TRUE);
    hear(2300);
    check(ahead_of() == 330 && !value("woke"), "and tells the time when it comes");
    g_unsetenv("TZ");
    tzset();
    emit("/org/freedesktop/timedate1", PROPERTIES, "PropertiesChanged", "('org.freedesktop.timedate1', {'Timezone': <'America/St_Johns'>}, @as [])");
    hear(150);
    is("time_zone", "America/St_Johns", "a user who travels is followed");
    check(value("clock") && (strstr(value("clock"), " -210") || strstr(value("clock"), " -150")), "with the time there");
    emit("/org/a11y/bus", PROPERTIES, "PropertiesChanged", "('org.a11y.Status', {'ScreenReaderEnabled': <false>}, @as [])");
    hear(150);
    is("screen_reader", "0", "a screen reader that ends is told");

    char *picture = g_strdup("data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR42mP8z8DwHwAFBQIAX8jx0gAAAABJRU5ErkJggg==");
    GdkTexture *kept = bn_texture(picture);
    gpointer there = kept;
    g_object_add_weak_pointer(G_OBJECT(kept), &there);
    g_object_unref(kept);
    check(there != NULL, "a picture is kept for the next time");
    begin(); tell(BN_OP_SHOW); u8(0); end();
    hear(200);
    is("background", "1", "a window that is put away is in the background");
    check(!there, "where only what is in use is kept");
    begin(); tell(BN_OP_SHOW); u8(1); end();
    hear(300);
    is("background", "0", "and comes back");
    check(gtk_widget_get_mapped(bn_window), "on the screen");
    bn_reopen();
    hear(50);
    check(value("reopen") != NULL, "an app that is started again hears it");
    g_free(picture);
    bn_close();
    begin(); tell(BN_OP_APPEARANCE); u8(2); tell(BN_OP_SHOW); u8(0);
    GByteArray *early = g_byte_array_sized_new(out->len);
    ended(); u8(BN_OP_END);
    g_byte_array_append(early, out->data, out->len);
    open_it();
    hear(100);
    bn_apply(early->data, early->len);
    check(!gtk_widget_get_visible(bn_window) && gtk_is_dark(), "an app can say with its first picture that it is dark and does not show");
    hear(100);
    is("background", "1", "which is in the background, then");
    g_byte_array_unref(early);
    bn_close();
    drop_folder(g_getenv("LOCPATH"));
    return 0;
}

/* ---- the end of the session ---- */

static void called(const char *want, const char *what) {
    for (int i = 0; i < 30 && !strstr(calls->str, want); i++) hear(10);
    gboolean ok = *want ? strstr(calls->str, want) != NULL : !calls->len;
    if (!ok) fprintf(stderr, "      asked \"%s\"\n      not   \"%s\"\n", calls->str, want);
    check(ok, what);
    g_string_truncate(calls, 0);
}
static void say(uint8_t what) { begin(); tell(BN_OP_ANSWER); u8(what); end(); }
static void client_says(const char *what) { emit(CLIENT_AT, MANAGER ".ClientPrivate", what, strcmp(what, "Stop") == 0 || strcmp(what, "CancelEndSession") == 0 ? NULL : "(uint32 0,)"); }

static int gnome(void) {
    set_up(TRUE, TRUE);
    g_setenv("DESKTOP_AUTOSTART_ID", "start-7", TRUE);
    if (!open_it()) return 2;
    begin(); create(1, 0, 0, BN_KIND_VIEW, 0); end();
    hear(200);
    called("', 'start-7')", "the app joins the session");
    check(!g_getenv("DESKTOP_AUTOSTART_ID"), "and keeps its place there to itself");

    client_says("QueryEndSession");
    hear(1000);
    is("close", "2 1", "the app is asked before the session ends");
    is("background", "1", "having heard that it is in the background, where it saves");
    check(!strstr(calls->str, "Response"), "nobody hears an answer before the app does");
    called("EndSessionResponse(true, '')", "one that says nothing has nothing against it");
    client_says("CancelEndSession");
    hear(150);
    is("background", "0", "the user may still change their mind");

    client_says("QueryEndSession");
    hear(1000);
    say(BN_WAIT);
    called("'Finishing before it quits', 1);EndSessionResponse(true, '')", "an app that asks its user holds the end up, and answers in time");
    hear(200);
    check(!strstr(calls->str, "Uninhibit"), "it does so until it has an answer");
    client_says("QueryEndSession");
    hear(1000);
    is("close", "2 1", "asked again it hears that again");
    say(BN_STAY);
    called("EndSessionResponse(true, '')", "it says no");
    hear(100);
    check(!strstr(calls->str, "Uninhibit"), "which holds as long as the question stands");
    client_says("CancelEndSession");
    called("Uninhibit(42,)", "and ends with it");
    say(BN_STAY);
    client_says("QueryEndSession");
    hear(1000);
    say(BN_WAIT);
    hear(100);
    g_string_truncate(calls, 0);
    client_says("QueryEndSession");
    hear(1000);
    called("Uninhibit(42,)", "an app that has saved by the next time lets go");

    inhibits = LATER;
    client_says("QueryEndSession");
    hear(1000);
    say(BN_WAIT);
    called("Inhibit(", "a manager may take its time");
    client_says("CancelEndSession");
    hear(150);
    check(!strstr(calls->str, "Uninhibit"), "what is not there yet cannot be let go");
    g_dbus_method_invocation_return_value(open_call, g_variant_new("(u)", 43));
    called("Uninhibit(43,)", "but is as soon as it is");
    inhibits = NEVER;
    client_says("QueryEndSession");
    hear(1000);
    int before = complaints;
    say(BN_WAIT);
    called("EndSessionResponse(false, 'Finishing before it quits')", "a manager that holds nothing up is told no");
    complaints = before;
    client_says("CancelEndSession");
    hear(100);
    inhibits = AT_ONCE;
    g_string_truncate(calls, 0);
    guint asked = 0;
    for (int i = 0; i < 300; i++) {
        client_says("QueryEndSession");
        hear(1000);
        asked += value("close") != NULL;
        say(i % 3 ? BN_WAIT : BN_STAY);
        client_says("CancelEndSession");
        hear(i < 299 ? 1 : 300);
    }
    guint held = 0, freed = 0;
    for (const char *c = calls->str; (c = strstr(c, "nhibit(")); c++) if (c[-1] == 'I') held++; else freed++;
    check(asked == 300 && held == freed && held > 0, "whoever changes their mind again and again leaves nothing behind");
    is("background", "0", "and nobody in the background");
    g_string_truncate(calls, 0);

    client_says("EndSession");
    hear(1000);
    is("close", "2 2", "at the end nobody is asked");
    hear(100);
    check(!strstr(calls->str, "Response"), "the session waits for what the app does then");
    bn_close();
    for (int i = 0; i < 50; i++) { g_main_context_iteration(NULL, FALSE); g_usleep(2000); }
    check(strstr(calls->str, "EndSessionResponse(true, '')") && strstr(calls->str, "UnregisterClient"), "and goes on when its window is closed");
    g_string_truncate(calls, 0);

    open_it();
    begin(); create(1, 0, 0, BN_KIND_VIEW, 0); end();
    hear(200);
    client_says("QueryEndSession");
    hear(1000);
    say(BN_WAIT);
    hear(100);
    g_string_truncate(calls, 0);
    bn_close();
    for (int i = 0; i < 50; i++) { g_main_context_iteration(NULL, FALSE); g_usleep(2000); }
    check(strstr(calls->str, "Uninhibit") != NULL, "an app that ends to say yes holds nothing up any more");
    return 0;
}

static char *watched; /* the portal's session for the app */
static void state(int n) {
    char *args = g_strdup_printf("(objectpath '%s', {'screensaver-active': <false>, 'session-state': <uint32 %d>})", watched, n);
    emit(PORTAL_AT, "org.freedesktop.portal.Inhibit", "StateChanged", args);
    g_free(args);
}

static int portal(void) {
    set_up(FALSE, TRUE);
    if (!open_it()) return 2;
    begin(); create(1, 0, 0, BN_KIND_VIEW, 0); end();
    hear(300);
    char *token = strstr(calls->str, "session_handle_token': <'");
    check(strstr(calls->str, "CreateMonitor") && token, "without a session manager the app joins the portal");
    if (!token) return 1;
    token += strlen("session_handle_token': <'");
    char *client = NULL;
    GVariant *owner = g_dbus_connection_call_sync(desk, "org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus", "ListNames", NULL, NULL, G_DBUS_CALL_FLAGS_NONE, -1, NULL, NULL);
    g_variant_unref(owner);
    GDBusConnection *host = g_bus_get_sync(G_BUS_TYPE_SESSION, NULL, NULL);
    client = g_strdelimit(g_strdup(g_dbus_connection_get_unique_name(host) + 1), ".", '_');
    g_object_unref(host);
    watched = g_strdup_printf(PORTAL_AT "/session/%s/%.*s", client, (int)strcspn(token, "'"), token);
    g_free(client);
    g_string_truncate(calls, 0);
    state(1);
    hear(100);
    check(!*news->str, "that the session runs is no news");
    state(2);
    hear(1000);
    is("close", "2 1", "the app is asked before the session ends");
    called("QueryEndResponse", "one that has nothing against it answers so");
    state(1);
    hear(150);
    is("background", "0", "and hears when the session goes on");
    state(2);
    hear(1000);
    say(BN_WAIT);
    called("Inhibit('', 1, {'reason': <'Finishing before it quits'>});QueryEndResponse", "one that asks its user holds the end up, and answers in time");
    state(1);
    called("Close()", "until the session goes on");
    state(3);
    hear(1000);
    is("close", "2 2", "at the end nobody is asked");
    bn_close();
    return 0;
}

/* ---- SIGTERM ---- */

static int term(void) {
    set_up(FALSE, FALSE);
    if (!open_it()) return 2;
    begin(); create(1, 0, 0, BN_KIND_VIEW, 0); end();
    hear(200);
    raise(SIGTERM);
    hear(1000);
    is("close", "3 0", "SIGTERM is a question to the app");
    bn_close();
    struct sigaction now;
    sigaction(SIGTERM, NULL, &now);
    check(now.sa_handler == SIG_DFL, "and once more ends the program");
    signal(SIGTERM, SIG_IGN);
    open_it();
    sigaction(SIGTERM, NULL, &now);
    check(now.sa_handler == SIG_IGN, "a program that has its own way with it keeps that");
    bn_close();
    signal(SIGTERM, SIG_DFL);
    open_it();
    sigaction(SIGTERM, NULL, &now);
    check(now.sa_handler != SIG_DFL && now.sa_handler != SIG_IGN, "the next window listens again");
    bn_close();
    sigaction(SIGTERM, NULL, &now);
    check(now.sa_handler == SIG_DFL, "and no more once it is closed");
    return 0;
}

/* ---- what nobody sees ---- */

static int unseen(void) {
    if (!open_it()) return 2;
    begin(); create(1, 0, 0, BN_KIND_VIEW, 0); end();
    hear(1500);
    is("background", "0", "a window that opens is not in the background");
    hear(7500);
    is("background", NULL, "nor is one that has nothing to do");
    begin(); tell(BN_OP_MINIMIZE); end();
    /* It says so some seconds later. */
    for (int i = 0; i < 100 && g_strcmp0(value("background"), "1") != 0; i++) hear(100);
    is("background", "1", "one that is put away is");
    hear(3000);
    is("background", NULL, "and stays there");
    /* Without a user at work the compositor brings nothing to the front, but it shows what opens anew. */
    begin(); tell(BN_OP_SHOW); u8(0); tell(BN_OP_SHOW); u8(1); end();
    for (int i = 0; i < 30 && !value("background"); i++) hear(100);
    is("background", "0", "until it is back");
    bn_close();
    return 0;
}

#include "reader.h"

int main(int argc, char **argv) {
    const char *mode = argc > 1 ? argv[1] : "settings";
    out = g_byte_array_new();
    g_log_set_writer_func(on_log, NULL, NULL);
    int r = !strcmp(mode, "gnome") ? gnome() : !strcmp(mode, "portal") ? portal() : !strcmp(mode, "term") ? term() : !strcmp(mode, "unseen") ? unseen() : !strcmp(mode, "reader") ? reader_views() : settings();
    if (r) return r;
    check(complaints == 0, "GTK had nothing to complain about");
    fprintf(stderr, "%d passed, %d failed\n", passed, failed);
    return failed ? 1 : 0;
}
