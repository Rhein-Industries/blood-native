// Compares the places of the methods in desktop/host/win32_com.h with those in the headers of
// Direct2D, DirectWrite and the rich edit control, which only a C++ compiler reads. A pointer to a
// virtual method holds its place in the table with GCC and Clang, but not with Microsoft's compiler.
// The fields of the structures are compared as well.
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <windows.h>
#include <d2d1_1.h>
#include <d2d1effects.h>
#include <dwrite_2.h>
#include <richedit.h>
#include <textserv.h>
#include "win32_com.h"

static int wrong, right;

template <class M> static size_t place(M m) {
    size_t p[2] = {0, 0};
    memcpy(p, &m, sizeof m < sizeof p ? sizeof m : sizeof p);
    return p[0] - 1;
}

static void check(const char *name, size_t ours, size_t theirs) {
    if (ours == theirs) { right++; return; }
    wrong++;
    printf("%s is method %u, not %u\n", name, (unsigned)(theirs / sizeof(void *)), (unsigned)(ours / sizeof(void *)));
}
#define SAME(Ours, Theirs, name) check(#Theirs "::" #name, offsetof(Ours, name), place(&Theirs::name))
#define NAMED(Ours, name, Theirs, theirs) check(#Theirs "::" #theirs, offsetof(Ours, name), place(&Theirs::theirs))
// For a method of several forms: the class and the arguments of the one that is meant.
#define FORM(Ours, name, Result, Theirs, theirs, ...) check(#Theirs "::" #theirs, offsetof(Ours, name), place(static_cast<Result (STDMETHODCALLTYPE Theirs::*)(__VA_ARGS__)>(&Theirs::theirs)))
#define FORM_CONST(Ours, name, Result, Theirs, theirs, ...) check(#Theirs "::" #theirs, offsetof(Ours, name), place(static_cast<Result (STDMETHODCALLTYPE Theirs::*)(__VA_ARGS__) const>(&Theirs::theirs)))
#define SIZE(Ours, Theirs) do { if (sizeof(Ours) == sizeof(Theirs)) right++; else { wrong++; printf(#Ours " has %u bytes, " #Theirs " %u\n", (unsigned)sizeof(Ours), (unsigned)sizeof(Theirs)); } } while (0)
#define AT(Ours, name, Theirs, theirs) do { if (offsetof(Ours, name) == offsetof(Theirs, theirs)) right++; else { wrong++; printf(#Theirs "." #theirs " is at %u, not %u\n", (unsigned)offsetof(Theirs, theirs), (unsigned)offsetof(Ours, name)); } } while (0)

