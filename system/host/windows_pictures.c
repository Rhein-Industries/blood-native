/* Ported from nsh crates/nsh-platform-windows/src/{tray,notifications,image}.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
 * Pictures for icons, menus and the clipboard: read with the codecs of Windows. */
#include "windows_host.h"
#include <shlobj.h>
#include <shlwapi.h>
#include <d2d1.h> /* behind the others, whose macros it takes away */
#include <stdlib.h>
#include <string.h>
#include <wincodec.h>

/* The names of these come with some toolchains only. */
static const GUID wic_factory = {0xcacaf262, 0x9370, 0x4615, {0xa1, 0x3b, 0x9f, 0x55, 0x39, 0xda, 0x4c, 0x0a}};
static const GUID i_wic_factory = {0xec5ec8a9, 0xc395, 0x4314, {0x9c, 0x77, 0x54, 0xd7, 0xa9, 0x35, 0xff, 0x70}};
static const GUID bgra = {0x6fddc324, 0x4e03, 0x4bfe, {0xb1, 0x85, 0x3d, 0x77, 0x76, 0x8d, 0xc9, 0x0f}};
static const GUID flat_bgra = {0x6fddc324, 0x4e03, 0x4bfe, {0xb1, 0x85, 0x3d, 0x77, 0x76, 0x8d, 0xc9, 0x10}};
static const GUID png_format = {0x1b7cfaf4, 0x713f, 0x473c, {0xbb, 0xcd, 0x61, 0x37, 0x42, 0x5f, 0xae, 0xaf}};

static IWICImagingFactory *factory(void) {
    IWICImagingFactory *f = NULL;
    CoCreateInstance(&wic_factory, NULL, CLSCTX_INPROC_SERVER, &i_wic_factory, (void **)&f);
    return f;
}

static IWICBitmapSource *first_frame(IWICImagingFactory *f, const WCHAR *path, const uint8_t *bytes, size_t len) {
    IWICBitmapDecoder *d = NULL;
    IWICBitmapFrameDecode *frame = NULL;
    IStream *s = path ? NULL : SHCreateMemStream(bytes, (UINT)len);
    if (path) IWICImagingFactory_CreateDecoderFromFilename(f, path, NULL, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &d);
    else if (s) IWICImagingFactory_CreateDecoderFromStream(f, s, NULL, WICDecodeMetadataCacheOnDemand, &d);
    if (d) IWICBitmapDecoder_GetFrame(d, 0, &frame);
    DROP(d);
    DROP(s);
    return (IWICBitmapSource *)frame;
}

/* --- Shapes from SVG files --- */

typedef struct Svg Svg;
typedef HRESULT(STDMETHODCALLTYPE *CreateSvg)(ID2D1RenderTarget *, IStream *, D2D1_SIZE_F, Svg **);
typedef void(STDMETHODCALLTYPE *DrawSvg)(ID2D1RenderTarget *, Svg *);
typedef void(STDMETHODCALLTYPE *GetRoot)(Svg *, void **);
typedef HRESULT(STDMETHODCALLTYPE *RemoveAttribute)(void *, const WCHAR *);
/* The places of these methods in ID2D1DeviceContext5, ID2D1SvgDocument and ID2D1SvgElement. */
enum { CREATE_SVG = 115, DRAW_SVG = 116, GET_ROOT = 7, REMOVE_ATTRIBUTE = 23 };
#define METHOD(Type, object, place) ((Type)(void (*)(void))(*(FARPROC **)(void *)(object))[place])

