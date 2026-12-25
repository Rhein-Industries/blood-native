/* Direct2D, DirectWrite and the windowless rich edit control, declared for C.
 *
 * Microsoft's dwrite.h and textserv.h can only be read by a C++ compiler, and d2d1_1.h hides from C
 * what this host needs. Blood compiles a package's foreign sources as C, so the interfaces are
 * declared here: the methods in use by name, the others as unused slots that keep the order. The
 * order is checked against the SDK's own declarations by scripts/win32-check. Methods that return a
 * structure are left out, because C and C++ return those differently. */
#ifndef BLOOD_NATIVE_WIN32_COM_H
#define BLOOD_NATIVE_WIN32_COM_H

#include <windows.h>
#include <unknwn.h>

#define BN_CALL STDMETHODCALLTYPE
#define BN_UNKNOWN(T) \
    HRESULT(BN_CALL *QueryInterface)(T *, REFIID, void **); \
    ULONG(BN_CALL *AddRef)(T *); \
    ULONG(BN_CALL *Release)(T *)

/* ---- values ---- */

typedef struct { float x, y; } BnPoint;
typedef struct { float left, top, right, bottom; } BnBox;
typedef struct { UINT32 left, top, right, bottom; } BnBoxU;
typedef struct { UINT32 w, h; } BnSizeU;
typedef struct { float r, g, b, a; } BnRgba;
/* x' = x a + y c + e, y' = x b + y d + f */
typedef struct { float a, b, c, d, e, f; } BnMatrix;
typedef struct { UINT32 format, alpha; } BnPixels;
typedef struct { BnPixels pixels; float dpi_x, dpi_y; UINT32 options; void *color; } BnBitmapProps;
typedef struct { float at; BnRgba color; } BnColorStop;
typedef struct { BnPoint from, to; } BnLinearProps;
typedef struct { BnPoint center, offset; float rx, ry; } BnRadialProps;
typedef struct { float opacity; BnMatrix transform; } BnBrushProps;
typedef struct { UINT32 extend_x, extend_y, interpolation; } BnBitmapBrushProps;
typedef struct { BnPoint c1, c2, to; } BnBezier;
typedef struct { BnPoint to; float rx, ry, angle; UINT32 sweep, size; } BnArc;
typedef struct { UINT32 start_cap, end_cap, dash_cap, join; float miter; UINT32 dash; float offset; } BnStroke;
typedef struct { UINT32 pitch; BYTE *bits; } BnMapped;

enum { BN_FORMAT_BGRA = 87 /* DXGI_FORMAT_B8G8R8A8_UNORM */ };
enum { BN_ALPHA_PREMULTIPLIED = 1, BN_ALPHA_IGNORE = 3 };
enum { BN_BITMAP_TARGET = 1, BN_BITMAP_CANNOT_DRAW = 2, BN_BITMAP_CPU_READ = 4, BN_BITMAP_GDI = 8 };
enum { BN_INTERPOLATE_NEAREST = 0, BN_INTERPOLATE_LINEAR = 1, BN_INTERPOLATE_HIGH = 5 };
enum { BN_AA_SMOOTH = 0, BN_AA_ALIASED = 1 };
enum { BN_TEXT_AA_GRAY = 2 };
enum { BN_FILL_EVEN_ODD = 0, BN_FILL_WINDING = 1 };
enum { BN_CAP_FLAT, BN_CAP_SQUARE, BN_CAP_ROUND };
enum { BN_JOIN_MITER, BN_JOIN_BEVEL, BN_JOIN_ROUND, BN_JOIN_MITER_OR_BEVEL };
enum { BN_DASH_SOLID = 0, BN_DASH_CUSTOM = 5 };

/* ---- Direct2D ---- */

typedef struct BnGeometry BnGeometry;
typedef struct BnSink BnSink;
typedef struct BnBrush BnBrush;
typedef struct BnBitmap BnBitmap;
typedef struct BnDc BnDc;
typedef struct BnEffect BnEffect;
typedef struct BnD2dDevice BnD2dDevice;
typedef struct BnD2dFactory BnD2dFactory;

