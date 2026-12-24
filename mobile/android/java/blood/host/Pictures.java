package blood.host;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.ColorFilter;
import android.graphics.ImageDecoder;
import android.graphics.PorterDuff;
import android.graphics.PorterDuffColorFilter;
import android.graphics.RectF;
import android.graphics.drawable.AnimatedImageDrawable;
import android.graphics.drawable.BitmapDrawable;
import android.graphics.drawable.Drawable;
import android.net.Uri;
import android.os.Handler;
import android.os.Looper;
import android.util.Base64;
import android.util.Log;
import android.util.LruCache;
import android.util.Size;
import java.io.File;
import java.io.IOException;
import java.nio.ByteBuffer;
import java.nio.charset.StandardCharsets;
import java.util.Collections;
import java.util.HashMap;
import java.util.HashSet;
import java.util.Map;
import java.util.Set;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.function.Consumer;

/**
 * Images by address: a file path, a {@code data:} URL, or {@code asset:} with the name of a file
 * among the assets of the app. The formats are those of Android's {@link ImageDecoder}, which also
 * turns photos upright.
 */
final class Pictures {
    /** Larger images are read at a part of their size, as no screen shows more. */
    private static final int MOST = 4096;

    /** What an image node shows, and how. */
    static final class Picture {
        static final int CONTAIN = 0, COVER = 1, FILL = 2, NONE = 3, SCALE_DOWN = 4;
        final int fit, tint;
        final float density;
        final String uri;

        Picture(byte[] content) {
            Wire in = new Wire(content);
            fit = in.u8();
            tint = in.color();
            float d = in.f32();
            density = d > 0 ? d : 1;
            uri = in.str();
        }
    }

    private static final Size NOTHING = new Size(0, 0);
    /** By memory, in kilobytes: an eighth of what the app may use. */
    private static final int SHARE = (int) (Runtime.getRuntime().maxMemory() / 8192);
    private static final LruCache<String, Bitmap> bitmaps = new LruCache<String, Bitmap>(SHARE) {
        @Override protected int sizeOf(String uri, Bitmap b) { return b.getByteCount() / 1024 + 1; }
    };
    private static final LruCache<String, Size> sizes = new LruCache<>(512);
    /** Addresses of drawings that led nowhere. */
    private static final LruCache<String, String> missing = new LruCache<>(128);
    /** Drawings that wait for an image, each once. */
    private static final Map<String, Set<Runnable>> waiting = new HashMap<>();
    static final ExecutorService worker = Executors.newFixedThreadPool(2, r -> {
        Thread t = new Thread(r, "blood images");
        t.setDaemon(true);
        return t;
    });
    private static final Handler main = new Handler(Looper.getMainLooper());

    private Pictures() {}

    /** Keeps no more than this many kilobytes of images that nobody shows, or the usual share for a negative number. */
    static void keep(int kilobytes) {
        bitmaps.resize(kilobytes < 0 ? SHARE : Math.max(kilobytes, 1));
    }

    /** Gives back what can be read again: all of it, or half. What is on screen stays with its node. */
    static void trim(boolean all) {
        bitmaps.trimToSize(all ? 0 : bitmaps.size() / 2);
    }

    /** How many kilobytes of images are kept. */
    static int kept() {
        return bitmaps.size();
    }

    private static ImageDecoder.Source source(Context context, String uri) throws IOException {
        if (uri.startsWith("data:")) return ImageDecoder.createSource(ByteBuffer.wrap(data(uri)));
        if (uri.startsWith("asset:")) return ImageDecoder.createSource(context.getAssets(), uri.substring(6));
        return ImageDecoder.createSource(new File(uri.startsWith("file:") ? Uri.parse(uri).getPath() : uri));
    }

    private static byte[] data(String uri) throws IOException {
        int comma = uri.indexOf(',');
        if (comma < 0) throw new IOException("a data URL without data");
        String body = uri.substring(comma + 1);
        try {
            if (uri.substring(0, comma).endsWith(";base64")) return Base64.decode(Uri.decode(body), Base64.DEFAULT);
        } catch (IllegalArgumentException e) {
            throw new IOException(e);
        }
        return Uri.decode(body).getBytes(StandardCharsets.UTF_8);
    }

    /** The size in pixels, read from the head of the file. Nothing by nothing if there is no such image. */
    static Size size(Context context, String uri) {
        Size s = sizes.get(uri);
        if (s != null) return s;
        s = NOTHING;
        try {
            Size[] found = {NOTHING};
            try {
                ImageDecoder.decodeDrawable(source(context, uri), (decoder, info, from) -> {
                    found[0] = info.getSize();
                    // Ends the reading here. Android has no way to ask for the head alone.
                    throw new Enough();
                });
            } catch (Enough e) {
                // As wanted.
            }
            s = found[0];
            sizes.put(uri, s);
        } catch (IOException | RuntimeException e) {
            // Not kept, as a file may still come.
            Log.w("blood", "no image at " + shorter(uri) + ": " + e);
        }
        return s;
    }

    private static final class Enough extends RuntimeException {
        private static final long serialVersionUID = 1;

        Enough() { super(null, null, false, false); }
    }

