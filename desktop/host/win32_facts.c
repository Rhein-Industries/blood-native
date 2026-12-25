/* Ported from nsh crates/nsh-platform-windows/src/system.rs, presence.rs and network.rs (Apache-2.0,
 * Copyright 2026 Longbridge), changed.
 *
 * What surrounds the window: the text size, colors, languages and customs that the user set, whether
 * anybody can see the window, the network, sleep and the clock. All of it goes to the app as BN_EV_FACTS,
 * once at the start and then whatever changed. Nothing here is asked again and again: Windows says when. */
#include "win32_host.h"
#include <dwmapi.h>
#include <math.h>
#include <stdio.h>
#include <wtsapi32.h>

/* ---- telling ---- */

enum { MOST_FACTS = 24 };
typedef struct { const char *name; char *value; } Fact;
static Fact known[MOST_FACTS]; /* what the app was told */
static char *news;             /* the changes, on their way */
static size_t news_len;

/* Joins a name and its value to what is told next. */
static void add_news(const char *name, const char *value) {
    size_t n = strlen(name), v = strlen(value);
    news = realloc(news, news_len + n + v + 3);
    if (!news) abort();
    news_len += (size_t)sprintf(news + news_len, "%s%s\x1f%s", news_len ? "\x1f" : "", name, value);
}

/* Notes the value, and whether it is another one. */
static BOOL learn(const char *name, const char *value) {
    int i = 0;
    while (i < MOST_FACTS - 1 && known[i].name && strcmp(known[i].name, name) != 0) i++;
    if (known[i].name && strcmp(known[i].value, value) == 0) return FALSE;
    free(known[i].value);
    known[i].name = name;
    known[i].value = bn_alloc(strlen(value) + 1);
    strcpy(known[i].value, value);
    return TRUE;
}
static void fact(const char *name, const char *value) { if (learn(name, value)) add_news(name, value); }
static void fact_wide(const char *name, const WCHAR *value) {
    char *s = bn_narrow(value, -1);
    fact(name, s);
    free(s);
}

static void tell(void) {
    if (!news_len) return;
    BnEvent e = {.kind = BN_EV_FACTS, .text = news};
    bn_push(e);
    free(news);
    news = NULL;
    news_len = 0;
}

/* ---- what the user set ---- */

static BOOL registry(const WCHAR *key, const WCHAR *name, DWORD type, void *out, DWORD size) {
    DWORD got = size;
    return RegGetValueW(HKEY_CURRENT_USER, key, name, type, NULL, out, &got) == ERROR_SUCCESS && got == size;
}

static void text_scale(void) {
    DWORD percent = 100;
    char s[16];
    /* The settings offer 100 to 225. */
    if (!registry(L"Software\\Microsoft\\Accessibility", L"TextScaleFactor", RRF_RT_REG_DWORD, &percent, sizeof percent) || percent < 100 || percent > 225) percent = 100;
    snprintf(s, sizeof s, "%g", percent / 100.0);
    fact("text_scale", s);
}

/* Eight shades of the accent color, from light to dark: Windows itself takes the second on a dark ground
 * and the fifth on a light one. */
static void accent(void) {
    BYTE shades[32];
    char s[16] = "";
    if (bn_host.contrast) snprintf(s, sizeof s, "%08lx", (unsigned long)bn_system_color(COLOR_HIGHLIGHT));
    else if (registry(L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Accent", L"AccentPalette", RRF_RT_REG_BINARY, shades, sizeof shades)) {
        const BYTE *c = shades + (bn_host.dark ? 1 : 4) * 4;
        snprintf(s, sizeof s, "%02x%02x%02xff", c[0], c[1], c[2]);
    }
    fact("accent", s);
}

static BOOL custom(LCTYPE what, WCHAR *out, int room) { return GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT, what, out, room) > 1; }

/* Whether the picture of a time has `letter` outside of quotes. */
static BOOL pictures(const WCHAR *p, WCHAR letter) {
    for (BOOL quoted = FALSE; *p; p++) {
        if (*p == L'\'') quoted = !quoted;
        else if (*p == letter && !quoted) return TRUE;
    }
    return FALSE;
}

