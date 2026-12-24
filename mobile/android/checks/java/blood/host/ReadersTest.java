package blood.host;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertNull;
import static org.junit.Assert.assertTrue;

import android.view.accessibility.AccessibilityEvent;
import android.view.accessibility.AccessibilityManager;
import android.view.accessibility.AccessibilityNodeInfo;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;
import org.junit.After;
import org.junit.Before;
import org.junit.Test;
import org.junit.runner.RunWith;
import org.robolectric.RobolectricTestRunner;
import org.robolectric.Shadows;
import org.robolectric.annotation.Config;
import org.robolectric.annotation.GraphicsMode;
import org.robolectric.shadows.ShadowAccessibilityManager;

/** What a screen reader is told while an app changes. */
@RunWith(RobolectricTestRunner.class)
@GraphicsMode(GraphicsMode.Mode.NATIVE)
@Config(sdk = {28, 36}, qualifiers = "w411dp-h823dp-xxhdpi")
public class ReadersTest {
    private static final long BOX = 2, WHEEL = 3;

    private final Stage s = new Stage(new AttackTest.Silence());
    private final ShadowAccessibilityManager reader = Shadows.shadowOf(s.activity().getSystemService(AccessibilityManager.class));
    private int heard;

    @Before public void listen() {
        s.view.apply(new Script().create(1, 0, 0, Wire.VIEW, 0).frame(1, 0, 0, 411, 800)
                .create(BOX, 1, 0, Wire.VIEW, 0).frame(BOX, 0, 0, 100, 40).wants(BOX, Wire.WANTS_PRESS | Wire.FOCUSABLE).access(BOX, Access.CHECKBOX, 1, 0, 0, "Box", "")
                .create(WHEEL, 1, BOX, Wire.VIEW, 0).frame(WHEEL, 0, 50, 40, 40).access(WHEEL, Access.PROGRESS, 0, 0, 0, "Wheel", "").end());
        s.layout();
        reader.setEnabled(true);
        reader.setTouchExplorationEnabled(true);
        // The rest of what the first update leads to.
        Stage.pass(1000);
        told();
    }

    @After public void close() {
        s.close();
    }

    /** The events since the last call, each with its kind of change. */
    private String told() {
        StringBuilder out = new StringBuilder();
        java.util.List<AccessibilityEvent> all = reader.getSentAccessibilityEvents();
        for (; heard < all.size(); heard++) {
            AccessibilityEvent e = all.get(heard);
            if (e.getEventType() == AccessibilityEvent.TYPE_VIEW_CLICKED) out.append("click ");
            if (e.getEventType() == AccessibilityEvent.TYPE_WINDOW_CONTENT_CHANGED) out.append("change ").append(e.getContentChangeTypes()).append(' ');
        }
        return out.toString().trim();
    }

    private NodeView node(long id) {
        for (NodeView v : s.all()) if (v.id == id) return v;
        throw new AssertionError("no node " + id);
    }

    private String state(long id) {
        AccessibilityNodeInfo i = node(id).createAccessibilityNodeInfo();
        CharSequence c = Newer.has(30) ? i.getStateDescription() : i.getExtras().getCharSequence("androidx.view.accessibility.AccessibilityNodeInfoCompat.STATE_DESCRIPTION_KEY");
        return c != null ? c.toString() : null;
    }

    private void now(int checked, int expanded, String value) {
        s.view.apply(new Script().access(BOX, Access.CHECKBOX, checked, 0, expanded, "Box", value).end());
        // Newer versions of Android gather changes for a while.
        Stage.pass(200);
    }

    @Test public void aStateIsSaidInWords() {
        assertNull("a reader has words for that itself", state(BOX));
        now(3, 0, "");
        assertEquals("mixed", state(BOX));
        now(1, 1, "");
        assertEquals("not checked, collapsed", state(BOX));
        now(2, 2, "two of three");
        assertEquals("checked, expanded, two of three", state(BOX));
        Locale own = Locale.getDefault();
        try {
            Locale.setDefault(Locale.forLanguageTag("zh-TW"));
            now(3, 0, "");
            assertEquals("\u90e8\u5206\u9078\u53d6", state(BOX));
        } finally {
            Locale.setDefault(own);
        }
    }

