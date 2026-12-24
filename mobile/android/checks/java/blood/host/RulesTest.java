package blood.host;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertNull;
import static org.junit.Assert.assertSame;
import static org.junit.Assert.assertTrue;
import static org.robolectric.Shadows.shadowOf;

import android.graphics.Insets;
import android.graphics.Rect;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.WindowInsets;
import android.view.accessibility.AccessibilityNodeInfo;
import android.view.inputmethod.BaseInputConnection;
import android.view.inputmethod.EditorInfo;
import android.view.inputmethod.InputConnection;
import java.util.HashMap;
import java.util.Map;
import org.junit.After;
import org.junit.Test;
import org.junit.runner.RunWith;
import org.robolectric.RobolectricTestRunner;
import org.robolectric.annotation.Config;
import org.robolectric.annotation.GraphicsMode;

/** Who hears of a key, a press or a text, and in which order, in the app of {@code rules.blood}. */
@RunWith(RobolectricTestRunner.class)
@GraphicsMode(GraphicsMode.Mode.NATIVE)
@Config(sdk = {28, 36}, qualifiers = "w411dp-h823dp-xxhdpi")
public class RulesTest {
    private static final int OPEN = 0, PRESSES = 1, LINE = 2, NOTE = 3;

    private final Ears ears = new Ears(Stage.program("rules"));
    private final Stage s = new Stage(ears);

    @After public void close() {
        s.close();
    }

    private String heard() {
        Stage.idle();
        return ears.heard(s);
    }

    private String app(int field) {
        return s.saved().split("\n")[0].substring("rules ".length()).split("\t", -1)[field];
    }

    private NodeView focused() {
        return NodeView.of(s.view.findFocus());
    }

    private void open(int... keys) {
        s.view.requestFocus();
        for (int k : keys) s.type(k);
        heard();
    }

    private void down(int code, int meta) {
        s.key(KeyEvent.ACTION_DOWN, code, meta, 0);
    }

    private void up(int code, int meta) {
        s.key(KeyEvent.ACTION_UP, code, meta, 0);
    }

    private static final int SHIFT = KeyEvent.META_SHIFT_ON | KeyEvent.META_SHIFT_LEFT_ON;

    // ---- overlays ----

    @Test public void aPressBesideClosesWhatIsInFrontAndSaysWhereItWas() {
        open(KeyEvent.KEYCODE_M, KeyEvent.KEYCODE_S);
        assertEquals("24", app(OPEN));
        NodeView plain = s.find("plain"), submenu = s.find("submenu");
        s.tap(s.find("menu first"));
        // The one behind it stays, and does not hear of the press that closed the other.
        assertEquals("DISMISS submenu 1 \"" + Long.toUnsignedString(s.find("menu first").id) + "\"\n", heard().replace("DISMISS ? ", "DISMISS submenu "));
        assertEquals("8", app(OPEN));
        assertTrue(submenu.dead);
        s.tap(plain);
        assertEquals("DISMISS menu 1 \"" + Long.toUnsignedString(plain.id) + "\"\n", heard().replace("DISMISS ? ", "DISMISS menu "));
        assertEquals("0", app(OPEN));
        assertEquals("0", app(PRESSES));
        s.tap(plain);
        assertEquals("1", app(PRESSES));
    }

    @Test public void aPressGoesThroughWhereTheOverlayLetsIt() {
        open(KeyEvent.KEYCODE_P);
        s.tap(s.find("plain"));
        assertEquals("0", app(OPEN));
        assertEquals("1", app(PRESSES));
        // Unless another one in front does not.
        open(KeyEvent.KEYCODE_P, KeyEvent.KEYCODE_M);
        s.tap(s.find("plain"));
        assertEquals("0", app(OPEN));
        assertEquals("1", app(PRESSES));
    }

