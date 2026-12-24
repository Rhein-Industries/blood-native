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
import android.view.Gravity;
import android.view.View;
import android.widget.TextView;
import java.nio.ByteBuffer;
import java.text.BreakIterator;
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
    /** Where an ellipsis is, as the wire format numbers it; without one the text ends where the room does. */
    private static final TextUtils.TruncateAt[] CUTS = {TextUtils.TruncateAt.END, TextUtils.TruncateAt.START, TextUtils.TruncateAt.MIDDLE, null};

    /** The text of a node with the given content. */
    static TextBlock of(byte[] content, Units units, boolean rtl) {
        ByteBuffer key = ByteBuffer.wrap(content);
        TextBlock t = units.texts.get(key);
        if (t == null || t.rtl != rtl) {
            t = new TextBlock(new Wire(content), units, rtl);
            units.texts.put(key, t);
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
    private final TextUtils.TruncateAt cutsAt;
    final boolean selectable, wrap;
    /** What a screen reader reads, with links as spans. */
    final CharSequence text;
    private final TextPaint paint = new TextPaint(Paint.ANTI_ALIAS_FLAG);
    /** Widths the text was laid out or measured for, latest last. */
    private final List<Sized> sizes = new ArrayList<>();
    private int natural = -1, longest = -1;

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
        // Only a text that has more to it says so. One of several lines only has the ellipsis at its end.
        int where = in.more() ? in.u8() : 0;
        cutsAt = where < CUTS.length && (lines == 1 || where == 3) ? CUTS[where] : TextUtils.TruncateAt.END;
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
        cutsAt = TextUtils.TruncateAt.END;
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

    /** Width, height and baseline in points for a box that is {@code room} points wide. */
    double[] measure(double room) {
        return measure(room, true);
    }

    /** @param given whether the box has that width, or takes what it needs of it and is never too narrow for a word */
    double[] measure(double room, boolean given) {
        int limit = room < ANY ? Math.max(0, (int) Math.ceil(room * units.density - 0.01)) : Integer.MAX_VALUE;
        int own = natural();
        if (!given && wrap && limit < own) limit = Math.min(own, Math.max(limit, longest()));
        Layout l;
        int width;
        if (limit >= own) {
            // Every line fits as it is.
            width = own;
            l = at(own);
        } else {
            l = at(limit);
            width = limit;
            if (wrap) {
                Sized s = tight(l, limit);
                width = s.width;
                if (s.layout != null) l = s.layout;
            }
        }
        double d = units.density;
        return new double[] {width / d, height(l) / d, l.getLineBaseline(0) / d};
    }

    /** The layout to draw what one for {@code limit} pixels shows in a box that is no wider than that. */
    private Sized tight(Layout l, int limit) {
        int width = widest(l), cut = cut(l);
        if (width >= limit) return remember(limit);
        if (cut < 0) return remember(width);
        // In exactly its own width a cut line can lose another character. It can also be less high,
        // as no letter of another font tried to be on it.
        int most = Math.min(limit, width + 16);
        for (; width < most; width++) {
            Layout own = make(width);
            if (cut(own) != cut) continue;
            Sized s = remember(width);
            s.layout = own;
            return s;
        }
        return remember(limit);
    }

    /** Where the ellipsis starts, or -1. */
    private static int cut(Layout l) {
        int line = l.getLineCount() - 1;
        return l.getEllipsisCount(line) == 0 ? -1 : l.getLineStart(line) + l.getEllipsisStart(line);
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

    /** The width of the longest word. */
    private int longest() {
        if (longest < 0) longest = longest(text, paint);
        return longest;
    }

    static int longest(CharSequence text, TextPaint paint) {
        BreakIterator words = BreakIterator.getLineInstance();
        words.setText(text.toString());
        float most = 0;
        for (int from = words.first(), to; (to = words.next()) != BreakIterator.DONE; from = to) {
            int end = to;
            while (end > from && Character.isWhitespace(text.charAt(end - 1))) end--;
            if (end > from) most = Math.max(most, Layout.getDesiredWidth(text, from, end, paint));
        }
        return (int) Math.ceil(most);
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

    /** The lines for a width. An ellipsis comes right after a word, and not after the space behind it. */
    private Layout make(int width) {
        Layout l = make(width, width);
        int line = l.getLineCount() - 1, start = l.getLineStart(line);
        // Arabic letters take another form beside the ellipsis, which Android does not reckon with.
        boolean end = cutsAt == TextUtils.TruncateAt.END;
        for (int tries = 0, room = width; tries < 4 && (end ? cut(l) > start : cut(l) >= 0) && l.getLineMax(line) > width + 1; tries++) {
            room -= (int) Math.ceil(l.getLineMax(line) - width);
            l = make(width, Math.max(room, 0));
        }
        if (!end) return l;
        int cut = cut(l), word = cut;
        while (word > start && (Character.isWhitespace(text.charAt(word - 1)) || Character.isSpaceChar(text.charAt(word - 1)))) word--;
        if (word == cut || word == start) return l;
        // Android cuts by a width, so look for the one that ends there. It is close to that of the word.
        int room = (int) Math.ceil(Layout.getDesiredWidth(text, start, word, paint) + paint.measureText("\u2026"));
        for (int tries = 0; tries < 10; tries++) {
            Layout again = make(width, Math.max(room, 0));
            int at = cut(again);
            if (at == word && again.getLineCount() == line + 1) return again;
            room += at >= 0 && at < word ? 1 : -1;
        }
        return l;
    }

    private Layout make(int width, int room) {
        // Without wrapping, only a single line ends in an ellipsis; others run out of the box.
        boolean cut = cutsAt != null && (wrap ? lines > 0 : lines == 1);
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
        if (cut) b.setMaxLines(Math.max(1, lines)).setEllipsize(cutsAt).setEllipsizedWidth(room);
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
        if (cutsAt == null && !wrap && lines == 1) canvas.clipRect(0, -1e5f, width, 1e5f);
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

    /** An address that the app hears of when the text is pressed, also by a screen reader. */
    static final class Link extends ClickableSpan {
        final String url;

        Link(String url) {
            this.url = url;
        }

        @Override public void onClick(View view) {
            NodeView n = NodeView.of(view);
            if (n == null || n.off()) return;
            n.send(Events.LINK, 0, 0, 0, 0, 0, url);
            n.app.flush();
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
