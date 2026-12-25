/* Ported from nsh crates/nsh-platform-windows/src/file_requests.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
 * File dialogs, message boxes, opening and showing files, the Recycle Bin, and the files used lately. All of
 * it runs on threads of its own: a dialog waits for the person, and Explorer can take its time. */
#include "windows_host.h"
#include <commctrl.h>
#include <propkey.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <shobjidl.h>
#include <stdlib.h>
#include <string.h>

/* --- Paths --- */

static BOOL parts(WCHAR c) { return c == L'\\' || c == L'/'; }
static BOOL is_name(const WCHAR *s, size_t n, const WCHAR *name) { return n == wcslen(name) && _wcsnicmp(s, name, n) == 0; }

/* Whether `s` is a device in every folder: `nul`, and also `nul.txt`. */
static BOOL is_device(const WCHAR *s, size_t n) {
    static const WCHAR *const names[] = {L"CON", L"PRN", L"AUX", L"NUL", L"CONIN$", L"CONOUT$"};
    for (size_t i = 0; i < n; i++) if (s[i] == L'.') n = i;
    while (n && s[n - 1] == L' ') n--;
    for (size_t i = 0; i < ARRAYSIZE(names); i++) if (is_name(s, n, names[i])) return TRUE;
    /* The small numbers count, too. */
    return n == 4 && (is_name(s, 3, L"COM") || is_name(s, 3, L"LPT")) && ((s[3] >= L'1' && s[3] <= L'9') || s[3] == 0xb9 || s[3] == 0xb2 || s[3] == 0xb3);
}

BOOL as_explorer(WCHAR *path) {
    if (wcsncmp(path, L"\\\\?\\", 4) != 0) {
        if (parts(path[0]) && parts(path[1]) && (path[2] == L'?' || path[2] == L'.') && parts(path[3])) return FALSE;
        for (WCHAR *c = path; *c; c++) if (*c == L'/') *c = L'\\';
        return TRUE;
    }
    /* Behind these letters Windows takes a name as it is. Without them it drops dots and spaces at the end, among others,
     * and would open or throw away another file. */
    WCHAR *plain = path + 4, *at;
    if (_wcsnicmp(plain, L"UNC\\", 4) == 0) {
        WCHAR *share = wcschr(plain + 4, L'\\');
        at = plain + 4;
        plain += 2;
        if (!share || !share[1] || share[1] == L'\\') return FALSE;
    } else if (((plain[0] >= L'a' && plain[0] <= L'z') || (plain[0] >= L'A' && plain[0] <= L'Z')) && plain[1] == L':' && plain[2] == L'\\') at = plain + 3;
    else return FALSE;
    if (wcslen(plain) >= MAX_PATH) return FALSE;
    while (*at) {
        size_t n = wcscspn(at, L"\\");
        if (!n || at[n - 1] == L'.' || at[n - 1] == L' ' || wcscspn(at, L"/") < n || is_device(at, n)) return FALSE;
        at += n + (at[n] != 0);
    }
    if (plain == path + 6) plain[0] = L'\\';
    memmove(path, plain, (wcslen(plain) + 1) * sizeof *path);
    return TRUE;
}

BOOL same_path(const WCHAR *a, const WCHAR *b) {
    WCHAR *x = copy_wide(a), *y = copy_wide(b);
    /* One that cannot be written otherwise is compared as it is. */
    as_explorer(x);
    as_explorer(y);
    BOOL same = _wcsicmp(x, y) == 0;
    free(x), free(y);
    return same;
}

static BOOL is_whole(const WCHAR *path) { return (*path && path[1] == L':' && path[2] == L'\\') || (path[0] == L'\\' && path[1] == L'\\'); }

/* --- Dialogs --- */

typedef struct {
    WCHAR *title, *button, *folder, *name;
    COMDLG_FILTERSPEC *filters;
    UINT count;
    WCHAR *extension;
} Wanted;