    @Test public void aNoticeIsNotClosedAndInNobodysWay() {
        open(KeyEvent.KEYCODE_T);
        assertNull(s.view.overlay());
        assertFalse(s.view.back());
        s.tap(s.find("plain"));
        s.view.requestFocus();
        s.type(KeyEvent.KEYCODE_ESCAPE);
        assertEquals("2", app(OPEN));
        assertEquals("1", app(PRESSES));
        // Nor does a press on it close what is behind it.
        open(KeyEvent.KEYCODE_M);
        s.tap(s.find("toast first"));
        assertEquals("10", app(OPEN));
        assertEquals("2", app(PRESSES));
        assertTrue(s.view.back());
        assertEquals("2", app(OPEN));
    }

    @Test public void aDialogKeepsEverythingElseAway() {
        NodeView plain = s.find("plain"), page = (NodeView) s.view.getChildAt(0);
        open(KeyEvent.KEYCODE_D);
        Stage.idle();
        assertSame("the core has moved the focus into it", s.find("dialog first"), focused());
        s.mouse(MotionEvent.ACTION_HOVER_MOVE, s.middle(plain), 0, 0);
        assertEquals("", heard());
        assertNull(s.view.at(s.middle(plain)[0], s.middle(plain)[1]));
        s.type(KeyEvent.KEYCODE_TAB);
        assertSame(s.find("dialog second"), focused());
        s.type(KeyEvent.KEYCODE_TAB);
        assertSame("round and round", s.find("dialog first"), focused());
        assertTrue(page.shut);
        assertFalse(s.find("dialog").shut);
        assertEquals(android.view.View.IMPORTANT_FOR_ACCESSIBILITY_NO_HIDE_DESCENDANTS, page.getImportantForAccessibility());
        heard();
        s.tap(plain);
        // The focus was seen until a finger came.
        assertEquals("FOCUS ? 1\nDISMISS ? 1 \"0\"\n", heard().replace("FRAME window 0\n", ""));
        assertEquals("0", app(OPEN));
        assertEquals("0", app(PRESSES));
        assertFalse(page.shut);
    }

    @Test public void anOpenDialogKeepsTheFocusWhenTheViewsAreMadeAnew() {
        s.find("plain").requestFocus();
        s.type(KeyEvent.KEYCODE_D);
        s.type(KeyEvent.KEYCODE_TAB);
        assertSame(s.find("dialog second"), focused());
        s.recreate();
        assertEquals("1", app(OPEN));
        assertSame(s.find("dialog second"), focused());
        android.content.res.Configuration c = new android.content.res.Configuration(s.activity().getResources().getConfiguration());
        c.uiMode ^= android.content.res.Configuration.UI_MODE_NIGHT_YES | android.content.res.Configuration.UI_MODE_NIGHT_NO;
        s.activity().getResources().updateConfiguration(c, null);
        s.view.dispatchConfigurationChanged(c);
        s.layout();
        Stage.idle();
        assertSame(s.find("dialog second"), focused());
        s.type(KeyEvent.KEYCODE_ESCAPE);
        Stage.idle();
        assertEquals("0", app(OPEN));
        assertSame("where it was before", s.find("plain"), focused());
    }

    @Test public void escapeAndBackAreNotAPressBeside() {
        open(KeyEvent.KEYCODE_M, KeyEvent.KEYCODE_S);
        s.type(KeyEvent.KEYCODE_ESCAPE);
        assertEquals("DISMISS ? 0\n", heard());
        assertEquals("8", app(OPEN));
        assertTrue(s.view.back());
        assertEquals("the core knows what goes back", "BACK window 0 code=3\n", heard());
        assertEquals("0", app(OPEN));
    }

    // ---- pointers ----

    @Test public void thePointerGoesThroughGlass() {
        s.tap(s.find("glass"));
        assertEquals("PRESS under 1\n", heard().replaceAll("(?s).*mods=48 code=4\n", ""));
    }

