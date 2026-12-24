package blood.host;

import android.app.Activity;
import android.content.ClipData;
import android.content.ContentResolver;
import android.content.Context;
import android.net.Uri;
import android.util.SparseArray;
import android.view.DragAndDropPermissions;
import android.view.DragEvent;
import android.view.HapticFeedbackConstants;
import android.view.InputDevice;
import android.view.MotionEvent;
import android.view.PointerIcon;
import android.view.VelocityTracker;
import android.view.View;
import android.view.ViewConfiguration;
import java.util.ArrayList;
import java.util.List;

/**
 * Follows fingers, pens and mice. Android's own way of handing a touch down the tree ends at the
 * edges of each view, but a node may hold others that stand out of it, so this finds the node
 * itself and decides what the touch does: press it, scroll what is around it, or go to a widget.
 */
final class Touch {
    /** How far off a pressed node a finger may slip, in points. */
    private static final int SLIP = 20;
    /** Presses that follow each other within this time count as double and so on. */
    private static final int AGAIN_MS = 400;

    private final AppView app;
    private final int slop, longPress, tap, fastest, slowest;
    private final float wheelX, wheelY;
    private final SparseArray<Gesture> gestures = new SparseArray<>();

    private long lastUp = -AGAIN_MS;
    private float lastX, lastY;
    private int clicks;

    Touch(AppView app) {
        this.app = app;
        ViewConfiguration c = ViewConfiguration.get(app.getContext());
        slop = c.getScaledTouchSlop();
        longPress = ViewConfiguration.getLongPressTimeout();
        tap = ViewConfiguration.getTapTimeout();
        fastest = c.getScaledMaximumFlingVelocity();
        slowest = c.getScaledMinimumFlingVelocity();
        wheelX = c.getScaledHorizontalScrollFactor();
        wheelY = c.getScaledVerticalScrollFactor();
    }

    // ---- fingers ----

    /** What one finger or the mouse does from its way down to its way up. */
    private final class Gesture {
        final int pointer;
        final boolean mouse;
        /** The button that is down: 0 the first, 1 the middle one, 2 the second. */
        final int button;
        final float x0, y0;
        final long since;
        float x, y;
        /** Nodes that get what their name says. */
        NodeView press, drag, context;
        TextBlock.Link link;
        NodeView linkOf;
        /** A widget that follows the finger itself. */
        View widget;
        /** The widget does not let a scroll take the finger away. */
        boolean held;
        /** Scrolling nodes under the finger, innermost first, and the one that it moves. */
        final List<NodeView> around = new ArrayList<>();
        NodeView scrolls;
        VelocityTracker speed;
        /** The press is not shown yet, as the touch may become a scroll. */
        private boolean waits;
        private final Runnable late = this::showPressed, menu = this::openMenu;

        Gesture(MotionEvent e, int i, NodeView hit) {
            pointer = e.getPointerId(i);
            mouse = isMouse(e);
            button = mouse ? buttonOf(e) : 0;
            x = x0 = e.getX(i);
            y = y0 = e.getY(i);
            since = e.getEventTime();
            boolean taken = false, off = false;
            for (NodeView n = hit; n != null; n = n.around()) {
                if (n.scrolling != null) around.add(n);
                if ((n.wants & Wire.DISABLED) != 0) {
                    // What is disabled keeps the press from what is around it.
                    off = true;
                    press = drag = context = linkOf = null;
                    link = null;
                    widget = null;
                }
                if (off) continue;
                if (context == null && (n.wants & Wire.WANTS_CONTEXT) != 0 && n.field == null) context = n;
                if (taken) continue;
                if (button != 0) {
                    // Other buttons open menus, and are told where the app draws with the pointer. A field has a menu of its own.
                    if (button == 2 && context == n) taken = true;
                    else if (n.field != null || n.text != null && n.inner != null) widget = n.inner;
                    else if ((n.wants & Wire.WANTS_POINTER) != 0) drag = n;
                    taken |= widget != null || drag != null;
                    continue;
                }
                if (n.inner != null && (n.control == null || n.control.live())) widget = n.inner;
                else if (n.text != null && (link = linkAt(n, x, y)) != null) linkOf = n;
                else {
                    if ((n.wants & Wire.WANTS_PRESS) != 0 && n.control == null) press = n;
                    if ((n.wants & Wire.WANTS_POINTER) != 0) drag = n;
                }
                taken = widget != null || linkOf != null || press != null || drag != null;
            }
            if (off || button != 0) return;
            for (NodeView n = hit; n != null; n = n.around()) {
                if (n.inner != null) break;
                if ((n.wants & Wire.FOCUSABLE) == 0) continue;
                // A finger that presses a button does not move the focus to it, as everywhere on Android.
                if (mouse || (n.wants & Wire.WANTS_PRESS) == 0) n.requestFocus();
                break;
            }
        }