static Wanted in_dialog(In *in) {
    Wanted w = {in_wide(in), in_wide(in), in_wide(in), in_wide(in), NULL, 0, NULL};
    for (uint32_t left = in_u32(in); left > 0 && in->at < in->end; left--) {
        WCHAR *name = in_wide(in), **kinds = in_wides(in), *pattern = copy_wide(L"");
        for (WCHAR **k = kinds; *k; k++) {
            WCHAR *more = joined(pattern, k == kinds ? L"*." : L";*.", *k, NULL);
            free(pattern);
            pattern = more;
            if (!w.extension) w.extension = copy_wide(*k);
        }
        if (!*pattern) { free(pattern); pattern = copy_wide(L"*.*"); }
        w.filters = realloc(w.filters, (w.count + 1) * sizeof *w.filters);
        if (!w.filters) abort();
        w.filters[w.count].pszName = joined(name, L" (", pattern, L")", NULL);
        w.filters[w.count++].pszSpec = pattern;
        free(name);
        free_wides(kinds);
    }
    return w;
}

static void free_dialog(Wanted *w) {
    for (UINT i = 0; i < w->count; i++) {
        free((void *)w->filters[i].pszName);
        free((void *)w->filters[i].pszSpec);
    }
    free(w->filters);
    free(w->title), free(w->button), free(w->folder), free(w->name), free(w->extension);
}

static void set_up(IFileDialog *d, const Wanted *w, BOOL folders) {
    if (*w->title) IFileDialog_SetTitle(d, w->title);
    if (*w->button) IFileDialog_SetOkButtonLabel(d, w->button);
    if (*w->name) IFileDialog_SetFileName(d, w->name);
    if (*w->folder) {
        IShellItem *at = NULL;
        if (as_explorer(w->folder) && SUCCEEDED(SHCreateItemFromParsingName(w->folder, NULL, &IID_IShellItem, (void **)&at))) IFileDialog_SetFolder(d, at);
        DROP(at);
    }
    if (w->count && !folders) {
        IFileDialog_SetFileTypes(d, w->count, w->filters);
        if (w->extension) IFileDialog_SetDefaultExtension(d, w->extension);
    }
}

/* Adds the path of an item to an answer; whether it has one. */
static BOOL out_item(Out *o, IShellItem *item) {
    WCHAR *path = NULL;
    if (!item || FAILED(IShellItem_GetDisplayName(item, SIGDN_FILESYSPATH, &path))) return FALSE;
    out_wide(o, path);
    CoTaskMemFree(path);
    return TRUE;
}

static void tell_files(const char *tag, uint32_t count, Out *paths) {
    Out o = event(BN_TELL_FILES, tag);
    out_u32(&o, count);
    for (size_t i = 0; i < paths->len; i++) out_u8(&o, paths->p[i]);
    free(paths->p);
    tell(&o);
}

static void open_dialog(const char *tag, In *in, HWND owner) {
    Wanted w = in_dialog(in);
    BOOL folders = in_u8(in), several = in_u8(in);
    IFileOpenDialog *d = NULL;
    IShellItemArray *all = NULL;
    FILEOPENDIALOGOPTIONS how = 0;
    Out paths = {NULL, 0, 0};
    uint32_t found = 0;
    DWORD count = 0;
    HRESULT hr = CoCreateInstance(&CLSID_FileOpenDialog, NULL, CLSCTX_INPROC_SERVER, &IID_IFileOpenDialog, (void **)&d);
    if (SUCCEEDED(hr)) {
        IFileOpenDialog_GetOptions(d, &how);
        how |= FOS_FORCEFILESYSTEM | (folders ? FOS_PICKFOLDERS : FOS_FILEMUSTEXIST) | (several ? FOS_ALLOWMULTISELECT : 0);
        IFileOpenDialog_SetOptions(d, how);
        set_up((IFileDialog *)d, &w, folders);
        hr = IFileOpenDialog_Show(d, owner);
    }
    if (SUCCEEDED(hr)) hr = IFileOpenDialog_GetResults(d, &all);
    if (SUCCEEDED(hr)) IShellItemArray_GetCount(all, &count);
    for (DWORD i = 0; i < count; i++) {
        IShellItem *item = NULL;
        if (SUCCEEDED(IShellItemArray_GetItemAt(all, i, &item))) found += (uint32_t)out_item(&paths, item);
        DROP(item);
    }
    if (SUCCEEDED(hr) || hr == HRESULT_FROM_WIN32(ERROR_CANCELLED)) tell_files(tag, found, &paths);
    else failed_with(tag, hr);
    DROP(all);
    DROP(d);
    free_dialog(&w);
}