/* ID2D1Brush, with ID2D1SolidColorBrush::SetColor. */
typedef struct {
    BN_UNKNOWN(BnBrush);
    void *GetFactory;
    void(BN_CALL *SetOpacity)(BnBrush *, float);
    void(BN_CALL *SetTransform)(BnBrush *, const BnMatrix *);
    void *GetOpacity, *GetTransform;
    void(BN_CALL *SetColor)(BnBrush *, const BnRgba *); /* solid brushes only */
} BnBrushVtbl;
struct BnBrush { const BnBrushVtbl *v; };

/* ID2D1Bitmap1 */
typedef struct {
    BN_UNKNOWN(BnBitmap);
    void *GetFactory, *GetSize, *GetPixelSize, *GetPixelFormat, *GetDpi;
    HRESULT(BN_CALL *CopyFromBitmap)(BnBitmap *, const BnPoint *to, BnBitmap *from, const BnBoxU *part);
    void *CopyFromRenderTarget;
    HRESULT(BN_CALL *CopyFromMemory)(BnBitmap *, const BnBoxU *to, const void *bits, UINT32 pitch);
    void *GetColorContext, *GetOptions, *GetSurface;
    HRESULT(BN_CALL *Map)(BnBitmap *, UINT32 options, BnMapped *);
    HRESULT(BN_CALL *Unmap)(BnBitmap *);
} BnBitmapVtbl;
struct BnBitmap { const BnBitmapVtbl *v; };

/* ID2D1Geometry, with ID2D1PathGeometry::Open. */
typedef struct {
    BN_UNKNOWN(BnGeometry);
    void *GetFactory;
    HRESULT(BN_CALL *GetBounds)(BnGeometry *, const BnMatrix *, BnBox *);
    HRESULT(BN_CALL *GetWidenedBounds)(BnGeometry *, float width, IUnknown *style, const BnMatrix *, float tolerance, BnBox *);
    void *others[11];
    HRESULT(BN_CALL *Open)(BnGeometry *, BnSink **); /* path geometries only */
} BnGeometryVtbl;
struct BnGeometry { const BnGeometryVtbl *v; };

/* ID2D1GeometrySink */
typedef struct {
    BN_UNKNOWN(BnSink);
    void(BN_CALL *SetFillMode)(BnSink *, UINT32);
    void(BN_CALL *SetSegmentFlags)(BnSink *, UINT32);
    void(BN_CALL *BeginFigure)(BnSink *, BnPoint, UINT32 hollow);
    void(BN_CALL *AddLines)(BnSink *, const BnPoint *, UINT32);
    void(BN_CALL *AddBeziers)(BnSink *, const BnBezier *, UINT32);
    void(BN_CALL *EndFigure)(BnSink *, UINT32 closed);
    HRESULT(BN_CALL *Close)(BnSink *);
    void(BN_CALL *AddLine)(BnSink *, BnPoint);
    void(BN_CALL *AddBezier)(BnSink *, const BnBezier *);
    void *AddQuadraticBezier, *AddQuadraticBeziers;
    void(BN_CALL *AddArc)(BnSink *, const BnArc *);
} BnSinkVtbl;
struct BnSink { const BnSinkVtbl *v; };

/* ID2D1Effect */
typedef struct {
    BN_UNKNOWN(BnEffect);
    void *properties[6];
    HRESULT(BN_CALL *SetValue)(BnEffect *, UINT32 index, UINT32 type, const BYTE *, UINT32 size);
    void *more[4];
    void(BN_CALL *SetInput)(BnEffect *, UINT32 index, void *image, BOOL invalidate);
    void *SetInputCount, *GetInput, *GetInputCount;
    void(BN_CALL *GetOutput)(BnEffect *, IUnknown **image);
} BnEffectVtbl;
struct BnEffect { const BnEffectVtbl *v; };

typedef struct { BnPoint center; float across, down; } BnEllipse;