        void down(MotionEvent e, int i) {
            // A touch stops what is still moving, and presses nothing.
            for (NodeView s : around) {
                if (!s.scrolling.moving() || mouse) continue;
                s.scrolling.stop();
                letGo();
                takeOver(s);
                return;
            }
            boolean mayScroll = !mouse && drag == null && canScroll();
            if (widget != null) forward(MotionEvent.ACTION_DOWN, e, i);
            if (drag != null) {
                keep();
                point(Events.DOWN, e, i, count(x, y, since, mouse));
            }
            if (press != null) {
                waits = mayScroll;
                if (waits) app.postDelayed(late, tap); else press.setActive(true);
            }
            if (context != null && !mouse && widget == null) app.postDelayed(menu, longPress);
        }

        private boolean canScroll() {
            for (NodeView s : around) if (s.shouldDelayChildPressedState()) return true;
            return false;
        }

        private void showPressed() {
            waits = false;
            if (press != null) press.setActive(true);
        }

        private void openMenu() {
            NodeView n = context;
            letGo();
            float[] at = n.local(x, y);
            float d = app.units.density;
            app.performHapticFeedback(HapticFeedbackConstants.LONG_PRESS);
            n.send(Events.CONTEXT, at[0] / d, at[1] / d, 0, 0, 0, "");
        }

        void move(MotionEvent e, int i) {
            float dx = x - e.getX(i), dy = y - e.getY(i);
            x = e.getX(i);
            y = e.getY(i);
            if (speed != null) track(e, i);
            if (scrolls != null) {
                float[] at = scrolls.local(x, y);
                scrolls.scrolling.drag(dx, dy, at[0], at[1]);
                return;
            }
            float far = Math.max(Math.abs(x - x0), Math.abs(y - y0));
            if (far > slop) {
                app.removeCallbacks(menu);
                if (!mouse && drag == null && !held) {
                    NodeView s = scrollerFor(x0 - x, y0 - y);
                    if (s != null) {
                        letGo();
                        takeOver(s);
                        // It goes on from where the touch became a scroll.
                        dx = beyond(x0 - x);
                        dy = beyond(y0 - y);
                        track(e, i);
                        float[] at = s.local(x, y);
                        s.scrolling.drag(dx, dy, at[0], at[1]);
                        return;
                    }
                }
            }
            if (widget != null) forward(MotionEvent.ACTION_MOVE, e, i);
            if (drag != null) point(Events.MOVE, e, i, 1);
            if (press != null && !waits) press.setActive(over(press));
        }

        /** The innermost node around that scrolls along the way the finger goes. */
        private NodeView scrollerFor(float dx, float dy) {
            boolean across = Math.abs(dx) > Math.abs(dy);
            NodeView any = null;
            for (NodeView s : around) {
                if ((across ? s.scrolling.maxX() : s.scrolling.maxY()) == 0) continue;
                if (s.scrolling.canMove(across ? dx : 0, across ? 0 : dy)) return s;
                if (any == null) any = s;
            }
            return any;
        }

        private float beyond(float way) {
            return Math.signum(way) * Math.max(0, Math.abs(way) - slop);
        }

        private void takeOver(NodeView s) {
            scrolls = s;
            keep();
            speed = VelocityTracker.obtain();
        }

        /** Tells the views around the app that the finger is the app's. */
        private void keep() {
            if (app.getParent() != null) app.getParent().requestDisallowInterceptTouchEvent(true);
        }