static void save_dialog(const char *tag, In *in, HWND owner) {
    Wanted w = in_dialog(in);
    IFileSaveDialog *d = NULL;
    IShellItem *item = NULL;
    FILEOPENDIALOGOPTIONS how = 0;
    Out paths = {NULL, 0, 0};
    HRESULT hr = CoCreateInstance(&CLSID_FileSaveDialog, NULL, CLSCTX_INPROC_SERVER, &IID_IFileSaveDialog, (void **)&d);
    if (SUCCEEDED(hr)) {
        IFileSaveDialog_GetOptions(d, &how);
        IFileSaveDialog_SetOptions(d, how | FOS_FORCEFILESYSTEM);
        set_up((IFileDialog *)d, &w, FALSE);
        hr = IFileSaveDialog_Show(d, owner);
    }
    if (SUCCEEDED(hr)) hr = IFileSaveDialog_GetResult(d, &item);
    if (SUCCEEDED(hr) || hr == HRESULT_FROM_WIN32(ERROR_CANCELLED)) tell_files(tag, (uint32_t)out_item(&paths, item), &paths);
    else failed_with(tag, hr);
    DROP(item);
    DROP(d);
    free_dialog(&w);
}

/* --- Files --- */

static HRESULT open_with_shell(const WCHAR *what) {
    SHELLEXECUTEINFOW e = {.cbSize = sizeof e, .fMask = SEE_MASK_FLAG_NO_UI | SEE_MASK_NOASYNC, .lpVerb = L"open", .lpFile = what, .nShow = SW_SHOWNORMAL};
    return ShellExecuteExW(&e) ? S_OK : HRESULT_FROM_WIN32(GetLastError() ? GetLastError() : ERROR_NO_ASSOCIATION);
}

static HRESULT reveal(const WCHAR *path) {
    ITEMIDLIST *item = ILCreateFromPathW(path);
    if (!item) return HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND);
    HRESULT hr = SHOpenFolderAndSelectItems(item, 0, NULL, 0);
    ILFree(item);
    return hr;
}

/* --- The Recycle Bin --- */

/* What no bin takes, such as a file on a share or one that is too large for it, Windows deletes for good, and with the
 * flags that keep it silent it does not ask first. The app asked for the bin, so that is refused. */
#define NO_BIN HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED)

