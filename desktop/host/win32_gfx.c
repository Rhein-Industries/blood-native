/* Ported from nsh crates/nsh-platform-windows/src/gfx.rs, decor.rs and image.rs (Apache-2.0,
 * Copyright 2026 Longbridge), changed.
 *
 * Drawing for the Win32 host: the Direct2D device, groups, shadows, gradients and pictures. */
#include "win32_host.h"
#include <shlwapi.h>
#include <d3d11.h>
#include <dxgi1_3.h>
#include <math.h>
#include <wincodec.h>

/* From d2d1.h and d2d1effects.h, which C cannot read. */
STDAPI D2D1CreateFactory(UINT32 type, REFIID riid, const void *options, void **factory);
static const GUID IID_D2dFactory1 = {0xbb12d362, 0xdaee, 0x4b9a, {0xaa, 0x1d, 0x14, 0xba, 0x40, 0x1c, 0xfa, 0x1f}};
static const GUID CLSID_GaussianBlur = {0x1feb6d69, 0x2fe6, 0x4ac9, {0x8c, 0x58, 0x1d, 0x7f, 0x93, 0xe7, 0xa6, 0xa5}};
static const GUID IID_Bgra = {0x6fddc324, 0x4e03, 0x4bfe, {0xb1, 0x85, 0x3d, 0x77, 0x76, 0x8d, 0xc9, 0x10}}; /* 32bppPBGRA */

#define PI 3.14159265358979323846f

BnGfx bn_gfx;

static ID3D11Device *d3d;
static BnD2dDevice *device;
static IDXGISwapChain1 *swap;
static BnBitmap *screen, *target;
static int screen_w, screen_h;
static int shown; /* how many pictures the two buffers of the screen have had, up to 2 */
static UINT32 frame, age = 1;
static BOOL clipped;
static IWICImagingFactory *wic;

/* ---- matrices and boxes ---- */

static const BnMatrix unit = {1, 0, 0, 1, 0, 0};

BnMatrix bn_mul(BnMatrix p, BnMatrix q) {
    BnMatrix r = {p.a * q.a + p.b * q.c, p.a * q.b + p.b * q.d, p.c * q.a + p.d * q.c, p.c * q.b + p.d * q.d, p.e * q.a + p.f * q.c + q.e, p.e * q.b + p.f * q.d + q.f};
    return r;
}

BOOL bn_invert(BnMatrix m, BnMatrix *out) {
    double det = (double)m.a * m.d - (double)m.b * m.c;
    if (fabs(det) < 1e-12 || !isfinite(det)) return FALSE;
    out->a = (float)(m.d / det);
    out->b = (float)(-m.b / det);
    out->c = (float)(-m.c / det);
    out->d = (float)(m.a / det);
    out->e = (float)(((double)m.c * m.f - (double)m.d * m.e) / det);
    out->f = (float)(((double)m.b * m.e - (double)m.a * m.f) / det);
    return TRUE;
}

BnPoint bn_apply_to(BnMatrix m, float x, float y) {
    BnPoint p = {x * m.a + y * m.c + m.e, x * m.b + y * m.d + m.f};
    return p;
}

BnBox bn_box_of(BnMatrix m, BnBox b) {
    BnPoint p[4];
    p[0] = bn_apply_to(m, b.left, b.top);
    p[1] = bn_apply_to(m, b.right, b.top);
    p[2] = bn_apply_to(m, b.right, b.bottom);
    p[3] = bn_apply_to(m, b.left, b.bottom);
    BnBox r = {p[0].x, p[0].y, p[0].x, p[0].y};
    for (int i = 1; i < 4; i++) {
        r.left = min(r.left, p[i].x);
        r.top = min(r.top, p[i].y);
        r.right = max(r.right, p[i].x);
        r.bottom = max(r.bottom, p[i].y);
    }
    return r;
}

BnBox bn_overlap(BnBox a, BnBox b) {
    BnBox r = {max(a.left, b.left), max(a.top, b.top), min(a.right, b.right), min(a.bottom, b.bottom)};
    return r;
}

BOOL bn_empty(BnBox b) { return !(b.right > b.left && b.bottom > b.top); }

void bn_set_world(BnMatrix m) {
    bn_gfx.world = m;
    bn_gfx.dc->v->SetTransform(bn_gfx.dc, &m);
}

/* One clip at a time, already cut to those around it. It has to go before the target changes. */
static void clip_off(void) {
    if (clipped) bn_gfx.dc->v->PopAxisAlignedClip(bn_gfx.dc);
    clipped = FALSE;
}

/* The first row or column of dots whose middle is not before `at`. A middle that is all but on it counts
 * as on it: in a group the same place is counted from another corner, and comes out a hair off. */
static float first_dot(float at) { return ceilf(at * bn_gfx.scale - 0.5f - 1.0f / 256) / bn_gfx.scale; }

void bn_set_clip(BnBox b) {
    clip_off();
    bn_gfx.clip = b;
    /* Direct2D is given whole dots: at a scale such as 1.5 an edge can lie on the middle of one, and it
     * would be up to the hair which side gets it. */
    BnBox whole = {first_dot(b.left), first_dot(b.top), first_dot(b.right), first_dot(b.bottom)};
    BnMatrix was = bn_gfx.world;
    bn_gfx.dc->v->SetTransform(bn_gfx.dc, &unit);
    bn_gfx.dc->v->PushAxisAlignedClip(bn_gfx.dc, &whole, BN_AA_ALIASED);
    bn_gfx.dc->v->SetTransform(bn_gfx.dc, &was);
    clipped = TRUE;
}

/* ---- the device ---- */

BOOL bn_gfx_start(void) {
    if (bn_gfx.factory) return TRUE;
    return SUCCEEDED(D2D1CreateFactory(0, &IID_D2dFactory1, NULL, (void **)&bn_gfx.factory));
}

static BOOL open_device(void) {
    if (bn_gfx.dc) return TRUE;
    static const D3D_DRIVER_TYPE kinds[] = {D3D_DRIVER_TYPE_HARDWARE, D3D_DRIVER_TYPE_WARP};
    HRESULT hr = E_FAIL;
    for (int i = 0; i < 2 && FAILED(hr); i++) {
        hr = D3D11CreateDevice(NULL, kinds[i], NULL, D3D11_CREATE_DEVICE_BGRA_SUPPORT, NULL, 0, D3D11_SDK_VERSION, &d3d, NULL, NULL);
    }
    if (FAILED(hr)) return FALSE;
    IDXGIDevice1 *dxgi = NULL;
    hr = ID3D11Device_QueryInterface(d3d, &IID_IDXGIDevice1, (void **)&dxgi);
    if (SUCCEEDED(hr)) {
        /* What is drawn shows at the next refresh, not behind a queue of older pictures. */
        IDXGIDevice1_SetMaximumFrameLatency(dxgi, 1);
        hr = bn_gfx.factory->v->CreateDevice(bn_gfx.factory, dxgi, &device);
        IDXGIDevice1_Release(dxgi);
    }
    if (SUCCEEDED(hr)) hr = device->v->CreateDeviceContext(device, 0, &bn_gfx.dc);
    BnRgba black = {0, 0, 0, 1};
    if (SUCCEEDED(hr)) hr = bn_gfx.dc->v->CreateSolidColorBrush(bn_gfx.dc, &black, NULL, &bn_gfx.brush);
    if (FAILED(hr)) { bn_gfx_lost(); return FALSE; }
    return TRUE;
}

static BnBitmapProps props(uint32_t options, uint32_t alpha) {
    BnBitmapProps p = {{BN_FORMAT_BGRA, alpha}, 96 * bn_gfx.scale, 96 * bn_gfx.scale, options, NULL};
    return p;
}

/* The factory that knows the device: a window's pictures have to come from no other. */
static IDXGIFactory2 *factory_of(ID3D11Device *d) {
    IDXGIDevice1 *dxgi = NULL;
    IDXGIAdapter *adapter = NULL;
    IDXGIFactory2 *factory = NULL;
    if (SUCCEEDED(ID3D11Device_QueryInterface(d, &IID_IDXGIDevice1, (void **)&dxgi))) {
        if (SUCCEEDED(IDXGIDevice1_GetAdapter(dxgi, &adapter))) {
            if (FAILED(IDXGIAdapter_GetParent(adapter, &IID_IDXGIFactory2, (void **)&factory))) factory = NULL;
            IDXGIAdapter_Release(adapter);
        }
        IDXGIDevice1_Release(dxgi);
    }
    return factory;
}