/* ID2D1DeviceContext. The base ID2D1RenderTarget has 57 methods; `1` marks the newer forms. */
typedef struct {
    BN_UNKNOWN(BnDc);
    void *GetFactory;
    void *CreateBitmap, *CreateBitmapFromWicBitmap, *CreateSharedBitmap, *CreateBitmapBrush;
    HRESULT(BN_CALL *CreateSolidColorBrush)(BnDc *, const BnRgba *, const BnBrushProps *, BnBrush **);
    HRESULT(BN_CALL *CreateGradientStopCollection)(BnDc *, const BnColorStop *, UINT32 n, UINT32 gamma, UINT32 extend, IUnknown **);
    HRESULT(BN_CALL *CreateLinearGradientBrush)(BnDc *, const BnLinearProps *, const BnBrushProps *, IUnknown *stops, BnBrush **);
    HRESULT(BN_CALL *CreateRadialGradientBrush)(BnDc *, const BnRadialProps *, const BnBrushProps *, IUnknown *stops, BnBrush **);
    void *CreateCompatibleRenderTarget, *CreateLayer, *CreateMesh;
    void(BN_CALL *DrawLine)(BnDc *, BnPoint, BnPoint, BnBrush *, float width, IUnknown *style);
    void *DrawRectangle;
    void(BN_CALL *FillRectangle)(BnDc *, const BnBox *, BnBrush *);
    void *DrawRoundedRectangle, *FillRoundedRectangle, *DrawEllipse;
    void(BN_CALL *FillEllipse)(BnDc *, const BnEllipse *, BnBrush *);
    void(BN_CALL *DrawGeometry)(BnDc *, BnGeometry *, BnBrush *, float width, IUnknown *style);
    void(BN_CALL *FillGeometry)(BnDc *, BnGeometry *, BnBrush *, BnBrush *opacity);
    void *FillMesh, *FillOpacityMask;
    void(BN_CALL *DrawBitmap)(BnDc *, BnBitmap *, const BnBox *to, float opacity, UINT32 interpolation, const BnBox *from);
    void *DrawText_, *DrawTextLayout;
    void(BN_CALL *DrawGlyphRun)(BnDc *, BnPoint, const void *run, BnBrush *, UINT32 measuring);
    void(BN_CALL *SetTransform)(BnDc *, const BnMatrix *);
    void *GetTransform;
    void(BN_CALL *SetAntialiasMode)(BnDc *, UINT32);
    void *GetAntialiasMode;
    void(BN_CALL *SetTextAntialiasMode)(BnDc *, UINT32);
    void *GetTextAntialiasMode;
    void *SetTextRenderingParams, *GetTextRenderingParams, *SetTags, *GetTags, *PushLayer, *PopLayer;
    HRESULT(BN_CALL *Flush)(BnDc *, UINT64 *, UINT64 *);
    void *SaveDrawingState, *RestoreDrawingState;
    void(BN_CALL *PushAxisAlignedClip)(BnDc *, const BnBox *, UINT32 antialias);
    void(BN_CALL *PopAxisAlignedClip)(BnDc *);
    void(BN_CALL *Clear)(BnDc *, const BnRgba *);
    void(BN_CALL *BeginDraw)(BnDc *);
    HRESULT(BN_CALL *EndDraw)(BnDc *, UINT64 *, UINT64 *);
    void *GetPixelFormat;
    void(BN_CALL *SetDpi)(BnDc *, float, float);
    void *GetDpi, *GetSize, *GetPixelSize;
    UINT32(BN_CALL *GetMaximumBitmapSize)(BnDc *);
    void *IsSupported;
    HRESULT(BN_CALL *CreateBitmap1)(BnDc *, BnSizeU, const void *bits, UINT32 pitch, const BnBitmapProps *, BnBitmap **);
    void *CreateBitmapFromWicBitmap1, *CreateColorContext, *CreateColorContextFromFilename, *CreateColorContextFromWicColorContext;
    HRESULT(BN_CALL *CreateBitmapFromDxgiSurface)(BnDc *, void *surface, const BnBitmapProps *, BnBitmap **);
    HRESULT(BN_CALL *CreateEffect)(BnDc *, REFCLSID, BnEffect **);
    void *CreateGradientStopCollection1, *CreateImageBrush;
    HRESULT(BN_CALL *CreateBitmapBrush1)(BnDc *, BnBitmap *, const BnBitmapBrushProps *, const BnBrushProps *, BnBrush **);
    void *CreateCommandList, *IsDxgiFormatSupported, *IsBufferPrecisionSupported, *GetImageLocalBounds, *GetImageWorldBounds;
    void *GetGlyphRunWorldBounds, *GetDevice;
    void(BN_CALL *SetTarget)(BnDc *, BnBitmap *);
    void *GetTarget, *SetRenderingControls, *GetRenderingControls, *SetPrimitiveBlend, *GetPrimitiveBlend, *SetUnitMode, *GetUnitMode;
    void *DrawGlyphRun1;
    void(BN_CALL *DrawImage)(BnDc *, IUnknown *image, const BnPoint *offset, const BnBox *part, UINT32 interpolation, UINT32 composite);
    void *DrawGdiMetafile;
    void(BN_CALL *DrawBitmap1)(BnDc *, BnBitmap *, const BnBox *to, float opacity, UINT32 interpolation, const BnBox *from, const void *perspective);
} BnDcVtbl;
struct BnDc { const BnDcVtbl *v; };

