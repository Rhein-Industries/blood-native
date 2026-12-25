// Ported from nsh crates/nsh-platform-android/java/com/longbridge/nsh/ScrollKeys.java (Apache-2.0,
// Copyright 2026 Longbridge), changed.
package blood.host;

import android.graphics.Canvas;
import android.view.animation.DecelerateInterpolator;
import android.widget.EdgeEffect;
import android.widget.OverScroller;

/** How far a scrolling node is scrolled: by a finger and its momentum, by a wheel, or by the app. */
final class Scrolling {
    private static final int GLIDE_MS = 250;

    private final NodeView node;
    private final OverScroller fling, glide;
    private final EdgeEffect left, top, right, bottom;
    /** Whether the content may move sideways and up and down, and whether that is shown. */
    private boolean across, down;
    /** The size of the content from the outer corner of the node on, in points. */
    private float extentW, extentH;
    /** What a finger went beyond whole pixels. A slow one goes less than a pixel at a time. */
    private float restX, restY;

    Scrolling(NodeView node) {
        this.node = node;
        fling = new OverScroller(node.getContext());
        glide = new OverScroller(node.getContext(), new DecelerateInterpolator(1.5f));
        left = new EdgeEffect(node.getContext());
        top = new EdgeEffect(node.getContext());
        right = new EdgeEffect(node.getContext());
        bottom = new EdgeEffect(node.getContext());
        node.setVerticalFadingEdgeEnabled(false);
        node.setHorizontalFadingEdgeEnabled(false);
        node.setOverScrollMode(android.view.View.OVER_SCROLL_IF_CONTENT_SCROLLS);
    }

    void show(byte[] content) {
        Wire in = new Wire(content);
        across = in.flag();
        down = in.flag();
        boolean bars = in.flag();
        node.setHorizontalScrollBarEnabled(across && bars);
        node.setVerticalScrollBarEnabled(down && bars);
    }

    void setExtent(float w, float h) {
        extentW = w;
        extentH = h;
    }

    // ---- range, in pixels ----

    int maxX() {
        return across ? Math.max(0, Math.round((extentW - node.frame[2] + node.look.border[1]) * node.app.units.density)) : 0;
    }

    int maxY() {
        return down ? Math.max(0, Math.round((extentH - node.frame[3] + node.look.border[2]) * node.app.units.density)) : 0;
    }

    /** Whether it could move by this much, sideways or up and down. */
    boolean canMove(float dx, float dy) {
        int x = node.getScrollX(), y = node.getScrollY();
        return dx < 0 && x > 0 || dx > 0 && x < maxX() || dy < 0 && y > 0 || dy > 0 && y < maxY();
    }

    // ---- moving ----

    /** Goes to a place as far as the content reaches. */
    void to(float x, float y) {
        int tx = Math.min(Math.max(Math.round(x), 0), maxX()), ty = Math.min(Math.max(Math.round(y), 0), maxY());
        if (tx == node.getScrollX() && ty == node.getScrollY()) return;
        node.scrollTo(tx, ty);
    }

    void stop() {
        restX = restY = 0;
        fling.abortAnimation();
        glide.abortAnimation();
    }

    /** Whether it moves on its own. */
    boolean moving() {
        return !fling.isFinished() || !glide.isFinished();
    }

    void glideTo(float x, float y) {
        stop();
        int tx = Math.min(Math.max(Math.round(x), 0), maxX()), ty = Math.min(Math.max(Math.round(y), 0), maxY());
        glide.startScroll(node.getScrollX(), node.getScrollY(), tx - node.getScrollX(), ty - node.getScrollY(), GLIDE_MS);
        node.postInvalidateOnAnimation();
    }

    /** Points that an arrow key scrolls, and the part of a page that the page keys do. */
    private static final int LINE = 40;
    private static final float PAGE = 0.875f;

