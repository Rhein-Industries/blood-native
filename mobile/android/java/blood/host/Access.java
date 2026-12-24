// Ported from nsh crates/nsh-platform-android/java/com/longbridge/nsh/A11y.java (Apache-2.0,
// Copyright 2026 Longbridge), changed.
package blood.host;

import android.os.Bundle;
import android.view.View;
import android.view.accessibility.AccessibilityEvent;
import android.view.accessibility.AccessibilityNodeInfo;
import android.view.accessibility.AccessibilityNodeInfo.AccessibilityAction;
import java.util.Locale;

/** What a screen reader such as TalkBack hears of a node, and what it may do with it. */
final class Access extends View.AccessibilityDelegate {
    static final int BUTTON = 1, LINK = 2, CHECKBOX = 3, SWITCH = 4, RADIO = 5, SLIDER = 7, PROGRESS = 8, TEXT_FIELD = 9, IMAGE = 10,
            HEADING = 11, DIALOG = 25, ALERT_DIALOG = 26, STATUS = 28, ALERT = 29, METER = 48, SPIN_BUTTON = 49;
    private static final int ROLES = 57;

    /** Widgets that TalkBack knows by their class. It names them in the user's language. */
    private static final String[] CLASSES = new String[ROLES];
    /** Names of what Android has no class for. */
    private static final String[] NAMES = new String[ROLES];

    static {
        String w = "android.widget.";
        CLASSES[BUTTON] = w + "Button";
        CLASSES[CHECKBOX] = w + "CheckBox";
        CLASSES[SWITCH] = w + "Switch";
        CLASSES[RADIO] = w + "RadioButton";
        CLASSES[6] = w + "RadioGroup";
        CLASSES[SLIDER] = w + "SeekBar";
        CLASSES[PROGRESS] = w + "ProgressBar";
        CLASSES[TEXT_FIELD] = w + "EditText";
        CLASSES[IMAGE] = w + "ImageView";
        CLASSES[12] = CLASSES[14] = w + "ListView";
        CLASSES[16] = w + "Spinner";
        CLASSES[20] = w + "CheckBox";
        CLASSES[21] = w + "RadioButton";
        CLASSES[30] = CLASSES[35] = w + "GridView";
        CLASSES[METER] = w + "ProgressBar";
        CLASSES[SPIN_BUTTON] = w + "SeekBar";
        CLASSES[50] = w + "ImageButton";
        CLASSES[51] = w + "Button";
        CLASSES[52] = w + "TextView";
        String[][] names = {{"2", "link"}, {"17", "menu"}, {"18", "menu bar"}, {"19", "menu item"}, {"22", "tab"}, {"23", "tab list"}, {"25", "dialog"}, {"26", "alert"},
                {"27", "tooltip"}, {"36", "tree"}, {"37", "tree item"}, {"38", "toolbar"}, {"42", "navigation"}, {"43", "search"}, {"44", "form"}, {"47", "figure"}, {"54", "scroll bar"}, {"55", "timer"}};
        for (String[] n : names) NAMES[Integer.parseInt(n[0])] = n[1];
    }

    private static final int NO = 1, YES = 2, MIXED = 3;

    private final NodeView node;
    int role;
    private int checked, selected, expanded, level;
    /** The place among others of its kind, from 1, and how many there are; 0 where Android can count itself. */
    private int position, count;
    private boolean disabled, hidden, readOnly, required, invalid, vertical;
    /** The value among its ends, or null. */
    private double[] range;
    /** The node that describes this one, and the one that the focus would be on if this one did not keep it; 0 for none. */
    private long describedBy, active;
    /** It is on or off, and not checked or not. A button that stays down is one of them. */
    private boolean turns, stays;
    private String label = "", hint = "", value = "", description = "", testId = "";
    /** Left out itself, but not what is in it; and read as one, with nothing in it by itself. */
    private boolean skipped, one;
    /** Read when its text changes: 1 when there is time, 2 at once. */
    private int live;
    /** It is the one of its like that is open now, such as a page; a press on it opens something. */
    private boolean current, opens;
    /** Names for the app and for the user, one after the other. */
    private String[] actions = {};