/* ID2D1Device */
typedef struct {
    BN_UNKNOWN(BnD2dDevice);
    void *GetFactory;
    HRESULT(BN_CALL *CreateDeviceContext)(BnD2dDevice *, UINT32 options, BnDc **);
} BnD2dDeviceVtbl;
struct BnD2dDevice { const BnD2dDeviceVtbl *v; };

/* ID2D1Factory1 */
typedef struct {
    BN_UNKNOWN(BnD2dFactory);
    void *ReloadSystemMetrics, *GetDesktopDpi, *CreateRectangleGeometry, *CreateRoundedRectangleGeometry, *CreateEllipseGeometry;
    void *CreateGeometryGroup;
    HRESULT(BN_CALL *CreateTransformedGeometry)(BnD2dFactory *, BnGeometry *, const BnMatrix *, BnGeometry **);
    HRESULT(BN_CALL *CreatePathGeometry)(BnD2dFactory *, BnGeometry **);
    HRESULT(BN_CALL *CreateStrokeStyle)(BnD2dFactory *, const BnStroke *, const float *dashes, UINT32 n, IUnknown **);
    void *CreateDrawingStateBlock, *CreateWicBitmapRenderTarget, *CreateHwndRenderTarget, *CreateDxgiSurfaceRenderTarget, *CreateDCRenderTarget;
    HRESULT(BN_CALL *CreateDevice)(BnD2dFactory *, void *dxgi, BnD2dDevice **);
} BnD2dFactoryVtbl;
struct BnD2dFactory { const BnD2dFactoryVtbl *v; };

/* ---- DirectWrite ---- */

typedef struct BnFace BnFace;
typedef struct BnOneFont BnOneFont;
typedef struct BnFamily BnFamily;
typedef struct BnFonts BnFonts;
typedef struct BnFormat BnFormat;
typedef struct BnLayout BnLayout;
typedef struct BnDrawer BnDrawer;
typedef struct BnColorRuns BnColorRuns;
typedef struct BnDwrite BnDwrite;

typedef struct { UINT32 from, len; } BnRange;
typedef struct {
    UINT16 units, ascent, descent;
    INT16 gap;
    UINT16 cap_height, x_height;
    INT16 underline_at;
    UINT16 underline;
    INT16 strike_at;
    UINT16 strike;
} BnFontMetrics;
typedef struct { UINT32 len, trailing, newline; float height, baseline; BOOL trimmed; } BnTextLine;
typedef struct { float left, top, width, width_all, height, max_w, max_h; UINT32 levels, lines; } BnTextSize;
typedef struct { float width; UINT16 len, flags; } BnCluster;
enum { BN_CLUSTER_BREAK = 1, BN_CLUSTER_SPACE = 2, BN_CLUSTER_NEWLINE = 4 };
typedef struct {
    BnFace *face;
    float size;
    UINT32 n;
    const UINT16 *glyphs;
    const float *advances;
    const BnPoint *offsets;
    BOOL sideways;
    UINT32 level;
} BnGlyphs;
typedef struct { const WCHAR *locale, *text; UINT32 len; const UINT16 *clusters; UINT32 at; } BnGlyphText;
typedef struct { float width, thickness, offset, run_height; UINT32 reading, flow; const WCHAR *locale; UINT32 measuring; } BnUnderline;
typedef struct { float width, thickness, offset; UINT32 reading, flow; const WCHAR *locale; UINT32 measuring; } BnStrike;
typedef struct { BnGlyphs run; const BnGlyphText *text; float x, y; BnRgba color; UINT16 palette; } BnColorRun;