/* The picture of a date as the CLDR writes it: Windows has `dddd` for the name of a day. */
static void date_pattern(const WCHAR *p, WCHAR *out, size_t room) {
    size_t n = 0;
    BOOL quoted = FALSE;
    while (*p && n + 1 < room) {
        size_t same = 1;
        if (*p == L'\'') quoted = !quoted;
        while (!quoted && p[same] == *p && *p != L'\'') same++;
        WCHAR c = quoted || *p == L'\'' ? *p : *p == L'd' && same > 2 ? L'E' : *p == L'g' ? L'G' : *p;
        for (size_t i = 0; i < same && n + 1 < room; i++) out[n++] = c;
        p += same;
    }
    out[n] = 0;
}

static void customs(void) {
    static const char *const days[] = {"mon", "tue", "wed", "thu", "fri", "sat", "sun"};
    WCHAR s[100], t[100];
    fact("hours", !custom(LOCALE_STIMEFORMAT, s, ARRAYSIZE(s)) ? "" : pictures(s, L'H') ? "24" : pictures(s, L'h') ? "12" : "");
    if (custom(LOCALE_SSHORTDATE, s, ARRAYSIZE(s))) { date_pattern(s, t, ARRAYSIZE(t)); fact_wide("short_date", t); }
    int day = custom(LOCALE_IFIRSTDAYOFWEEK, s, ARRAYSIZE(s)) ? _wtoi(s) : -1;
    fact("first_weekday", day >= 0 && day < 7 ? days[day] : "");
    /* Windows does not tell the units of the United Kingdom from the metric ones: there the language says. */
    BOOL uk = custom(LOCALE_SISO3166CTRYNAME, t, ARRAYSIZE(t)) && wcscmp(t, L"GB") == 0;
    fact("units", !custom(LOCALE_IMEASURE, s, ARRAYSIZE(s)) ? "" : *s == L'1' ? "us" : *s == L'0' && !uk ? "metric" : "");
}

/* Marks in numbers that the user set by hand: the ones of the region the app knows by itself. */
static void separators(void) {
    static const LCTYPE marks[] = {LOCALE_SDECIMAL, LOCALE_STHOUSAND};
    WCHAR all[20] = L"";
    BOOL own = FALSE;
    for (int i = 0; i < 2; i++) {
        WCHAR now[8] = L"", usual[8] = L"";
        GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT, marks[i], now, ARRAYSIZE(now));
        GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT, marks[i] | LOCALE_NOUSEROVERRIDE, usual, ARRAYSIZE(usual));
        if (wcscmp(now, usual) != 0) own = TRUE;
        wcscat(all, now);
    }
    fact_wide("separators", own ? all : L"");
}

/* The user's language as Windows names it, such as "de-AT". It is the one that Windows speaks to the
 * user, with the region of dates and numbers if that has the same language. Otherwise those are told apart. */
static void language(WCHAR *out, const WCHAR *spoken) {
    WCHAR formats[LOCALE_NAME_MAX_LENGTH] = L"";
    if (!GetUserDefaultLocaleName(formats, ARRAYSIZE(formats))) formats[0] = 0;
    formats[wcscspn(formats, L"_")] = 0; /* how it sorts */
    size_t k = wcscspn(spoken, L"-");
    BOOL same = !*spoken || (_wcsnicmp(formats, spoken, k) == 0 && (!formats[k] || formats[k] == L'-'));
    wcsncpy(out, same ? formats : spoken, LOCALE_NAME_MAX_LENGTH - 1);
    out[LOCALE_NAME_MAX_LENGTH - 1] = 0;
    if (!*out) wcscpy(out, L"en");
    fact_wide("formats", same ? L"" : formats);
}

static void languages(BOOL always) {
    static WCHAR last[LOCALE_NAME_MAX_LENGTH];
    WCHAR spoken[1024] = L"", first[LOCALE_NAME_MAX_LENGTH], all[1200];
    ULONG n = 0, len = ARRAYSIZE(spoken);
    if (!GetUserPreferredUILanguages(MUI_LANGUAGE_NAME, &n, spoken, &len) || !n) spoken[0] = spoken[1] = 0;
    language(first, spoken);
    wcscpy(all, first);
    /* The first of them is that one already, only without the region. */
    for (const WCHAR *l = spoken; *l; l += wcslen(l) + 1) {
        if (l == spoken && _wcsnicmp(l, first, wcscspn(l, L"-")) == 0) continue;
        if (_wcsicmp(l, first) != 0) { wcscat(all, L","); wcscat(all, l); }
    }
    fact_wide("languages", all);
    if (!always && wcscmp(first, last) == 0) return;
    wcscpy(last, first);
    char *tag = bn_narrow(first, -1);
    BnEvent e = {.kind = BN_EV_LOCALE, .text = tag};
    tell(); /* it goes by the latest */
    bn_push(e);
    free(tag);
}