    Access(NodeView node, int role) {
        this.node = node;
        this.role = role;
    }

    void read(Wire in) {
        String said = state();
        int wasRole = role, wasChecked = checked, wasSelected = selected, wasExpanded = expanded;
        boolean wasDisabled = disabled;
        String wasHint = hint;
        long wasActive = active;
        role = in.u8();
        int f = in.u32();
        checked = in.u8();
        selected = in.u8();
        expanded = in.u8();
        int pressed = in.u8();
        stays = pressed != 0;
        if (checked == 0) checked = pressed;
        turns = pressed != 0 || role == SWITCH;
        label = in.str();
        hint = in.str();
        value = in.str();
        disabled = (f & 1) != 0;
        hidden = (f & 2) != 0;
        readOnly = (f & 4) != 0;
        required = (f & 8) != 0;
        invalid = (f & 16) != 0;
        vertical = (f & 128) != 0;
        level = (f & 256) != 0 ? in.u32() : 0;
        position = count = 0;
        if ((f & 512) != 0) {
            position = in.u32();
            count = in.u32();
        }
        range = (f & 1024) != 0 ? new double[] {in.f64(), in.any(), in.any()} : null;
        describedBy = active = 0;
        if ((f & 2048) != 0) {
            describedBy = in.u64();
            // What it controls: Android has no word for that.
            in.u64();
            active = in.u64();
        }
        boolean wasOne = one;
        skipped = (f & 0x1000) != 0;
        one = (f & 0x2000) != 0;
        live = (f & 0x4000) != 0 ? in.u8() : 0;
        current = (f & 0x8000) != 0 && in.u8() != 0;
        opens = (f & 0x10000) != 0 && in.u8() != 0;
        description = (f & 0x20000) != 0 ? in.str() : "";
        actions = new String[(f & 0x40000) != 0 ? 2 * in.u16() : 0];
        for (int i = 0; i < actions.length; i++) actions[i] = in.str();
        testId = (f & 0x80000) != 0 ? in.str() : "";
        // Read to get past it, for a node that is gone.
        if (node == null) return;
        apply();
        if (one != wasOne) node.eachInside(n -> n.access.apply());
        if (hidden || !node.app.isRead() || !target().isShown()) return;
        // The keys go on to work here, but what they are about is there. It may be made later in the same update.
        if (active != 0 && active != wasActive) node.app.sayActive(active);
        String says = state();
        // Newer versions tell of the words themselves.
        if (says != null && !says.equals(said)) {
            if (!Newer.has(30)) tell(STATE_DESCRIPTION);
        } else if (node.control == null && node.app.readerPressed(node) && isRead()
                && (checked != wasChecked && checked != 0 && wasChecked != 0 || selected == YES && wasSelected != YES)) {
            // A screen reader reads the state again after a click of its own.
            target().sendAccessibilityEvent(AccessibilityEvent.TYPE_VIEW_CLICKED);
        } else if (said != null && says == null) {
            if (!Newer.has(30)) tell(STATE_DESCRIPTION);
        } else if (role != wasRole || checked != wasChecked || selected != wasSelected || expanded != wasExpanded
                || disabled != wasDisabled || !hint.equals(wasHint)) {
            tell(AccessibilityEvent.CONTENT_CHANGE_TYPE_UNDEFINED);
        }
    }

    /** The view that stands for the node: Android's own widget if it has one. */
    private View target() {
        return node.inner != null ? node.inner : node;
    }

