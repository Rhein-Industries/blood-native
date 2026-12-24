// Ported from nsh crates/nsh-platform-android/java/com/longbridge/nsh/TextLayouts.java (Apache-2.0,
// Copyright 2026 Longbridge), changed.
package blood.host;

import android.graphics.Canvas;
import android.graphics.Paint;
import android.text.Layout;
import android.text.Spannable;
import android.text.SpannableStringBuilder;
import android.text.Spanned;
import android.text.StaticLayout;
import android.text.TextDirectionHeuristics;
import android.text.TextPaint;
import android.text.TextUtils;
import android.text.method.LinkMovementMethod;
import android.text.style.AlignmentSpan;
import android.text.style.ClickableSpan;
import android.text.style.LineHeightSpan;
import android.text.style.MetricAffectingSpan;
import android.util.LruCache;
import android.view.Gravity;
import android.view.View;
import android.widget.TextView;
import java.nio.ByteBuffer;
import java.util.ArrayList;
import java.util.List;

/**
 * The text of a node, laid out. Measuring and drawing ask the same object, and it keeps the layouts
 * it made, so what is drawn has the lines that were measured.
 */
final class TextBlock {
    /** Room as wide as the text wants. */
    private static final double ANY = 1e8;
    private static final int START = 0, CENTER = 1, END = 2, JUSTIFY = 3;

    private static final LruCache<ByteBuffer, TextBlock> recent = new LruCache<>(256);

    /** The text of a node with the given content. */
    static TextBlock of(byte[] content, Units units, boolean rtl) {
        ByteBuffer key = ByteBuffer.wrap(content);
        TextBlock t = recent.get(key);
        if (t == null || t.units != units || t.rtl != rtl) {
            t = new TextBlock(new Wire(content), units, rtl);
            recent.put(key, t);
        }
        return t;
    }

    private static final class Sized {
        final int width;
        Layout layout;

        Sized(int width) {
            this.width = width;
        }
    }

    private final Units units;
    private final boolean rtl;
    private final int align, lines;
    final boolean selectable, wrap;
    /** What a screen reader reads, with links as spans. */
    final CharSequence text;
    private final TextPaint paint = new TextPaint(Paint.ANTI_ALIAS_FLAG);
    /** Widths the text was laid out or measured for, latest last. */
    private final List<Sized> sizes = new ArrayList<>();
    private int natural = -1;

    private TextBlock(Wire in, Units units, boolean rtl) {
        this.units = units;
        this.rtl = rtl;
        align = in.u8();
        lines = in.u32();
        selectable = in.flag();
        wrap = in.flag();
        SpannableStringBuilder all = new SpannableStringBuilder();
        List<Run> runs = new ArrayList<>();
        boolean fixed = false;
        for (int n = in.u32(); n > 0; n--) {
            String s = in.str(), link = in.str();
            TextStyle style = TextStyle.read(in);
            int from = all.length();
            all.append(style.spell(s));
            if (runs.isEmpty()) {
                style.applyFont(paint, units);
                style.applyColor(paint, units);
            }
            runs.add(new Run(style, units, from, all.length()));
            fixed |= style.lineHeight > 0;
            if (all.length() == from) continue;
            all.setSpan(runs.get(runs.size() - 1), from, all.length(), Spanned.SPAN_EXCLUSIVE_EXCLUSIVE);
            if (!link.isEmpty()) all.setSpan(new Link(link), from, all.length(), Spanned.SPAN_EXCLUSIVE_EXCLUSIVE);
        }
        if (runs.isEmpty()) TextStyle.plain().applyFont(paint, units);
        // An empty text is still one line high.
        if (all.length() == 0) all.append("\u200b");
        if (fixed) all.setSpan(new Lines(runs), 0, all.length(), Spanned.SPAN_EXCLUSIVE_EXCLUSIVE);
        if (rtl && align != CENTER) turn(all, align == END ? Layout.Alignment.ALIGN_NORMAL : Layout.Alignment.ALIGN_OPPOSITE);
        paint.density = units.density;
        text = all;
    }

    /**
     * Android starts each paragraph where its own script does. In a window from right to left all
     * of them start at the right, so those that run the other way are turned around.
     */
    private static void turn(Spannable all, Layout.Alignment other) {
        for (int from = 0, to; from < all.length(); from = to) {
            to = TextUtils.indexOf(all, '\n', from) + 1;
            if (to == 0) to = all.length();
            if (TextDirectionHeuristics.FIRSTSTRONG_RTL.isRtl(all, from, to - from)) continue;
            all.setSpan(new AlignmentSpan.Standard(other), from, to, Spanned.SPAN_PARAGRAPH);
        }
    }

