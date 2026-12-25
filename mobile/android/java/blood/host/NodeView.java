package blood.host;

import android.annotation.SuppressLint;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Matrix;
import android.graphics.Paint;
import android.graphics.Rect;
import android.graphics.RectF;
import android.graphics.drawable.Drawable;
import android.util.Size;
import android.view.View;
import android.view.ViewGroup;
import android.view.ViewParent;
import android.view.accessibility.AccessibilityEvent;
import android.view.inputmethod.EditorInfo;
import android.view.inputmethod.InputConnection;
import android.widget.TextView;

/**
 * The view of one node. The core has decided on its place and its children's, so it does not ask
 * for sizes: it draws the node's look and content, and holds one of Android's widgets if the node
 * is a field, a control or a text to select from.
 */
@SuppressLint("ViewConstructor")
final class NodeView extends ViewGroup {
    final AppView app;
    final long id;
    final int kind, layer;
    int wants;
    /** The ways that the app may drag it, and those that it leaves a finger to what scrolls around it. */
    int ways, leaves;
    /** It hears of fingers without having them for itself, and holding it down is a long press of the app's. */
    boolean shares, longPress;
    /** How far beyond its edges it takes fingers, in pixels: top, right, bottom, left. */
    private float[] slop = new float[4];
    /** What of it can be pointed at: 0 as usual, or one of {@code Wire.FINDS_*}. */
    private int finds;
    /** x and y in the node around it, width and height, in points; the outer edge of the border. */
    final float[] frame = new float[4];
    /** Top, right, bottom, left, in points. */
    private float[] pad = new float[4];
    Look look = new Look();
    final Access access;

    private byte[] content;
    TextBlock text;
    private Pictures.Picture picture;
    private Drawable image;
    private Size imageSize;
    private boolean layered;
    /** One object, so that a drawing waits only once for an image. */
    private final Runnable redraw = this::invalidate;

    /** The widget, which stands below the children. */
    View inner;
    FieldBox field;
    ControlBox control;
    final Scrolling scrolling;

    /** The node is gone, and nothing more is heard of it. */
    boolean dead;
    /** Pressed, and the focus as last told the app. */
    boolean active, focused;
    /** Behind a dialog, where a screen reader does not go. */
    boolean shut;

    NodeView(AppView app, long id, int kind, int layer, int role) {
        // Only a style with scroll bars makes a view that can have them.
        super(app.units.context, null, kind == Wire.SCROLL ? android.R.attr.scrollViewStyle : 0);
        this.app = app;
        this.id = id;
        this.kind = kind;
        this.layer = layer;
        setWillNotDraw(false);
        setClipChildren(false);
        setClipToPadding(false);
        setPadding(0, 0, 0, 0);
        setFocusable(false);
        // The app shows the focus itself.
        setDefaultFocusHighlightEnabled(false);
        setMotionEventSplittingEnabled(true);
        scrolling = kind == Wire.SCROLL ? new Scrolling(this) : null;
        access = new Access(this, role);
        access.apply();
    }

    /** The node around it, or null for the window's own and for overlays. */
    NodeView around() {
        return getParent() instanceof NodeView ? (NodeView) getParent() : null;
    }

    /** Does something with every node inside of this one. */
    void eachInside(java.util.function.Consumer<NodeView> then) {
        for (int i = firstChild(); i < getChildCount(); i++) {
            NodeView n = (NodeView) getChildAt(i);
            then.accept(n);
            n.eachInside(then);
        }
    }

    /** The node that a view belongs to: itself, or the one around a widget. */
    static NodeView of(View v) {
        for (Object at = v; at instanceof View; at = ((View) at).getParent()) if (at instanceof NodeView) return (NodeView) at;
        return null;
    }

    /** Whether the node or one around it is disabled. */
    boolean off() {
        for (NodeView n = this; n != null; n = n.around()) if ((n.wants & Wire.DISABLED) != 0) return true;
        return false;
    }

    // ---- telling the app ----

    void send(int kind, double a, double b, double c, int mods, int code, String text) {
        send(kind, a, b, c, 0, mods, code, text);
    }