static BOOL draw_svg(IWICImagingFactory *f, IStream *in, int side, Picture *out) {
    static const GUID i_factory = {0x06152247, 0x6f50, 0x465a, {0x92, 0x45, 0x11, 0x8b, 0xfd, 0x3b, 0x60, 0x07}};
    static const GUID i_context5 = {0x7836d248, 0x68cc, 0x4df6, {0xb9, 0xe8, 0xde, 0x99, 0x1b, 0xf6, 0x2e, 0xb7}};
    HRESULT(WINAPI *make)(int, REFIID, const void *, void **);
    FARPROC p = of_library(L"d2d1.dll", "D2D1CreateFactory");
    ID2D1Factory *d2d = NULL;
    IWICBitmap *on = NULL;
    ID2D1RenderTarget *target = NULL, *context = NULL;
    Svg *svg = NULL;
    BOOL ok = FALSE;
    memcpy(&make, &p, sizeof make);
    if (!make || FAILED(make(0, &i_factory, NULL, (void **)&d2d))) return FALSE;
    IWICImagingFactory_CreateBitmap(f, (UINT)side, (UINT)side, &flat_bgra, WICBitmapCacheOnLoad, &on);
    D2D1_RENDER_TARGET_PROPERTIES how = {.type = D2D1_RENDER_TARGET_TYPE_DEFAULT, .dpiX = 96, .dpiY = 96};
    if (on) ID2D1Factory_CreateWicBitmapRenderTarget(d2d, on, &how, &target);
    /* From Windows 10 version 1703 on. */
    if (target) ID2D1RenderTarget_QueryInterface(target, &i_context5, (void **)&context);
    D2D1_SIZE_F size = {(float)side, (float)side};
    if (context && SUCCEEDED(METHOD(CreateSvg, context, CREATE_SVG)(context, in, size, &svg)) && svg) {
        void *root = NULL;
        METHOD(GetRoot, svg, GET_ROOT)(svg, &root);
        if (root) {
            /* So that its view box fills the room. */
            METHOD(RemoveAttribute, root, REMOVE_ATTRIBUTE)(root, L"width");
            METHOD(RemoveAttribute, root, REMOVE_ATTRIBUTE)(root, L"height");
        }
        DROP(root);
        ID2D1RenderTarget_BeginDraw(context);
        ID2D1RenderTarget_Clear(context, NULL);
        METHOD(DrawSvg, context, DRAW_SVG)(context, svg);
        ok = SUCCEEDED(ID2D1RenderTarget_EndDraw(context, NULL, NULL));
    }
    if (ok) {
        *out = (Picture){side, side, alloc((size_t)side * (size_t)side * 4)};
        ok = SUCCEEDED(IWICBitmap_CopyPixels(on, NULL, (UINT)side * 4, (UINT)side * (UINT)side * 4, out->bits));
        if (!ok) free(out->bits);
    }
    DROP(svg);
    DROP(context);
    DROP(target);
    DROP(on);
    DROP(d2d);
    return ok;
}

/* Black on a light taskbar, white on a dark one. */
static void tint(Picture *p, BOOL flat) {
    DWORD light = 1, size = sizeof light;
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", L"SystemUsesLightTheme", RRF_RT_REG_DWORD, NULL, &light, &size) != ERROR_SUCCESS) light = 0;
    for (int i = 0; i < p->w * p->h; i++) {
        BYTE *c = p->bits + i * 4;
        c[0] = c[1] = c[2] = light ? 0 : flat ? c[3] : 255;
    }
}

/* --- Reading --- */

BOOL picture_of(const WCHAR *path, const uint8_t *bytes, size_t len, int side, BOOL flat, Picture *out) {
    IWICImagingFactory *f = factory();
    IWICFormatConverter *c = NULL;
    IWICBitmapScaler *scaler = NULL;
    BOOL ok = FALSE;
    if (!f) return FALSE;
    if (path && side && _wcsicmp(PathFindExtensionW(path), L".svg") == 0) {
        IStream *s = NULL;
        if (SUCCEEDED(SHCreateStreamOnFileEx(path, STGM_READ, 0, FALSE, NULL, &s))) ok = draw_svg(f, s, side, out);
        DROP(s);
        if (ok) tint(out, flat);
        DROP(f);
        return ok;
    }
    IWICBitmapSource *from = first_frame(f, path, bytes, len), *use = from;
    UINT w = 0, h = 0;
    if (from) IWICBitmapSource_GetSize(from, &w, &h);
    if (w && h && w < 32768 && h < 32768) {
        UINT most = max(w, h), to_w = side ? max(w * (UINT)side / most, 1) : w, to_h = side ? max(h * (UINT)side / most, 1) : h;
        if ((to_w != w || to_h != h) && SUCCEEDED(IWICImagingFactory_CreateBitmapScaler(f, &scaler)) && SUCCEEDED(IWICBitmapScaler_Initialize(scaler, from, to_w, to_h, WICBitmapInterpolationModeFant))) {
            use = (IWICBitmapSource *)scaler;
            w = to_w;
            h = to_h;
        }
        ok = SUCCEEDED(IWICImagingFactory_CreateFormatConverter(f, &c)) &&
             SUCCEEDED(IWICFormatConverter_Initialize(c, use, flat ? &flat_bgra : &bgra, WICBitmapDitherTypeNone, NULL, 0, WICBitmapPaletteTypeCustom));
        if (ok) {
            /* An icon is a square, with the picture in the middle. */
            int box_w = side ? side : (int)w, box_h = side ? side : (int)h;
            *out = (Picture){box_w, box_h, alloc((size_t)box_w * (size_t)box_h * 4)};
            size_t at = ((size_t)(box_h - (int)h) / 2 * (size_t)box_w + (size_t)(box_w - (int)w) / 2) * 4;
            ok = SUCCEEDED(IWICFormatConverter_CopyPixels(c, NULL, (UINT)box_w * 4, (UINT)((size_t)box_w * (size_t)box_h * 4 - at), out->bits + at));
            if (!ok) free(out->bits);
        }
    }
    DROP(c);
    DROP(scaler);
    DROP(from);
    DROP(f);
    return ok;
}

