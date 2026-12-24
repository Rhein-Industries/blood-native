package blood.host;

import android.annotation.SuppressLint;
import android.content.Context;
import android.content.res.Configuration;
import android.graphics.Canvas;
import android.graphics.Rect;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;
import android.provider.Settings;
import android.util.LongSparseArray;
import android.view.ContextThemeWrapper;
import android.view.DragEvent;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.PointerIcon;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowInsets;
import java.util.ArrayList;
import java.util.LinkedHashSet;
import java.util.List;

/**
 * Shows a {@link Program}: it makes a view for each node, keeps them as the program says, and tells
 * it what the user does. All of it happens on the main thread, and while the view is told of an
 * event the program answers, so nothing is ever shown that the program does not know of.
 *
 * <p>Put it into any layout or make it the content of an activity, as {@link AppActivity} does.
 */
@SuppressLint("ViewConstructor")
public final class AppView extends ViewGroup implements Screen {
    private static final byte[] NOTHING = {};

    Units units;
    LookPainter painter;
    boolean rtl;
    private ControlBox.Gauge gauge;

    private final Program program;
    private final Events events = new Events();
    private final Handler handler = new Handler(Looper.getMainLooper());
    private final Runnable drain = this::drain, tick = this::tick, frame = this::frame;
    private final LongSparseArray<NodeView> nodes = new LongSparseArray<>();
    private final Touch touch = new Touch(this);
    /** Nodes whose place or size changed since the last layout. */
    private final LinkedHashSet<NodeView> moved = new LinkedHashSet<>();
    private boolean started, running, posted, framing, closed;
    private Marks marks;

    private WindowInsets insets;
    private boolean avoids = true;
    private final Rect covered = new Rect();
    private float[] env = {};
    private Configuration config;
    private boolean byKeys, wantsKeyboard;
    private int barsOver;

    /** @param program what to show, which may have been shown by another view before */
    public AppView(Context context, Program program) {
        super(context);
        this.program = program;
        setClipChildren(false);
        setClipToPadding(false);
        setWillNotDraw(false);
        // Holds the focus when no node does, so that keys arrive.
        setFocusable(true);
        setFocusableInTouchMode(true);
        setDescendantFocusability(FOCUS_BEFORE_DESCENDANTS);
        setDefaultFocusHighlightEnabled(false);
        setImportantForAccessibility(IMPORTANT_FOR_ACCESSIBILITY_NO);
        config = new Configuration(context.getResources().getConfiguration());
        adopt();
    }

    /** The program it shows. */
    public Program program() {
        return program;
    }

    /**
     * Whether the app only gets the part of the view that no bar, cutout or keyboard covers, which
     * is how it starts. The rest shows the background of the page.
     */
    public void setAvoidsSystem(boolean on) {
        if (on == avoids) return;
        avoids = on;
        requestLayout();
    }

    /** What the program does not know, such as how far lists are scrolled, for {@link #restoreMarks}. */
    public Bundle saveMarks() {
        return (marks != null ? marks : Marks.of(nodes)).save();
    }

    /** Has the first nodes start as they were when {@code saved} was made. */
    public void restoreMarks(Bundle saved) {
        marks = Marks.load(saved);
        if (started) settle();
    }

    /** Closes the topmost overlay, for the back button. Returns whether there was one. */
    public boolean back() {
        NodeView top = overlay();
        if (top == null) return false;
        top.send(Events.DISMISS);
        flush();
        return true;
    }

    /** Stops calling the program, which goes on to exist. Nothing brings this view back to life. */
    public void close() {
        closed = true;
        events.clear();
        handler.removeCallbacks(drain);
        handler.removeCallbacks(tick);
        removeCallbacks(frame);
        listenForBack(false);
    }

    // ---- surroundings ----

    /** Takes on the theme, the density and the text size of the device as they are now. */
    @SuppressWarnings("deprecation")
    private void adopt() {
        boolean dark = isDark();
        units = new Units(new ContextThemeWrapper(getContext(), dark ? android.R.style.Theme_DeviceDefault : android.R.style.Theme_DeviceDefault_Light));
        painter = new LookPainter(units);
        gauge = new ControlBox.Gauge(units);
        rtl = config.getLayoutDirection() == LAYOUT_DIRECTION_RTL;
    }