static HRESULT STDMETHODCALLTYPE sink_query(IFileOperationProgressSink *s, REFIID id, void **out) {
    if (!IsEqualIID(id, &IID_IUnknown) && !IsEqualIID(id, &IID_IFileOperationProgressSink)) { *out = NULL; return E_NOINTERFACE; }
    *out = s;
    return S_OK;
}
/* It lives as long as the call that uses it. */
static ULONG STDMETHODCALLTYPE sink_count(IFileOperationProgressSink *s) { return (void)s, 1; }
static HRESULT STDMETHODCALLTYPE sink_quiet(IFileOperationProgressSink *s) { return (void)s, S_OK; }
static HRESULT STDMETHODCALLTYPE sink_finished(IFileOperationProgressSink *s, HRESULT hr) { return (void)s, (void)hr, S_OK; }
static HRESULT STDMETHODCALLTYPE sink_named(IFileOperationProgressSink *s, DWORD f, IShellItem *i, LPCWSTR n) { return (void)s, (void)f, (void)i, (void)n, S_OK; }
static HRESULT STDMETHODCALLTYPE sink_renamed(IFileOperationProgressSink *s, DWORD f, IShellItem *i, LPCWSTR n, HRESULT hr, IShellItem *made) { return (void)s, (void)f, (void)i, (void)n, (void)hr, (void)made, S_OK; }
static HRESULT STDMETHODCALLTYPE sink_move(IFileOperationProgressSink *s, DWORD f, IShellItem *i, IShellItem *to, LPCWSTR n) { return (void)s, (void)f, (void)i, (void)to, (void)n, S_OK; }
static HRESULT STDMETHODCALLTYPE sink_moved(IFileOperationProgressSink *s, DWORD f, IShellItem *i, IShellItem *to, LPCWSTR n, HRESULT hr, IShellItem *made) { return (void)s, (void)f, (void)i, (void)to, (void)n, (void)hr, (void)made, S_OK; }
static HRESULT STDMETHODCALLTYPE sink_delete(IFileOperationProgressSink *s, DWORD flags, IShellItem *i) {
    (void)i;
    if (flags & 0x80 /* TSF_DELETE_RECYCLE_IF_POSSIBLE: it goes to the bin */) return S_OK;
    ((TrashSink *)(void *)s)->refused = TRUE;
    return E_ABORT;
}
/* `made` is the item in the bin, under the name that Windows gave it there. */
static HRESULT STDMETHODCALLTYPE sink_deleted(IFileOperationProgressSink *s, DWORD f, IShellItem *i, HRESULT hr, IShellItem *made) {
    (void)f, (void)i;
    WCHAR *path = NULL;
    if (SUCCEEDED(hr) && made && SUCCEEDED(IShellItem_GetDisplayName(made, SIGDN_FILESYSPATH, &path))) {
        free(((TrashSink *)(void *)s)->went);
        ((TrashSink *)(void *)s)->went = copy_wide(path);
        CoTaskMemFree(path);
    }
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE sink_made(IFileOperationProgressSink *s, DWORD f, IShellItem *to, LPCWSTR n, LPCWSTR like, DWORD attributes, HRESULT hr, IShellItem *made) { return (void)s, (void)f, (void)to, (void)n, (void)like, (void)attributes, (void)hr, (void)made, S_OK; }
static HRESULT STDMETHODCALLTYPE sink_progress(IFileOperationProgressSink *s, UINT total, UINT so_far) { return (void)s, (void)total, (void)so_far, S_OK; }

static IFileOperationProgressSinkVtbl sink_table = {
    sink_query, sink_count, sink_count, sink_quiet, sink_finished, sink_named, sink_renamed, sink_move, sink_moved, sink_move, sink_moved,
    sink_delete, sink_deleted, sink_named, sink_made, sink_progress, sink_quiet, sink_quiet, sink_quiet};

void trash_sink(TrashSink *s) {
    *s = (TrashSink){{&sink_table}, FALSE, NULL};
}

/* For the older call, which tells nothing: only the drives that are built in have a bin for certain. */
static BOOL has_bin(const WCHAR *path) {
    WCHAR root[MAX_PATH];
    return GetVolumePathNameW(path, root, ARRAYSIZE(root)) && GetDriveTypeW(root) == DRIVE_FIXED;
}

static HRESULT trash_as_before(const WCHAR *path) {
    if (!has_bin(path)) return NO_BIN;
    /* The list of paths ends with an empty one. */
    size_t n = wcslen(path);
    WCHAR *list = alloc((n + 2) * sizeof *list);
    wcscpy(list, path);
    SHFILEOPSTRUCTW op = {.wFunc = FO_DELETE, .pFrom = list, .fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_NOERRORUI | FOF_SILENT | FOF_WANTNUKEWARNING};
    int code = SHFileOperationW(&op);
    free(list);
    return !code && !op.fAnyOperationsAborted ? S_OK : code && code < 0x70 ? HRESULT_FROM_WIN32((DWORD)code) : E_FAIL;
}

/* `went` gets the place in the bin, if Windows says one; the caller frees it. */
static HRESULT trash(const WCHAR *path, WCHAR **went) {
    enum { RECYCLE = 0x00080000 /* FOFX_RECYCLEONDELETE */ };
    IFileOperation *op = NULL;
    IShellItem *item = NULL;
    BOOL stopped = FALSE;
    TrashSink sink;
    trash_sink(&sink);
    HRESULT hr = SHCreateItemFromParsingName(path, NULL, &IID_IShellItem, (void **)&item);
    if (FAILED(hr)) return hr;
    hr = CoCreateInstance(&CLSID_FileOperation, NULL, CLSCTX_INPROC_SERVER, &IID_IFileOperation, (void **)&op);
    if (SUCCEEDED(hr)) hr = IFileOperation_SetOperationFlags(op, FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_NOERRORUI | FOF_SILENT | RECYCLE);
    if (SUCCEEDED(hr)) hr = IFileOperation_DeleteItem(op, item, &sink.face);
    if (SUCCEEDED(hr)) hr = IFileOperation_PerformOperations(op);
    if (SUCCEEDED(hr) && SUCCEEDED(IFileOperation_GetAnyOperationsAborted(op, &stopped)) && stopped) hr = HRESULT_FROM_WIN32(ERROR_CANCELLED);
    DROP(item);
    DROP(op);
    if (SUCCEEDED(hr)) *went = sink.went;
    else free(sink.went);
    if (sink.refused) return NO_BIN;
    return hr == E_NOTIMPL || hr == REGDB_E_CLASSNOTREG || hr == E_NOINTERFACE ? trash_as_before(path) : hr;
}

void files_job(uint8_t kind, const char *tag, In *in, HWND owner) {
    if (kind == BN_ASK_OPEN) { open_dialog(tag, in, owner); return; }
    if (kind == BN_ASK_SAVE) { save_dialog(tag, in, owner); return; }
    WCHAR *what = in_wide(in), *went = NULL;
    /* A flag behind the path: whether the app wants to know where the file lies then. */
    BOOL where = kind == BN_ASK_TRASH && in_u8(in);
    HRESULT hr;
    if (kind == BN_ASK_OPEN_URL) hr = open_with_shell(what);
    else {
        /* Windows would look for a program of that name elsewhere. */
        if (!as_explorer(what) || !is_whole(what)) hr = E_INVALIDARG;
        else if (GetFileAttributesW(what) == INVALID_FILE_ATTRIBUTES) hr = HRESULT_FROM_WIN32(GetLastError());
        else hr = kind == BN_ASK_OPEN_PATH ? open_with_shell(what) : kind == BN_ASK_REVEAL ? reveal(what) : trash(what, &went);
    }
    if (SUCCEEDED(hr) && where && went) {
        Out path = {NULL, 0, 0};
        out_wide(&path, went);
        tell_files(tag, 1, &path);
    } else if (SUCCEEDED(hr)) done(tag);
    else if (kind == BN_ASK_TRASH && hr == NO_BIN) failed(tag, BN_NO_UNAVAILABLE, "there is no Recycle Bin for this, so it would be gone for good");
    else failed_with(tag, hr);
    free(what);
    free(went);
}

/* --- Message boxes --- */

/* Those that are open, the latest first, so that the app can take one back. */
typedef struct Box {
    struct Box *next;
    const char *tag;
    HWND window; /* once it is made */
    BOOL taken, claimed; /* claimed by the thread that shows it */
} Box;
static Box *boxes;
static SRWLOCK boxes_lock = SRWLOCK_INIT;

/* With TDF_ALLOW_DIALOG_CANCELLATION a box takes this as Escape, whatever its buttons are. */
static void take_down(HWND box) { PostMessageW(box, WM_CLOSE, 0, 0); }

static HRESULT CALLBACK box_heard(HWND w, UINT msg, WPARAM wp, LPARAM lp, LONG_PTR data) {
    Box *box = (Box *)data;
    (void)wp, (void)lp;
    if (msg != TDN_CREATED) return S_OK;
    AcquireSRWLockExclusive(&boxes_lock);
    box->window = w;
    /* Taken back before it showed. */
    if (box->taken) take_down(w);
    ReleaseSRWLockExclusive(&boxes_lock);
    return S_OK;
}

void alert_close(const char *tag) {
    AcquireSRWLockExclusive(&boxes_lock);
    Box *box = boxes;
    while (box && (box->taken || strcmp(box->tag, tag) != 0)) box = box->next;
    if (box) {
        box->taken = TRUE;
        if (box->window) take_down(box->window);
    }
    ReleaseSRWLockExclusive(&boxes_lock);
    /* The box answers both, once it is gone. */
    if (!box) failed(tag, BN_NO_MISSING, "no message box of this name is open");
}

/* Puts a box on the list before its thread starts, so that a request to take it back that comes at once finds it. */
void alert_start(uint8_t kind, const char *tag, const In *in) {
    Box *box = alloc(sizeof *box);
    box->tag = copy_text(tag);
    AcquireSRWLockExclusive(&boxes_lock);
    box->next = boxes;
    boxes = box;
    ReleaseSRWLockExclusive(&boxes_lock);
    on_thread(alert_job, kind, tag, in);
}

/* The box of this job: the one that was listed first among those of the tag that no job has yet. */
static Box *own_box(const char *tag) {
    Box *found = NULL;
    AcquireSRWLockExclusive(&boxes_lock);
    for (Box *b = boxes; b; b = b->next)
        if (!b->claimed && strcmp(b->tag, tag) == 0) found = b;
    if (found) found->claimed = TRUE;
    ReleaseSRWLockExclusive(&boxes_lock);
    return found;
}

/* Takes it off the list; whether the app took it back. */
static BOOL end_box(Box *box) {
    AcquireSRWLockExclusive(&boxes_lock);
    for (Box **at = &boxes; *at; at = &(*at)->next)
        if (*at == box) { *at = box->next; break; }
    BOOL taken = box->taken;
    ReleaseSRWLockExclusive(&boxes_lock);
    free((char *)box->tag);
    free(box);
    return taken;
}

void alert_job(uint8_t kind, const char *tag, In *in, HWND owner) {
    typedef HRESULT(WINAPI * Show)(const TASKDIALOGCONFIG *, int *, int *, BOOL *);
    enum { FIRST = 1000 };
    (void)kind;
    Box *box = own_box(tag);
    WCHAR *title = in_wide(in), *text = in_wide(in), **labels = in_wides(in);
    uint32_t cancel = in_u32(in), preferred = in_u32(in);
    BOOL field = in_u8(in);
    uint32_t destructive = field ? BN_SYS_NONE : in_u32(in);
    if (field) {
        /* Without its field the answer would be none. */
        failed(tag, BN_NO_UNAVAILABLE, "a message box of Windows has no field for text");
        if (end_box(box)) done(tag);
        free(title), free(text);
        free_wides(labels);
        return;
    }
    UINT count = 0;
    while (labels[count]) count++;
    TASKDIALOG_BUTTON *buttons = alloc((count + 1) * sizeof *buttons);
    for (UINT i = 0; i < count; i++) {
        /* One `&` would mark the letter that chooses the button. */
        WCHAR *label = alloc((wcslen(labels[i]) * 2 + 1) * sizeof *label), *at = label;
        for (const WCHAR *c = labels[i]; *c; c++) {
            if (*c == L'&') *at++ = L'&';
            *at++ = *c;
        }
        free(labels[i]);
        labels[i] = label;
        buttons[i].nButtonID = FIRST + (int)i;
        buttons[i].pszButtonText = labels[i];
    }
    TASKDIALOGCONFIG c;
    memset(&c, 0, sizeof c);
    c.cbSize = sizeof c;
    c.hwndParent = owner;
    /* Escape closes it, whatever its buttons are. */
    c.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION | TDF_POSITION_RELATIVE_TO_WINDOW | TDF_SIZE_TO_CONTENT;
    c.pszWindowTitle = app_name;
    c.pszMainInstruction = *title ? title : NULL;
    c.pszContent = *text ? text : NULL;
    c.cButtons = count;
    c.pButtons = count ? buttons : NULL;
    c.dwCommonButtons = count ? 0 : TDCBF_OK_BUTTON;
    /* Without a button for Enter the first one gets it, which must not be the one that loses something. */
    if (preferred >= count && destructive < count) {
        preferred = cancel;
        for (UINT i = count; (preferred >= count || preferred == destructive) && i-- > 0;) preferred = i;
    }
    c.nDefaultButton = preferred < count ? FIRST + (int)preferred : 0;
    c.pfCallback = box_heard;
    c.lpCallbackData = (LONG_PTR)box;
    /* Only the newer of the two libraries of this name has it. */
    ULONG_PTR cookie = bn_styles_on();
    HMODULE m = LoadLibraryW(L"comctl32.dll");
    FARPROC p = m ? GetProcAddress(m, "TaskDialogIndirect") : NULL;
    Show show;
    memcpy(&show, &p, sizeof show);
    int pressed = 0;
    HRESULT hr = show ? show(&c, &pressed, NULL, NULL) : HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);
    bn_styles_off(cookie);
    BOOL taken = end_box(box);
    if (SUCCEEDED(hr)) {
        Out o = event(BN_TELL_CHOSEN, tag);
        /* One that the app took back is answered with no button, not with the one that cancels. */
        out_u32(&o, taken ? BN_SYS_NONE : pressed >= FIRST ? (uint32_t)(pressed - FIRST) : cancel < count ? cancel : BN_SYS_NONE);
        out_text(&o, "");
        tell(&o);
    } else failed_with(tag, hr);
    if (taken) done(tag);
    free(buttons);
    free(title), free(text);
    free_wides(labels);
}

