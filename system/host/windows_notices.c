/* Ported from nsh crates/nsh-platform-windows/src/notifications.rs and crates/nsh-core/src/notifications.rs (Apache-2.0,
 * Copyright 2026 Longbridge), changed.
 * Notifications, through Windows.UI.Notifications. An app that did not come as a package tells Windows its name and the
 * class that hears of presses in the registry, the first time it shows one. Windows also starts the app for a press on one
 * that an earlier run left. */
#include "windows_host.h"
#include <roapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CALL STDMETHODCALLTYPE
#define GROUP L"blood"

/* --- WinRT --- */

static struct {
    BOOL looked;
    HRESULT(WINAPI *make)(const WCHAR *, UINT32, void **);
    HRESULT(WINAPI *drop)(void *);
    HRESULT(WINAPI *find)(void *, REFIID, void **);
    HRESULT(WINAPI *create)(void *, Object **);
} rt;

static BOOL load(void) {
    if (!rt.looked) {
        static const char *const names[] = {"WindowsCreateString", "WindowsDeleteString", "RoGetActivationFactory", "RoActivateInstance"};
        void *const to[] = {&rt.make, &rt.drop, &rt.find, &rt.create};
        BOOL all = TRUE;
        rt.looked = TRUE;
        for (size_t i = 0; i < ARRAYSIZE(names); i++) {
            FARPROC p = of_library(L"combase.dll", names[i]);
            memcpy(to[i], &p, sizeof p);
            all &= p != NULL;
        }
        if (!all) rt.make = NULL;
    }
    return rt.make != NULL;
}

void *rt_text(const WCHAR *text) {
    void *s = NULL;
    if (load()) rt.make(text, (UINT32)wcslen(text), &s);
    return s;
}
void rt_drop(void *text) { if (text) rt.drop(text); }

HRESULT rt_class(const WCHAR *name, REFIID id, void **out) {
    void *s = rt_text(name);
    HRESULT hr = s ? rt.find(s, id, out) : E_NOTIMPL;
    rt_drop(s);
    return hr;
}
HRESULT rt_new(const WCHAR *name, REFIID id, void **out) {
    Object *o = NULL;
    void *s = rt_text(name);
    HRESULT hr = s ? rt.create(s, &o) : E_NOTIMPL;
    rt_drop(s);
    if (SUCCEEDED(hr)) hr = o->v->QueryInterface(o, id, out);
    DROP(o);
    return hr;
}

static const GUID id_unknown = {0, 0, 0, {0xc0, 0, 0, 0, 0, 0, 0, 0x46}}, id_agile = {0x94ea2b94, 0xe9cc, 0x49e0, {0xc0, 0xff, 0xee, 0x64, 0xca, 0x8f, 0x5b, 0x90}};

typedef struct {
    const void *v;
    LONG count;
    const GUID *id;
    void (*heard)(void *data, Object *args);
    void (*end)(void *data);
    void *data;
} Handler;

static HRESULT CALL handler_query(Object *o, REFIID id, void **out) {
    Handler *h = (Handler *)(void *)o;
    BOOL ok = IsEqualIID(id, &id_unknown) || IsEqualIID(id, &id_agile) || IsEqualIID(id, h->id);
    *out = ok ? o : NULL;
    if (ok) InterlockedIncrement(&h->count);
    return ok ? S_OK : E_NOINTERFACE;
}
static ULONG CALL handler_hold(Object *o) { return (ULONG)InterlockedIncrement(&((Handler *)(void *)o)->count); }
static ULONG CALL handler_release(Object *o) {
    Handler *h = (Handler *)(void *)o;
    LONG n = InterlockedDecrement(&h->count);
    if (!n) { h->end(h->data); free(h); }
    return (ULONG)n;
}
static HRESULT CALL handler_invoke(Object *o, Object *sender, Object *args) {
    Handler *h = (Handler *)(void *)o;
    (void)sender;
    h->heard(h->data, args);
    return S_OK;
}

Object *rt_handler(const GUID *id, void (*heard)(void *, Object *), void (*end)(void *), void *data) {
    static const struct {
        ObjectVtbl unknown;
        HRESULT(CALL *Invoke)(Object *, Object *, Object *);
    } calls = {{handler_query, handler_hold, handler_release}, handler_invoke};
    Handler *h = alloc(sizeof *h);
    *h = (Handler){&calls, 1, id, heard, end, data};
    return (Object *)(void *)h;
}

