/* Ported from nsh crates/nsh-platform-windows/src/system.rs and crates/nsh-core/src/platform/clipboard.rs (Apache-2.0,
 * Copyright 2026 Longbridge), changed.
 * Texts, HTML, pictures and files on the clipboard. */
#include "windows_host.h"
#include <shellapi.h>
#include <shlobj.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static UINT html_format, png_format, effect_format;

static void formats(void) {
    if (html_format) return;
    html_format = RegisterClipboardFormatW(L"HTML Format");
    png_format = RegisterClipboardFormatW(L"PNG");
    effect_format = RegisterClipboardFormatW(L"Preferred DropEffect");
}

/* Another program may have it open for a moment. */
static BOOL open_clipboard(const char *tag) {
    formats();
    for (int i = 0; i < 20; i++) {
        if (OpenClipboard(helper)) return TRUE;
        Sleep(10);
    }
    failed(tag, BN_NO_DENIED, "another program keeps the clipboard to itself");
    return FALSE;
}

/* --- Writing --- */

/* What goes there next. It is made before the clipboard is emptied, so that the user keeps what was there if this fails. */
typedef struct { UINT format; HGLOBAL all; } Given;
static Given *given;
static int n_given;

static BOOL give(UINT format, const void *head, size_t head_len, const void *bytes, size_t len) {
    HGLOBAL all = GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, head_len + len);
    BYTE *p = all ? GlobalLock(all) : NULL;
    if (!p) return FALSE;
    if (head_len) memcpy(p, head, head_len);
    if (len) memcpy(p + head_len, bytes, len);
    GlobalUnlock(all);
    given = realloc(given, (size_t)(n_given + 1) * sizeof *given);
    if (!given) abort();
    given[n_given].format = format;
    given[n_given++].all = all;
    return TRUE;
}

/* A head that says in bytes where the page and the piece of it begin and end. */
static BOOL give_html(const char *html) {
    static const char before[] = "<html><body>\r\n<!--StartFragment-->", after[] = "<!--EndFragment-->\r\n</body></html>";
    static const char head[] = "Version:0.9\r\nStartHTML:%010zu\r\nEndHTML:%010zu\r\nStartFragment:%010zu\r\nEndFragment:%010zu\r\n";
    size_t page = (size_t)snprintf(NULL, 0, head, (size_t)0, (size_t)0, (size_t)0, (size_t)0), from = page + sizeof before - 1, to = from + strlen(html), end = to + sizeof after - 1;
    char *all = alloc(end + 1);
    snprintf(all, end + 1, head, page, end, from, to);
    strcat(all, before);
    strcat(all, html);
    strcat(all, after);
    BOOL ok = give(html_format, NULL, 0, all, end + 1);
    free(all);
    return ok;
}

/* Programs for Windows want both of the characters that end a line. */
static BOOL give_lines(const WCHAR *text) {
    size_t n = 0;
    WCHAR *lines = alloc((wcslen(text) * 2 + 1) * sizeof *lines);
    for (const WCHAR *c = text; *c; c++) {
        if (*c == L'\n' && (c == text || c[-1] != L'\r')) lines[n++] = L'\r';
        lines[n++] = *c;
    }
    BOOL ok = give(CF_UNICODETEXT, NULL, 0, lines, (n + 1) * sizeof *lines);
    free(lines);
    return ok;
}

static BOOL give_text(In *in) {
    WCHAR *text = in_wide(in);
    char *html = in_u8(in) ? in_text(in) : NULL;
    BOOL ok = give_lines(text);
    if (html) ok = give_html(html) && ok;
    free(text);
    free(html);
    return ok;
}

