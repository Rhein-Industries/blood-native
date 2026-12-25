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
 *
 * <p>Nodes that want the pointer and nodes that scroll may be inside of each other in any order: a
 * list on a sheet that is dragged, a row in a list that is swiped. A finger that has gone some way
 * goes to the first of them, from the inside out, that can do something with that way. One that is
 * at its end hands the finger on, and gets it back when the finger comes back.
 */
final class Touch {
    /** How far off a pressed node a finger may slip, in points. */
    private static final int SLIP = 20;
    /** Presses that follow each other within this time count as double and so on. */
    private static final int AGAIN_MS = 400;

    private final AppView app;
    private final int slop, longPress, soon, fastest, slowest;
    private final float wheelX, wheelY;
    private final SparseArray<Gesture> gestures = new SparseArray<>();

    private long lastUp = -AGAIN_MS;
    private float lastX, lastY;
    private int clicks;
    private int turns;

    Touch(AppView app) {
        this.app = app;
        ViewConfiguration c = ViewConfiguration.get(app.getContext());
        slop = c.getScaledTouchSlop();
        longPress = ViewConfiguration.getLongPressTimeout();
        soon = ViewConfiguration.getTapTimeout();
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
        final int button, tool;
        /** Where it went down, or from where on it may scroll. */
        float x0, y0;
        final long since;
        float x, y;
        /** The node under the finger and those around it, innermost first. */
        final List<NodeView> chain = new ArrayList<>();
        /** Nodes that get what their name says. */
        NodeView press, drag, context;
        /** Wants the pointer, but only gets the finger once that has gone its way, or was a tap. */
        NodeView tap;
        /** It has heard that the finger is down, as nothing in it scrolls. */
        boolean told;
        /** Text is typed into it after a tap. */
        NodeView typed;
        /** Something disabled is under the finger, which leaves nothing but scrolling. */
        boolean off;
        /** The finger went sideways, and to where {@link #drag} got it, unless it had it from the start. */
        boolean across, handed;
        float fromX, fromY;
        /** The way it went then, along {@link #across}. */
        float way;
        /**
         * The innermost node that hears of fingers, if it does not have them for itself. The core makes drags and long
         * presses of what it hears, and says with {@link #belongs} whose the finger is.
         */
        NodeView hears;
        /** The core has said that the finger may scroll, or that it is a node's alone. */
        boolean free, owned;
        private boolean counted;
        private float lastDx, lastDy;
        TextBlock.Link link;
        NodeView linkOf;
        /** A widget that follows the finger itself. */
        View widget;
        /** The widget does not let a scroll take the finger away. */
        boolean held;
        /** The scrolling node that it moves. */
        NodeView scrolls;
        /** Goes up with each finger that begins to scroll. */
        private int turn;
        VelocityTracker speed;
        /** The press is not shown yet, as the touch may become a scroll. */
        private boolean waits;
        private final Runnable late = this::showPressed, menu = this::openMenu;

        Gesture(MotionEvent e, int i, NodeView hit) {
            pointer = e.getPointerId(i);
            mouse = isMouse(e);
            button = mouse ? buttonOf(e) : 0;
            tool = toolOf(e, i);
            x = x0 = e.getX(i);
            y = y0 = e.getY(i);
            since = e.getEventTime();
            boolean taken = false, inside = false, outside = false;
            for (NodeView n = hit; n != null; n = n.around()) {
                chain.add(n);
                outside |= n.shouldDelayChildPressedState();
            }
            for (NodeView n : chain) {
                if ((n.wants & Wire.DISABLED) != 0 || n.takesPointer()) break;
                if (n.hearsPointer()) {
                    hears = n;
                    break;
                }
            }
            boolean longInside = false;
            for (NodeView n : chain) {
                inside |= n.scrolling != null;
                if ((n.wants & Wire.DISABLED) != 0) {
                    // What is disabled keeps the press from what is around it.
                    off = true;
                    press = drag = context = linkOf = tap = null;
                    told = false;
                    link = null;
                    widget = null;
                }
                if (off) continue;
                longInside |= n.longPress;
                if (context == null && (n.wants & Wire.WANTS_CONTEXT) != 0 && n.field == null && (!longInside || button != 0)) context = n;
                if (taken) continue;
                if (button != 0) {
                    // Other buttons open menus, and are told where the app draws with the pointer. A field has a menu of its own.
                    if (button == 2 && context == n) taken = true;
                    else if (n.field != null || n.text != null && n.inner != null) widget = n.inner;
                    else if (n.takesPointer()) drag = n;
                    taken |= widget != null || drag != null;
                    continue;
                }
                if (n.inner != null && (n.control == null || n.control.live())) widget = n.inner;
                else if (n.text != null && (link = linkAt(n, x, y)) != null) linkOf = n;
                else {
                    if ((n.wants & Wire.WANTS_PRESS) != 0 && n.control == null) press = n;
                    if (n.takesPointer()) {
                        // It waits where the finger may be meant for something else.
                        boolean leaves = n.leaves != 0;
                        if (mouse || !inside && !leaves && !(press == n && outside)) drag = n; else tap = n;
                        told = tap != null && leaves && !inside;
                    }
                }
                taken = widget != null || linkOf != null || press != null || drag != null || tap != null;
            }
            if (off || button != 0) return;
            for (NodeView n = hit; n != null; n = n.around()) {
                if (n.inner != null) break;
                if ((n.wants & Wire.FOCUSABLE) == 0) continue;
                if (n.types()) {
                    typed = n;
                    if (!mouse) break;
                }
                // A finger that presses a button does not move the focus to it, as everywhere on Android.
                if (mouse || (n.wants & Wire.WANTS_PRESS) == 0) n.requestFocus();
                break;
            }
        }

        void down(MotionEvent e, int i) {
            // A touch stops what is still moving, and presses nothing.
            for (NodeView s : chain) {
                if (s.scrolling == null || !s.scrolling.moving() || mouse) continue;
                s.scrolling.stop();
                hears = null;
                letGo();
                takeOver(s);
                return;
            }
            if (hears != null) {
                counted = true;
                say(hears, Events.DOWN, x, y, count(x, y, since, mouse), Keys.mods(e.getMetaState()));
            }
            boolean mayScroll = !mouse && drag == null && (hears != null || canScroll());
            if (widget != null) forward(MotionEvent.ACTION_DOWN, e, i);
            if (drag != null) {
                keep();
                point(Events.DOWN, e, i, count(x, y, since, mouse));
            }
            if (told) tell(tap, Events.DOWN, x, y, count(x, y, since, mouse), e);
            if (press != null) {
                waits = mayScroll;
                if (waits) app.postDelayed(late, soon); else press.setActive(true);
            }
            if (context != null && !mouse && widget == null) app.postDelayed(menu, longPress);
        }

        private boolean canScroll() {
            for (NodeView n : chain) if (n.shouldDelayChildPressedState() || n != press && n.takesPointer()) return true;
            return false;
        }

        private void showPressed() {
            waits = false;
            if (press != null) press.setActive(true);
        }

        private void openMenu() {
            NodeView n = context;
            letGo();
            unheard();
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
            if (dx != 0 || dy != 0) {
                lastDx = dx;
                lastDy = dy;
            }
            if (hears != null) say(hears, Events.MOVE, x, y, 1, Keys.mods(e.getMetaState()));
            if (owned) return;
            if (scrolls != null) {
                follow(e, i, dx, dy);
                return;
            }
            if (handed && !turnsBack(e, i, dx, dy)) return;
            float far = Math.max(Math.abs(x - x0), Math.abs(y - y0));
            if (far > slop && !handed) {
                app.removeCallbacks(menu);
                // It may be a drag of the app's, which the core is about to say.
                if (!free && !mouse && mayDrag()) return;
                if (!mouse && drag == null && !held) {
                    across = Math.abs(x - x0) > Math.abs(y - y0);
                    NodeView n = taker(0, x0 - x, y0 - y, true);
                    if (n == null && told) {
                        // It is no tap, and nobody has a use for it.
                        tell(tap, Events.CANCEL, x, y, 1, e);
                        tap = null;
                        told = false;
                    }
                    if (n != null) {
                        boolean knows = told && n == tap;
                        if (knows) told = false;
                        letGo();
                        // It goes on from where the touch became a scroll.
                        if (takes(n, x0 - x, y0 - y)) hand(n, e, i, x0, y0, !knows);
                        else {
                            takeOver(n);
                            track(e, i);
                            scroll(beyond(x0 - x), beyond(y0 - y));
                        }
                        return;
                    }
                }
            }
            if (widget != null) forward(MotionEvent.ACTION_MOVE, e, i);
            if (drag != null) point(Events.MOVE, e, i, 1);
            if (press != null && !waits) press.setActive(over(press));
        }

        private void scroll(float dx, float dy) {
            float[] at = scrolls.local(x, y);
            scrolls.scrolling.drag(dx, dy, at[0], at[1]);
        }

        /** The finger moves what scrolls. At the end of that, something around or in it may go on. */
        private void follow(MotionEvent e, int i, float dx, float dy) {
            if (another(true)) return;
            if (Math.abs(x - x0) > slop || Math.abs(y - y0) > slop) {
                boolean along = across ? dx != 0 : dy != 0;
                if (along && !can(scrolls, dx, dy)) {
                    int at = chain.indexOf(scrolls);
                    NodeView n = taker(at + 1, dx, dy, false);
                    for (int k = at - 1; n == null && k >= 0; k--) if (can(chain.get(k), dx, dy)) n = chain.get(k);
                    if (n != null) {
                        scrolls.scrolling.release(0, 0);
                        if (takes(n, dx, dy)) {
                            end();
                            hand(n, e, i, x + dx, y + dy, true);
                            return;
                        }
                        scrolls = n;
                    }
                }
            } else if (dx != 0 || dy != 0) {
                across = Math.abs(dx) > Math.abs(dy);
            }
            scroll(dx, dy);
        }

        /** Whether the node scrolls and could go on along the way that the finger takes. */
        private boolean can(NodeView n, float dx, float dy) {
            return n.scrolling != null && n.scrolling.canMove(across ? dx : 0, across ? 0 : dy);
        }

        /** Whether the node wants a finger that goes this way. */
        private boolean takes(NodeView n, float dx, float dy) {
            return n.takesPointer() && (n.leaves & way(across, dx, dy)) == 0 && !off && n.scrolling == null;
        }

        /**
         * The first node from a place in the chain on that has a use for the way of the finger. If there
         * is none, what scrolls along it but is at its end shows that, if {@code gives}.
         */
        private NodeView taker(int from, float dx, float dy, boolean gives) {
            NodeView end = null;
            for (int k = from; k < chain.size(); k++) {
                NodeView n = chain.get(k);
                if (can(n, dx, dy)) return n;
                if (gives && end == null && n.scrolling != null && (across ? n.scrolling.maxX() : n.scrolling.maxY()) > 0) end = n;
                // A widget such as a slider works sideways itself.
                if (!takes(n, dx, dy) || widget != null && across) continue;
                // What is pressed is not dragged where the finger can scroll.
                boolean presses = (n.wants & Wire.WANTS_PRESS) != 0;
                for (int o = k + 1; presses && o < chain.size(); o++) if (can(chain.get(o), dx, dy)) return chain.get(o);
                return n;
            }
            return end;
        }

        /** The node gets the finger from a place on. */
        private void hand(NodeView n, MotionEvent e, int i, float atX, float atY, boolean anew) {
            keep();
            drag = n;
            handed = true;
            fromX = atX;
            fromY = atY;
            way = across ? x - atX : y - atY;
            if (anew) tell(n, Events.DOWN, atX, atY, count(atX, atY, since, mouse), e);
            point(Events.MOVE, e, i, 1);
        }

        /**
         * Gives the finger back to what scrolls inside of the node, once it is back at where the node got it.
         * For the node nothing has happened then. Returns whether it goes on having the finger.
         */
        private boolean turnsBack(MotionEvent e, int i, float dx, float dy) {
            if (drag == null) return false;
            float gone = across ? x - fromX : y - fromY;
            if (gone * way > 0) return true;
            for (NodeView n : chain) {
                if (n == drag) return true;
                if (!can(n, dx, dy)) continue;
                letGo();
                handed = false;
                takeOver(n);
                track(e, i);
                scroll(dx, dy);
                return false;
            }
            return true;
        }

        private float beyond(float way) {
            return Math.signum(way) * Math.max(0, Math.abs(way) - slop);
        }

        /** Whether another finger scrolls the same node, or one that came {@code later}: of several the last one moves it, as elsewhere on Android. */
        private boolean another(boolean later) {
            for (int k = 0; k < gestures.size(); k++) {
                Gesture g = gestures.valueAt(k);
                if (g != this && g.scrolls == scrolls && (!later || g.turn > turn)) return true;
            }
            return false;
        }

        private void takeOver(NodeView s) {
            scrolls = s;
            turn = ++turns;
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
            if (hears != null) say(hears, Events.UP, x, y, 1, Keys.mods(e.getMetaState()));
            hears = null;
            if (owned) {
                end();
                return;
            }
            if (scrolls != null) {
                track(e, i);
                speed.computeCurrentVelocity(1000, fastest);
                float vx = -speed.getXVelocity(pointer), vy = -speed.getYVelocity(pointer);
                if (!another(false)) scrolls.scrolling.release(Math.abs(vx) > slowest ? vx : 0, Math.abs(vy) > slowest ? vy : 0);
                end();
                return;
            }
            if (widget != null) forward(MotionEvent.ACTION_UP, e, i);
            if (drag != null) point(Events.UP, e, i, 1);
            if (tap != null) {
                if (!told) tell(tap, Events.DOWN, x0, y0, count(x, y, since, mouse), e);
                tell(tap, Events.UP, x, y, 1, e);
            }
            if (typed != null) app.typeInto(typed);
            if (linkOf != null && linkAt(linkOf, x, y) == link) linkOf.send(Events.LINK, 0, 0, 0, 0, 0, link.url);
            NodeView p = press;
            if (p != null) {
                boolean hit = over(p);
                app.removeCallbacks(late);
                // A quick tap is over before it was shown.
                if (hit) p.setActive(true);
                p.setActive(false);
                if (hit) {
                    float[] at = p.local(x, y);
                    float d = app.units.density;
                    int times = counted || drag == p || tap == p ? clicks : count(x, y, e.getEventTime(), mouse);
                    p.send(Events.PRESS, times, at[0] / d, at[1] / d, number() + 1, Keys.mods(e.getMetaState()), 0, x / d + Events.BETWEEN + y / d);
                }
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
            // What hears of it further in hears for these, too.
            if (hears != null && (drag != null || tap != null)) unheard();
            if (drag != null) tell(drag, Events.CANCEL, x, y, 1, 0);
            if (told) tell(tap, Events.CANCEL, x, y, 1, 0);
            told = false;
            press = drag = context = linkOf = tap = typed = null;
            link = null;
            widget = null;
        }

        /** The node that hears of the finger hears that this is over. */
        private void unheard() {
            NodeView n = hears;
            hears = null;
            if (n != null) say(n, Events.CANCEL, x, y, 1, 0);
        }

        /** Whether the app has a drag that way for a node under the finger. */
        private boolean mayDrag() {
            int way = way(Math.abs(x - x0) > Math.abs(y - y0), x0 - x, y0 - y);
            for (int k = Math.max(0, chain.indexOf(hears)); hears != null && k < chain.size() && !chain.get(k).takesPointer(); k++) {
                if (chain.get(k).hearsPointer() && (chain.get(k).ways & way) != 0) return true;
            }
            return false;
        }

        /** The core says whose the finger is: the node's alone, or with 0 whoever's can scroll with it. */
        void belongs(long node) {
            if (hears == null) return;
            if (node != 0) {
                if (owned) return;
                owned = true;
                free = false;
                NodeView n = hears;
                // This has nothing to do with what the node hears.
                hears = null;
                drag = tap = null;
                told = false;
                letGo();
                hears = n;
                if (scrolls != null) scrolls.scrolling.release(0, 0);
                end();
                keep();
                return;
            }
            boolean gone = owned || Math.max(Math.abs(x - x0), Math.abs(y - y0)) > slop;
            free = true;
            if (owned) handed = false;
            owned = false;
            if (!gone || scrolls != null) return;
            // It scrolls from here, with the next step.
            boolean aside = Math.abs(x - x0) > Math.abs(y - y0);
            if (lastDx != 0 || lastDy != 0) aside = Math.abs(lastDx) > Math.abs(lastDy);
            x0 = x + (aside ? Math.signum(lastDx) * slop : 0);
            y0 = y + (aside ? 0 : Math.signum(lastDy) * slop);
        }

        void cancel() {
            letGo();
            unheard();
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
            if (tap == n) {
                tap = null;
                told = false;
            }
            if (typed == n) typed = null;
            if (n.inner != null && widget == n.inner) widget = null;
            if (scrolls == n) scrolls = null;
            chain.remove(n);
            if (hears == n) hears = chain.isEmpty() ? null : chain.get(0);
        }

        private boolean over(NodeView n) {
            float[] at = n.local(x, y);
            float more = mouse ? 0 : app.units.px(SLIP);
            return at[0] >= -more && at[1] >= -more && at[0] < n.getWidth() + more && at[1] < n.getHeight() + more;
        }

        private void point(int phase, MotionEvent e, int i, int clicks) {
            tell(drag, phase, e.getX(i), e.getY(i), clicks, e);
        }

        private void tell(NodeView n, int phase, float x, float y, int clicks, MotionEvent e) {
            tell(n, phase, x, y, clicks, Keys.mods(e.getMetaState()));
        }

        private void tell(NodeView n, int phase, float x, float y, int clicks, int mods) {
            if (hears == null) say(n, phase, x, y, clicks, mods);
        }

        private void say(NodeView n, int phase, float x, float y, int clicks, int mods) {
            place(n, phase | button << 8 | tool << 16 | (phase == Events.DOWN || phase == Events.MOVE ? 1 << button << 24 : 0), x, y, clicks, number(), mods);
        }

        int number() { return mouse ? 0 : pointer + 1; }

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

    /** The way of a finger that scrolls so far. */
    private static int way(boolean across, float dx, float dy) {
        return across ? dx > 0 ? Wire.LEFT : Wire.RIGHT : dy > 0 ? Wire.UP : Wire.DOWN;
    }

    private static int toolOf(MotionEvent e, int i) {
        switch (e.getToolType(i)) {
            case MotionEvent.TOOL_TYPE_STYLUS: return 2;
            case MotionEvent.TOOL_TYPE_ERASER: return 3;
            default: return isMouse(e) ? 0 : 1;
        }
    }

    /** Tells a node of a pointer, whose place is given in the app's view, in pixels. */
    private void place(NodeView n, int code, float x, float y, int clicks, int number, int mods) {
        float[] at = n.local(x, y);
        float d = app.units.density;
        n.send(Events.POINTER, at[0] / d, at[1] / d, clicks, number, mods, code, x / d + Events.BETWEEN + y / d);
    }

    /** What the core says of a finger that it was told of by its number. */
    void belongs(int finger, long node) {
        for (int i = 0; i < gestures.size(); i++) if (gestures.valueAt(i).number() == finger) gestures.valueAt(i).belongs(node);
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
            if (g.button == 2 && g.context != null) {
                float[] at = g.context.local(g.x, g.y);
                g.context.send(Events.CONTEXT, at[0] / app.units.density, at[1] / app.units.density, 0, 0, 0, "");
            }
            if (g.hears == null) return true;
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
            place(n, Events.OVER | toolOf(e, 0) << 16, e.getX(), e.getY(), 1, 0, Keys.mods(e.getMetaState()));
            break;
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
        float[] at = n.local(e.getX(), e.getY());
        float x = at[0] / app.units.density, y = at[1] / app.units.density;
        if (files.isEmpty()) {
            n.send(Events.DROP_TEXT, x, y, 0, 0, 0, text.toString());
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
                if (!paths.isEmpty()) n.send(Events.DROP_FILES, x, y, 0, 0, 0, paths);
            });
        });
        return true;
    }
}
