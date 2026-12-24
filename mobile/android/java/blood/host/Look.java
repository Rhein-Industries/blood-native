package blood.host;

import java.util.ArrayList;
import java.util.List;

/** How a node looks: everything the platform draws around its content. Lengths are in points. */
final class Look implements Cloneable {
    static final int SOLID = 0, DASHED = 1, DOTTED = 2, NONE = 3;
    static final int LINEAR = 0, RADIAL = 1, CONIC = 2;
    /** What a change of the look or the frame eases. */
    static final int COLORS = 1, OPACITY = 2, TRANSFORM = 4, FRAME = 8, SHADOW = 16;

    static final class Gradient {
        int kind;
        /** Degrees clockwise from the top; for a radial one, 1 makes a circle. */
        float angle;
        /** The center, as parts of the box. */
        float x, y;
        boolean repeating;
        Wire.Stops stops;
    }

    static final class Shadow {
        float x, y, blur, spread;
        int color;
        boolean inset;
    }

    int bg;
    List<Gradient> gradients = new ArrayList<>();
    List<Shadow> shadows = new ArrayList<>();
    /** Top left, top right, bottom right, bottom left. */
    float[] radius = new float[4];
    int borderStyle = SOLID;
    /** Top, right, bottom, left, as are the colors. */
    float[] border = new float[4];
    int[] borderColor = new int[4];
    int outlineStyle = SOLID;
    float outlineWidth, outlineOffset;
    int outlineColor;
    float opacity = 1, blur;
    boolean clip, hidden, inert;
    int cursor;
    /** x, y, scale x, scale y, turn in degrees, skew x and y in degrees, and the origin as parts of the box. */
    float[] transform = {0, 0, 1, 1, 0, 0, 0, 0.5f, 0.5f};
    /** How long a change to this look takes, 0 for at once. */
    float ms, delay;
    int animate;
    float[] easing = {0, 0, 1, 1};

    static Look read(Wire in) {
        Look l = new Look();
        int f = in.u32();
        if ((f & 1) != 0) l.bg = in.color();
        if ((f & 2) != 0) {
            for (int n = in.u16(); n > 0; n--) {
                Gradient g = new Gradient();
                g.kind = in.u8();
                g.angle = in.f32();
                g.x = in.f32();
                g.y = in.f32();
                g.repeating = in.flag();
                g.stops = in.stops();
                if (g.stops.colors.length > 0) l.gradients.add(g);
            }
        }
        if ((f & 4) != 0) l.radius = in.floats(4);
        if ((f & 8) != 0) {
            l.borderStyle = in.u8();
            l.border = in.floats(4);
            for (int i = 0; i < 4; i++) l.borderColor[i] = in.color();
        }
        if ((f & 16) != 0) {
            for (int n = in.u16(); n > 0; n--) {
                Shadow s = new Shadow();
                s.x = in.f32();
                s.y = in.f32();
                s.blur = in.f32();
                s.spread = in.f32();
                s.color = in.color();
                s.inset = in.flag();
                l.shadows.add(s);
            }
        }
        if ((f & 32) != 0) {
            l.outlineStyle = in.u8();
            l.outlineWidth = in.f32();
            l.outlineOffset = in.f32();
            l.outlineColor = in.color();
        }
        if ((f & 64) != 0) l.opacity = Math.min(Math.max(in.f32(), 0), 1);
        l.clip = (f & 128) != 0;
        if ((f & 256) != 0) l.transform = in.floats(9);
        if ((f & 512) != 0) l.blur = in.f32();
        if ((f & 1024) != 0) l.cursor = in.u8();
        l.hidden = (f & 2048) != 0;
        l.inert = (f & 4096) != 0;
        if ((f & 8192) != 0) {
            l.ms = in.f32();
            l.delay = in.f32();
            l.animate = in.u32();
            l.easing = in.floats(4);
        }
        return l;
    }

    /** This look with what it animates moved a part {@code t} of the way from {@code a}. */
    Look between(Look a, float t) {
        Look l;
        try {
            l = (Look) clone();
        } catch (CloneNotSupportedException e) {
            throw new AssertionError(e);
        }
        if ((animate & COLORS) != 0) {
            l.bg = Ease.color(a.bg, bg, t);
            l.borderColor = new int[4];
            for (int i = 0; i < 4; i++) l.borderColor[i] = Ease.color(a.borderColor[i], borderColor[i], t);
            l.outlineColor = Ease.color(a.outlineColor, outlineColor, t);
        }
        if ((animate & OPACITY) != 0) l.opacity = a.opacity + (opacity - a.opacity) * t;
        if ((animate & TRANSFORM) != 0) {
            l.transform = new float[9];
            for (int i = 0; i < 9; i++) l.transform[i] = a.transform[i] + (transform[i] - a.transform[i]) * t;
        }
        if ((animate & SHADOW) != 0 && a.shadows.size() == shadows.size()) {
            l.shadows = new ArrayList<>();
            for (int i = 0; i < shadows.size(); i++) {
                Shadow from = a.shadows.get(i), to = shadows.get(i), s = new Shadow();
                s.x = from.x + (to.x - from.x) * t;
                s.y = from.y + (to.y - from.y) * t;
                s.blur = from.blur + (to.blur - from.blur) * t;
                s.spread = from.spread + (to.spread - from.spread) * t;
                s.color = Ease.color(from.color, to.color, t);
                s.inset = to.inset;
                l.shadows.add(s);
            }
        }
        return l;
    }

    /** Whether it moves, turns or scales the node. */
    boolean transformed() {
        float[] t = transform;
        return t[0] != 0 || t[1] != 0 || t[2] != 1 || t[3] != 1 || t[4] != 0 || skewed();
    }

    /** Whether there is a border to draw. */
    boolean bordered() {
        return borderStyle != NONE && (border[0] > 0 || border[1] > 0 || border[2] > 0 || border[3] > 0);
    }

    boolean skewed() {
        return transform[5] != 0 || transform[6] != 0;
    }

    /** How far shadows and the outline reach outside the box, in points. */
    float reach() {
        float out = outlineWidth > 0 ? Math.max(0, outlineOffset + outlineWidth) : 0;
        for (Shadow s : shadows) {
            // A blur fades out at one and a half times its deviation, which is half the blur.
            if (!s.inset) out = Math.max(out, Math.max(Math.abs(s.x), Math.abs(s.y)) + Math.max(0, s.spread) + s.blur * 1.5f);
        }
        return out + blur * 3;
    }
}