    private boolean isDark() {
        return (config.uiMode & Configuration.UI_MODE_NIGHT_MASK) == Configuration.UI_MODE_NIGHT_YES;
    }

    boolean animates() {
        return android.animation.ValueAnimator.areAnimatorsEnabled();
    }

    @Override protected void onConfigurationChanged(Configuration next) {
        super.onConfigurationChanged(next);
        Configuration old = config;
        config = new Configuration(next);
        boolean same = old.densityDpi == next.densityDpi && old.fontScale == next.fontScale && old.uiMode == next.uiMode
                && old.getLayoutDirection() == next.getLayoutDirection() && old.getLocales().equals(next.getLocales());
        if (same) return;
        // Widgets keep the theme they were made with, so all views are made anew.
        Marks at = marks != null ? marks : Marks.of(nodes);
        touch.cancel();
        clear();
        adopt();
        marks = at;
        started = false;
        requestLayout();
    }

    /** Tells the app its size and how the device is set up, if that has changed. */
    private void tellEnv(int kind, int why) {
        if (closed || !started) return;
        float d = units.density;
        float w = Math.max(0, getWidth() - covered.left - covered.right) / d, h = Math.max(0, getHeight() - covered.top - covered.bottom) / d;
        boolean contrast = Settings.Secure.getInt(getContext().getContentResolver(), "high_text_contrast_enabled", 0) == 1;
        int flags = (isDark() ? Events.DARK : 0) | (animates() ? 0 : Events.REDUCED_MOTION) | (contrast ? Events.HIGH_CONTRAST : 0)
                | (rtl ? Events.RTL : 0) | (hasWindowFocus() ? Events.IN_FRONT : 0);
        float[] now = {w, h, d, flags};
        if (kind == Events.ENV && java.util.Arrays.equals(now, env)) return;
        env = now;
        push(kind, 0, w, h, d, flags, why, "");
    }

    @Override public WindowInsets onApplyWindowInsets(WindowInsets insets) {
        this.insets = insets;
        requestLayout();
        return insets;
    }

    @Override public void onWindowFocusChanged(boolean on) {
        super.onWindowFocusChanged(on);
        if (on && wantsKeyboard) showKeyboard();
        tellEnv(Events.ENV, 0);
        flush();
    }

    /** Where the app's part of the view starts. */
    int originX() { return covered.left; }
    int originY() { return covered.top; }

    @Override protected void onMeasure(int w, int h) {
        setMeasuredDimension(getDefaultSize(getSuggestedMinimumWidth(), w), getDefaultSize(getSuggestedMinimumHeight(), h));
    }

    @Override protected void onLayout(boolean changed, int l, int t, int r, int b) {
        Rect was = new Rect(covered);
        covered.set(avoids ? SafeArea.covered(this, insets) : new Rect());
        for (int i = 0; i < getChildCount(); i++) ((NodeView) getChildAt(i)).place();
        if (getWidth() == 0 || getHeight() == 0) return;
        if (!started) {
            started = true;
            tellEnv(Events.RENEW, Events.NEW_SIZES | Events.NEW_VIEWS);
        } else {
            tellEnv(Events.ENV, 0);
        }
        flush();
        if (changed || !was.equals(covered)) keepInSight();
        if (!was.equals(covered)) invalidate();
    }

    /** The keyboard may have come up over what is being edited. */
    private void keepInSight() {
        View f = findFocus();
        if (f == null || f == this) return;
        post(() -> { if (f.isFocused()) f.requestRectangleOnScreen(new Rect(0, 0, f.getWidth(), Math.min(f.getHeight(), Math.round(units.px(48)))), true); });
    }

    // ---- the program ----

    private static double now() {
        return SystemClock.uptimeMillis();
    }

    /** Notes an event. The app hears of it at the latest when the main thread is free again. */
    void push(int kind, long id, double a, double b, double c, int mods, int code, String text) {
        if (closed) return;
        events.push(kind, id, now(), a, b, c, mods, code, text);
        if (running || posted) return;
        posted = true;
        handler.post(drain);
    }

    private void drain() {
        posted = false;
        flush();
    }

    private void tick() {
        if (running || closed || !started) return;
        step(NOTHING);
        flush();
    }

    /** Lets the app work off what has happened. */
    void flush() {
        if (running || !started) return;
        for (byte[] e; !closed && (e = events.next()) != null; ) step(e);
    }

