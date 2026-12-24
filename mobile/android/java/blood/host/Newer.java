package blood.host;

import android.annotation.TargetApi;
import android.content.res.Configuration;
import android.graphics.BlendMode;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Insets;
import android.graphics.Paint;
import android.graphics.RadialGradient;
import android.graphics.RecordingCanvas;
import android.graphics.Rect;
import android.graphics.RectF;
import android.graphics.RenderEffect;
import android.graphics.RenderNode;
import android.graphics.Shader;
import android.os.Build;
import android.text.StaticLayout;
import android.view.View;
import android.view.Window;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.accessibility.AccessibilityNodeInfo;
import android.window.BackEvent;
import android.window.OnBackAnimationCallback;
import android.window.OnBackInvokedCallback;
import android.window.OnBackInvokedDispatcher;
import java.util.function.Consumer;

/**
 * Everything that Android 9 does not have. The rest of the host compiles against API 28 alone, so
 * whoever calls this has to have asked for the version first: each section says which.
 */
@TargetApi(36)
final class Newer {
    private Newer() {}

    // ---- Android 10, API 29 ----

    /** Mixes as the wire format numbers it. */
    static void blend(Paint p, int blend) {
        BlendMode[] modes = {BlendMode.SRC_OVER, BlendMode.SRC_IN, BlendMode.SRC_OUT, BlendMode.SRC_ATOP, BlendMode.DST_OVER, BlendMode.DST_IN,
                BlendMode.DST_OUT, BlendMode.DST_ATOP, BlendMode.PLUS, BlendMode.SRC, BlendMode.XOR, BlendMode.MULTIPLY, BlendMode.SCREEN,
                BlendMode.OVERLAY, BlendMode.DARKEN, BlendMode.LIGHTEN, BlendMode.COLOR_DODGE, BlendMode.COLOR_BURN, BlendMode.HARD_LIGHT,
                BlendMode.SOFT_LIGHT, BlendMode.DIFFERENCE, BlendMode.EXCLUSION, BlendMode.HUE, BlendMode.SATURATION, BlendMode.COLOR, BlendMode.LUMINOSITY};
        p.setBlendMode(blend < modes.length ? modes[blend] : BlendMode.SRC_OVER);
    }

    // ---- Android 11, API 30 ----

    static void fitsSystem(Window w, boolean on) {
        w.setDecorFitsSystemWindows(on);
    }