/* The interfaces of Windows.UI.Notifications and Windows.Data.Xml.Dom, with the methods in use by name. */
#define INSPECTABLE ObjectVtbl unknown; void *inspect[3]
#define SLOTS(name, n) void *name[n]
typedef struct Manager Manager;
struct Manager { const struct { INSPECTABLE; HRESULT(CALL *CreateToastNotifier)(Manager *, Object **); HRESULT(CALL *CreateToastNotifierWithId)(Manager *, void *, Object **); } *v; };
typedef struct Manager2 Manager2;
struct Manager2 { const struct { INSPECTABLE; HRESULT(CALL *get_History)(Manager2 *, Object **); } *v; };
typedef struct History History;
struct History { const struct { INSPECTABLE; SLOTS(a, 1); HRESULT(CALL *RemoveGroupWithId)(History *, void *, void *); HRESULT(CALL *RemoveGroupedTagWithId)(History *, void *, void *, void *); } *v; };
typedef struct Toast Toast;
struct Toast { const struct { INSPECTABLE; SLOTS(a, 3); HRESULT(CALL *add_Dismissed)(Toast *, Object *, INT64 *); } *v; };
typedef struct Toast2 Toast2;
struct Toast2 { const struct { INSPECTABLE; HRESULT(CALL *put_Tag)(Toast2 *, void *); SLOTS(a, 1); HRESULT(CALL *put_Group)(Toast2 *, void *); } *v; };
typedef struct Notifier Notifier;
struct Notifier { const struct { INSPECTABLE; HRESULT(CALL *Show)(Notifier *, Toast *); SLOTS(a, 1); HRESULT(CALL *get_Setting)(Notifier *, int *); } *v; };
typedef struct Factory Factory;
struct Factory { const struct { INSPECTABLE; HRESULT(CALL *CreateToastNotification)(Factory *, Object *, Toast **); } *v; };
typedef struct Page Page;
struct Page { const struct { INSPECTABLE; HRESULT(CALL *LoadXml)(Page *, void *); } *v; };
typedef struct Dismissed Dismissed;
struct Dismissed { const struct { INSPECTABLE; HRESULT(CALL *get_Reason)(Dismissed *, int *); } *v; };

static const GUID id_manager = {0x50ac103f, 0xd235, 0x4598, {0xbb, 0xef, 0x98, 0xfe, 0x4d, 0x1a, 0x3a, 0xd4}};
static const GUID id_manager2 = {0x7ab93c52, 0x0e48, 0x4750, {0xba, 0x9d, 0x1a, 0x41, 0x13, 0x98, 0x18, 0x47}};
static const GUID id_factory = {0x04124b20, 0x82c6, 0x4229, {0xb1, 0x09, 0xfd, 0x9e, 0xd4, 0x66, 0x2b, 0x53}};
static const GUID id_toast2 = {0x9dfb9fd1, 0x143a, 0x490e, {0x90, 0xbf, 0xb9, 0xfb, 0xa7, 0x13, 0x2d, 0xe7}};
static const GUID id_page = {0xf7f3a506, 0x1e87, 0x42d6, {0xbc, 0xfb, 0xb8, 0xc8, 0x09, 0xfa, 0x54, 0x94}};
static const GUID id_page_io = {0x6cd0e74e, 0xee65, 0x4489, {0x9e, 0xbf, 0xca, 0x43, 0xe8, 0x7b, 0xa6, 0x37}};
static const GUID id_dismissed_args = {0x3f89d935, 0xd9cb, 0x4538, {0xa0, 0xf0, 0xff, 0xe7, 0x65, 0x99, 0x38, 0xf8}};
/* TypedEventHandler<ToastNotification, ToastDismissedEventArgs> */
static const GUID id_on_dismissed = {0x61c2402f, 0x0ed0, 0x5a18, {0xab, 0x69, 0x59, 0xf4, 0xaa, 0x99, 0xa3, 0x68}};
#define MANAGER L"Windows.UI.Notifications.ToastNotificationManager"

/* --- What Windows knows of the app --- */

/* The class of the app, as packages/appdata/windows_notifications.blood makes it from the id: the hash FNV-1a of 128
 * bits, with the marks of a random class. */
