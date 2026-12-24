package blood.host;

import android.graphics.Bitmap;

/** Blurs a bitmap where Android has no effect for it, before version 12 or when drawing in software. */
final class Blur {
    private Blur() {}

    /** Blurs with about the given deviation in pixels: three times with a box come close to a bell. */
    static void soften(Bitmap b, float sigma) {
        int w = b.getWidth(), h = b.getHeight();
        int radius = Math.round((float) (Math.sqrt(4 * sigma * sigma + 1) - 1) / 2);
        if (radius < 1) return;
        int[] a = new int[w * h], to = new int[w * h];
        b.getPixels(a, 0, w, 0, 0, w, h);
        // Clear pixels have no color that could mix with those around them.
        for (int i = 0; i < a.length; i++) a[i] = premultiplied(a[i]);
        for (int round = 0; round < 3; round++) {
            boxes(a, to, w, h, radius);
            boxes(to, a, h, w, radius);
        }
        for (int i = 0; i < a.length; i++) a[i] = plain(a[i]);
        b.setPixels(a, 0, w, 0, 0, w, h);
    }

    /** Averages along each row, and turns rows into columns, so that a second call does the others. */
    private static void boxes(int[] in, int[] out, int w, int h, int r) {
        int n = 2 * r + 1;
        for (int y = 0; y < h; y++) {
            int row = y * w, sa = 0, sr = 0, sg = 0, sb = 0;
            for (int x = -r; x < w; x++) {
                if (x + r < w) {
                    int c = in[row + x + r];
                    sa += c >>> 24;
                    sr += c >> 16 & 0xff;
                    sg += c >> 8 & 0xff;
                    sb += c & 0xff;
                }
                if (x - r - 1 >= 0) {
                    int c = in[row + x - r - 1];
                    sa -= c >>> 24;
                    sr -= c >> 16 & 0xff;
                    sg -= c >> 8 & 0xff;
                    sb -= c & 0xff;
                }
                if (x >= 0) out[x * h + y] = (sa + r) / n << 24 | (sr + r) / n << 16 | (sg + r) / n << 8 | (sb + r) / n;
            }
        }
    }

    private static int premultiplied(int c) {
        int a = c >>> 24;
        return a << 24 | (c >> 16 & 0xff) * a / 255 << 16 | (c >> 8 & 0xff) * a / 255 << 8 | (c & 0xff) * a / 255;
    }

    private static int plain(int c) {
        int a = c >>> 24;
        if (a == 0) return 0;
        return a << 24 | Math.min((c >> 16 & 0xff) * 255 / a, 255) << 16 | Math.min((c >> 8 & 0xff) * 255 / a, 255) << 8 | Math.min((c & 0xff) * 255 / a, 255);
    }
}