static BOOL open_screen(HWND window, int w, int h) {
    if (swap && (w != screen_w || h != screen_h)) {
        bn_gfx.dc->v->SetTarget(bn_gfx.dc, NULL);
        BN_FREE(screen);
        shown = 0;
        if (FAILED(IDXGISwapChain1_ResizeBuffers(swap, 0, (UINT)w, (UINT)h, DXGI_FORMAT_UNKNOWN, 0))) return FALSE;
    }
    if (!swap) {
        IDXGIFactory2 *factory = factory_of(d3d);
        if (!factory) return FALSE;
        DXGI_SWAP_CHAIN_DESC1 d;
        memset(&d, 0, sizeof d);
        d.Width = (UINT)w;
        d.Height = (UINT)h;
        d.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        d.SampleDesc.Count = 1;
        d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        d.BufferCount = 2;
        d.Scaling = DXGI_SCALING_NONE; /* while resizing, the last picture stays in place */
        d.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
        d.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
        HRESULT hr = IDXGIFactory2_CreateSwapChainForHwnd(factory, (IUnknown *)d3d, window, &d, NULL, NULL, &swap);
        if (SUCCEEDED(hr)) IDXGIFactory2_MakeWindowAssociation(factory, window, DXGI_MWA_NO_ALT_ENTER | DXGI_MWA_NO_WINDOW_CHANGES);
        IDXGIFactory2_Release(factory);
        if (FAILED(hr)) return FALSE;
        shown = 0;
    }
    screen_w = w;
    screen_h = h;
    if (!screen) {
        IUnknown *surface = NULL;
        if (FAILED(IDXGISwapChain1_GetBuffer(swap, 0, &IID_IDXGISurface, (void **)&surface))) return FALSE;
        BnBitmapProps p = props(BN_BITMAP_TARGET | BN_BITMAP_CANNOT_DRAW, BN_ALPHA_IGNORE);
        HRESULT hr = bn_gfx.dc->v->CreateBitmapFromDxgiSurface(bn_gfx.dc, surface, &p, &screen);
        IUnknown_Release(surface);
        if (FAILED(hr)) return FALSE;
    }
    return TRUE;
}

BOOL bn_gfx_holds(void) { return shown >= 2; }

BOOL bn_gfx_begin(HWND window, int width, int height, float scale) {
    if (bn_gfx.scale != scale) BN_FREE(screen);
    bn_gfx.scale = scale;
    if (!bn_gfx_start() || !open_device()) return FALSE;
    if (!open_screen(window, max(width, 1), max(height, 1))) { bn_gfx_lost(); return FALSE; }
    frame++;
    BnDc *dc = bn_gfx.dc;
    target = screen;
    dc->v->SetTarget(dc, screen);
    dc->v->SetDpi(dc, 96 * scale, 96 * scale);
    dc->v->BeginDraw(dc);
    dc->v->SetTextAntialiasMode(dc, BN_TEXT_AA_GRAY);
    bn_gfx.opacity = 1;
    bn_gfx.origin.x = bn_gfx.origin.y = 0;
    bn_set_world(unit);
    BnBox all = {0, 0, (float)width / scale, (float)height / scale};
    bn_set_clip(all);
    return TRUE;
}

UINT32 bn_gfx_age(void) { return age; }

/* ---- bitmaps made here, kept while they are in use ---- */

enum { MOST_MADE = 96 << 20 }; /* bytes */
typedef struct { uint8_t *key; size_t len; BnBitmap *bitmap; int w, h; UINT32 used; } Made;
static Made made_list[512];
static int64_t made_bytes;

static void drop_made(Made *m) {
    if (m->bitmap) made_bytes -= (int64_t)m->w * m->h * 4;
    BN_FREE(m->bitmap);
    free(m->key);
    m->key = NULL;
}

static Made *find_made(const void *key, size_t len) {
    for (int i = 0; i < (int)ARRAYSIZE(made_list); i++) {
        Made *m = &made_list[i];
        if (m->bitmap && m->len == len && memcmp(m->key, key, len) == 0) {
            m->used = frame;
            return m;
        }
    }
    return NULL;
}

static Made *keep_made(const void *key, size_t len, const BnPixmap *p) {
    Made *m;
    int64_t bytes = (int64_t)p->w * p->h * 4;
    for (;;) {
        m = &made_list[0];
        for (int i = 1; i < (int)ARRAYSIZE(made_list) && m->bitmap; i++) if (!made_list[i].bitmap || made_list[i].used < m->used) m = &made_list[i];
        /* Then there is room for it; or else the oldest goes, and if need be the next. */
        if (!m->bitmap && made_bytes + bytes <= MOST_MADE) break;
        Made *old = NULL;
        for (int i = 0; i < (int)ARRAYSIZE(made_list); i++) if (made_list[i].bitmap && (!old || made_list[i].used < old->used)) old = &made_list[i];
        if (!old) break;
        drop_made(old);
        m = old;
    }
    m->key = bn_alloc(len);
    memcpy(m->key, key, len);
    m->len = len;
    m->bitmap = bn_bitmap(p, p->w, p->h, 0);
    m->w = p->w;
    m->h = p->h;
    m->used = frame;
    if (!m->bitmap) { drop_made(m); return NULL; }
    made_bytes += bytes;
    return m;
}

/* ---- groups ---- */

struct BnGroup {
    BnBitmap *bitmap, *under;
    int w, h, px, py; /* the part in use, and where it lies in the target below, in pixels */
    BnMatrix world;
    BnBox clip;
    float opacity;
    BnPoint origin;
};

/* Bitmaps to draw apart into, kept from one picture to the next. */
typedef struct { BnBitmap *bitmap; int w, h; UINT32 used; BOOL busy; } Spare;
static Spare spares[32];
/* Groups inside of groups can need more of them at once, but not without end. */
enum { MOST_ONCE = 32 };
static int n_once;

static BnBitmap *borrow(int w, int h) {
    Spare *best = NULL, *old = &spares[0];
    for (int i = 0; i < (int)ARRAYSIZE(spares); i++) {
        Spare *s = &spares[i];
        if (s->busy) continue;
        if (s->bitmap && s->w >= w && s->h >= h && (int64_t)s->w * s->h <= (int64_t)w * h * 4 + 65536 && (!best || (int64_t)s->w * s->h < (int64_t)best->w * best->h)) best = s;
        if (old->busy || !s->bitmap || (old->bitmap && s->used < old->used)) old = s;
    }
    if (!best) {
        if (old->busy) {
            BnBitmap *once = n_once < MOST_ONCE ? bn_bitmap(NULL, w, h, BN_BITMAP_TARGET) : NULL;
            if (once) n_once++;
            return once;
        }
        BN_FREE(old->bitmap);
        old->w = (w + 63) & ~63;
        old->h = (h + 63) & ~63;
        old->bitmap = bn_bitmap(NULL, old->w, old->h, BN_BITMAP_TARGET);
        if (!old->bitmap) return NULL;
        best = old;
    }
    best->busy = TRUE;
    best->used = frame;
    return best->bitmap;
}

static void give_back(BnBitmap *b) {
    for (int i = 0; i < (int)ARRAYSIZE(spares); i++) if (spares[i].bitmap == b) { spares[i].busy = FALSE; return; }
    b->v->Release(b);
    n_once--;
}

BOOL bn_shows(BnBox bounds) { return !bn_empty(bn_overlap(bn_box_of(bn_gfx.world, bounds), bn_gfx.clip)); }

BnGroup *bn_group_begin(BnBox bounds) {
    float s = bn_gfx.scale;
    BnBox b = bn_overlap(bn_box_of(bn_gfx.world, bounds), bn_gfx.clip);
    if (bn_empty(b)) return NULL;
    int x0 = (int)floorf(b.left * s), y0 = (int)floorf(b.top * s), x1 = (int)ceilf(b.right * s), y1 = (int)ceilf(b.bottom * s);
    BnGroup *g = bn_alloc(sizeof *g);
    g->bitmap = borrow(x1 - x0, y1 - y0);
    if (!g->bitmap) { free(g); return NULL; }
    g->under = target;
    g->w = x1 - x0;
    g->h = y1 - y0;
    g->px = x0;
    g->py = y0;
    g->world = bn_gfx.world;
    g->clip = bn_gfx.clip;
    g->opacity = bn_gfx.opacity;
    g->origin = bn_gfx.origin;
    bn_gfx.origin.x += (float)x0 / s;
    bn_gfx.origin.y += (float)y0 / s;
    clip_off();
    target = g->bitmap;
    bn_gfx.dc->v->SetTarget(bn_gfx.dc, target);
    bn_gfx.opacity = 1;
    BnMatrix m = g->world;
    m.e -= (float)x0 / s;
    m.f -= (float)y0 / s;
    BnBox own = {(b.left * s - (float)x0) / s, (b.top * s - (float)y0) / s, (b.right * s - (float)x0) / s, (b.bottom * s - (float)y0) / s};
    BnBox all = {0, 0, (float)g->w / s, (float)g->h / s};
    bn_set_world(unit);
    bn_set_clip(all);
    BnRgba clear = {0, 0, 0, 0};
    bn_gfx.dc->v->Clear(bn_gfx.dc, &clear);
    bn_set_clip(own);
    bn_set_world(m);
    return g;
}

BnGroup *bn_group_on(BnBitmap *own, int w, int h) {
    BnGroup *g = bn_alloc(sizeof *g);
    g->under = target;
    g->world = bn_gfx.world;
    g->clip = bn_gfx.clip;
    g->opacity = bn_gfx.opacity;
    clip_off();
    target = own;
    bn_gfx.dc->v->SetTarget(bn_gfx.dc, own);
    bn_gfx.opacity = 1;
    BnBox all = {0, 0, (float)w / bn_gfx.scale, (float)h / bn_gfx.scale};
    BnRgba clear = {0, 0, 0, 0};
    bn_set_world(unit);
    bn_set_clip(all);
    bn_gfx.dc->v->Clear(bn_gfx.dc, &clear);
    return g;
}