static GUID class_of(const WCHAR *id) {
    uint64_t hi = 0x6c62272e07bb0142u, lo = 0x62b821756295c58du;
    char *name = narrow(id), named[24] = "nsh.notifications:";
    for (int part = 0; part < 2; part++) {
        for (const char *c = part ? name : named; *c; c++) {
            lo ^= (uint8_t)*c;
            /* Times 2^88 + 0x13b. */
            uint64_t low = (lo & 0xffffffff) * 0x13b, high = (lo >> 32) * 0x13b + (low >> 32);
            hi = hi * 0x13b + (high >> 32) + (lo << 24);
            lo = high << 32 | (low & 0xffffffff);
        }
    }
    free(name);
    hi = (hi & 0xffffffffffff0fffu) | 0x4000;
    lo = (lo & 0x3fffffffffffffffu) | 0x8000000000000000u;
    GUID g = {(ULONG)(hi >> 32), (USHORT)(hi >> 16), (USHORT)hi, {0}};
    for (int i = 0; i < 8; i++) g.Data4[i] = (BYTE)(lo >> (56 - 8 * i));
    return g;
}

static WCHAR *app_key(void) { return joined(L"Software\\Classes\\AppUserModelId\\", app_id, NULL); }
static WCHAR *class_key(WCHAR name[40]) {
    GUID g = class_of(app_id);
    StringFromGUID2(&g, name, 40);
    return joined(L"Software\\Classes\\CLSID\\", name, NULL);
}

/* A picture beside the program, for the notifications. */
static WCHAR *icon_path(void) {
    WCHAR *folder = copy_wide(program), *end = wcsrchr(folder, L'\\'), *found = NULL;
    const WCHAR *const names[] = {app_id, L"icon"};
    if (end) *end = 0;
    for (int i = 0; i < 2 && !found; i++) {
        found = joined(folder, L"\\", names[i], L".png", NULL);
        if (GetFileAttributesW(found) == INVALID_FILE_ATTRIBUTES) { free(found); found = NULL; }
    }
    free(folder);
    return found ? found : copy_wide(L"");
}

static LSTATUS introduce(void) {
    static BOOL done_once;
    WCHAR class_name[40];
    if (done_once || is_package()) return ERROR_SUCCESS;
    WCHAR *app = app_key(), *of_class = class_key(class_name), *server = joined(of_class, L"\\LocalServer32", NULL), *command = joined(L"\"", program, L"\" -ToastActivated", NULL), *icon = icon_path();
    LSTATUS s = set_registry_text(app, L"DisplayName", app_name);
    if (!s) s = set_registry_text(app, L"IconUri", icon);
    if (!s) s = set_registry_text(app, L"CustomActivator", class_name);
    if (!s) s = set_registry_text(server, NULL, command);
    free(app), free(of_class), free(server), free(command), free(icon);
    done_once = !s;
    return s;
}

void notices_forget(void) {
    WCHAR class_name[40], *app = app_key(), *of_class = class_key(class_name);
    delete_registry_key(app);
    delete_registry_key(of_class);
    free(app), free(of_class);
}

/* --- Presses --- */

/* A tag or a button's id can be anything, what comes back from Windows cannot: so they are written as numbers. */
static WCHAR *hex(const char *s) {
    size_t n = strlen(s);
    WCHAR *out = alloc((n * 2 + 1) * sizeof *out);
    for (size_t i = 0; i < n; i++) swprintf(out + i * 2, 3, L"%02x", (unsigned)(uint8_t)s[i]);
    return out;
}
static char *of_hex(const WCHAR *s, size_t len) {
    char *out = alloc(len / 2 + 1);
    for (size_t i = 0; i + 1 < len; i += 2) {
        const WCHAR digits[3] = {s[i], s[i + 1], 0};
        out[i / 2] = (char)wcstoul(digits, NULL, 16);
    }
    return out;
}

/* `what` is the tag, and for a button a `.` and its id. */
static void pressed(const WCHAR *what) {
    size_t n = wcscspn(what, L"."), m = what[n] ? wcslen(what + n + 1) : 0;
    /* One that this package did not make says something else. */
    if (!n || n % 2 || m % 2 || wcsspn(what, L"0123456789abcdef") != n || (m && wcsspn(what + n + 1, L"0123456789abcdef") != m)) return;
    char *tag = of_hex(what, n), *button = what[n] ? of_hex(what + n + 1, wcslen(what + n + 1)) : copy_text("");
    /* The press on the notification itself brings the app to the front, as people expect it. */
    if (!*button && bn_window()) bn_show_window(TRUE);
    Out o = event(BN_TELL_NOTICE_PRESSED, tag);
    out_text(&o, button);
    tell(&o);
    free(tag), free(button);
}