enum { BN_READ_LTR = 0, BN_READ_RTL = 1 };
enum { BN_TEXT_LEADING, BN_TEXT_TRAILING, BN_TEXT_CENTER, BN_TEXT_JUSTIFIED };
enum { BN_WRAP_YES = 0, BN_WRAP_NO = 1, BN_WRAP_EMERGENCY = 2 };
enum { BN_SPACING_UNIFORM = 1 };

/* IDWriteFontFace */
typedef struct {
    BN_UNKNOWN(BnFace);
    void *others[11];
    HRESULT(BN_CALL *GetGlyphRunOutline)(BnFace *, float size, const UINT16 *glyphs, const float *advances, const BnPoint *offsets, UINT32 n, BOOL sideways, BOOL rtl, BnSink *);
} BnFaceVtbl;
struct BnFace { const BnFaceVtbl *v; };

/* IDWriteFont */
typedef struct {
    BN_UNKNOWN(BnOneFont);
    void *others[8];
    void(BN_CALL *GetMetrics)(BnOneFont *, BnFontMetrics *);
    HRESULT(BN_CALL *HasCharacter)(BnOneFont *, UINT32 letter, BOOL *has);
} BnOneFontVtbl;
struct BnOneFont { const BnOneFontVtbl *v; };

/* IDWriteFontFamily */
typedef struct {
    BN_UNKNOWN(BnFamily);
    void *GetFontCollection, *GetFontCount, *GetFont, *GetFamilyNames;
    HRESULT(BN_CALL *GetFirstMatchingFont)(BnFamily *, UINT32 weight, UINT32 stretch, UINT32 style, BnOneFont **);
} BnFamilyVtbl;
struct BnFamily { const BnFamilyVtbl *v; };

/* IDWriteFontCollection */
typedef struct {
    BN_UNKNOWN(BnFonts);
    void *GetFontFamilyCount;
    HRESULT(BN_CALL *GetFontFamily)(BnFonts *, UINT32, BnFamily **);
    HRESULT(BN_CALL *FindFamilyName)(BnFonts *, const WCHAR *, UINT32 *, BOOL *);
} BnFontsVtbl;
struct BnFonts { const BnFontsVtbl *v; };

#define BN_FORMAT_METHODS(T) \
    BN_UNKNOWN(T); \
    HRESULT(BN_CALL *SetTextAlignment)(T *, UINT32); \
    HRESULT(BN_CALL *SetParagraphAlignment)(T *, UINT32); \
    HRESULT(BN_CALL *SetWordWrapping)(T *, UINT32); \
    HRESULT(BN_CALL *SetReadingDirection)(T *, UINT32); \
    void *SetFlowDirection, *SetIncrementalTabStop, *SetTrimming; \
    HRESULT(BN_CALL *SetLineSpacing)(T *, UINT32 method, float spacing, float baseline); \
    void *format_getters[17]

/* IDWriteTextFormat */
typedef struct { BN_FORMAT_METHODS(BnFormat); } BnFormatVtbl;
struct BnFormat { const BnFormatVtbl *v; };