        private void track(MotionEvent e, int i) {
            MotionEvent one = single(MotionEvent.ACTION_MOVE, e, i);
            speed.addMovement(one);
            one.recycle();
        }

        void up(MotionEvent e, int i) {
            x = e.getX(i);
            y = e.getY(i);
            app.removeCallbacks(menu);
            if (scrolls != null) {
                track(e, i);
                speed.computeCurrentVelocity(1000, fastest);
                float vx = -speed.getXVelocity(pointer), vy = -speed.getYVelocity(pointer);
                scrolls.scrolling.release(Math.abs(vx) > slowest ? vx : 0, Math.abs(vy) > slowest ? vy : 0);
                end();
                return;
            }
            if (widget != null) forward(MotionEvent.ACTION_UP, e, i);
            if (drag != null) point(Events.UP, e, i, 1);
            if (linkOf != null && linkAt(linkOf, x, y) == link) linkOf.send(Events.LINK, 0, 0, 0, 0, 0, link.url);
            NodeView p = press;
            if (p != null) {
                boolean hit = over(p);
                app.removeCallbacks(late);
                // A quick tap is over before it was shown.
                if (hit) p.setActive(true);
                p.setActive(false);
                if (hit) p.send(Events.PRESS, drag == p ? clicks : count(x, y, e.getEventTime(), mouse), 0, 0, Keys.mods(e.getMetaState()), 0, "");
            }
            end();
        }

        /** Ends whatever it did without doing it. */
        void letGo() {
            app.removeCallbacks(late);
            app.removeCallbacks(menu);
            if (press != null) press.setActive(false);
            if (widget != null) {
                MotionEvent c = MotionEvent.obtain(since, android.os.SystemClock.uptimeMillis(), MotionEvent.ACTION_CANCEL, 0, 0, 0);
                widget.dispatchTouchEvent(c);
                c.recycle();
            }
            if (drag != null) {
                float[] at = drag.local(x, y);
                drag.send(Events.POINTER, at[0] / app.units.density, at[1] / app.units.density, 1, 0, Events.CANCEL | button << 8, "");
            }
            press = drag = context = linkOf = null;
            link = null;
            widget = null;
        }

        void cancel() {
            letGo();
            if (scrolls != null) scrolls.scrolling.release(0, 0);
            end();
        }

        private void end() {
            scrolls = null;
            if (speed != null) speed.recycle();
            speed = null;
        }

        void forget(NodeView n) {
            if (press == n) app.removeCallbacks(late);
            if (context == n) app.removeCallbacks(menu);
            if (press == n) press = null;
            if (drag == n) drag = null;
            if (context == n) context = null;
            if (linkOf == n) linkOf = null;
            if (n.inner != null && widget == n.inner) widget = null;
            if (scrolls == n) scrolls = null;
            around.remove(n);
        }

        private boolean over(NodeView n) {
            float[] at = n.local(x, y);
            float more = mouse ? 0 : app.units.px(SLIP);
            return at[0] >= -more && at[1] >= -more && at[0] < n.getWidth() + more && at[1] < n.getHeight() + more;
        }

        private void point(int phase, MotionEvent e, int i, int clicks) {
            float[] at = drag.local(e.getX(i), e.getY(i));
            float d = app.units.density;
            drag.send(Events.POINTER, at[0] / d, at[1] / d, clicks, Keys.mods(e.getMetaState()), phase | button << 8, "");
        }

        /** Hands the touch to a widget as if there were no other finger. */
        private void forward(int action, MotionEvent e, int i) {
            NodeView n = NodeView.of(widget);
            MotionEvent one = single(action, e, i);
            float[] at = n.local(e.getX(i), e.getY(i));
            one.offsetLocation(at[0] - widget.getLeft() - e.getX(i), at[1] - widget.getTop() - e.getY(i));
            widget.dispatchTouchEvent(one);
            one.recycle();
        }