    private void step(byte[] event) {
        handler.removeCallbacks(tick);
        running = true;
        double wait;
        try {
            wait = program.step(this, event, now());
        } finally {
            running = false;
        }
        if (wait >= 0 && !closed) handler.postDelayed(tick, (long) Math.ceil(wait));
    }

    @Override public void wantFrame() {
        if (framing) return;
        framing = true;
        // While nothing is seen, nothing has to move.
        if (getWindowVisibility() == VISIBLE) postOnAnimation(frame);
    }

    private void frame() {
        framing = false;
        push(Events.FRAME, 0, 0, 0, 0, 0, 0, "");
        flush();
    }

    @Override protected void onWindowVisibilityChanged(int visibility) {
        super.onWindowVisibilityChanged(visibility);
        removeCallbacks(frame);
        if (framing && visibility == VISIBLE) postOnAnimation(frame);
    }

    @Override public void quit() {
        close();
        Actions.quit(getContext());
    }

    @Override public double[] measure(int kind, byte[] content, double width, double height, double room) {
        double[] own;
        switch (kind) {
            case Wire.TEXT: own = TextBlock.of(content, units, rtl).measure(width >= 0 ? width : room); break;
            case Wire.IMAGE: own = Pictures.measure(content, width, height, units); break;
            case Wire.INPUT: own = FieldBox.measure(content, width >= 0 ? width : room, units); break;
            case Wire.CONTROL: own = gauge.measure(content); break;
            default: own = new double[3];
        }
        if (width >= 0) own[0] = width;
        if (height >= 0) own[1] = height;
        return own;
    }

    // ---- changes ----

    @Override public void apply(byte[] ops) {
        Wire in = new Wire(ops);
        int version = in.u32();
        if (version != Wire.VERSION) throw new IllegalStateException("the app speaks version " + version + " of the wire format, and this view " + Wire.VERSION);
        for (int op; (op = in.u8()) != Wire.END; ) {
            if (op >= Wire.FOCUS) {
                settle();
                command(op, in);
            } else {
                change(op, in);
            }
        }
        settle();
    }

    private void change(int op, Wire in) {
        long id = in.u64();
        NodeView v = nodes.get(id);
        switch (op) {
            case Wire.CREATE: {
                long parent = in.u64(), after = in.u64();
                int kind = in.u8(), layer = in.u32(), role = in.u8();
                ViewGroup p = parent != 0 ? nodes.get(parent) : this;
                if (p == null || v != null) return;
                v = new NodeView(this, id, kind, layer, role);
                nodes.put(id, v);
                p.addView(v, place(p, after));
                v.setWants(0);
                break;
            }
            case Wire.REMOVE:
                if (v != null) remove(v);
                break;
            case Wire.MOVE: {
                long after = in.u64();
                if (v == null) return;
                ViewGroup p = (ViewGroup) v.getParent();
                move(p, v, after);
                break;
            }
            case Wire.FRAME: {
                float[] frame = in.floats(4), pad = in.floats(4);
                if (v != null) v.setFrame(frame, pad);
                break;
            }
            case Wire.LOOK: {
                Look look = Look.read(in);
                if (v != null) v.setLook(look);
                break;
            }
            case Wire.CONTENT: {
                byte[] content = in.bytes();
                if (v != null) v.setContent(content);
                break;
            }
            case Wire.WANTS: {
                int wants = in.u32();
                if (v != null) v.setWants(wants);
                break;
            }
            case Wire.ACCESS:
                (v != null ? v.access : new Access(null, 0)).read(in);
                break;
            case Wire.EXTENT: {
                float w = in.f32(), h = in.f32();
                if (v != null) v.setExtent(w, h);
                break;
            }
            default: throw new IllegalStateException("the unknown operation " + op);
        }
    }

    /** The place behind a node among the children of another, or before all of them. */
    private int place(ViewGroup p, long after) {
        NodeView s = after != 0 ? nodes.get(after) : null;
        if (s != null && s.getParent() == p) return p.indexOfChild(s) + 1;
        return p instanceof NodeView ? ((NodeView) p).firstChild() : 0;
    }

    private void remove(NodeView v) {
        forget(v);
        ((ViewGroup) v.getParent()).removeView(v);
    }

