/* Ported from nsh crates/nsh-platform-windows/src/global_shortcut.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
 * Shortcuts that work in every app, and keeping the computer awake. */
#include "windows_host.h"
#include <stdlib.h>
#include <string.h>

static const struct {
    const char *name;
    UINT key;
    const WCHAR *label;
} names[] = {
    {"enter", VK_RETURN, L"Enter"}, {"escape", VK_ESCAPE, L"Esc"}, {"tab", VK_TAB, L"Tab"}, {"backspace", VK_BACK, L"Backspace"},
    {"delete", VK_DELETE, L"Del"}, {"insert", VK_INSERT, L"Ins"}, {"space", VK_SPACE, L"Space"}, {"up", VK_UP, L"Up"},
    {"down", VK_DOWN, L"Down"}, {"left", VK_LEFT, L"Left"}, {"right", VK_RIGHT, L"Right"}, {"home", VK_HOME, L"Home"},
    {"end", VK_END, L"End"}, {"pageup", VK_PRIOR, L"PgUp"}, {"pagedown", VK_NEXT, L"PgDn"}, {"print", VK_SNAPSHOT, L"PrtScn"},
};

static int named(const char *key) {
    for (size_t i = 0; i < ARRAYSIZE(names); i++) if (strcmp(names[i].name, key) == 0) return (int)i;
    return -1;
}
static int function_key(const char *key) {
    int n = key[0] == 'f' && key[1] ? atoi(key + 1) : 0;
    return n >= 1 && n <= 24 ? n : 0;
}

/* Where these are on the keyboard of the United States, whose names for them Windows uses. */
static const struct { WCHAR letter; UINT key; } american[] = {
    {L'=', VK_OEM_PLUS}, {L'-', VK_OEM_MINUS}, {L',', VK_OEM_COMMA}, {L'.', VK_OEM_PERIOD}, {L';', VK_OEM_1}, {L'/', VK_OEM_2}, {L'`', VK_OEM_3},
    {L'[', VK_OEM_4}, {L'\\', VK_OEM_5}, {L']', VK_OEM_6}, {L'\'', VK_OEM_7},
};

/* The key that types a character without Shift, on the keyboard that the user has, else on the American one. 0 if there is none. */
static UINT key_of(const char *key) {
    int i = named(key), f = function_key(key);
    if (i >= 0) return names[i].key;
    if (f) return (UINT)(VK_F1 + f - 1);
    if (key[0] >= 'a' && key[0] <= 'z' && !key[1]) return (UINT)(key[0] - 'a' + 'A');
    if (key[0] >= '0' && key[0] <= '9' && !key[1]) return (UINT)key[0];
    WCHAR *w = wide(key);
    WCHAR letter = w[0] && !w[1] ? w[0] : 0;
    SHORT found = letter ? VkKeyScanW(letter) : -1;
    free(w);
    if (found != -1 && !(found >> 8 & 0xff)) return (UINT)(found & 0xff);
    for (size_t k = 0; k < ARRAYSIZE(american); k++) if (american[k].letter == letter) return american[k].key;
    return 0;
}

WCHAR *keys_label(uint8_t mods, const char *key) {
    int i = named(key);
    WCHAR *name = i >= 0 ? copy_wide(names[i].label) : wide(key);
    if (i < 0) CharUpperW(name);
    WCHAR *all = *name ? joined(mods & 1 ? L"Ctrl+" : L"", mods & 2 ? L"Alt+" : L"", mods & 4 ? L"Shift+" : L"", mods & 8 ? L"Win+" : L"", name, NULL) : copy_wide(L"");
    free(name);
    return all;
}

/* --- Shortcuts --- */

typedef struct Taken {
    struct Taken *next;
    int number;
    char *tag;
} Taken;
static Taken *taken;