/* ---- the clock ---- */

/* The usual name of a time zone, such as Europe/Vienna, from the library that Windows has for it since
 * version 1703. */
static BOOL usual_zone(const WCHAR *windows, WCHAR *out, int room) {
    typedef int (__cdecl *Find)(const WCHAR *, int, const char *, WCHAR *, int, int *);
    static Find find;
    static BOOL looked;
    if (!looked) {
        static const WCHAR *const names[] = {L"icu.dll", L"icuin.dll"};
        looked = TRUE;
        for (size_t i = 0; i < ARRAYSIZE(names) && !find; i++) {
            HMODULE m = LoadLibraryExW(names[i], NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
            FARPROC p = m ? GetProcAddress(m, "ucal_getTimeZoneIDForWindowsID") : NULL;
            memcpy(&find, &p, sizeof find);
        }
    }
    int problem = 0, n = find ? find(windows, -1, NULL, out, room, &problem) : 0;
    /* Below 0 are warnings. */
    if (n <= 0 || n >= room || problem > 0) return FALSE;
    out[n] = 0;
    return TRUE;
}

static void clock_time(void) {
    DYNAMIC_TIME_ZONE_INFORMATION z;
    FILETIME now;
    WCHAR name[80];
    char s[60];
    memset(&z, 0, sizeof z);
    DWORD kind = GetDynamicTimeZoneInformation(&z);
    long ahead = kind == TIME_ZONE_ID_INVALID ? 0 : -(z.Bias + (kind == TIME_ZONE_ID_DAYLIGHT ? z.DaylightBias : kind == TIME_ZONE_ID_STANDARD ? z.StandardBias : 0));
    GetSystemTimeAsFileTime(&now);
    /* Counted in tenths of a microsecond since 1601. */
    ULONGLONG t = (ULONGLONG)now.dwHighDateTime << 32 | now.dwLowDateTime;
    snprintf(s, sizeof s, "%.0f %ld", (double)t / 10000 - 11644473600000.0, ahead);
    fact("clock", s);
    if (usual_zone(z.TimeZoneKeyName, name, ARRAYSIZE(name))) fact_wide("time_zone", name);
    else if (!z.Bias && !ahead) fact("time_zone", "UTC");
    else fact("time_zone", "");
}

/* ---- what the computer is ---- */

static BOOL read_version(OSVERSIONINFOW *v) {
    /* The other functions lie to programs that do not know the version they run on. */
    typedef LONG (WINAPI *Get)(OSVERSIONINFOW *);
    Get get;
    HMODULE m = GetModuleHandleW(L"ntdll.dll");
    FARPROC p = m ? GetProcAddress(m, "RtlGetVersion") : NULL;
    memcpy(&get, &p, sizeof get);
    memset(v, 0, sizeof *v);
    v->dwOSVersionInfoSize = sizeof *v;
    return get && get(v) == 0;
}

DWORD bn_build(void) {
    OSVERSIONINFOW v;
    return read_version(&v) ? v.dwBuildNumber : 0;
}

static void version(void) {
    OSVERSIONINFOW v;
    char s[40];
    if (!read_version(&v)) return;
    snprintf(s, sizeof s, "%lu.%lu.%lu", v.dwMajorVersion, v.dwMinorVersion, v.dwBuildNumber);
    fact("version", s);
}

/* Whether the app came as a package, of which Windows' settings have a page of its own. */
static BOOL is_package(void) {
    typedef LONG (WINAPI *Get)(UINT32 *, WCHAR *);
    Get get;
    UINT32 n = 0;
    FARPROC p = GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "GetCurrentPackageFullName");
    memcpy(&get, &p, sizeof get);
    return get && get(&n, NULL) == ERROR_INSUFFICIENT_BUFFER;
}

const WCHAR *bn_settings_page(void) { return is_package() ? L"ms-settings:appsfeatures-app" : L"ms-settings:appsfeatures"; }