/* --- Files used lately --- */

/* Where Windows keeps a link to every document that was opened, for all apps. */
static WCHAR *recent_folder(void) {
    WCHAR *path = NULL, *own;
    if (FAILED(SHGetKnownFolderPath(&FOLDERID_Recent, 0, NULL, &path))) return NULL;
    own = copy_wide(path);
    CoTaskMemFree(path);
    return own;
}

typedef struct {
    WCHAR *link, *path;
    ULONGLONG at; /* in tenths of a microsecond since 1601 */
} Used;

/* The file that a link leads to, or NULL. */
static WCHAR *target_of(const WCHAR *link) {
    IShellLinkW *l = NULL;
    IPersistFile *f = NULL;
    WCHAR path[MAX_PATH] = L"";
    if (FAILED(CoCreateInstance(&CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER, &IID_IShellLinkW, (void **)&l))) return NULL;
    if (SUCCEEDED(IShellLinkW_QueryInterface(l, &IID_IPersistFile, (void **)&f)) && SUCCEEDED(IPersistFile_Load(f, link, STGM_READ))) IShellLinkW_GetPath(l, path, ARRAYSIZE(path), NULL, 0);
    DROP(f);
    DROP(l);
    return *path ? copy_wide(path) : NULL;
}

static int later_first(const void *a, const void *b) {
    ULONGLONG x = ((const Used *)a)->at, y = ((const Used *)b)->at;
    return x < y ? 1 : x > y ? -1 : 0;
}

