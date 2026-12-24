// Ported from nsh crates/nsh-platform-android/java/com/longbridge/nsh/A11y.java (Apache-2.0,
// Copyright 2026 Longbridge), changed.
package blood.host;

import android.os.Bundle;
import android.view.View;
import android.view.accessibility.AccessibilityEvent;
import android.view.accessibility.AccessibilityNodeInfo;
import android.view.accessibility.AccessibilityNodeInfo.AccessibilityAction;

/** What a screen reader such as TalkBack hears of a node, and what it may do with it. */
final class Access extends View.AccessibilityDelegate {
    static final int BUTTON = 1, LINK = 2, CHECKBOX = 3, SWITCH = 4, RADIO = 5, SLIDER = 7, PROGRESS = 8, TEXT_FIELD = 9, IMAGE = 10,
            HEADING = 11, DIALOG = 25, ALERT_DIALOG = 26, STATUS = 28, ALERT = 29;

    /** Widgets that TalkBack knows by their class. It names them in the user's language. */
    private static final String[] CLASSES = new String[48];
    /** Names of what Android has no class for. */
    private static final String[] NAMES = new String[48];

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
        String[][] names = {{"2", "link"}, {"17", "menu"}, {"18", "menu bar"}, {"19", "menu item"}, {"22", "tab"}, {"23", "tab list"}, {"25", "dialog"}, {"26", "alert"},
                {"27", "tooltip"}, {"36", "tree"}, {"37", "tree item"}, {"38", "toolbar"}, {"42", "navigation"}, {"43", "search"}, {"44", "form"}, {"47", "figure"}};
        for (String[] n : names) NAMES[Integer.parseInt(n[0])] = n[1];
    }

    private static final int NO = 1, YES = 2, MIXED = 3;

    private final NodeView node;
    int role;
    private int checked, selected, expanded, level;
    private boolean disabled, hidden;
    private String label = "", hint = "", value = "";

    Access(NodeView node, int role) {
        this.node = node;
        this.role = role;
    }

    void read(Wire in) {
        String old = value + checked;
        role = in.u8();
        checked = in.u8();
        selected = in.u8();
        expanded = in.u8();
        disabled = in.flag();
        hidden = in.flag();
        level = in.u32();
        label = in.str();
        hint = in.str();
        value = in.str();
        apply();
        if (!old.equals(value + checked)) tellState();
    }

    /** The view that stands for the node: Android's own widget if it has one. */
    private View target() {
        return node.inner != null ? node.inner : node;
    }

    void apply() {
        View v = target();
        v.setAccessibilityDelegate(this);
        if (v != node) node.setImportantForAccessibility(hidden ? View.IMPORTANT_FOR_ACCESSIBILITY_NO_HIDE_DESCENDANTS : View.IMPORTANT_FOR_ACCESSIBILITY_NO);
        v.setImportantForAccessibility(hidden || node.shut ? View.IMPORTANT_FOR_ACCESSIBILITY_NO_HIDE_DESCENDANTS
                : v != node || speaks() ? View.IMPORTANT_FOR_ACCESSIBILITY_YES : View.IMPORTANT_FOR_ACCESSIBILITY_NO);
        // A field says its text, so its label goes with the hint.
        if (node.field == null && !label.isEmpty()) v.setContentDescription(label);
        else if (node.field == null && node.control == null) v.setContentDescription(null);
        v.setAccessibilityHeading(role == HEADING);
        v.setAccessibilityLiveRegion(role == ALERT ? View.ACCESSIBILITY_LIVE_REGION_ASSERTIVE : role == STATUS ? View.ACCESSIBILITY_LIVE_REGION_POLITE : View.ACCESSIBILITY_LIVE_REGION_NONE);
        if (isDialog()) v.setAccessibilityPaneTitle(label.isEmpty() ? "dialog" : label);
        if (Newer.has(30)) Newer.describeState(v, state());
    }

    boolean isDialog() {
        return role == DIALOG || role == ALERT_DIALOG;
    }

    /** Whether there is anything to say about the node itself. A plain box only holds others. */
    private boolean speaks() {
        return node.kind == Wire.TEXT || role != 0 || !label.isEmpty() || !hint.isEmpty() || !value.isEmpty() || node.kind == Wire.SCROLL
                || (node.wants & (Wire.WANTS_PRESS | Wire.WANTS_CONTEXT | Wire.FOCUSABLE)) != 0;
    }

    private CharSequence state() {
        if (!value.isEmpty()) return value;
        return checked == MIXED ? "partially checked" : null;
    }

    private void tellState() {
        View v = target();
        if (Newer.has(30) && state() != null) return; // Android has sent it.
        android.view.accessibility.AccessibilityManager m = v.getContext().getSystemService(android.view.accessibility.AccessibilityManager.class);
        if (m == null || !m.isEnabled() || !v.isShown()) return;
        AccessibilityEvent e = AccessibilityEvent.obtain(AccessibilityEvent.TYPE_WINDOW_CONTENT_CHANGED);
        e.setContentChangeTypes(AccessibilityEvent.CONTENT_CHANGE_TYPE_UNDEFINED);
        v.sendAccessibilityEventUnchecked(e);
    }

    private boolean presses() {
        return node.control == null && node.field == null && (node.wants & Wire.WANTS_PRESS) != 0;
    }

    @Override public void onInitializeAccessibilityEvent(View v, AccessibilityEvent e) {
        super.onInitializeAccessibilityEvent(v, e);
        if (node.control == null && CLASSES[role < 48 ? role : 0] != null) e.setClassName(CLASSES[role]);
        if (checked != 0) e.setChecked(checked == YES);
    }

    @Override public void onInitializeAccessibilityNodeInfo(View v, AccessibilityNodeInfo info) {
        super.onInitializeAccessibilityNodeInfo(v, info);
        int r = role < 48 ? role : 0;
        if (node.control == null && node.field == null) {
            if (CLASSES[r] != null) info.setClassName(CLASSES[r]);
            else if (node.kind == Wire.TEXT) info.setClassName("android.widget.TextView");
            else if (node.kind == Wire.IMAGE) info.setClassName("android.widget.ImageView");
        }
        if (NAMES[r] != null) info.getExtras().putCharSequence("AccessibilityNodeInfo.roleDescription", NAMES[r]);
        if (node.text != null && label.isEmpty()) info.setText(node.text.text);
        if (node.field != null && !label.isEmpty()) info.setHintText(label);
        else if (!hint.isEmpty()) info.setHintText(hint);
        if (!Newer.has(30) && state() != null) info.getExtras().putCharSequence("androidx.view.accessibility.AccessibilityNodeInfoCompat.STATE_DESCRIPTION_KEY", state());
        if (disabled || node.off()) info.setEnabled(false);
        if (checked != 0) {
            info.setCheckable(true);
            info.setChecked(checked == YES);
        }
        if (selected != 0) info.setSelected(selected == YES);
        if (expanded != 0) info.addAction(expanded == YES ? AccessibilityAction.ACTION_COLLAPSE : AccessibilityAction.ACTION_EXPAND);
        if (level > 0) info.getExtras().putInt("blood.host.level", level);
        if (presses() && !node.off()) {
            info.setClickable(true);
            info.addAction(AccessibilityAction.ACTION_CLICK);
        }
        if ((node.wants & Wire.WANTS_CONTEXT) != 0 && node.field == null && !node.off()) {
            info.setLongClickable(true);
            info.addAction(AccessibilityAction.ACTION_LONG_CLICK);
        }
        if (node.scrolling != null) {
            boolean back = node.scrolling.canMove(-1, 0) || node.scrolling.canMove(0, -1), on = node.scrolling.canMove(1, 0) || node.scrolling.canMove(0, 1);
            info.setScrollable(back || on);
            if (CLASSES[r] == null) info.setClassName("android.widget.ScrollView");
            if (back) info.addAction(AccessibilityAction.ACTION_SCROLL_BACKWARD);
            if (on) info.addAction(AccessibilityAction.ACTION_SCROLL_FORWARD);
        }
    }

    @Override public boolean performAccessibilityAction(View v, int action, Bundle args) {
        boolean press = action == AccessibilityNodeInfo.ACTION_CLICK || action == AccessibilityNodeInfo.ACTION_EXPAND || action == AccessibilityNodeInfo.ACTION_COLLAPSE;
        if (press && presses()) {
            if (node.off()) return false;
            node.send(Events.PRESS, 1);
            node.app.flush();
            return true;
        }
        if (action == AccessibilityNodeInfo.ACTION_LONG_CLICK && (node.wants & Wire.WANTS_CONTEXT) != 0 && node.field == null) {
            if (node.off()) return false;
            node.askContext();
            node.app.flush();
            return true;
        }
        if (node.scrolling != null && (action == AccessibilityNodeInfo.ACTION_SCROLL_FORWARD || action == AccessibilityNodeInfo.ACTION_SCROLL_BACKWARD)) {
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
