/* Ported from nsh crates/nsh-platform-windows/src/{app,linking,session}.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
 * Bytes and texts, the window that nobody sees, starting once, and who answers what. */
#include "windows_host.h"
#include <shellapi.h>
#include <shobjidl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

WCHAR *app_id, *app_name, *program;
HWND helper;

/* --- Texts --- */

void *alloc(size_t n) {
    void *p = calloc(1, n ? n : 1);
    if (!p) abort();
    return p;
}

char *copy_text(const char *s) {
    size_t n = strlen(s) + 1;
    return memcpy(alloc(n), s, n);
}
WCHAR *copy_wide(const WCHAR *s) {
    size_t n = (wcslen(s) + 1) * sizeof *s;
    return memcpy(alloc(n), s, n);
}

static WCHAR *wide_part(const char *s, size_t len) {
    int n = len ? MultiByteToWideChar(CP_UTF8, 0, s, (int)len, NULL, 0) : 0;
    WCHAR *w = alloc(((size_t)n + 1) * sizeof *w);
    if (n) MultiByteToWideChar(CP_UTF8, 0, s, (int)len, w, n);
    /* A text ends at a zero here. A path that was cut there would name another file. */
    for (int i = 0; i < n; i++) if (!w[i]) w[i] = 0xfffd;
    return w;
}
WCHAR *wide(const char *s) { return wide_part(s, strlen(s)); }

char *narrow(const WCHAR *s) {
    int len = (int)wcslen(s), n = len ? WideCharToMultiByte(CP_UTF8, 0, s, len, NULL, 0, NULL, NULL) : 0;
    char *t = alloc((size_t)n + 1);
    if (n) WideCharToMultiByte(CP_UTF8, 0, s, len, t, n, NULL, NULL);
    return t;
}

WCHAR *joined(const WCHAR *a, ...) {
    size_t n = 1;
    va_list all;
    va_start(all, a);
    for (const WCHAR *s = a; s; s = va_arg(all, const WCHAR *)) n += wcslen(s);
    va_end(all);
    WCHAR *out = alloc(n * sizeof *out);
    va_start(all, a);
    for (const WCHAR *s = a; s; s = va_arg(all, const WCHAR *)) wcscat(out, s);
    va_end(all);
    return out;
}

/* --- Bytes --- */

uint8_t in_u8(In *in) { return in->at < in->end ? *in->at++ : 0; }

uint32_t in_u32(In *in) {
    uint32_t x = 0;
    if (in->end - in->at < 4) {
        in->at = in->end;
        return 0;
    }
    memcpy(&x, in->at, 4);
    in->at += 4;
    return x;
}

double in_f64(In *in) {
    uint64_t bits = in_u32(in);
    bits |= (uint64_t)in_u32(in) << 32;
    double x;
    memcpy(&x, &bits, 8);
    return x;
}

const uint8_t *in_part(In *in, size_t *len) {
    *len = in_u32(in);
    if (*len > (size_t)(in->end - in->at)) *len = (size_t)(in->end - in->at);
    const uint8_t *from = in->at;
    in->at += *len;
    return from;
}

char *in_text(In *in) {
    WCHAR *w = in_wide(in);
    char *s = narrow(w);
    free(w);
    return s;
}
WCHAR *in_wide(In *in) {
    size_t len;
    const char *from = (const char *)in_part(in, &len);
    return wide_part(from, len);
}
WCHAR **in_wides(In *in) {
    uint32_t left = in_u32(in), n = 0;
    WCHAR **all = alloc(sizeof *all);
    for (; left > 0 && in->at < in->end; left--) {
        all = realloc(all, (n + 2) * sizeof *all);
        if (!all) abort();
        all[n++] = in_wide(in);
        all[n] = NULL;
    }
    return all;
}
void free_wides(WCHAR **all) {
    for (WCHAR **s = all; s && *s; s++) free(*s);
    free(all);
}

