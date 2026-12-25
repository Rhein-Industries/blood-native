// Ported from nsh crates/nsh-platform-android/java/com/longbridge/nsh/KeyDispatch.java (Apache-2.0,
// Copyright 2026 Longbridge), changed.
package blood.host;

import android.annotation.SuppressLint;
import android.app.Activity;
import android.content.BroadcastReceiver;
import android.content.ComponentCallbacks2;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.content.res.Configuration;
import android.graphics.Canvas;
import android.graphics.Rect;
import android.graphics.RectF;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;
import android.provider.Settings;
import android.util.Log;
import android.util.LongSparseArray;
import android.util.SparseArray;
import android.util.SparseBooleanArray;
import android.view.ContextThemeWrapper;
import android.view.DragEvent;
import android.view.FocusFinder;
import android.view.KeyCharacterMap;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.PointerIcon;
import android.view.SoundEffectConstants;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowInsets;
import android.view.accessibility.AccessibilityManager;
import android.view.inputmethod.InputMethodManager;
import android.widget.TextView;
import java.lang.ref.WeakReference;
import java.nio.BufferUnderflowException;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.LinkedHashSet;
import java.util.List;
import java.util.Map;
import java.util.Objects;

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

    private Program program;
    private final Events events = new Events();
    static final Handler main = new Handler(Looper.getMainLooper());
    private final Handler handler = main;
    /** All that show an app, in the order they were made. */
    private static final List<WeakReference<AppView>> all = new ArrayList<>();
    final Services services;
    private Network network;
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
    /** What the app was last told of its surroundings. */
    private String env = "";
    /** Stands for the fonts and the pixels: another number means that content measures differently. */
    private int fonts;
    private Configuration config;
    private boolean byKeys, wantsKeyboard;
    private int barsOver, barText;

    /** @param program what to show, which may have been shown by another view before */
    public AppView(Context context, Program program) {
        super(context);
        this.program = program;
        readers = context.getSystemService(AccessibilityManager.class);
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
        all.add(new WeakReference<>(this));
        services = new Services(this);
        services.begin();
    }

    // ---- finding a view ----

    /** Those that show an app. */
    private static List<AppView> open() {
        List<AppView> out = new ArrayList<>();
        all.removeIf(r -> r.get() == null);
        for (WeakReference<AppView> r : all) if (r.get() != null && !r.get().closed) out.add(r.get());
        return out;
    }

    /** The view that shows a program, or null. */
    static AppView showing(Program p) {
        for (AppView v : open()) if (v.program == p) return v;
        return null;
    }

    /** The view with this number in an activity, or null. */
    static AppView at(Activity a, int place) {
        for (AppView v : open()) if (Actions.activity(v.getContext()) == a && place-- == 0) return v;
        return null;
    }

    /** Its number among those of its activity, which is the same for the one that Android makes in its place. */
    int place() {
        int n = 0;
        for (AppView v : open()) {
            if (v == this) return n;
            if (Actions.activity(v.getContext()) == Actions.activity(getContext())) n++;
        }
        return n;
    }

    static Activity anyActivity() {
        for (AppView v : open()) if (Actions.activity(v.getContext()) != null) return Actions.activity(v.getContext());
        return null;
    }

    /** {@link #tell} for every app in this process. From any thread. */
    public static void tellAll(String of, byte[] bytes) {
        if (Looper.myLooper() != Looper.getMainLooper()) {
            main.post(() -> tellAll(of, bytes));
            return;
        }
        for (AppView v : open()) v.tell(of, bytes);
    }

    // ---- for code in Java ----

    /**
     * Tells the app what its activity was started with: a link, a file to open, what another app shares, a notification
     * that was pressed. {@link AppActivity} does so by itself. An activity of your own hands over its intent when it is
     * made for the first time, and each that comes to {@code onNewIntent}.
     *
     * @return whether the app hears of it
     */
    public boolean receive(Intent intent) {
        return !closed && Arrivals.take(this, intent);
    }

    /**
     * An object for whoever calls back in Java, such as {@code android.speech.RecognitionListener}. The app hears of
     * each call as {@code android.Event.Called} with this tag. Methods that give something back give nothing, 0 or false.
     */
    public Object listener(String tag, Class<?>... interfaces) {
        return Phone.listener(program, tag, interfaces);
    }

    @Override public Object listener(String tag, String[] interfaces) throws ClassNotFoundException {
        Class<?>[] types = new Class<?>[interfaces.length];
        for (int i = 0; i < types.length; i++) types[i] = Class.forName(interfaces[i], false, getContext().getClassLoader());
        return listener(tag, types);
    }

    @Override public Context context() {
        return getContext().getApplicationContext();
    }

    @Override public Activity activity() {
        return Actions.activity(getContext());
    }

    /**
     * The view that stands for a node, or null: to point at it with something of the system's, such as a menu.
     * Change nothing about it, as it belongs to the app.
     *
     * @param id what {@code native.View.latest} says of it in Blood
     */
    @Override public View viewOf(long id) {
        NodeView v = nodes.get(id);
        return v == null ? null : v.inner != null ? v.inner : v;
    }

    /** The program it shows. */
    public Program program() {
        return program;
    }

    /**
     * Shows another program in the place of the one before, such as the same one anew after a
     * {@link TrapListener} has heard of a trap. The one before is not stopped.
     */
    public void show(Program next) {
        touch.cancel();
        clear();
        events.clear();
        handler.removeCallbacks(tick);
        removeCallbacks(frame);
        services.close();
        if (next != program) Phone.forget(getContext(), program);
        program = next;
        services.begin();
        marks = null;
        framing = posted = started = closed = stopped = goesBack = false;
        listenForBack(false);
        startSoon();
    }

    /** Has the app fill the view anew: with the next layout, or without one where the size stays as it is. */
    private void startSoon() {
        requestLayout();
        handler.post(() -> {
            if (started || closed || getWidth() == 0 || getHeight() == 0) return;
            start();
            flush();
        });
    }

    private TrapListener onTrap;

    /** Whom to tell when the app has stopped by itself. The log has it in any case. */
    public void setTrapListener(TrapListener listener) {
        onTrap = listener;
    }

    private final Map<String, PostListener> outside = new HashMap<>();

    /** Who gets what the app sends to {@code of} with {@code cx.post}, or null for nobody. */
    public void setPostListener(String of, PostListener listener) {
        if (listener != null) outside.put(of, listener); else outside.remove(of);
    }

    /** Tells the app something: whoever asks for {@code v.post(of)} hears it. From any thread. */
    public void tell(String of, byte[] bytes) {
        if (Looper.myLooper() != Looper.getMainLooper()) {
            handler.post(() -> tell(of, bytes));
            return;
        }
        if (closed) return;
        byte[] name = of.getBytes(java.nio.charset.StandardCharsets.UTF_8);
        byte[] all = java.util.Arrays.copyOf(name, name.length + bytes.length);
        System.arraycopy(bytes, 0, all, name.length, bytes.length);
        events.push(Events.POST, 0, now(), 0, 0, 0, 0, 0, name.length, all);
        soon();
    }

    /**
     * Whether the app only gets the part of the view that no bar, cutout or keyboard covers, which
     * is how it starts. The rest shows the background of the page. An app that gets the whole view
     * hears of what is covered in {@code Env.insets}. The app may ask for it itself, with
     * {@code android.behind_bars}.
     */
    public void setAvoidsSystem(boolean on) {
        if (on == avoids) return;
        avoids = on;
        requestLayout();
    }

    @Override public void behindBars(boolean on) {
        setAvoidsSystem(!on);
    }

    /**
     * How much memory the images take that no node shows, in megabytes; a negative number stands for
     * an eighth of what the app may use, which is how it starts. It holds for all views of the process.
     */
    public static void setImageCache(int megabytes) {
        Pictures.keep(megabytes < 0 ? -1 : (int) Math.min(megabytes * 1024L, Integer.MAX_VALUE));
    }

    /**
     * Gives back memory that can be filled again: images and laid out texts. The view hears from the
     * system when it is short of it and does so by itself.
     *
     * @param level one of {@link ComponentCallbacks2}
     */
    public void trimMemory(int level) {
        // Running short has only begun: then it is not worth the time to make it all again.
        if (level <= ComponentCallbacks2.TRIM_MEMORY_RUNNING_MODERATE) return;
        // From here on the app is not seen, or the system is about to end others.
        boolean all = level >= ComponentCallbacks2.TRIM_MEMORY_UI_HIDDEN || level == ComponentCallbacks2.TRIM_MEMORY_RUNNING_CRITICAL;
        Pictures.trim(all);
        units.texts.trimToSize(all ? 0 : units.texts.size() / 2);
    }

    private final ComponentCallbacks2 system = new ComponentCallbacks2() {
        @Override public void onTrimMemory(int level) { trimMemory(level); }
        @Override public void onLowMemory() { trimMemory(TRIM_MEMORY_COMPLETE); }
        @Override public void onConfigurationChanged(Configuration next) {}
    };

    /** What the program does not know, such as how far lists are scrolled, for {@link #restoreMarks}. */
    public Bundle saveMarks() {
        return (marks != null ? marks : Marks.of(nodes)).save();
    }

    /** Has the first nodes start as they were when {@code saved} was made. */
    public void restoreMarks(Bundle saved) {
        marks = Marks.load(saved);
        if (started) settle();
    }

    /**
     * Lets the app go back, as with the back button: to an earlier page, or by closing what is open. Returns
     * false if there is nothing in the app that goes back, so that the activity can do what it does then.
     */
    public boolean back() {
        if (!goesBack || closed) return false;
        back(Events.BACK_COMMIT, 0, 0);
        return true;
    }

    /** @param side the edge where a gesture began: 1 left, 2 right, 0 for a button */
    void back(int phase, float progress, int side) {
        push(Events.BACK, 0, progress, side, 0, 0, 0, phase, "");
        flush();
    }

    /** Something in the app goes back. */
    private boolean goesBack;

    private boolean stopped;

    /** Whether the app has stopped by itself: see {@link TrapListener}. */
    public boolean hasStopped() {
        return stopped;
    }

    /** Stops calling the program, which goes on to exist. Nothing brings this view back to life. */
    public void close() {
        services.close();
        closed = true;
        all.removeIf(r -> r.get() == null || r.get() == this);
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
        rtl = way != 0 ? way == 2 : config.getLayoutDirection() == LAYOUT_DIRECTION_RTL;
        // The core makes texts as large as the user wants them; a different size is a different text for it.
        fonts = Objects.hash(config.densityDpi, config.fontScale, units.bolder, config.getLocales()) & 0x7fffffff;
    }

    /** Which way the app reads: 0 as the system has it, 1 from the left, 2 from the right. */
    private int way;

    @Override public void reads(int next) {
        if (next == way) return;
        way = next;
        boolean now = way != 0 ? way == 2 : config.getLayoutDirection() == LAYOUT_DIRECTION_RTL;
        // Not now, as the app may be in the middle of an update of these views.
        if (now != rtl) handler.post(() -> { if (!closed && started) rebuild(); });
    }

    /** What the app itself wants: 0 as the system has it, 1 light, 2 dark. */
    private int appearance;

    boolean isNight() {
        return isDark();
    }

    private boolean isDark() {
        return appearance != 0 ? appearance == 2 : (config.uiMode & Configuration.UI_MODE_NIGHT_MASK) == Configuration.UI_MODE_NIGHT_YES;
    }

    boolean animates() {
        return android.animation.ValueAnimator.areAnimatorsEnabled();
    }

    @Override protected void onConfigurationChanged(Configuration next) {
        super.onConfigurationChanged(next);
        Configuration old = config;
        config = new Configuration(next);
        boolean same = old.densityDpi == next.densityDpi && old.fontScale == next.fontScale && old.uiMode == next.uiMode
                && old.getLayoutDirection() == next.getLayoutDirection() && old.getLocales().equals(next.getLocales())
                && (!Newer.has(31) || Newer.bolder(old) == Newer.bolder(next));
        if (!same) rebuild();
    }

    private void rebuild() {
        // Widgets keep the theme they were made with, so all views are made anew. What the user did with these comes first.
        flush();
        Marks at = marks != null ? marks : Marks.of(nodes);
        touch.cancel();
        clear();
        adopt();
        marks = at;
        started = false;
        startSoon();
    }

    /** Tells the app its size and how the device is set up, if that has changed. */
    private void tellEnv() {
        if (closed || !started) return;
        float d = units.density;
        float w = Math.max(0, getWidth() - covered.left - covered.right) / d, h = Math.max(0, getHeight() - covered.top - covered.bottom) / d;
        boolean contrast = Settings.Secure.getInt(getContext().getContentResolver(), "high_text_contrast_enabled", 0) == 1;
        boolean touch = config.touchscreen == Configuration.TOUCHSCREEN_FINGER;
        int flags = (isDark() ? Events.DARK : 0) | (animates() ? 0 : Events.REDUCED_MOTION) | (contrast ? Events.HIGH_CONTRAST : 0)
                | (rtl ? Events.RTL : 0) | (hasWindowFocus() ? Events.IN_FRONT : 0) | (touch ? Events.TOUCH : 0);
        if (fullscreen) flags |= Events.FULL_SCREEN;
        String area = "";
        if (!avoids) {
            SafeArea s = SafeArea.of(this, insets);
            area = s.bars.top / d + Events.BETWEEN + s.bars.right / d + Events.BETWEEN + s.bars.bottom / d + Events.BETWEEN + s.bars.left / d + Events.BETWEEN + s.keyboard / d;
        }
        String now = w + " " + h + " " + d + " " + fonts + " " + flags + " " + area;
        if (now.equals(env)) return;
        env = now;
        push(Events.ENV, 0, w, h, d, fonts, flags, Events.ANDROID, area);
        tellFacts();
    }

    /** Has the app fill a view that shows nothing yet. It hears of the language first, to draw in it. */
    private void start() {
        started = true;
        env = "";
        // The app says anew what it wants of a new view.
        goesBack = false;
        listenForBack(false);
        // Words from Java may have come before there was a size. The app needs its views to answer them.
        List<Events.Event> before = events.take();
        push(Events.LOCALE, Events.NEW_VIEWS, 0, 0, 0, 0, 0, 0, config.getLocales().get(0).toLanguageTag());
        facts.clear();
        tellFacts("clock", Surroundings.clock());
        tellEnv();
        events.add(before);
    }

    /** What the app was last told besides, by its names in the wire format. */
    private final Map<String, String> facts = new HashMap<>();

    /** Tells what has changed of the surroundings, and {@code more}: a name and its value, and so on. */
    private void tellFacts(String... more) {
        if (closed || !started) return;
        Map<String, String> now = Surroundings.of(this, config);
        now.put("network", network != null ? network.now() : null);
        now.put("reserved", avoids ? "" : Surroundings.covered(this, insets));
        now.values().removeIf(java.util.Objects::isNull);
        now.entrySet().removeIf(e -> e.getValue().equals(facts.get(e.getKey())));
        facts.putAll(now);
        for (int i = 0; i + 1 < more.length; i += 2) now.put(more[i], more[i + 1]);
        if (now.isEmpty()) return;
        StringBuilder text = new StringBuilder();
        for (Map.Entry<String, String> e : now.entrySet()) text.append(text.length() > 0 ? Events.BETWEEN : "").append(e.getKey()).append(Events.BETWEEN).append(e.getValue());
        push(Events.FACTS, 0, 0, 0, 0, 0, 0, 0, text.toString());
    }

    private final BroadcastReceiver clock = new BroadcastReceiver() {
        @Override public void onReceive(Context context, Intent intent) { tellFacts("clock", Surroundings.clock()); }
    };

    private final AccessibilityManager.TouchExplorationStateChangeListener reading = on -> tellFacts();

    void networkChanged() {
        tellFacts();
    }

    private boolean seen = true;

    /** Whether the window is on the screen, as far as Android knows. */
    boolean isSeen() {
        return seen;
    }

    /** Whether a screen reader says what the finger is on. */
    boolean isSpoken() {
        return readers != null && readers.isEnabled() && readers.isTouchExplorationEnabled();
    }

    @Override public WindowInsets onApplyWindowInsets(WindowInsets insets) {
        this.insets = insets;
        requestLayout();
        return insets;
    }

    @Override public void onWindowFocusChanged(boolean on) {
        super.onWindowFocusChanged(on);
        if (on && wantsKeyboard) showKeyboard();
        // The keys that are held are let go elsewhere.
        if (!on) dropKeys();
        tellEnv();
        tellFacts();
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
        covered.set(avoids ? SafeArea.of(this, insets).all() : new Rect());
        for (int i = 0; i < getChildCount(); i++) ((NodeView) getChildAt(i)).place();
        if (getWidth() == 0 || getHeight() == 0) return;
        if (started) tellEnv(); else start();
        flush();
        if (changed || !was.equals(covered)) keepInSight();
        if (!was.equals(covered)) invalidate();
    }

    /** The keyboard may have come up over what is being edited. */
    private void keepInSight() {
        View f = findFocus();
        if (f == null || f == this) return;
        post(() -> {
            if (!f.isFocused()) return;
            // The line that one types in, or as much of the top as is worth seeing.
            Rect at = new Rect(0, 0, f.getWidth(), Math.min(f.getHeight(), Math.round(units.px(48))));
            NodeView n = NodeView.of(f);
            if (f instanceof FieldBox) at = ((FieldBox) f).line();
            else if (n != null && n.types() && n.typesAt != null) n.typesAt.round(at);
            f.requestRectangleOnScreen(at, true);
        });
    }

    // ---- the program ----

    private static double now() {
        return SystemClock.uptimeMillis();
    }

    /** Notes an event. The app hears of it at the latest when the main thread is free again. */
    void push(int kind, long id, double a, double b, double c, double d, int mods, int code, String text) {
        if (closed) return;
        events.push(kind, id, now(), a, b, c, d, mods, code, text);
        soon();
    }

    private void soon() {
        if (running || posted) return;
        posted = true;
        handler.post(drain);
    }

    /** Whether the app still has to hear of such an event of the node. */
    boolean waits(int kind, NodeView v) {
        return events.waits(kind, v.id);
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
        // What follows from a key, such as a new focus, does not change what was said of the key.
        inKey = event.length > 0 && event[0] == Events.KEY;
        if (inKey) answered = false;
        double wait;
        try {
            wait = program.step(this, event, now());
        } catch (RuntimeException e) {
            wait = failed(e);
            if (closed) return;
        } finally {
            running = false;
        }
        if (wait >= 0 && !closed) handler.postDelayed(tick, (long) Math.ceil(wait));
    }

    /**
     * An event has ended in a trap. The app goes on as it was before that event, if it can be brought back.
     * If not, nothing more comes from it. What it showed last stays then, so that the user sees no empty screen.
     */
    private double failed(RuntimeException e) {
        Log.e("blood", e instanceof Trap ? "a trap in the app: " + e.getMessage() : "the app cannot go on", e);
        double wait = Program.OVER;
        // More than one try, as the app may fail again where it starts. It says itself when to give up.
        int tries = 0;
        for (RuntimeException last = e; last instanceof Trap && tries < MOST_TRIES; tries++) {
            Marks at = Marks.of(nodes);
            try {
                recovering = true;
                wait = program.recover(this, last.getMessage(), now());
                last = null;
                if (wait != Program.OVER && marks == null) at.apply(nodes);
            } catch (RuntimeException again) {
                Log.e("blood", "a trap in the app again: " + again.getMessage(), again);
                last = again;
            } finally {
                recovering = false;
            }
        }
        if (wait == Program.OVER) {
            close();
            stopped = true;
        }
        TrapListener listener = onTrap;
        // Not from here, as whoever sent the event may not be done yet.
        if (listener != null) handler.post(() -> listener.onTrap(this, e));
        return wait;
    }

    /** More than the app itself allows. One that fails besides, where it saves for instance, would never end. */
    private static final int MOST_TRIES = 8;

    /** The app is brought back and starts with nothing shown: the views before go once it shows something. */
    private boolean recovering;

    /** Whether the app did something with the last key, and whether it hears of one right now. */
    private boolean answered, inKey;

    @Override public void used() {
        if (inKey) answered = true;
    }

    @Override public void post(String of, byte[] bytes) {
        PostListener to = outside.get(of);
        // It may answer, and the app is still busy.
        if (to == null && Services.takes(of)) handler.post(() -> { if (!closed) services.ask(of, bytes); });
        else if (to == null) Log.w("blood", "nobody takes what the app sends to " + of);
        else handler.post(() -> to.onPost(bytes));
    }

    @Override public void wantFrame() {
        if (framing) return;
        framing = true;
        // While nothing is seen, nothing has to move.
        if (getWindowVisibility() == VISIBLE) postOnAnimation(frame);
    }

    private void frame() {
        framing = false;
        push(Events.FRAME, 0, 0, 0, 0, 0, 0, 0, "");
        flush();
    }

    @Override protected void onWindowVisibilityChanged(int visibility) {
        super.onWindowVisibilityChanged(visibility);
        seen = visibility == VISIBLE;
        // A good moment for the app to save.
        tellFacts();
        flush();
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
            case Wire.TEXT: own = TextBlock.of(content, units, rtl).measure(width >= 0 ? width : room, width >= 0); break;
            case Wire.IMAGE: own = Pictures.measure(content, width, height, units); break;
            case Wire.INPUT: own = FieldBox.measure(content, width >= 0 ? width : room, units); break;
            case Wire.CONTROL: own = gauge.measure(content, width, room); break;
            default: own = new double[3];
        }
        if (width >= 0) own[0] = width;
        if (height >= 0) own[1] = height;
        return own;
    }

    // ---- changes ----

    /** How many commands there were about the focus. */
    private int focusings;

    @Override public boolean apply(byte[] ops) {
        if (recovering) {
            recovering = false;
            clear();
        }
        Wire in = new Wire(ops);
        int version = in.u32();
        if (version != Wire.VERSION) throw new IllegalStateException("the app speaks version " + version + " of the wire format, and this view " + Wire.VERSION);
        try {
            boolean whole = true;
            for (int op; (op = in.u8()) != Wire.END; ) {
                Wire part = in.part();
                try {
                    if (op >= Wire.FOCUS) {
                        settle();
                        command(op, part);
                    } else {
                        change(op, part);
                    }
                } catch (BufferUnderflowException e) {
                    Log.e("blood", "an operation that is not to be read: " + op, e);
                    whole = false;
                } catch (RuntimeException e) {
                    // The system turns some down, such as a text for the clipboard that is too large. The app can go on without.
                    if (op < Wire.FOCUS) throw e;
                    Log.e("blood", "the system does not do what the app asks for: " + op, e);
                }
            }
            return whole;
        } catch (BufferUnderflowException e) {
            // What came before has been carried out. Nothing says where the next operation starts.
            Log.e("blood", "an update with a part that is not to be read", e);
            return false;
        } finally {
            settle();
        }
    }

    private void change(int op, Wire in) {
        long id = in.u64();
        NodeView v = nodes.get(id);
        switch (op) {
            case Wire.CREATE: {
                long parent = in.u64(), after = in.u64();
                int kind = in.u8(), layer = in.u32(), role = in.u8();
                ViewGroup p = parent != 0 ? nodes.get(parent) : this;
                if (p == null || v != null || id == 0) return;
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
                if (v == null) return;
                try {
                    v.setContent(content);
                } catch (BufferUnderflowException | IllegalArgumentException e) {
                    Log.e("blood", "content of a node that is not to be read", e);
                }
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
            case Wire.FINGERS:
                if (v != null) v.setFingers(in);
                break;
            // From a newer core, which does not count on it.
            default: break;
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
        events.forget(v.id);
        if (spaceOn == v) spaceOn = null;
        if (readerOn == v) readerOn = null;
        touch.forget(v);
        for (int i = v.firstChild(); i < v.getChildCount(); i++) forget((NodeView) v.getChildAt(i));
    }

    private void clear() {
        taken.clear();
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
        touch.changed();
    }

    private void command(int op, Wire in) {
        switch (op) {
            case Wire.FOCUS: {
                NodeView v = nodes.get(in.u64());
                focusings++;
                if (v == null) return;
                View to = v.inner != null ? v.inner : v;
                if (to.requestFocus() && (v.field != null || v.types())) showKeyboard();
                break;
            }
            case Wire.BLUR: focusings++; requestFocus(); break;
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
            case Wire.COPY: Actions.copy(getContext(), in.str(), in.more() ? in.str() : null); break;
            case Wire.PASTE: {
                NodeView v = nodes.get(in.u64());
                if (v != null) paste(v);
                break;
            }
            case Wire.TYPE_AT: {
                NodeView v = nodes.get(in.u64());
                float[] at = in.floats(4);
                if (v != null) v.typeAt(at[0], at[1], at[2], at[3]);
                break;
            }
            case Wire.OPEN_URL: Actions.openUrl(getContext(), in.str()); break;
            // The size of an app is up to the user and the system.
            case Wire.RESIZE: in.f32(); in.f32(); break;
            case Wire.MINIMIZE: Actions.minimize(getContext()); break;
            case Wire.MAXIMIZE: break;
            case Wire.FULLSCREEN:
                fullscreen = in.flag();
                Actions.fullscreen(this, fullscreen);
                handler.post(() -> {
                    tellEnv();
                    flush();
                });
                break;
            // An app on Android has no window to put away, and nobody waits for an answer.
            case Wire.SHOW: case Wire.ANSWER: break;
            case Wire.BACK:
                goesBack = in.flag();
                listenForBack(goesBack);
                break;
            case Wire.APPEARANCE: {
                int now = in.u8();
                if (now == appearance) return;
                boolean was = isDark();
                appearance = now;
                // Not now, as the app is in the middle of an update of these views.
                if (isDark() != was) handler.post(() -> { if (!closed) rebuild(); });
                break;
            }
            case Wire.ANNOUNCE: {
                boolean assertive = in.flag();
                String text = in.str();
                if (!isRead()) return;
                if (assertive) readers.interrupt();
                announceForAccessibility(text);
                break;
            }
            case Wire.READER_FOCUS: {
                NodeView v = nodes.get(in.u64());
                if (v != null) (v.inner != null ? v.inner : v).performAccessibilityAction(android.view.accessibility.AccessibilityNodeInfo.ACTION_ACCESSIBILITY_FOCUS, null);
                break;
            }
            case Wire.HAPTIC: Actions.tap(this, in.u8()); break;
            case Wire.STATUS_BAR:
                barText = in.u8();
                Actions.statusBar(this, in.flag() || fullscreen);
                Actions.barsOver(getContext(), barsOver, barText);
                break;
            case Wire.ORIENTATIONS: Actions.orientations(getContext(), in.u32()); break;
            case Wire.FINGER: touch.belongs(in.u32(), in.u64()); break;
            case Wire.APP_SETTINGS: Actions.appSettings(getContext()); break;
            case Wire.INSERT: {
                NodeView v = nodes.get(in.u64());
                String text = in.str();
                if (v == null) return;
                if (v.field != null) v.field.insert(text); else if (v.types()) v.send(Events.TYPED, 0, 0, 0, 0, 0, text);
                break;
            }
            case Wire.END_COMPOSING: {
                NodeView v = nodes.get(in.u64());
                if (v == null) return;
                if (v.field != null) v.field.endComposing();
                else if (v.typing != null && v.typing.isComposing()) {
                    v.typing.finishComposingText();
                    if (keyboard() != null) keyboard().restartInput(v);
                }
                break;
            }
            case Wire.EDIT: {
                int what = in.u8();
                NodeView v = nodes.get(in.u64());
                View to = v != null ? v.inner : findFocus();
                if (to instanceof TextView && what < EDITS.length) ((TextView) to).onTextContextMenuItem(EDITS[what]);
                break;
            }
            case Wire.TAKE_KEYS: {
                taken.clear();
                for (int n = in.u16(); n > 0; n--) {
                    int mods = in.u32();
                    taken.add(new Taken(mods, in.str()));
                }
                break;
            }
            case Wire.PASS_KEY: passed = in.flag(); break;
            default: break;
        }
    }

    /** Android's names for what an Edit menu does, in the order of the wire format. */
    private static final int[] EDITS = {android.R.id.undo, android.R.id.redo, android.R.id.cut, android.R.id.copy, android.R.id.paste, android.R.id.selectAll};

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
        if (!isTyped(f)) return;
        // Android only shows it to the window in front.
        if (!hasWindowFocus()) wantsKeyboard = true;
        else if (f instanceof FieldBox) ((FieldBox) f).showKeyboard();
        else keyboard().showSoftInput(f, 0);
    }

    private boolean fullscreen;

    private InputMethodManager keyboard() {
        return getContext().getSystemService(InputMethodManager.class);
    }

    /** Whether text is typed into a view. */
    private static boolean isTyped(View f) {
        return f instanceof FieldBox || f instanceof NodeView && ((NodeView) f).types();
    }

    /** A tap on a node that text is typed into. */
    void typeInto(NodeView v) {
        if (v.typing != null) v.typing.forget();
        if (v.requestFocus()) showKeyboard();
    }

    /** The node with the focus has started or stopped to be one that text is typed into. */
    void typingChanged(NodeView v) {
        if (keyboard() == null) return;
        keyboard().restartInput(v);
        if (!v.types()) hideKeyboard();
    }

    /** Hands the text of the clipboard to a node. */
    void paste(NodeView v) {
        v.send(Events.PASTE, 0, 0, 0, 0, 0, Actions.pasted(getContext()));
    }

    /** Sends a key that no keyboard has sent, once down and once up. */
    void pressKey(NodeView v, String name, int mods) {
        String text = name + Events.BETWEEN + Events.BETWEEN + Events.BETWEEN + (name.length() == 1 ? name : "");
        v.send(Events.KEY, 1, 0, 0, mods, 0, text);
        v.send(Events.KEY, 0, 0, 0, mods, 0, text);
    }

    /** Takes the keyboard away, unless another field has the focus by then. */
    void hideKeyboard() {
        handler.post(() -> {
            InputMethodManager keyboard = keyboard();
            if (keyboard != null && !isTyped(findFocus())) keyboard.hideSoftInputFromWindow(getWindowToken(), 0);
        });
    }

    // ---- overlays ----

    /** The topmost open overlay that can be closed, or null. */
    NodeView overlay() {
        for (int i = getChildCount() - 1; i >= 0; i--) {
            NodeView v = (NodeView) getChildAt(i);
            if (v.layer <= 0) return null;
            if ((v.wants & Wire.PASSIVE) == 0) return v;
        }
        return null;
    }

    /** The topmost overlay that keeps the user from everything below it, or null. */
    private NodeView modal() {
        for (int i = getChildCount() - 1; i >= 0; i--) {
            NodeView v = (NodeView) getChildAt(i);
            if (v.isModal()) return v;
        }
        return null;
    }

    /** The overlay that a node is in, or null. */
    private static NodeView overlayOf(NodeView v) {
        while (v != null && v.around() != null) v = v.around();
        return v != null && v.layer > 0 ? v : null;
    }

    /**
     * A press closes the overlays in front of what it lands on, and does nothing else then, for which
     * this returns true. They are told what was pressed, as the core knows which of them belong together.
     */
    boolean dismissAbove(NodeView hit) {
        NodeView in = overlayOf(hit);
        // A press on a notice is not one beside what is open.
        if (in != null && (in.wants & Wire.PASSIVE) != 0) return false;
        String on = Long.toUnsignedString(hit != null ? hit.id : 0);
        boolean any = false;
        for (int i = getChildCount() - 1; i >= 0; i--) {
            NodeView v = (NodeView) getChildAt(i);
            if (v == in || v.layer <= 0) break;
            if ((v.wants & Wire.PASSIVE) != 0) continue;
            v.send(Events.DISMISS, 1, 0, 0, 0, 0, on);
            any |= (v.wants & Wire.PRESS_THROUGH) == 0;
        }
        return any;
    }

    private void overlaysChanged() {
        // A screen reader stays in the topmost dialog and what is in front of it.
        boolean shut = false;
        for (int i = getChildCount() - 1; i >= 0; i--) {
            NodeView v = (NodeView) getChildAt(i);
            if (v.shut != shut) {
                v.shut = shut;
                v.access.apply();
            }
            shut |= v.isModal() || v.access.isDialog();
        }
        NodeView page = nodes.get(Wire.ROOT);
        int bg = page != null ? page.look.bg : 0;
        int color = bg >>> 24 == 0xff ? bg : isDark() ? 0xff000000 : 0xffffffff;
        if (color != barsOver) {
            barsOver = color;
            Actions.barsOver(getContext(), color, barText);
            invalidate();
        }
    }

    /** A {@link Newer.Back} while something in the app goes back. */
    private Object back;

    private void listenForBack(boolean on) {
        if (!Newer.has(33) || on == (back != null)) return;
        if (on) {
            back = Newer.Back.listen(this);
        } else {
            ((Newer.Back) back).stop();
            back = null;
        }
    }

    @Override protected void onAttachedToWindow() {
        super.onAttachedToWindow();
        requestApplyInsets();
        getContext().getApplicationContext().registerComponentCallbacks(system);
        IntentFilter changes = new IntentFilter(Intent.ACTION_TIMEZONE_CHANGED);
        // Also said when the user goes over to 12 or 24 hours.
        changes.addAction(Intent.ACTION_TIME_CHANGED);
        getContext().registerReceiver(clock, changes);
        if (!closed) listenForBack(goesBack);
        network = Network.listen(this);
        tellFacts();
        if (readers != null) readers.addTouchExplorationStateChangeListener(reading);
        if (!isInTouchMode() || findFocus() == null) requestFocus();
    }

    @Override protected void onDetachedFromWindow() {
        listenForBack(false);
        getContext().getApplicationContext().unregisterComponentCallbacks(system);
        getContext().unregisterReceiver(clock);
        if (network != null) network.stop(getContext());
        network = null;
        if (readers != null) readers.removeTouchExplorationStateChangeListener(reading);
        touch.end();
        dropKeys();
        flush();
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

    // ---- screen readers ----

    private final AccessibilityManager readers;
    private NodeView readerOn;
    private long readerAt;

    /** Whether a screen reader or another service listens. */
    boolean isRead() {
        return readers != null && readers.isEnabled();
    }

    /** What a node says of itself, for one that it describes, or null. */
    String words(long id) {
        NodeView v = nodes.get(id);
        return v != null ? v.access.words() : null;
    }

    /** Has a screen reader read a node that the keys are about while another one has the focus. */
    void sayActive(long id) {
        handler.post(() -> {
            NodeView v = nodes.get(id);
            if (v != null && v.isShown()) v.sendAccessibilityEvent(android.view.accessibility.AccessibilityEvent.TYPE_VIEW_SELECTED);
        });
    }

    void readerPresses(NodeView v) {
        readerOn = v;
        readerAt = SystemClock.uptimeMillis();
    }

    /** Whether what happens to a node comes from a press of a screen reader on it or around it, which it does once. */
    boolean readerPressed(NodeView v) {
        if (readerOn == null || SystemClock.uptimeMillis() - readerAt > 1000) return false;
        for (NodeView n = v; n != null; n = n.around()) {
            if (n != readerOn) continue;
            readerOn = null;
            return true;
        }
        return false;
    }

    /** Whether a node takes on its transform, which happens for every frame of a motion. */
    boolean turning;

    @Override public void notifySubtreeAccessibilityStateChanged(View child, View source, int change) {
        if (!turning) super.notifySubtreeAccessibilityStateChanged(child, source, change);
    }

    // ---- fingers, pens and mice ----

    /** The topmost node at a place in this view, or null. */
    NodeView at(float x, float y) {
        for (int i = getChildCount() - 1; i >= 0; i--) {
            NodeView v = (NodeView) getChildAt(i), hit = v.at(x, y);
            if (hit != null || v.isModal()) return hit;
        }
        return null;
    }

    @Override public boolean dispatchTouchEvent(MotionEvent e) {
        if (closed) return false;
        if (e.getActionMasked() == MotionEvent.ACTION_DOWN) usesKeys(false);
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

    /** The user went over to the keys, or away from them. Whether the focus shows changes where it is. */
    private void usesKeys(boolean on) {
        if (on == byKeys) return;
        byKeys = on;
        NodeView at = NodeView.of(findFocus());
        if (at != null) at.focusShown();
    }

    /** A key that the app gets before what has the focus: {@code *} for all. */
    private static final class Taken {
        final int mods;
        final String key;

        Taken(int mods, String key) {
            this.mods = mods;
            this.key = key;
        }

        boolean is(KeyEvent e, String name, int held) {
            if (key.equals("*")) return true;
            if (mods != held) return false;
            // A letter is the key that types it, also with Shift, or the one at its place where the layout has none.
            return key.equals(name) || key.length() == 1 && (key.equalsIgnoreCase(name) || key.equalsIgnoreCase(Keys.base(e))
                    || name.codePointAt(0) >= 128 && key.equals(Keys.latin(e.getKeyCode())));
        }
    }

    private final List<Taken> taken = new ArrayList<>();
    /** The keys that were kept from what has the focus, until they come up. */
    private final SparseBooleanArray kept = new SparseBooleanArray();
    /** The app has no use for the key that it was asked about. */
    private boolean passed;

    /** Whether the app has asked to get a key first. What an input method works with and what is typed into a password field is not its business. */
    private boolean takes(KeyEvent e, String name, int mods, NodeView at) {
        if (name == null || at == null || e.isSystem() || Keys.isModifier(e.getKeyCode())) return false;
        if (at.field != null && (at.field.isSecret() || at.field.isComposing()) || at.typing != null && at.typing.isComposing()) return false;
        for (Taken t : taken) if (t.is(e, name, mods)) return true;
        return false;
    }

    private void sendKey(NodeView at, KeyEvent e, String name, int mods, boolean waits) {
        boolean types = (mods & ~Wire.SHIFT) == 0 && name.codePointCount(0, name.length()) == 1;
        push(Events.KEY, at != null ? at.id : Wire.ROOT, e.getAction() == KeyEvent.ACTION_DOWN ? 1 : 0, e.getRepeatCount() > 0 ? 1 : 0, waits ? 4 : 0, 0, mods, 0,
                name + Events.BETWEEN + (types ? name : "") + Events.BETWEEN + Keys.place(e) + Events.BETWEEN + Keys.base(e));
    }

    private boolean heldBack;
    /** The keys that are held, each with what had the focus on its way down. */
    private final SparseArray<View> downs = new SparseArray<>();
    /** Those of them that a widget or this view used, so that nobody else hears of their way up. */
    private final SparseBooleanArray used = new SparseBooleanArray();
    /** The node that the space bar holds down. */
    private NodeView spaceOn;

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
            if (down) heldBack = goesBack;
            return heldBack && (down || e.isCanceled() || back());
        }
        View f = findFocus();
        if (f instanceof NodeView && ((NodeView) f).typing != null && !Keys.isModifier(code)) ((NodeView) f).typing.forget();
        String name = Keys.name(e);
        int mods = Keys.mods(e.getMetaState());
        boolean plain = (mods & ~Wire.SHIFT) == 0, tab = plain && "Tab".equals(name);
        // The keyboard on the screen sends keys as well.
        if (down && name != null && !Keys.isModifier(code) && (e.getFlags() & KeyEvent.FLAG_SOFT_KEYBOARD) == 0) usesKeys(true);
        // Where the way down moved the focus to, the way up would press something or move it again.
        boolean same = down || downs.indexOfKey(code) >= 0 && downs.get(code) == f;
        if (down) downs.put(code, f); else downs.remove(code);
        if (down) used.delete(code);
        NodeView at = NodeView.of(f);
        if (!down && kept.get(code)) {
            kept.delete(code);
            return true;
        }
        if (down) kept.delete(code);
        // The app has asked for it before anybody else.
        boolean asked = down && takes(e, name, mods, at);
        if (asked) {
            passed = false;
            sendKey(at, e, name, mods, true);
            flush();
            if (closed) return true;
            if (!passed) {
                kept.put(code, true);
                return true;
            }
            // It may have moved the focus all the same.
            if (at.dead || findFocus() != f) return true;
        }
        // A widget comes first, but Tab always moves on, also out of a text of many lines.
        // With Ctrl a letter types nothing, but it may copy, paste or undo.
        boolean chord = f instanceof FieldBox && name != null && name.codePointCount(0, name.length()) == 1 && (mods & (Wire.CTRL | Wire.SUPER)) != 0 && (mods & Wire.ALT) == 0;
        if (f != null && f != this && f != at && !tab && same) {
            if (!chord && super.dispatchKeyEvent(e) || down && e.isCtrlPressed() && f.onKeyShortcut(code, e)) {
                if (down) used.put(code, true); else used.delete(code);
                return true;
            }
        }
        if (at != null && at.types() && spaceOn == null && types(e, at)) return true;
        if (e.getAction() == KeyEvent.ACTION_MULTIPLE) return super.dispatchKeyEvent(e);
        if (name == null || e.isSystem() && code != KeyEvent.KEYCODE_MENU) return super.dispatchKeyEvent(e);
        if (!down && spaceOn != null && name.equals(" ")) {
            NodeView held = spaceOn;
            letSpaceGo();
            held.press();
            return true;
        }
        if (!down && used.get(code)) {
            used.delete(code);
            return true;
        }
        if (use(name, mods, down, e.getRepeatCount() > 0, at)) {
            if (down) used.put(code, true);
            return true;
        }
        int moved = focusings;
        // The app hears of the key before it does anything else, and may use it itself.
        if (asked) {
            answered = false;
        } else {
            sendKey(at, e, name, mods, false);
            flush();
        }
        if (closed) return true;
        if (answered) {
            if (down && tab && at != null && !at.dead && at.types() && focusings != moved && modal() == null) leaveAfter(at, mods != 0);
            return true;
        }
        if (down && tab && focusings == moved && modal() == null) moveFocus(at != null && !at.dead ? at : null, mods != 0, false);
        if (down) {
            // Without letters it is a remote control. Its arrows move the focus, as on every television.
            int way = Keys.way(name);
            if (way != 0 && Keys.isRemote(e) && (at == null || !at.dead && (at.field != null || !at.keepsKeys())) && step(way)) return true;
            if (scrolls(name, mods, e.getRepeatCount() > 0, at)) return true;
        }
        // Android would make other keys of some, such as back of Escape.
        return plain;
    }

    /** An accent that waits for its letter, or 0. */
    private int accent;

    /** Types a key into a node that draws its text itself. Returns whether it types anything. */
    private boolean types(KeyEvent e, NodeView at) {
        boolean down = e.getAction() == KeyEvent.ACTION_DOWN;
        String text;
        if (e.getAction() == KeyEvent.ACTION_MULTIPLE) {
            text = e.getKeyCode() == KeyEvent.KEYCODE_UNKNOWN ? e.getCharacters() : null;
        } else {
            int c = Keys.typed(e);
            if (c == 0) {
                if (down && !Keys.isModifier(e.getKeyCode())) accent = 0;
                return false;
            }
            if (!down) return true;
            if ((c & KeyCharacterMap.COMBINING_ACCENT) != 0) {
                accent = c & KeyCharacterMap.COMBINING_ACCENT_MASK;
                return true;
            }
            int both = accent != 0 ? KeyEvent.getDeadChar(accent, c) : 0;
            text = (accent != 0 && both == 0 ? new String(Character.toChars(accent)) : "") + new String(Character.toChars(both != 0 ? both : c));
            accent = 0;
        }
        if (text == null || text.isEmpty()) return false;
        at.send(Events.TYPED, 0, 0, 0, 0, 0, text);
        flush();
        return true;
    }

    /** Whether the key means something to the view itself. */
    private boolean use(String name, int mods, boolean down, boolean repeat, NodeView at) {
        if (down && mods == 0 && name.equals("Escape") && overlay() != null) {
            overlay().send(Events.DISMISS);
            return true;
        }
        if (at == null) return false;
        boolean enter = name.equals("Enter"), space = name.equals(" ");
        if ((enter || space) && (mods & ~Wire.SHIFT) == 0 && at.presses() && (at.wants & Wire.WANTS_KEYS) == 0) {
            if (!down || repeat) return true;
            if (enter) {
                at.press();
            } else {
                // The space bar holds it down, as a finger does.
                spaceOn = at;
                at.setActive(true);
            }
            return true;
        }
        boolean menu = name.equals("ContextMenu") && mods == 0 || name.equals("F10") && mods == Wire.SHIFT;
        for (NodeView n = at; down && menu && n != null; n = n.around()) {
            if ((n.wants & Wire.WANTS_CONTEXT) == 0) continue;
            // Under the node, where its menu does not cover it.
            if (!n.off()) n.askContext(rtl ? n.frame[2] : 0, n.frame[3]);
            return true;
        }
        return false;
    }

    /** The focus or the window is gone, or the space bar came up. */
    void letSpaceGo() {
        NodeView held = spaceOn;
        spaceOn = null;
        if (held != null) held.setActive(false);
    }

    private void dropKeys() {
        downs.clear();
        used.clear();
        kept.clear();
        letSpaceGo();
    }

    /**
     * Scrolls with a key that led to nothing in the app, as on the web: the innermost node around the
     * focus that can move that way, or the largest one in sight if nothing has the focus.
     */
    private boolean scrolls(String key, int mods, boolean repeat, NodeView at) {
        if (mods != 0 && !(mods == Wire.SHIFT && key.equals(" "))) return false;
        if (at != null && (at.dead || at.field != null || at.keepsKeys())) return false;
        for (NodeView n = at; n != null; n = n.around()) if (n.scrolling != null && n.scrolling.key(key, mods != 0, !repeat && animates())) return true;
        if (at != null) return false;
        NodeView top = modal();
        List<NodeView> all = new ArrayList<>();
        for (int i = getChildCount() - 1; i >= 0; i--) {
            list((NodeView) getChildAt(i), all);
            if (getChildAt(i) == top) break;
        }
        all.removeIf(n -> n.scrolling == null || n.getWidth() == 0 || n.getHeight() == 0);
        all.sort((a, b) -> Long.compare((long) b.getWidth() * b.getHeight(), (long) a.getWidth() * a.getHeight()));
        for (NodeView n : all) if (n.scrolling.key(key, mods != 0, !repeat && animates())) return true;
        return false;
    }

    /** Moves the focus to the next node that way, or to the first if none has it. Returns whether there was one. */
    private boolean step(int way) {
        View f = findFocus();
        if (f == null || f == this) return moveFocus(null, false, true);
        View next = f.focusSearch(way);
        NodeView to = NodeView.of(next);
        if (to == null || to.app != this || !next.requestFocus(way)) return false;
        reveal(to);
        playSoundEffect(SoundEffectConstants.getContantForFocusDirection(way));
        return true;
    }

    /** Android looks for the next view where an arrow points to. In an overlay it stays there. */
    @Override public View focusSearch(View focused, int direction) {
        NodeView in = overlayOf(NodeView.of(focused));
        return in != null ? FocusFinder.getInstance().findNextFocus(in, focused, direction) : super.focusSearch(focused, direction);
    }

    /** What the tab key goes on to beside this view, or null. */
    private View beside(boolean back) {
        // For this search the view is a single stop.
        setDescendantFocusability(FOCUS_BLOCK_DESCENDANTS);
        try {
            View to = FocusFinder.getInstance().findNextFocus((ViewGroup) getRootView(), this, back ? FOCUS_BACKWARD : FOCUS_FORWARD);
            return to != this ? to : null;
        } finally {
            setDescendantFocusability(FOCUS_BEFORE_DESCENDANTS);
        }
    }

    /**
     * The core has moved the focus on from a node that text is typed into. It goes round and round, but
     * from the last stop the key leaves this view if there is something beside it.
     */
    private void leaveAfter(NodeView from, boolean back) {
        List<NodeView> all = new ArrayList<>();
        for (int i = 0; i < getChildCount(); i++) list((NodeView) getChildAt(i), all);
        int was = all.indexOf(from), now = all.indexOf(NodeView.of(findFocus()));
        if (back ? now < was : now > was) return;
        View next = beside(back);
        if (next != null) next.requestFocus(back ? FOCUS_BACKWARD : FOCUS_FORWARD);
    }

    /** The tab key comes in from beside this view: to the first stop, or backwards to the last. */
    @Override public boolean requestFocus(int direction, Rect from) {
        View f = findFocus();
        if ((direction == FOCUS_FORWARD || direction == FOCUS_BACKWARD) && !isInTouchMode() && started && !closed && f == null) {
            usesKeys(true);
            if (moveFocus(null, direction == FOCUS_BACKWARD, true)) return true;
        }
        return super.requestFocus(direction, from);
    }

    /**
     * Goes to the next node that is a stop, in the order the app declared them. After the last one it
     * goes on to what is beside this view; without that, or if it {@code stays}, it starts again.
     */
    private boolean moveFocus(NodeView at, boolean back, boolean stays) {
        NodeView within = overlayOf(at);
        List<NodeView> all = new ArrayList<>();
        // An open overlay keeps the focus.
        if (within != null) list(within, all); else for (int i = 0; i < getChildCount(); i++) list((NodeView) getChildAt(i), all);
        int n = all.size(), from = at != null ? all.indexOf(at) : back ? 0 : n - 1;
        for (int i = 1; i <= n; i++) {
            int to = from + (back ? -i : i);
            if ((to < 0 || to >= n) && !stays && at != null && within == null) {
                stays = true;
                View next = beside(back);
                if (next != null && next.requestFocus(back ? FOCUS_BACKWARD : FOCUS_FORWARD)) return true;
            }
            NodeView v = all.get(Math.floorMod(to, n));
            if (v == at || !v.isStop()) continue;
            if ((v.inner != null ? v.inner : v).requestFocus(back ? FOCUS_BACKWARD : FOCUS_FORWARD)) {
                reveal(v);
                return true;
            }
        }
        return false;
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