    @Test public void aChangeIsTold() {
        now(3, 0, "");
        assertEquals("change 64", told());
        now(3, 0, "");
        assertEquals("", told());
        now(1, 0, "");
        assertEquals("change 64", told());
        // The app ticks it by itself.
        now(2, 0, "");
        assertEquals("change 0", told());
    }

    @Test public void theStateIsReadAgainAfterAPressOfTheReader() {
        NodeView box = node(BOX);
        assertTrue(box.performAccessibilityAction(AccessibilityNodeInfo.ACTION_ACCESSIBILITY_FOCUS, null));
        told();
        assertTrue(box.performAccessibilityAction(AccessibilityNodeInfo.ACTION_CLICK, null));
        now(2, 0, "");
        assertEquals("click", told());
        // One for each press.
        now(1, 0, "");
        assertEquals("change 0", told());
    }

    @Test public void aMotionIsToldOnceItIsOver() {
        NodeView wheel = node(WHEEL);
        for (int i = 1; i <= 60; i++) {
            Look l = new Look();
            l.transform[4] = i * 6;
            l.transform[0] = i;
            wheel.setLook(l);
            Stage.pass(16);
            assertEquals("frame " + i, "", told());
        }
        Stage.pass(400);
        assertEquals("change 1", told());
        Stage.pass(1000);
        assertEquals("", told());
    }

    /** What version 3 of the wire format says besides, in its order. */
    private static Script said(long id, int role, int facts, int pressed, String label) {
        return new Script().op(Wire.ACCESS).u64(id).u8(role).u32(facts).u8(0).u8(0).u8(0).u8(pressed).str(label).str("").str("");
    }

    @Test @SuppressWarnings("deprecation") public void aValueAmongItsEndsIsToldAndMovedWithKeys() {
        s.view.apply(said(BOX, Access.SPIN_BUTTON, 16 | 1024, 0, "Guests").f64(3).f64(1).f64(8).end());
        AccessibilityNodeInfo i = node(BOX).createAccessibilityNodeInfo();
        assertEquals(3, i.getRangeInfo().getCurrent(), 0);
        assertEquals(1, i.getRangeInfo().getMin(), 0);
        assertEquals(8, i.getRangeInfo().getMax(), 0);
        assertTrue(i.isContentInvalid());
        assertTrue(i.getActionList().contains(AccessibilityNodeInfo.AccessibilityAction.ACTION_SCROLL_FORWARD));
        // An open end is no number that a reader could count with.
        s.view.apply(said(BOX, Access.SPIN_BUTTON, 1024, 0, "Guests").f64(3).f64(1).f64(Double.POSITIVE_INFINITY).end());
        assertNull(node(BOX).createAccessibilityNodeInfo().getRangeInfo());
        // One that only shows is not moved.
        s.view.apply(said(WHEEL, Access.METER, 1024, 0, "Disk").f64(3).f64(0).f64(8).end());
        assertFalse(node(WHEEL).createAccessibilityNodeInfo().getActionList().contains(AccessibilityNodeInfo.AccessibilityAction.ACTION_SCROLL_FORWARD));
    }

    @Test public void aButtonThatStaysDownIsOnOrOff() {
        s.view.apply(said(BOX, Access.BUTTON, 0, 2, "Bold").end());
        AccessibilityNodeInfo i = node(BOX).createAccessibilityNodeInfo();
        assertTrue(i.isCheckable() && i.isChecked());
        assertEquals("android.widget.ToggleButton", i.getClassName().toString());
        s.view.apply(said(BOX, Access.BUTTON, 0, 0, "Bold").end());
        assertFalse(node(BOX).createAccessibilityNodeInfo().isCheckable());
    }

    @Test @SuppressWarnings("deprecation") public void thePlaceInAListIsToldAndWhatDescribesANode() {
        s.view.apply(said(1, 12, 0, 0, "Files").end());
        s.view.apply(said(BOX, 13, 512 | 2048, 0, "Letter").u32(70).u32(100000).u64(WHEEL).u64(0).u64(0).end());
        AccessibilityNodeInfo i = node(BOX).createAccessibilityNodeInfo();
        assertEquals(69, i.getCollectionItemInfo().getRowIndex());
        assertEquals(100000, node(1).createAccessibilityNodeInfo().getCollectionInfo().getRowCount());
        assertEquals("Wheel", i.getHintText().toString());
    }