void bn_group_leave(BnGroup *g) {
    clip_off();
    target = g->under;
    bn_gfx.dc->v->SetTarget(bn_gfx.dc, target);
    bn_gfx.opacity = g->opacity;
    bn_set_clip(g->clip);
    bn_set_world(g->world);
    free(g);
}

static BnEffect *blur_effect;
static BOOL no_effects;

/* Draws a bitmap blurred by the graphics card. Returns FALSE where there are no effects. */
static BOOL draw_blurred(BnBitmap *b, BnBox part, BnPoint at, float deviation) {
    if (no_effects) return FALSE;
    if (!blur_effect && FAILED(bn_gfx.dc->v->CreateEffect(bn_gfx.dc, &CLSID_GaussianBlur, &blur_effect))) {
        no_effects = TRUE;
        blur_effect = NULL;
        return FALSE;
    }
    float d = deviation;
    if (FAILED(blur_effect->v->SetValue(blur_effect, 0, 0, (const BYTE *)&d, sizeof d))) return FALSE;
    blur_effect->v->SetInput(blur_effect, 0, b, TRUE);
    IUnknown *out = NULL;
    blur_effect->v->GetOutput(blur_effect, &out);
    if (!out) return FALSE;
    bn_gfx.dc->v->DrawImage(bn_gfx.dc, out, &at, &part, 0, 0);
    IUnknown_Release(out);
    blur_effect->v->SetInput(blur_effect, 0, NULL, TRUE);
    return TRUE;
}

void bn_group_end(BnGroup *g, float opacity, BnGeometry *shape, float blur) {
    if (!g) { BN_FREE(shape); return; }
    BnDc *dc = bn_gfx.dc;
    float s = bn_gfx.scale;
    BnBitmap *from = g->bitmap, *made = NULL, *mixed = NULL;
    BnBox part = {0, 0, (float)g->w / s, (float)g->h / s};
    if (blur > 0) {
        /* Blurring needs a second place to draw to. */
        BnBitmap *second = borrow(g->w, g->h);
        if (second) {
            clip_off();
            target = second;
            dc->v->SetTarget(dc, second);
            bn_set_world(unit);
            BnRgba clear = {0, 0, 0, 0};
            dc->v->Clear(dc, &clear);
            BnPoint at = {0, 0};
            if (draw_blurred(from, part, at, blur)) made = second;
            else give_back(second);
        }
        if (!made) {
            BnPixmap p;
            RECT all = {0, 0, g->w, g->h};
            if (bn_read_bitmap(from, all, &p)) {
                bn_blur(&p, blur * s);
                mixed = bn_bitmap(&p, p.w, p.h, 0);
                free(p.bits);
            }
        }
    }
    clip_off();
    target = g->under;
    dc->v->SetTarget(dc, target);
    bn_gfx.opacity = g->opacity;
    bn_gfx.origin = g->origin;
    bn_set_clip(g->clip);
    BnBitmap *what = mixed ? mixed : made ? made : from;
    opacity *= g->opacity;
    if (shape) {
        /* The shape goes to where the bitmap is, not the bitmap to the shape: Wine turns those wrongly. */
        BnBitmapBrushProps bp = {0, 0, BN_INTERPOLATE_NEAREST};
        BnBrushProps b = {opacity, unit};
        b.transform.e = (float)g->px / s;
        b.transform.f = (float)g->py / s;
        BnBrush *brush = NULL;
        BnGeometry *there = NULL;
        if (SUCCEEDED(bn_gfx.factory->v->CreateTransformedGeometry(bn_gfx.factory, shape, &g->world, &there))) {
            if (SUCCEEDED(dc->v->CreateBitmapBrush1(dc, what, &bp, &b, &brush))) {
                bn_set_world(unit);
                dc->v->FillGeometry(dc, there, brush, NULL);
                brush->v->Release(brush);
            }
            BN_FREE(there);
        }
        BN_FREE(shape);
    } else {
        BnBox to = {(float)g->px / s, (float)g->py / s, (float)(g->px + g->w) / s, (float)(g->py + g->h) / s};
        bn_set_world(unit);
        dc->v->DrawBitmap(dc, what, &to, opacity, BN_INTERPOLATE_NEAREST, &part);
    }
    bn_set_world(g->world);
    give_back(from);
    if (made) give_back(made);
    BN_FREE(mixed);
    free(g);
}

int bn_told_parts;

BOOL bn_gfx_end(BOOL show, const RECT *parts, int n) {
    clip_off();
    bn_told_parts = n;
    HRESULT hr = bn_gfx.dc->v->EndDraw(bn_gfx.dc, NULL, NULL);
    if (SUCCEEDED(hr) && show) {
        DXGI_PRESENT_PARAMETERS what = {(UINT)n, (RECT *)(uintptr_t)parts, NULL, NULL};
        hr = IDXGISwapChain1_Present1(swap, 1, 0, &what);
        shown = min(shown + 1, 2);
    }
    if (FAILED(hr)) {
        bn_gfx_lost();
        return FALSE;
    }
    for (int i = 0; i < (int)ARRAYSIZE(spares); i++) {
        if (spares[i].bitmap && frame - spares[i].used > 240) BN_FREE(spares[i].bitmap);
    }
    for (int i = 0; i < (int)ARRAYSIZE(made_list); i++) if (made_list[i].bitmap && frame - made_list[i].used > 600) drop_made(&made_list[i]);
    return TRUE;
}

/* ---- pixels ---- */

BnBitmap *bn_bitmap(const BnPixmap *from, int w, int h, uint32_t options) {
    BnBitmapProps p = props(options, BN_ALPHA_PREMULTIPLIED);
    BnSizeU size = {(UINT32)w, (UINT32)h};
    BnBitmap *b = NULL;
    if (w <= 0 || h <= 0 || !bn_gfx.dc) return NULL;
    HRESULT hr = bn_gfx.dc->v->CreateBitmap1(bn_gfx.dc, size, from ? from->bits : NULL, from ? (UINT32)from->w * 4 : 0, &p, &b);
    return SUCCEEDED(hr) ? b : NULL;
}

BOOL bn_read_bitmap(BnBitmap *from, RECT part, BnPixmap *out) {
    int w = part.right - part.left, h = part.bottom - part.top;
    memset(out, 0, sizeof *out);
    if (w <= 0 || h <= 0) return FALSE;
    BnBitmap *b = bn_bitmap(NULL, w, h, BN_BITMAP_CPU_READ | BN_BITMAP_CANNOT_DRAW);
    if (!b) return FALSE;
    bn_gfx.dc->v->Flush(bn_gfx.dc, NULL, NULL);
    BnBoxU src = {(UINT32)part.left, (UINT32)part.top, (UINT32)part.right, (UINT32)part.bottom};
    BnMapped map;
    BOOL ok = SUCCEEDED(b->v->CopyFromBitmap(b, NULL, from, &src)) && SUCCEEDED(b->v->Map(b, 1, &map));
    if (ok) {
        out->w = w;
        out->h = h;
        out->bits = bn_alloc((size_t)w * (size_t)h * 4);
        for (int y = 0; y < h; y++) memcpy(out->bits + (size_t)y * (size_t)w, map.bits + (size_t)y * map.pitch, (size_t)w * 4);
        b->v->Unmap(b);
    }
    b->v->Release(b);
    return ok;
}

BOOL bn_read_target(RECT part, BnPixmap *out) { return bn_read_bitmap(target, part, out); }

/* Blurs one row (or column) of `n` values that lie `step` apart: three passes of a sliding average
 * come close to a bell curve, and for small radii the curve itself is as fast. */
static void blur_line(float *line, float *tmp, int n, const float *kernel, int reach, const int box[3]) {
    if (kernel) {
        for (int i = 0; i < n; i++) {
            float sum = 0;
            for (int k = max(-reach, -i); k <= min(reach, n - 1 - i); k++) sum += line[i + k] * kernel[abs(k)];
            tmp[i] = sum;
        }
        memcpy(line, tmp, (size_t)n * sizeof *line);
        return;
    }
    for (int pass = 0; pass < 3; pass++) {
        int half = box[pass] / 2;
        float sum = 0, by = 1 / (float)box[pass];
        for (int i = 0; i < min(half, n); i++) sum += line[i];
        for (int i = 0; i < n; i++) {
            if (i + half < n) sum += line[i + half];
            if (i - half - 1 >= 0) sum -= line[i - half - 1];
            tmp[i] = sum * by;
        }
        memcpy(line, tmp, (size_t)n * sizeof *line);
    }
}