    private static String shorter(String uri) {
        return uri.length() > 80 ? uri.substring(0, 80) + "\u2026" : uri;
    }

    /**
     * Finds the image and hands it over on the main thread: at once if it is known, else after it
     * was read in the background. What is handed over may move, and is null if there is no image.
     */
    static void load(Context context, String uri, Consumer<Drawable> then) {
        Bitmap known = bitmaps.get(uri);
        if (known != null) {
            then.accept(new BitmapDrawable(context.getResources(), known));
            return;
        }
        worker.execute(() -> {
            Drawable d = read(context, uri);
            main.post(() -> {
                if (d instanceof BitmapDrawable) bitmaps.put(uri, ((BitmapDrawable) d).getBitmap());
                then.accept(d);
            });
        });
    }

    /**
     * The image for a drawing, which does not move. If it is not known yet, returns null and calls
     * {@code ready} once it is.
     */
    static Bitmap known(Context context, String uri, Runnable ready) {
        Bitmap b = bitmaps.get(uri);
        if (b != null || missing.get(uri) != null) return b;
        Set<Runnable> others = waiting.get(uri);
        if (others != null) {
            others.add(ready);
            return null;
        }
        waiting.put(uri, new HashSet<>(Collections.singleton(ready)));
        load(context, uri, d -> {
            if (d == null) missing.put(uri, uri);
            else if (!(d instanceof BitmapDrawable)) bitmaps.put(uri, still(d));
            for (Runnable r : waiting.remove(uri)) r.run();
        });
        return null;
    }

    private static Bitmap still(Drawable d) {
        Bitmap b = Bitmap.createBitmap(Math.max(1, d.getIntrinsicWidth()), Math.max(1, d.getIntrinsicHeight()), Bitmap.Config.ARGB_8888);
        d.setBounds(0, 0, b.getWidth(), b.getHeight());
        d.draw(new Canvas(b));
        return b;
    }

    private static Drawable read(Context context, String uri) {
        try {
            Drawable d = ImageDecoder.decodeDrawable(source(context, uri), Pictures::limit);
            // Lets Android draw it small without flicker.
            if (d instanceof BitmapDrawable) ((BitmapDrawable) d).getBitmap().setHasMipMap(true);
            return d;
        } catch (IOException | RuntimeException e) {
            Log.w("blood", "no image at " + shorter(uri) + ": " + e);
            return null;
        }
    }

    private static void limit(ImageDecoder decoder, ImageDecoder.ImageInfo info, ImageDecoder.Source from) {
        int part = 1, large = Math.max(info.getSize().getWidth(), info.getSize().getHeight());
        while (large / part > MOST) part *= 2;
        decoder.setTargetSampleSize(part);
        // Memory that the processor can read too, for drawing into bitmaps.
        decoder.setAllocator(ImageDecoder.ALLOCATOR_SOFTWARE);
    }

    /** Width, height and baseline in points for a known width or height, or none (negative). */
    static double[] measure(byte[] content, double w, double h, Units units) {
        Picture p = new Picture(content);
        Size s = size(units.context, p.uri);
        double iw = s.getWidth() / p.density, ih = s.getHeight() / p.density;
        if (w >= 0 && h < 0 && iw > 0) ih = ih * w / iw;
        else if (h >= 0 && w < 0 && ih > 0) iw = iw * h / ih;
        return new double[] {iw, ih, 0};
    }

    /** Draws the image into the box as its fit says. */
    static void draw(Canvas canvas, Picture p, Drawable d, Size own, RectF box, Units units) {
        float iw = own.getWidth() > 0 ? units.px(own.getWidth() / p.density) : box.width(), ih = own.getHeight() > 0 ? units.px(own.getHeight() / p.density) : box.height();
        float sx = box.width() / iw, sy = box.height() / ih, k = 1;
        float w, h;
        if (p.fit == Picture.FILL) {
            w = box.width();
            h = box.height();
        } else {
            if (p.fit == Picture.CONTAIN) k = Math.min(sx, sy);
            else if (p.fit == Picture.COVER) k = Math.max(sx, sy);
            else if (p.fit == Picture.SCALE_DOWN) k = Math.min(1, Math.min(sx, sy));
            w = iw * k;
            h = ih * k;
        }
        int dw = Math.max(1, d.getIntrinsicWidth()), dh = Math.max(1, d.getIntrinsicHeight());
        ColorFilter tint = p.tint >>> 24 != 0 ? new PorterDuffColorFilter(p.tint, PorterDuff.Mode.SRC_IN) : null;
        canvas.save();
        canvas.clipRect(box);
        canvas.translate(box.left + (box.width() - w) / 2, box.top + (box.height() - h) / 2);
        canvas.scale(w / dw, h / dh);
        d.setBounds(0, 0, dw, dh);
        d.setColorFilter(tint);
        d.setFilterBitmap(true);
        d.draw(canvas);
        canvas.restore();
    }

    /** Lets an animated image move, or stand still while nobody sees it. */
    static void move(Drawable d, boolean on) {
        if (!(d instanceof AnimatedImageDrawable)) return;
        if (on) ((AnimatedImageDrawable) d).start(); else ((AnimatedImageDrawable) d).stop();
    }
}