/* ---- whether anybody sees the window ---- */

/* The session is locked, has no screen (another user came, or the connection to a remote one ended),
 * the screen is off; the session is about to end. */
static BOOL locked, unplugged, dark_screen, ending;
static HWND watched;
static HPOWERNOTIFY power;
static HWINEVENTHOOK cloaks;
static HMODULE sessions;
static const GUID display_state = {0x6fe69556, 0x704a, 0x47a0, {0x8f, 0x24, 0xc2, 0x8d, 0x93, 0x6f, 0xda, 0x47}};

/* On another virtual desktop. */
static BOOL elsewhere(void) {
    DWORD by = 0;
    return SUCCEEDED(DwmGetWindowAttribute(bn_host.window, DWMWA_CLOAKED, &by, sizeof by)) && by & DWM_CLOAKED_SHELL;
}

void bn_life_changed(void) {
    HWND w = bn_host.window;
    if (!w) return;
    fact("background", ending || locked || unplugged || dark_screen || !IsWindowVisible(w) || IsIconic(w) || elsewhere() ? "1" : "0");
    tell();
}

void bn_session_ends(BOOL on) { ending = on; bn_life_changed(); }

static void CALLBACK on_cloak(HWINEVENTHOOK hook, DWORD event, HWND w, LONG object, LONG child, DWORD thread, DWORD time) {
    (void)hook, (void)event, (void)thread, (void)time;
    if (w == bn_host.window && object == OBJID_WINDOW && child == CHILDID_SELF) bn_life_changed();
}

static FARPROC of_sessions(const char *name) { return sessions ? GetProcAddress(sessions, name) : NULL; }

/* The start of WTSINFOEXW, which not every toolchain has. Its first part ends where a number of 64 bits may begin. */
typedef struct { DWORD level, nothing; ULONG session; int state; LONG flags; } SessionInfo;
enum { SESSION_INFO = 25, IS_LOCKED = 0 };

static void read_session(void) {
    BOOL (WINAPI *ask)(HANDLE, DWORD, WTS_INFO_CLASS, WCHAR **, DWORD *);
    void (WINAPI *give_back)(void *);
    FARPROC p = of_sessions("WTSQuerySessionInformationW"), f = of_sessions("WTSFreeMemory");
    WCHAR *got = NULL;
    DWORD size = 0;
    memcpy(&ask, &p, sizeof ask);
    memcpy(&give_back, &f, sizeof give_back);
    if (!ask || !give_back || !ask(WTS_CURRENT_SERVER_HANDLE, WTS_CURRENT_SESSION, (WTS_INFO_CLASS)SESSION_INFO, &got, &size) || !got) return;
    SessionInfo info;
    if (size >= sizeof info) {
        memcpy(&info, got, sizeof info);
        locked = info.level == 1 && info.flags == IS_LOCKED;
        unplugged = info.level == 1 && info.state == WTSDisconnected;
    }
    give_back(got);
}