/* IDWriteTextLayout1 */
typedef struct {
    BN_FORMAT_METHODS(BnLayout);
    HRESULT(BN_CALL *SetMaxWidth)(BnLayout *, float);
    HRESULT(BN_CALL *SetMaxHeight)(BnLayout *, float);
    void *SetFontCollection;
    HRESULT(BN_CALL *SetFontFamilyName)(BnLayout *, const WCHAR *, BnRange);
    HRESULT(BN_CALL *SetFontWeight)(BnLayout *, UINT32, BnRange);
    HRESULT(BN_CALL *SetFontStyle)(BnLayout *, UINT32, BnRange);
    void *SetFontStretch;
    HRESULT(BN_CALL *SetFontSize)(BnLayout *, float, BnRange);
    HRESULT(BN_CALL *SetUnderline)(BnLayout *, BOOL, BnRange);
    HRESULT(BN_CALL *SetStrikethrough)(BnLayout *, BOOL, BnRange);
    HRESULT(BN_CALL *SetDrawingEffect)(BnLayout *, IUnknown *, BnRange);
    void *SetInlineObject, *SetTypography, *SetLocaleName;
    void *layout_getters[16];
    HRESULT(BN_CALL *Draw)(BnLayout *, void *context, BnDrawer *, float x, float y);
    HRESULT(BN_CALL *GetLineMetrics)(BnLayout *, BnTextLine *, UINT32 cap, UINT32 *n);
    HRESULT(BN_CALL *GetMetrics)(BnLayout *, BnTextSize *);
    void *GetOverhangMetrics;
    HRESULT(BN_CALL *GetClusterMetrics)(BnLayout *, BnCluster *, UINT32 cap, UINT32 *n);
    void *DetermineMinWidth;
    void *HitTestPoint, *HitTestTextPosition, *HitTestTextRange;
    void *SetPairKerning, *GetPairKerning; /* from here on IDWriteTextLayout1 */
    HRESULT(BN_CALL *SetCharacterSpacing)(BnLayout *, float before, float after, float least, BnRange);
} BnLayoutVtbl;
struct BnLayout { const BnLayoutVtbl *v; };

/* IDWriteTextRenderer, which the host implements. */
typedef struct {
    BN_UNKNOWN(BnDrawer);
    HRESULT(BN_CALL *IsPixelSnappingDisabled)(BnDrawer *, void *, BOOL *);
    HRESULT(BN_CALL *GetCurrentTransform)(BnDrawer *, void *, BnMatrix *);
    HRESULT(BN_CALL *GetPixelsPerDip)(BnDrawer *, void *, float *);
    HRESULT(BN_CALL *DrawGlyphRun)(BnDrawer *, void *, float x, float y, UINT32 measuring, const BnGlyphs *, const BnGlyphText *, IUnknown *);
    HRESULT(BN_CALL *DrawUnderline)(BnDrawer *, void *, float x, float y, const BnUnderline *, IUnknown *);
    HRESULT(BN_CALL *DrawStrikethrough)(BnDrawer *, void *, float x, float y, const BnStrike *, IUnknown *);
    HRESULT(BN_CALL *DrawInlineObject)(BnDrawer *, void *, float x, float y, IUnknown *, BOOL, BOOL, IUnknown *);
} BnDrawerVtbl;
struct BnDrawer { const BnDrawerVtbl *v; };

/* IDWriteColorGlyphRunEnumerator */
typedef struct {
    BN_UNKNOWN(BnColorRuns);
    HRESULT(BN_CALL *MoveNext)(BnColorRuns *, BOOL *);
    HRESULT(BN_CALL *GetCurrentRun)(BnColorRuns *, const BnColorRun **);
} BnColorRunsVtbl;
struct BnColorRuns { const BnColorRunsVtbl *v; };

/* IDWriteFactory2 */
typedef struct {
    BN_UNKNOWN(BnDwrite);
    HRESULT(BN_CALL *GetSystemFontCollection)(BnDwrite *, BnFonts **, BOOL check);
    void *collections[3], *CreateFontFileReference, *CreateCustomFontFileReference, *CreateFontFace;
    void *CreateRenderingParams, *CreateMonitorRenderingParams, *CreateCustomRenderingParams, *RegisterFontFileLoader, *UnregisterFontFileLoader;
    HRESULT(BN_CALL *CreateTextFormat)(BnDwrite *, const WCHAR *family, BnFonts *, UINT32 weight, UINT32 style, UINT32 stretch, float size, const WCHAR *locale, BnFormat **);
    void *CreateTypography, *GetGdiInterop;
    HRESULT(BN_CALL *CreateTextLayout)(BnDwrite *, const WCHAR *, UINT32, BnFormat *, float w, float h, BnLayout **);
    void *CreateGdiCompatibleTextLayout, *CreateEllipsisTrimmingSign, *CreateTextAnalyzer, *CreateNumberSubstitution, *CreateGlyphRunAnalysis;
    void *GetEudcFontCollection, *CreateCustomRenderingParams1, *GetSystemFontFallback, *CreateFontFallbackBuilder;
    HRESULT(BN_CALL *TranslateColorGlyphRun)(BnDwrite *, float x, float y, const BnGlyphs *, const BnGlyphText *, UINT32 measuring, const BnMatrix *, UINT32 palette, BnColorRuns **);
} BnDwriteVtbl;
struct BnDwrite { const BnDwriteVtbl *v; };

