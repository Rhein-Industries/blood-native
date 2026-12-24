package blood.host;

import android.graphics.Paint;
import android.text.TextPaint;
import java.util.Locale;

/** How a stretch of text is set. */
final class TextStyle {
    /** The size of text that sets none, in points. */
    static final float SIZE = 14;

    /** Clear: the system's color. */
    int color;
    float size;
    int weight;
    boolean italic;
    float lineHeight, spacing;
    boolean underline, strike;
    private int letters;
    int bg;
    String family = "";

    /** The style of text that sets nothing. */
    static TextStyle plain() {
        TextStyle s = new TextStyle();
        s.size = SIZE;
        return s;
    }

    static TextStyle read(Wire in) {
        TextStyle s = new TextStyle();
        s.color = in.color();
        s.size = in.f32();
        s.weight = in.u16();
        s.italic = in.flag();
        s.lineHeight = in.f32();
        s.spacing = in.f32();
        int decoration = in.u8();
        s.underline = (decoration & 1) != 0;
        s.strike = (decoration & 2) != 0;
        s.letters = in.u8();
        s.bg = in.color();
        s.family = in.str();
        if (s.size <= 0) s.size = SIZE;
        return s;
    }

    /** The line height in pixels, 0 for that of the font. */
    float linePx(Units units) {
        return lineHeight > 0 ? lineHeight * units.textPx(size) / size : 0;
    }

    /** Sets the font, which decides how much room the text needs. */
    void applyFont(TextPaint p, Units units) {
        p.setTypeface(Fonts.find(units.context, family, weight, italic));
        p.setTextSize(units.textPx(size));
        p.setLetterSpacing(spacing / size);
        p.setFlags(p.getFlags() | Paint.ANTI_ALIAS_FLAG | Paint.SUBPIXEL_TEXT_FLAG);
    }

    void applyColor(TextPaint p, Units units) {
        p.setColor(color >>> 24 != 0 ? color : units.ink);
        p.bgColor = bg;
        p.setUnderlineText(underline);
        p.setStrikeThruText(strike);
    }

    /** The text in capital or small letters, if the style asks for them. */
    String spell(String text) {
        Locale locale = Locale.getDefault();
        switch (letters) {
            case 1: return text.toUpperCase(locale);
            case 2: return text.toLowerCase(locale);
            case 3: {
                StringBuilder out = new StringBuilder(text.length());
                boolean start = true;
                for (int i = 0; i < text.length(); ) {
                    int c = text.codePointAt(i);
                    out.appendCodePoint(start ? Character.toTitleCase(c) : c);
                    start = !Character.isLetterOrDigit(c) && c != '\'' && c != '\u2019';
                    i += Character.charCount(c);
                }
                return out.toString();
            }
            default: return text;
        }
    }
}