static BOOL give_picture(In *in) {
    size_t len;
    const uint8_t *bytes = in_part(in, &len);
    Picture p;
    BITMAPV5HEADER h;
    if (!picture_of(NULL, bytes, len, 0, FALSE, &p)) return FALSE;
    memset(&h, 0, sizeof h);
    h.bV5Size = sizeof h;
    h.bV5Width = p.w;
    h.bV5Height = p.h; /* from the bottom on, as every program understands */
    h.bV5Planes = 1;
    h.bV5BitCount = 32;
    h.bV5Compression = BI_BITFIELDS;
    h.bV5SizeImage = (DWORD)p.w * (DWORD)p.h * 4;
    h.bV5RedMask = 0xff0000;
    h.bV5GreenMask = 0xff00;
    h.bV5BlueMask = 0xff;
    h.bV5AlphaMask = 0xff000000;
    h.bV5CSType = 0x73524742; /* sRGB */
    h.bV5Intent = LCS_GM_IMAGES;
    size_t row = (size_t)p.w * 4;
    BYTE *turned = alloc(row * (size_t)p.h), *png = NULL;
    for (int y = 0; y < p.h; y++) memcpy(turned + (size_t)y * row, p.bits + (size_t)(p.h - 1 - y) * row, row);
    BOOL ok = give(CF_DIBV5, &h, sizeof h, turned, row * (size_t)p.h);
    /* It keeps the opacity in more programs, and other apps like this one get the file as it was. */
    size_t size = len;
    if (len < 8 || memcmp(bytes, "\x89PNG", 4) != 0) png = png_of(bytes, len, &size);
    if (png || (len >= 8 && memcmp(bytes, "\x89PNG", 4) == 0)) give(png_format, NULL, 0, png ? png : bytes, size);
    free(png);
    free(turned);
    free(p.bits);
    return ok;
}

static BOOL give_files(In *in) {
    WCHAR **paths = in_wides(in);
    DROPFILES head = {.pFiles = sizeof head, .fWide = TRUE};
    DWORD copy = DROPEFFECT_COPY;
    size_t n = 0, at = 0;
    BOOL ok = *paths != NULL;
    for (WCHAR **p = paths; *p; p++) {
        ok &= as_explorer(*p);
        n += wcslen(*p) + 1;
    }
    WCHAR *list = alloc((n + 1) * sizeof *list);
    for (WCHAR **p = paths; *p; p++) {
        wcscpy(list + at, *p);
        at += wcslen(*p) + 1;
    }
    ok = ok && give(CF_HDROP, &head, sizeof head, list, (n + 1) * sizeof *list) && give(effect_format, NULL, 0, &copy, sizeof copy);
    free(list);
    free_wides(paths);
    return ok;
}

/* A text for every program goes in the format that all of them read, and so does a page. */
static BOOL is_plain(const char *kind) { return _stricmp(kind, "text/plain") == 0 || _stricmp(kind, "text/plain;charset=utf-8") == 0; }
static BOOL is_page(const char *kind) { return _stricmp(kind, "text/html") == 0; }

static UINT format_of(const char *kind) {
    WCHAR *name = wide(kind);
    UINT format = RegisterClipboardFormatW(name);
    free(name);
    return format;
}

/* Data of kinds of the app's own lies in a format with the name of its MIME type, which another copy of it reads. */
static BOOL give_data(In *in) {
    uint32_t count = in_u32(in);
    BOOL ok = count > 0;
    for (; ok && count > 0 && in->at < in->end; count--) {
        char *kind = in_text(in);
        size_t len;
        const uint8_t *bytes = in_part(in, &len);
        char *text = alloc(len + 1);
        if (len) memcpy(text, bytes, len);
        if (is_plain(kind)) {
            WCHAR *letters = wide(text);
            ok = give_lines(letters);
            free(letters);
        } else if (is_page(kind)) ok = give_html(text);
        else if (!len) ok = FALSE; /* the clipboard takes nothing that is empty */
        else {
            ok = give(format_of(kind), NULL, 0, bytes, len);
            if (ok && _stricmp(kind, "image/png") == 0) ok = give(png_format, NULL, 0, bytes, len);
        }
        free(text);
        free(kind);
    }
    return ok;
}

static void copy(uint8_t kind, const char *tag, In *in) {
    formats();
    SetLastError(0);
    BOOL ok = kind == BN_ASK_COPY ? give_text(in) : kind == BN_ASK_COPY_IMAGE ? give_picture(in) : kind == BN_ASK_COPY_DATA ? give_data(in) : give_files(in);
    DWORD why = GetLastError();
    if (!ok) {
        if (kind == BN_ASK_COPY_IMAGE) failed(tag, BN_NO_INVALID, "Windows cannot read this picture");
        else if (kind == BN_ASK_COPY_FILES && !why) failed(tag, BN_NO_INVALID, "there are no files to copy, or Explorer has no way to write their paths");
        else if (kind == BN_ASK_COPY_DATA && !why) failed(tag, BN_NO_INVALID, "there is no data to copy, or a kind of it has no bytes");
        else failed_with(tag, HRESULT_FROM_WIN32(why ? why : ERROR_NOT_ENOUGH_MEMORY));
    } else if (open_clipboard(tag)) {
        EmptyClipboard();
        for (int i = 0; i < n_given; i++) {
            /* From then on it belongs to the clipboard. */
            if (SetClipboardData(given[i].format, given[i].all)) given[i].all = NULL;
            else ok = FALSE, why = GetLastError();
        }
        CloseClipboard();
        if (ok) done(tag);
        else failed_with(tag, HRESULT_FROM_WIN32(why));
    }
    while (n_given) if (given[--n_given].all) GlobalFree(given[n_given].all);
}