    void send(int kind, double a, double b, double c, double d, int mods, int code, String text) {
        if (!dead) app.push(kind, id, a, b, c, d, mods, code, text);
    }

    void send(int kind) {
        send(kind, 0, 0, 0, 0, 0, "");
    }

    void send(int kind, double a) {
        send(kind, a, 0, 0, 0, 0, "");
    }

    /** Asks for the menu at a place in the node, in points. */
    void askContext(float x, float y) {
        send(Events.CONTEXT, x, y, 0, 0, 0, "");
    }

    /** Whether a press on the node is for the app, and not for a widget. */
    boolean presses() {
        return control == null && field == null && (wants & Wire.WANTS_PRESS) != 0 && !off();
    }

    /** Presses it without a finger. */
    void press() {
        if (presses()) send(Events.PRESS, 1);
    }

    /** Whether the node or one around it works with keys itself. */
    boolean keepsKeys() {
        for (NodeView n = this; n != null; n = n.around()) if ((n.wants & Wire.WANTS_KEYS) != 0) return true;
        return false;
    }

    /** Whether it is an overlay that keeps the user from everything below it. */
    boolean isModal() {
        return layer > 0 && (wants & Wire.MODAL) != 0;
    }

    void setActive(boolean on) {
        if (active == on) return;
        active = on;
        if ((wants & Wire.WANTS_ACTIVE) != 0) send(Events.ACTIVE, on ? 1 : 0);
    }

    private boolean hovering;

    // ---- typing into a node that draws itself ----

    /** Where the app says that the cursor is, in pixels from the corner of the node on, or null. */
    RectF typesAt;
    /** What the keyboard types with, while the node has the focus. */
    Typing typing;

    /** Whether text is typed into the node although it is no field of Android's. */
    boolean types() {
        return (wants & Wire.WANTS_TEXT) != 0 && field == null && !off();
    }

    @Override public boolean onCheckIsTextEditor() {
        return types();
    }

    @Override public InputConnection onCreateInputConnection(EditorInfo info) {
        typing = types() ? new Typing(this, info) : null;
        return typing;
    }

    void typeAt(float x, float y, float w, float h) {
        Units u = app.units;
        typesAt = new RectF(u.px(x), u.px(y), u.px(x + w), u.px(y + h));
        if (typing != null) typing.moved();
    }

    void setHovering(boolean on) {
        if (hovering == on || on && (wants & Wire.WANTS_HOVER) == 0) return;
        hovering = on;
        send(Events.HOVER, on ? 1 : 0);
    }

    void focusChanged(boolean on) {
        if (dead || on == focused) return;
        focused = on;
        if (!on) app.letSpaceGo();
        tellFocus();
    }

    private void tellFocus() {
        // A field always shows where one types.
        if ((wants & Wire.WANTS_FOCUS) != 0) send(Events.FOCUS, focused ? 1 : 0, focused && (field != null || app.focusShows()) ? 1 : 0, 0, 0, 0, "");
    }

    /** Whether the focus is to be seen has changed while this node has it. */
    void focusShown() {
        if (focused && field == null) tellFocus();
    }

    @Override protected void onFocusChanged(boolean on, int direction, Rect from) {
        super.onFocusChanged(on, direction, from);
        // What was being composed is typed, as nobody can go on with it.
        if (!on && typing != null && !dead) typing.finishComposingText();
        focusChanged(on);
        if (!on && typing != null) {
            typing = null;
            app.hideKeyboard();
        }
    }

    // ---- what the core sets ----

    void setWants(int wants) {
        boolean wasOff = (this.wants & Wire.DISABLED) != 0, typed = types();
        int added = wants & ~this.wants;
        this.wants = wants;
        if (isFocused() && types() != typed) app.typingChanged(this);
        if ((added & Wire.WANTS_LOAD) != 0 && loaded != null) send(Events.LOADED, loaded ? 1 : 0);
        boolean focusable = (wants & Wire.FOCUSABLE) != 0 && inner == null && !off();
        setFocusable(focusable);
        // Also while the user works with a finger: whether a touch gives the focus is up to Touch.
        setFocusableInTouchMode(focusable);
        if (wasOff != ((wants & Wire.DISABLED) != 0)) tellOff();
        access.apply();
    }