    @Test public void otherButtonsAreTold() {
        heard();
        NodeView board = s.find("board");
        s.mouse(MotionEvent.ACTION_DOWN, s.spot(board, 30, 15), MotionEvent.BUTTON_SECONDARY, 0);
        s.mouse(MotionEvent.ACTION_MOVE, s.spot(board, 60, 15), MotionEvent.BUTTON_SECONDARY, 0);
        s.mouse(MotionEvent.ACTION_UP, s.spot(board, 60, 15), 0, 0);
        assertEquals("POINTER board 10 5 1 code=" + (4 << 24 | 512) + " \"10.0|125.0\"\nPOINTER board 20 5 1 code=" + (4 << 24 | 513) + " \"20.0|125.0\"\nPOINTER board 20 5 1 code=514 \"20.0|125.0\"\n", heard());
        Stage.pass(1000);
        s.mouse(MotionEvent.ACTION_DOWN, s.spot(board, 30, 15), MotionEvent.BUTTON_TERTIARY, 0);
        s.mouse(MotionEvent.ACTION_UP, s.spot(board, 30, 15), 0, 0);
        assertEquals("POINTER board 10 5 1 code=" + (2 << 24 | 256) + " \"10.0|125.0\"\nPOINTER board 10 5 1 code=258 \"10.0|125.0\"\n", heard());
        // Neither presses a button, and the second one asks for the menu around it.
        s.mouse(MotionEvent.ACTION_DOWN, s.middle(s.find("in row")), MotionEvent.BUTTON_SECONDARY, 0);
        s.mouse(MotionEvent.ACTION_UP, s.middle(s.find("in row")), 0, 0);
        s.mouse(MotionEvent.ACTION_DOWN, s.middle(s.find("plain")), MotionEvent.BUTTON_TERTIARY, 0);
        s.mouse(MotionEvent.ACTION_UP, s.middle(s.find("plain")), 0, 0);
        assertEquals("CONTEXT row 30 10\n", heard());
    }

    // ---- keys ----

    @Test public void theSpaceBarHoldsAndEnterPressesAtOnce() {
        s.find("plain").requestFocus();
        heard();
        down(KeyEvent.KEYCODE_SPACE, 0);
        s.key(KeyEvent.ACTION_DOWN, KeyEvent.KEYCODE_SPACE, 0, 1);
        assertEquals("FOCUS plain 1 1\nACTIVE plain 1\n", heard());
        up(KeyEvent.KEYCODE_SPACE, 0);
        assertEquals("ACTIVE plain 0\nPRESS plain 1\n", heard());
        down(KeyEvent.KEYCODE_ENTER, 0);
        assertEquals("PRESS plain 1\n", heard());
        up(KeyEvent.KEYCODE_ENTER, 0);
        assertEquals("", heard());
        // Going elsewhere while the key is down presses nothing.
        down(KeyEvent.KEYCODE_SPACE, 0);
        down(KeyEvent.KEYCODE_TAB, 0);
        up(KeyEvent.KEYCODE_SPACE, 0);
        String got = heard();
        assertTrue(got, got.contains("ACTIVE plain 0\n") && !got.contains("PRESS"));
        assertEquals("2", app(PRESSES));
    }

    @Test public void aNodeWithKeysOfItsOwnGetsThemAll() {
        s.view.requestFocus();
        s.find("grid").requestFocus();
        s.type(KeyEvent.KEYCODE_TAB);
        s.find("grid").requestFocus();
        heard();
        s.type(KeyEvent.KEYCODE_ENTER);
        s.type(KeyEvent.KEYCODE_SPACE);
        s.type(KeyEvent.KEYCODE_PAGE_DOWN);
        assertEquals("KEY grid 1 \"Enter|\"\nKEY grid 0 \"Enter|\"\nKEY grid 1 \" | \"\nKEY grid 0 \" | \"\nKEY grid 1 \"PageDown|\"\nKEY grid 0 \"PageDown|\"\n", heard());
        assertEquals("0", app(PRESSES));
        assertEquals("nothing scrolls instead", 0, s.find("in far").around().around().getScrollY());
        // A finger still presses it.
        s.tap(s.find("grid"));
        assertEquals("1", app(PRESSES));
    }