    void apply() {
        View v = target();
        v.setAccessibilityDelegate(this);
        if (v != node) node.setImportantForAccessibility(hidden ? View.IMPORTANT_FOR_ACCESSIBILITY_NO_HIDE_DESCENDANTS : View.IMPORTANT_FOR_ACCESSIBILITY_NO);
        v.setImportantForAccessibility(hidden || node.shut || isInOne() ? View.IMPORTANT_FOR_ACCESSIBILITY_NO_HIDE_DESCENDANTS
                : !skipped && (v != node || speaks()) ? View.IMPORTANT_FOR_ACCESSIBILITY_YES : View.IMPORTANT_FOR_ACCESSIBILITY_NO);
        // A field says its text, so its label goes with the hint.
        if (node.field == null && !label.isEmpty()) v.setContentDescription(label);
        else if (node.field == null && node.control == null) v.setContentDescription(null);
        v.setAccessibilityHeading(role == HEADING);
        v.setAccessibilityLiveRegion(live == 2 || live == 0 && role == ALERT ? View.ACCESSIBILITY_LIVE_REGION_ASSERTIVE : live == 1 || live == 0 && role == STATUS ? View.ACCESSIBILITY_LIVE_REGION_POLITE : View.ACCESSIBILITY_LIVE_REGION_NONE);
        if (isDialog()) v.setAccessibilityPaneTitle(label.isEmpty() ? "dialog" : label);
        if (Newer.has(30)) Newer.describeState(v, state());
    }

    /** Whether what it stands in, or holds, goes sideways. */
    private boolean across() {
        // Tabs, tool bars and menu bars do; everything else that is counted goes down.
        return !vertical && (role == 22 || role == 23 || role == 38 || role == 18);
    }

    /** How many parts a list, a menu, tabs or a tree has, if they say so themselves, or 0. */
    private int held() {
        if (role != 12 && role != 14 && role != 17 && role != 23 && role != 36) return 0;
        for (int i = node.firstChild(); i < node.getChildCount(); i++) {
            Access of = ((NodeView) node.getChildAt(i)).access;
            // A list may scroll its rows in a box of their own.
            for (int k = 0; of.count == 0 && k < of.node.getChildCount(); k++) if (of.node.getChildAt(k) instanceof NodeView) of = ((NodeView) of.node.getChildAt(k)).access;
            if (of.count > 0) return of.count;
        }
        return 0;
    }

    /** What the node says for one that it describes, or null. */
    String words() {
        if (!label.isEmpty()) return label;
        return node.text != null ? node.text.text.toString() : null;
    }

    /** Whether one around it is read as one. */
    private boolean isInOne() {
        for (NodeView n = node.around(); n != null; n = n.around()) if (n.access != null && n.access.one) return true;
        return false;
    }

    /** What all the texts inside say, for a node that is read as one without a label. */
    private String all() {
        StringBuilder out = new StringBuilder();
        node.eachInside(n -> {
            String s = n.access.hidden ? null : n.access.words();
            if (s != null && !s.isEmpty()) out.append(out.length() > 0 ? ", " : "").append(s);
        });
        return out.toString();
    }

    boolean isDialog() {
        return role == DIALOG || role == ALERT_DIALOG;
    }

    /** Whether there is anything to say about the node itself. A plain box only holds others. */
    private boolean speaks() {
        return node.kind == Wire.TEXT || role != 0 || one || actions.length > 0 || !label.isEmpty() || !hint.isEmpty() || !value.isEmpty() || node.kind == Wire.SCROLL
                || (node.wants & (Wire.WANTS_PRESS | Wire.WANTS_CONTEXT | Wire.FOCUSABLE)) != 0;
    }

    private String state() {
        return States.describe(checked, expanded, value, turns, Locale.getDefault());
    }

    /** What API 30 calls {@code CONTENT_CHANGE_TYPE_STATE_DESCRIPTION}, and screen readers know before. */
    private static final int STATE_DESCRIPTION = 0x40;

    private void tell(int change) {
        AccessibilityEvent e = AccessibilityEvent.obtain(AccessibilityEvent.TYPE_WINDOW_CONTENT_CHANGED);
        e.setContentChangeTypes(change);
        target().sendAccessibilityEventUnchecked(e);
    }

    /** Whether a screen reader is at the node or at one around it. */
    private boolean isRead() {
        for (NodeView n = node; n != null; n = n.around()) if (n.access.target().isAccessibilityFocused()) return true;
        return false;
    }

    /** Whether it has a value that the app draws and changes with keys. */
    private boolean slides() {
        return (role == SLIDER || role == SPIN_BUTTON || range != null && role != PROGRESS && role != METER) && node.control == null && (node.wants & Wire.FOCUSABLE) != 0 && !node.off();
    }