/* --- Reading --- */

/* What the clipboard holds in a format, with a zero of two bytes behind it, even if its length is odd. The caller frees it. */
static uint8_t *taken(UINT format, size_t *len) {
    HGLOBAL all = GetClipboardData(format);
    const void *p = all ? GlobalLock(all) : NULL;
    if (!p) return NULL;
    *len = GlobalSize(all);
    uint8_t *own = alloc(*len + 3);
    memcpy(own, p, *len);
    GlobalUnlock(all);
    return own;
}

static size_t place(const char *head, const char *name, size_t most) {
    const char *at = strstr(head, name);
    size_t n = at ? strtoul(at + strlen(name), NULL, 10) : 0;
    return n <= most ? n : 0;
}

/* The piece of a page that was copied, by the places in the head, else by the marks around it, else all of it. The caller
 * frees it. */
static char *piece_of(char *all) {
    static const char first[] = "<!--StartFragment-->", last[] = "<!--EndFragment-->";
    size_t len = strlen(all), from = 0, to = 0;
    char *page = strchr(all, '<');
    if (page) {
        char was = *page;
        *page = 0; /* only the head says places */
        from = place(all, "StartFragment:", len);
        to = place(all, "EndFragment:", len);
        *page = was;
    }
    if (!from || to < from) {
        char *a = strstr(all, first), *b = strstr(all, last);
        from = a && b ? (size_t)(a - all) + sizeof first - 1 : page ? (size_t)(page - all) : 0;
        to = a && b && b >= a ? (size_t)(b - all) : len;
    }
    char *s = alloc(to - from + 1);
    memcpy(s, all + from, to - from);
    return s;
}

/* One character ends a line in an app. */
static void end_lines_once(WCHAR *text) {
    size_t n = 0;
    for (size_t i = 0; text && text[i]; i++) if (text[i] != L'\r' || text[i + 1] != L'\n') text[n++] = text[i];
    if (text) text[n] = 0;
}

static void out_clipboard_text(Out *o) {
    size_t len = 0;
    WCHAR *text = (WCHAR *)(void *)taken(CF_UNICODETEXT, &len);
    char *html = (char *)taken(html_format, &len), *piece = html ? piece_of(html) : NULL;
    out_u8(o, text || piece);
    if (text || piece) {
        end_lines_once(text);
        out_wide(o, text ? text : L"");
        out_u8(o, piece != NULL);
        if (piece) out_text(o, piece);
    }
    free(text);
    free(html);
    free(piece);
}

/* The formats in which programs leave a picture as the bytes of its file. */
static const WCHAR *const picture_formats[] = {L"PNG", L"image/png", L"JPEG", L"image/jpeg", L"JFIF", L"image/gif", L"image/webp"};

static BOOL is_picture(const uint8_t *b, size_t n) {
    return (n >= 8 && memcmp(b, "\x89PNG\r\n\x1a\n", 8) == 0) || (n >= 3 && memcmp(b, "\xff\xd8\xff", 3) == 0) ||
           (n >= 6 && (memcmp(b, "GIF87a", 6) == 0 || memcmp(b, "GIF89a", 6) == 0)) || (n >= 12 && memcmp(b, "RIFF", 4) == 0 && memcmp(b + 8, "WEBP", 4) == 0) ||
           (n >= 2 && b[0] == 'B' && b[1] == 'M');
}