static void put(Out *o, const void *bytes, size_t len) {
    if (o->len + len > o->room) {
        o->room = (o->len + len) * 2 + 32;
        o->p = realloc(o->p, o->room);
        if (!o->p) abort();
    }
    if (len) memcpy(o->p + o->len, bytes, len);
    o->len += len;
}
Out event(uint8_t kind, const char *tag) {
    Out o = {NULL, 0, 0};
    out_u8(&o, kind);
    out_text(&o, tag);
    return o;
}
void out_u8(Out *o, uint8_t x) { put(o, &x, 1); }
void out_u32(Out *o, uint32_t x) { put(o, &x, 4); }
void out_f64(Out *o, double x) { put(o, &x, 8); }
void out_bytes(Out *o, const void *bytes, size_t len) {
    out_u32(o, (uint32_t)len);
    put(o, bytes, len);
}
void out_text(Out *o, const char *text) { out_bytes(o, text, strlen(text)); }
void out_wide(Out *o, const WCHAR *text) {
    char *s = narrow(text);
    out_text(o, s);
    free(s);
}
void out_rect(Out *o, const double r[4]) {
    for (int i = 0; i < 4; i++) out_f64(o, r[i]);
}

void tell(Out *o) {
    bn_post((const uint8_t *)"system", 6, o->p, o->len);
    free(o->p);
    o->p = NULL;
}
void done(const char *tag) {
    Out o = event(BN_TELL_DONE, tag);
    tell(&o);
}
void failed(const char *tag, uint8_t reason, const char *format, ...) {
    char why[1000];
    va_list args;
    va_start(args, format);
    vsnprintf(why, sizeof why, format, args);
    va_end(args);
    Out o = event(BN_TELL_FAILED, tag);
    out_u8(&o, reason);
    out_text(&o, why);
    tell(&o);
}

static uint8_t reason_of(HRESULT hr) {
    switch (HRESULT_FACILITY(hr) == FACILITY_WIN32 ? (DWORD)HRESULT_CODE(hr) : 0) {
    case ERROR_FILE_NOT_FOUND: case ERROR_PATH_NOT_FOUND: case ERROR_BAD_NETPATH: case ERROR_NOT_FOUND: return BN_NO_MISSING;
    case ERROR_ACCESS_DENIED: case ERROR_CANCELLED: case ERROR_SHARING_VIOLATION: case ERROR_WRITE_PROTECT: return BN_NO_DENIED;
    case ERROR_NOT_SUPPORTED: case ERROR_NO_ASSOCIATION: case ERROR_CALL_NOT_IMPLEMENTED: case ERROR_MOD_NOT_FOUND: case ERROR_PROC_NOT_FOUND: return BN_NO_UNAVAILABLE;
    case ERROR_INVALID_NAME: case ERROR_BAD_PATHNAME: case ERROR_FILENAME_EXCED_RANGE: return BN_NO_INVALID;
    default: return hr == E_NOTIMPL || hr == REGDB_E_CLASSNOTREG || hr == E_NOINTERFACE ? BN_NO_UNAVAILABLE : hr == E_INVALIDARG ? BN_NO_INVALID : BN_NO_BROKEN;
    }
}

void failed_with(const char *tag, HRESULT hr) {
    WCHAR text[500] = L"";
    DWORD n = FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, NULL, (DWORD)hr, 0, text, ARRAYSIZE(text), NULL);
    while (n && (text[n - 1] <= L' ' || text[n - 1] == L'.')) text[--n] = 0;
    char *why = narrow(text);
    if (*why) failed(tag, reason_of(hr), "%s", why);
    else failed(tag, reason_of(hr), "Windows says 0x%08lx", (unsigned long)hr);
    free(why);
}

/* --- Threads and libraries --- */

typedef struct {
    Job job;
    uint8_t kind;
    char *tag;
    uint8_t *bytes;
    size_t len;
    HWND owner;
} Work;

static DWORD WINAPI work(void *arg) {
    Work *w = arg;
    In in = {w->bytes, w->bytes + w->len};
    HRESULT hr = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    w->job(w->kind, w->tag, &in, w->owner);
    if (SUCCEEDED(hr)) CoUninitialize();
    free(w->tag);
    free(w->bytes);
    free(w);
    return 0;
}