static Used *used_lately(size_t *count) {
    WCHAR *folder = recent_folder(), *all = folder ? joined(folder, L"\\*.lnk", NULL) : NULL;
    WIN32_FIND_DATAW f;
    Used *list = NULL;
    *count = 0;
    HANDLE h = all ? FindFirstFileW(all, &f) : INVALID_HANDLE_VALUE;
    for (BOOL more = h != INVALID_HANDLE_VALUE; more; more = FindNextFileW(h, &f)) {
        WCHAR *link = joined(folder, L"\\", f.cFileName, NULL), *path = target_of(link);
        /* The folder of a file is in it, too. */
        if (!path || PathIsDirectoryW(path)) { free(link); free(path); continue; }
        list = realloc(list, (*count + 1) * sizeof *list);
        if (!list) abort();
        list[(*count)++] = (Used){link, path, (ULONGLONG)f.ftLastWriteTime.dwHighDateTime << 32 | f.ftLastWriteTime.dwLowDateTime};
    }
    if (h != INVALID_HANDLE_VALUE) FindClose(h);
    if (*count) qsort(list, *count, sizeof *list, later_first);
    free(all);
    free(folder);
    return list;
}

static void free_used(Used *all, size_t count) {
    for (size_t i = 0; i < count; i++) free(all[i].link), free(all[i].path);
    free(all);
}

