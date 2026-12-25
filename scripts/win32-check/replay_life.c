/* What surrounds the window: what the user set in Windows, whether anybody sees the window, going away and coming back, and
 * the end of the session, with an app that answers. */
#include "replay.h"

/* What the app was told lately: the last value of each fact, and how it is asked to end. */
static struct { char name[40], value[400]; int times; } facts[40];
static int n_facts, closes, reopens, env_seen;
static BOOL env_rtl;
static uint32_t close_code;
static double close_how; /* 1: Windows only asks, 2: it is over */
static int reply = -1; /* what the app says to that, or nothing */

static void order(uint8_t code, int value) { begin(); command(code); if (value >= 0) put8((uint32_t)value); end(); }

static void note(char *text) {
    for (char *name = text; name;) {
        char *value = strchr(name, '\x1f'), *next = value ? strchr(value + 1, '\x1f') : NULL;
        if (!value) return;
        *value++ = 0;
        if (next) *next++ = 0;
        int i = 0;
        while (i < n_facts && strcmp(facts[i].name, name) != 0) i++;
        if (i == n_facts && n_facts < (int)ARRAYSIZE(facts)) { snprintf(facts[n_facts].name, sizeof facts->name, "%s", name); facts[n_facts++].times = 0; }
        if (i < n_facts) { snprintf(facts[i].value, sizeof facts->value, "%s", value); facts[i].times++; }
        name = next;
    }
}

static void hear(double ms) {
    double end = bn_now() + ms;
    Event e;
    n_facts = closes = reopens = 0;
    close_code = 99;
    while (bn_now() < end) {
        if (!take_event(30, &e)) continue;
        if (e.kind == BN_EV_FACTS) note(e.text);
        if (e.kind == BN_EV_ENV) { env_seen++; env_rtl = (e.mods & BN_ENV_RTL) != 0; }
        if (e.kind == BN_EV_REOPEN) reopens++;
        if (e.kind != BN_EV_CLOSE) continue;
        closes++;
        close_code = e.code;
        close_how = e.a;
        if (reply >= 0) order(BN_OP_ANSWER, reply);
    }
}
static const char *got(const char *name) {
    for (int i = 0; i < n_facts; i++) if (strcmp(facts[i].name, name) == 0) return facts[i].value;
    return "nothing";
}

static void put_number(const WCHAR *key, const WCHAR *name, DWORD n) { RegSetKeyValueW(HKEY_CURRENT_USER, key, name, REG_DWORD, &n, sizeof n); }
static void happens(UINT msg, WPARAM w, LPARAM l) { SendMessageW(bn_host.window, msg, w, l); hear(200); }

#define ACCESS L"Software\\Microsoft\\Accessibility"
#define ACCENT L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Accent"

static void first_facts(void) {
    static const char *const names[] = {"can", "device", "clock", "time_zone", "screen_reader", "text_scale", "accent", "hours", "first_weekday", "units", "short_date", "languages", "formats", "separators", "version"};
    char lacks[200] = "";
    bn_facts_stop();
    bn_facts_start(bn_host.window);
    hear(300);
    for (size_t i = 0; i < ARRAYSIZE(names); i++) if (strcmp(got(names[i]), "nothing") == 0) { strcat(lacks, names[i]); strcat(lacks, " "); }
    check("the app hears of all that Windows knows", !*lacks, "but not of %s", lacks);
    printf("      %s, %s, %s, %s with formats of \"%s\", %s, %s, %s\n", got("version"), got("clock"), got("time_zone"), got("languages"), got("formats"), got("short_date"), got("network"), got("can"));
    FILETIME f;
    GetSystemTimeAsFileTime(&f);
    double now = (double)((ULONGLONG)f.dwHighDateTime << 32 | f.dwLowDateTime) / 10000 - 11644473600000.0;
    check("the time is that of the clock", fabs(strtod(got("clock"), NULL) - now) < 3000 && strchr(got("clock"), ' '), "%s, not %.0f", got("clock"), now);
    check("and the version that of Windows", atoi(got("version")) >= 6, "%s", got("version"));
}