    /** One line of plain text, as wide as it is. */
    static TextBlock line(String text, TextStyle style, Units units) {
        return new TextBlock(text, style, units);
    }

    private TextBlock(String plain, TextStyle style, Units units) {
        this.units = units;
        rtl = false;
        align = START;
        lines = 0;
        selectable = false;
        wrap = true;
        SpannableStringBuilder all = new SpannableStringBuilder(plain.isEmpty() ? "\u200b" : plain);
        style.applyFont(paint, units);
        style.applyColor(paint, units);
        List<Run> runs = new ArrayList<>();
        runs.add(new Run(style, units, 0, all.length()));
        if (style.lineHeight > 0) all.setSpan(new Lines(runs), 0, all.length(), Spanned.SPAN_EXCLUSIVE_EXCLUSIVE);
        text = all;
    }

    // ---- sizes ----

    /** Width, height and baseline in points for a width of {@code room} points. */
    double[] measure(double room) {
        int limit = room < ANY ? Math.max(0, (int) Math.ceil(room * units.density - 0.01)) : Integer.MAX_VALUE;
        int own = natural();
        Layout l;
        int width;
        if (limit >= own) {
            // Every line fits as it is.
            width = own;
            l = at(own);
        } else {
            l = at(limit);
            width = wrap ? widest(l) : limit;
            if (width < limit) remember(width);
        }
        double d = units.density;
        return new double[] {width / d, height(l) / d, l.getLineBaseline(0) / d};
    }

    private int height(Layout l) {
        return l.getLineTop(lines > 0 ? Math.min(lines, l.getLineCount()) : l.getLineCount());
    }

    private static int widest(Layout l) {
        float w = 0;
        for (int i = 0; i < l.getLineCount(); i++) w = Math.max(w, l.getLineMax(i));
        return (int) Math.ceil(w);
    }

    /** The width of the longest line if no line is broken. */
    private int natural() {
        if (natural < 0) natural = (int) Math.ceil(Layout.getDesiredWidth(text, paint));
        return natural;
    }

    /**
     * The layout for a box that is {@code width} pixels wide. Boxes are moved to whole pixels after
     * they were measured, so a layout for a pixel more or less is the one that was measured.
     */
    Layout fit(float width) {
        Sized best = null;
        for (Sized s : sizes) {
            if (Math.abs(s.width - width) <= 1.01f && (best == null || Math.abs(s.width - width) <= Math.abs(best.width - width))) best = s;
        }
        if (best == null) return at(Math.max(0, (int) Math.ceil(width - 0.01f)));
        if (best.layout == null) best.layout = make(best.width);
        return best.layout;
    }

    private Layout at(int width) {
        Sized s = remember(width);
        if (s.layout == null) s.layout = make(width);
        return s.layout;
    }

    private Sized remember(int width) {
        for (Sized s : sizes) if (s.width == width) return s;
        if (sizes.size() == 8) sizes.remove(0);
        Sized s = new Sized(width);
        sizes.add(s);
        return s;
    }

    private Layout make(int width) {
        // Without wrapping, only a single line ends in an ellipsis; others run out of the box.
        boolean cut = wrap ? lines > 0 : lines == 1;
        int across = !wrap && !cut ? Math.max(width, natural()) : width;
        Layout.Alignment a = align == CENTER ? Layout.Alignment.ALIGN_CENTER
                : align == END ? Layout.Alignment.ALIGN_OPPOSITE : Layout.Alignment.ALIGN_NORMAL;
        StaticLayout.Builder b = StaticLayout.Builder.obtain(text, 0, text.length(), paint, across)
                .setAlignment(a)
                .setTextDirection(rtl ? TextDirectionHeuristics.FIRSTSTRONG_RTL : TextDirectionHeuristics.FIRSTSTRONG_LTR)
                .setIncludePad(false)
                .setLineSpacing(0, 1)
                .setBreakStrategy(Layout.BREAK_STRATEGY_SIMPLE)
                .setHyphenationFrequency(Layout.HYPHENATION_FREQUENCY_NONE)
                .setUseLineSpacingFromFallbacks(true);
        if (Newer.has(35)) Newer.breakByAdvance(b);
        if (align == JUSTIFY) b.setJustificationMode(Layout.JUSTIFICATION_MODE_INTER_WORD);
        if (cut) b.setMaxLines(Math.max(1, lines)).setEllipsize(TextUtils.TruncateAt.END).setEllipsizedWidth(width);
        return b.build();
    }

