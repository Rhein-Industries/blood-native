package blood.host;

import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.DashPathEffect;
import android.graphics.LinearGradient;
import android.graphics.Matrix;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.PorterDuff;
import android.graphics.PorterDuffXfermode;
import android.graphics.RadialGradient;
import android.graphics.Rect;
import android.graphics.RectF;
import android.graphics.Shader;
import android.graphics.SweepGradient;
import android.text.TextPaint;
import java.util.ArrayDeque;

/**
 * Replays a drawing. Its operations are listed in {@code native/wire.blood} and behave like those
 * of a canvas on the web: a path belongs to the whole drawing, not to the transform at the time it
 * is filled, and stays until the next one begins.
 */
final class Drawing {
    private static final class State {
        Shader fillShader, strokeShader;
        int fill, stroke;
        float alpha = 1;
        int alignX, baseY, blend;
        TextStyle font = TextStyle.plain();
        float shadowX, shadowY, shadowBlur;
        int shadow;
        float width = 1, miter = 10, dashOffset;
        float[] dash;
        Paint.Cap cap = Paint.Cap.BUTT;
        Paint.Join join = Paint.Join.MITER;
        /** From here to the space of the whole drawing. */
        Matrix matrix = new Matrix();

        State copy() {
            State s = new State();
            s.fillShader = fillShader;
            s.strokeShader = strokeShader;
            s.fill = fill;
            s.stroke = stroke;
            s.alpha = alpha;
            s.alignX = alignX;
            s.baseY = baseY;
            s.blend = blend;
            s.font = font;
            s.shadowX = shadowX;
            s.shadowY = shadowY;
            s.shadowBlur = shadowBlur;
            s.shadow = shadow;
            s.width = width;
            s.miter = miter;
            s.dashOffset = dashOffset;
            s.dash = dash;
            s.cap = cap;
            s.join = join;
            s.matrix = new Matrix(matrix);
            return s;
        }
    }

    private static final int SOURCE_OVER = 0, SOURCE_IN = 1, SOURCE_OUT = 2, DEST_IN = 5, DEST_ATOP = 7, COPY = 9;

    private final Canvas canvas;
    private final Units units;
    /** Draws again once an image has been read. */
    private final Runnable ready;
    private final Paint paint = new Paint();
    private final ArrayDeque<State> saved = new ArrayDeque<>();
    private State now = new State();
    /** In the space of the current transform, along with its last point and the start of its last part. */
    private Path path = new Path();
    private final float[] at = new float[4];
    private boolean begun;

    private Drawing(Canvas canvas, Units units, Runnable ready) {
        this.canvas = canvas;
        this.units = units;
        this.ready = ready;
        now.fill = now.stroke = units.ink;
    }

    /**
     * Draws on a canvas whose units are points, with the drawing's corner at its origin.
     *
     * @param layered what {@link #layered} said of the drawing
     */
    static void replay(byte[] content, boolean layered, Canvas canvas, float width, float height, Units units, Runnable ready) {
        int count = layered ? canvas.saveLayer(0, 0, width, height, null) : canvas.save();
        new Drawing(canvas, units, ready).run(new Wire(content));
        canvas.restoreToCount(count);
    }

    /**
     * Whether the drawing takes something away again or mixes colors, which must not reach what is
     * below it. Such a drawing needs a layer of its own. Throws if the drawing cannot be read, so
     * that {@link #replay} need not.
     */
    static boolean layered(byte[] content) {
        Wire in = new Wire(content);
        boolean takes = false;
        for (int n = in.u32(); n > 0; n--) {
            int op = in.u8();
            switch (op) {
                case 13: in.floats(4); takes = true; break;
                case 22: takes |= in.u8() != 0; break;
                case 14: case 15: {
                    int kind = in.u8();
                    in.floats(kind == 1 ? 4 : kind == 2 ? 6 : kind == 3 ? 3 : 1);
                    if (kind != 0) in.stops();
                    break;
                }
                case 20: in.f32(); in.floats(in.u16()); break;
                case 24: TextStyle.read(in); break;
                case 26: in.floats(3); in.u8(); in.str(); break;
                case 27: in.floats(8); in.str(); break;
                default: {
                    int more = op < LENGTHS.length ? LENGTHS[op] : -1;
                    if (more < 0) throw new IllegalArgumentException("a drawing with the unknown operation " + op);
                    in.skip(more);
                }
            }
        }
        return takes;
    }