    /** Android does not disable what a disabled view holds. */
    void tellOff() {
        boolean off = off();
        setEnabled(!off);
        if (inner != null) inner.setEnabled(!off);
        if (off && isFocused()) clearFocus();
        for (int i = 0; i < getChildCount(); i++) if (getChildAt(i) instanceof NodeView) ((NodeView) getChildAt(i)).tellOff();
    }

    void setFingers(Wire in) {
        float[] far = in.floats(4);
        for (int i = 0; i < 4; i++) far[i] = Math.max(0, far[i] * app.units.density);
        int all = in.u8();
        boolean own = in.flag(), held = in.f32() > 0;
        finds = in.u8();
        slop = far;
        ways = all & 15;
        leaves = all >> 4;
        shares = !own;
        longPress = held;
    }

    /** Whether it wants fingers for itself, or only hears of them. */
    boolean takesPointer() { return (wants & Wire.WANTS_POINTER) != 0 && !shares; }
    boolean hearsPointer() { return (wants & Wire.WANTS_POINTER) != 0 && shares; }

    void setFrame(float[] to, float[] pad) {
        boolean moved = !java.util.Arrays.equals(to, frame);
        boolean ease = moved && (look.animate & Look.FRAME) != 0 && canEase();
        Look at = shown();
        float[] from = shownFrame();
        System.arraycopy(to, 0, frame, 0, 4);
        this.pad = pad;
        if (ease) easeFrom(at, from);
        app.moved(this);
        invalidate();
    }

    void setLook(Look to) {
        Look at = shown();
        float[] from = shownFrame();
        boolean ease = to.ms > 0 && canEase(), bordered = !java.util.Arrays.equals(to.border, look.border);
        look = to;
        if (ease) easeFrom(at, from); else rest();
        setVisibility(to.hidden ? INVISIBLE : VISIBLE);
        if (bordered || !ease) app.moved(this);
        refresh();
    }

    void setExtent(float w, float h) {
        if (scrolling == null) return;
        scrolling.setExtent(w, h);
        app.moved(this);
    }

    void setContent(byte[] bytes) {
        content = bytes;
        switch (kind) {
            case Wire.TEXT: {
                text = TextBlock.of(bytes, app.units, app.rtl);
                if (text.selectable) {
                    if (!(inner instanceof SelectBox)) setInner(new SelectBox(app.units.context));
                    ((SelectBox) inner).show(text);
                } else if (inner != null) {
                    setInner(null);
                }
                access.apply();
                break;
            }
            case Wire.IMAGE: showImage(); break;
            case Wire.CANVAS:
                // Only what can be read as a whole is drawn.
                content = null;
                layered = Drawing.layered(bytes);
                content = bytes;
                break;
            case Wire.INPUT:
                if (field == null) {
                    field = new FieldBox(this, app.units.context);
                    setInner(field);
                }
                field.show(bytes, app.units);
                break;
            case Wire.CONTROL: {
                int k = ControlBox.kindOf(bytes);
                if (control == null || control.kind != k) {
                    control = new ControlBox(k, this, app.units.context);
                    setInner(control.view);
                }
                control.show(bytes);
                break;
            }
            case Wire.SCROLL: scrolling.show(bytes); break;
            default: break;
        }
        invalidate();
    }

    private void setInner(View v) {
        if (inner != null) removeView(inner);
        inner = v;
        if (v != null) {
            v.setEnabled(!off());
            v.setLayoutDirection(app.rtl ? LAYOUT_DIRECTION_RTL : LAYOUT_DIRECTION_LTR);
            if (v != field) v.setOnFocusChangeListener((w, on) -> focusChanged(on));
            addView(v, 0);
        }
        setWants(wants);
        app.moved(this);
    }

    /** Children come after the widget. */
    int firstChild() {
        return inner != null ? 1 : 0;
    }