/* The bytes of a picture file. */
static uint8_t *clipboard_picture(size_t *size) {
    size_t len = 0;
    uint8_t *png;
    for (size_t i = 0; i < ARRAYSIZE(picture_formats); i++) {
        uint8_t *file = taken(RegisterClipboardFormatW(picture_formats[i]), &len);
        /* What says it is one and is none is passed over. */
        if (file && is_picture(file, len)) { *size = len; return file; }
        free(file);
    }
    /* A BMP file is this with a head of its own. */
    uint8_t *dib = taken(CF_DIBV5, &len);
    if (!dib) dib = taken(CF_DIB, &len);
    BITMAPINFOHEADER h;
    if (!dib || len < sizeof h) { free(dib); return NULL; }
    memcpy(&h, dib, sizeof h);
    DWORD colors = h.biBitCount <= 8 ? (h.biClrUsed ? h.biClrUsed : 1u << h.biBitCount) : h.biClrUsed;
    size_t bits = (size_t)h.biSize + (size_t)colors * 4 + (h.biSize == sizeof h && h.biCompression == BI_BITFIELDS ? 12 : 0);
    if (bits > len) { free(dib); return NULL; }
    BITMAPFILEHEADER f = {.bfType = 0x4d42, .bfSize = (DWORD)(sizeof f + len), .bfOffBits = (DWORD)(sizeof f + bits)};
    uint8_t *file = alloc(sizeof f + len);
    memcpy(file, &f, sizeof f);
    memcpy(file + sizeof f, dib, len);
    png = png_of(file, sizeof f + len, size);
    free(file);
    free(dib);
    return png;
}

static void paste_picture(const char *tag) {
    if (!open_clipboard(tag)) return;
    size_t size = 0;
    uint8_t *png = clipboard_picture(&size);
    CloseClipboard();
    Out o = event(BN_TELL_IMAGE, tag);
    out_u8(&o, png != NULL);
    if (png) out_bytes(&o, png, size);
    tell(&o);
    free(png);
}

static void paste_files(const char *tag) {
    if (!open_clipboard(tag)) return;
    HDROP all = (HDROP)GetClipboardData(CF_HDROP);
    UINT count = all ? DragQueryFileW(all, 0xffffffff, NULL, 0) : 0;
    Out o = event(BN_TELL_FILES, tag);
    out_u32(&o, count);
    for (UINT i = 0; i < count; i++) {
        UINT n = DragQueryFileW(all, i, NULL, 0);
        WCHAR *path = alloc((n + 1) * sizeof *path);
        DragQueryFileW(all, i, path, n + 1);
        out_wide(&o, path);
        free(path);
    }
    CloseClipboard();
    tell(&o);
}

static void paste_data(const char *tag, In *in) {
    char *kind = in_text(in);
    formats();
    UINT format = is_plain(kind) ? CF_UNICODETEXT : is_page(kind) ? html_format : format_of(kind);
    if (_stricmp(kind, "image/png") == 0 && !IsClipboardFormatAvailable(format)) format = png_format;
    if (!open_clipboard(tag)) { free(kind); return; }
    size_t len = 0;
    uint8_t *all = taken(format, &len);
    CloseClipboard();
    char *text = NULL;
    if (all && is_plain(kind)) {
        end_lines_once((WCHAR *)(void *)all);
        text = narrow((WCHAR *)(void *)all);
    } else if (all && is_page(kind)) text = piece_of((char *)all);
    Out o = event(BN_TELL_DATA, tag);
    out_text(&o, kind);
    out_u8(&o, all != NULL);
    if (all) out_bytes(&o, text ? (const void *)text : (const void *)all, text ? strlen(text) : len);
    tell(&o);
    free(text);
    free(all);
    free(kind);
}

void clipboard_ask(uint8_t kind, const char *tag, In *in) {
    Out o;
    switch (kind) {
    case BN_ASK_PASTE:
        if (!open_clipboard(tag)) return;
        o = event(BN_TELL_TEXT, tag);
        out_clipboard_text(&o);
        CloseClipboard();
        tell(&o);
        break;
    case BN_ASK_PASTE_IMAGE: paste_picture(tag); break;
    case BN_ASK_PASTE_DATA: paste_data(tag, in); break;
    case BN_ASK_PASTE_FILES: paste_files(tag); break;
    case BN_ASK_HAS_TEXT: case BN_ASK_HAS_IMAGE:
        formats();
        o = event(BN_TELL_HAS, tag);
        BOOL picture = IsClipboardFormatAvailable(CF_DIB) || IsClipboardFormatAvailable(CF_DIBV5);
        for (size_t i = 0; i < ARRAYSIZE(picture_formats); i++) picture |= IsClipboardFormatAvailable(RegisterClipboardFormatW(picture_formats[i]));
        out_u8(&o, kind == BN_ASK_HAS_TEXT ? IsClipboardFormatAvailable(CF_UNICODETEXT) != 0 : picture);
        tell(&o);
        break;
    default: copy(kind, tag, in); break;
    }
}