static void blur_plane(float *plane, int w, int h, float deviation) {
    if (deviation < 0.05f || w <= 0 || h <= 0) return;
    float kernel[16], sum = 0, *curve = NULL;
    int reach = (int)ceilf(deviation * 3), box[3] = {1, 1, 1};
    if (deviation <= 4) {
        reach = min(reach, 15);
        for (int i = 0; i <= reach; i++) {
            kernel[i] = expf(-(float)(i * i) / (2 * deviation * deviation));
            sum += i ? 2 * kernel[i] : kernel[i];
        }
        for (int i = 0; i <= reach; i++) kernel[i] /= sum;
        curve = kernel;
    } else {
        float ideal = sqrtf(4 * deviation * deviation + 1);
        int low = (int)floorf(ideal);
        if (low % 2 == 0) low--;
        int m = (int)roundf((12 * deviation * deviation - (float)(3 * low * low + 12 * low + 9)) / (float)(-4 * low - 4));
        for (int i = 0; i < 3; i++) box[i] = i < m ? low : low + 2;
    }
    int n = max(w, h);
    float *line = bn_alloc((size_t)n * 2 * sizeof *line), *tmp = line + n;
    for (int y = 0; y < h; y++) blur_line(plane + (size_t)y * (size_t)w, tmp, w, curve, reach, box);
    for (int x = 0; x < w; x++) {
        for (int y = 0; y < h; y++) line[y] = plane[(size_t)y * (size_t)w + (size_t)x];
        blur_line(line, tmp, h, curve, reach, box);
        for (int y = 0; y < h; y++) plane[(size_t)y * (size_t)w + (size_t)x] = line[y];
    }
    free(line);
}

void bn_blur(BnPixmap *p, float deviation) {
    size_t n = (size_t)p->w * (size_t)p->h;
    float *plane = bn_alloc(n * sizeof *plane);
    for (int shift = 0; shift < 32; shift += 8) {
        for (size_t i = 0; i < n; i++) plane[i] = (float)((p->bits[i] >> shift) & 0xff);
        blur_plane(plane, p->w, p->h, deviation);
        for (size_t i = 0; i < n; i++) p->bits[i] = (p->bits[i] & ~(0xffu << shift)) | (uint32_t)min(plane[i] + 0.5f, 255) << shift;
    }
    free(plane);
}

/* ---- colors, brushes and shapes ---- */

BnRgba bn_rgba(uint32_t c) {
    BnRgba r = {(float)(c >> 24) / 255, (float)((c >> 16) & 0xff) / 255, (float)((c >> 8) & 0xff) / 255, (float)(c & 0xff) / 255};
    return r;
}

BnBrush *bn_solid(uint32_t color) {
    BnRgba c = bn_rgba(color);
    c.a *= bn_gfx.opacity;
    bn_gfx.brush->v->SetColor(bn_gfx.brush, &c);
    return bn_gfx.brush;
}

void bn_fill_box(BnBox b, uint32_t color) {
    if (color & 0xff && !bn_empty(b)) bn_gfx.dc->v->FillRectangle(bn_gfx.dc, &b, bn_solid(color));
}

BnRound bn_round(const float q[4], float w, float h, float grow) {
    BnRound r = {{0 - grow, 0 - grow, w + grow, h + grow}, {0, 0, 0, 0}, {0, 0, 0, 0}}; /* never -0, which Wine takes for another place */
    /* Radii that do not fit are all scaled down alike, as in CSS. */
    float k = 1;
    if (q[0] + q[1] > w && q[0] + q[1] > 0) k = min(k, w / (q[0] + q[1]));
    if (q[2] + q[3] > w && q[2] + q[3] > 0) k = min(k, w / (q[2] + q[3]));
    if (q[0] + q[3] > h && q[0] + q[3] > 0) k = min(k, h / (q[0] + q[3]));
    if (q[1] + q[2] > h && q[1] + q[2] > 0) k = min(k, h / (q[1] + q[2]));
    for (int i = 0; i < 4; i++) r.r[i] = r.ry[i] = q[i] > 0 ? max(q[i] * k + grow, 0) : 0;
    return r;
}

/* The inner edge of a border. */
BnRound bn_round_in(BnRound r, BnSides by) {
    r.box.left += by.left;
    r.box.top += by.top;
    r.box.right = max(r.box.right - by.right, r.box.left);
    r.box.bottom = max(r.box.bottom - by.bottom, r.box.top);
    for (int i = 0; i < 4; i++) {
        r.r[i] -= i == 0 || i == 3 ? by.left : by.right;
        r.ry[i] -= i < 2 ? by.top : by.bottom;
        if (r.r[i] <= 0 || r.ry[i] <= 0) r.r[i] = r.ry[i] = 0;
    }
    return r;
}

BOOL bn_is_square(const BnRound *r) { return r->r[0] <= 0 && r->r[1] <= 0 && r->r[2] <= 0 && r->r[3] <= 0; }

BnGeometry *bn_path(BnSink **sink) {
    BnGeometry *g = NULL;
    *sink = NULL;
    if (FAILED(bn_gfx.factory->v->CreatePathGeometry(bn_gfx.factory, &g))) return NULL;
    if (FAILED(g->v->Open(g, sink))) BN_FREE(g);
    return g;
}

/* A corner as one curve. */
BnBezier bn_corner(const BnRound *r, int i, BnPoint *from) {
    const float k = 0.5522847498f;
    BnPoint c = {i == 0 || i == 3 ? r->box.left : r->box.right, i < 2 ? r->box.top : r->box.bottom}, a = c, b = c;
    float dx = i == 0 || i == 3 ? r->r[i] : -r->r[i], dy = i < 2 ? r->ry[i] : -r->ry[i];
    if (i % 2) { a.x += dx; b.y += dy; } else { a.y += dy; b.x += dx; }
    BnBezier z = {{a.x + (c.x - a.x) * k, a.y + (c.y - a.y) * k}, {b.x + (c.x - b.x) * k, b.y + (c.y - b.y) * k}, b};
    *from = a;
    return z;
}

void bn_add_round(BnSink *s, const BnRound *r) {
    for (int i = 0; i < 4; i++) {
        BnPoint from;
        BnBezier b = bn_corner(r, i, &from);
        if (i == 0) s->v->BeginFigure(s, from, 0);
        else s->v->AddLine(s, from);
        if (r->r[i] > 0 && r->ry[i] > 0) s->v->AddBezier(s, &b);
    }
    s->v->EndFigure(s, 1);
}

/* On a grid so fine that nobody sees it. Two edges that nearly meet have made a version of Direct2D
 * look for the place where they do until its stack was full. */
float bn_snap(float x) { return x > -8192 && x < 8192 ? roundf(x * 1024) / 1024 : x; }
static BnRound snapped(BnRound r) {
    r.box.left = bn_snap(r.box.left);
    r.box.top = bn_snap(r.box.top);
    r.box.right = bn_snap(r.box.right);
    r.box.bottom = bn_snap(r.box.bottom);
    for (int i = 0; i < 4; i++) {
        r.r[i] = bn_snap(r.r[i]);
        r.ry[i] = bn_snap(r.ry[i]);
        if (r.r[i] <= 0 || r.ry[i] <= 0) r.r[i] = r.ry[i] = 0;
    }
    return r;
}

/* The same box as far as it can be seen, without the edges and corners that are far away: curves of
 * enormous size take long to work out, or are off by more than a pixel. */
static BnRound near_part(BnRound r, BnBox seen) {
    if (bn_empty(bn_overlap(r.box, seen))) {
        memset(&r, 0, sizeof r);
        r.box.left = r.box.right = seen.left;
        r.box.top = r.box.bottom = seen.top;
        return r;
    }
    BnPoint corners[4] = {{seen.left, seen.top}, {seen.right, seen.top}, {seen.right, seen.bottom}, {seen.left, seen.bottom}};
    BOOL full = TRUE;
    for (int i = 0; i < 4 && full; i++) {
        BnPoint p = corners[i];
        full = p.x > r.box.left && p.x < r.box.right && p.y > r.box.top && p.y < r.box.bottom;
        for (int k = 0; k < 4 && full; k++) {
            /* How far it is beyond the middle of the corner's curve. */
            float dx = k == 0 || k == 3 ? r.box.left + r.r[k] - p.x : p.x - r.box.right + r.r[k], dy = k < 2 ? r.box.top + r.ry[k] - p.y : p.y - r.box.bottom + r.ry[k];
            if (dx > 0 && dy > 0 && hypotf(dx / r.r[k], dy / r.ry[k]) > 0.99f) full = FALSE;
        }
    }
    BOOL left = r.box.left + max(r.r[0], r.r[3]) < seen.left, right = r.box.right - max(r.r[1], r.r[2]) > seen.right;
    BOOL top = r.box.top + max(r.ry[0], r.ry[1]) < seen.top, bottom = r.box.bottom - max(r.ry[2], r.ry[3]) > seen.bottom;
    if (full || left) { r.box.left = seen.left; r.r[0] = r.ry[0] = r.r[3] = r.ry[3] = 0; }
    if (full || right) { r.box.right = seen.right; r.r[1] = r.ry[1] = r.r[2] = r.ry[2] = 0; }
    if (full || top) { r.box.top = seen.top; r.r[0] = r.ry[0] = r.r[1] = r.ry[1] = 0; }
    if (full || bottom) { r.box.bottom = seen.bottom; r.r[2] = r.ry[2] = r.r[3] = r.ry[3] = 0; }
    return r;
}