    /** The key that makes a slider's value larger or smaller. */
    private void slide(boolean up) {
        String key = (up ? "ArrowUp" : "ArrowDown") + Events.BETWEEN;
        node.send(Events.KEY, 1, 0, 0, 0, 0, key);
        node.send(Events.KEY, 0, 0, 0, 0, 0, key);
        node.app.flush();
    }

    @Override public void onInitializeAccessibilityEvent(View v, AccessibilityEvent e) {
        super.onInitializeAccessibilityEvent(v, e);
        if (node.control == null && CLASSES[role < ROLES ? role : 0] != null) e.setClassName(CLASSES[role]);
        if (checked != 0) e.setChecked(checked == YES);
    }

    @Override public void onInitializeAccessibilityNodeInfo(View v, AccessibilityNodeInfo info) {
        super.onInitializeAccessibilityNodeInfo(v, info);
        int r = role < ROLES ? role : 0;
        if (node.control == null && node.field == null) {
            if (stays && role == BUTTON) info.setClassName("android.widget.ToggleButton");
            else if (CLASSES[r] != null) info.setClassName(CLASSES[r]);
            else if (node.kind == Wire.TEXT) info.setClassName("android.widget.TextView");
            else if (node.kind == Wire.IMAGE) info.setClassName("android.widget.ImageView");
        }
        if (NAMES[r] != null) info.getExtras().putCharSequence("AccessibilityNodeInfo.roleDescription", NAMES[r]);
        if (node.text != null && label.isEmpty()) info.setText(node.text.text);
        if (node.field != null && !label.isEmpty()) info.setHintText(label);
        else if (!hint.isEmpty()) info.setHintText(hint);
        else if (describedBy != 0 && node.app.words(describedBy) != null) info.setHintText(node.app.words(describedBy));
        if (!Newer.has(30) && state() != null) info.getExtras().putCharSequence("androidx.view.accessibility.AccessibilityNodeInfoCompat.STATE_DESCRIPTION_KEY", state());
        if (disabled || node.off()) info.setEnabled(false);
        if (checked != 0) {
            info.setCheckable(true);
            info.setChecked(checked == YES);
        }
        if (selected != 0) info.setSelected(selected == YES);
        if (expanded != 0) info.addAction(expanded == YES ? AccessibilityAction.ACTION_COLLAPSE : AccessibilityAction.ACTION_EXPAND);
        if (one && label.isEmpty()) info.setContentDescription(all());
        if (!description.isEmpty()) {
            if (Newer.has(36)) Newer.describe(info, description); else if (hint.isEmpty() && node.field == null) info.setHintText(description);
        }
        // Android knows no page that is open, but one that is chosen.
        if (current && selected == 0) info.setSelected(true);
        if (opens) info.setCanOpenPopup(true);
        if (!testId.isEmpty()) info.setViewIdResourceName(testId);
        for (int i = 0; i + 1 < actions.length; i += 2) info.addAction(new AccessibilityAction(actionOf(i), actions[i + 1].isEmpty() ? null : actions[i + 1]));
        if (invalid) info.setContentInvalid(true);
        if (required && Newer.has(36)) Newer.require(info);
        if (readOnly && node.field == null) info.setEditable(false);
        if (range != null && node.control == null && !Double.isInfinite(range[1]) && !Double.isInfinite(range[2])) info.setRangeInfo(AccessibilityNodeInfo.RangeInfo.obtain(AccessibilityNodeInfo.RangeInfo.RANGE_TYPE_FLOAT, (float) range[1], (float) range[2], (float) range[0]));
        if (position > 0) info.setCollectionItemInfo(AccessibilityNodeInfo.CollectionItemInfo.obtain(across() ? 0 : position - 1, 1, across() ? position - 1 : 0, 1, role == HEADING, selected == YES));
        int held = held();
        if (held > 0) info.setCollectionInfo(AccessibilityNodeInfo.CollectionInfo.obtain(across() ? 1 : held, across() ? held : 1, role == 36));
        if (level > 0) info.getExtras().putInt("blood.host.level", level);
        if (node.presses()) {
            info.setClickable(true);
            info.addAction(AccessibilityAction.ACTION_CLICK);
        }
        if ((node.wants & Wire.WANTS_CONTEXT) != 0 && node.field == null && !node.off()) {
            info.setLongClickable(true);
            info.addAction(AccessibilityAction.ACTION_LONG_CLICK);
        }
        if (slides()) {
            info.addAction(AccessibilityAction.ACTION_SCROLL_BACKWARD);
            info.addAction(AccessibilityAction.ACTION_SCROLL_FORWARD);
        }
        if (node.scrolling != null) {
            boolean back = node.scrolling.canMove(-1, 0) || node.scrolling.canMove(0, -1), on = node.scrolling.canMove(1, 0) || node.scrolling.canMove(0, 1);
            info.setScrollable(back || on);
            if (CLASSES[r] == null) info.setClassName("android.widget.ScrollView");
            if (back) info.addAction(AccessibilityAction.ACTION_SCROLL_BACKWARD);
            if (on) info.addAction(AccessibilityAction.ACTION_SCROLL_FORWARD);
        }
    }