        private MotionEvent single(int action, MotionEvent e, int i) {
            MotionEvent.PointerProperties[] who = {new MotionEvent.PointerProperties()};
            MotionEvent.PointerCoords[] where = {new MotionEvent.PointerCoords()};
            e.getPointerProperties(i, who[0]);
            e.getPointerCoords(i, where[0]);
            // The event is made with its place on the screen, which it keeps when it is moved.
            float sx = e.getRawX() - e.getX(), sy = e.getRawY() - e.getY();
            where[0].x += sx;
            where[0].y += sy;
            MotionEvent one = MotionEvent.obtain(since, e.getEventTime(), action, 1, who, where, e.getMetaState(), e.getButtonState(),
                    e.getXPrecision(), e.getYPrecision(), e.getDeviceId(), e.getEdgeFlags(), e.getSource(), e.getFlags());
            one.offsetLocation(-sx, -sy);
            return one;
        }
    }

    private static int buttonOf(MotionEvent e) {
        int all = e.getButtonState();
        if ((all & MotionEvent.BUTTON_PRIMARY) != 0) return 0;
        return (all & MotionEvent.BUTTON_SECONDARY) != 0 ? 2 : (all & MotionEvent.BUTTON_TERTIARY) != 0 ? 1 : 0;
    }

    private static boolean isMouse(MotionEvent e) {
        return e.isFromSource(InputDevice.SOURCE_MOUSE);
    }

    private TextBlock.Link linkAt(NodeView n, float x, float y) {
        if (!n.text.hasLinks()) return null;
        float[] at = n.local(x, y);
        android.graphics.Rect in = n.inside();
        return n.text.linkAt(at[0] - in.left, at[1] - in.top, in.width());
    }

    private int count(float x, float y, long at, boolean mouse) {
        float near = app.units.px(mouse ? 5 : 24);
        clicks = at - lastUp < AGAIN_MS && Math.abs(x - lastX) < near && Math.abs(y - lastY) < near ? clicks + 1 : 1;
        lastUp = at;
        lastX = x;
        lastY = y;
        return clicks;
    }

    boolean dispatch(MotionEvent e) {
        int i = e.getActionIndex();
        switch (e.getActionMasked()) {
            case MotionEvent.ACTION_DOWN:
                cancel();
                return begin(e, i);
            case MotionEvent.ACTION_POINTER_DOWN:
                begin(e, i);
                break;
            case MotionEvent.ACTION_MOVE:
                for (int k = 0; k < e.getPointerCount(); k++) {
                    Gesture g = gestures.get(e.getPointerId(k));
                    if (g != null) g.move(e, k);
                }
                break;
            case MotionEvent.ACTION_UP: case MotionEvent.ACTION_POINTER_UP: {
                Gesture g = gestures.get(e.getPointerId(i));
                gestures.remove(e.getPointerId(i));
                if (g != null) g.up(e, i);
                break;
            }
            case MotionEvent.ACTION_CANCEL: cancel(); break;
            default: return false;
        }
        return true;
    }

    private boolean begin(MotionEvent e, int i) {
        NodeView hit = app.at(e.getX(i), e.getY(i));
        app.removeCallbacks(leave);
        if (app.dismissAbove(hit)) return true;
        if (hit == null) return false;
        Gesture g = new Gesture(e, i, hit);
        if (g.button != 0 && g.widget == null && g.drag == null) {
            if (g.button != 2 || g.context == null) return true;
            float[] at = g.context.local(g.x, g.y);
            g.context.send(Events.CONTEXT, at[0] / app.units.density, at[1] / app.units.density, 0, 0, 0, "");
            return true;
        }
        gestures.put(g.pointer, g);
        g.down(e, i);
        return true;
    }

    void cancel() {
        for (int i = 0; i < gestures.size(); i++) gestures.valueAt(i).cancel();
        gestures.clear();
    }

    /** The view is taken away. */
    void end() {
        cancel();
        app.removeCallbacks(leave);
        app.removeCallbacks(again);
        mouse = null;
        over(new ArrayList<>());
        target(null);
    }

    /** A widget asks to keep the finger to itself, or lets go of it. */
    void held(boolean on) {
        for (int i = 0; i < gestures.size(); i++) if (gestures.valueAt(i).widget != null) gestures.valueAt(i).held = on;
    }