    /** The width of the text in pixels, without breaking lines that may be broken. */
    int width() {
        return wrap ? 0 : natural();
    }

    // ---- drawing ----

    void draw(Canvas canvas, float x, float y, float width) {
        Layout l = fit(width);
        canvas.save();
        // The box can be a fraction of a pixel narrower than the layout.
        canvas.translate(x, y);
        if (lines > 0 && l.getLineCount() > lines) canvas.clipRect(-1e5f, -1e5f, 1e5f, l.getLineTop(lines));
        l.draw(canvas);
        canvas.restore();
    }

    /** The link at a place in a box {@code width} pixels wide, or null. */
    Link linkAt(float x, float y, float width) {
        if (!(text instanceof Spanned)) return null;
        Layout l = fit(width);
        if (y < 0 || y >= l.getHeight()) return null;
        int line = l.getLineForVertical((int) y);
        if (x < l.getLineLeft(line) || x > l.getLineRight(line)) return null;
        int at = l.getOffsetForHorizontal(line, x);
        for (Link link : ((Spanned) text).getSpans(at, at, Link.class)) return link;
        return null;
    }

    /** Whether the text has anything to press. */
    boolean hasLinks() {
        return ((Spanned) text).getSpans(0, text.length(), Link.class).length > 0;
    }

    /** Has a view of Android show this text with the same lines. */
    void set(TextView v) {
        v.getPaint().set(paint);
        v.setTextColor(units.ink);
        v.setText(text);
        v.setGravity(Gravity.TOP | (align == CENTER ? Gravity.CENTER_HORIZONTAL : align == END ? Gravity.END : Gravity.START));
        v.setMaxLines(lines > 0 ? lines : wrap ? Integer.MAX_VALUE : 1);
        v.setHorizontallyScrolling(!wrap);
        if (align == JUSTIFY) v.setJustificationMode(Layout.JUSTIFICATION_MODE_INTER_WORD);
        if (hasLinks()) v.setMovementMethod(LinkMovementMethod.getInstance());
    }

    // ---- spans ----

    /** An address that opens when the text is pressed, also by a screen reader. */
    static final class Link extends ClickableSpan {
        final String url;

        Link(String url) {
            this.url = url;
        }

        @Override public void onClick(View view) {
            Actions.openUrl(view.getContext(), url);
        }

        /** The run has its own look. */
        @Override public void updateDrawState(TextPaint p) {}
    }

    private static final class Run extends MetricAffectingSpan {
        final TextStyle style;
        final Units units;
        final int from, to;
        final float linePx;

        Run(TextStyle style, Units units, int from, int to) {
            this.style = style;
            this.units = units;
            this.from = from;
            this.to = to;
            linePx = style.linePx(units);
        }

        @Override public void updateMeasureState(TextPaint p) {
            style.applyFont(p, units);
        }

        @Override public void updateDrawState(TextPaint p) {
            style.applyFont(p, units);
            style.applyColor(p, units);
        }
    }

    /** Makes each line as high as its runs ask for, with what is left over split above and below. */
    private static final class Lines implements LineHeightSpan {
        private final List<Run> runs;

        Lines(List<Run> runs) {
            this.runs = runs;
        }

        @Override public void chooseHeight(CharSequence text, int start, int end, int spanStart, int v, Paint.FontMetricsInt fm) {
            int own = fm.descent - fm.ascent;
            if (own <= 0) return;
            float want = 0;
            boolean all = true;
            for (Run r : runs) {
                if (r.to <= start && !(r.to == r.from && r.from == start) || r.from >= end) continue;
                if (r.linePx > 0) want = Math.max(want, r.linePx); else all = false;
            }
            if (want <= 0) return;
            int high = pixels(want, v);
            if (!all) high = Math.max(high, own);
            int extra = high - own, above = Math.floorDiv(extra, 2);
            fm.ascent -= above;
            fm.descent += extra - above;
            fm.top = fm.ascent;
            fm.bottom = fm.descent;
        }

        /** The height of the line that starts at {@code v}, so that many lines together have no rounding error. */
        static int pixels(float high, int v) {
            int nearest = Math.max(1, Math.round(high));
            if (high < 1) return nearest;
            int line = Math.round(v / high);
            int pixels = Math.round((line + 1) * high) - v;
            return pixels >= Math.floor(high) && pixels <= Math.ceil(high) ? pixels : nearest;
        }
    }
}
