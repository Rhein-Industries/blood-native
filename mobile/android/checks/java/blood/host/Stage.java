package blood.host;

import static org.robolectric.Shadows.shadowOf;

import android.app.Activity;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.os.Bundle;
import android.os.Looper;
import android.os.SystemClock;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewGroup;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.StandardCopyOption;
import java.time.Duration;
import java.util.ArrayList;
import java.util.List;
import org.robolectric.Robolectric;
import org.robolectric.android.controller.ActivityController;
import org.robolectric.shadows.ShadowChoreographer;
import org.robolectric.util.ReflectionHelpers;

/** Runs the library of this package in a real {@link AppActivity} and does what a user would do. */
final class Stage {
    /** An activity that takes its library from a file of this machine. */
    public static final class Host extends AppActivity {
        static Program next;
        /** The system does not do what it is asked for. */
        static boolean refuses;

        @Override public void setTitle(CharSequence title) {
            if (refuses) throw new IllegalStateException("not now");
            super.setTitle(title);
        }

        @Override protected Program start(byte[] saved) {
            Program p = next;
            next = null;
            return p != null ? p : program(saved != null ? new String(saved, StandardCharsets.UTF_8) : "");
        }
    }

    private static boolean loaded;

    /** The app of the library: {@code trees N}, or the form with the given state. */
    static NativeProgram program(String saved) {
        if (!loaded) {
            try {
                // Each version of Android runs in a class loader of its own, and each needs its own file.
                File copy = File.createTempFile("checks", ".so");
                copy.deleteOnExit();
                Files.copy(new File(System.getProperty("checks.library")).toPath(), copy.toPath(), StandardCopyOption.REPLACE_EXISTING);
                System.load(copy.getPath());
            } catch (IOException e) {
                throw new AssertionError(e);
            }
            loaded = true;
        }
        return new NativeProgram(saved.getBytes(StandardCharsets.UTF_8));
    }

    ActivityController<Host> controller;
    AppView view;

    Stage(Program program) {
        this(program, null);
    }

    Stage(Program program, Bundle saved) {
        // Otherwise the clock runs on by itself while something moves.
        ShadowChoreographer.setPaused(true);
        ShadowChoreographer.setFrameDelay(FRAME);
        Host.next = program;
        controller = Robolectric.buildActivity(Host.class).create(saved).start().resume().visible();
        ready();
    }

    /** A window comes to the front once it was drawn. */
    private void ready() {
        view = controller.get().view();
        pass(3 * FRAME.toMillis());
        controller.topActivityResumed(true).windowFocusChanged(true);
        idle();
    }

    /** Does what Android does after a change that an activity does not follow: makes another, which gets what the first kept. */
    void recreate() {
        Activity old = controller.get();
        ReflectionHelpers.setField(Activity.class, old, "mChangingConfigurations", true);
        Bundle out = new Bundle();
        controller.pause().stop().saveInstanceState(out);
        Object kept = ReflectionHelpers.callInstanceMethod(Activity.class, old, "retainNonConfigurationInstances");
        controller.destroy();
        controller = Robolectric.buildActivity(Host.class);
        ReflectionHelpers.setField(Activity.class, controller.get(), "mLastNonConfigurationInstances", kept);
        controller.create(out).start().resume().visible();
        ready();
    }

    Activity activity() {
        return controller.get();
    }

    void close() {
        controller.pause().stop().destroy();
    }

    private static final Duration FRAME = Duration.ofMillis(16);

    /** Lets everything happen that is due up to the next frame. */
    static void idle() {
        shadowOf(Looper.getMainLooper()).idleFor(FRAME);
    }

    /** Waits until every image asked for so far was read, by keeping both readers waiting. */
    static void pictures() {
        java.util.concurrent.CountDownLatch both = new java.util.concurrent.CountDownLatch(2);
        for (int i = 0; i < 2; i++) {
            Pictures.worker.execute(() -> {
                both.countDown();
                try {
                    both.await();
                } catch (InterruptedException e) {
                    Thread.currentThread().interrupt();
                }
            });
        }
        try {
            both.await();
        } catch (InterruptedException e) {
            throw new AssertionError(e);
        }
        idle();
    }

    static void pass(long ms) {
        shadowOf(Looper.getMainLooper()).idleFor(Duration.ofMillis(ms));
    }

    /**
     * What {@link #watch} draws on, one for all: pixels are outside of the heap, so the collector
     * would let gigabytes of them pile up before it takes the first back.
     */
    private Canvas screen;

    /** Lets time go by and draws now and then, which nothing else does here. A view scrolls as it is drawn. */
    void watch(long ms) {
        if (screen == null || screen.getWidth() != view.getWidth() || screen.getHeight() != view.getHeight()) {
            screen = new Canvas(Bitmap.createBitmap(view.getWidth(), view.getHeight(), Bitmap.Config.ARGB_8888));
        }
        for (long t = 0; t < ms; t += 50) {
            pass(50);
            view.draw(screen);
        }
        idle();
    }

