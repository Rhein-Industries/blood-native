/* Ported from nsh crates/nsh-platform-windows/src/file_drop.rs and system.rs (Apache-2.0, Copyright 2026
 * Longbridge), changed.
 *
 * What another program hands over, by dropping or by the clipboard, in the form of BN_EV_DROP: files, pictures,
 * links and texts. A picture that is in no file, and a file that only the other program has, is put
 * into a folder of the host's own, which is gone when the window closes. */
#include "win32_host.h"
#include <ole2.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <stddef.h>
#include <stdio.h>
#include <wincodec.h>

/* More than this is taken from no program: files, and bytes of something that is no file. */
enum { MOST_FILES = 10000, MOST_BYTES = 256 << 20, LONGEST_ADDRESS = 16384 };

/* ---- the list ---- */

typedef struct { char *p; size_t len; } List;

static void add(List *l, const char *s, size_t n) {
    l->p = realloc(l->p, l->len + n + 1);
    if (!l->p) abort();
    memcpy(l->p + l->len, s, n);
    l->len += n;
    l->p[l->len] = 0;
}

/* A part of what there is. The signs that keep the parts from each other are left out of what others wrote. */
static void add_part(List *l, char kind, const char *s) {
    char *own = _strdup(s), *to = own;
    if (!own) abort();
    for (const char *p = s; *p; p++) if (*p != '\x1e' && *p != '\x1f') *to++ = *p;
    *to = 0;
    char head[2] = {'\x1e', kind};
    add(l, l->len ? head : head + 1, l->len ? 2 : 1);
    add(l, own, strlen(own));
    free(own);
}

/* `size` is below 0 if nobody knows it. */
static void add_file(List *l, const WCHAR *name, const WCHAR *path, const char *kind, double size, const char *more) {
    if (wcspbrk(name, L"\x1e\x1f") || wcspbrk(path, L"\x1e\x1f")) return;
    char *n = bn_narrow(name, -1), *p = bn_narrow(path, -1), bytes[32] = "";
    if (size >= 0) snprintf(bytes, sizeof bytes, "%.0f", size);
    size_t room = strlen(n) + strlen(p) + strlen(kind) + 60;
    char *all = bn_alloc(room);
    snprintf(all, room, "%sf%s\x1f%s\x1f%s\x1f%s\x1f\x1f%s", l->len ? "\x1e" : "", n, p, kind, bytes, more);
    add(l, all, strlen(all));
    free(all);
    free(n);
    free(p);
}

static const char *kind_of(const WCHAR *name) {
    static char out[100];
    WCHAR kind[100];
    DWORD n = ARRAYSIZE(kind);
    const WCHAR *end = PathFindExtensionW(name);
    out[0] = 0;
    if (!*end || FAILED(AssocQueryStringW(ASSOCF_NONE, ASSOCSTR_CONTENTTYPE, end, NULL, kind, &n))) return out;
    WideCharToMultiByte(CP_UTF8, 0, kind, -1, out, sizeof out, NULL, NULL);
    return strpbrk(out, "\x1e\x1f") ? "" : out;
}

/* ---- files of our own ---- */

static WCHAR own_folder[MAX_PATH];
static int made; /* files so far */

static BOOL need_folder(void) {
    WCHAR temp[MAX_PATH];
    if (*own_folder) return TRUE;
    DWORD n = GetTempPathW(MAX_PATH, temp);
    if (!n || n > MAX_PATH - 40) return FALSE;
    swprintf(own_folder, MAX_PATH, L"%lsblood-%lu-%lu", temp, GetCurrentProcessId(), GetTickCount());
    if (CreateDirectoryW(own_folder, NULL)) return TRUE;
    own_folder[0] = 0;
    return FALSE;
}

/* A new path for a file of this name, whatever the other program calls it. Each has a folder to itself, so that
 * it keeps its name. */
static BOOL new_path(const WCHAR *name, WCHAR out[MAX_PATH]) {
    WCHAR plain[100];
    int n = 0;
    name = PathFindFileNameW(name);
    for (; *name && n < 99; name++) plain[n++] = *name < 32 || wcschr(L"<>:\"/\\|?*", *name) ? L'_' : *name;
    while (n && (plain[n - 1] == L'.' || plain[n - 1] == L' ')) n--;
    plain[n] = 0;
    if (!need_folder()) return FALSE;
    if (swprintf(out, MAX_PATH, L"%ls\\%d", own_folder, ++made) < 0 || !CreateDirectoryW(out, NULL)) return FALSE;
    return PathAppendW(out, n ? plain : L"file");
}