    private void forget(NodeView v) {
        v.dead = true;
        nodes.remove(v.id);
        moved.remove(v);
        touch.forget(v);
        for (int i = v.firstChild(); i < v.getChildCount(); i++) forget((NodeView) v.getChildAt(i));
    }

    private void clear() {
        for (int i = getChildCount() - 1; i >= 0; i--) remove((NodeView) getChildAt(i));
    }

    void moved(NodeView v) {
        moved.add(v);
    }

    /** Lays out what has changed, so that what comes next finds everything in its place. */
    private void settle() {
        List<NodeView> all = new ArrayList<>(moved);
        moved.clear();
        for (NodeView v : all) {
            // A border moves what is inside even if the size stays.
            v.forceLayout();
            v.place();
        }
        if (marks != null && nodes.size() > 0) {
            Marks m = marks;
            marks = null;
            m.apply(nodes);
        }
        overlaysChanged();
    }

    private void command(int op, Wire in) {
        switch (op) {
            case Wire.FOCUS: {
                NodeView v = nodes.get(in.u64());
                if (v == null) return;
                View to = v.inner != null ? v.inner : v;
                if (to.requestFocus() && v.field != null) showKeyboard();
                break;
            }
            case Wire.BLUR: requestFocus(); break;
            case Wire.REVEAL: {
                NodeView v = nodes.get(in.u64());
                if (v != null) reveal(v);
                break;
            }
            case Wire.SCROLL_TO: {
                NodeView v = nodes.get(in.u64());
                float x = units.px(in.f32()), y = units.px(in.f32());
                boolean smooth = in.flag();
                if (v == null || v.scrolling == null) return;
                v.scrolling.stop();
                if (smooth && animates()) v.scrolling.glideTo(x, y); else v.scrolling.to(x, y);
                break;
            }
            case Wire.SELECT: {
                NodeView v = nodes.get(in.u64());
                long from = in.u64(), to = in.u64();
                if (v != null && v.field != null) v.field.select(from, to);
                break;
            }
            case Wire.TITLE: Actions.title(getContext(), in.str()); break;
            case Wire.COPY: Actions.copy(getContext(), in.str()); break;
            case Wire.OPEN_URL: Actions.openUrl(getContext(), in.str()); break;
            // The size of an app is up to the user and the system.
            case Wire.RESIZE: in.f32(); in.f32(); break;
            case Wire.MINIMIZE: Actions.minimize(getContext()); break;
            case Wire.MAXIMIZE: break;
            case Wire.FULLSCREEN: Actions.fullscreen(this, in.flag()); break;
            default: throw new IllegalStateException("the unknown command " + op);
        }
    }

    private void reveal(NodeView v) {
        Rect r = new Rect(0, 0, v.getWidth(), v.getHeight());
        for (NodeView at = v, up; (up = at.around()) != null; at = up) {
            r.offset(at.getLeft(), at.getTop());
            up.reveal(r);
            r.offset(-up.getScrollX(), -up.getScrollY());
        }
    }

    private void showKeyboard() {
        View f = findFocus();
        wantsKeyboard = false;
        if (!(f instanceof FieldBox)) return;
        // Android only shows it to the window in front.
        if (hasWindowFocus()) ((FieldBox) f).showKeyboard(); else wantsKeyboard = true;
    }

    // ---- overlays ----

    /** The topmost open overlay, or null. */
    NodeView overlay() {
        NodeView last = getChildCount() > 0 ? (NodeView) getChildAt(getChildCount() - 1) : null;
        return last != null && last.layer > 0 ? last : null;
    }

    /** The overlay that a node is in, or null. */
    private static NodeView overlayOf(NodeView v) {
        while (v != null && v.around() != null) v = v.around();
        return v != null && v.layer > 0 ? v : null;
    }

    /** A press beside the open overlays closes those above what is pressed, and does nothing else. */
    boolean dismissAbove(NodeView hit) {
        NodeView in = overlayOf(hit);
        int layer = in != null ? in.layer : 0;
        boolean any = false;
        for (int i = getChildCount() - 1; i >= 0; i--) {
            NodeView v = (NodeView) getChildAt(i);
            if (v == in || v.layer <= layer) continue;
            v.send(Events.DISMISS);
            any = true;
        }
        return any;
    }