    void forget(NodeView n) {
        for (int i = 0; i < gestures.size(); i++) gestures.valueAt(i).forget(n);
        hovered.remove(n);
        if (dropsOn == n) dropsOn = null;
    }

    // ---- hovering ----

    /** The node under the mouse and those around it, innermost first. */
    private List<NodeView> hovered = new ArrayList<>();
    private final Runnable leave = this::leave, again = this::again;
    /** Where the mouse was seen last while it hovers, or null. */
    private float[] mouse;

    private void leave() {
        mouse = null;
        over(new ArrayList<>());
        app.flush();
    }

    /** Things have moved, perhaps from or to under the mouse, which Android only says once that moves itself. */
    void changed() {
        if (mouse == null) return;
        app.removeCallbacks(again);
        app.postOnAnimation(again);
    }

    private void again() {
        if (mouse == null) return;
        over(under(mouse[0], mouse[1]));
        app.flush();
    }

    private List<NodeView> under(float x, float y) {
        List<NodeView> all = new ArrayList<>();
        for (NodeView n = app.at(x, y); n != null; n = n.around()) all.add(n);
        return all;
    }

    boolean hover(MotionEvent e) {
        if (!isMouse(e) && !e.isFromSource(InputDevice.SOURCE_STYLUS)) return false;
        app.removeCallbacks(leave);
        if (e.getActionMasked() == MotionEvent.ACTION_HOVER_EXIT) {
            // Android says so too when a button goes down, but then a touch follows at once.
            app.postDelayed(leave, 50);
            return !hovered.isEmpty();
        }
        mouse = new float[] {e.getX(), e.getY()};
        List<NodeView> now = under(e.getX(), e.getY());
        over(now);
        for (NodeView n : now) {
            if ((n.wants & Wire.WANTS_POINTER) == 0 || n.off()) continue;
            float[] at = n.local(e.getX(), e.getY());
            n.send(Events.POINTER, at[0] / app.units.density, at[1] / app.units.density, 1, Keys.mods(e.getMetaState()), Events.OVER, "");
        }
        return !now.isEmpty();
    }

    private void over(List<NodeView> now) {
        List<NodeView> was = hovered;
        hovered = now;
        for (NodeView n : was) if (!now.contains(n)) n.setHovering(false);
        // Also those that have only come to want it.
        for (int i = now.size() - 1; i >= 0; i--) now.get(i).setHovering(true);
    }

    /** Android's names for the pointers of the look, in its order. */
    private static final int[] ICONS = {0, PointerIcon.TYPE_ARROW, PointerIcon.TYPE_HAND, PointerIcon.TYPE_TEXT, PointerIcon.TYPE_ALL_SCROLL, PointerIcon.TYPE_GRAB,
            PointerIcon.TYPE_GRABBING, PointerIcon.TYPE_NO_DROP, PointerIcon.TYPE_WAIT, PointerIcon.TYPE_WAIT, PointerIcon.TYPE_CROSSHAIR, PointerIcon.TYPE_HELP,
            PointerIcon.TYPE_HORIZONTAL_DOUBLE_ARROW, PointerIcon.TYPE_VERTICAL_DOUBLE_ARROW, PointerIcon.TYPE_TOP_LEFT_DIAGONAL_DOUBLE_ARROW,
            PointerIcon.TYPE_TOP_RIGHT_DIAGONAL_DOUBLE_ARROW, PointerIcon.TYPE_HORIZONTAL_DOUBLE_ARROW, PointerIcon.TYPE_VERTICAL_DOUBLE_ARROW,
            PointerIcon.TYPE_ZOOM_IN, PointerIcon.TYPE_ZOOM_OUT, PointerIcon.TYPE_NULL};

    PointerIcon icon(float x, float y) {
        for (NodeView n = app.at(x, y); n != null; n = n.around()) {
            int c = n.look.cursor;
            if (c > 0 && c < ICONS.length) return PointerIcon.getSystemIcon(app.getContext(), ICONS[c]);
            // Widgets have pointers of their own.
            if (n.inner != null) return PointerIcon.getSystemIcon(app.getContext(), n.field != null || n.text != null ? PointerIcon.TYPE_TEXT : PointerIcon.TYPE_ARROW);
        }
        return null;
    }