    /** Whether the tab key stops here. */
    boolean isStop() {
        if (off()) return false;
        if (field != null || control != null && control.live()) return true;
        return (wants & Wire.FOCUSABLE) != 0 && (wants & Wire.TAB_STOP) != 0;
    }

    /** Moves a child without taking it out of the window, which would end its focus. */
    void reorder(NodeView child, java.util.function.IntSupplier to) {
        LayoutParams params = child.getLayoutParams();
        detachViewFromParent(child);
        attachViewToParent(child, to.getAsInt(), params);
        invalidate();
    }

    private void showImage() {
        Pictures.Picture p = new Pictures.Picture(content);
        boolean same = picture != null && picture.uri.equals(p.uri);
        picture = p;
        if (same) return;
        image = null;
        loaded = null;
        imageSize = Pictures.size(app.units.context, p.uri);
        if (imageSize.getWidth() == 0) {
            loaded(false);
            return;
        }
        Pictures.load(app.units.context, p.uri, d -> {
            if (dead || picture == null || !picture.uri.equals(p.uri)) return;
            image = d;
            if (d != null) {
                d.setCallback(this);
                Pictures.move(d, seen);
            }
            loaded(d != null);
            invalidate();
        });
    }

    /** Whether the picture can be shown, or null while that is not known. */
    private Boolean loaded;

    private void loaded(boolean on) {
        loaded = on;
        if ((wants & Wire.WANTS_LOAD) != 0) send(Events.LOADED, on ? 1 : 0);
    }

    @Override protected boolean verifyDrawable(Drawable d) {
        return d == image || super.verifyDrawable(d);
    }

    /** Whether the node can be seen, as far as Android knows. */
    private boolean seen;

    @Override public void onVisibilityAggregated(boolean on) {
        super.onVisibilityAggregated(on);
        seen = on;
        Pictures.move(image, on);
    }

    /** A moving image asks for its next picture. */
    @Override public void invalidateDrawable(Drawable d) {
        if (d == image) invalidate(); else super.invalidateDrawable(d);
    }

    // ---- easing ----

    private Look from;
    private float[] fromFrame;
    private long since;
    private float progress;
    private boolean easing;

    private final Runnable ease = this::easeOn;

    /** The look on screen, which may be on its way to {@link #look}. */
    Look shown() {
        return easing ? look.between(from, progress) : look;
    }

    private float[] shownFrame() {
        if (!easing || (look.animate & Look.FRAME) == 0) return frame.clone();
        float[] f = new float[4];
        for (int i = 0; i < 4; i++) f[i] = fromFrame[i] + (frame[i] - fromFrame[i]) * progress;
        return f;
    }

    private boolean canEase() {
        // What has not been shown yet has nothing to start from.
        return look.ms >= 0 && isAttachedToWindow() && isLaidOut() && frame[2] > 0 && app.animates();
    }

    /** Starts from what is on screen, so a change that is interrupted turns around where it is. */
    private void easeFrom(Look at, float[] frame) {
        rest();
        if (look.ms <= 0) return;
        from = at;
        fromFrame = frame;
        since = android.os.SystemClock.uptimeMillis();
        progress = 0;
        easing = true;
        postOnAnimation(ease);
    }

    private void rest() {
        easing = false;
        from = null;
        fromFrame = null;
        removeCallbacks(ease);
    }

    private void easeOn() {
        if (!easing) return;
        float t = (android.os.SystemClock.uptimeMillis() - since - look.delay) / look.ms;
        if (t >= 1) rest();
        else {
            progress = Ease.at(look.easing, t);
            postOnAnimation(ease);
        }
        if ((look.animate & Look.FRAME) != 0) place();
        refresh();
    }

    // ---- layout ----

    /** Puts the view where its frame says, and all that it holds. */
    void place() {
        float[] f = shownFrame();
        float x = around() == null ? app.originX() : 0, y = around() == null ? app.originY() : 0;
        Units u = app.units;
        int left = Math.round(x) + u.edge(f[0]), top = Math.round(y) + u.edge(f[1]);
        int right = Math.max(left, Math.round(x) + u.edge(f[0] + f[2])), bottom = Math.max(top, Math.round(y) + u.edge(f[1] + f[3]));
        measure(MeasureSpec.makeMeasureSpec(right - left, MeasureSpec.EXACTLY), MeasureSpec.makeMeasureSpec(bottom - top, MeasureSpec.EXACTLY));
        layout(left, top, right, bottom);
        transform();
        if (scrolling != null && !scrolling.moving()) scrolling.to(getScrollX(), getScrollY());
    }