HBITMAP bitmap_of(const Picture *p) {
    BITMAPINFO b;
    void *bits = NULL;
    memset(&b, 0, sizeof b);
    b.bmiHeader.biSize = sizeof b.bmiHeader;
    b.bmiHeader.biWidth = p->w;
    b.bmiHeader.biHeight = -p->h; /* from the top on */
    b.bmiHeader.biPlanes = 1;
    b.bmiHeader.biBitCount = 32;
    HBITMAP made = CreateDIBSection(NULL, &b, DIB_RGB_COLORS, &bits, NULL, 0);
    if (made && bits) memcpy(bits, p->bits, (size_t)p->w * (size_t)p->h * 4);
    return made;
}

HICON icon_of(const Picture *p) {
    /* The opacity is with the colors, so that the mask can stay empty. */
    size_t row = (size_t)((p->w + 15) / 16 * 2);
    BYTE *none = alloc(row * (size_t)p->h);
    ICONINFO i = {TRUE, 0, 0, CreateBitmap(p->w, p->h, 1, 1, none), bitmap_of(p)};
    HICON icon = CreateIconIndirect(&i);
    if (i.hbmMask) DeleteObject(i.hbmMask);
    if (i.hbmColor) DeleteObject(i.hbmColor);
    free(none);
    return icon;
}

BYTE *png_of(const uint8_t *bytes, size_t len, size_t *size) {
    IWICImagingFactory *f = factory();
    IWICBitmapEncoder *e = NULL;
    IWICBitmapFrameEncode *frame = NULL;
    IStream *s = NULL;
    BYTE *out = NULL;
    HGLOBAL all = NULL;
    IWICBitmapSource *from = f ? first_frame(f, NULL, bytes, len) : NULL;
    if (from && SUCCEEDED(CreateStreamOnHGlobal(NULL, TRUE, &s)) && SUCCEEDED(IWICImagingFactory_CreateEncoder(f, &png_format, NULL, &e)) &&
        SUCCEEDED(IWICBitmapEncoder_Initialize(e, s, WICBitmapEncoderNoCache)) && SUCCEEDED(IWICBitmapEncoder_CreateNewFrame(e, &frame, NULL)) &&
        SUCCEEDED(IWICBitmapFrameEncode_Initialize(frame, NULL)) && SUCCEEDED(IWICBitmapFrameEncode_WriteSource(frame, from, NULL)) &&
        SUCCEEDED(IWICBitmapFrameEncode_Commit(frame)) && SUCCEEDED(IWICBitmapEncoder_Commit(e)) && SUCCEEDED(GetHGlobalFromStream(s, &all))) {
        STATSTG st;
        const void *p = GlobalLock(all);
        if (p && SUCCEEDED(IStream_Stat(s, &st, STATFLAG_NONAME))) {
            *size = (size_t)st.cbSize.QuadPart;
            out = alloc(*size);
            memcpy(out, p, *size);
        }
        GlobalUnlock(all);
    }
    DROP(frame);
    DROP(e);
    DROP(s);
    DROP(from);
    DROP(f);
    return out;
}