    @Test public void theMenuKeyOpensTheNearestMenuUnderItsNode() {
        s.find("in row").requestFocus();
        heard();
        s.type(KeyEvent.KEYCODE_MENU);
        assertEquals("FOCUS in row 1 1\nCONTEXT row 0 30\n", heard());
        down(KeyEvent.KEYCODE_F10, SHIFT);
        up(KeyEvent.KEYCODE_F10, SHIFT);
        assertEquals("CONTEXT row 0 30\n", heard());
    }

    @Test public void theFocusShowsWhenKeysAreUsedAndHidesForAFinger() {
        s.find("plain").requestFocus();
        s.finger(MotionEvent.ACTION_DOWN, s.middle(s.find("under")));
        s.finger(MotionEvent.ACTION_CANCEL, s.middle(s.find("under")));
        heard();
        s.type(KeyEvent.KEYCODE_SHIFT_LEFT);
        assertFalse(heard().contains("FOCUS"));
        s.type(KeyEvent.KEYCODE_K);
        assertTrue(heard().startsWith("FOCUS plain 1 1\nKEY plain"));
        s.finger(MotionEvent.ACTION_DOWN, s.middle(s.find("under")));
        s.finger(MotionEvent.ACTION_CANCEL, s.middle(s.find("under")));
        assertEquals("FOCUS plain 1\n", heard());
    }

    @Test public void tabLeavesATextOfManyLines() {
        FieldBox note = s.find("Note").field;
        note.requestFocus();
        s.type(KeyEvent.KEYCODE_A);
        s.type(KeyEvent.KEYCODE_TAB);
        assertEquals("a", note.getText().toString());
        assertFalse(note.isFocused());
        down(KeyEvent.KEYCODE_TAB, SHIFT);
        up(KeyEvent.KEYCODE_TAB, SHIFT);
        assertTrue(note.isFocused());
    }

    @Test public void keysScrollWhatNobodyUsesThemFor() {
        NodeView far = s.find("in far").around().around();
        float d = s.view.units.density;
        s.view.requestFocus();
        s.type(KeyEvent.KEYCODE_DPAD_DOWN);
        s.watch(1000);
        assertEquals("the largest, by a line", Math.round(40 * d), far.getScrollY());
        s.type(KeyEvent.KEYCODE_PAGE_DOWN);
        s.watch(1000);
        assertEquals(Math.round((40 + 175) * d), far.getScrollY());
        // Quick ones add up.
        s.type(KeyEvent.KEYCODE_DPAD_DOWN);
        s.type(KeyEvent.KEYCODE_DPAD_DOWN);
        s.watch(1000);
        assertEquals(Math.round((40 + 175 + 80) * d), far.getScrollY());
        down(KeyEvent.KEYCODE_SPACE, SHIFT);
        up(KeyEvent.KEYCODE_SPACE, SHIFT);
        s.watch(1000);
        assertEquals(Math.round((40 + 80) * d), far.getScrollY());
        s.type(KeyEvent.KEYCODE_MOVE_END);
        s.watch(1000);
        assertEquals(Math.round(800 * d), far.getScrollY());
        // The app takes this one itself.
        s.type(KeyEvent.KEYCODE_DPAD_UP);
        s.watch(1000);
        assertEquals("100", app(PRESSES));
        s.type(KeyEvent.KEYCODE_MOVE_HOME);
        s.watch(1000);
        assertEquals(0, far.getScrollY());
        // From inside of a node that scrolls, and not from a field.
        s.find("Note").field.requestFocus();
        s.type(KeyEvent.KEYCODE_DPAD_DOWN);
        s.watch(500);
        assertEquals(0, far.getScrollY());
        s.find("in far").requestFocus();
        s.type(KeyEvent.KEYCODE_DPAD_DOWN);
        s.watch(1000);
        assertEquals(Math.round(40 * d), far.getScrollY());
    }