    /** Bytes that follow the operations of a fixed size, or -1. */
    private static final int[] LENGTHS = new int[50];
    static {
        java.util.Arrays.fill(LENGTHS, -1);
        int[][] all = {{1, 0}, {2, 0}, {7, 0}, {9, 0}, {49, 0}, {3, 8}, {4, 8}, {5, 4}, {6, 24}, {8, 1}, {10, 1}, {11, 16}, {12, 16}, {16, 4}, {17, 1}, {18, 1}, {19, 4}, {21, 4}, {23, 16}, {25, 2},
                {40, 8}, {41, 8}, {42, 16}, {43, 24}, {44, 21}, {45, 20}, {46, 29}, {47, 16}, {48, 32}};
        for (int[] l : all) LENGTHS[l[0]] = l[1];
    }

    private void run(Wire in) {
        for (int n = in.u32(); n > 0; n--) {
            int op = in.u8();
            switch (op) {
                case 1: canvas.save(); saved.push(now.copy()); break;
                case 2: restore(); break;
                case 3: { Matrix m = new Matrix(); m.setTranslate(in.f32(), in.f32()); turn(m); break; }
                case 4: { Matrix m = new Matrix(); m.setScale(in.f32(), in.f32()); turn(m); break; }
                case 5: { Matrix m = new Matrix(); m.setRotate((float) Math.toDegrees(in.f32())); turn(m); break; }
                case 6: {
                    float[] v = in.floats(6);
                    Matrix m = new Matrix();
                    m.setValues(new float[] {v[0], v[2], v[4], v[1], v[3], v[5], 0, 0, 1});
                    turn(m);
                    break;
                }
                case 7: path.rewind(); begun = false; break;
                case 8: fillRule(in.u8()); draw(path, false); break;
                case 9: draw(path, true); break;
                case 10: fillRule(in.u8()); canvas.clipPath(path); break;
                case 11: case 12: case 13: {
                    float[] r = in.floats(4);
                    Path p = new Path();
                    p.addRect(Math.min(r[0], r[0] + r[2]), Math.min(r[1], r[1] + r[3]), Math.max(r[0], r[0] + r[2]), Math.max(r[1], r[1] + r[3]), Path.Direction.CW);
                    if (op == 13) {
                        paint.reset();
                        paint.setXfermode(new PorterDuffXfermode(PorterDuff.Mode.CLEAR));
                        canvas.drawPath(p, paint);
                    } else {
                        draw(p, op == 12);
                    }
                    break;
                }
                case 14: now.fillShader = null; now.fill = ink(in, false); break;
                case 15: now.strokeShader = null; now.stroke = ink(in, true); break;
                case 16: now.width = in.f32(); break;
                case 17: { int c = in.u8(); now.cap = c == 1 ? Paint.Cap.ROUND : c == 2 ? Paint.Cap.SQUARE : Paint.Cap.BUTT; break; }
                case 18: { int j = in.u8(); now.join = j == 1 ? Paint.Join.ROUND : j == 2 ? Paint.Join.BEVEL : Paint.Join.MITER; break; }
                case 19: now.miter = in.f32(); break;
                case 20: now.dashOffset = in.f32(); now.dash = dash(in.floats(in.u16())); break;
                case 21: now.alpha = Math.min(Math.max(in.f32(), 0), 1); break;
                case 22: now.blend = in.u8(); break;
                case 23: now.shadowX = in.f32(); now.shadowY = in.f32(); now.shadowBlur = in.f32(); now.shadow = in.color(); break;
                case 24: now.font = TextStyle.read(in); break;
                case 25: now.alignX = in.u8(); now.baseY = in.u8(); break;
                case 26: text(in); break;
                case 27: image(in); break;
                case 40: move(in.f32(), in.f32()); break;
                case 41: { float x = in.f32(), y = in.f32(); if (begun) line(x, y); else move(x, y); break; }
                case 42: { float[] v = in.floats(4); start(v[0], v[1]); path.quadTo(v[0], v[1], v[2], v[3]); reach(v[2], v[3]); break; }
                case 43: { float[] v = in.floats(6); start(v[0], v[1]); path.cubicTo(v[0], v[1], v[2], v[3], v[4], v[5]); reach(v[4], v[5]); break; }
                case 44: { float[] v = in.floats(5); arc(v[0], v[1], v[2], v[2], 0, v[3], v[4], in.flag()); break; }
                case 45: { float[] v = in.floats(5); corner(v[0], v[1], v[2], v[3], v[4]); break; }
                case 46: { float[] v = in.floats(7); arc(v[0], v[1], v[2], v[3], v[4], v[5], v[6], in.flag()); break; }
                case 47: {
                    float[] r = in.floats(4);
                    move(r[0], r[1]);
                    path.lineTo(r[0] + r[2], r[1]);
                    path.lineTo(r[0] + r[2], r[1] + r[3]);
                    path.lineTo(r[0], r[1] + r[3]);
                    close();
                    break;
                }
                case 48: { float[] r = in.floats(8); rounded(r); break; }
                case 49: close(); break;
                default: throw new IllegalArgumentException("a drawing with the unknown operation " + op);
            }
        }
    }