static void what_the_user_sets(void) {
    put_number(ACCESS, L"TextScaleFactor", 150);
    happens(WM_SETTINGCHANGE, 0, 0);
    same("larger texts are told", got("text_scale"), "1.5");
    happens(WM_SETTINGCHANGE, 0, 0);
    same("but only once", got("text_scale"), "nothing");
    put_number(ACCESS, L"TextScaleFactor", 5000);
    happens(WM_SETTINGCHANGE, 0, 0);
    same("what no setting offers counts as none", got("text_scale"), "1");
    RegDeleteKeyValueW(HKEY_CURRENT_USER, ACCESS, L"TextScaleFactor");

    BYTE shades[32];
    char light[20];
    for (int i = 0; i < 32; i++) shades[i] = (BYTE)(i % 4 == 3 ? 0 : (i / 4 + 1) * 16 + i % 4);
    RegSetKeyValueW(HKEY_CURRENT_USER, ACCENT, L"AccentPalette", REG_BINARY, shades, sizeof shades);
    order(BN_OP_APPEARANCE, 1);
    hear(200);
    snprintf(light, sizeof light, "%s", got("accent"));
    order(BN_OP_APPEARANCE, 2);
    hear(200);
    check("the accent color has a shade for each ground", strcmp(light, "505152ff") == 0 && strcmp(got("accent"), "202122ff") == 0, "%s and %s", light, got("accent"));
    RegDeleteKeyValueW(HKEY_CURRENT_USER, ACCENT, L"AccentPalette");

    check("an app can be dark whatever the user has", bn_host.dark && bn_ground() == 0x202020ff && !bn_host.system_dark, "%d %08x", bn_host.dark, bn_ground());
    happens(WM_SETTINGCHANGE, 0, 0);
    check("also after a change of the settings", bn_host.dark, "it is light");
    begin(); create(1, 0, 0, BN_KIND_VIEW, 0); frame(1, 0, 0, 100, 100); end();
    said(0);
    BnPixmap p = shot(200, 200, 2, 2);
    check("and is drawn so", p.bits && (p.bits[0] & 0xffffff) == 0x202020, "%06x", p.bits ? p.bits[0] & 0xffffff : 0);
    free(p.bits);
    order(BN_OP_APPEARANCE, 0);
    hear(200);
    check("until it goes by the user again", bn_host.dark == bn_host.system_dark, "it does not");

    WCHAR was[80] = L"", date[80] = L"";
    GetLocaleInfoW(LOCALE_USER_DEFAULT, LOCALE_STIMEFORMAT, was, ARRAYSIZE(was));
    GetLocaleInfoW(LOCALE_USER_DEFAULT, LOCALE_SSHORTDATE, date, ARRAYSIZE(date));
    const struct { const WCHAR *time, *date; const char *hours, *pattern; } ways[] = {
        {L"HH:mm:ss 'h'", L"dddd d.M.yy 'd'", "24", "EEEE d.M.yy 'd'"}, {L"h:mm:ss tt", L"ddd, MMM d, yyyy g", "12", "EEE, MMM d, yyyy G"}};
    for (size_t i = 0; i < ARRAYSIZE(ways); i++) {
        SetLocaleInfoW(LOCALE_USER_DEFAULT, LOCALE_STIMEFORMAT, ways[i].time);
        SetLocaleInfoW(LOCALE_USER_DEFAULT, LOCALE_SSHORTDATE, ways[i].date);
        bn_facts_stop();
        bn_facts_start(bn_host.window);
        hear(200);
        same("the clock that the user chose is told", got("hours"), ways[i].hours);
        same("and the date, in the letters that others use", got("short_date"), ways[i].pattern);
    }
    same("marks that nobody changed are those of the region", got("separators"), "");
    WCHAR mark[8] = L"";
    GetLocaleInfoW(LOCALE_USER_DEFAULT, LOCALE_STHOUSAND, mark, ARRAYSIZE(mark));
    SetLocaleInfoW(LOCALE_USER_DEFAULT, LOCALE_STHOUSAND, L"'");
    happens(WM_SETTINGCHANGE, 0, 0);
    same("others are told", got("separators"), ".'");
    SetLocaleInfoW(LOCALE_USER_DEFAULT, LOCALE_STHOUSAND, mark);
    happens(WM_SETTINGCHANGE, 0, 0);
    same("until they are as ever", got("separators"), "");
    SetLocaleInfoW(LOCALE_USER_DEFAULT, LOCALE_STIMEFORMAT, was);
    SetLocaleInfoW(LOCALE_USER_DEFAULT, LOCALE_SSHORTDATE, date);
    remove_all();
}

