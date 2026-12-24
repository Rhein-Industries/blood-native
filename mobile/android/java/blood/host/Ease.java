package blood.host;

/** The way between two values. */
final class Ease {
    private Ease() {}

    /** Progress of a CSS {@code cubic-bezier} at the time {@code t}, both from 0 to 1. */
    static float at(float[] e, float t) {
        if (t <= 0) return 0;
        if (t >= 1) return 1;
        float lo = 0, hi = 1, u = t;
        for (int i = 0; i < 24; i++) {
            float v = 1 - u, x = 3 * v * v * u * e[0] + 3 * v * u * u * e[2] + u * u * u;
            if (x < t) lo = u; else hi = u;
            u = (lo + hi) / 2;
        }
        float v = 1 - u;
        return 3 * v * v * u * e[1] + 3 * v * u * u * e[3] + u * u * u;
    }

    /** A clear color takes the hue of the other, so fading in does not pass through black. */
    static int color(int a, int b, float t) {
        if (a >>> 24 == 0) a = b & 0xffffff;
        if (b >>> 24 == 0) b = a & 0xffffff;
        int out = 0;
        for (int s = 0; s < 32; s += 8) {
            float x = (a >>> s) & 0xff, y = (b >>> s) & 0xff;
            // Some curves go past their end for a while.
            out |= Math.min(Math.max(Math.round(x + (y - x) * t), 0), 255) << s;
        }
        return out;
    }
}