    private void overlaysChanged() {
        listenForBack(overlay() != null);
        // A screen reader stays in the topmost dialog.
        boolean shut = false;
        for (int i = getChildCount() - 1; i >= 0; i--) {
            NodeView v = (NodeView) getChildAt(i);
            if (v.shut != shut) {
                v.shut = shut;
                v.access.apply();
            }
            shut |= v.access.isDialog();
        }
        NodeView page = nodes.get(Wire.ROOT);
        int bg = page != null ? page.look.bg : 0;
        int color = bg >>> 24 == 0xff ? bg : isDark() ? 0xff000000 : 0xffffffff;
        if (color != barsOver) {
            barsOver = color;
            Actions.barsOver(getContext(), color);
            invalidate();
        }
    }

    /** A {@link Newer.Back} while an overlay is open. */
    private Object back;

    private void listenForBack(boolean on) {
        if (!Newer.has(33) || on == (back != null)) return;
        if (on) {
            back = Newer.Back.listen(this, this::back);
        } else {
            ((Newer.Back) back).stop();
            back = null;
        }
    }

    @Override protected void onAttachedToWindow() {
        super.onAttachedToWindow();
        requestApplyInsets();
        if (!closed) listenForBack(overlay() != null);
        if (!isInTouchMode() || findFocus() == null) requestFocus();
    }

    @Override protected void onDetachedFromWindow() {
        listenForBack(false);
        touch.cancel();
        super.onDetachedFromWindow();
    }

    /** What the system's bars and the keyboard lie on. */
    @Override protected void onDraw(Canvas canvas) {
        super.onDraw(canvas);
        NodeView page = nodes.get(Wire.ROOT);
        if (page != null && !covered.equals(new Rect())) canvas.drawColor(page.shown().bg);
    }

    @Override public boolean shouldDelayChildPressedState() {
        return false;
    }

    // ---- fingers, pens and mice ----

    /** The topmost node at a place in this view, or null. */
    NodeView at(float x, float y) {
        for (int i = getChildCount() - 1; i >= 0; i--) {
            NodeView hit = ((NodeView) getChildAt(i)).at(x, y);
            if (hit != null) return hit;
        }
        return null;
    }

    @Override public boolean dispatchTouchEvent(MotionEvent e) {
        if (closed) return false;
        if (e.getActionMasked() == MotionEvent.ACTION_DOWN) byKeys = false;
        boolean used = touch.dispatch(e);
        flush();
        return used;
    }

    @Override public boolean dispatchGenericMotionEvent(MotionEvent e) {
        if (closed) return false;
        boolean used = touch.wheel(e) || super.dispatchGenericMotionEvent(e);
        flush();
        return used;
    }

    @Override public boolean dispatchHoverEvent(MotionEvent e) {
        // A screen reader follows the finger with these.
        boolean used = super.dispatchHoverEvent(e);
        if (closed) return used;
        used |= touch.hover(e);
        flush();
        return used;
    }

    @Override public PointerIcon onResolvePointerIcon(MotionEvent e, int index) {
        PointerIcon own = touch.icon(e.getX(index), e.getY(index));
        return own != null ? own : super.onResolvePointerIcon(e, index);
    }

    /** A widget follows the finger itself from now on. */
    @Override public void requestDisallowInterceptTouchEvent(boolean on) {
        touch.held(on);
        super.requestDisallowInterceptTouchEvent(on);
    }

    @Override public boolean dispatchDragEvent(DragEvent e) {
        if (closed) return false;
        boolean used = super.dispatchDragEvent(e);
        used |= touch.drag(e);
        flush();
        return used;
    }

    // ---- keys ----

    /** Whether the focus was last moved with keys, and so should be seen. */
    boolean focusShows() {
        return byKeys;
    }

    private boolean heldBack;
    /** The key whose way down a widget or this view used, so that nobody hears of its way up. */
    private int usedKey;

    @Override public boolean dispatchKeyEvent(KeyEvent e) {
        if (closed) return false;
        boolean used = key(e);
        flush();
        return used;
    }