BnGeometry *bn_round_shape(const BnRound *outer, const BnRound *hole) {
    BnMatrix back;
    BnRound cut_outer, cut_hole;
    /* One of a usual size is left as it is, so that its edge does not depend on what else is painted. */
    BnBox all = bn_box_of(bn_gfx.world, outer->box);
    BOOL huge_one = max(all.right - all.left, all.bottom - all.top) * bn_gfx.scale > 4096;
    if (huge_one && bn_invert(bn_gfx.world, &back)) {
        BnBox seen = bn_gfx.clip;
        seen.left -= 2; seen.top -= 2; seen.right += 2; seen.bottom += 2;
        cut_outer = near_part(*outer, bn_box_of(back, seen));
        outer = &cut_outer;
        if (hole) {
            /* Between the edges of the two there is always something, or none of it is seen. */
            seen.left++; seen.top++; seen.right--; seen.bottom--;
            cut_hole = near_part(*hole, bn_box_of(back, seen));
            hole = &cut_hole;
        }
    }
    BnSink *s;
    BnGeometry *g = bn_path(&s);
    if (!g) return NULL;
    s->v->SetFillMode(s, BN_FILL_EVEN_ODD);
    BnRound edge = snapped(*outer);
    bn_add_round(s, &edge);
    if (hole) edge = snapped(*hole);
    if (hole && !bn_empty(edge.box)) bn_add_round(s, &edge);
    s->v->Close(s);
    s->v->Release(s);
    return g;
}

void bn_fill_shape(BnGeometry *g, BnBrush *b) {
    if (g && b) bn_gfx.dc->v->FillGeometry(bn_gfx.dc, g, b, NULL);
}

/* ---- shadows ---- */

/* How much of the pixel around (x, y) a rounded box of the given size covers. */
static float covered(float x, float y, float w, float h, const float r[4]) {
    float q = x < w / 2 ? (y < h / 2 ? r[0] : r[3]) : (y < h / 2 ? r[1] : r[2]);
    float dx = fabsf(x - w / 2) - w / 2 + q, dy = fabsf(y - h / 2) - h / 2 + q;
    float d = min(max(dx, dy), 0) + hypotf(max(dx, 0), max(dy, 0)) - q;
    return min(max(0.5f - d, 0), 1);
}

typedef struct { float radius[4], w, h, deviation; uint32_t color, inverse; } ShadowKey;

/* The blurred picture of a rounded box, in one color. Boxes that are larger than their corners share
 * a small one, whose middle is stretched. */
static Made *shadow_of(ShadowKey k, int reach) {
    Made *m = find_made(&k, sizeof k);
    if (m) return m;
    BnPixmap p;
    p.w = (int)ceilf(k.w) + 2 * reach;
    p.h = (int)ceilf(k.h) + 2 * reach;
    size_t n = (size_t)p.w * (size_t)p.h;
    float *plane = bn_alloc(n * sizeof *plane);
    for (int y = 0; y < p.h; y++) {
        for (int x = 0; x < p.w; x++) plane[(size_t)y * (size_t)p.w + (size_t)x] = covered((float)(x - reach) + 0.5f, (float)(y - reach) + 0.5f, k.w, k.h, k.radius);
    }
    blur_plane(plane, p.w, p.h, k.deviation);
    p.bits = bn_alloc(n * 4);
    BnRgba c = bn_rgba(k.color);
    for (size_t i = 0; i < n; i++) {
        float a = (k.inverse ? 1 - plane[i] : plane[i]) * c.a * 255;
        p.bits[i] = (uint32_t)(a + 0.5f) << 24 | (uint32_t)(c.r * a + 0.5f) << 16 | (uint32_t)(c.g * a + 0.5f) << 8 | (uint32_t)(c.b * a + 0.5f);
    }
    free(plane);
    m = keep_made(&k, sizeof k, &p);
    free(p.bits);
    return m;
}

/* Cuts one side into its ends and a middle of one pixel, or leaves it whole. `s` is the size of a
 * pixel of the window, `z` how many of them one of the picture stands for. */
static int cut(float from[4], float to[4], float at, float len, int size, BOOL stretch, float s, float z) {
    from[0] = 0;
    to[0] = at;
    if (!stretch) {
        from[1] = (float)size / s;
        to[1] = z > 1 ? at + len : at + (float)size / s;
        return 1;
    }
    float end = (float)(size / 2) / s;
    from[1] = end;
    from[2] = end + 1 / s;
    from[3] = (float)size / s;
    to[1] = at + end * z;
    to[2] = at + len - (from[3] - from[2]) * z;
    to[3] = at + len;
    return 3;
}

/* Draws the blurred box and returns the area it was drawn to. */
static BnBox draw_shadow(const BnRound *shape, float blur, uint32_t color, BOOL inverse) {
    enum { SOFT = 16, LARGE = 1024 };
    BnBox b = shape->box;
    float bend = max(max(shape->r[0], shape->r[1]), max(shape->r[2], shape->r[3])) * bn_gfx.scale;
    /* A very soft or very large one is worked out smaller than it is, which nobody can tell. */
    float z = max(max(blur / 2 * bn_gfx.scale / SOFT, (bend * 2 + blur * 6 * bn_gfx.scale) / LARGE), 1), s = bn_gfx.scale / z;
    float w = (b.right - b.left) * s, h = (b.bottom - b.top) * s, deviation = blur / 2 * s, widest = 0;
    int reach = (int)ceilf(deviation * 3) + 1;
    ShadowKey k;
    memset(&k, 0, sizeof k);
    for (int i = 0; i < 4; i++) { k.radius[i] = shape->r[i] * s; widest = max(widest, k.radius[i]); }
    float least = 2 * (ceilf(widest) + (float)reach) + 1;
    BOOL across = w > least, down = h > least;
    k.w = across ? least : max(roundf(w), z > 1 ? 1.0f : 0.0f);
    k.h = down ? least : max(roundf(h), z > 1 ? 1.0f : 0.0f);
    k.deviation = deviation;
    k.color = color;
    k.inverse = inverse;
    float out = (float)reach / s;
    BnBox area = {b.left - out, b.top - out, b.right + out, b.bottom + out};
    if (k.w <= 0 || k.h <= 0) return area;
    Made *m = shadow_of(k, reach);
    if (!m) return area;
    float fx[4], tx[4], fy[4], ty[4];
    int nx = cut(fx, tx, area.left, area.right - area.left, m->w, across, bn_gfx.scale, z), ny = cut(fy, ty, area.top, area.bottom - area.top, m->h, down, bn_gfx.scale, z);
    BnDc *dc = bn_gfx.dc;
    /* Smooth edges would show between the parts. */
    dc->v->SetAntialiasMode(dc, BN_AA_ALIASED);
    for (int i = 0; i < nx; i++) {
        for (int j = 0; j < ny; j++) {
            BnBox from = {fx[i], fy[j], fx[i + 1], fy[j + 1]}, to = {tx[i], ty[j], tx[i + 1], ty[j + 1]};
            /* The middle is one pixel: sampling it with its neighbors would fade it. */
            BOOL plain = (nx > 1 && i == 1) || (ny > 1 && j == 1);
            if (plain && z > 1) {
                /* Not so where a pixel is many wide. There only the middle of that pixel is taken. */
                float half = 0.49f / bn_gfx.scale;
                if (nx > 1 && i == 1) { from.left += half; from.right -= half; }
                if (ny > 1 && j == 1) { from.top += half; from.bottom -= half; }
                plain = FALSE;
            }
            if (!bn_empty(to)) dc->v->DrawBitmap(dc, m->bitmap, &to, bn_gfx.opacity, plain ? BN_INTERPOLATE_NEAREST : BN_INTERPOLATE_LINEAR, &from);
        }
    }
    dc->v->SetAntialiasMode(dc, BN_AA_SMOOTH);
    return area;
}

void bn_shadow(const BnRound *shape, const BnShadow *s, BOOL opaque) {
    BnRound r = *shape;
    r.box.left += s->x - s->spread;
    r.box.top += s->y - s->spread;
    r.box.right += s->x + s->spread;
    r.box.bottom += s->y + s->spread;
    if (!(s->color & 0xff) || bn_empty(r.box)) return;
    for (int i = 0; i < 4; i++) r.r[i] = r.r[i] > 0 ? max(r.r[i] + s->spread, 0) : 0;
    if (opaque) { draw_shadow(&r, s->blur, s->color, FALSE); return; }
    /* Nothing of it may show through the box itself. */
    float out = s->blur * 1.5f + 2;
    BnRound around = {{min(r.box.left, shape->box.left) - out, min(r.box.top, shape->box.top) - out, max(r.box.right, shape->box.right) + out, max(r.box.bottom, shape->box.bottom) + out}, {0, 0, 0, 0}, {0, 0, 0, 0}};
    BnGroup *g = bn_group_begin(around.box);
    if (!g) return;
    draw_shadow(&r, s->blur, s->color, FALSE);
    bn_group_end(g, 1, bn_round_shape(&around, shape), 0);
}