    @Test public void theArrowsOfARemoteControlMoveTheFocus() {
        s.view.requestFocus();
        assertTrue(remote(KeyEvent.KEYCODE_DPAD_DOWN));
        assertSame("the first one", s.find("plain"), focused());
        assertTrue(remote(KeyEvent.KEYCODE_DPAD_DOWN));
        assertSame(s.find("grid"), focused());
        assertTrue(remote(KeyEvent.KEYCODE_DPAD_DOWN));
        assertSame("it has keys of its own", s.find("grid"), focused());
        // What it goes to comes into sight, and where nothing follows it scrolls.
        NodeView inside = s.find("in far"), far = inside.around().around();
        far.scrolling.to(0, 130);
        s.find("Line").field.requestFocus();
        for (int i = 0; i < 6 && focused() != inside; i++) assertTrue(remote(KeyEvent.KEYCODE_DPAD_DOWN));
        assertSame(inside, focused());
        assertEquals("it comes into sight", 40 * 3, far.getScrollY());
        int before = far.getScrollY();
        assertTrue(remote(KeyEvent.KEYCODE_DPAD_DOWN));
        s.watch(1000);
        assertSame(inside, focused());
        assertTrue(far.getScrollY() != before);
        open(KeyEvent.KEYCODE_M);
        s.find("menu second").requestFocus();
        remote(KeyEvent.KEYCODE_DPAD_DOWN);
        assertSame("an overlay keeps it", s.find("menu second"), focused());
    }

    private boolean remote(int code) {
        long now = android.os.SystemClock.uptimeMillis();
        boolean used = s.view.dispatchKeyEvent(new KeyEvent(now, now, KeyEvent.ACTION_DOWN, code, 0, 0, 77, 0, 0, android.view.InputDevice.SOURCE_DPAD));
        s.view.dispatchKeyEvent(new KeyEvent(now, now, KeyEvent.ACTION_UP, code, 0, 0, 77, 0, 0, android.view.InputDevice.SOURCE_DPAD));
        Stage.idle();
        return used;
    }

    // ---- fields ----

    private static InputConnection type(FieldBox f) {
        f.requestFocus();
        return f.onCreateInputConnection(new EditorInfo());
    }

    @Test public void aWordThatIsBeingWrittenIsLeftAlone() {
        FieldBox f = s.find("Line").field;
        InputConnection c = type(f);
        c.setComposingText("ha", 1);
        Stage.idle();
        assertEquals("HA", app(LINE));
        assertEquals("the app's text would end the word", "ha", f.getText().toString());
        assertEquals(0, BaseInputConnection.getComposingSpanStart(f.getText()));
        c.setComposingText("hal", 1);
        Stage.idle();
        assertEquals("hal", f.getText().toString());
        c.finishComposingText();
        Stage.idle();
        assertEquals("HAL", f.getText().toString());
        assertEquals(3, f.getSelectionStart());
        // Without a word in the making the app's text comes at once.
        c.commitText("lo", 1);
        Stage.idle();
        assertEquals("HALLO", f.getText().toString());
        assertEquals("HALLO", app(LINE));
    }

    @Test public void theUserIsAheadOfTheApp() {
        FieldBox f = s.find("Note").field;
        f.requestFocus();
        Stage.idle();
        f.getText().append("a");
        // The app draws again for another reason before it has heard of the letter.
        ears.step(s.view, new byte[0], 0);
        s.view.apply(new Script().content(NodeView.of(f).id, Script.field("", "Note", true)).end());
        assertEquals("a", f.getText().toString());
        Stage.idle();
        assertEquals("1", app(NOTE));
        assertEquals("a", f.getText().toString());
    }