    /** What the program says of itself: its state in the first line, then its nodes. */
    String saved() {
        return new String(view.program().save(), StandardCharsets.UTF_8);
    }

    // ---- finding ----

    List<NodeView> all() {
        List<NodeView> out = new ArrayList<>();
        list(view, out);
        return out;
    }

    private static void list(ViewGroup g, List<NodeView> out) {
        for (int i = 0; i < g.getChildCount(); i++) {
            if (!(g.getChildAt(i) instanceof NodeView)) continue;
            out.add((NodeView) g.getChildAt(i));
            list((NodeView) g.getChildAt(i), out);
        }
    }

    /** The first node whose text, label or hint is this. */
    NodeView find(String text) {
        for (NodeView n : all()) {
            if (n.text != null && text.contentEquals(n.text.text)) return n;
            if (n.field != null && text.contentEquals(String.valueOf(n.field.getHint()))) return n;
            if (n.control != null && n.control.view instanceof android.widget.TextView && text.contentEquals(((android.widget.TextView) n.control.view).getText())) return n;
            if (n.control != null && text.contentEquals(String.valueOf(n.control.view.getContentDescription()))) return n;
            if (text.contentEquals(String.valueOf(n.getContentDescription()))) return n;
        }
        throw new AssertionError("nothing shows " + text);
    }

    NodeView kind(int kind) {
        for (NodeView n : all()) if (n.kind == kind) return n;
        throw new AssertionError("no node of kind " + kind);
    }

    /** The middle of a node in the view, in pixels. */
    float[] middle(NodeView n) {
        return spot(n, n.getWidth() / 2f, n.getHeight() / 2f);
    }

    /** A place in a node, from its corner on, as a place in the view. */
    float[] spot(NodeView n, float x, float y) {
        float[] p = {x, y};
        for (NodeView at = n; at != null; at = at.around()) {
            at.toOuter().mapPoints(p);
            if (at.around() != null) {
                p[0] -= at.around().getScrollX();
                p[1] -= at.around().getScrollY();
            }
        }
        return p;
    }

    // ---- doing ----

    private long down;

    /** One finger. */
    void finger(int action, float[] at) {
        long now = SystemClock.uptimeMillis();
        if (action == MotionEvent.ACTION_DOWN) down = now;
        MotionEvent e = MotionEvent.obtain(down, now, action, at[0], at[1], 0);
        e.setSource(InputDevice.SOURCE_TOUCHSCREEN);
        view.dispatchTouchEvent(e);
        e.recycle();
    }

    /** Two fingers at once. */
    void fingers(int action, float[] a, float[] b) {
        MotionEvent.PointerProperties[] who = {new MotionEvent.PointerProperties(), new MotionEvent.PointerProperties()};
        MotionEvent.PointerCoords[] where = {new MotionEvent.PointerCoords(), new MotionEvent.PointerCoords()};
        for (int i = 0; i < 2; i++) {
            who[i].id = i;
            who[i].toolType = MotionEvent.TOOL_TYPE_FINGER;
            where[i].x = (i == 0 ? a : b)[0];
            where[i].y = (i == 0 ? a : b)[1];
        }
        MotionEvent e = MotionEvent.obtain(down, SystemClock.uptimeMillis(), action, 2, who, where, 0, 0, 1, 1, 0, 0, InputDevice.SOURCE_TOUCHSCREEN, 0);
        view.dispatchTouchEvent(e);
        e.recycle();
    }

    void mouse(int action, float[] at, int buttons, int meta) {
        long now = SystemClock.uptimeMillis();
        if (action == MotionEvent.ACTION_DOWN) down = now;
        MotionEvent.PointerProperties[] who = {new MotionEvent.PointerProperties()};
        who[0].toolType = MotionEvent.TOOL_TYPE_MOUSE;
        MotionEvent.PointerCoords[] where = {new MotionEvent.PointerCoords()};
        where[0].x = at[0];
        where[0].y = at[1];
        MotionEvent e = MotionEvent.obtain(down, now, action, 1, who, where, meta, buttons, 1, 1, 0, 0, InputDevice.SOURCE_MOUSE, 0);
        if (action == MotionEvent.ACTION_HOVER_MOVE || action == MotionEvent.ACTION_HOVER_ENTER || action == MotionEvent.ACTION_HOVER_EXIT) view.dispatchHoverEvent(e);
        else view.dispatchTouchEvent(e);
        e.recycle();
    }