    @SuppressWarnings("deprecation")
    private boolean key(KeyEvent e) {
        int code = e.getKeyCode();
        boolean down = e.getAction() == KeyEvent.ACTION_DOWN;
        if (code == KeyEvent.KEYCODE_BACK) {
            // Up to Android 12 back is a key.
            if (down) heldBack = overlay() != null;
            return heldBack && (down || e.isCanceled() || back());
        }
        View f = findFocus();
        NodeView at = NodeView.of(f);
        if (f != null && f != this && f != at) {
            if (down) usedKey = 0;
            if (super.dispatchKeyEvent(e) || down && e.isCtrlPressed() && f.onKeyShortcut(code, e)) {
                if (down) usedKey = code;
                return true;
            }
        }
        if (e.getAction() == KeyEvent.ACTION_MULTIPLE) return super.dispatchKeyEvent(e);
        String name = Keys.name(e);
        if (name == null || e.isSystem() && code != KeyEvent.KEYCODE_MENU) return super.dispatchKeyEvent(e);
        if (!down && usedKey == code) {
            usedKey = 0;
            return true;
        }
        if (down) byKeys = true;
        int mods = Keys.mods(e.getMetaState());
        if (use(name, mods, down, e.getRepeatCount() > 0, at)) {
            if (down) usedKey = code;
            return true;
        }
        boolean types = (mods & ~Wire.SHIFT) == 0 && name.codePointCount(0, name.length()) == 1;
        push(Events.KEY, at != null ? at.id : Wire.ROOT, down ? 1 : 0, e.getRepeatCount() > 0 ? 1 : 0, 0, mods, 0, name + Events.BETWEEN + (types ? name : ""));
        // The app hears of the key before the focus moves on.
        if (name.equals("Tab") && down && (mods & ~Wire.SHIFT) == 0) moveFocus(at, (mods & Wire.SHIFT) != 0);
        // Android would make other keys of some, such as back of Escape. The arrows of a remote control move the focus.
        if (name.startsWith("Arrow") && e.isFromSource(android.view.InputDevice.SOURCE_DPAD) && !e.isFromSource(android.view.InputDevice.SOURCE_KEYBOARD)) return false;
        return (mods & ~Wire.SHIFT) == 0;
    }

    /** Whether the key means something to the view itself. */
    private boolean use(String name, int mods, boolean down, boolean repeat, NodeView at) {
        if (down && mods == 0 && name.equals("Escape") && overlay() != null) {
            overlay().send(Events.DISMISS);
            return true;
        }
        if (at == null || at.off()) return false;
        boolean enter = mods == 0 && (name.equals("Enter") || name.equals(" "));
        if (enter && at.field == null && at.control == null && (at.wants & Wire.WANTS_PRESS) != 0) {
            if (down && !repeat) at.send(Events.PRESS, 1);
            return true;
        }
        boolean menu = name.equals("ContextMenu") || name.equals("F10") && mods == Wire.SHIFT;
        if (down && menu && (at.wants & Wire.WANTS_CONTEXT) != 0) {
            at.askContext();
            return true;
        }
        return false;
    }

    /** Goes to the next node that is a stop, in the order the app declared them. */
    private void moveFocus(NodeView at, boolean back) {
        NodeView within = overlayOf(at);
        List<NodeView> all = new ArrayList<>();
        // An open overlay keeps the focus.
        if (within != null) list(within, all); else for (int i = 0; i < getChildCount(); i++) list((NodeView) getChildAt(i), all);
        int n = all.size(), from = at != null ? all.indexOf(at) : back ? 0 : n - 1;
        for (int i = 1; i <= n; i++) {
            NodeView v = all.get(Math.floorMod(from + (back ? -i : i), n));
            if (v == at || !v.isStop()) continue;
            if ((v.inner != null ? v.inner : v).requestFocus(back ? FOCUS_BACKWARD : FOCUS_FORWARD)) {
                reveal(v);
                return;
            }
        }
    }

    private static void list(NodeView v, List<NodeView> all) {
        if (v.look.hidden) return;
        all.add(v);
        for (int i = v.firstChild(); i < v.getChildCount(); i++) list((NodeView) v.getChildAt(i), all);
    }

    /** Moves a view among its siblings without taking it out of the window, which would end its focus. */
    private void move(ViewGroup p, NodeView v, long after) {
        if (p instanceof NodeView) ((NodeView) p).reorder(v, () -> place(p, after)); else reorder(v, after);
    }

    private void reorder(NodeView v, long after) {
        LayoutParams params = v.getLayoutParams();
        detachViewFromParent(v);
        attachViewToParent(v, place(this, after), params);
        invalidate();
    }
}