void on_thread(Job job, uint8_t kind, const char *tag, const In *in) {
    HWND owner = bn_window();
    Work *w = alloc(sizeof *w);
    *w = (Work){job, kind, copy_text(tag), alloc((size_t)(in->end - in->at)), (size_t)(in->end - in->at), owner && IsWindowVisible(owner) ? owner : NULL};
    if (w->len) memcpy(w->bytes, in->at, w->len);
    HANDLE t = CreateThread(NULL, 0, work, w, 0, NULL);
    if (t) CloseHandle(t);
    else work(w);
}

FARPROC of_library(const WCHAR *library, const char *name) {
    HMODULE m = LoadLibraryExW(library, NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    return m ? GetProcAddress(m, name) : NULL;
}

BOOL is_package(void) {
    LONG(WINAPI *get)(UINT32 *, WCHAR *);
    UINT32 n = 0;
    FARPROC p = of_library(L"kernel32.dll", "GetCurrentPackageFullName");
    memcpy(&get, &p, sizeof get);
    return get && get(&n, NULL) == ERROR_INSUFFICIENT_BUFFER;
}

/* --- The registry --- */

WCHAR *registry_text(const WCHAR *key, const WCHAR *name) {
    DWORD size = 0;
    if (RegGetValueW(HKEY_CURRENT_USER, key, name, RRF_RT_REG_SZ, NULL, NULL, &size) != ERROR_SUCCESS) return NULL;
    WCHAR *s = alloc(size + 2 * sizeof *s);
    if (RegGetValueW(HKEY_CURRENT_USER, key, name, RRF_RT_REG_SZ, NULL, s, &size) == ERROR_SUCCESS) return s;
    free(s);
    return NULL;
}
LSTATUS set_registry_text(const WCHAR *key, const WCHAR *name, const WCHAR *text) {
    return RegSetKeyValueW(HKEY_CURRENT_USER, key, name, REG_SZ, text, (DWORD)((wcslen(text) + 1) * sizeof *text));
}
void delete_registry_key(const WCHAR *key) { RegDeleteTreeW(HKEY_CURRENT_USER, key); }

/* --- The window that nobody sees --- */

static UINT taskbar_made;

static LRESULT CALLBACK helper_proc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    if (taskbar_made && msg == taskbar_made) { tray_again(); return 0; }
    switch (msg) {
    case WM_COPYDATA: return received((const COPYDATASTRUCT *)lp);
    case WM_HOTKEY: shortcut_pressed((int)wp); return 0;
    case MSG_TRAY: tray_message(wp, lp); return 0;
    case MSG_MENU: tray_menu((UINT)wp); return 0;
    case WM_TIMER:
        KillTimer(w, wp);
        if (wp == TIMER_REST) window_rests();
        if (wp == TIMER_DISPLAYS) tell_displays();
        if (wp == TIMER_TRAY) tray_retry();
        return 0;
    case WM_SETTINGCHANGE: case WM_THEMECHANGED: case WM_DISPLAYCHANGE: case WM_DPICHANGED: tray_colors(); break;
    /* A menu runs a loop of its own. The app's window knows how to let the app go on meanwhile. */
    case WM_ENTERMENULOOP: case WM_EXITMENULOOP: if (bn_window()) SendMessageW(bn_window(), msg, wp, lp); break;
    /* The session ends with the app's window, which is asked. */
    case WM_CLOSE: return 0;
    default: break;
    }
    return DefWindowProcW(w, msg, wp, lp);
}

static void make_helper(void) {
    if (helper) return;
    WNDCLASSW c = {.lpfnWndProc = helper_proc, .hInstance = GetModuleHandleW(NULL), .lpszClassName = L"BloodSystem"};
    RegisterClassW(&c);
    /* Not one for messages alone: those hear nothing that Windows tells to all. */
    helper = CreateWindowExW(WS_EX_TOOLWINDOW, c.lpszClassName, app_id, WS_POPUP, 0, 0, 0, 0, NULL, NULL, c.hInstance, NULL);
    taskbar_made = RegisterWindowMessageW(L"TaskbarCreated");
    /* Also if the app has more rights than the taskbar. */
    if (helper) ChangeWindowMessageFilterEx(helper, taskbar_made, MSGFLT_ALLOW, NULL);
}

/* --- Starting --- */

enum { LAUNCH = 0x424c4431, MOST_WAITS = 50, WAIT_MS = 100 };
static HANDLE only_one;