    // ---- wheel ----

    boolean wheel(MotionEvent e) {
        if (e.getActionMasked() != MotionEvent.ACTION_SCROLL || !e.isFromSource(InputDevice.SOURCE_CLASS_POINTER)) return false;
        float dx = e.getAxisValue(MotionEvent.AXIS_HSCROLL), dy = -e.getAxisValue(MotionEvent.AXIS_VSCROLL);
        int mods = Keys.mods(e.getMetaState());
        for (NodeView n = app.at(e.getX(), e.getY()); n != null; n = n.around()) {
            if ((n.wants & Wire.WANTS_WHEEL) != 0 && !n.off()) {
                n.send(Events.WHEEL, dx, dy, 0, mods, 0, "");
                return true;
            }
            if (n.scrolling == null) continue;
            boolean turned = mods == Wire.SHIFT && dx == 0;
            float mx = (turned ? dy : dx) * wheelX, my = turned ? 0 : dy * wheelY;
            if (!n.scrolling.canMove(mx, my)) continue;
            n.scrolling.stop();
            n.scrolling.to(n.getScrollX() + mx, n.getScrollY() + my);
            n.showBars();
            changed();
            return true;
        }
        return false;
    }

    // ---- drag and drop ----

    private NodeView dropsOn;

    boolean drag(DragEvent e) {
        switch (e.getAction()) {
            case DragEvent.ACTION_DRAG_STARTED: return true;
            case DragEvent.ACTION_DRAG_LOCATION: target(dropAt(e)); return true;
            case DragEvent.ACTION_DRAG_EXITED: case DragEvent.ACTION_DRAG_ENDED: target(null); return true;
            case DragEvent.ACTION_DROP: {
                NodeView n = dropAt(e);
                target(n);
                dropsOn = null;
                return n != null && drop(n, e);
            }
            default: return false;
        }
    }

    private NodeView dropAt(DragEvent e) {
        NodeView hit = app.at(e.getX(), e.getY());
        // A field takes text itself.
        if (hit != null && hit.field != null) return null;
        for (NodeView n = hit; n != null; n = n.around()) if ((n.wants & Wire.WANTS_DROP) != 0 && !n.off()) return n;
        return null;
    }

    private void target(NodeView n) {
        if (n == dropsOn) return;
        if (dropsOn != null) dropsOn.send(Events.DRAG_OVER, 0);
        dropsOn = n;
        if (n != null) n.send(Events.DRAG_OVER, 1);
    }

    /** Whether it stands for a file of this device, and is not just the address of a page. */
    private static boolean isFile(Uri uri) {
        String s = uri != null ? uri.getScheme() : null;
        return ContentResolver.SCHEME_CONTENT.equals(s) || ContentResolver.SCHEME_FILE.equals(s) || ContentResolver.SCHEME_ANDROID_RESOURCE.equals(s);
    }

    private boolean drop(NodeView n, DragEvent e) {
        ClipData data = e.getClipData();
        if (data == null) return false;
        List<Uri> files = new ArrayList<>();
        StringBuilder text = new StringBuilder();
        for (int i = 0; i < data.getItemCount(); i++) {
            ClipData.Item item = data.getItemAt(i);
            if (isFile(item.getUri())) files.add(item.getUri());
            else if (item.coerceToText(app.getContext()) != null) text.append(text.length() > 0 ? "\n" : "").append(item.coerceToText(app.getContext()));
        }
        if (files.isEmpty()) {
            n.send(Events.DROP_TEXT, 0, 0, 0, 0, 0, text.toString());
            return text.length() > 0;
        }
        Context context = app.getContext();
        Activity activity = Actions.activity(context);
        DragAndDropPermissions leave = activity != null ? activity.requestDragAndDropPermissions(e) : null;
        // Files of other apps have no path, so they are copied to where the app can read them.
        Pictures.worker.execute(() -> {
            String paths = Dropped.copy(context, files);
            if (leave != null) leave.release();
            app.post(() -> {
                if (!paths.isEmpty()) n.send(Events.DROP_FILES, 0, 0, 0, 0, 0, paths);
            });
        });
        return true;
    }
}