void bn_inner_shadow(const BnRound *shape, const BnShadow *s) {
    if (!(s->color & 0xff)) return;
    BnRound r = *shape;
    r.box.left += s->x + s->spread;
    r.box.top += s->y + s->spread;
    r.box.right += s->x - s->spread;
    r.box.bottom += s->y - s->spread;
    for (int i = 0; i < 4; i++) r.r[i] = max(r.r[i] - s->spread, 0);
    BnGroup *g = bn_group_begin(shape->box);
    if (!g) return;
    if (bn_empty(r.box)) {
        bn_fill_box(shape->box, s->color);
    } else {
        BnBox in = draw_shadow(&r, s->blur, s->color, TRUE), out = shape->box;
        BnBox sides[4] = {{out.left, out.top, out.right, in.top}, {out.left, in.bottom, out.right, out.bottom}, {out.left, max(in.top, out.top), in.left, min(in.bottom, out.bottom)}, {in.right, max(in.top, out.top), out.right, min(in.bottom, out.bottom)}};
        bn_gfx.dc->v->SetAntialiasMode(bn_gfx.dc, BN_AA_ALIASED);
        for (int i = 0; i < 4; i++) bn_fill_box(sides[i], s->color);
        bn_gfx.dc->v->SetAntialiasMode(bn_gfx.dc, BN_AA_SMOOTH);
    }
    bn_group_end(g, 1, bn_round_shape(shape, NULL), 0);
}

/* ---- gradients ---- */

uint32_t bn_color_at(const BnStop *s, int n, float t) {
    if (n == 0) return 0;
    if (t <= s[0].at) return s[0].color;
    for (int i = 1; i < n; i++) {
        if (t <= s[i].at) return bn_mix_color(s[i - 1].color, s[i].color, s[i].at > s[i - 1].at ? (t - s[i - 1].at) / (s[i].at - s[i - 1].at) : 1);
    }
    return s[n - 1].color;
}

/* Direct2D fades colors and opacity apart from each other, CSS together: a few stops between two
 * that differ in opacity bring it close. */
static IUnknown *stop_list(const BnStop *s, int n) {
    enum { BETWEEN = 12 };
    BnColorStop *c = bn_alloc((size_t)(n * (BETWEEN + 1) + 2) * sizeof *c);
    UINT32 count = 0;
    for (int i = 0; i < n; i++) {
        BnRgba a = bn_rgba(s[i].color);
        c[count].at = s[i].at;
        c[count++].color = a;
        if (i + 1 >= n || s[i + 1].at <= s[i].at || (s[i].color & 0xff) == (s[i + 1].color & 0xff)) continue;
        BnRgba b = bn_rgba(s[i + 1].color);
        for (int k = 1; k <= BETWEEN; k++) {
            float t = (float)k / (BETWEEN + 1), alpha = a.a + (b.a - a.a) * t;
            c[count].at = s[i].at + (s[i + 1].at - s[i].at) * t;
            c[count].color.a = alpha;
            c[count].color.r = alpha > 0 ? (a.r * a.a * (1 - t) + b.r * b.a * t) / alpha : 0;
            c[count].color.g = alpha > 0 ? (a.g * a.a * (1 - t) + b.g * b.a * t) / alpha : 0;
            c[count++].color.b = alpha > 0 ? (a.b * a.a * (1 - t) + b.b * b.a * t) / alpha : 0;
        }
        /* The ends themselves take the hue of what they fade to. */
        if (a.a == 0) { BnRgba e = b; e.a = 0; c[count - BETWEEN - 1].color = e; }
    }
    if (count > 1 && c[count - 1].color.a == 0) { BnRgba e = c[count - 2].color; e.a = 0; c[count - 1].color = e; }
    IUnknown *list = NULL;
    bn_gfx.dc->v->CreateGradientStopCollection(bn_gfx.dc, c, count, 0, 0, &list);
    free(c);
    return list;
}

BnBrush *bn_stops_brush(int kind, const float *v, const BnStop *stops, int n) {
    IUnknown *list = n > 0 ? stop_list(stops, n) : NULL;
    BnBrush *b = NULL;
    BnBrushProps bp = {bn_gfx.opacity, unit};
    if (!list) return NULL;
    if (kind == 0) {
        BnLinearProps p = {{v[0], v[1]}, {v[2], v[3]}};
        bn_gfx.dc->v->CreateLinearGradientBrush(bn_gfx.dc, &p, &bp, list, &b);
    } else {
        BnRadialProps p = {{v[0], v[1]}, {v[2], v[3]}, v[4], v[5]};
        bn_gfx.dc->v->CreateRadialGradientBrush(bn_gfx.dc, &p, &bp, list, &b);
    }
    IUnknown_Release(list);
    return b;
}

/* The stops in order and from 0 to 1, repeated until they fill that range if they are to repeat. */
static BnStop *even_stops(const BnGradient *g, int *n) {
    float first = min(max(g->stops[0].at, 0), 1), last = first;
    BnStop *s = bn_alloc((size_t)g->n * sizeof *s);
    for (int i = 0; i < g->n; i++) {
        last = min(max(max(g->stops[i].at, last), 0), 1);
        s[i].at = last;
        s[i].color = g->stops[i].color;
    }
    *n = g->n;
    float span = last - first;
    if (!g->repeating || span <= 0.001f || g->n < 2 || (first <= 0 && last >= 1)) return s;
    int from = -(int)ceilf(first / span), to = (int)ceilf((1 - last) / span);
    BnStop *r = bn_alloc((size_t)(to - from + 1) * (size_t)g->n * sizeof *r);
    int count = 0;
    for (int k = from; k <= to; k++) {
        for (int i = 0; i < g->n; i++) { r[count].at = s[i].at + (float)k * span; r[count++].color = s[i].color; }
    }
    /* Direct2D takes stops from 0 to 1 only. */
    int a = 0, z = count;
    while (a + 1 < count && r[a + 1].at <= 0) a++;
    while (z - 1 > a && r[z - 2].at >= 1) z--;
    if (r[a].at < 0) { r[a].color = bn_color_at(r + a, z - a, 0); r[a].at = 0; }
    if (r[z - 1].at > 1) { r[z - 1].color = bn_color_at(r + a, z - a, 1); r[z - 1].at = 1; }
    free(s);
    *n = z - a;
    memmove(r, r + a, (size_t)*n * sizeof *r);
    return r;
}

/* Direct2D has no gradient around a point, so its pixels are worked out here. */
static BnBrush *conic(const BnGradient *g, const BnStop *stops, int n, float w, float h) {
    enum { MOST = 1536 };
    typedef struct { float kind, angle, x, y; int w, h; } Head;
    float s = bn_gfx.scale;
    BnPixmap p;
    BnMatrix grow = unit;
    p.w = (int)max(ceilf(min(w * s, MOST)), 1);
    p.h = (int)max(ceilf(min(h * s, MOST)), 1);
    /* A larger one is stretched. */
    if (w * s > MOST) grow.a = w * s / MOST;
    if (h * s > MOST) grow.d = h * s / MOST;
    size_t len = sizeof(Head) + (size_t)n * sizeof *stops;
    uint8_t *key = bn_alloc(len);
    Head head = {-1, g->angle, g->x, g->y, p.w, p.h};
    memcpy(key, &head, sizeof head);
    memcpy(key + sizeof head, stops, (size_t)n * sizeof *stops);
    Made *m = find_made(key, len);
    if (!m) {
        p.bits = bn_alloc((size_t)p.w * (size_t)p.h * 4);
        uint32_t ring[1024];
        for (int i = 0; i < 1024; i++) {
            BnRgba c = bn_rgba(bn_color_at(stops, n, ((float)i + 0.5f) / 1024));
            ring[i] = (uint32_t)(c.a * 255 + 0.5f) << 24 | (uint32_t)(c.r * c.a * 255 + 0.5f) << 16 | (uint32_t)(c.g * c.a * 255 + 0.5f) << 8 | (uint32_t)(c.b * c.a * 255 + 0.5f);
        }
        float cx = g->x * (float)p.w, cy = g->y * (float)p.h;
        for (int y = 0; y < p.h; y++) {
            for (int x = 0; x < p.w; x++) {
                float turn = atan2f(((float)x + 0.5f - cx) * grow.a, (cy - (float)y - 0.5f) * grow.d) / (2 * PI) - g->angle / 360;
                turn -= floorf(turn);
                p.bits[(size_t)y * (size_t)p.w + (size_t)x] = ring[min((int)(turn * 1024), 1023)];
            }
        }
        m = keep_made(key, len, &p);
        free(p.bits);
    }
    free(key);
    if (!m) return NULL;
    BnBitmapBrushProps bp = {0, 0, BN_INTERPOLATE_LINEAR};
    BnBrushProps b = {bn_gfx.opacity, grow};
    BnBrush *brush = NULL;
    bn_gfx.dc->v->CreateBitmapBrush1(bn_gfx.dc, m->bitmap, &bp, &b, &brush);
    return brush;
}