    void wheel(float[] at, float up) {
        MotionEvent.PointerProperties[] who = {new MotionEvent.PointerProperties()};
        MotionEvent.PointerCoords[] where = {new MotionEvent.PointerCoords()};
        where[0].x = at[0];
        where[0].y = at[1];
        where[0].setAxisValue(MotionEvent.AXIS_VSCROLL, up);
        long now = SystemClock.uptimeMillis();
        MotionEvent e = MotionEvent.obtain(now, now, MotionEvent.ACTION_SCROLL, 1, who, where, 0, 0, 1, 1, 0, 0, InputDevice.SOURCE_MOUSE, 0);
        view.dispatchGenericMotionEvent(e);
        e.recycle();
    }

    void tap(NodeView n) {
        float[] at = middle(n);
        finger(MotionEvent.ACTION_DOWN, at);
        pass(40);
        finger(MotionEvent.ACTION_UP, at);
        idle();
    }

    /** Drags a finger in steps of 16 milliseconds and lifts it. */
    void swipe(float[] from, float[] to, int steps) {
        finger(MotionEvent.ACTION_DOWN, from);
        for (int i = 1; i <= steps; i++) {
            pass(16);
            finger(MotionEvent.ACTION_MOVE, new float[] {from[0] + (to[0] - from[0]) * i / steps, from[1] + (to[1] - from[1]) * i / steps});
        }
        finger(MotionEvent.ACTION_UP, to);
    }

    /** Something held by the mouse over a node; what the system would send. */
    void drag(int action, NodeView over, android.content.ClipData data) {
        float[] at = middle(over);
        android.view.DragEvent e = org.robolectric.shadows.DragEventBuilder.newBuilder().setAction(action).setX(at[0]).setY(at[1]).setClipData(data)
                .setClipDescription(data != null ? data.getDescription() : null).build();
        view.dispatchDragEvent(e);
        idle();
    }

    /** Lets the window lay itself out as it would before the next frame. */
    void layout() {
        View root = view.getRootView();
        root.measure(View.MeasureSpec.makeMeasureSpec(root.getWidth(), View.MeasureSpec.EXACTLY), View.MeasureSpec.makeMeasureSpec(root.getHeight(), View.MeasureSpec.EXACTLY));
        root.layout(0, 0, root.getWidth(), root.getHeight());
        idle();
    }

    boolean key(int action, int code, int meta, int repeat) {
        long now = SystemClock.uptimeMillis();
        return view.dispatchKeyEvent(new KeyEvent(now, now, action, code, repeat, meta, android.view.KeyCharacterMap.VIRTUAL_KEYBOARD, 0, 0, InputDevice.SOURCE_KEYBOARD));
    }

    void type(int code) {
        key(KeyEvent.ACTION_DOWN, code, 0, 0);
        key(KeyEvent.ACTION_UP, code, 0, 0);
        idle();
    }

    // ---- seeing ----

    /** The color of a picture of the view at a place in a node, in points from its corner on. */
    int color(Bitmap picture, NodeView n, double x, double y) {
        float d = view.units.density;
        float[] at = spot(n, (float) x * d, (float) y * d);
        return picture.getPixel((int) Math.floor(at[0]), (int) Math.floor(at[1]));
    }

    /** Checks a color with a little room for smooth edges and the rounding of layers. */
    void isColor(Bitmap picture, NodeView n, double x, double y, int color) {
        int got = color(picture, n, x, y);
        for (int shift = 0; shift < 32; shift += 8) {
            if (Math.abs((got >>> shift & 0xff) - (color >>> shift & 0xff)) <= 4) continue;
            throw new AssertionError(String.format("at %s,%s of %s: got %08x, want %08x", x, y, n.getContentDescription(), got, color));
        }
    }

    /** What is on screen, drawn in software, on a white window or at night on a black one. */
    Bitmap picture() {
        Bitmap b = Bitmap.createBitmap(view.getWidth(), view.getHeight(), Bitmap.Config.ARGB_8888);
        int night = activity().getResources().getConfiguration().uiMode & android.content.res.Configuration.UI_MODE_NIGHT_MASK;
        b.eraseColor(night == android.content.res.Configuration.UI_MODE_NIGHT_YES ? 0xff000000 : 0xffffffff);
        view.draw(new Canvas(b));
        return b;
    }

    /** Writes a picture for a person to look at, if the property {@code checks.pictures} names a folder. */
    static void show(Bitmap b, String name) {
        String dir = System.getProperty("checks.pictures");
        if (dir == null) return;
        try (FileOutputStream out = new FileOutputStream(new File(dir, name + "-" + android.os.Build.VERSION.SDK_INT + ".png"))) {
            b.compress(Bitmap.CompressFormat.PNG, 100, out);
        } catch (IOException e) {
            throw new AssertionError(e);
        }
    }
}
