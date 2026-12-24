package blood.host;

import android.graphics.BlurMaskFilter;
import android.graphics.Canvas;
import android.graphics.DashPathEffect;
import android.graphics.LinearGradient;
import android.graphics.Matrix;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.RadialGradient;
import android.graphics.RectF;
import android.graphics.Shader;
import android.graphics.SweepGradient;

/** Draws a {@link Look} as CSS would: shadows, background, border and outline of a box. */
final class LookPainter {
    /** Android turns a radius into a deviation by this factor, and adds a half. */
    static final float SIGMA = 0.57735f;

    private final Units units;
    private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Path path = new Path();

    LookPainter(Units units) {
        this.units = units;
    }

    // ---- shapes, in pixels ----

    /** The corners of a box, one of the size {@code w} by {@code h}: too large ones are all scaled down alike. */
    private float[] corners(Look l, float w, float h) {
        float[] r = new float[4];
        for (int i = 0; i < 4; i++) r[i] = Math.max(0, units.px(l.radius[i]));
        float k = 1;
        float[] sums = {r[0] + r[1], r[2] + r[3], r[0] + r[3], r[1] + r[2]};
        for (int i = 0; i < 4; i++) if (sums[i] > 0) k = Math.min(k, (i < 2 ? w : h) / sums[i]);
        for (int i = 0; i < 4; i++) r[i] *= Math.max(0, k);
        return r;
    }

    /**
     * Adds the box moved outwards by {@code top}, {@code right} and so on, or inwards if they are
     * negative. Corners follow, but square ones stay square.
     */
    private void add(Path to, float[] r, float w, float h, float top, float right, float bottom, float left) {
        RectF box = new RectF(-left, -top, w + right, h + bottom);
        if (box.right < box.left || box.bottom < box.top) return;
        float[] c = {
            grow(r[0], left), grow(r[0], top), grow(r[1], right), grow(r[1], top),
            grow(r[2], right), grow(r[2], bottom), grow(r[3], left), grow(r[3], bottom)};
        to.addRoundRect(box, c, Path.Direction.CW);
    }

    private static float grow(float radius, float by) {
        return radius > 0 ? Math.max(0, radius + by) : 0;
    }

    /** The outline of the box, or what is inside its border. */
    Path shape(Look l, float w, float h, boolean inside) {
        Path p = new Path();
        float[] b = inside ? borderPx(l) : new float[4];
        add(p, corners(l, w, h), w, h, -b[0], -b[1], -b[2], -b[3]);
        return p;
    }

    /** Border widths on whole pixels, so that lines are sharp. A thin line does not vanish. */
    private float[] borderPx(Look l) {
        float[] b = new float[4];
        if (l.borderStyle == Look.NONE) return b;
        for (int i = 0; i < 4; i++) b[i] = whole(l.border[i]);
        return b;
    }

    private float whole(float points) {
        return points > 0 ? Math.max(1, (float) Math.floor(units.px(points) + 0.01f)) : 0;
    }

    // ---- drawing ----

    /** Everything below the content of a box {@code w} by {@code h} pixels large. */
    void under(Canvas canvas, Look l, float w, float h) {
        if (l.shadows.isEmpty() && l.bg == 0 && l.gradients.isEmpty() && l.borderStyle == Look.NONE) return;
        float[] r = corners(l, w, h);
        boolean square = r[0] == 0 && r[1] == 0 && r[2] == 0 && r[3] == 0;
        Path shape = new Path();
        add(shape, r, w, h, 0, 0, 0, 0);

        for (int i = l.shadows.size() - 1; i >= 0; i--) if (!l.shadows.get(i).inset) outer(canvas, l.shadows.get(i), shape, r, w, h);

        if (l.bg >>> 24 != 0) {
            fresh(l.bg);
            if (square) canvas.drawRect(0, 0, w, h, paint); else canvas.drawPath(shape, paint);
        }
        for (int i = l.gradients.size() - 1; i >= 0; i--) {
            fresh(0xff000000);
            paint.setShader(shader(l.gradients.get(i), w, h));
            if (square) canvas.drawRect(0, 0, w, h, paint); else canvas.drawPath(shape, paint);
        }

        for (int i = l.shadows.size() - 1; i >= 0; i--) if (l.shadows.get(i).inset) inner(canvas, l.shadows.get(i), shape, r, w, h);
        border(canvas, l, r, w, h);
    }

