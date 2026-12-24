package blood.host;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertNull;
import static org.junit.Assert.assertTrue;

import android.view.accessibility.AccessibilityEvent;
import android.view.accessibility.AccessibilityManager;
import android.view.accessibility.AccessibilityNodeInfo;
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
}