    static void fullscreen(Window w, boolean on) {
        WindowInsetsController c = w.getInsetsController();
        if (c == null) return;
        if (on) {
            c.setSystemBarsBehavior(WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
            c.hide(WindowInsets.Type.systemBars());
        } else {
            c.show(WindowInsets.Type.systemBars());
        }
    }

    static void statusBar(Window w, boolean on) {
        WindowInsetsController c = w.getInsetsController();
        if (c == null) return;
        if (on) c.show(WindowInsets.Type.statusBars()); else c.hide(WindowInsets.Type.statusBars());
    }

    static void barsOnLight(Window w, boolean light) {
        WindowInsetsController c = w.getInsetsController();
        int both = WindowInsetsController.APPEARANCE_LIGHT_STATUS_BARS | WindowInsetsController.APPEARANCE_LIGHT_NAVIGATION_BARS;
        if (c != null) c.setSystemBarsAppearance(light ? both : 0, both);
    }

    /** Writes to {@code bars} what bars and cutouts cover of the window, and returns the height of the keyboard. */
    static int bars(WindowInsets insets, Rect bars) {
        Insets now = insets.getInsets(WindowInsets.Type.systemBars() | WindowInsets.Type.displayCutout());
        // Some devices report no cutout while the status bar is hidden.
        Insets all = Insets.max(now, insets.getInsetsIgnoringVisibility(WindowInsets.Type.displayCutout()));
        bars.set(all.left, all.top, all.right, all.bottom);
        return insets.getInsets(WindowInsets.Type.ime()).bottom;
    }

    static void describeState(View v, CharSequence state) {
        v.setStateDescription(state);
    }

    // ---- Android 12, API 31 ----

    /** What "bold text" among the settings adds to the weight of every font. */
    static int bolder(Configuration c) {
        return c.fontWeightAdjustment == Configuration.FONT_WEIGHT_ADJUSTMENT_UNDEFINED ? 0 : c.fontWeightAdjustment;
    }

    /** Colors from one circle to another. */
    static Shader between(float x0, float y0, float r0, float x1, float y1, float r1, int[] colors, float[] at) {
        long[] wide = new long[colors.length];
        for (int i = 0; i < wide.length; i++) wide[i] = Color.pack(colors[i]);
        return new RadialGradient(x0, y0, r0, x1, y1, r1, wide, at, Shader.TileMode.CLAMP);
    }

    /** A blurred picture of what is drawn, made by the graphics processor. */
    @TargetApi(31)
    static final class Softened {
        private final RenderNode node = new RenderNode("blood blur");

        /** Draws what {@code content} draws, which must stay within {@code reach}. */
        void draw(Canvas canvas, RectF reach, float sigma, Consumer<Canvas> content) {
            int w = (int) reach.width(), h = (int) reach.height();
            node.setPosition(0, 0, w, h);
            float radius = Math.max((sigma - 0.5f) / LookPainter.SIGMA, 0.01f);
            node.setRenderEffect(RenderEffect.createBlurEffect(radius, radius, Shader.TileMode.DECAL));
            RecordingCanvas c = node.beginRecording(w, h);
            try {
                c.translate(-reach.left, -reach.top);
                content.accept(c);
            } finally {
                node.endRecording();
            }
            canvas.save();
            canvas.translate(reach.left, reach.top);
            canvas.drawRenderNode(node);
            canvas.restore();
        }
    }

    // ---- Android 13, API 33 ----

    /**
     * Hears of the back button and the gesture for it while something in the app goes back. The system
     * asks beforehand who wants to know; while nobody does, it may show where back leads to. From
     * Android 14 on the app hears of each step of the gesture.
     */
    @TargetApi(33)
    static final class Back {
        private final OnBackInvokedDispatcher to;
        private final OnBackInvokedCallback callback;

        private Back(OnBackInvokedDispatcher to, AppView view) {
            this.to = to;
            callback = has(34) ? new Steps(view) : view::back;
            to.registerOnBackInvokedCallback(OnBackInvokedDispatcher.PRIORITY_DEFAULT, callback);
        }

        /** Returns null for a view that is in no window. */
        static Back listen(AppView v) {
            OnBackInvokedDispatcher to = v.findOnBackInvokedDispatcher();
            return to != null ? new Back(to, v) : null;
        }

        void stop() {
            to.unregisterOnBackInvokedCallback(callback);
        }
    }

    // ---- Android 14, API 34 ----

    @TargetApi(34)
    static final class Steps implements OnBackAnimationCallback {
        private final AppView view;

        Steps(AppView view) {
            this.view = view;
        }

        private static int side(BackEvent e) {
            return e.getSwipeEdge() == BackEvent.EDGE_LEFT ? 1 : e.getSwipeEdge() == BackEvent.EDGE_RIGHT ? 2 : 0;
        }

        @Override public void onBackStarted(BackEvent e) {
            view.back(Events.BACK_START, e.getProgress(), side(e));
        }

        @Override public void onBackProgressed(BackEvent e) {
            view.back(Events.BACK_MOVE, e.getProgress(), side(e));
        }

        @Override public void onBackCancelled() {
            view.back(Events.BACK_CANCEL, 0, 0);
        }

        @Override public void onBackInvoked() {
            view.back();
        }
    }

    // ---- Android 16, API 36 ----

    static void require(AccessibilityNodeInfo info) {
        info.setFieldRequired(true);
    }

    static void describe(AccessibilityNodeInfo info, CharSequence text) {
        info.setSupplementalDescription(text);
    }

    // ---- Android 15, API 35 ----

    /** Has lines break by the advances of their letters, as they were measured, and not by the ink. */
    static void breakByAdvance(StaticLayout.Builder b) {
        b.setUseBoundsForWidth(false);
        b.setShiftDrawingOffsetForStartOverhang(false);
    }

    /** Whether the device has this version of Android at least. */
    static boolean has(int api) {
        return Build.VERSION.SDK_INT >= api;
    }
}
