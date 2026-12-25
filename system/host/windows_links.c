/* Ported from nsh crates/nsh-platform-windows/src/{linking,login_item}.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
 * What Windows starts the app for: links with its schemes, its kinds of files, folders, and the user who logs in. All of
 * it is in the registry of the user alone:
 *
 *   Software\Classes\SCHEME              a scheme, with the command that opens links; `BloodApp` is the app's id
 *   Software\Classes\ID.N                the app's Nth kind of files, and `OpenWithProgids` below each ending names it
 *   Software\Classes\Directory\shell\ID  "Open with" in the menu of folders
 *   Software\Classes\ID                  what of all this was written, so that it can be taken back
 *   Software\...\CurrentVersion\Run      ID is the command to start at login
 *
 * Only what differs is written, and it is this copy's: the program that started last opens the links. */
#include "windows_host.h"
#include <shlobj.h>
#include <stdlib.h>
#include <string.h>

#define CLASSES L"Software\\Classes\\"
#define RUN L"Software\\Microsoft\\Windows\\CurrentVersion\\Run"
#define APPROVED L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\Run"
enum { MOST_COMMAND = 260 };

static BOOL changed;

static LSTATUS put_text(const WCHAR *key, const WCHAR *name, const WCHAR *text) {
    WCHAR *now = registry_text(key, name);
    LSTATUS s = ERROR_SUCCESS;
    if (!now || wcscmp(now, text) != 0) {
        s = set_registry_text(key, name, text);
        changed = TRUE;
    }
    free(now);
    return s;
}

static WCHAR *command_line(const WCHAR *more) { return joined(L"\"", program, L"\"", more, NULL); }