    @Test public void selectionsAreToldInBytes() {
        FieldBox f = s.find("Line").field;
        f.requestFocus();
        f.getText().append("A\u00c4\u20ac\ud83d\ude00B");
        Stage.idle();
        String got = heard();
        assertTrue(got, got.endsWith("TEXT Line 0 \"A\u00c4\u20ac\ud83d\ude00B\"\nSELECT Line 11 11\n"));
        f.setSelection(1, 3);
        Stage.idle();
        assertEquals("SELECT Line 1 6\n", heard());
        f.setSelection(5, 2);
        Stage.idle();
        assertEquals("SELECT Line 3 10\n", heard());
        // The other field did not ask.
        s.find("Note").field.requestFocus();
        s.find("Note").field.getText().append("x");
        Stage.idle();
        assertFalse(heard().contains("SELECT Note"));
    }

    @Test public void aLineStaysALine() {
        FieldBox f = s.find("Line").field;
        f.requestFocus();
        f.getText().insert(0, "a\nb\r\nc\n");
        Stage.idle();
        assertEquals("A B C", app(LINE));
        s.find("Note").field.getText().insert(0, "a\nb");
        Stage.idle();
        assertEquals("3", app(NOTE));
        down(KeyEvent.KEYCODE_ENTER, SHIFT);
        up(KeyEvent.KEYCODE_ENTER, SHIFT);
        assertEquals("A B C", f.getText().toString());
    }

    @Test public void enterThatMovesTheFocusDoesSoOnce() {
        FieldBox f = s.find("Line").field;
        f.requestFocus();
        heard();
        down(KeyEvent.KEYCODE_ENTER, 0);
        // As an app does that goes on to the next field.
        s.view.apply(Script.focus(s.find("Note").id));
        up(KeyEvent.KEYCODE_ENTER, 0);
        Stage.idle();
        assertTrue(s.find("Note").field.isFocused());
        String got = heard();
        assertEquals(got, 1, got.split("SUBMIT", -1).length - 1);
        assertEquals("", s.find("Note").field.getText().toString());
    }

    // ---- links and screen readers ----

    @Test public void aLinkIsTheAppsBusiness() {
        NodeView n = s.find("all of it leads on");
        heard();
        android.widget.TextView t = (android.widget.TextView) n.inner;
        android.text.style.ClickableSpan[] all = ((android.text.Spanned) t.getText()).getSpans(0, t.length(), android.text.style.ClickableSpan.class);
        assertEquals(1, all.length);
        all[0].onClick(t);
        assertTrue(heard().startsWith("LINK "));
        // This core leaves the address to the host.
        assertEquals("https://example.com/on", shadowOf(s.activity()).getNextStartedActivity().getDataString());
        assertNull(shadowOf(s.activity()).getNextStartedActivity());
    }

    @Test public void aScreenReaderMovesASliderOfTheApp() {
        NodeView knob = s.find("knob");
        heard();
        AccessibilityNodeInfo i = knob.createAccessibilityNodeInfo();
        assertEquals("android.widget.SeekBar", i.getClassName().toString());
        assertTrue(i.getActionList().contains(AccessibilityNodeInfo.AccessibilityAction.ACTION_SCROLL_FORWARD));
        assertTrue(knob.performAccessibilityAction(AccessibilityNodeInfo.ACTION_SCROLL_FORWARD, null));
        assertTrue(knob.performAccessibilityAction(AccessibilityNodeInfo.ACTION_SCROLL_BACKWARD, null));
        assertEquals("KEY knob 1 \"ArrowUp|\"\nKEY knob 0 \"ArrowUp|\"\nKEY knob 1 \"ArrowDown|\"\nKEY knob 0 \"ArrowDown|\"\n", heard());
    }

    // ---- what the system covers ----