    // ---- transforms ----

    /** Changes the transform. The path keeps its place, so its numbers change the other way round. */
    private void turn(Matrix m) {
        Matrix back = new Matrix();
        if (!m.invert(back)) return;
        canvas.concat(m);
        now.matrix.preConcat(m);
        carry(back);
    }

    private void restore() {
        if (saved.isEmpty()) return;
        Matrix from = now.matrix;
        canvas.restore();
        now = saved.pop();
        Matrix m = new Matrix();
        now.matrix.invert(m);
        m.preConcat(from);
        carry(m);
    }

    private void carry(Matrix m) {
        if (m.isIdentity()) return;
        path.transform(m);
        m.mapPoints(at);
    }

    // ---- paths ----

    private void reach(float x, float y) {
        at[0] = x;
        at[1] = y;
    }

    private void move(float x, float y) {
        path.moveTo(x, y);
        reach(x, y);
        at[2] = x;
        at[3] = y;
        begun = true;
    }

    private void line(float x, float y) {
        path.lineTo(x, y);
        reach(x, y);
    }

    /** A curve without a line before it starts at its own first point. */
    private void start(float x, float y) {
        if (!begun) move(x, y);
    }

    private void close() {
        if (!begun) return;
        path.close();
        reach(at[2], at[3]);
    }

    private void arc(float x, float y, float rx, float ry, float turn, float from, float to, boolean ccw) {
        if (rx < 0 || ry < 0) return;
        double full = 2 * Math.PI, sweep = to - from;
        if (!ccw) { if (sweep < 0) sweep = sweep % full + full; sweep = Math.min(sweep, full); }
        else { if (sweep > 0) sweep = sweep % full - full; sweep = Math.max(sweep, -full); }
        Matrix m = new Matrix(), back = new Matrix();
        m.setRotate((float) Math.toDegrees(turn), x, y);
        m.invert(back);
        if (turn != 0) carry(back);
        float x0 = (float) (x + rx * Math.cos(from)), y0 = (float) (y + ry * Math.sin(from));
        if (begun) line(x0, y0); else move(x0, y0);
        if (rx > 0 && ry > 0) {
            RectF oval = new RectF(x - rx, y - ry, x + rx, y + ry);
            // In two halves, as Android draws nothing for a whole turn.
            float a = (float) Math.toDegrees(from), half = (float) Math.toDegrees(sweep / 2);
            path.arcTo(oval, a, half, false);
            path.arcTo(oval, a + half, half, false);
        }
        reach((float) (x + rx * Math.cos(from + sweep)), (float) (y + ry * Math.sin(from + sweep)));
        if (turn != 0) carry(m);
    }

    /** A line and an arc that touches the lines to the first given point and from there to the second. */
    private void corner(float x1, float y1, float x2, float y2, float r) {
        start(x1, y1);
        double ax = at[0] - x1, ay = at[1] - y1, bx = x2 - x1, by = y2 - y1;
        double la = Math.hypot(ax, ay), lb = Math.hypot(bx, by), cross = ax * by - ay * bx;
        if (r <= 0 || la == 0 || lb == 0 || Math.abs(cross) < 1e-9 * la * lb) {
            line(x1, y1);
            return;
        }
        double half = Math.acos(Math.min(Math.max((ax * bx + ay * by) / (la * lb), -1), 1)) / 2;
        double t = r / Math.tan(half), k = r / Math.sin(half);
        double mx = ax / la + bx / lb, my = ay / la + by / lb, lm = Math.hypot(mx, my);
        double cx = x1 + mx / lm * k, cy = y1 + my / lm * k;
        double a0 = Math.atan2(y1 + ay / la * t - cy, x1 + ax / la * t - cx), a1 = Math.atan2(y1 + by / lb * t - cy, x1 + bx / lb * t - cx);
        arc((float) cx, (float) cy, r, r, 0, (float) a0, (float) a1, cross > 0);
    }