static BOOL is_file(const WCHAR *path) {
    DWORD a = GetFileAttributesW(path);
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

/* The program that a command starts: what is in quotes. Without them Windows tries what stands before each space in
 * turn, so it is the first of those that is a file, else what stands before the first one. */
static WCHAR *program_of(const WCHAR *command) {
    while (*command == L' ') command++;
    BOOL quoted = *command == L'"';
    WCHAR *s = copy_wide(command + quoted);
    if (quoted) {
        s[wcscspn(s, L"\"")] = 0;
        return s;
    }
    for (size_t at = wcscspn(s, L" \t");; at += 1 + wcscspn(s + at + 1, L" \t")) {
        WCHAR was = s[at];
        s[at] = 0;
        WCHAR *ending = joined(s, L".exe", NULL);
        BOOL found = is_file(s) || is_file(ending);
        free(ending);
        if (found) return s;
        s[at] = was;
        if (!was) break;
    }
    s[wcscspn(s, L" \t")] = 0;
    return s;
}

static BOOL starts_this(const WCHAR *command) {
    WCHAR *p = command ? program_of(command) : NULL;
    BOOL same = p && same_path(p, program);
    free(p);
    return same;
}

/* A command at `key`, a name and an icon beside it. */
static LSTATUS put_command(const WCHAR *key, const WCHAR *verb, const WCHAR *name) {
    WCHAR *command = command_line(L" \"%1\""), *icon = joined(program, L",0", NULL), *at = joined(key, verb, NULL), *of_icon = joined(key, L"\\DefaultIcon", NULL);
    LSTATUS s = put_text(key, NULL, name);
    if (!s) s = put_text(of_icon, NULL, icon);
    if (!s) s = put_text(at, NULL, command);
    free(command), free(icon), free(at), free(of_icon);
    return s;
}

/* A name that can be a key: `\` parts keys. */
static BOOL can_be_key(const WCHAR *s) { return *s && wcslen(s) < 200 && !wcspbrk(s, L"\\/ \t\"<>|:*?"); }

/* --- Schemes --- */

static WCHAR *scheme_key(const WCHAR *scheme) { return joined(CLASSES, scheme, NULL); }

/* A value of this user's, else of all users'. */
static WCHAR *of_user_or_all(const WCHAR *key, const WCHAR *name) {
    WCHAR *s = registry_text(key, name), all[1024];
    DWORD size = sizeof all;
    if (!s && RegGetValueW(HKEY_LOCAL_MACHINE, key, name, RRF_RT_REG_SZ, NULL, all, &size) == ERROR_SUCCESS) s = copy_wide(all);
    return s;
}

/* Another app that is there has the scheme, for this user or for all of them. */
static BOOL is_taken(const WCHAR *key) {
    WCHAR *at = joined(key, L"\\shell\\open\\command", NULL), *command = of_user_or_all(at, NULL);
    /* An object that Windows makes opens the links then, whatever the command says. */
    WCHAR *delegate = of_user_or_all(at, L"DelegateExecute");
    WCHAR *owner = registry_text(key, L"BloodApp"), *other = command ? program_of(command) : NULL;
    BOOL ours = (owner && wcscmp(owner, app_id) == 0) || (!delegate && (!command || starts_this(command)));
    BOOL taken = !ours && (delegate || (other && GetFileAttributesW(other) != INVALID_FILE_ATTRIBUTES));
    free(at), free(command), free(delegate), free(owner), free(other);
    return taken;
}

static LSTATUS put_scheme(const WCHAR *scheme) {
    WCHAR *key = scheme_key(scheme), *name = joined(L"URL:", app_name, NULL);
    LSTATUS s = put_command(key, L"\\shell\\open\\command", name);
    if (!s) s = put_text(key, L"URL Protocol", L"");
    if (!s) s = put_text(key, L"BloodApp", app_id);
    free(key), free(name);
    return s;
}

static void drop_scheme(const WCHAR *scheme) {
    WCHAR *key = scheme_key(scheme), *owner = registry_text(key, L"BloodApp");
    if (can_be_key(scheme) && owner && wcscmp(owner, app_id) == 0) { delete_registry_key(key); changed = TRUE; }
    free(key), free(owner);
}

/* --- Kinds of files --- */

static void drop_ending(const WCHAR *ending) {
    WCHAR *key = joined(CLASSES L".", ending, L"\\OpenWithProgids", NULL), *own = joined(app_id, L".", NULL);
    HKEY k;
    if (can_be_key(ending) && RegOpenKeyExW(HKEY_CURRENT_USER, key, 0, KEY_READ | KEY_WRITE, &k) == ERROR_SUCCESS) {
        for (DWORD i = 0;;) {
            WCHAR name[300];
            DWORD n = ARRAYSIZE(name);
            if (RegEnumValueW(k, i, name, &n, NULL, NULL, NULL, NULL) != ERROR_SUCCESS) break;
            if (_wcsnicmp(name, own, wcslen(own)) == 0 && wcsspn(name + wcslen(own), L"0123456789") == wcslen(name + wcslen(own))) {
                RegDeleteValueW(k, name);
                changed = TRUE;
            } else i++;
        }
        RegCloseKey(k);
    }
    free(key), free(own);
}

/* Takes back the app's kinds from the one with this number on. */
static void drop_kinds(int from) {
    for (;; from++) {
        WCHAR number[12];
        _itow(from, number, 10);
        WCHAR *key = joined(CLASSES, app_id, L".", number, NULL), *command = joined(key, L"\\shell\\open\\command", NULL), *is = registry_text(command, NULL);
        if (is) { delete_registry_key(key); changed = TRUE; }
        free(key), free(command), free(is);
        if (!is) return;
    }
}

static WCHAR *folder_key(void) { return joined(CLASSES L"Directory\\shell\\", app_id, NULL); }

static LSTATUS put_folders(BOOL on) {
    WCHAR *key = folder_key(), *at = joined(key, L"\\command", NULL), *is = registry_text(at, NULL), *title = joined(L"Open with ", app_name, NULL), *command = command_line(L" \"%1\""), *icon = joined(program, L",0", NULL);
    LSTATUS s = ERROR_SUCCESS;
    if (on) {
        s = put_text(key, NULL, title);
        if (!s) s = put_text(key, L"Icon", icon);
        if (!s) s = put_text(at, NULL, command);
    } else if (starts_this(is)) { delete_registry_key(key); changed = TRUE; }
    free(key), free(at), free(is), free(title), free(command), free(icon);
    return s;
}

/* --- What was written --- */

static WCHAR *own_key(void) { return joined(CLASSES, app_id, NULL); }

/* Calls `drop` for each name of a list with `;` in between that is not in `kept`. */
static void drop_missing(const WCHAR *name, const WCHAR *kept, void (*drop)(const WCHAR *)) {
    WCHAR *key = own_key(), *all = registry_text(key, name);
    for (WCHAR *at = all; at && *at;) {
        size_t n = wcscspn(at, L";");
        WCHAR *next = at[n] ? at + n + 1 : at + n;
        at[n] = 0;
        WCHAR *marked = joined(L";", at, L";", NULL), *in = joined(L";", kept, NULL);
        if (*at && !wcsstr(in, marked)) drop(at);
        free(marked), free(in);
        at = next;
    }
    free(key), free(all);
}

static void add_name(WCHAR **list, const WCHAR *name) {
    WCHAR *more = joined(*list, name, L";", NULL);
    CharLowerW(more);
    free(*list);
    *list = more;
}

/* What the app opens: texts of schemes; a count and so many kinds of files, each text name, texts of endings, flag
 * folders. Tells only what does not work. */
void links_ask(const char *tag, In *in) {
    WCHAR **schemes = in_wides(in), *taken = NULL, *all_schemes = copy_wide(L""), *endings = copy_wide(L"");
    LSTATUS s = ERROR_SUCCESS;
    BOOL folders = FALSE;
    changed = FALSE;
    /* In a package its manifest says all this. */
    if (is_package() || !can_be_key(app_id)) {
        if (!is_package() && *schemes) failed(tag, BN_NO_INVALID, "the app's id cannot name a key of the registry");
        else done(tag);
        goto end;
    }
    for (WCHAR **one = schemes; *one && !s; one++) {
        WCHAR *key = scheme_key(*one);
        if (!can_be_key(*one)) { free(key); continue; }
        if (is_taken(key)) { free(taken); taken = copy_wide(*one); }
        else {
            s = put_scheme(*one);
            add_name(&all_schemes, *one);
        }
        free(key);
    }
    int number = 0;
    for (uint32_t left = in_u32(in); left > 0 && in->at < in->end && !s; left--) {
        WCHAR *name = in_wide(in), **kinds = in_wides(in), digits[12];
        BOOL folder = in_u8(in);
        folders |= folder;
        if (*kinds) {
            _itow(++number, digits, 10);
            WCHAR *of = joined(app_id, L".", digits, NULL), *key = joined(CLASSES, of, NULL);
            s = put_command(key, L"\\shell\\open\\command", name);
            for (WCHAR **k = kinds; *k && !s; k++) {
                if (!can_be_key(*k)) continue;
                WCHAR *list = joined(CLASSES L".", *k, L"\\OpenWithProgids", NULL);
                s = put_text(list, of, L"");
                add_name(&endings, *k);
                free(list);
            }
            free(of), free(key);
        }
        free(name);
        free_wides(kinds);
    }
    if (!s) s = put_folders(folders);
    if (!s) {
        WCHAR *key = own_key();
        /* An app that no longer opens something leaves nothing behind. */
        drop_missing(L"BloodSchemes", all_schemes, drop_scheme);
        drop_missing(L"BloodEndings", endings, drop_ending);
        drop_kinds(number + 1);
        if (*all_schemes || *endings) {
            s = put_text(key, L"BloodSchemes", all_schemes);
            if (!s) s = put_text(key, L"BloodEndings", endings);
        } else delete_registry_key(key);
        free(key);
    }
    if (changed) SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, NULL, NULL);
    if (s) failed_with(tag, HRESULT_FROM_WIN32((DWORD)s));
    else if (taken) {
        char *t = narrow(taken);
        failed(tag, BN_NO_DENIED, "another app opens `%s:` links here", t);
        free(t);
    } else done(tag);
end:
    free(taken), free(all_schemes), free(endings);
    free_wides(schemes);
}