static void speaks(const char *tag, uint32_t rtl) { begin(); command(BN_OP_LANGUAGE); put8(rtl); puts_(tag); end(); hear(200); }

/* The app is in a language of its own, whatever the user's is. */
static void own_language(void) {
    begin(); create(1, 0, 0, BN_KIND_VIEW, 0); frame(1, 0, 0, 100, 100); end();
    int measured = env_seen;
    WCHAR user[LOCALE_NAME_MAX_LENGTH] = L"en";
    char theirs[LOCALE_NAME_MAX_LENGTH];
    GetUserDefaultLocaleName(user, ARRAYSIZE(user));
    snprintf(theirs, sizeof theirs, "%.*ls", (int)wcscspn(user, L"-"), user);
    speaks(theirs, 0);
    check("an app in the user's language says nothing new", env_seen == measured && !bn_host.rtl, "%d times", env_seen - measured);
    speaks("fa", 1);
    check("texts start at the side of the app's language, and are measured again", bn_host.rtl && env_seen > measured, "%d", bn_host.rtl);
    check("while the app hears of the system's", !env_rtl, "it heard of its own");
    measured = env_seen;
    speaks("fa", 1);
    check("the same once more changes nothing", env_seen == measured, "it does");
    speaks("", 0);
    check("and then it is the user's again", !bn_host.rtl && env_seen > measured, "%d", bn_host.rtl);
    remove_all();
}

static void network_words(void) {
    static const struct { BOOL wifi, cellular; UINT32 type; int cost; BOOL roams, constrained; const char *want; } all[] = {
        {TRUE, FALSE, 71, 1, FALSE, FALSE, "wifi"}, {FALSE, FALSE, 71, 2, FALSE, FALSE, "wifi expensive"}, {FALSE, FALSE, 6, 1, FALSE, FALSE, "wired"},
        {FALSE, FALSE, 243, 0, FALSE, FALSE, "cellular expensive"}, {FALSE, TRUE, 0, 1, FALSE, FALSE, "cellular"}, {FALSE, TRUE, 0, 1, TRUE, TRUE, "cellular expensive constrained"},
        {FALSE, FALSE, 23, 0, FALSE, FALSE, "other"}};
    char wrong[300] = "";
    for (size_t i = 0; i < ARRAYSIZE(all); i++) {
        char is[80];
        bn_network_words(all[i].wifi, all[i].cellular, all[i].type, all[i].cost, all[i].roams, all[i].constrained, is);
        if (strcmp(is, all[i].want) != 0) snprintf(wrong + strlen(wrong), sizeof wrong - strlen(wrong), "%s, not %s; ", is, all[i].want);
    }
    check("every kind of network has its words", !*wrong, "%s", wrong);
}