    private void rounded(float[] r) {
        float most = Math.min(Math.abs(r[2]), Math.abs(r[3])) / 2;
        float[] c = new float[8];
        for (int i = 0; i < 4; i++) c[2 * i] = c[2 * i + 1] = Math.min(Math.max(r[4 + i], 0), most);
        path.addRoundRect(new RectF(Math.min(r[0], r[0] + r[2]), Math.min(r[1], r[1] + r[3]), Math.max(r[0], r[0] + r[2]), Math.max(r[1], r[1] + r[3])), c, Path.Direction.CW);
        // What follows starts at the corner of the box.
        move(r[0], r[1]);
    }

    // ---- painting ----

    private void fillRule(int rule) {
        path.setFillType(rule != 0 ? Path.FillType.EVEN_ODD : Path.FillType.WINDING);
    }

    private static float[] dash(float[] d) {
        float sum = 0;
        for (int i = 0; i < d.length; i++) {
            d[i] = Math.max(d[i], 0);
            sum += d[i];
        }
        if (sum <= 0) return null;
        if (d.length % 2 == 0) return d;
        // An odd list counts twice, as lines and gaps change places the second time.
        float[] twice = new float[d.length * 2];
        for (int i = 0; i < twice.length; i++) twice[i] = d[i % d.length];
        return twice;
    }

    /** Reads what to paint with: a color, which it returns, or a gradient. */
    private int ink(Wire in, boolean stroke) {
        int kind = in.u8();
        if (kind == 0) return in.color();
        float[] v = in.floats(kind == 1 ? 4 : kind == 2 ? 6 : 3);
        Wire.Stops s = in.stops().tidy();
        Shader shader;
        if (kind == 1) {
            shader = new LinearGradient(v[0], v[1], v[2], v[3], s.colors, s.at, Shader.TileMode.CLAMP);
        } else if (kind == 2) {
            shader = between(v, s);
        } else {
            shader = new SweepGradient(v[1], v[2], s.colors, s.at);
            Matrix m = new Matrix();
            m.setRotate((float) Math.toDegrees(v[0]), v[1], v[2]);
            shader.setLocalMatrix(m);
        }
        if (stroke) now.strokeShader = shader; else now.fillShader = shader;
        return 0xff000000;
    }

    /** Colors from one circle to another. */
    private static Shader between(float[] v, Wire.Stops s) {
        float r0 = Math.max(v[2], 0), r1 = Math.max(v[5], 0);
        if (Newer.has(31)) return Newer.between(v[0], v[1], r0, v[3], v[4], Math.max(r1, 1e-3f), s.colors, s.at);
        // Older versions only have circles around one center that start as a point.
        boolean out = r1 >= r0;
        float large = Math.max(Math.max(r0, r1), 1e-3f), small = Math.min(r0, r1) / large;
        int n = s.at.length;
        int[] colors = new int[n];
        float[] at = new float[n];
        for (int i = 0; i < n; i++) {
            int from = out ? i : n - 1 - i;
            colors[i] = s.colors[from];
            at[i] = small + (1 - small) * (out ? s.at[from] : 1 - s.at[from]);
        }
        return new RadialGradient(out ? v[3] : v[0], out ? v[4] : v[1], large, colors, at, Shader.TileMode.CLAMP);
    }

    private static int fade(int color, float by) {
        return (Math.round((color >>> 24) * by) << 24) | (color & 0xffffff);
    }

    /** Sets the paint up for a shape or a text, apart from the way it mixes with what is there. */
    private void prepare(Paint p, boolean stroke) {
        Shader shader = stroke ? now.strokeShader : now.fillShader;
        p.setStyle(stroke ? Paint.Style.STROKE : Paint.Style.FILL);
        p.setShader(shader);
        p.setColor(fade(shader != null ? 0xff000000 : stroke ? now.stroke : now.fill, now.alpha));
        if (stroke) {
            p.setStrokeWidth(now.width);
            p.setStrokeCap(now.cap);
            p.setStrokeJoin(now.join);
            p.setStrokeMiter(now.miter);
            if (now.dash != null) p.setPathEffect(new DashPathEffect(now.dash, now.dashOffset));
        }
        if (now.shadow >>> 24 != 0) shadow(p);
    }

    /**
     * Android moves a shadow layer's offset with the canvas, and a drawing's own transform leaves it
     * where it is, as on the web. So it goes the other way round first.
     */
    private void shadow(Paint p) {
        float[] by = {now.shadowX, now.shadowY};
        Matrix back = new Matrix();
        if (now.matrix.invert(back)) back.mapVectors(by);
        p.setShadowLayer(Math.max((now.shadowBlur / 2 - 0.5f) / LookPainter.SIGMA, 0.01f), by[0], by[1], fade(now.shadow, now.alpha));
    }