/* ---- the windowless rich edit control ---- */

typedef struct BnServices BnServices;
typedef struct BnTextHost BnTextHost;

/* ITextServices2. The last two methods are missing in versions without Direct2D. */
typedef struct {
    BN_UNKNOWN(BnServices);
    HRESULT(BN_CALL *TxSendMessage)(BnServices *, UINT, WPARAM, LPARAM, LRESULT *);
    HRESULT(BN_CALL *TxDraw)(BnServices *, DWORD aspect, LONG index, void *, void *, HDC, HDC, const RECTL *, const RECTL *, RECT *update, BOOL(CALLBACK *)(DWORD), DWORD, LONG view);
    void *TxGetHScroll;
    HRESULT(BN_CALL *TxGetVScroll)(BnServices *, LONG *min, LONG *max, LONG *pos, LONG *page, BOOL *);
    void *OnTxSetCursor, *TxQueryHitPoint;
    HRESULT(BN_CALL *OnTxInPlaceActivate)(BnServices *, const RECT *);
    HRESULT(BN_CALL *OnTxInPlaceDeactivate)(BnServices *);
    HRESULT(BN_CALL *OnTxUIActivate)(BnServices *);
    HRESULT(BN_CALL *OnTxUIDeactivate)(BnServices *);
    HRESULT(BN_CALL *TxGetText)(BnServices *, BSTR *);
    HRESULT(BN_CALL *TxSetText)(BnServices *, const WCHAR *);
    void *TxGetCurTargetX, *TxGetBaseLinePos, *TxGetNaturalSize, *TxGetDropTarget;
    HRESULT(BN_CALL *OnTxPropertyBitsChange)(BnServices *, DWORD mask, DWORD bits);
    void *TxGetCachedSize;
    void *TxGetNaturalSize2; /* from here on ITextServices2 */
    HRESULT(BN_CALL *TxDrawD2D)(BnServices *, BnDc *, const RECTL *, RECT *update, LONG view);
} BnServicesVtbl;
struct BnServices { const BnServicesVtbl *v; };