    @Override protected void onMeasure(int w, int h) {
        setMeasuredDimension(MeasureSpec.getSize(w), MeasureSpec.getSize(h));
    }

    @Override protected void onLayout(boolean changed, int l, int t, int r, int b) {
        for (int i = 0; i < getChildCount(); i++) if (getChildAt(i) instanceof NodeView) ((NodeView) getChildAt(i)).place();
        if (inner == null) return;
        Rect in = inside();
        int w = Math.max(in.width(), 0), h = Math.max(in.height(), 0), lift = 0;
        // A widget that needs more height than there is stays in the middle.
        inner.measure(MeasureSpec.makeMeasureSpec(w, MeasureSpec.EXACTLY), MeasureSpec.makeMeasureSpec(0, MeasureSpec.UNSPECIFIED));
        int need = inner.getMeasuredHeight();
        boolean grows = kind == Wire.TEXT || field != null && field.isMultiline();
        if (need > h && !grows) {
            lift = (need - h) / 2;
            h = need;
        }
        int x = in.left;
        if (control != null && control.kind == ControlBox.SWITCH) {
            // Android would put it at the end of a wide box, for a label before it.
            inner.measure(MeasureSpec.makeMeasureSpec(0, MeasureSpec.UNSPECIFIED), MeasureSpec.makeMeasureSpec(h, MeasureSpec.EXACTLY));
            int own = Math.min(inner.getMeasuredWidth(), w);
            if (app.rtl) x += w - own;
            w = own;
        }
        inner.measure(MeasureSpec.makeMeasureSpec(w, MeasureSpec.EXACTLY), MeasureSpec.makeMeasureSpec(h, MeasureSpec.EXACTLY));
        inner.layout(x, in.top - lift, x + w, in.top - lift + h);
    }

    /** What is inside the border and the padding, in pixels. */
    Rect inside() {
        Units u = app.units;
        float[] b = look.border;
        return new Rect(u.edge(b[3] + pad[3]), u.edge(b[0] + pad[0]), getWidth() - u.edge(b[1] + pad[1]), getHeight() - u.edge(b[2] + pad[2]));
    }

    private void transform() {
        Look l = shown();
        float[] t = l.transform;
        Matrix was = new Matrix(getMatrix());
        if (!l.transformed() && was.isIdentity()) return;
        Units u = app.units;
        app.turning = true;
        try {
            setPivotX(getWidth() * t[7]);
            setPivotY(getHeight() * t[8]);
            setTranslationX(u.px(t[0]));
            setTranslationY(u.px(t[1]));
            setRotation(t[4]);
            // Views cannot be skewed. The scale comes after the skew, so then both are done when drawing.
            setScaleX(l.skewed() ? 1 : scale(t[2]));
            setScaleY(l.skewed() ? 1 : scale(t[3]));
        } finally {
            app.turning = false;
        }
        if (!app.isRead() || was.equals(getMatrix())) return;
        removeCallbacks(rests);
        postDelayed(rests, 200);
    }

    /** Tells a screen reader of a new place once the node stays there. Android would tell it of each frame on the way. */
    private final Runnable rests = () -> {
        ViewParent p = getParent();
        if (p != null && isAttachedToWindow()) p.notifySubtreeAccessibilityStateChanged(this, this, AccessibilityEvent.CONTENT_CHANGE_TYPE_SUBTREE);
    };

    @Override public void notifySubtreeAccessibilityStateChanged(View child, View source, int change) {
        if (app == null || !app.turning) super.notifySubtreeAccessibilityStateChanged(child, source, change);
    }

    /** None while it turns, as Android would tell that one and not the parent. */
    @Override public ViewParent getParentForAccessibility() {
        return app != null && app.turning ? null : super.getParentForAccessibility();
    }