    private void fresh(int color) {
        paint.reset();
        paint.setFlags(Paint.ANTI_ALIAS_FLAG | Paint.DITHER_FLAG);
        paint.setColor(color);
    }

    /** Blurs with a deviation of half the given radius, as CSS does. */
    static void soften(Paint paint, float blurPx) {
        float radius = (blurPx / 2 - 0.5f) / SIGMA;
        if (radius > 0) paint.setMaskFilter(new BlurMaskFilter(radius, BlurMaskFilter.Blur.NORMAL));
    }

    private void outer(Canvas canvas, Look.Shadow s, Path shape, float[] r, float w, float h) {
        if (s.color >>> 24 == 0) return;
        float grow = units.px(s.spread);
        fresh(s.color);
        soften(paint, units.px(s.blur));
        path.rewind();
        add(path, r, w, h, grow, grow, grow, grow);
        path.offset(units.px(s.x), units.px(s.y));
        canvas.save();
        // A shadow never shows through its own box.
        canvas.clipOutPath(shape);
        canvas.drawPath(path, paint);
        canvas.restore();
    }

    private void inner(Canvas canvas, Look.Shadow s, Path shape, float[] r, float w, float h) {
        if (s.color >>> 24 == 0) return;
        float in = -units.px(s.spread), far = units.px(s.blur) * 2 + Math.abs(units.px(s.x)) + Math.abs(units.px(s.y)) + w + h;
        fresh(s.color);
        soften(paint, units.px(s.blur));
        path.rewind();
        path.setFillType(Path.FillType.EVEN_ODD);
        add(path, r, w, h, in, in, in, in);
        path.offset(units.px(s.x), units.px(s.y));
        path.addRect(-far, -far, w + far, h + far, Path.Direction.CW);
        canvas.save();
        canvas.clipPath(shape);
        canvas.drawPath(path, paint);
        canvas.restore();
        path.setFillType(Path.FillType.WINDING);
    }

    private void border(Canvas canvas, Look l, float[] r, float w, float h) {
        float[] b = borderPx(l);
        if (b[0] + b[1] + b[2] + b[3] == 0) return;
        if (l.borderStyle != Look.SOLID) {
            for (int i = 0; i < 4; i++) line(canvas, i, b[i], l.borderColor[i], l.borderStyle == Look.DASHED, r, w, h);
            return;
        }
        Path ring = new Path();
        ring.setFillType(Path.FillType.EVEN_ODD);
        add(ring, r, w, h, 0, 0, 0, 0);
        add(ring, r, w, h, -b[0], -b[1], -b[2], -b[3]);
        int[] c = l.borderColor;
        if (same(c, b)) {
            for (int i = 0; i < 4; i++) if (b[i] > 0) fresh(c[i]);
            if (paint.getAlpha() > 0) canvas.drawPath(ring, paint);
            return;
        }
        // Sides of different colors meet on the line from the outer corner to the inner one.
        for (int i = 0; i < 4; i++) {
            if (b[i] <= 0 || c[i] >>> 24 == 0) continue;
            canvas.save();
            canvas.clipPath(side(i, b, w, h));
            fresh(c[i]);
            canvas.drawPath(ring, paint);
            canvas.restore();
        }
    }

    private static boolean same(int[] colors, float[] widths) {
        int first = -1;
        for (int i = 0; i < 4; i++) {
            if (widths[i] <= 0) continue;
            if (first < 0) first = i;
            if (colors[i] != colors[first]) return false;
        }
        return true;
    }