/* Posts what another start of the app wants from this one. */
BOOL received(const COPYDATASTRUCT *data) {
    if (!data || data->dwData != LAUNCH || !data->lpData) return FALSE;
    /* What another program sends may be anything: it is read like a request, and written anew. */
    In in = {data->lpData, (const uint8_t *)data->lpData + data->cbData};
    WCHAR **args = in_wides(&in);
    WCHAR *folder = in_wide(&in);
    uint32_t n = 0;
    while (args[n]) n++;
    Out o = event(BN_TELL_LAUNCHED, "");
    out_u32(&o, n);
    for (uint32_t i = 0; i < n; i++) out_wide(&o, args[i]);
    out_u8(&o, *folder != 0);
    if (*folder) out_wide(&o, folder);
    tell(&o);
    free_wides(args);
    free(folder);
    bn_reopened();
    bn_show_window(TRUE);
    return TRUE;
}

/* Hands the arguments to the one that runs. It may still be opening its window. */
static BOOL hand_over(const uint8_t *args, size_t len) {
    Out o = {NULL, 0, 0};
    WCHAR folder[MAX_PATH * 4] = L"";
    GetCurrentDirectoryW(ARRAYSIZE(folder), folder);
    put(&o, args, len);
    out_wide(&o, folder);
    COPYDATASTRUCT data = {LAUNCH, (DWORD)o.len, o.p};
    DWORD_PTR took = FALSE;
    for (int i = 0; i < MOST_WAITS && !took; i++) {
        HWND other = FindWindowW(L"BloodSystem", app_id);
        if (i) Sleep(WAIT_MS);
        if (!other) continue;
        DWORD process = 0;
        GetWindowThreadProcessId(other, &process);
        /* Only the program that the user started may let another one come to the front. */
        AllowSetForegroundWindow(process);
        if (!SendMessageTimeoutW(other, WM_COPYDATA, 0, (LPARAM)&data, SMTO_ABORTIFHUNG, 5000, &took)) break;
    }
    free(o.p);
    return took != FALSE;
}

BOOL start_once(uint32_t single, const uint8_t *args, size_t args_len) {
    WCHAR *name = joined(L"Local\\blood-app-", app_id, NULL);
    for (WCHAR *c = name + 6; *c; c++) if (*c == L'\\') *c = L'_';
    /* See `instance_of` in system/app.blood. */
    if (single && !only_one) only_one = CreateMutexW(NULL, FALSE, name);
    BOOL other = single && only_one && GetLastError() == ERROR_ALREADY_EXISTS;
    free(name);
    if (!other || single == 4 || !hand_over(args, args_len)) return TRUE;
    CloseHandle(only_one);
    only_one = NULL;
    return FALSE;
}

static WCHAR *program_path(void) {
    for (DWORD room = MAX_PATH; room < 1u << 16; room *= 2) {
        WCHAR *s = alloc(room * sizeof *s);
        DWORD n = GetModuleFileNameW(NULL, s, room);
        if (n && n < room) return s;
        free(s);
    }
    return copy_wide(L"");
}

/* As packages/appdata/windows_notifications.blood says it to uninstallers. */
static BOOL has_forget(const uint8_t *args, size_t len) {
    In in = {args, args + len};
    WCHAR **all = in_wides(&in);
    /* Only alone. A link may hold a quote, and what follows it would be arguments of their own: nobody who can give
     * the app a link may make it take itself out of the registry. */
    BOOL found = all[0] && !all[1] && wcscmp(all[0], L"--nsh-unregister") == 0;
    free_wides(all);
    return found;
}

uint32_t bn_sys_start(const uint8_t *id, size_t id_len, const uint8_t *name, size_t name_len, uint32_t single,
                      const uint8_t *args, size_t args_len) {
    free(app_id);
    free(app_name);
    free(program);
    app_id = wide_part((const char *)id, id_len);
    app_name = wide_part((const char *)name, name_len);
    program = program_path();
    if (has_forget(args, args_len)) {
        forget_app();
        return 0;
    }
    if (!start_once(single, args, args_len)) return 0;
    /* A program with a manifest has decided this itself. The displays are asked for before the window. */
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    /* The taskbar puts the windows with this name together, and notifications go by it. A package has one. */
    if (!is_package() && *app_id) SetCurrentProcessExplicitAppUserModelID(app_id);
    OleInitialize(NULL);
    make_helper();
    notices_start();
    return 1;
}