    /** A scale of zero could not be turned back to find what is under a finger. */
    private static float scale(float s) {
        return s == 0 ? 0.0001f : s;
    }

    /** Skew and scale around the origin, for a skewed node. */
    private Matrix skew(Look l) {
        float[] t = l.transform;
        float ox = getWidth() * t[7], oy = getHeight() * t[8];
        Matrix m = new Matrix();
        m.setTranslate(-ox, -oy);
        m.postScale(scale(t[2]), scale(t[3]));
        Matrix s = new Matrix();
        s.setValues(new float[] {1, (float) Math.tan(Math.toRadians(t[5])), 0, (float) Math.tan(Math.toRadians(t[6])), 1, 0, 0, 0, 1});
        m.postConcat(s);
        m.postTranslate(ox, oy);
        return m;
    }

    /** From this node to the one around it, in pixels, without the other's scrolling. */
    Matrix toOuter() {
        Matrix m = new Matrix();
        Look l = shown();
        if (l.skewed()) m.set(skew(l));
        m.postConcat(getMatrix());
        m.postTranslate(getLeft(), getTop());
        return m;
    }

    private void refresh() {
        transform();
        invalidate();
    }

    // ---- finding ----

    boolean clips() {
        return look.clip || kind == Wire.SCROLL;
    }

    /** The topmost node at a place given in the coordinates of the node around it, or null. */
    NodeView at(float x, float y) {
        return at(x, y, true);
    }

    /** With {@code open} not set, only nodes are found that say so themselves. */
    private NodeView at(float x, float y, boolean open) {
        if (look.hidden) return null;
        open = finds == Wire.FINDS_ALL || open && !look.inert && (wants & Wire.NO_POINTER) == 0;
        Matrix back = new Matrix();
        if (!toOuter().invert(back)) return null;
        float[] p = {x, y};
        back.mapPoints(p);
        boolean inside = p[0] >= 0 && p[1] >= 0 && p[0] < getWidth() && p[1] < getHeight();
        // Children may stand out of a node that does not cut them off.
        boolean near = inside || p[0] >= -slop[3] && p[1] >= -slop[0] && p[0] < getWidth() + slop[1] && p[1] < getHeight() + slop[2];
        if (!inside && clips()) return open && near && finds != Wire.FINDS_INSIDE ? this : null;
        for (int i = getChildCount() - 1; i >= firstChild(); i--) {
            NodeView hit = ((NodeView) getChildAt(i)).at(p[0] + getScrollX(), p[1] + getScrollY(), open && finds != Wire.FINDS_ITSELF);
            if (hit != null) return hit;
        }
        return open && near && finds != Wire.FINDS_INSIDE ? this : null;
    }

    /** Turns a place in the app's view into one from this node's corner on. */
    float[] local(float x, float y) {
        NodeView up = around();
        float[] p = up != null ? up.local(x, y) : new float[] {x, y};
        if (up != null) {
            p[0] += up.getScrollX();
            p[1] += up.getScrollY();
        }
        Matrix back = new Matrix();
        toOuter().invert(back);
        back.mapPoints(p);
        return p;
    }

    // ---- scrolling ----

    @Override protected void onScrollChanged(int x, int y, int oldX, int oldY) {
        super.onScrollChanged(x, y, oldX, oldY);
        float d = app.units.density;
        if ((wants & Wire.WANTS_SCROLL) != 0) send(Events.SCROLL, x / d, y / d, 0, 0, 0, "");
    }

    @Override public void computeScroll() {
        if (scrolling != null) scrolling.step();
    }

    void showBars() {
        awakenScrollBars();
    }

    @Override protected int computeHorizontalScrollRange() { return getWidth() + (scrolling != null ? scrolling.maxX() : 0); }
    @Override protected int computeVerticalScrollRange() { return getHeight() + (scrolling != null ? scrolling.maxY() : 0); }

    /** Widgets wait before they show that they are pressed, as the touch may become a scroll. */
    @Override public boolean shouldDelayChildPressedState() {
        return scrolling != null && scrolling.maxX() + scrolling.maxY() > 0;
    }