/* INotificationActivationCallback, and the factory of the class that has it. They are there as long as the program. */
static const GUID id_activation = {0x53e31837, 0x6600, 0x4a81, {0x93, 0x95, 0x75, 0xcf, 0xfe, 0x74, 0x6f, 0x94}}, id_class_factory = {1, 0, 0, {0xc0, 0, 0, 0, 0, 0, 0, 0x46}};
static HRESULT CALL activation_query(Object *o, REFIID id, void **out) {
    BOOL ok = IsEqualIID(id, &id_unknown) || IsEqualIID(id, &id_activation);
    *out = ok ? o : NULL;
    return ok ? S_OK : E_NOINTERFACE;
}
static ULONG CALL lasting(Object *o) { (void)o; return 2; }
static HRESULT CALL activate(Object *o, const WCHAR *app, const WCHAR *what, const void *inputs, ULONG count) {
    (void)o, (void)app, (void)inputs, (void)count;
    if (what) pressed(what);
    return S_OK;
}
static const struct {
    ObjectVtbl unknown;
    HRESULT(CALL *Activate)(Object *, const WCHAR *, const WCHAR *, const void *, ULONG);
} activation_calls = {{activation_query, lasting, lasting}, activate};
static Object activation = {&activation_calls.unknown};

static HRESULT CALL maker_query(Object *o, REFIID id, void **out) {
    BOOL ok = IsEqualIID(id, &id_unknown) || IsEqualIID(id, &id_class_factory);
    *out = ok ? o : NULL;
    return ok ? S_OK : E_NOINTERFACE;
}
static HRESULT CALL make_one(Object *o, IUnknown *outer, REFIID id, void **out) {
    (void)o;
    *out = NULL;
    return outer ? CLASS_E_NOAGGREGATION : activation_query(&activation, id, out);
}
static HRESULT CALL lock_server(Object *o, BOOL on) { (void)o, (void)on; return S_OK; }
static const struct {
    ObjectVtbl unknown;
    HRESULT(CALL *CreateInstance)(Object *, IUnknown *, REFIID, void **);
    HRESULT(CALL *LockServer)(Object *, BOOL);
} maker_calls = {{maker_query, lasting, lasting}, make_one, lock_server};
static Object maker = {&maker_calls.unknown};
static DWORD registered;

/* Before the window opens: Windows waits for this when it starts the app for a press. */
void notices_start(void) {
    GUID g = class_of(app_id);
    if (!registered && *app_id) CoRegisterClassObject(&g, (IUnknown *)(void *)&maker, CLSCTX_LOCAL_SERVER, REGCLS_MULTIPLEUSE, &registered);
}

void notices_stop(void) {
    if (registered) CoRevokeClassObject(registered);
    registered = 0;
}

/* --- Showing them --- */

/* `text` in XML, without what that cannot hold. */
static WCHAR *escaped(const WCHAR *text) {
    WCHAR *out = alloc((wcslen(text) * 6 + 1) * sizeof *out), *at = out;
    for (const WCHAR *c = text; *c; c++) {
        const WCHAR *as = *c == L'&' ? L"&amp;" : *c == L'<' ? L"&lt;" : *c == L'>' ? L"&gt;" : *c == L'"' ? L"&quot;" : NULL;
        if (as) { wcscpy(at, as); at += wcslen(as); }
        else if ((*c >= L' ' || *c == L'\n' || *c == L'\t') && *c != 0xfffe && *c != 0xffff) *at++ = *c;
    }
    return out;
}

static void add(WCHAR **all, WCHAR *more) {
    WCHAR *both = joined(*all, more, NULL);
    free(*all);
    free(more);
    *all = both;
}
static void add_part(WCHAR **all, const WCHAR *before, WCHAR *text, const WCHAR *after) {
    WCHAR *safe = escaped(text);
    add(all, joined(before, safe, after, NULL));
    free(text), free(safe);
}