static BOOL is_used(const WCHAR *path) {
    size_t count;
    Used *all = used_lately(&count);
    BOOL found = FALSE;
    for (size_t i = 0; i < count; i++) found |= _wcsicmp(all[i].path, path) == 0;
    free_used(all, count);
    return found;
}

static void tell_recent(const char *tag) {
    size_t count;
    Used *all = used_lately(&count);
    Out o = event(BN_TELL_RECENT, tag);
    out_u32(&o, (uint32_t)count);
    for (size_t i = 0; i < count; i++) {
        WCHAR kind[200] = L"";
        DWORD size = sizeof kind;
        RegGetValueW(HKEY_CLASSES_ROOT, PathFindExtensionW(all[i].path), L"Content Type", RRF_RT_REG_SZ, NULL, kind, &size);
        out_wide(&o, all[i].path);
        out_wide(&o, kind);
        out_f64(&o, (double)all[i].at / 10000 - 11644473600000.0);
    }
    free_used(all, count);
    tell(&o);
}

static void forget_links(const WCHAR *path) {
    size_t count;
    Used *all = used_lately(&count);
    for (size_t i = 0; i < count; i++) if (_wcsicmp(all[i].path, path) == 0) DeleteFileW(all[i].link);
    free_used(all, count);
}

/* What the app added, which Windows keeps by its id. With `path` only that is forgotten, else all. */
static void forget(const WCHAR *path) {
    IApplicationDocumentLists *lists = NULL;
    IApplicationDestinations *own = NULL;
    IObjectArray *all = NULL;
    IShellItem *item = NULL;
    UINT count = 0;
    if (path) forget_links(path);
    else if (SUCCEEDED(CoCreateInstance(&CLSID_ApplicationDocumentLists, NULL, CLSCTX_INPROC_SERVER, &IID_IApplicationDocumentLists, (void **)&lists))) {
        IApplicationDocumentLists_SetAppID(lists, app_id);
        if (SUCCEEDED(IApplicationDocumentLists_GetList(lists, ADLT_RECENT, 0, &IID_IObjectArray, (void **)&all))) IObjectArray_GetCount(all, &count);
        for (UINT i = 0; i < count; i++) {
            WCHAR *at = NULL;
            if (SUCCEEDED(IObjectArray_GetAt(all, i, &IID_IShellItem, (void **)&item)) && SUCCEEDED(IShellItem_GetDisplayName(item, SIGDN_FILESYSPATH, &at))) forget_links(at);
            CoTaskMemFree(at);
            DROP(item);
        }
    }
    if (SUCCEEDED(CoCreateInstance(&CLSID_ApplicationDestinations, NULL, CLSCTX_INPROC_SERVER, &IID_IApplicationDestinations, (void **)&own))) {
        IApplicationDestinations_SetAppID(own, app_id);
        if (!path) IApplicationDestinations_RemoveAllDestinations(own);
        else if (SUCCEEDED(SHCreateItemFromParsingName(path, NULL, &IID_IShellItem, (void **)&item))) IApplicationDestinations_RemoveDestination(own, (IUnknown *)item);
    }
    DROP(item);
    DROP(all);
    DROP(own);
    DROP(lists);
}

void recent_job(uint8_t kind, const char *tag, In *in, HWND owner) {
    enum { NOTHING, ADD, FORGET, CLEAR };
    (void)kind, (void)owner;
    uint8_t what = in_u8(in);
    WCHAR *path = what == ADD || what == FORGET ? in_wide(in) : NULL;
    if (path && (!as_explorer(path) || !is_whole(path))) failed(tag, BN_NO_INVALID, "Windows has no such absolute path");
    else if (what == ADD && GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES) failed_with(tag, HRESULT_FROM_WIN32(GetLastError()));
    else {
        if (what == ADD) {
            ITEMIDLIST *item = ILCreateFromPathW(path);
            if (item) SHAddToRecentDocs(SHARD_PIDL, item);
            if (item) ILFree(item);
            /* Windows writes it down a little later. */
            for (int i = 0; i < 10 && !is_used(path); i++) Sleep(100);
        }
        if (what == FORGET || what == CLEAR) forget(path);
        tell_recent(tag);
    }
    free(path);
}