    /** The part of the box that belongs to one side: top, right, bottom or left. */
    private static Path side(int i, float[] b, float w, float h) {
        // Along the slanted lines as far as the middle, where opposite sides meet.
        float k = Float.MAX_VALUE;
        if (b[0] + b[2] > 0) k = Math.min(k, h / (b[0] + b[2]));
        if (b[1] + b[3] > 0) k = Math.min(k, w / (b[1] + b[3]));
        float left = b[3] * k, right = w - b[1] * k, top = b[0] * k, bottom = h - b[2] * k;
        float[][] corners = {{0, 0}, {w, 0}, {w, h}, {0, h}}, inside = {{left, top}, {right, top}, {right, bottom}, {left, bottom}};
        int j = (i + 1) % 4;
        Path p = new Path();
        p.moveTo(corners[i][0], corners[i][1]);
        p.lineTo(corners[j][0], corners[j][1]);
        p.lineTo(inside[j][0], inside[j][1]);
        p.lineTo(inside[i][0], inside[i][1]);
        p.close();
        return p;
    }

    /** One dashed or dotted side, from the middle of one corner to the middle of the next. */
    private void line(Canvas canvas, int i, float t, int color, boolean dashed, float[] r, float w, float h) {
        if (t <= 0 || color >>> 24 == 0) return;
        fresh(color);
        paint.setStyle(Paint.Style.STROKE);
        paint.setStrokeWidth(t);
        paint.setStrokeCap(dashed ? Paint.Cap.BUTT : Paint.Cap.ROUND);
        float o = t / 2;
        float[][] centers = {{r[0], r[0]}, {w - r[1], r[1]}, {w - r[2], h - r[2]}, {r[3], h - r[3]}};
        float[][] square = {{o, o}, {w - o, o}, {w - o, h - o}, {o, h - o}};
        int j = (i + 1) % 4;
        path.rewind();
        if (r[i] > o) path.arcTo(around(centers[i], r[i] - o), 225 + 90 * i, 45, true); else path.moveTo(square[i][0], square[i][1]);
        if (r[j] > o) path.arcTo(around(centers[j], r[j] - o), 270 + 90 * i, 45, false); else path.lineTo(square[j][0], square[j][1]);
        // Whole periods only, so that both ends of a side look alike.
        float period = dashed ? 6 * t : 2 * t, length = new android.graphics.PathMeasure(path, false).getLength();
        float k = length > period ? length / Math.round(length / period) / period : 1;
        paint.setPathEffect(new DashPathEffect(dashed ? new float[] {3 * t * k, 3 * t * k} : new float[] {0.01f, period * k - 0.01f}, 0));
        canvas.drawPath(path, paint);
    }

    private static RectF around(float[] center, float r) {
        return new RectF(center[0] - r, center[1] - r, center[0] + r, center[1] + r);
    }

    /** The line around the box, outside it. */
    void outline(Canvas canvas, Look l, float w, float h) {
        if (l.outlineWidth <= 0 || l.outlineColor >>> 24 == 0 || l.outlineStyle == Look.NONE) return;
        float in = units.px(l.outlineOffset), t = whole(l.outlineWidth), out = in + t;
        float[] r = corners(l, w, h);
        if (l.outlineStyle == Look.SOLID) {
            path.rewind();
            path.setFillType(Path.FillType.EVEN_ODD);
            add(path, r, w, h, out, out, out, out);
            add(path, r, w, h, in, in, in, in);
            fresh(l.outlineColor);
            canvas.drawPath(path, paint);
            path.setFillType(Path.FillType.WINDING);
            return;
        }
        float[] grown = new float[4];
        for (int i = 0; i < 4; i++) grown[i] = grow(r[i], out);
        canvas.save();
        canvas.translate(-out, -out);
        for (int i = 0; i < 4; i++) line(canvas, i, t, l.outlineColor, l.outlineStyle == Look.DASHED, grown, w + 2 * out, h + 2 * out);
        canvas.restore();
    }

    // ---- gradients ----