BnBrush *bn_gradient(const BnGradient *g, float w, float h) {
    if (!g->n || w <= 0 || h <= 0) return NULL;
    int n;
    BnStop *stops = even_stops(g, &n);
    BnBrush *b = NULL;
    if (g->kind == 0) {
        /* The line through the center is long enough for the corners to get the end colors. */
        float a = g->angle * PI / 180, dx = sinf(a), dy = -cosf(a), half = (fabsf(w * dx) + fabsf(h * dy)) / 2;
        float v[4] = {w / 2 - dx * half, h / 2 - dy * half, w / 2 + dx * half, h / 2 + dy * half};
        b = bn_stops_brush(0, v, stops, n);
    } else if (g->kind == 1) {
        /* Farthest corner: an ellipse with the proportions of the farthest sides. */
        float cx = g->x * w, cy = g->y * h, rx = max(cx, w - cx), ry = max(cy, h - cy);
        if (g->angle != 0) { rx = ry = hypotf(rx, ry); } else { rx *= 1.41421356f; ry *= 1.41421356f; }
        float v[6] = {cx, cy, 0, 0, rx, ry};
        if (rx > 0 && ry > 0) b = bn_stops_brush(1, v, stops, n);
    } else {
        b = conic(g, stops, n, w, h);
    }
    free(stops);
    return b;
}

/* ---- pictures ---- */

struct BnPicture {
    BnPicture *next;
    WCHAR *path;
    int users, w, h;
    UINT32 number, age, used;
    WIN32_FILE_ATTRIBUTE_DATA file; /* its time and size: one that has changed is another picture */
    BnBitmap *bitmap;
    BOOL bad;
};
static BnPicture *pictures;
static UINT32 picture_count;

static int digit_of(WCHAR c) {
    return c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' || c == '-' ? 62 : c == '/' || c == '_' ? 63 : -1;
}
static int half_byte(WCHAR c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }

/* What a "data:" address holds, as a stream of its own. */
static IStream *read_address(const WCHAR *uri) {
    const WCHAR *p = wcschr(uri, L',');
    if (!p) return NULL;
    BOOL coded = p - uri >= 7 && _wcsnicmp(p - 7, L";base64", 7) == 0;
    BYTE *bytes = bn_alloc(wcslen(p));
    UINT n = 0, bits = 0, held = 0;
    for (p++; *p; p++) {
        int hi = *p == '%' ? half_byte(p[1]) : -1, lo = hi >= 0 ? half_byte(p[2]) : -1;
        WCHAR c = *p;
        if (lo >= 0) { c = (WCHAR)(hi << 4 | lo); p += 2; }
        int d = digit_of(c);
        if (!coded) { bytes[n++] = (BYTE)c; continue; }
        if (d < 0) continue; /* padding and breaks */
        bits = bits << 6 | (UINT)d;
        held += 6;
        if (held >= 8) { held -= 8; bytes[n++] = (BYTE)(bits >> held); }
    }
    IStream *s = n ? SHCreateMemStream(bytes, n) : NULL;
    free(bytes);
    return s;
}

static BOOL is_data(const WCHAR *path) { return _wcsnicmp(path, L"data:", 5) == 0; }

static IWICBitmapFrameDecode *open_frame(const WCHAR *path) {
    IWICBitmapDecoder *d = NULL;
    IWICBitmapFrameDecode *f = NULL;
    if (!wic && FAILED(CoCreateInstance(&CLSID_WICImagingFactory, NULL, CLSCTX_INPROC_SERVER, &IID_IWICImagingFactory, (void **)&wic))) return NULL;
    if (is_data(path)) {
        IStream *s = read_address(path);
        if (!s) return NULL;
        if (FAILED(IWICImagingFactory_CreateDecoderFromStream(wic, s, NULL, WICDecodeMetadataCacheOnDemand, &d))) d = NULL;
        IStream_Release(s);
    } else if (FAILED(IWICImagingFactory_CreateDecoderFromFilename(wic, path, NULL, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &d))) {
        d = NULL;
    }
    if (!d) return NULL;
    if (FAILED(IWICBitmapDecoder_GetFrame(d, 0, &f))) f = NULL;
    IWICBitmapDecoder_Release(d);
    return f;
}

static BOOL read_bytes(IStream *s, BYTE *to, ULONG n) {
    ULONG got = 0;
    return SUCCEEDED(IStream_Read(s, to, n, &got)) && got == n;
}

/* The orientation that EXIF data tells, or 0: a small TIFF file whose first list has it under 0x0112. */
static int find_orientation(const BYTE *t, size_t len) {
    if (len < 8 || (memcmp(t, "II*\0", 4) != 0 && memcmp(t, "MM\0*", 4) != 0)) return 0;
    BOOL little = t[0] == 'I';
#define TWO(at) (little ? (UINT)t[at] | (UINT)t[(at) + 1] << 8 : (UINT)t[at] << 8 | (UINT)t[(at) + 1])
    size_t at = little ? (size_t)TWO(4) | (size_t)TWO(6) << 16 : (size_t)TWO(4) << 16 | (size_t)TWO(6);
    if (at > len - 2) return 0;
    UINT n = TWO(at);
    for (at += 2; n-- && at + 12 <= len; at += 12) if (TWO(at) == 0x0112) return (int)TWO(at + 8);
#undef TWO
    return 0;
}

/* The same for a JPEG file, whose EXIF data is in a part of its own before the picture. */
static int jpeg_orientation(const WCHAR *path) {
    IStream *s = is_data(path) ? read_address(path) : NULL;
    BYTE head[4];
    int found = 0;
    if (!s && (is_data(path) || FAILED(SHCreateStreamOnFileEx(path, STGM_READ | STGM_SHARE_DENY_NONE, 0, FALSE, NULL, &s)))) return 0;
    BOOL more = read_bytes(s, head, 2) && head[0] == 0xff && head[1] == 0xd8;
    while (more && !found && read_bytes(s, head, 4) && head[0] == 0xff && head[1] != 0xda) {
        ULONG len = (ULONG)head[2] << 8 | head[3];
        BYTE *part = bn_alloc(len);
        more = len >= 2 && read_bytes(s, part, len - 2);
        if (more && head[1] == 0xe1 && len > 8 && memcmp(part, "Exif\0", 6) == 0) found = find_orientation(part + 6, len - 8);
        free(part);
    }
    IStream_Release(s);
    return found;
}

/* How a camera was held, from 1 (upright) to 8, as EXIF has it. */
static int orientation_of(const WCHAR *path, IWICBitmapFrameDecode *f) {
    static const WCHAR *const names[] = {L"System.Photo.Orientation", L"/app1/ifd/{ushort=274}", L"/ifd/{ushort=274}"};
    IWICMetadataQueryReader *r = NULL;
    int found = 0;
    if (SUCCEEDED(IWICBitmapFrameDecode_GetMetadataQueryReader(f, &r)) && r) {
        for (size_t i = 0; i < ARRAYSIZE(names) && !found; i++) {
            PROPVARIANT v;
            PropVariantInit(&v);
            if (FAILED(IWICMetadataQueryReader_GetMetadataByName(r, names[i], &v))) continue;
            if (v.vt == VT_UI2) found = v.uiVal;
            else if (v.vt == VT_UI1) found = v.bVal;
            else if (v.vt == VT_I2) found = v.iVal;
            else if (v.vt == VT_UI4 || v.vt == VT_I4) found = (int)v.ulVal;
            PropVariantClear(&v);
        }
        IWICMetadataQueryReader_Release(r);
    }
    if (!found) found = jpeg_orientation(path);
    return found >= 1 && found <= 8 ? found : 1;
}

/* Turns a picture upright. */
static void set_upright(BnPixmap *p, int orientation) {
    int w = p->w, h = p->h;
    if (orientation < 2) return;
    BOOL lies = orientation > 4;
    BnPixmap to = {bn_alloc((size_t)w * (size_t)h * 4), lies ? h : w, lies ? w : h};
    for (int y = 0; y < to.h; y++) for (int x = 0; x < to.w; x++) {
        int sx = lies ? y : x, sy = lies ? x : y;
        if (orientation == 2 || orientation == 3 || orientation == 7 || orientation == 8) sx = w - 1 - sx;
        if (orientation == 3 || orientation == 4 || orientation == 6 || orientation == 7) sy = h - 1 - sy;
        to.bits[(size_t)y * (size_t)to.w + (size_t)x] = p->bits[(size_t)sy * (size_t)w + (size_t)sx];
    }
    free(p->bits);
    *p = to;
}