/* --- Starting at login --- */

void autostart_ask(const char *tag, In *in) {
    enum { ASK, OFF, ON };
    uint8_t set = in_u8(in), mark[32] = {0};
    DWORD size = sizeof mark;
    WCHAR *command = command_line(L""), *now = registry_text(RUN, app_id);
    LSTATUS s = ERROR_SUCCESS;
    if (is_package()) { failed(tag, BN_NO_UNAVAILABLE, "an app from a package starts at login only if the package says so"); goto end; }
    if (!*app_id || !*program) { failed(tag, BN_NO_INVALID, "an app without an id cannot start at login"); goto end; }
    if (set == ON && wcslen(command) > MOST_COMMAND) { failed(tag, BN_NO_INVALID, "Windows starts nothing at login whose path is longer than %d characters", MOST_COMMAND); goto end; }
    if (set == ON && (!now || wcscmp(now, command) != 0)) s = set_registry_text(RUN, app_id, command);
    /* One that starts another copy of the app stays. */
    if (set == OFF && starts_this(now)) s = RegDeleteKeyValueW(HKEY_CURRENT_USER, RUN, app_id);
    if (s) { failed_with(tag, HRESULT_FROM_WIN32((DWORD)s)); goto end; }
    BOOL on = set == ON || (set == ASK && starts_this(now)), waits = FALSE;
    /* Windows' settings leave the command and note here that the user switched it off: only they can take that back. */
    if (on && RegGetValueW(HKEY_CURRENT_USER, APPROVED, app_id, RRF_RT_REG_BINARY, NULL, mark, &size) == ERROR_SUCCESS && size && mark[0] & 1) {
        on = FALSE, waits = TRUE;
        if (set == ON) { failed(tag, BN_NO_DENIED, "the user switched this off in the settings of Windows, under Startup apps"); goto end; }
    }
    Out o = event(8, tag); /* Autostart in system/wire.blood */
    out_u8(&o, on);
    out_u8(&o, waits);
    tell(&o);
end:
    free(command), free(now);
}

/* --- For an uninstaller --- */

void forget_app(void) {
    WCHAR *now = registry_text(RUN, app_id), *key = own_key();
    if (starts_this(now)) RegDeleteKeyValueW(HKEY_CURRENT_USER, RUN, app_id);
    if (can_be_key(app_id)) {
        drop_missing(L"BloodSchemes", L"", drop_scheme);
        drop_missing(L"BloodEndings", L"", drop_ending);
        drop_kinds(1);
        put_folders(FALSE);
        delete_registry_key(key);
        notices_forget();
        SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, NULL, NULL);
    }
    free(now), free(key);
}