    /** Scrolls as little as needed to show a part of what it holds. */
    void reveal(Rect r) {
        if (scrolling == null) return;
        Units u = app.units;
        int left = getScrollX() + u.edge(look.border[3]), top = getScrollY() + u.edge(look.border[0]);
        int right = getScrollX() + getWidth() - u.edge(look.border[1]), bottom = getScrollY() + getHeight() - u.edge(look.border[2]);
        float x = getScrollX(), y = getScrollY();
        if (r.left < left || r.width() > right - left) x += r.left - left; else if (r.right > right) x += r.right - right;
        if (r.top < top || r.height() > bottom - top) y += r.top - top; else if (r.bottom > bottom) y += r.bottom - bottom;
        scrolling.stop();
        scrolling.to(x, y);
    }

    /** A widget asks this for its text cursor. */
    @Override public boolean requestChildRectangleOnScreen(View child, Rect r, boolean immediate) {
        Rect in = new Rect(r);
        in.offset(child.getLeft() - child.getScrollX(), child.getTop() - child.getScrollY());
        reveal(in);
        in.offset(-getScrollX(), -getScrollY());
        return getParent() != null && getParent().requestChildRectangleOnScreen(this, in, immediate);
    }

    // ---- drawing ----

    @SuppressLint("MissingSuperCall") // Further in, once what is around it is set, and not at all for what cannot be seen.
    @Override public void draw(Canvas canvas) {
        Look l = shown();
        if (l.opacity <= 0 || getWidth() == 0 && getHeight() == 0 && getChildCount() == 0) return;
        int count = canvas.save();
        // Android has moved the canvas by the scrolling, which only the children share.
        canvas.translate(getScrollX(), getScrollY());
        if (l.skewed()) canvas.concat(skew(l));
        if (l.opacity < 1) canvas.saveLayerAlpha(reach(), Math.round(l.opacity * 255));
        if (l.blur > 0) blurred(canvas, app.units.px(l.blur)); else plain(canvas);
        canvas.restoreToCount(count);
    }

    /** All that the node and what it holds may paint, from its corner on. */
    private RectF reach() {
        Units u = app.units;
        float out = u.px(shown().reach()) + 1;
        RectF r = new RectF(0, 0, getWidth(), getHeight());
        // Letters may lean out of their line, and a line that does not wrap may be longer than its box.
        if (text != null) r.union(-u.px(TextStyle.SIZE), -u.px(TextStyle.SIZE), Math.max(getWidth(), text.width()) + u.px(TextStyle.SIZE), getHeight() + u.px(TextStyle.SIZE));
        r.inset(-out, -out);
        if (clips()) return r;
        for (int i = firstChild(); i < getChildCount(); i++) {
            NodeView c = (NodeView) getChildAt(i);
            if (c.look.hidden) continue;
            RectF in = c.reach();
            c.toOuter().mapRect(in);
            r.union(in);
        }
        return r;
    }

    /** A {@link Newer.Softened} where there is one. */
    private Object softened;

    /** The most pixels that a blurred picture may be wide or high. */
    private static final float LARGEST = 2048;

    private void blurred(Canvas canvas, float sigma) {
        RectF r = reach();
        r.inset(-3 * sigma, -3 * sigma);
        r.set((float) Math.floor(r.left), (float) Math.floor(r.top), (float) Math.ceil(r.right), (float) Math.ceil(r.bottom));
        if (canvas.isHardwareAccelerated() && Newer.has(31)) {
            if (softened == null) softened = new Newer.Softened();
            ((Newer.Softened) softened).draw(canvas, r, sigma, this::plain);
            return;
        }
        if (!canvas.isHardwareAccelerated()) {
            // Only what is seen has to be there, and what fades into it.
            Rect seen = canvas.getClipBounds();
            seen.inset((int) Math.floor(-3 * sigma), (int) Math.floor(-3 * sigma));
            if (!r.intersect(seen.left, seen.top, seen.right, seen.bottom)) return;
        }
        // The softer it gets, the fewer pixels are needed, and no more than a graphics chip takes.
        float k = Math.min(Math.min(1, 4 / sigma), LARGEST / Math.max(r.width(), r.height()));
        Bitmap b = Bitmap.createBitmap(Math.max(1, (int) Math.ceil(r.width() * k)), Math.max(1, (int) Math.ceil(r.height() * k)), Bitmap.Config.ARGB_8888);
        Canvas c = new Canvas(b);
        c.scale(k, k);
        c.translate(-r.left, -r.top);
        plain(c);
        Blur.soften(b, sigma * k);
        canvas.drawBitmap(b, null, new RectF(r.left, r.top, r.left + b.getWidth() / k, r.top + b.getHeight() / k), new Paint(Paint.FILTER_BITMAP_FLAG));
    }