static void drop(const char *tag) {
    for (Taken **at = &taken; *at; at = &(*at)->next) {
        Taken *t = *at;
        if (strcmp(t->tag, tag) != 0) continue;
        UnregisterHotKey(helper, t->number);
        *at = t->next;
        free(t->tag);
        free(t);
        return;
    }
}

void shortcuts_ask(uint8_t kind, const char *tag, In *in) {
    static int last; /* not given again soon, as a press may be on its way */
    enum { MOST = 0xbfff };
    drop(tag);
    if (kind == BN_ASK_NO_SHORTCUT) { done(tag); return; }
    uint8_t mods = in_u8(in);
    char *key = in_text(in);
    UINT code = key_of(key);
    last = last % MOST + 1;
    if (!code) failed(tag, BN_NO_UNAVAILABLE, "this keyboard has no key `%s`", key);
    else if (!RegisterHotKey(helper, last, MOD_NOREPEAT | (mods & 1 ? MOD_CONTROL : 0u) | (mods & 2 ? MOD_ALT : 0u) | (mods & 4 ? MOD_SHIFT : 0u) | (mods & 8 ? MOD_WIN : 0u), code)) {
        if (GetLastError() == ERROR_HOTKEY_ALREADY_REGISTERED) failed(tag, BN_NO_DENIED, "another app or Windows itself has this shortcut");
        else failed_with(tag, HRESULT_FROM_WIN32(GetLastError()));
    } else {
        Taken *t = alloc(sizeof *t);
        *t = (Taken){taken, last, copy_text(tag)};
        taken = t;
        WCHAR *label = keys_label(mods, key);
        Out o = event(BN_TELL_SHORTCUT_READY, tag);
        out_wide(&o, label);
        tell(&o);
        free(label);
    }
    free(key);
}

void shortcut_pressed(int number) {
    for (const Taken *t = taken; t; t = t->next) {
        if (t->number != number) continue;
        Out o = event(BN_TELL_SHORTCUT_PRESSED, t->tag);
        tell(&o);
    }
}

void shortcuts_stop(void) {
    while (taken) drop(taken->tag);
}

/* --- Staying awake --- */

typedef struct Reason {
    struct Reason *next;
    char *tag;
    HANDLE request;
} Reason;
static Reason *reasons;

static void sleep_again(const char *tag) {
    for (Reason **at = &reasons; *at; at = &(*at)->next) {
        Reason *r = *at;
        if (strcmp(r->tag, tag) != 0) continue;
        /* It takes back what was asked for with it. */
        CloseHandle(r->request);
        *at = r->next;
        free(r->tag);
        free(r);
        return;
    }
}

void awake_ask(uint8_t kind, const char *tag, In *in) {
    sleep_again(tag);
    if (kind == BN_ASK_LET_SLEEP) { done(tag); return; }
    WCHAR *why = in_wide(in);
    BOOL computer = in_u8(in), screen = in_u8(in), ok = TRUE;
    REASON_CONTEXT c;
    memset(&c, 0, sizeof c);
    c.Version = POWER_REQUEST_CONTEXT_VERSION;
    c.Flags = POWER_REQUEST_CONTEXT_SIMPLE_STRING;
    c.Reason.SimpleReasonString = why;
    HANDLE request = PowerCreateRequest(&c);
    if (request == INVALID_HANDLE_VALUE || !request) failed_with(tag, HRESULT_FROM_WIN32(GetLastError()));
    else {
        if (computer) ok = PowerSetRequest(request, PowerRequestSystemRequired);
        if (screen) ok = PowerSetRequest(request, PowerRequestDisplayRequired) && ok;
        if (ok) {
            Reason *r = alloc(sizeof *r);
            *r = (Reason){reasons, copy_text(tag), request};
            reasons = r;
            done(tag);
        } else {
            failed_with(tag, HRESULT_FROM_WIN32(GetLastError()));
            CloseHandle(request);
        }
    }
    free(why);
}

void awake_stop(void) {
    while (reasons) sleep_again(reasons->tag);
}