/* ITextHost2, which the host implements. */
typedef struct {
    BN_UNKNOWN(BnTextHost);
    HDC(BN_CALL *TxGetDC)(BnTextHost *);
    INT(BN_CALL *TxReleaseDC)(BnTextHost *, HDC);
    BOOL(BN_CALL *TxShowScrollBar)(BnTextHost *, INT, BOOL);
    BOOL(BN_CALL *TxEnableScrollBar)(BnTextHost *, INT, INT);
    BOOL(BN_CALL *TxSetScrollRange)(BnTextHost *, INT, LONG, INT, BOOL);
    BOOL(BN_CALL *TxSetScrollPos)(BnTextHost *, INT, INT, BOOL);
    void(BN_CALL *TxInvalidateRect)(BnTextHost *, const RECT *, BOOL);
    void(BN_CALL *TxViewChange)(BnTextHost *, BOOL);
    BOOL(BN_CALL *TxCreateCaret)(BnTextHost *, HBITMAP, INT, INT);
    BOOL(BN_CALL *TxShowCaret)(BnTextHost *, BOOL);
    BOOL(BN_CALL *TxSetCaretPos)(BnTextHost *, INT, INT);
    BOOL(BN_CALL *TxSetTimer)(BnTextHost *, UINT, UINT);
    void(BN_CALL *TxKillTimer)(BnTextHost *, UINT);
    void(BN_CALL *TxScrollWindowEx)(BnTextHost *, INT, INT, const RECT *, const RECT *, HRGN, RECT *, UINT);
    void(BN_CALL *TxSetCapture)(BnTextHost *, BOOL);
    void(BN_CALL *TxSetFocus)(BnTextHost *);
    void(BN_CALL *TxSetCursor)(BnTextHost *, HCURSOR, BOOL);
    BOOL(BN_CALL *TxScreenToClient)(BnTextHost *, POINT *);
    BOOL(BN_CALL *TxClientToScreen)(BnTextHost *, POINT *);
    HRESULT(BN_CALL *TxActivate)(BnTextHost *, LONG *);
    HRESULT(BN_CALL *TxDeactivate)(BnTextHost *, LONG);
    HRESULT(BN_CALL *TxGetClientRect)(BnTextHost *, RECT *);
    HRESULT(BN_CALL *TxGetViewInset)(BnTextHost *, RECT *);
    HRESULT(BN_CALL *TxGetCharFormat)(BnTextHost *, const void **);
    HRESULT(BN_CALL *TxGetParaFormat)(BnTextHost *, const void **);
    COLORREF(BN_CALL *TxGetSysColor)(BnTextHost *, int);
    HRESULT(BN_CALL *TxGetBackStyle)(BnTextHost *, UINT32 *);
    HRESULT(BN_CALL *TxGetMaxLength)(BnTextHost *, DWORD *);
    HRESULT(BN_CALL *TxGetScrollBars)(BnTextHost *, DWORD *);
    HRESULT(BN_CALL *TxGetPasswordChar)(BnTextHost *, WCHAR *);
    HRESULT(BN_CALL *TxGetAcceleratorPos)(BnTextHost *, LONG *);
    HRESULT(BN_CALL *TxGetExtent)(BnTextHost *, SIZEL *);
    HRESULT(BN_CALL *OnTxCharFormatChange)(BnTextHost *, const void *);
    HRESULT(BN_CALL *OnTxParaFormatChange)(BnTextHost *, const void *);
    HRESULT(BN_CALL *TxGetPropertyBits)(BnTextHost *, DWORD mask, DWORD *);
    HRESULT(BN_CALL *TxNotify)(BnTextHost *, DWORD code, void *);
    HANDLE(BN_CALL *TxImmGetContext)(BnTextHost *);
    void(BN_CALL *TxImmReleaseContext)(BnTextHost *, HANDLE);
    HRESULT(BN_CALL *TxGetSelectionBarWidth)(BnTextHost *, LONG *);
    BOOL(BN_CALL *TxIsDoubleClickPending)(BnTextHost *); /* from here on ITextHost2 */
    HRESULT(BN_CALL *TxGetWindow)(BnTextHost *, HWND *);
    HRESULT(BN_CALL *TxSetForegroundWindow)(BnTextHost *);
    HPALETTE(BN_CALL *TxGetPalette)(BnTextHost *);
    HRESULT(BN_CALL *TxGetEastAsianFlags)(BnTextHost *, LONG *);
    HCURSOR(BN_CALL *TxSetCursor2)(BnTextHost *, HCURSOR, BOOL);
    void(BN_CALL *TxFreeTextServicesNotification)(BnTextHost *);
    HRESULT(BN_CALL *TxGetEditStyle)(BnTextHost *, DWORD, DWORD *);
    HRESULT(BN_CALL *TxGetWindowStyles)(BnTextHost *, DWORD *, DWORD *);
    HRESULT(BN_CALL *TxShowDropCaret)(BnTextHost *, BOOL, HDC, const RECT *);
    HRESULT(BN_CALL *TxDestroyCaret)(BnTextHost *);
    HRESULT(BN_CALL *TxGetHorzExtent)(BnTextHost *, LONG *);
} BnTextHostVtbl;
struct BnTextHost { const BnTextHostVtbl *v; };

/* TXTBIT_* */
enum {
    BN_TX_RICH = 1, BN_TX_MULTILINE = 2, BN_TX_READONLY = 4, BN_TX_PASSWORD = 0x10, BN_TX_HIDE_SELECTION = 0x20, BN_TX_WRAP = 0x400,
    BN_TX_NO_DRAG = 0x1000, BN_TX_MAX_LENGTH = 0x8000, BN_TX_SCROLL_BARS = 0x10000, BN_TX_CHAR_FORMAT = 0x20000,
    BN_TX_PARA_FORMAT = 0x40000, BN_TX_EXTENT = 0x80000, BN_TX_CLIENT_RECT = 0x100000, BN_TX_D2D = 0x1000000
};

#endif