    /** Draws the node on a canvas that starts at its corner. */
    private void plain(Canvas canvas) {
        canvas.save();
        canvas.translate(-getScrollX(), -getScrollY());
        super.draw(canvas);
        canvas.restore();
    }

    /** What is held changes: a blurred picture of it has to be made again. */
    @Override public void onDescendantInvalidated(View child, View target) {
        super.onDescendantInvalidated(child, target);
        if (look.blur > 0) invalidate();
    }

    @Override protected void onDraw(Canvas canvas) {
        Look l = shown();
        int w = getWidth(), h = getHeight();
        canvas.save();
        canvas.translate(getScrollX(), getScrollY());
        app.painter.under(canvas, l, w, h);
        if (l.clip) canvas.clipPath(app.painter.shape(l, w, h, true));
        Rect in = inside();
        if (text != null && inner == null) text.draw(canvas, in.left, in.top, in.width());
        if (image != null && !in.isEmpty()) Pictures.draw(canvas, picture, image, imageSize, new RectF(in), app.units);
        if (kind == Wire.CANVAS && content != null && !in.isEmpty()) {
            float d = app.units.density;
            canvas.clipRect(in);
            canvas.translate(in.left, in.top);
            canvas.scale(d, d);
            Drawing.replay(content, layered, canvas, in.width() / d, in.height() / d, app.units, redraw);
        }
        canvas.restore();
    }

    @Override protected void dispatchDraw(Canvas canvas) {
        if (!clips()) {
            super.dispatchDraw(canvas);
            return;
        }
        canvas.save();
        canvas.translate(getScrollX(), getScrollY());
        Look l = shown();
        float[] r = l.radius;
        if (r[0] + r[1] + r[2] + r[3] > 0) {
            canvas.clipPath(app.painter.shape(l, getWidth(), getHeight(), true));
        } else {
            Units u = app.units;
            canvas.clipRect(u.edge(l.border[3]), u.edge(l.border[0]), getWidth() - u.edge(l.border[1]), getHeight() - u.edge(l.border[2]));
        }
        canvas.translate(-getScrollX(), -getScrollY());
        super.dispatchDraw(canvas);
        if (scrolling != null) {
            canvas.translate(getScrollX(), getScrollY());
            scrolling.drawEdges(canvas);
        }
        canvas.restore();
    }

    @Override public void onDrawForeground(Canvas canvas) {
        super.onDrawForeground(canvas);
        Look l = shown();
        if (l.outlineWidth <= 0) return;
        canvas.save();
        canvas.translate(getScrollX(), getScrollY());
        app.painter.outline(canvas, l, getWidth(), getHeight());
        canvas.restore();
    }

    @Override public boolean hasOverlappingRendering() {
        return false;
    }

    /** Text that can be selected and copied. */
    @SuppressLint("AppCompatCustomView")
    private final class SelectBox extends TextView {
        private TextBlock block;

        SelectBox(android.content.Context context) {
            super(context);
            setPadding(0, 0, 0, 0);
            setIncludeFontPadding(false);
            setBreakStrategy(android.text.Layout.BREAK_STRATEGY_SIMPLE);
            setHyphenationFrequency(android.text.Layout.HYPHENATION_FREQUENCY_NONE);
            setTextIsSelectable(true);
        }

        void show(TextBlock t) {
            if (t == block) return;
            block = t;
            t.set(this);
        }
    }
}