int main() {
    SAME(BnBrushVtbl, ID2D1Brush, SetOpacity);
    FORM(BnBrushVtbl, SetTransform, void, ID2D1Brush, SetTransform, const D2D1_MATRIX_3X2_F *);
    FORM(BnBrushVtbl, SetColor, void, ID2D1SolidColorBrush, SetColor, const D2D1_COLOR_F *);

    SAME(BnBitmapVtbl, ID2D1Bitmap1, CopyFromBitmap);
    SAME(BnBitmapVtbl, ID2D1Bitmap1, CopyFromMemory);
    SAME(BnBitmapVtbl, ID2D1Bitmap1, Map);
    SAME(BnBitmapVtbl, ID2D1Bitmap1, Unmap);

    FORM_CONST(BnGeometryVtbl, GetBounds, HRESULT, ID2D1Geometry, GetBounds, const D2D1_MATRIX_3X2_F *, D2D1_RECT_F *);
    FORM_CONST(BnGeometryVtbl, GetWidenedBounds, HRESULT, ID2D1Geometry, GetWidenedBounds, FLOAT, ID2D1StrokeStyle *, const D2D1_MATRIX_3X2_F *, FLOAT, D2D1_RECT_F *);
    SAME(BnGeometryVtbl, ID2D1PathGeometry, Open);

    SAME(BnSinkVtbl, ID2D1GeometrySink, SetFillMode);
    SAME(BnSinkVtbl, ID2D1GeometrySink, SetSegmentFlags);
    SAME(BnSinkVtbl, ID2D1GeometrySink, BeginFigure);
    SAME(BnSinkVtbl, ID2D1GeometrySink, AddLines);
    SAME(BnSinkVtbl, ID2D1GeometrySink, AddBeziers);
    SAME(BnSinkVtbl, ID2D1GeometrySink, EndFigure);
    SAME(BnSinkVtbl, ID2D1GeometrySink, Close);
    SAME(BnSinkVtbl, ID2D1GeometrySink, AddLine);
    FORM(BnSinkVtbl, AddBezier, void, ID2D1GeometrySink, AddBezier, const D2D1_BEZIER_SEGMENT *);
    FORM(BnSinkVtbl, AddArc, void, ID2D1GeometrySink, AddArc, const D2D1_ARC_SEGMENT *);

    FORM(BnEffectVtbl, SetValue, HRESULT, ID2D1Properties, SetValue, UINT32, D2D1_PROPERTY_TYPE, const BYTE *, UINT32);
    SAME(BnEffectVtbl, ID2D1Effect, SetInput);
    SAME(BnEffectVtbl, ID2D1Effect, GetOutput);

    FORM(BnDcVtbl, CreateSolidColorBrush, HRESULT, ID2D1RenderTarget, CreateSolidColorBrush, const D2D1_COLOR_F *, const D2D1_BRUSH_PROPERTIES *, ID2D1SolidColorBrush **);
    FORM(BnDcVtbl, CreateGradientStopCollection, HRESULT, ID2D1RenderTarget, CreateGradientStopCollection, const D2D1_GRADIENT_STOP *, UINT, D2D1_GAMMA, D2D1_EXTEND_MODE, ID2D1GradientStopCollection **);
    FORM(BnDcVtbl, CreateLinearGradientBrush, HRESULT, ID2D1RenderTarget, CreateLinearGradientBrush, const D2D1_LINEAR_GRADIENT_BRUSH_PROPERTIES *, const D2D1_BRUSH_PROPERTIES *, ID2D1GradientStopCollection *, ID2D1LinearGradientBrush **);
    FORM(BnDcVtbl, CreateRadialGradientBrush, HRESULT, ID2D1RenderTarget, CreateRadialGradientBrush, const D2D1_RADIAL_GRADIENT_BRUSH_PROPERTIES *, const D2D1_BRUSH_PROPERTIES *, ID2D1GradientStopCollection *, ID2D1RadialGradientBrush **);
    SAME(BnDcVtbl, ID2D1RenderTarget, DrawLine);
    FORM(BnDcVtbl, FillRectangle, void, ID2D1RenderTarget, FillRectangle, const D2D1_RECT_F *, ID2D1Brush *);
    SAME(BnDcVtbl, ID2D1RenderTarget, DrawGeometry);
    FORM(BnDcVtbl, FillEllipse, void, ID2D1RenderTarget, FillEllipse, const D2D1_ELLIPSE *, ID2D1Brush *);
    SAME(BnDcVtbl, ID2D1RenderTarget, FillGeometry);
    FORM(BnDcVtbl, DrawBitmap, void, ID2D1RenderTarget, DrawBitmap, ID2D1Bitmap *, const D2D1_RECT_F *, FLOAT, D2D1_BITMAP_INTERPOLATION_MODE, const D2D1_RECT_F *);
    SAME(BnDcVtbl, ID2D1RenderTarget, DrawGlyphRun);
    FORM(BnDcVtbl, SetTransform, void, ID2D1RenderTarget, SetTransform, const D2D1_MATRIX_3X2_F *);
    SAME(BnDcVtbl, ID2D1RenderTarget, SetAntialiasMode);
    SAME(BnDcVtbl, ID2D1RenderTarget, SetTextAntialiasMode);
    SAME(BnDcVtbl, ID2D1RenderTarget, Flush);
    FORM(BnDcVtbl, PushAxisAlignedClip, void, ID2D1RenderTarget, PushAxisAlignedClip, const D2D1_RECT_F *, D2D1_ANTIALIAS_MODE);
    SAME(BnDcVtbl, ID2D1RenderTarget, PopAxisAlignedClip);
    FORM(BnDcVtbl, Clear, void, ID2D1RenderTarget, Clear, const D2D1_COLOR_F *);
    SAME(BnDcVtbl, ID2D1RenderTarget, BeginDraw);
    SAME(BnDcVtbl, ID2D1RenderTarget, EndDraw);
    SAME(BnDcVtbl, ID2D1RenderTarget, SetDpi);
    NAMED(BnDcVtbl, GetMaximumBitmapSize, ID2D1RenderTarget, GetMaximumBitmapSize);
    FORM(BnDcVtbl, CreateBitmap1, HRESULT, ID2D1DeviceContext, CreateBitmap, D2D1_SIZE_U, const void *, UINT32, const D2D1_BITMAP_PROPERTIES1 *, ID2D1Bitmap1 **);
    FORM(BnDcVtbl, CreateBitmapFromDxgiSurface, HRESULT, ID2D1DeviceContext, CreateBitmapFromDxgiSurface, IDXGISurface *, const D2D1_BITMAP_PROPERTIES1 *, ID2D1Bitmap1 **);
    SAME(BnDcVtbl, ID2D1DeviceContext, CreateEffect);
    FORM(BnDcVtbl, CreateBitmapBrush1, HRESULT, ID2D1DeviceContext, CreateBitmapBrush, ID2D1Bitmap *, const D2D1_BITMAP_BRUSH_PROPERTIES1 *, const D2D1_BRUSH_PROPERTIES *, ID2D1BitmapBrush1 **);
    SAME(BnDcVtbl, ID2D1DeviceContext, SetTarget);
    FORM(BnDcVtbl, DrawImage, void, ID2D1DeviceContext, DrawImage, ID2D1Image *, const D2D1_POINT_2F *, const D2D1_RECT_F *, D2D1_INTERPOLATION_MODE, D2D1_COMPOSITE_MODE);
    FORM(BnDcVtbl, DrawBitmap1, void, ID2D1DeviceContext, DrawBitmap, ID2D1Bitmap *, const D2D1_RECT_F *, FLOAT, D2D1_INTERPOLATION_MODE, const D2D1_RECT_F *, const D2D1_MATRIX_4X4_F *);

    SAME(BnD2dDeviceVtbl, ID2D1Device, CreateDeviceContext);
    FORM(BnD2dFactoryVtbl, CreateTransformedGeometry, HRESULT, ID2D1Factory, CreateTransformedGeometry, ID2D1Geometry *, const D2D1_MATRIX_3X2_F *, ID2D1TransformedGeometry **);
    SAME(BnD2dFactoryVtbl, ID2D1Factory, CreatePathGeometry);
    FORM(BnD2dFactoryVtbl, CreateStrokeStyle, HRESULT, ID2D1Factory, CreateStrokeStyle, const D2D1_STROKE_STYLE_PROPERTIES *, const FLOAT *, UINT32, ID2D1StrokeStyle **);
    SAME(BnD2dFactoryVtbl, ID2D1Factory1, CreateDevice);

    SAME(BnFaceVtbl, IDWriteFontFace, GetGlyphRunOutline);
    SAME(BnOneFontVtbl, IDWriteFont, GetMetrics);
    SAME(BnOneFontVtbl, IDWriteFont, HasCharacter);
    SAME(BnFamilyVtbl, IDWriteFontFamily, GetFirstMatchingFont);
    SAME(BnFontsVtbl, IDWriteFontCollection, GetFontFamily);
    SAME(BnFontsVtbl, IDWriteFontCollection, FindFamilyName);
    SAME(BnFormatVtbl, IDWriteTextFormat, SetTextAlignment);
    SAME(BnFormatVtbl, IDWriteTextFormat, SetParagraphAlignment);
    SAME(BnFormatVtbl, IDWriteTextFormat, SetWordWrapping);
    SAME(BnFormatVtbl, IDWriteTextFormat, SetReadingDirection);
    SAME(BnFormatVtbl, IDWriteTextFormat, SetLineSpacing);
    SAME(BnLayoutVtbl, IDWriteTextLayout, SetMaxWidth);
    SAME(BnLayoutVtbl, IDWriteTextLayout, SetMaxHeight);
    SAME(BnLayoutVtbl, IDWriteTextLayout, SetFontFamilyName);
    SAME(BnLayoutVtbl, IDWriteTextLayout, SetFontWeight);
    SAME(BnLayoutVtbl, IDWriteTextLayout, SetFontStyle);
    SAME(BnLayoutVtbl, IDWriteTextLayout, SetFontSize);
    SAME(BnLayoutVtbl, IDWriteTextLayout, SetUnderline);
    SAME(BnLayoutVtbl, IDWriteTextLayout, SetStrikethrough);
    SAME(BnLayoutVtbl, IDWriteTextLayout, SetDrawingEffect);
    SAME(BnLayoutVtbl, IDWriteTextLayout, Draw);
    SAME(BnLayoutVtbl, IDWriteTextLayout, GetLineMetrics);
    SAME(BnLayoutVtbl, IDWriteTextLayout, GetMetrics);
    SAME(BnLayoutVtbl, IDWriteTextLayout, GetClusterMetrics);
    SAME(BnLayoutVtbl, IDWriteTextLayout1, SetCharacterSpacing);
    SAME(BnDrawerVtbl, IDWriteTextRenderer, IsPixelSnappingDisabled);
    SAME(BnDrawerVtbl, IDWriteTextRenderer, GetCurrentTransform);
    SAME(BnDrawerVtbl, IDWriteTextRenderer, GetPixelsPerDip);
    SAME(BnDrawerVtbl, IDWriteTextRenderer, DrawGlyphRun);
    SAME(BnDrawerVtbl, IDWriteTextRenderer, DrawUnderline);
    SAME(BnDrawerVtbl, IDWriteTextRenderer, DrawStrikethrough);
    SAME(BnDrawerVtbl, IDWriteTextRenderer, DrawInlineObject);
    SAME(BnColorRunsVtbl, IDWriteColorGlyphRunEnumerator, MoveNext);
    SAME(BnColorRunsVtbl, IDWriteColorGlyphRunEnumerator, GetCurrentRun);
    SAME(BnDwriteVtbl, IDWriteFactory, GetSystemFontCollection);
    SAME(BnDwriteVtbl, IDWriteFactory, CreateTextFormat);
    SAME(BnDwriteVtbl, IDWriteFactory, CreateTextLayout);
    SAME(BnDwriteVtbl, IDWriteFactory2, TranslateColorGlyphRun);

    SAME(BnServicesVtbl, ITextServices, TxSendMessage);
    SAME(BnServicesVtbl, ITextServices, TxDraw);
    SAME(BnServicesVtbl, ITextServices, TxGetVScroll);
    SAME(BnServicesVtbl, ITextServices, OnTxInPlaceActivate);
    SAME(BnServicesVtbl, ITextServices, OnTxInPlaceDeactivate);
    SAME(BnServicesVtbl, ITextServices, OnTxUIActivate);
    SAME(BnServicesVtbl, ITextServices, OnTxUIDeactivate);
    SAME(BnServicesVtbl, ITextServices, TxGetText);
    SAME(BnServicesVtbl, ITextServices, TxSetText);
    SAME(BnServicesVtbl, ITextServices, OnTxPropertyBitsChange);
    // The two methods of ITextServices2 follow, which these headers do not have.
    check("ITextServices, all of it", offsetof(BnServicesVtbl, TxGetNaturalSize2), place(&ITextServices::TxGetCachedSize) + sizeof(void *));

    SAME(BnTextHostVtbl, ITextHost, TxGetDC);
    SAME(BnTextHostVtbl, ITextHost, TxReleaseDC);
    SAME(BnTextHostVtbl, ITextHost, TxShowScrollBar);
    SAME(BnTextHostVtbl, ITextHost, TxInvalidateRect);
    SAME(BnTextHostVtbl, ITextHost, TxCreateCaret);
    SAME(BnTextHostVtbl, ITextHost, TxSetTimer);
    SAME(BnTextHostVtbl, ITextHost, TxScrollWindowEx);
    SAME(BnTextHostVtbl, ITextHost, TxClientToScreen);
    SAME(BnTextHostVtbl, ITextHost, TxActivate);
    SAME(BnTextHostVtbl, ITextHost, TxGetClientRect);
    SAME(BnTextHostVtbl, ITextHost, TxGetCharFormat);
    SAME(BnTextHostVtbl, ITextHost, TxGetParaFormat);
    SAME(BnTextHostVtbl, ITextHost, TxGetSysColor);
    SAME(BnTextHostVtbl, ITextHost, TxGetMaxLength);
    SAME(BnTextHostVtbl, ITextHost, TxGetScrollBars);
    SAME(BnTextHostVtbl, ITextHost, TxGetPropertyBits);
    SAME(BnTextHostVtbl, ITextHost, TxNotify);
    SAME(BnTextHostVtbl, ITextHost, TxImmGetContext);
    SAME(BnTextHostVtbl, ITextHost, TxImmReleaseContext);
    SAME(BnTextHostVtbl, ITextHost, TxGetSelectionBarWidth);

    SIZE(BnBitmapProps, D2D1_BITMAP_PROPERTIES1);
    AT(BnBitmapProps, pixels, D2D1_BITMAP_PROPERTIES1, pixelFormat);
    AT(BnBitmapProps, dpi_x, D2D1_BITMAP_PROPERTIES1, dpiX);
    AT(BnBitmapProps, dpi_y, D2D1_BITMAP_PROPERTIES1, dpiY);
    AT(BnBitmapProps, options, D2D1_BITMAP_PROPERTIES1, bitmapOptions);
    AT(BnBitmapProps, color, D2D1_BITMAP_PROPERTIES1, colorContext);
    SIZE(BnPixels, D2D1_PIXEL_FORMAT);
    AT(BnPixels, format, D2D1_PIXEL_FORMAT, format);
    AT(BnPixels, alpha, D2D1_PIXEL_FORMAT, alphaMode);
    SIZE(BnColorStop, D2D1_GRADIENT_STOP);
    SIZE(BnEllipse, D2D1_ELLIPSE);
    AT(BnColorStop, at, D2D1_GRADIENT_STOP, position);
    AT(BnColorStop, color, D2D1_GRADIENT_STOP, color);
    SIZE(BnLinearProps, D2D1_LINEAR_GRADIENT_BRUSH_PROPERTIES);
    AT(BnLinearProps, from, D2D1_LINEAR_GRADIENT_BRUSH_PROPERTIES, startPoint);
    AT(BnLinearProps, to, D2D1_LINEAR_GRADIENT_BRUSH_PROPERTIES, endPoint);
    SIZE(BnRadialProps, D2D1_RADIAL_GRADIENT_BRUSH_PROPERTIES);
    AT(BnRadialProps, center, D2D1_RADIAL_GRADIENT_BRUSH_PROPERTIES, center);
    AT(BnRadialProps, offset, D2D1_RADIAL_GRADIENT_BRUSH_PROPERTIES, gradientOriginOffset);
    AT(BnRadialProps, rx, D2D1_RADIAL_GRADIENT_BRUSH_PROPERTIES, radiusX);
    AT(BnRadialProps, ry, D2D1_RADIAL_GRADIENT_BRUSH_PROPERTIES, radiusY);
    SIZE(BnBrushProps, D2D1_BRUSH_PROPERTIES);
    AT(BnBrushProps, opacity, D2D1_BRUSH_PROPERTIES, opacity);
    AT(BnBrushProps, transform, D2D1_BRUSH_PROPERTIES, transform);
    SIZE(BnBitmapBrushProps, D2D1_BITMAP_BRUSH_PROPERTIES1);
    AT(BnBitmapBrushProps, extend_x, D2D1_BITMAP_BRUSH_PROPERTIES1, extendModeX);
    AT(BnBitmapBrushProps, extend_y, D2D1_BITMAP_BRUSH_PROPERTIES1, extendModeY);
    AT(BnBitmapBrushProps, interpolation, D2D1_BITMAP_BRUSH_PROPERTIES1, interpolationMode);
    SIZE(BnBezier, D2D1_BEZIER_SEGMENT);
    AT(BnBezier, c1, D2D1_BEZIER_SEGMENT, point1);
    AT(BnBezier, c2, D2D1_BEZIER_SEGMENT, point2);
    AT(BnBezier, to, D2D1_BEZIER_SEGMENT, point3);
    SIZE(BnArc, D2D1_ARC_SEGMENT);
    AT(BnArc, to, D2D1_ARC_SEGMENT, point);
    AT(BnArc, rx, D2D1_ARC_SEGMENT, size);
    AT(BnArc, angle, D2D1_ARC_SEGMENT, rotationAngle);
    AT(BnArc, sweep, D2D1_ARC_SEGMENT, sweepDirection);
    AT(BnArc, size, D2D1_ARC_SEGMENT, arcSize);
    SIZE(BnStroke, D2D1_STROKE_STYLE_PROPERTIES);
    AT(BnStroke, start_cap, D2D1_STROKE_STYLE_PROPERTIES, startCap);
    AT(BnStroke, end_cap, D2D1_STROKE_STYLE_PROPERTIES, endCap);
    AT(BnStroke, dash_cap, D2D1_STROKE_STYLE_PROPERTIES, dashCap);
    AT(BnStroke, join, D2D1_STROKE_STYLE_PROPERTIES, lineJoin);
    AT(BnStroke, miter, D2D1_STROKE_STYLE_PROPERTIES, miterLimit);
    AT(BnStroke, dash, D2D1_STROKE_STYLE_PROPERTIES, dashStyle);
    AT(BnStroke, offset, D2D1_STROKE_STYLE_PROPERTIES, dashOffset);
    SIZE(BnMapped, D2D1_MAPPED_RECT);
    AT(BnMapped, pitch, D2D1_MAPPED_RECT, pitch);
    AT(BnMapped, bits, D2D1_MAPPED_RECT, bits);
    SIZE(BnRange, DWRITE_TEXT_RANGE);
    AT(BnRange, from, DWRITE_TEXT_RANGE, startPosition);
    AT(BnRange, len, DWRITE_TEXT_RANGE, length);
    SIZE(BnFontMetrics, DWRITE_FONT_METRICS);
    AT(BnFontMetrics, units, DWRITE_FONT_METRICS, designUnitsPerEm);
    AT(BnFontMetrics, ascent, DWRITE_FONT_METRICS, ascent);
    AT(BnFontMetrics, descent, DWRITE_FONT_METRICS, descent);
    AT(BnFontMetrics, gap, DWRITE_FONT_METRICS, lineGap);
    AT(BnFontMetrics, cap_height, DWRITE_FONT_METRICS, capHeight);
    AT(BnFontMetrics, x_height, DWRITE_FONT_METRICS, xHeight);
    AT(BnFontMetrics, underline_at, DWRITE_FONT_METRICS, underlinePosition);
    AT(BnFontMetrics, underline, DWRITE_FONT_METRICS, underlineThickness);
    AT(BnFontMetrics, strike_at, DWRITE_FONT_METRICS, strikethroughPosition);
    AT(BnFontMetrics, strike, DWRITE_FONT_METRICS, strikethroughThickness);
    SIZE(BnTextLine, DWRITE_LINE_METRICS);
    AT(BnTextLine, len, DWRITE_LINE_METRICS, length);
    AT(BnTextLine, trailing, DWRITE_LINE_METRICS, trailingWhitespaceLength);
    AT(BnTextLine, newline, DWRITE_LINE_METRICS, newlineLength);
    AT(BnTextLine, height, DWRITE_LINE_METRICS, height);
    AT(BnTextLine, baseline, DWRITE_LINE_METRICS, baseline);
    AT(BnTextLine, trimmed, DWRITE_LINE_METRICS, isTrimmed);
    SIZE(BnTextSize, DWRITE_TEXT_METRICS);
    AT(BnTextSize, left, DWRITE_TEXT_METRICS, left);
    AT(BnTextSize, top, DWRITE_TEXT_METRICS, top);
    AT(BnTextSize, width, DWRITE_TEXT_METRICS, width);
    AT(BnTextSize, width_all, DWRITE_TEXT_METRICS, widthIncludingTrailingWhitespace);
    AT(BnTextSize, height, DWRITE_TEXT_METRICS, height);
    AT(BnTextSize, max_w, DWRITE_TEXT_METRICS, layoutWidth);
    AT(BnTextSize, max_h, DWRITE_TEXT_METRICS, layoutHeight);
    AT(BnTextSize, levels, DWRITE_TEXT_METRICS, maxBidiReorderingDepth);
    AT(BnTextSize, lines, DWRITE_TEXT_METRICS, lineCount);
    SIZE(BnCluster, DWRITE_CLUSTER_METRICS);
    AT(BnCluster, width, DWRITE_CLUSTER_METRICS, width);
    AT(BnCluster, len, DWRITE_CLUSTER_METRICS, length);
    SIZE(BnGlyphs, DWRITE_GLYPH_RUN);
    AT(BnGlyphs, face, DWRITE_GLYPH_RUN, fontFace);
    AT(BnGlyphs, size, DWRITE_GLYPH_RUN, fontEmSize);
    AT(BnGlyphs, n, DWRITE_GLYPH_RUN, glyphCount);
    AT(BnGlyphs, glyphs, DWRITE_GLYPH_RUN, glyphIndices);
    AT(BnGlyphs, advances, DWRITE_GLYPH_RUN, glyphAdvances);
    AT(BnGlyphs, offsets, DWRITE_GLYPH_RUN, glyphOffsets);
    AT(BnGlyphs, sideways, DWRITE_GLYPH_RUN, isSideways);
    AT(BnGlyphs, level, DWRITE_GLYPH_RUN, bidiLevel);
    SIZE(BnGlyphText, DWRITE_GLYPH_RUN_DESCRIPTION);
    AT(BnGlyphText, locale, DWRITE_GLYPH_RUN_DESCRIPTION, localeName);
    AT(BnGlyphText, text, DWRITE_GLYPH_RUN_DESCRIPTION, string);
    AT(BnGlyphText, len, DWRITE_GLYPH_RUN_DESCRIPTION, stringLength);
    AT(BnGlyphText, clusters, DWRITE_GLYPH_RUN_DESCRIPTION, clusterMap);
    AT(BnGlyphText, at, DWRITE_GLYPH_RUN_DESCRIPTION, textPosition);
    SIZE(BnUnderline, DWRITE_UNDERLINE);
    AT(BnUnderline, width, DWRITE_UNDERLINE, width);
    AT(BnUnderline, thickness, DWRITE_UNDERLINE, thickness);
    AT(BnUnderline, offset, DWRITE_UNDERLINE, offset);
    AT(BnUnderline, run_height, DWRITE_UNDERLINE, runHeight);
    AT(BnUnderline, reading, DWRITE_UNDERLINE, readingDirection);
    AT(BnUnderline, flow, DWRITE_UNDERLINE, flowDirection);
    AT(BnUnderline, locale, DWRITE_UNDERLINE, localeName);
    AT(BnUnderline, measuring, DWRITE_UNDERLINE, measuringMode);
    SIZE(BnStrike, DWRITE_STRIKETHROUGH);
    AT(BnStrike, width, DWRITE_STRIKETHROUGH, width);
    AT(BnStrike, thickness, DWRITE_STRIKETHROUGH, thickness);
    AT(BnStrike, offset, DWRITE_STRIKETHROUGH, offset);
    AT(BnStrike, reading, DWRITE_STRIKETHROUGH, readingDirection);
    AT(BnStrike, flow, DWRITE_STRIKETHROUGH, flowDirection);
    AT(BnStrike, locale, DWRITE_STRIKETHROUGH, localeName);
    AT(BnStrike, measuring, DWRITE_STRIKETHROUGH, measuringMode);
    SIZE(BnColorRun, DWRITE_COLOR_GLYPH_RUN);
    AT(BnColorRun, run, DWRITE_COLOR_GLYPH_RUN, glyphRun);
    AT(BnColorRun, text, DWRITE_COLOR_GLYPH_RUN, glyphRunDescription);
    AT(BnColorRun, x, DWRITE_COLOR_GLYPH_RUN, baselineOriginX);
    AT(BnColorRun, y, DWRITE_COLOR_GLYPH_RUN, baselineOriginY);
    AT(BnColorRun, color, DWRITE_COLOR_GLYPH_RUN, runColor);
    AT(BnColorRun, palette, DWRITE_COLOR_GLYPH_RUN, paletteIndex);
    printf("%d of %d places and sizes in win32_com.h are right\n", right, right + wrong);
    return wrong != 0;
}