    /** What came with version 4, behind all that stood there before. */
    @Test public void whatAReaderMayDoIsOfferedAndTold() {
        List<String> chosen = new ArrayList<>();
        s.view.show(new Program() {
            @Override public double step(Screen screen, byte[] event, double now) {
                if (event.length > 61 && event[0] == Events.ACTION) chosen.add(new String(event, 61, event.length - 61, java.nio.charset.StandardCharsets.UTF_8));
                return FOREVER;
            }
            @Override public byte[] save() { return null; }
            @Override public void stop() {}
        });
        s.layout();
        Stage.pass(50);
        s.view.apply(new Script().create(1, 0, 0, Wire.VIEW, 0).frame(1, 0, 0, 411, 800).create(BOX, 1, 0, Wire.VIEW, 0).frame(BOX, 0, 0, 200, 40)
                .create(WHEEL, BOX, 0, Wire.TEXT, 0).frame(WHEEL, 0, 0, 100, 20).content(WHEEL, Script.text("From Ada", 14, false))
                .create(4, BOX, WHEEL, Wire.TEXT, 0).frame(4, 100, 0, 100, 20).content(4, Script.text("Lunch?", 14, false)).end());
        // One thing with two actions, a menu behind it, and more to say about it.
        s.view.apply(said(BOX, 13, 0x2000 | 0x4000 | 0x8000 | 0x10000 | 0x20000 | 0x40000 | 0x80000, 0, "").u8(2).u8(2).u8(1).str("Not read yet")
                .raw(new byte[] {2, 0}).str("delete").str("Delete").str("expand").str("Show all").str("mail-1").end());
        NodeView box = node(BOX);
        AccessibilityNodeInfo i = box.createAccessibilityNodeInfo();
        assertEquals("From Ada, Lunch?", i.getContentDescription().toString());
        assertEquals("what is in it is not read by itself", android.view.View.IMPORTANT_FOR_ACCESSIBILITY_NO_HIDE_DESCENDANTS, node(4).getImportantForAccessibility());
        assertEquals(android.view.View.ACCESSIBILITY_LIVE_REGION_ASSERTIVE, box.getAccessibilityLiveRegion());
        assertTrue(i.canOpenPopup() && i.isSelected());
        assertEquals("mail-1", i.getViewIdResourceName());
        if (!Newer.has(36)) assertEquals("Not read yet", i.getHintText().toString());
        AccessibilityNodeInfo.AccessibilityAction own = null;
        for (AccessibilityNodeInfo.AccessibilityAction a : i.getActionList()) if ("Delete".contentEquals(String.valueOf(a.getLabel()))) own = a;
        assertTrue(box.performAccessibilityAction(own.getId(), null));
        assertTrue(box.performAccessibilityAction(AccessibilityNodeInfo.ACTION_EXPAND, null));
        assertEquals(java.util.Arrays.asList("delete", "expand"), chosen);
        // Left out itself, and what is in it is there again.
        s.view.apply(said(BOX, 13, 0x1000, 0, "Mail").end());
        assertEquals(android.view.View.IMPORTANT_FOR_ACCESSIBILITY_NO, box.getImportantForAccessibility());
        assertEquals(android.view.View.IMPORTANT_FOR_ACCESSIBILITY_YES, node(4).getImportantForAccessibility());
    }

    @Test public void theReaderSaysWhatTheAppHasItSay() {
        s.view.apply(new Script().op(Wire.ANNOUNCE).u8(0).str("3 results").op(Wire.READER_FOCUS).u64(BOX).end());
        boolean said = false;
        for (AccessibilityEvent e : reader.getSentAccessibilityEvents()) said |= e.getEventType() == AccessibilityEvent.TYPE_ANNOUNCEMENT && e.getText().toString().contains("3 results");
        assertTrue(said);
        assertTrue(node(BOX).isAccessibilityFocused());
    }

    @Test public void whatTheKeysAreAboutIsRead() {
        reader.getSentAccessibilityEvents();
        s.view.apply(said(BOX, 16, 2048, 0, "Fruit").u64(0).u64(0).u64(WHEEL).end());
        Stage.pass(100);
        boolean told = false;
        for (AccessibilityEvent e : reader.getSentAccessibilityEvents()) told |= e.getEventType() == AccessibilityEvent.TYPE_VIEW_SELECTED && "Wheel".contentEquals(String.valueOf(e.getContentDescription()));
        assertTrue(told);
    }
}