static void watch(HWND w) {
    BOOL (WINAPI *begin)(HWND, DWORD);
    if (!sessions) sessions = LoadLibraryExW(L"wtsapi32.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    FARPROC p = of_sessions("WTSRegisterSessionNotification");
    memcpy(&begin, &p, sizeof begin);
    read_session();
    if (begin) begin(w, NOTIFY_FOR_THIS_SESSION);
    power = RegisterPowerSettingNotification(w, &display_state, DEVICE_NOTIFY_WINDOW_HANDLE);
    cloaks = SetWinEventHook(EVENT_OBJECT_CLOAKED, EVENT_OBJECT_UNCLOAKED, NULL, on_cloak, GetCurrentProcessId(), 0, WINEVENT_OUTOFCONTEXT);
    watched = w;
}

static void unwatch(void) {
    BOOL (WINAPI *end)(HWND);
    FARPROC p = of_sessions("WTSUnRegisterSessionNotification");
    memcpy(&end, &p, sizeof end);
    if (watched && end) end(watched);
    if (power) UnregisterPowerSettingNotification(power);
    if (cloaks) UnhookWinEvent(cloaks);
    power = NULL;
    cloaks = NULL;
    watched = NULL;
}

/* ---- the network ----
 *
 * Asked and told on threads of its own, as Windows can take long to answer. The interfaces are those of
 * Windows.Networking.Connectivity, declared here like those of win32_com.h. */

#define INSPECTABLE(T) BN_UNKNOWN(T); void *inspect[3]
#define SLOTS(name, n) void *name[n]

typedef struct Profile Profile;
typedef struct { INSPECTABLE(Profile); SLOTS(a, 1); HRESULT(BN_CALL *GetNetworkConnectivityLevel)(Profile *, int *); SLOTS(b, 1); HRESULT(BN_CALL *GetConnectionCost)(Profile *, IUnknown **); SLOTS(c, 1); HRESULT(BN_CALL *get_NetworkAdapter)(Profile *, IUnknown **); } ProfileVtbl;
struct Profile { const ProfileVtbl *v; };
typedef struct Profile2 Profile2;
typedef struct { INSPECTABLE(Profile2); HRESULT(BN_CALL *get_IsWwanConnectionProfile)(Profile2 *, BYTE *); HRESULT(BN_CALL *get_IsWlanConnectionProfile)(Profile2 *, BYTE *); } Profile2Vtbl;
struct Profile2 { const Profile2Vtbl *v; };
typedef struct Cost Cost;
typedef struct { INSPECTABLE(Cost); HRESULT(BN_CALL *get_NetworkCostType)(Cost *, int *); HRESULT(BN_CALL *get_Roaming)(Cost *, BYTE *); HRESULT(BN_CALL *get_OverDataLimit)(Cost *, BYTE *); HRESULT(BN_CALL *get_ApproachingDataLimit)(Cost *, BYTE *); } CostVtbl;
struct Cost { const CostVtbl *v; };
typedef struct Cost2 Cost2;
typedef struct { INSPECTABLE(Cost2); HRESULT(BN_CALL *get_BackgroundDataUsageRestricted)(Cost2 *, BYTE *); } Cost2Vtbl;
struct Cost2 { const Cost2Vtbl *v; };
typedef struct Adapter Adapter;
typedef struct { INSPECTABLE(Adapter); SLOTS(a, 2); HRESULT(BN_CALL *get_IanaInterfaceType)(Adapter *, UINT32 *); } AdapterVtbl;
struct Adapter { const AdapterVtbl *v; };
typedef struct Handler Handler;
typedef struct Net Net;
typedef struct { INSPECTABLE(Net); SLOTS(a, 1); HRESULT(BN_CALL *GetInternetConnectionProfile)(Net *, Profile **); SLOTS(b, 4); HRESULT(BN_CALL *add_NetworkStatusChanged)(Net *, Handler *, INT64 *); } NetVtbl;
struct Net { const NetVtbl *v; };
typedef struct { BN_UNKNOWN(Handler); HRESULT(BN_CALL *Invoke)(Handler *, IUnknown *); } HandlerVtbl;
struct Handler { const HandlerVtbl *v; };

static const GUID id_unknown = {0, 0, 0, {0xc0, 0, 0, 0, 0, 0, 0, 0x46}}, id_agile = {0x94ea2b94, 0xe9cc, 0x49e0, {0xc0, 0xff, 0xee, 0x64, 0xca, 0x8f, 0x5b, 0x90}};
static const GUID id_net = {0x5074f851, 0x950d, 0x4165, {0x9c, 0x15, 0x36, 0x56, 0x19, 0x48, 0x1e, 0xea}}, id_handler = {0x71ba143f, 0x598e, 0x49d0, {0x84, 0xeb, 0x8f, 0xeb, 0xae, 0xdc, 0xc1, 0x95}};
static const GUID id_profile2 = {0xe2045145, 0x4c9f, 0x400c, {0x91, 0x50, 0x7e, 0xc7, 0xd6, 0xe2, 0x88, 0x8a}}, id_cost2 = {0x8e113a05, 0xe209, 0x4549, {0xbb, 0x25, 0x5e, 0x0d, 0xb6, 0x91, 0xcb, 0x05}};

static Net *net;
static SRWLOCK net_lock = SRWLOCK_INIT;
static char net_now[80]; /* as the fact has it, empty until it is known */

static BOOL ask_network(char out[80]) {
    Profile *p = NULL;
    IUnknown *u = NULL;
    int level = 0;
    if (FAILED(net->v->GetInternetConnectionProfile(net, &p))) return FALSE;
    if (!p) { strcpy(out, "none"); return TRUE; }
    HRESULT hr = p->v->GetNetworkConnectivityLevel(p, &level);
    if (FAILED(hr) || !level) { p->v->Release(p); if (FAILED(hr)) return FALSE; strcpy(out, "none"); return TRUE; }
    BYTE wifi = 0, cellular = 0, roams = 0, over = 0, near_limit = 0, held = 0;
    UINT32 type = 0;
    int cost = 0; /* 0 unknown, 1 unrestricted, 2 fixed, 3 variable */
    Profile2 *more = NULL;
    if (SUCCEEDED(p->v->QueryInterface(p, &id_profile2, (void **)&more)) && more) {
        more->v->get_IsWlanConnectionProfile(more, &wifi);
        more->v->get_IsWwanConnectionProfile(more, &cellular);
        more->v->Release(more);
    }
    if (SUCCEEDED(p->v->get_NetworkAdapter(p, &u)) && u) {
        Adapter *a = (Adapter *)(void *)u;
        a->v->get_IanaInterfaceType(a, &type);
        a->v->Release(a);
        u = NULL;
    }
    if (SUCCEEDED(p->v->GetConnectionCost(p, &u)) && u) {
        Cost *c = (Cost *)(void *)u;
        Cost2 *c2 = NULL;
        c->v->get_NetworkCostType(c, &cost);
        c->v->get_Roaming(c, &roams);
        c->v->get_OverDataLimit(c, &over);
        c->v->get_ApproachingDataLimit(c, &near_limit);
        if (SUCCEEDED(c->v->QueryInterface(c, &id_cost2, (void **)&c2)) && c2) {
            c2->v->get_BackgroundDataUsageRestricted(c2, &held);
            c2->v->Release(c2);
        }
        c->v->Release(c);
    }
    p->v->Release(p);
    bn_network_words(wifi, cellular, type, cost, roams, over || near_limit || held, out);
    return TRUE;
}

/* `type` is the number that the IANA gives to a kind of network. */
void bn_network_words(BOOL wifi, BOOL cellular, UINT32 type, int cost, BOOL roams, BOOL constrained, char out[80]) {
    const char *kind = wifi || type == 71 ? "wifi" : cellular || type == 243 || type == 244 ? "cellular" : type == 6 || type == 26 || type == 62 || type == 69 || type == 117 ? "wired" : "other";
    BOOL costs = cost >= 2 || roams || (cost != 1 && strcmp(kind, "cellular") == 0);
    snprintf(out, 80, "%s%s%s", kind, costs ? " expensive" : "", constrained ? " constrained" : "");
}

static void network_changed(void) {
    char now[80] = "";
    AcquireSRWLockExclusive(&net_lock);
    BOOL other = ask_network(now) && strcmp(now, net_now) != 0;
    if (other) strcpy(net_now, now);
    ReleaseSRWLockExclusive(&net_lock);
    HWND w = bn_host.window;
    if (other && w) PostMessageW(w, BN_MSG_NETWORK, 0, 0);
}

static HRESULT BN_CALL handler_query(Handler *h, REFIID id, void **out) {
    BOOL ok = IsEqualIID(id, &id_unknown) || IsEqualIID(id, &id_agile) || IsEqualIID(id, &id_handler);
    *out = ok ? h : NULL;
    return ok ? S_OK : E_NOINTERFACE;
}
/* It is there as long as the program. */
static ULONG BN_CALL handler_count(Handler *h) { (void)h; return 2; }
static HRESULT BN_CALL handler_invoke(Handler *h, IUnknown *sender) { (void)h, (void)sender; network_changed(); return S_OK; }

static DWORD WINAPI watch_network(void *arg) {
    static const HandlerVtbl calls = {handler_query, handler_count, handler_count, handler_invoke};
    static Handler handler = {&calls};
    static const WCHAR name[] = L"Windows.Networking.Connectivity.NetworkInformation";
    HRESULT (WINAPI *start)(int), (WINAPI *keep)(void **), (WINAPI *make)(const WCHAR *, UINT32, void **), (WINAPI *find)(void *, REFIID, void **), (WINAPI *drop)(void *);
    (void)arg;
    HMODULE m = LoadLibraryExW(L"combase.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    const struct { const char *name; void *to; } all[] = {{"RoInitialize", &start}, {"CoIncrementMTAUsage", &keep}, {"WindowsCreateString", &make}, {"RoGetActivationFactory", &find}, {"WindowsDeleteString", &drop}};
    for (size_t i = 0; i < ARRAYSIZE(all); i++) {
        FARPROC p = m ? GetProcAddress(m, all[i].name) : NULL;
        if (!p) return 0;
        memcpy(all[i].to, &p, sizeof p);
    }
    void *cookie = NULL, *s = NULL;
    INT64 token = 0;
    /* What Windows calls later needs this to outlive the thread. */
    keep(&cookie);
    start(1 /* with many threads */);
    if (FAILED(make(name, ARRAYSIZE(name) - 1, &s))) return 0;
    if (SUCCEEDED(find(s, &id_net, (void **)&net)) && net) {
        /* First to listen, so that nothing is missed in between. */
        net->v->add_NetworkStatusChanged(net, &handler, &token);
        network_changed();
    }
    drop(s);
    return 0;
}

static void network(void) {
    char now[80];
    AcquireSRWLockShared(&net_lock);
    strcpy(now, net_now);
    ReleaseSRWLockShared(&net_lock);
    if (*now) fact("network", now);
}

/* ---- what the other files call ---- */

void bn_hand(int kind) {
    static int last;
    if (kind == last) return;
    last = kind;
    /* Of keys the app hears itself. */
    if (kind == BN_HAND_KEYS) return;
    add_news("last_input", kind == BN_HAND_TOUCH ? "touch" : "pointer");
    tell();
}

void bn_facts_settings(BOOL always) {
    BOOL reads = FALSE;
    SystemParametersInfoW(SPI_GETSCREENREADER, 0, &reads, 0);
    fact("screen_reader", reads ? "1" : "0");
    text_scale();
    accent();
    customs();
    separators();
    languages(always);
    tell();
}

void bn_facts_start(HWND w) {
    static BOOL asked;
    for (int i = 0; i < MOST_FACTS; i++) { free(known[i].value); known[i].name = NULL; known[i].value = NULL; }
    char can[80];
    snprintf(can, sizeof can, "hide tray stick language%s%s", bn_access_can_announce() ? " announce" : "", is_package() ? " app-settings" : "");
    fact("can", can);
    fact("device", "desktop");
    version();
    clock_time();
    network();
    watch(w);
    ending = FALSE;
    /* What an app goes by until it hears otherwise. */
    learn("background", "0");
    bn_facts_settings(TRUE);
    if (!asked) {
        asked = TRUE;
        HANDLE t = CreateThread(NULL, 0, watch_network, NULL, 0, NULL);
        if (t) CloseHandle(t);
    }
}

void bn_facts_stop(void) {
    unwatch();
    free(news);
    news = NULL;
    news_len = 0;
}

BOOL bn_facts_message(UINT msg, WPARAM w, LPARAM l) {
    switch (msg) {
    case BN_MSG_NETWORK: network(); tell(); return TRUE;
    case WM_TIMECHANGE: clock_time(); tell(); return TRUE;
    case WM_WTSSESSION_CHANGE:
        if (w == WTS_SESSION_LOCK || w == WTS_SESSION_UNLOCK) locked = w == WTS_SESSION_LOCK;
        if (w == WTS_CONSOLE_DISCONNECT || w == WTS_REMOTE_DISCONNECT) unplugged = TRUE;
        if (w == WTS_CONSOLE_CONNECT || w == WTS_REMOTE_CONNECT) unplugged = FALSE;
        bn_life_changed();
        return TRUE;
    case WM_POWERBROADCAST:
        if (w == PBT_APMRESUMEAUTOMATIC) { add_news("woke", "1"); clock_time(); tell(); }
        if (w == PBT_POWERSETTINGCHANGE && l) {
            const POWERBROADCAST_SETTING *s = (const POWERBROADCAST_SETTING *)l;
            DWORD state;
            if (!IsEqualGUID(&s->PowerSetting, &display_state) || s->DataLength < sizeof state) return FALSE;
            memcpy(&state, s->Data, sizeof state);
            dark_screen = state == 0; /* 1 on, 2 dimmed */
            bn_life_changed();
        }
        return TRUE;
    default: return FALSE;
    }
}