void bn_goods_stop(void) {
    if (!*own_folder) return;
    for (int i = 1; i <= made; i++) {
        WCHAR path[MAX_PATH];
        WIN32_FIND_DATAW f;
        if (swprintf(path, MAX_PATH, L"%ls\\%d\\*", own_folder, i) < 0) continue;
        HANDLE h = FindFirstFileW(path, &f);
        if (h != INVALID_HANDLE_VALUE) {
            do {
                WCHAR one[MAX_PATH];
                if (!(f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && swprintf(one, MAX_PATH, L"%ls\\%d\\%ls", own_folder, i, f.cFileName) >= 0) DeleteFileW(one);
            } while (FindNextFileW(h, &f));
            FindClose(h);
        }
        path[wcslen(path) - 2] = 0;
        RemoveDirectoryW(path);
    }
    RemoveDirectoryW(own_folder);
    own_folder[0] = 0;
    made = 0;
}

static BOOL write_file(const WCHAR *path, const void *bytes, size_t n) {
    HANDLE f = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
    DWORD done = 0;
    if (f == INVALID_HANDLE_VALUE) return FALSE;
    BOOL ok = WriteFile(f, bytes, (DWORD)n, &done, NULL) && done == n;
    CloseHandle(f);
    if (!ok) DeleteFileW(path);
    return ok;
}

/* ---- what the other program has ---- */

static CLIPFORMAT named(const WCHAR *name) { return (CLIPFORMAT)RegisterClipboardFormatW(name); }

static FORMATETC format(CLIPFORMAT kind, LONG index) {
    FORMATETC f = {kind, NULL, DVASPECT_CONTENT, index, TYMED_HGLOBAL | TYMED_ISTREAM};
    return f;
}

static BOOL has(IDataObject *data, CLIPFORMAT kind) {
    FORMATETC f = format(kind, -1);
    if (IDataObject_QueryGetData(data, &f) == S_OK) return TRUE;
    /* Some only know one form at a time. */
    f.tymed = TYMED_HGLOBAL;
    if (IDataObject_QueryGetData(data, &f) == S_OK) return TRUE;
    f.tymed = TYMED_ISTREAM;
    return IDataObject_QueryGetData(data, &f) == S_OK;
}

/* Whether this reads the clipboard. Wine does not hand out every format there in the way that OLE has for it. */
static BOOL from_clipboard;

static BYTE *read_plainly(CLIPFORMAT kind, size_t *len) {
    BYTE *out = NULL;
    if (!from_clipboard || !OpenClipboard(bn_host.window)) return NULL;
    HANDLE h = GetClipboardData(kind);
    const BYTE *p = h ? GlobalLock(h) : NULL;
    size_t n = p ? GlobalSize(h) : 0;
    if (p && n <= MOST_BYTES) {
        out = bn_alloc(n + 2);
        memcpy(out, p, n);
        *len = n;
    }
    if (p) GlobalUnlock(h);
    CloseClipboard();
    return out;
}

/* The bytes of a format with two zeros behind them, or NULL. The caller frees them. */
static BYTE *read(IDataObject *data, CLIPFORMAT kind, LONG index, size_t *len) {
    FORMATETC f = format(kind, index);
    STGMEDIUM m;
    memset(&m, 0, sizeof m);
    HRESULT hr = IDataObject_GetData(data, &f, &m);
    if (FAILED(hr)) { f.tymed = TYMED_HGLOBAL; hr = IDataObject_GetData(data, &f, &m); }
    if (FAILED(hr)) { f.tymed = TYMED_ISTREAM; hr = IDataObject_GetData(data, &f, &m); }
    if (FAILED(hr)) return index < 0 ? read_plainly(kind, len) : NULL;
    BYTE *out = NULL;
    size_t n = 0;
    if (m.tymed == TYMED_HGLOBAL && m.hGlobal) {
        const BYTE *p = GlobalLock(m.hGlobal);
        n = GlobalSize(m.hGlobal);
        if (p && n <= MOST_BYTES) {
            out = bn_alloc(n + 2);
            memcpy(out, p, n);
        }
        if (p) GlobalUnlock(m.hGlobal);
    } else if (m.tymed == TYMED_ISTREAM && m.pstm) {
        size_t room = 1 << 16;
        LARGE_INTEGER start = {.QuadPart = 0};
        out = bn_alloc(room + 2);
        /* It often stands where the last one stopped reading. */
        IStream_Seek(m.pstm, start, STREAM_SEEK_SET, NULL);
        for (;;) {
            ULONG got = 0;
            HRESULT r = IStream_Read(m.pstm, out + n, (ULONG)(room - n), &got);
            n += got;
            if (FAILED(r) || !got || n > MOST_BYTES) break;
            if (n < room) continue;
            room *= 2;
            out = realloc(out, room + 2);
            if (!out) abort();
        }
        out[n] = out[n + 1] = 0;
        if (n > MOST_BYTES) { free(out); out = NULL; }
    }
    ReleaseStgMedium(&m);
    *len = n;
    return out;
}

/* ---- pictures ---- */

/* Formats that hold a picture as a file does, the best first. */
static const struct { const WCHAR *name, *file; const char *kind; } pictures[] = {
    {L"PNG", L"picture.png", "image/png"}, {L"image/png", L"picture.png", "image/png"}, {L"JFIF", L"picture.jpg", "image/jpeg"}, {L"JPEG", L"picture.jpg", "image/jpeg"},
    {L"image/jpeg", L"picture.jpg", "image/jpeg"}, {L"GIF", L"picture.gif", "image/gif"}, {L"image/gif", L"picture.gif", "image/gif"}, {L"image/webp", L"picture.webp", "image/webp"}};

static BOOL is_picture(const BYTE *p, size_t n, const char *kind) {
    if (strcmp(kind, "image/png") == 0) return n > 8 && memcmp(p, "\x89PNG\r\n\x1a\n", 8) == 0;
    if (strcmp(kind, "image/jpeg") == 0) return n > 3 && p[0] == 0xff && p[1] == 0xd8 && p[2] == 0xff;
    if (strcmp(kind, "image/gif") == 0) return n > 6 && memcmp(p, "GIF8", 4) == 0;
    return n > 12 && memcmp(p, "RIFF", 4) == 0 && memcmp(p + 8, "WEBP", 4) == 0;
}

/* Where the pixels of a bitmap in memory start, or 0 if it is none. */
static size_t pixels_at(const BYTE *p, size_t n) {
    BITMAPINFOHEADER h;
    if (n < sizeof h) return 0;
    memcpy(&h, p, sizeof h);
    if (h.biSize < sizeof h || h.biSize > n || h.biWidth <= 0 || h.biHeight == 0) return 0;
    size_t colors = h.biClrUsed ? h.biClrUsed : h.biBitCount <= 8 ? (size_t)1 << h.biBitCount : 0;
    if (colors > 256) colors = 0;
    size_t at = h.biSize + colors * 4 + (h.biSize == sizeof h && h.biCompression == BI_BITFIELDS ? 12 : 0);
    return at < n ? at : 0;
}

/* Writes a bitmap as a PNG file, through a bitmap file in memory. */
static BOOL write_bitmap(const WCHAR *path, const BYTE *p, size_t n) {
    size_t at = pixels_at(p, n);
    BITMAPFILEHEADER h = {0x4d42, 0, 0, 0, 0};
    IWICImagingFactory *wic = NULL;
    IWICStream *in = NULL, *out = NULL;
    IWICBitmapDecoder *from = NULL;
    IWICBitmapFrameDecode *frame = NULL;
    IWICBitmapEncoder *to = NULL;
    IWICBitmapFrameEncode *page = NULL;
    if (!at) return FALSE;
    h.bfOffBits = (DWORD)(sizeof h + at);
    h.bfSize = (DWORD)(sizeof h + n);
    BYTE *file = bn_alloc(sizeof h + n);
    memcpy(file, &h, sizeof h);
    memcpy(file + sizeof h, p, n);
    HRESULT hr = CoCreateInstance(&CLSID_WICImagingFactory, NULL, CLSCTX_INPROC_SERVER, &IID_IWICImagingFactory, (void **)&wic);
    if (SUCCEEDED(hr)) hr = IWICImagingFactory_CreateStream(wic, &in);
    if (SUCCEEDED(hr)) hr = IWICStream_InitializeFromMemory(in, file, (DWORD)(sizeof h + n));
    if (SUCCEEDED(hr)) hr = IWICImagingFactory_CreateDecoderFromStream(wic, (IStream *)in, NULL, WICDecodeMetadataCacheOnLoad, &from);
    if (SUCCEEDED(hr)) hr = IWICBitmapDecoder_GetFrame(from, 0, &frame);
    if (SUCCEEDED(hr)) hr = IWICImagingFactory_CreateStream(wic, &out);
    if (SUCCEEDED(hr)) hr = IWICStream_InitializeFromFilename(out, path, GENERIC_WRITE);
    if (SUCCEEDED(hr)) hr = IWICImagingFactory_CreateEncoder(wic, &GUID_ContainerFormatPng, NULL, &to);
    if (SUCCEEDED(hr)) hr = IWICBitmapEncoder_Initialize(to, (IStream *)out, WICBitmapEncoderNoCache);
    if (SUCCEEDED(hr)) hr = IWICBitmapEncoder_CreateNewFrame(to, &page, NULL);
    if (SUCCEEDED(hr)) hr = IWICBitmapFrameEncode_Initialize(page, NULL);
    if (SUCCEEDED(hr)) hr = IWICBitmapFrameEncode_WriteSource(page, (IWICBitmapSource *)frame, NULL);
    if (SUCCEEDED(hr)) hr = IWICBitmapFrameEncode_Commit(page);
    if (SUCCEEDED(hr)) hr = IWICBitmapEncoder_Commit(to);
    if (page) IWICBitmapFrameEncode_Release(page);
    if (to) IWICBitmapEncoder_Release(to);
    if (out) IWICStream_Release(out);
    if (frame) IWICBitmapFrameDecode_Release(frame);
    if (from) IWICBitmapDecoder_Release(from);
    if (in) IWICStream_Release(in);
    if (wic) IWICImagingFactory_Release(wic);
    free(file);
    if (FAILED(hr)) DeleteFileW(path);
    return SUCCEEDED(hr);
}

static double size_of(const WCHAR *path) {
    WIN32_FILE_ATTRIBUTE_DATA a;
    if (!GetFileAttributesExW(path, GetFileExInfoStandard, &a) || a.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) return -1;
    return (double)a.nFileSizeHigh * 4294967296.0 + a.nFileSizeLow;
}

static BOOL has_picture(IDataObject *data) {
    for (size_t i = 0; i < ARRAYSIZE(pictures); i++) if (has(data, named(pictures[i].name))) return TRUE;
    return has(data, CF_DIBV5) || has(data, CF_DIB);
}

/* A picture that is in no file. Those with more than `most` bytes are only named. */
static BOOL add_picture(List *l, IDataObject *data, double most) {
    WCHAR path[MAX_PATH];
    size_t n = 0;
    for (size_t i = 0; i < ARRAYSIZE(pictures); i++) {
        BYTE *p = has(data, named(pictures[i].name)) ? read(data, named(pictures[i].name), -1, &n) : NULL;
        BOOL good = p && is_picture(p, n, pictures[i].kind), large = good && most > 0 && (double)n > most;
        if (large) add_file(l, pictures[i].file, L"", pictures[i].kind, (double)n, "b");
        BOOL ok = good && !large && new_path(pictures[i].file, path) && write_file(path, p, n);
        if (ok) add_file(l, pictures[i].file, path, pictures[i].kind, (double)n, "t");
        free(p);
        if (large || ok) return TRUE;
    }
    static const CLIPFORMAT bitmaps[] = {CF_DIBV5, CF_DIB};
    for (size_t i = 0; i < ARRAYSIZE(bitmaps); i++) {
        BYTE *p = has(data, bitmaps[i]) ? read(data, bitmaps[i], -1, &n) : NULL;
        BOOL ok = p && new_path(L"picture.png", path) && write_bitmap(path, p, n);
        free(p);
        if (!ok) continue;
        double size = size_of(path);
        BOOL large = most > 0 && size > most;
        if (large) DeleteFileW(path);
        add_file(l, L"picture.png", large ? L"" : path, "image/png", size, large ? "b" : "t");
        return TRUE;
    }
    return FALSE;
}

/* ---- files ---- */

static void add_path(List *l, const WCHAR *path, double most) {
    double size = size_of(path);
    BOOL large = most > 0 && size > most;
    add_file(l, PathFindFileNameW(path), large ? L"" : path, kind_of(path), size, large ? "b" : "");
}

static int add_paths(List *l, IDataObject *data, double most) {
    FORMATETC f = {CF_HDROP, NULL, DVASPECT_CONTENT, -1, TYMED_HGLOBAL};
    STGMEDIUM m;
    if (FAILED(IDataObject_GetData(data, &f, &m))) return 0;
    HDROP h = (HDROP)m.hGlobal;
    UINT n = min(DragQueryFileW(h, 0xffffffff, NULL, 0), MOST_FILES);
    for (UINT i = 0; i < n; i++) {
        UINT size = DragQueryFileW(h, i, NULL, 0);
        WCHAR *w = bn_alloc(((size_t)size + 1) * sizeof *w);
        DragQueryFileW(h, i, w, size + 1);
        add_path(l, w, most);
        free(w);
    }
    ReleaseStgMedium(&m);
    return (int)n;
}

/* Files that only the other program has, such as what is attached to a mail or a picture of a page: it says what they are
 * called, and has the bytes of each. */
static int add_promised(List *l, IDataObject *data, int how, double most) {
    size_t n = 0;
    int some = 0;
    FILEGROUPDESCRIPTORW *g = (FILEGROUPDESCRIPTORW *)(void *)read(data, named(CFSTR_FILEDESCRIPTORW), -1, &n);
    if (!g) return 0;
    size_t there = n >= sizeof(UINT) ? (n - offsetof(FILEGROUPDESCRIPTORW, fgd)) / sizeof(FILEDESCRIPTORW) : 0;
    UINT count = there ? (UINT)min(min((size_t)g->cItems, there), 1000) : 0;
    for (UINT i = 0; i < count; i++) {
        const FILEDESCRIPTORW *d = &g->fgd[i];
        WCHAR name[MAX_PATH + 1], path[MAX_PATH];
        if (d->dwFlags & FD_ATTRIBUTES && d->dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        memcpy(name, d->cFileName, sizeof d->cFileName);
        name[MAX_PATH] = 0;
        const WCHAR *plain = PathFindFileNameW(name);
        double size = d->dwFlags & FD_FILESIZE ? (double)d->nFileSizeHigh * 4294967296.0 + d->nFileSizeLow : -1;
        if (how == BN_LOOK) { add_file(l, plain, L"", kind_of(plain), size, ""); some++; continue; }
        if (most > 0 && size > most) { add_file(l, plain, L"", kind_of(plain), size, "b"); some++; continue; }
        size_t len = 0;
        BYTE *p = read(data, named(CFSTR_FILECONTENTS), (LONG)i, &len);
        /* The memory may be larger than what is in it. */
        if (p && size >= 0 && size < (double)len) len = (size_t)size;
        BOOL large = p && most > 0 && (double)len > most;
        if (large) add_file(l, plain, L"", kind_of(plain), (double)len, "b");
        else if (p && new_path(plain, path) && write_file(path, p, len)) add_file(l, plain, path, kind_of(plain), (double)len, "t");
        else some--;
        some++;
        free(p);
    }
    free(g);
    return some;
}

/* ---- links and texts ---- */

/* The address that is handed over, or NULL. */
static WCHAR *address(IDataObject *data) {
    size_t n = 0;
    WCHAR *u = (WCHAR *)(void *)read(data, named(CFSTR_INETURLW), -1, &n);
    if (!u) {
        char *a = (char *)read(data, named(CFSTR_INETURLA), -1, &n);
        if (!a) return NULL;
        int len = MultiByteToWideChar(CP_ACP, 0, a, -1, NULL, 0);
        u = bn_alloc(((size_t)max(len, 0) + 1) * sizeof *u);
        MultiByteToWideChar(CP_ACP, 0, a, -1, u, len);
        free(a);
    }
    u[wcscspn(u, L"\r\n")] = 0;
    if (wcslen(u) <= LONGEST_ADDRESS && *u) return u;
    free(u);
    return NULL;
}

static BOOL is_web(const WCHAR *u) { return _wcsnicmp(u, L"http://", 7) == 0 || _wcsnicmp(u, L"https://", 8) == 0; }

/* A file of this computer that is named by an address. */
static BOOL is_here(const WCHAR *u, WCHAR path[MAX_PATH]) {
    DWORD n = MAX_PATH;
    return _wcsnicmp(u, L"file:", 5) == 0 && SUCCEEDED(PathCreateFromUrlW(u, path, &n, 0)) && !PathIsUNCW(path) && GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES;
}

/* What was marked of the page that the text comes from. The numbers in front of it count bytes. */
static char *html(IDataObject *data) {
    static const char *const names[] = {"StartFragment:", "EndFragment:"};
    size_t n = 0, at[2] = {0, 0};
    char *all = (char *)read(data, named(L"HTML Format"), -1, &n);
    if (!all) return NULL;
    n = strnlen(all, n);
    for (int i = 0; i < 2; i++) {
        const char *p = strstr(all, names[i]);
        at[i] = p ? (size_t)strtoul(p + strlen(names[i]), NULL, 10) : 0;
    }
    char *out = NULL;
    if (at[0] && at[0] < at[1] && at[1] <= n) {
        out = bn_alloc(at[1] - at[0] + 1);
        memcpy(out, all + at[0], at[1] - at[0]);
    }
    free(all);
    return out;
}

BOOL bn_has_goods(IDataObject *data, BOOL *text) {
    *text = has(data, CF_UNICODETEXT);
    return *text || has(data, CF_HDROP) || has(data, named(CFSTR_FILEDESCRIPTORW)) || has(data, named(CFSTR_INETURLW)) || has(data, named(CFSTR_INETURLA)) || has(data, named(L"HTML Format")) || has_picture(data);
}

char *bn_goods(IDataObject *data, int how, double most) {
    List l = {bn_alloc(1), 0};
    WCHAR path[MAX_PATH], *u = address(data);
    BOOL files = has(data, CF_HDROP) && add_paths(&l, data, how == BN_READ ? most : 0) > 0;
    if (!files && has(data, named(CFSTR_FILEDESCRIPTORW))) files = add_promised(&l, data, how, most) > 0;
    if (!files && u && is_here(u, path)) { add_path(&l, path, how == BN_READ ? most : 0); files = TRUE; }
    if (how == BN_READ && !files) files = add_picture(&l, data, most);
    if (u && is_web(u)) { char *s = bn_narrow(u, -1); add_part(&l, BN_GOODS_LINK, s); free(s); }
    free(u);
    if (how == BN_READ) {
        size_t n = 0;
        WCHAR *t = has(data, CF_UNICODETEXT) ? (WCHAR *)(void *)read(data, CF_UNICODETEXT, -1, &n) : NULL;
        char *h = has(data, named(L"HTML Format")) ? html(data) : NULL;
        if (t) {
            bn_set_breaks(t, L'\n');
            char *s = bn_narrow(t, -1);
            if (*s) add_part(&l, BN_GOODS_TEXT, s);
            free(s);
        }
        if (h) add_part(&l, BN_GOODS_HTML, h);
        free(t);
        free(h);
        return l.p;
    }
    /* What it is that is dragged, where only that can be told. */
    if (has(data, CF_UNICODETEXT)) add_part(&l, BN_GOODS_KIND, "text/plain");
    if (has(data, named(L"HTML Format"))) add_part(&l, BN_GOODS_KIND, "text/html");
    if (!files && has_picture(data)) {
        const char *kind = "image/png";
        for (size_t i = ARRAYSIZE(pictures); i-- > 0;) if (has(data, named(pictures[i].name))) kind = pictures[i].kind;
        add_part(&l, BN_GOODS_KIND, kind);
    }
    return l.p;
}

char *bn_pasted(double most) {
    IDataObject *data = NULL;
    /* Other programs keep it only for a moment. */
    for (int i = 0; i < 10 && FAILED(OleGetClipboard(&data)); i++) { data = NULL; Sleep(5); }
    if (!data) return bn_alloc(1);
    from_clipboard = TRUE;
    char *all = bn_goods(data, BN_READ, most);
    from_clipboard = FALSE;
    IDataObject_Release(data);
    return all;
}

BOOL bn_pasteable(void) {
    static const WCHAR *const names[] = {L"HTML Format", L"PNG", CFSTR_FILEDESCRIPTORW};
    BOOL any = IsClipboardFormatAvailable(CF_HDROP) || IsClipboardFormatAvailable(CF_DIB) || IsClipboardFormatAvailable(CF_DIBV5);
    for (size_t i = 0; i < ARRAYSIZE(names); i++) any |= IsClipboardFormatAvailable(named(names[i]));
    return any;
}