/* Windows plays a sound of its own by name. A file it takes only from packages, so the app plays that. */
static void play(const WCHAR *path) {
    BOOL(WINAPI *sound)(const WCHAR *, HMODULE, DWORD);
    FARPROC p = of_library(L"winmm.dll", "PlaySoundW");
    memcpy(&sound, &p, sizeof sound);
    if (sound) sound(path, NULL, 0x20003 /* a file, asynchronous, or silence */);
}
static BOOL is_file(const WCHAR *sound) { return wcschr(sound, L'\\') || wcschr(sound, L'/'); }

static WCHAR *toast_xml(const char *tag, In *in, WCHAR **sound) {
    WCHAR *title = in_wide(in), *body = in_wide(in);
    BOOL silent = in_u8(in);
    *sound = in_wide(in);
    WCHAR *launch = hex(tag), *all = joined(L"<toast launch=\"", launch, L"\"><visual><binding template=\"ToastGeneric\">", NULL);
    add_part(&all, L"<text>", title, L"</text>");
    if (*body) add_part(&all, L"<text>", body, L"</text>");
    else free(body);
    add(&all, copy_wide(L"</binding></visual>"));
    uint32_t left = in_u32(in);
    if (left) add(&all, copy_wide(L"<actions>"));
    for (uint32_t n = left; n > 0 && in->at < in->end; n--) {
        char *id = in_text(in);
        WCHAR *label = in_wide(in), *coded = hex(id);
        /* Windows shows five at most. */
        if (left - n < 5) {
            add(&all, joined(L"<action activationType=\"foreground\" arguments=\"", launch, L".", coded, NULL));
            add_part(&all, L"\" content=\"", copy_wide(label), L"\"/>");
        }
        free(id), free(label), free(coded);
    }
    if (left) add(&all, copy_wide(L"</actions>"));
    if (silent || is_file(*sound)) add(&all, copy_wide(L"<audio silent=\"true\"/>"));
    else if (wcsncmp(*sound, L"ms-winsoundevent:", 17) == 0) add_part(&all, L"<audio src=\"", copy_wide(*sound), L"\"/>");
    add(&all, copy_wide(L"</toast>"));
    free(launch);
    return all;
}

/* The name of a notification among those of the app: Windows takes at most 64 letters. */
static void *name_of(const char *tag) {
    WCHAR *w = wide(tag), number[40];
    if (wcslen(w) > 64 || !*w) {
        GUID g = class_of(w);
        StringFromGUID2(&g, number, ARRAYSIZE(number));
        free(w);
        w = copy_wide(number);
    }
    void *s = rt_text(w);
    free(w);
    return s;
}

static void dismissed(void *tag, Object *args) {
    Dismissed *d = NULL;
    int why = -1;
    if (args && SUCCEEDED(args->v->QueryInterface(args, &id_dismissed_args, (void **)&d))) d->v->get_Reason(d, &why);
    DROP(d);
    /* 0: the user closed it, 1: the app took it back. 2: its time was up, and it is in the list of notifications from now on. */
    if (why != 0 && why != 1) return;
    Out o = event(BN_TELL_NOTICE_CLOSED, tag);
    tell(&o);
}

static HRESULT notifier(Notifier **out) {
    Manager *m = NULL;
    LSTATUS s = introduce();
    if (s) return HRESULT_FROM_WIN32((DWORD)s);
    HRESULT hr = rt_class(MANAGER, &id_manager, (void **)&m);
    if (SUCCEEDED(hr)) {
        void *id = rt_text(app_id);
        /* One from a package has its id from there. */
        hr = is_package() ? m->v->CreateToastNotifier(m, (Object **)(void *)out) : m->v->CreateToastNotifierWithId(m, id, (Object **)(void *)out);
        rt_drop(id);
    }
    DROP(m);
    return hr;
}

/* 0 if they show, above that if somebody switched them off. */
static HRESULT setting(Notifier *n, int *out) {
    HRESULT hr = n->v->get_Setting(n, out);
    /* Windows does not know an app that never showed one, and shows its first. */
    if (hr == HRESULT_FROM_WIN32(ERROR_NOT_FOUND)) { *out = 0; return S_OK; }
    return hr;
}