static void seen_or_not(void) {
    static const GUID display = {0x6fe69556, 0x704a, 0x47a0, {0x8f, 0x24, 0xc2, 0x8d, 0x93, 0x6f, 0xda, 0x47}};
    HWND w = bn_host.window;
    begin(); create(1, 0, 0, BN_KIND_VIEW, 0); frame(1, 0, 0, 100, 100); ground(1, 0x336699ff); end();
    bn_life_changed();
    hear(400);
    happens(WM_WTSSESSION_CHANGE, WTS_SESSION_LOCK, 0);
    char on[20], off[20];
    snprintf(on, sizeof on, "%s", got("background"));
    happens(WM_WTSSESSION_CHANGE, WTS_SESSION_UNLOCK, 0);
    snprintf(off, sizeof off, "%s", got("background"));
    check("while the computer is locked nobody sees the app", strcmp(on, "1") == 0 && strcmp(off, "0") == 0, "%s, then %s", on, off);
    BYTE room[sizeof(POWERBROADCAST_SETTING) + 4];
    POWERBROADCAST_SETTING *s = (POWERBROADCAST_SETTING *)(void *)room;
    DWORD state = 0;
    memset(room, 0, sizeof room);
    s->PowerSetting = display;
    s->DataLength = sizeof state;
    memcpy(s->Data, &state, sizeof state);
    happens(WM_POWERBROADCAST, PBT_POWERSETTINGCHANGE, (LPARAM)s);
    snprintf(on, sizeof on, "%s", got("background"));
    state = 1;
    memcpy(s->Data, &state, sizeof state);
    happens(WM_POWERBROADCAST, PBT_POWERSETTINGCHANGE, (LPARAM)s);
    check("nor while the screen is off", strcmp(on, "1") == 0 && strcmp(got("background"), "0") == 0, "%s, then %s", on, got("background"));
    happens(WM_POWERBROADCAST, PBT_APMRESUMEAUTOMATIC, 0);
    check("the app hears that the computer woke, and what time it is", strcmp(got("woke"), "1") == 0 && strcmp(got("clock"), "nothing") != 0, "%s", got("woke"));
    happens(WM_POWERBROADCAST, PBT_APMRESUMEAUTOMATIC, 0);
    check("each time", strcmp(got("woke"), "1") == 0, "%s", got("woke"));
    happens(WM_TIMECHANGE, 0, 0);
    check("and that the clock was set", strcmp(got("clock"), "nothing") != 0, "it does not");

    order(BN_OP_SHOW, 0);
    hear(400);
    check("the app puts its window away", !IsWindowVisible(w) && strcmp(got("background"), "1") == 0, "%d, %s", IsWindowVisible(w), got("background"));
    bn_want_frame();
    Event e;
    BOOL frame_came = FALSE;
    for (int i = 0; i < 20 && !frame_came; i++) frame_came = take_event(50, &e) && e.kind == BN_EV_FRAME;
    check("and goes on with its frames", frame_came, "none comes");
    order(BN_OP_SHOW, 0);
    order(BN_OP_SHOW, 1);
    hear(500);
    BnPixmap p = on_window(20, 20, 1, 1);
    check("it comes back with its picture", IsWindowVisible(w) && strcmp(got("background"), "0") == 0 && p.bits && (p.bits[0] & 0xffffff) == 0x336699, "%d, %s, %06x", IsWindowVisible(w), got("background"), p.bits ? p.bits[0] & 0xffffff : 0);
    free(p.bits);
    order(BN_OP_MAXIMIZE, -1);
    hear(400);
    order(BN_OP_SHOW, 0);
    hear(300);
    order(BN_OP_SHOW, 1);
    hear(400);
    check("and as large as it was", IsZoomed(w), "it is smaller");
    order(BN_OP_RESTORE, -1);
    hear(400);
    bn_reopened();
    hear(100);
    check("the app hears that it was started again", reopens == 1, "%d times", reopens);
    remove_all();
}

/* ---- the end of the session ---- */

static volatile LONG_PTR answered; /* what Windows was told, or -1 while it waits */
enum { IT_ENDS = -5 }; /* no question any more */
static DWORD WINAPI windows_asks(void *arg) {
    LPARAM how = (LPARAM)arg;
    LONG_PTR a = how == IT_ENDS ? SendMessageW(bn_host.window, WM_ENDSESSION, 1, 0) : SendMessageW(bn_host.window, WM_QUERYENDSESSION, 0, how);
    InterlockedExchange64((volatile LONG64 *)&answered, a);
    return 0;
}
static const char *reason(void) {
    static char out[200];
    WCHAR text[200] = L"";
    DWORD n = ARRAYSIZE(text);
    if (!ShutdownBlockReasonQuery(bn_host.window, text, &n)) return "none";
    char *s = bn_narrow(text, -1);
    snprintf(out, sizeof out, "%s", s);
    free(s);
    return out;
}
static void asks(LPARAM how, double ms) {
    answered = -1;
    HANDLE t = CreateThread(NULL, 0, windows_asks, (void *)how, 0, NULL);
    hear(ms);
    WaitForSingleObject(t, 100);
    CloseHandle(t);
}