    /** What Android calls an action, or a number of its own that no other action has. */
    private int actionOf(int i) {
        switch (actions[i]) {
            case "activate": return AccessibilityNodeInfo.ACTION_CLICK;
            case "longpress": return AccessibilityNodeInfo.ACTION_LONG_CLICK;
            case "increment": return AccessibilityNodeInfo.ACTION_SCROLL_FORWARD;
            case "decrement": return AccessibilityNodeInfo.ACTION_SCROLL_BACKWARD;
            case "expand": return AccessibilityNodeInfo.ACTION_EXPAND;
            case "collapse": return AccessibilityNodeInfo.ACTION_COLLAPSE;
            case "escape": return AccessibilityNodeInfo.ACTION_DISMISS;
            default: return OWN + i / 2;
        }
    }

    private static final int OWN = 0x02000000;

    @Override public boolean performAccessibilityAction(View v, int action, Bundle args) {
        for (int i = 0; i + 1 < actions.length; i += 2) {
            if (actionOf(i) != action) continue;
            if (node.off()) return false;
            node.send(Events.ACTION, 0, 0, 0, 0, 0, actions[i]);
            node.app.flush();
            return true;
        }
        boolean press = action == AccessibilityNodeInfo.ACTION_CLICK || action == AccessibilityNodeInfo.ACTION_EXPAND || action == AccessibilityNodeInfo.ACTION_COLLAPSE;
        if (press && node.presses()) {
            node.app.readerPresses(node);
            node.press();
            node.app.flush();
            return true;
        }
        if (action == AccessibilityNodeInfo.ACTION_LONG_CLICK && (node.wants & Wire.WANTS_CONTEXT) != 0 && node.field == null) {
            if (node.off()) return false;
            node.askContext(node.frame[2] / 2, node.frame[3] / 2);
            node.app.flush();
            return true;
        }
        boolean moves = action == AccessibilityNodeInfo.ACTION_SCROLL_FORWARD || action == AccessibilityNodeInfo.ACTION_SCROLL_BACKWARD;
        if (moves && slides()) {
            slide(action == AccessibilityNodeInfo.ACTION_SCROLL_FORWARD);
            return true;
        }
        if (moves && node.scrolling != null) {
            int sign = action == AccessibilityNodeInfo.ACTION_SCROLL_FORWARD ? 1 : -1;
            boolean down = node.scrolling.maxY() > 0;
            if (!node.scrolling.canMove(down ? 0 : sign, down ? sign : 0)) return false;
            // A little less than a page, so that the reader does not lose the place.
            float dx = down ? 0 : sign * node.getWidth() * 0.9f, dy = down ? sign * node.getHeight() * 0.9f : 0;
            node.scrolling.glideTo(node.getScrollX() + dx, node.getScrollY() + dy);
            return true;
        }
        return super.performAccessibilityAction(v, action, args);
    }
}