static HRESULT show(const char *tag, const WCHAR *xml) {
    Notifier *n = NULL;
    Page *page = NULL;
    Object *document = NULL;
    Factory *f = NULL;
    Toast *t = NULL;
    Toast2 *t2 = NULL;
    int off = 0;
    INT64 token;
    HRESULT hr = notifier(&n);
    if (SUCCEEDED(hr)) hr = setting(n, &off);
    if (SUCCEEDED(hr) && off) hr = HRESULT_FROM_WIN32(ERROR_ACCESS_DENIED);
    if (SUCCEEDED(hr)) hr = rt_new(L"Windows.Data.Xml.Dom.XmlDocument", &id_page_io, (void **)&page);
    if (SUCCEEDED(hr)) {
        void *s = rt_text(xml);
        hr = page->v->LoadXml(page, s);
        rt_drop(s);
    }
    if (SUCCEEDED(hr)) hr = page->v->unknown.QueryInterface((Object *)(void *)page, &id_page, (void **)&document);
    if (SUCCEEDED(hr)) hr = rt_class(L"Windows.UI.Notifications.ToastNotification", &id_factory, (void **)&f);
    if (SUCCEEDED(hr)) hr = f->v->CreateToastNotification(f, document, &t);
    if (SUCCEEDED(hr)) hr = t->v->unknown.QueryInterface((Object *)(void *)t, &id_toast2, (void **)&t2);
    if (SUCCEEDED(hr)) {
        void *name = name_of(tag), *group = rt_text(GROUP);
        t2->v->put_Tag(t2, name);
        t2->v->put_Group(t2, group);
        rt_drop(name), rt_drop(group);
        Object *h = rt_handler(&id_on_dismissed, dismissed, free, copy_text(tag));
        t->v->add_Dismissed(t, h, &token);
        DROP(h);
        hr = n->v->Show(n, t);
    }
    DROP(t2);
    DROP(t);
    DROP(f);
    DROP(document);
    DROP(page);
    DROP(n);
    return hr;
}

/* One, or without a tag all of the app's, also of earlier runs. */
static HRESULT take_back(const char *tag) {
    Manager2 *m = NULL;
    History *h = NULL;
    HRESULT hr = rt_class(MANAGER, &id_manager2, (void **)&m);
    if (SUCCEEDED(hr)) hr = m->v->get_History(m, (Object **)(void *)&h);
    if (SUCCEEDED(hr)) {
        void *id = rt_text(app_id), *group = rt_text(GROUP), *name = tag ? name_of(tag) : NULL;
        hr = tag ? h->v->RemoveGroupedTagWithId(h, name, group, id) : h->v->RemoveGroupWithId(h, group, id);
        rt_drop(id), rt_drop(group), rt_drop(name);
    }
    DROP(h);
    DROP(m);
    /* That it has gone already is what was asked for. */
    return hr == HRESULT_FROM_WIN32(ERROR_NOT_FOUND) ? S_OK : hr;
}

static void answer(const char *tag, HRESULT hr) {
    if (SUCCEEDED(hr)) done(tag);
    else if (hr == HRESULT_FROM_WIN32(ERROR_ACCESS_DENIED)) failed(tag, BN_NO_DENIED, "notifications are switched off in the settings of Windows");
    else if (hr == REGDB_E_CLASSNOTREG || hr == E_NOTIMPL || hr == HRESULT_FROM_WIN32(ERROR_MOD_NOT_FOUND)) failed(tag, BN_NO_UNAVAILABLE, "this Windows shows no notifications of apps");
    else failed_with(tag, hr);
}

void notices_ask(uint8_t kind, const char *tag, In *in) {
    if (kind == BN_ASK_NOTIFY) {
        WCHAR *sound, *xml = toast_xml(tag, in, &sound);
        HRESULT hr = show(tag, xml);
        if (SUCCEEDED(hr) && is_file(sound)) play(sound);
        answer(tag, hr);
        free(sound), free(xml);
    } else if (kind == BN_ASK_MAY_NOTIFY) {
        /* Windows asks nobody: they show until the user switches them off. */
        Notifier *n = NULL;
        int off = 0;
        HRESULT hr = notifier(&n);
        if (SUCCEEDED(hr)) hr = setting(n, &off);
        DROP(n);
        Out o = event(BN_TELL_MAY_NOTIFY, tag);
        out_text(&o, FAILED(hr) ? "unavailable" : off ? "denied" : "granted");
        tell(&o);
    } else answer(tag, take_back(kind == BN_ASK_WITHDRAW ? tag : NULL));
}