static void end_of_session(void) {
    reply = BN_STAY;
    SendMessageW(bn_host.window, WM_CLOSE, 0, 0);
    hear(200);
    check("the app is asked before its window closes", closes == 1 && close_code == BN_CLOSE_WINDOW && bn_host.window, "%d times, code %u", closes, close_code);
    asks(0, 400);
    check("Windows hears that the app stays", closes == 1 && close_code == BN_CLOSE_LOGOUT && close_how == 1 && answered == 0, "%d times, code %u, %lld", closes, close_code, (long long)answered);
    reply = BN_WAIT;
    asks(0, 400);
    BOOL reasons = ShutdownBlockReasonCreate(bn_host.window, L"x") && strcmp(reason(), "x") == 0;
    check("or that it needs time", closes == 1 && answered == 0, "%lld", (long long)answered);
    asks(0, 400);
    check("while it takes its time it is not asked again", closes == 0 && answered == 0, "%d times, %lld", closes, (long long)answered);
    if (!reasons) printf("skip  this Windows keeps no reason why an app holds it up\n");
    order(BN_OP_ANSWER, BN_STAY);
    check("the reason goes with a no", !reasons || strcmp(reason(), "none") == 0, "it stays");
    SendMessageW(bn_host.window, WM_ENDSESSION, 0, 0);
    reply = -1;
    asks(0, 400);
    check("an app without objections lets the session end, and rests", closes == 1 && answered == 1 && strcmp(got("background"), "1") == 0, "%d times, %lld, %s", closes, (long long)answered, got("background"));
    SendMessageW(bn_host.window, WM_ENDSESSION, 0, 0);
    hear(200);
    check("until somebody else says no", strcmp(got("background"), "0") == 0, "%s", got("background"));
    reply = BN_WAIT;
    asks((LPARAM)ENDSESSION_CRITICAL, 400);
    check("where Windows cannot wait it asks nobody", closes == 0 && answered == 1 && strcmp(got("background"), "1") == 0, "%d times, %lld", closes, (long long)answered);
    asks(ENDSESSION_CLOSEAPP, 400);
    check("nor for an installer", closes == 0 && answered == 1, "%d times, %lld", closes, (long long)answered);
    SendMessageW(bn_host.window, WM_ENDSESSION, 0, 0);
    hear(100);
    reply = -1;
    asks(IT_ENDS, 5500);
    check("at the end the app hears of it once more", closes == 1 && close_how == 2 && answered == 0 && strcmp(got("background"), "1") == 0, "%d times, code %u, %lld, %s", closes, close_code, (long long)answered, got("background"));
    SendMessageW(bn_host.window, WM_ENDSESSION, 0, 0);
    hear(200);
    check("and that it goes on after all", strcmp(got("background"), "0") == 0, "%s", got("background"));
    reply = -1;
}

/* An app that starts in the tray. Every window after this one starts so. */
void first_away(void) {
    bn_start_hidden();
    bn_open((const uint8_t *)"Hidden", 6, 300, 200);
    HWND w = bn_host.window;
    begin(); create(1, 0, 0, BN_KIND_VIEW, 0); frame(1, 0, 0, 300, 200); ground(1, 0x993366ff); end();
    hear(500);
    check("a window can wait until the app shows it", !IsWindowVisible(w) && strcmp(got("background"), "1") == 0, "%d, %s", IsWindowVisible(w), got("background"));
    order(BN_OP_SHOW, 1);
    hear(400);
    BnPixmap p = on_window(20, 20, 1, 1);
    check("and then shows what is in it", IsWindowVisible(w) && p.bits && (p.bits[0] & 0xffffff) == 0x993366, "%d, %06x", IsWindowVisible(w), p.bits ? p.bits[0] & 0xffffff : 0);
    free(p.bits);
    bn_close();
}

void page_life(void) {
    begin(); create(1, 0, 0, BN_KIND_VIEW, 0); end(); /* it shows once there is something in it */
    said(0);
    remove_all();
    first_facts();
    network_words();
    what_the_user_sets();
    own_language();
    seen_or_not();
    end_of_session();
}