    private static Shader shader(Look.Gradient g, float w, float h) {
        Wire.Stops s = g.stops.tidy();
        float first = s.at[0], last = s.at[s.at.length - 1];
        boolean repeat = g.repeating && last > first;
        // A repeated line is only as long as its stops reach.
        if (repeat) for (int i = 0; i < s.at.length; i++) s.at[i] = (s.at[i] - first) / (last - first);
        float from = repeat ? first : 0, to = repeat ? last : 1;
        Shader.TileMode tile = repeat ? Shader.TileMode.REPEAT : Shader.TileMode.CLAMP;
        if (g.kind == Look.LINEAR) {
            // The line through the center is long enough for the corners to get the end colors.
            double a = Math.toRadians(g.angle), dx = Math.sin(a), dy = -Math.cos(a);
            double half = (Math.abs(w * dx) + Math.abs(h * dy)) / 2;
            float x0 = (float) (w / 2 - dx * half), y0 = (float) (h / 2 - dy * half), x1 = (float) (w / 2 + dx * half), y1 = (float) (h / 2 + dy * half);
            return new LinearGradient(x0 + (x1 - x0) * from, y0 + (y1 - y0) * from, x0 + (x1 - x0) * to, y0 + (y1 - y0) * to, s.colors, s.at, tile);
        }
        float cx = g.x * w, cy = g.y * h;
        Matrix m = new Matrix();
        if (g.kind == Look.RADIAL) {
            // Reaches the farthest corner: a circle, or an ellipse with the proportions of the farthest sides.
            float rx = Math.max(cx, w - cx), ry = Math.max(cy, h - cy);
            if (g.angle != 0) {
                rx = ry = (float) Math.hypot(rx, ry);
            } else {
                rx *= (float) Math.sqrt(2);
                ry *= (float) Math.sqrt(2);
            }
            if (repeat) {
                // Android repeats from the center on, so the stops are written out as far as needed.
                s = unroll(g.stops.tidy(), 1);
            }
            Shader r = new RadialGradient(0, 0, 1, s.colors, s.at, Shader.TileMode.CLAMP);
            m.setScale(Math.max(rx, 1e-3f), Math.max(ry, 1e-3f));
            m.postTranslate(cx, cy);
            r.setLocalMatrix(m);
            return r;
        }
        if (repeat) s = unroll(g.stops.tidy(), 1);
        Shader c = new SweepGradient(cx, cy, s.colors, s.at);
        // Android starts at the right, CSS at the top.
        m.setRotate(g.angle - 90, cx, cy);
        c.setLocalMatrix(m);
        return c;
    }

    /** The same stops again and again from 0 to {@code end}. */
    static Wire.Stops unroll(Wire.Stops s, float end) {
        int n = s.at.length;
        float first = s.at[0], step = s.at[n - 1] - first;
        // Beyond this many rounds the colors are too narrow to be seen.
        int before = Math.min(64, (int) Math.ceil(first / step)), after = Math.min(256, (int) Math.ceil((end - first) / step));
        Wire.Stops out = new Wire.Stops((before + after) * n);
        int k = 0;
        for (int round = -before; round < after; round++) {
            for (int i = 0; i < n; i++, k++) {
                out.at[k] = s.at[i] + round * step;
                out.colors[k] = s.colors[i];
            }
        }
        // Android wants places from 0 to 1. A stop outside is moved to the edge with the color it has there.
        for (int i = 0; i < k; i++) {
            if (out.at[i] < 0 && i + 1 < k && out.at[i + 1] > 0) out.colors[i] = Ease.color(out.colors[i], out.colors[i + 1], -out.at[i] / (out.at[i + 1] - out.at[i]));
        }
        for (int i = k - 1; i > 0; i--) {
            if (out.at[i] > end && out.at[i - 1] < end) out.colors[i] = Ease.color(out.colors[i - 1], out.colors[i], (end - out.at[i - 1]) / (out.at[i] - out.at[i - 1]));
        }
        for (int i = 0; i < k; i++) out.at[i] = Math.min(Math.max(out.at[i], 0), end);
        return out;
    }
}