static BOOL decode(const WCHAR *path, UINT most, BnPixmap *out) {
    IWICBitmapFrameDecode *f = open_frame(path);
    IWICFormatConverter *c = NULL;
    IWICBitmapScaler *z = NULL;
    IWICBitmapSource *from = (IWICBitmapSource *)f;
    UINT w = 0, h = 0;
    BOOL ok = FALSE;
    memset(out, 0, sizeof *out);
    if (!f) return FALSE;
    IWICBitmapFrameDecode_GetSize(f, &w, &h);
    if (w > most || h > most) {
        double k = (double)most / max(w, h);
        w = max((UINT)(w * k), 1);
        h = max((UINT)(h * k), 1);
        if (SUCCEEDED(IWICImagingFactory_CreateBitmapScaler(wic, &z)) && SUCCEEDED(IWICBitmapScaler_Initialize(z, from, w, h, WICBitmapInterpolationModeFant))) from = (IWICBitmapSource *)z;
    }
    if (w && h && SUCCEEDED(IWICImagingFactory_CreateFormatConverter(wic, &c)) && SUCCEEDED(IWICFormatConverter_Initialize(c, from, &IID_Bgra, WICBitmapDitherTypeNone, NULL, 0, WICBitmapPaletteTypeCustom))) {
        out->bits = bn_alloc((size_t)w * h * 4);
        out->w = (int)w;
        out->h = (int)h;
        ok = SUCCEEDED(IWICFormatConverter_CopyPixels(c, NULL, w * 4, w * 4 * h, (BYTE *)out->bits));
        if (ok) set_upright(out, orientation_of(path, f));
        else { free(out->bits); out->bits = NULL; }
    }
    if (c) IWICFormatConverter_Release(c);
    if (z) IWICBitmapScaler_Release(z);
    IWICBitmapFrameDecode_Release(f);
    return ok;
}

BnPicture *bn_picture(BnStr uri) {
    WCHAR *path = bn_wide(uri.p, uri.len);
    if (_wcsnicmp(path, L"file:", 5) == 0) {
        WCHAR *plain = bn_alloc((wcslen(path) + MAX_PATH) * sizeof *plain);
        DWORD room = (DWORD)wcslen(path) + MAX_PATH;
        if (SUCCEEDED(PathCreateFromUrlW(path, plain, &room, 0))) { WCHAR *address = path; path = plain; plain = address; }
        free(plain);
    }
    WIN32_FILE_ATTRIBUTE_DATA file;
    if (is_data(path) || !GetFileAttributesExW(path, GetFileExInfoStandard, &file)) memset(&file, 0, sizeof file);
    for (BnPicture *p = pictures; p; p = p->next) {
        BOOL same = CompareFileTime(&p->file.ftLastWriteTime, &file.ftLastWriteTime) == 0 && p->file.nFileSizeLow == file.nFileSizeLow && p->file.nFileSizeHigh == file.nFileSizeHigh;
        if (same && wcscmp(p->path, path) == 0) {
            free(path);
            p->users++;
            return p;
        }
    }
    BnPicture *p = bn_alloc(sizeof *p);
    p->path = path;
    p->file = file;
    p->number = ++picture_count;
    p->users = 1;
    p->used = frame;
    p->next = pictures;
    pictures = p;
    UINT w = 0, h = 0;
    IWICBitmapFrameDecode *f = open_frame(path);
    if (f) {
        IWICBitmapFrameDecode_GetSize(f, &w, &h);
        BOOL lies = orientation_of(path, f) > 4;
        IWICBitmapFrameDecode_Release(f);
        if (lies) { UINT was = w; w = h; h = was; }
    }
    p->w = (int)w;
    p->h = (int)h;
    p->bad = !w || !h;
    return p;
}

/* A few pictures that nobody shows now are kept, because a drawing asks for its own every time. */
void bn_picture_free(BnPicture *p) {
    if (!p) return;
    p->users--;
    p->used = frame;
    int idle = 0;
    for (BnPicture *q = pictures; q; q = q->next) idle += q->users <= 0;
    while (idle > 16) {
        BnPicture **oldest = NULL;
        for (BnPicture **q = &pictures; *q; q = &(*q)->next) if ((*q)->users <= 0 && (!oldest || (*q)->used < (*oldest)->used)) oldest = q;
        if (!oldest) return;
        BnPicture *gone = *oldest;
        *oldest = gone->next;
        BN_FREE(gone->bitmap);
        free(gone->path);
        free(gone);
        idle--;
    }
}

BOOL bn_picture_size(BnStr path, int *w, int *h) {
    BnPicture *p = bn_picture(path);
    *w = p->w;
    *h = p->h;
    BOOL ok = !p->bad;
    bn_picture_free(p);
    return ok;
}

BOOL bn_picture_good(BnPicture *p) {
    BnPixmap m;
    if (p->bad || (p->bitmap && p->age == age)) return !p->bad;
    /* Whether the file is whole only shows when it is read. */
    if (!decode(p->path, bn_gfx.dc ? bn_gfx.dc->v->GetMaximumBitmapSize(bn_gfx.dc) : 4096, &m)) { p->bad = TRUE; return FALSE; }
    if (bn_gfx.dc) {
        BN_FREE(p->bitmap);
        p->bitmap = bn_bitmap(&m, m.w, m.h, 0);
        p->age = age;
    }
    free(m.bits);
    return TRUE;
}

static BOOL load(BnPicture *p, BnPixmap *m) { return !p->bad && bn_gfx.dc && decode(p->path, bn_gfx.dc->v->GetMaximumBitmapSize(bn_gfx.dc), m); }

BnBitmap *bn_picture_bitmap(BnPicture *p, uint32_t tint, int *w, int *h) {
    *w = p->w;
    *h = p->h;
    BnPixmap m;
    if (tint) {
        uint32_t key[3] = {p->number, tint, 0x74696e74};
        Made *made = find_made(key, sizeof key);
        if (made) return made->bitmap;
        if (!load(p, &m)) { p->bad = TRUE; return NULL; }
        BnRgba c = bn_rgba(tint);
        for (size_t i = 0; i < (size_t)m.w * (size_t)m.h; i++) {
            float a = (float)(m.bits[i] >> 24) * c.a;
            m.bits[i] = (uint32_t)(a + 0.5f) << 24 | (uint32_t)(c.r * a + 0.5f) << 16 | (uint32_t)(c.g * a + 0.5f) << 8 | (uint32_t)(c.b * a + 0.5f);
        }
        made = keep_made(key, sizeof key, &m);
        free(m.bits);
        return made ? made->bitmap : NULL;
    }
    if (p->age != age) { BN_FREE(p->bitmap); p->age = age; }
    if (!p->bitmap && !p->bad && bn_gfx.dc) {
        if (load(p, &m)) {
            p->bitmap = bn_bitmap(&m, m.w, m.h, 0);
            free(m.bits);
        }
        p->bad = !p->bitmap;
    }
    return p->bitmap;
}

/* ---- the end ---- */

static size_t drop_kept(void) {
    size_t bytes = (size_t)made_bytes;
    for (int i = 0; i < (int)ARRAYSIZE(spares); i++) {
        if (spares[i].bitmap) bytes += (size_t)spares[i].w * (size_t)spares[i].h * 4;
        BN_FREE(spares[i].bitmap);
        spares[i].busy = FALSE;
    }
    for (int i = 0; i < (int)ARRAYSIZE(made_list); i++) drop_made(&made_list[i]);
    for (BnPicture *p = pictures; p; p = p->next) {
        if (p->bitmap) bytes += (size_t)p->w * (size_t)p->h * 4;
        BN_FREE(p->bitmap);
    }
    return bytes;
}

size_t bn_gfx_trim(void) {
    size_t bytes = drop_kept();
    IDXGIDevice3 *dxgi = NULL;
    if (!d3d) return bytes;
    /* What the driver keeps for later. */
    if (SUCCEEDED(ID3D11Device_QueryInterface(d3d, &IID_IDXGIDevice3, (void **)&dxgi))) {
        IDXGIDevice3_Trim(dxgi);
        IDXGIDevice3_Release(dxgi);
    }
    return bytes;
}

void bn_gfx_lost(void) {
    age++;
    clipped = FALSE;
    shown = 0;
    drop_kept();
    BN_FREE(blur_effect);
    BN_FREE(bn_gfx.brush);
    if (bn_gfx.dc) bn_gfx.dc->v->SetTarget(bn_gfx.dc, NULL);
    BN_FREE(screen);
    target = NULL;
    BN_FREE(bn_gfx.dc);
    BN_FREE(device);
    /* What the device still holds of the window's pictures goes first, and the swap chain itself with
     * the second flush: a window takes a new one only once the old one is really gone. */
    ID3D11DeviceContext *cx = NULL;
    if (d3d) ID3D11Device_GetImmediateContext(d3d, &cx);
    if (cx) {
        ID3D11DeviceContext_ClearState(cx);
        ID3D11DeviceContext_Flush(cx);
    }
    if (swap) IDXGISwapChain1_Release(swap);
    swap = NULL;
    if (cx) {
        ID3D11DeviceContext_Flush(cx);
        ID3D11DeviceContext_Release(cx);
    }
    if (d3d) ID3D11Device_Release(d3d);
    d3d = NULL;
}

void bn_gfx_stop(void) {
    /* What does not depend on the device was made by the factory and stays with it for the next window. */
    BnD2dFactory *factory = bn_gfx.factory;
    bn_gfx_lost();
    while (pictures) {
        BnPicture *p = pictures;
        pictures = p->next;
        free(p->path);
        free(p);
    }
    if (wic) IWICImagingFactory_Release(wic);
    wic = NULL;
    memset(&bn_gfx, 0, sizeof bn_gfx);
    bn_gfx.factory = factory;
}