    @Test @Config(sdk = 36) public void anAppInTheWholeViewHearsWhatIsCovered() {
        heard();
        s.view.setAvoidsSystem(false);
        s.view.dispatchApplyWindowInsets(new WindowInsets.Builder()
                .setInsets(WindowInsets.Type.statusBars(), Insets.of(0, 90, 0, 0)).setInsets(WindowInsets.Type.navigationBars(), Insets.of(0, 0, 0, 60))
                .setInsets(WindowInsets.Type.ime(), Insets.of(0, 0, 0, 900)).build());
        s.layout();
        assertEquals("ENV window 411 " + Ears.number(s.view.getHeight() / 3.0) + " 3 mods=48 code=4 \"30.0|0.0|20.0|0.0|300.0\"\n", heard());
        assertEquals(0, s.view.originY());
        s.view.setAvoidsSystem(true);
        s.layout();
        assertEquals("ENV window 411 " + Ears.number((s.view.getHeight() - 990) / 3.0) + " 3 mods=48 code=4\n", heard());
    }

    @Test @Config(sdk = 28) @SuppressWarnings("deprecation") public void theKeyboardIsToldFromTheBarOnOlderVersions() {
        assertEquals(new Rect(), SafeArea.of(s.view, null).all());
        Rect bar = new Rect(0, 90, 0, 60);
        WindowInsets bars = insets(new Rect(0, 90, 0, 60), bar), typing = insets(new Rect(0, 90, 0, 900), bar);
        SafeArea a = SafeArea.older(bars, bars, new SafeArea());
        assertEquals(bar, a.bars);
        assertEquals(0, a.keyboard);
        a = SafeArea.older(typing, typing, new SafeArea());
        assertEquals(bar, a.bars);
        assertEquals(900, a.keyboard);
        assertEquals(new Rect(0, 90, 0, 900), a.all());
        // A view that hangs in others may get insets that have lost what the bar always has.
        a = SafeArea.older(insets(new Rect(0, 0, 0, 60), new Rect()), bars, new SafeArea());
        assertEquals(0, a.keyboard);
        assertEquals(60, a.bars.bottom);
        // The view gets them as the platform hands them down.
        s.view.dispatchApplyWindowInsets(typing);
        s.layout();
        assertEquals(90, s.view.originY());
        assertTrue(heard().contains("ENV window 411 " + Ears.number((s.view.getHeight() - 990) / 3.0) + " 3 "));
    }

    /** Only Android itself makes these in version 9. */
    private static WindowInsets insets(Rect covered, Rect always) {
        return org.robolectric.util.ReflectionHelpers.callConstructor(WindowInsets.class, from(Rect.class, covered), from(Rect.class, null), from(Rect.class, always),
                from(boolean.class, false), from(boolean.class, false), from(android.view.DisplayCutout.class, null));
    }

    private static <T> org.robolectric.util.ReflectionHelpers.ClassParameter<T> from(Class<T> type, T value) {
        return org.robolectric.util.ReflectionHelpers.ClassParameter.from(type, value);
    }

    // ---- taking views away ----

    @Test public void whatIsGoneSaysNothing() {
        open(KeyEvent.KEYCODE_M);
        NodeView first = s.find("menu first");
        first.requestFocus();
        Stage.idle();
        heard();
        // Pressed in the same moment as the app takes it away.
        first.send(Events.PRESS, 1);
        s.view.apply(Script.remove(first.id));
        first.send(Events.PRESS, 1);
        Stage.idle();
        assertFalse(heard().contains("PRESS"));
        assertFalse("the focus is not lost with it", s.view.findFocus() == null);
    }

    @Test public void everythingIsNamedOnce() {
        Map<String, Integer> names = new HashMap<>();
        for (NodeView n : s.all()) if (n.getContentDescription() != null) names.merge(n.getContentDescription().toString(), 1, Integer::sum);
        for (Map.Entry<String, Integer> e : names.entrySet()) assertEquals(e.getKey(), 1, (int) e.getValue());
        TreeTest.compare(s);
        Stage.show(s.picture(), "rules");
    }
}