    /** Scrolls with a key. Returns whether that moves anything. */
    boolean key(String key, boolean shift, boolean smooth) {
        float line = LINE * node.app.units.density, page = Math.max(node.getHeight() * PAGE, line);
        boolean on = !glide.isFinished();
        // Keys that follow each other fast add up.
        int x0 = on ? glide.getFinalX() : node.getScrollX(), y0 = on ? glide.getFinalY() : node.getScrollY();
        float x = x0, y = y0;
        switch (key) {
            case "ArrowUp": y -= line; break;
            case "ArrowDown": y += line; break;
            case "ArrowLeft": x -= line; break;
            case "ArrowRight": x += line; break;
            case "PageUp": y -= page; break;
            case "PageDown": y += page; break;
            case " ": y += shift ? -page : page; break;
            case "Home": y = 0; break;
            case "End": y = maxY(); break;
            default: return false;
        }
        if (Math.min(Math.max(Math.round(x), 0), maxX()) == x0 && Math.min(Math.max(Math.round(y), 0), maxY()) == y0) return false;
        if (smooth) {
            glideTo(x, y);
        } else {
            stop();
            to(x, y);
        }
        awaken();
        return true;
    }

    /** Follows a finger. Beyond the end the edge gives way, as everywhere on Android. */
    void drag(float dx, float dy, float atX, float atY) {
        float x = node.getScrollX() + restX + dx, y = node.getScrollY() + restY + dy;
        int w = Math.max(node.getWidth(), 1), h = Math.max(node.getHeight(), 1), mx = maxX(), my = maxY();
        to(x, y);
        restX = x > 0 && x < mx ? x - node.getScrollX() : 0;
        restY = y > 0 && y < my ? y - node.getScrollY() : 0;
        if (mx > 0 && x < 0) left.onPull(-x / w, 1 - atY / h);
        if (mx > 0 && x > mx) right.onPull((x - mx) / w, atY / h);
        if (my > 0 && y < 0) top.onPull(-y / h, atX / w);
        if (my > 0 && y > my) bottom.onPull((y - my) / h, 1 - atX / w);
        if (pulled()) node.postInvalidateOnAnimation();
        awaken();
    }

    /** The finger is gone and had this speed, in pixels a second. */
    void release(float vx, float vy) {
        restX = restY = 0;
        left.onRelease();
        top.onRelease();
        right.onRelease();
        bottom.onRelease();
        if (maxX() == 0) vx = 0;
        if (maxY() == 0) vy = 0;
        if (vx != 0 || vy != 0) fling.fling(node.getScrollX(), node.getScrollY(), Math.round(vx), Math.round(vy), 0, maxX(), 0, maxY());
        node.postInvalidateOnAnimation();
    }

    /** Called before each drawing. */
    void step() {
        OverScroller s = !fling.isFinished() ? fling : glide;
        if (!s.computeScrollOffset()) return;
        int x = s.getCurrX(), y = s.getCurrY(), wasX = node.getScrollX(), wasY = node.getScrollY();
        to(x, y);
        if (s == fling) {
            int speed = (int) s.getCurrVelocity();
            if (wasX > 0 && x <= 0) left.onAbsorb(speed);
            if (wasX < maxX() && x >= maxX()) right.onAbsorb(speed);
            if (wasY > 0 && y <= 0) top.onAbsorb(speed);
            if (wasY < maxY() && y >= maxY()) bottom.onAbsorb(speed);
        }
        awaken();
        if (!s.isFinished()) node.postInvalidateOnAnimation();
    }

    private void awaken() {
        node.showBars();
    }

    private boolean pulled() {
        return !left.isFinished() || !top.isFinished() || !right.isFinished() || !bottom.isFinished();
    }

    /** Draws edges that give way, on a canvas that starts at the node's corner. */
    void drawEdges(Canvas canvas) {
        if (!pulled()) return;
        int w = node.getWidth(), h = node.getHeight();
        boolean more = edge(canvas, top, w, h, 0, 0, 0);
        more |= edge(canvas, right, h, w, 90, w, 0);
        more |= edge(canvas, bottom, w, h, 180, w, h);
        more |= edge(canvas, left, h, w, 270, 0, h);
        if (more) node.postInvalidateOnAnimation();
    }

    private static boolean edge(Canvas canvas, EdgeEffect e, int along, int deep, float turn, float x, float y) {
        if (e.isFinished()) return false;
        canvas.save();
        canvas.translate(x, y);
        canvas.rotate(turn);
        e.setSize(along, deep);
        boolean more = e.draw(canvas);
        canvas.restore();
        return more;
    }
}