    /**
     * Runs what draws with the paint that mixes as asked. Some ways of mixing change the whole
     * drawing and not only where the shape is, so for these the shape is drawn on its own first.
     */
    private void mixed(Paint p, Runnable draw) {
        boolean whole = now.blend == SOURCE_IN || now.blend == SOURCE_OUT || now.blend == DEST_IN || now.blend == DEST_ATOP || now.blend == COPY;
        if (!whole) {
            mix(p, now.blend);
            draw.run();
            return;
        }
        Paint layer = new Paint();
        mix(layer, now.blend);
        canvas.saveLayer(null, layer);
        draw.run();
        canvas.restore();
    }

    private static void mix(Paint p, int blend) {
        if (blend == SOURCE_OVER) return;
        if (Newer.has(29)) Newer.blend(p, blend); else p.setXfermode(new PorterDuffXfermode(old(blend)));
    }

    /** Android 9 lacks the ten last ways but one, for which it draws over what is there. */
    private static PorterDuff.Mode old(int blend) {
        PorterDuff.Mode[] modes = {PorterDuff.Mode.SRC_OVER, PorterDuff.Mode.SRC_IN, PorterDuff.Mode.SRC_OUT, PorterDuff.Mode.SRC_ATOP, PorterDuff.Mode.DST_OVER,
                PorterDuff.Mode.DST_IN, PorterDuff.Mode.DST_OUT, PorterDuff.Mode.DST_ATOP, PorterDuff.Mode.ADD, PorterDuff.Mode.SRC, PorterDuff.Mode.XOR,
                PorterDuff.Mode.MULTIPLY, PorterDuff.Mode.SCREEN, PorterDuff.Mode.OVERLAY, PorterDuff.Mode.DARKEN, PorterDuff.Mode.LIGHTEN};
        return blend < modes.length ? modes[blend] : PorterDuff.Mode.SRC_OVER;
    }

    private void draw(Path p, boolean stroke) {
        paint.reset();
        paint.setFlags(Paint.ANTI_ALIAS_FLAG | Paint.DITHER_FLAG);
        prepare(paint, stroke);
        mixed(paint, () -> canvas.drawPath(p, paint));
    }

    private void text(Wire in) {
        float x = in.f32(), y = in.f32(), most = in.f32();
        boolean stroke = in.flag();
        String s = now.font.spell(in.str().replace('\n', ' '));
        TextPaint p = new TextPaint(Paint.ANTI_ALIAS_FLAG | Paint.SUBPIXEL_TEXT_FLAG | Paint.LINEAR_TEXT_FLAG);
        p.setTypeface(units.font(now.font.family, now.font.weight, now.font.italic));
        p.setTextSize(now.font.size);
        p.setLetterSpacing(now.font.spacing / now.font.size);
        p.setUnderlineText(now.font.underline);
        p.setStrikeThruText(now.font.strike);
        prepare(p, stroke);
        float width = p.measureText(s), squeeze = most > 0 && width > most ? most / width : 1;
        Paint.FontMetrics f = p.getFontMetrics();
        float down = now.baseY == 1 ? -f.ascent : now.baseY == 2 ? -(f.ascent + f.descent) / 2 : now.baseY == 3 ? -f.descent : 0;
        canvas.save();
        canvas.translate(x - (now.alignX == 1 ? width * squeeze / 2 : now.alignX == 2 ? width * squeeze : 0), y + down);
        canvas.scale(squeeze, 1);
        mixed(p, () -> canvas.drawText(s, 0, 0, p));
        canvas.restore();
    }

    private void image(Wire in) {
        float[] v = in.floats(8);
        String uri = in.str();
        Bitmap b = Pictures.known(units.context, uri, ready);
        if (b == null) return;
        // A very large image is kept at a part of its size.
        float k = (float) b.getWidth() / Math.max(1, Pictures.size(units.context, uri).getWidth());
        Rect from = v[2] > 0 && v[3] > 0 ? new Rect(Math.round(v[0] * k), Math.round(v[1] * k), Math.round((v[0] + v[2]) * k), Math.round((v[1] + v[3]) * k)) : null;
        Paint p = new Paint(Paint.FILTER_BITMAP_FLAG | Paint.ANTI_ALIAS_FLAG);
        p.setAlpha(Math.round(now.alpha * 255));
        mixed(p, () -> canvas.drawBitmap(b, from, new RectF(v[4], v[5], v[4] + v[6], v[5] + v[7]), p));
    }
}