uint32_t bn_sys_opens(const uint8_t *kind, size_t len) { return (void)kind, (void)len, 0; }
void bn_sys_refresh(const uint8_t *folder, size_t len) { (void)folder, (void)len; }

/* --- Requests --- */

void bn_sys_ask(const uint8_t *bytes, size_t len) {
    In in = {bytes, bytes + len};
    uint8_t kind = in_u8(&in);
    char *tag = in_text(&in);
    switch (kind) {
    case BN_ASK_OPEN: case BN_ASK_SAVE: case BN_ASK_OPEN_PATH: case BN_ASK_REVEAL: case BN_ASK_TRASH: case BN_ASK_OPEN_URL:
        on_thread(files_job, kind, tag, &in);
        break;
    case BN_ASK_ALERT: alert_start(kind, tag, &in); break;
    case BN_ASK_CLOSE_ALERT: alert_close(tag); break;
    case BN_ASK_COPY: case BN_ASK_COPY_IMAGE: case BN_ASK_COPY_FILES: case BN_ASK_PASTE: case BN_ASK_PASTE_IMAGE:
    case BN_ASK_PASTE_FILES: case BN_ASK_HAS_TEXT: case BN_ASK_HAS_IMAGE: case BN_ASK_COPY_DATA: case BN_ASK_PASTE_DATA:
        clipboard_ask(kind, tag, &in);
        break;
    case BN_ASK_NOTIFY: case BN_ASK_WITHDRAW: case BN_ASK_WITHDRAW_ALL: case BN_ASK_MAY_NOTIFY: notices_ask(kind, tag, &in); break;
    case BN_ASK_BADGE: case BN_ASK_PROGRESS: case BN_ASK_ATTENTION: taskbar_ask(kind, tag, &in); break;
    case BN_ASK_TRAY: case BN_ASK_NO_TRAY: tray_ask(kind, tag, &in); break;
    case BN_ASK_SHORTCUT: case BN_ASK_NO_SHORTCUT: shortcuts_ask(kind, tag, &in); break;
    case BN_ASK_KEEP_AWAKE: case BN_ASK_LET_SLEEP: awake_ask(kind, tag, &in); break;
    case BN_ASK_RECENT: on_thread(recent_job, kind, tag, &in); break;
    case BN_ASK_WINDOW: case BN_ASK_WINDOW_CHANGE: window_ask(kind, tag, &in); break;
    case BN_ASK_MEDIA: media_ask(tag, &in); break;
    case BN_ASK_COLOR: on_thread(color_job, kind, tag, &in); break;
    case BN_ASK_AUTOSTART: autostart_ask(tag, &in); break;
    case BN_ASK_LINKS: links_ask(tag, &in); break;
    case BN_ASK_MENU_BAR: failed(tag, BN_NO_UNAVAILABLE, "Windows has no menu bar outside of windows"); break;
    case BN_ASK_SHARE: failed(tag, BN_NO_UNAVAILABLE, "this version of the package cannot open the share sheet of Windows"); break;
    case BN_ASK_HANDOFF: failed(tag, BN_NO_UNAVAILABLE, "Windows cannot hand an address to another device"); break;
    case BN_ASK_DOCK_MENU: failed(tag, BN_NO_UNAVAILABLE, "the taskbar takes no menu from an app that runs"); break;
    default: failed(tag, BN_NO_UNAVAILABLE, "this version of the package cannot do that"); break;
    }
    free(tag);
}

void bn_sys_settled(uint32_t waiting) {
    if (!waiting) tray_settled();
}

void bn_sys_stop(void) {
    window_stop();
    media_stop();
    notices_stop();
    tray_stop();
    shortcuts_stop();
    awake_stop();
    if (helper) DestroyWindow(helper);
    helper = NULL;
    /* So that the next start opens a window. */
    if (only_one) CloseHandle(only_one);
    only_one = NULL;
    OleUninitialize();
}
