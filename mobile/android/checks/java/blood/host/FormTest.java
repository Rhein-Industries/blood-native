package blood.host;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertNull;
import static org.junit.Assert.assertSame;
import static org.junit.Assert.assertTrue;
import static org.junit.Assert.fail;

import android.content.pm.ActivityInfo;
import android.content.res.Configuration;
import android.os.Bundle;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;
import android.view.accessibility.AccessibilityNodeInfo;
import org.junit.After;
import org.junit.Test;
import org.junit.runner.RunWith;
import org.robolectric.RobolectricTestRunner;
import org.robolectric.annotation.Config;
import org.robolectric.annotation.GraphicsMode;
import org.robolectric.util.ReflectionHelpers;

/** Uses the form as a person would, and asks the app what it understood. */
@RunWith(RobolectricTestRunner.class)
@GraphicsMode(GraphicsMode.Mode.NATIVE)
@Config(sdk = {28, 36}, qualifiers = "w411dp-h823dp-xxhdpi")
public class FormTest {
    private static final int PRESSES = 0, TICKED = 1, FLIPPED = 2, NAME = 3, NOTES = 4, LEVEL = 5, CARDS = 6, OPEN = 7, TOCKS = 8, LOG = 9;

    private Stage s = new Stage(Stage.program(""));

    @After public void close() {
        s.close();
    }

    private String app(int field) {
        String[] f = s.saved().split("\n")[0].split("\t", -1);
        return f[field];
    }

    @Test public void looksLikeAForm() {
        Stage.show(s.picture(), "form");
        TreeTest.compare(s);
    }

    @Test public void aTapPressesOnceUntilTheButtonIsDisabled() {
        s.tap(s.find("Press 0"));
        assertEquals("1", app(PRESSES));
        s.tap(s.find("Press 1"));
        s.tap(s.find("Press 2"));
        assertEquals("2", app(PRESSES));
        assertFalse(s.find("Press 2").control.view.isEnabled());
    }

    @Test public void controlsFollowTheUserAndTheApp() {
        s.tap(s.find("Tick"));
        assertEquals("true", app(TICKED));
        assertTrue(((android.widget.CheckBox) s.find("Tick").control.view).isChecked());
        s.tap(s.find("Flip"));
        assertEquals("true", app(FLIPPED));
        NodeView bar = slider();
        s.tap(bar);
        assertEquals(50, Double.parseDouble(app(LEVEL)), 1);
        s.swipe(s.middle(bar), s.spot(bar, bar.getWidth() - 1, bar.getHeight() / 2f), 5);
        Stage.idle();
        assertEquals(100, Double.parseDouble(app(LEVEL)), 0.01);
    }

    private NodeView slider() {
        for (NodeView n : s.all()) if (n.control != null && n.control.kind == ControlBox.SLIDER) return n;
        throw new AssertionError();
    }

    @Test public void typingKeepsTextAndCursorAndRefusedTextIsPutBack() {
        FieldBox f = s.find("Name").field;
        s.tap(s.find("Name"));
        assertTrue(f.isFocused());
        f.getText().insert(0, "abd");
        f.setSelection(2);
        f.getText().insert(2, "c");
        Stage.idle();
        assertEquals("abcd", app(NAME));
        assertEquals(3, f.getSelectionStart());
        // The app takes four letters at most.
        f.getText().insert(3, "x");
        Stage.idle();
        assertEquals("abcd", app(NAME));
        assertEquals("abcd", f.getText().toString());
        assertEquals(3, f.getSelectionStart());
    }

    @Test public void theKeyboardOfTheScreenTypesAndSubmits() {
        FieldBox f = s.find("Name").field;
        f.requestFocus();
        android.view.inputmethod.EditorInfo info = new android.view.inputmethod.EditorInfo();
        android.view.inputmethod.InputConnection c = f.onCreateInputConnection(info);
        assertEquals(android.view.inputmethod.EditorInfo.IME_ACTION_DONE, info.imeOptions & android.view.inputmethod.EditorInfo.IME_MASK_ACTION);
        c.setComposingText("h\u00e4", 1);
        Stage.idle();
        assertEquals("h\u00e4", app(NAME));
        // The word is still being written while the app has answered.
        assertEquals(0, android.view.inputmethod.BaseInputConnection.getComposingSpanStart(f.getText()));
        c.commitText("ha", 1);
        c.performEditorAction(android.view.inputmethod.EditorInfo.IME_ACTION_DONE);
        Stage.idle();
        assertEquals("ha", app(NAME));
        assertEquals("sent ", app(LOG));
    }

    @Test public void enterSubmitsALineAndBreaksANote() {
        s.find("Name").field.requestFocus();
        s.type(KeyEvent.KEYCODE_B);
        s.type(KeyEvent.KEYCODE_ENTER);
        assertEquals("b", app(NAME));
        assertEquals("sent ", app(LOG));
        s.find("Notes").field.requestFocus();
        s.type(KeyEvent.KEYCODE_A);
        s.type(KeyEvent.KEYCODE_ENTER);
        assertEquals("2", app(NOTES));
        assertEquals("a\n", s.find("Notes").field.getText().toString());
    }

    @Test public void aCardUpdatesFocusesAndReveals() {
        NodeView list = s.kind(Wire.SCROLL);
        s.tap(s.find("Card 0"));
        assertEquals("1", app(CARDS));
        assertTrue(s.find("Name").field.isFocused());
        assertEquals(Math.round(160 * s.view.units.density), list.getScrollY());
    }

    @Test public void aSwipeScrollsAndPressesNothing() {
        NodeView list = s.kind(Wire.SCROLL);
        float[] from = s.middle(list), to = {from[0], from[1] - 100};
        s.swipe(from, to, 4);
        assertTrue("moved by " + list.getScrollY(), list.getScrollY() == 100 - android.view.ViewConfiguration.get(s.activity()).getScaledTouchSlop());
        int left = list.getScrollY();
        s.watch(2000);
        assertTrue("goes on by itself", list.getScrollY() > left);
        assertTrue(list.getScrollY() <= Math.round((20 * 20 - 60) * s.view.units.density));
        // The core has heard where it stands, and says so with the next update.
        s.view.requestFocus();
        s.type(KeyEvent.KEYCODE_K);
        TreeTest.compare(s);
    }

    @Test public void keysReachThePage() {
        s.view.requestFocus();
        s.type(KeyEvent.KEYCODE_K);
        assertTrue(s.key(KeyEvent.ACTION_DOWN, KeyEvent.KEYCODE_DPAD_UP, 0, 0));
        s.key(KeyEvent.ACTION_DOWN, KeyEvent.KEYCODE_S, KeyEvent.META_CTRL_ON | KeyEvent.META_CTRL_LEFT_ON, 0);
        s.key(KeyEvent.ACTION_DOWN, KeyEvent.KEYCODE_A, KeyEvent.META_SHIFT_ON | KeyEvent.META_SHIFT_LEFT_ON, 0);
        s.type(KeyEvent.KEYCODE_ESCAPE);
        // The core decides whether the page hears of Escape as a key too.
        assertEquals("key:k/k/0 key:ArrowUp//0 key:s//2 key:A/A/1 escape ", app(LOG).replace("key:Escape//0 ", ""));
    }

    @Test public void anOverlayClosesByBackByEscapeAndByATouchBeside() {
        s.tap(s.find("Open"));
        NodeView menu = s.view.overlay(), open = null;
        for (NodeView n : s.all()) if (n.control != null && n.control.view instanceof android.widget.Button && "Open".contentEquals(((android.widget.Button) n.control.view).getText())) open = n;
        assertEquals(open.getBottom(), menu.getTop() - s.view.originY(), 0);
        Stage.show(s.picture(), "menu");
        assertTrue(s.view.back());
        assertEquals("false", app(OPEN));
        assertNull(s.view.overlay());
        assertFalse(s.view.back());

        s.tap(open);
        s.type(KeyEvent.KEYCODE_ESCAPE);
        assertEquals("false", app(OPEN));
        assertEquals("", app(LOG));

        s.tap(open);
        s.tap(s.find("Press 0"));
        assertEquals("false", app(OPEN));
        assertEquals("0", app(PRESSES));

        s.tap(open);
        s.tap(s.find("Menu"));
        assertEquals("item ", app(LOG));
        assertEquals("true", app(OPEN));
    }

    @Test @Config(sdk = 28) public void backIsAKeyOnOlderVersions() {
        s.tap(s.find("Open"));
        assertTrue(s.key(KeyEvent.ACTION_DOWN, KeyEvent.KEYCODE_BACK, 0, 0));
        assertTrue(s.key(KeyEvent.ACTION_UP, KeyEvent.KEYCODE_BACK, 0, 0));
        assertEquals("false", app(OPEN));
        assertFalse(s.key(KeyEvent.ACTION_DOWN, KeyEvent.KEYCODE_BACK, 0, 0));
        assertFalse(s.key(KeyEvent.ACTION_UP, KeyEvent.KEYCODE_BACK, 0, 0));
    }

    @Test @Config(sdk = 36) public void backIsACallbackOnNewerVersions() {
        // As the manifest of an app does.
        ReflectionHelpers.callInstanceMethod(s.activity().getApplicationInfo(), "setEnableOnBackInvokedCallback", ReflectionHelpers.ClassParameter.from(boolean.class, true));
        android.window.OnBackInvokedDispatcher d = s.view.findOnBackInvokedDispatcher();
        android.window.OnBackInvokedCallback before = ReflectionHelpers.callInstanceMethod(d, "getTopCallback");
        s.tap(s.find("Open"));
        android.window.OnBackInvokedCallback now = ReflectionHelpers.callInstanceMethod(d, "getTopCallback");
        assertTrue(now != null && now != before);
        now.onBackInvoked();
        assertEquals("false", app(OPEN));
        // The app leaves back to the system again.
        assertSame(before, ReflectionHelpers.callInstanceMethod(d, "getTopCallback"));
    }

    @Test public void messagesComeLater() {
        s.tap(s.find("Later"));
        Stage.pass(30);
        assertEquals("0", app(TOCKS));
        Stage.pass(30);
        assertEquals("1", app(TOCKS));
    }

    @Test public void aPadHearsOfFingersMiceAndWheels() {
        NodeView pad = null;
        for (NodeView n : s.all()) if ((n.wants & Wire.WANTS_WHEEL) != 0) pad = n;
        float d = s.view.units.density;
        s.finger(MotionEvent.ACTION_DOWN, s.spot(pad, 10 * d, 10 * d));
        s.finger(MotionEvent.ACTION_MOVE, s.spot(pad, 30 * d, 20 * d));
        s.finger(MotionEvent.ACTION_UP, s.spot(pad, 30 * d, 20 * d));
        s.wheel(s.spot(pad, 5 * d, 5 * d), -1);
        assertEquals("Down:10,10:1 Move:30,20:1 Up:30,20:1 wheel:1 ", app(LOG).replace(".0", "").replace("Phase.", ""));
        s.finger(MotionEvent.ACTION_DOWN, s.spot(pad, 40 * d, 10 * d));
        Stage.pass(1000);
        s.finger(MotionEvent.ACTION_UP, s.spot(pad, 40 * d, 10 * d));
        String log = app(LOG).replace(".0", "").replace("Phase.", "");
        assertTrue(log, log.endsWith("menu:40,10 "));
        assertTrue(log, log.contains("Cancel:40,10"));
    }

    @Test public void quitFinishesTheActivity() {
        s.tap(s.find("Quit"));
        assertTrue(s.activity().isFinishing());
    }

    /** Presses the button with the bug in it, and lets what comes of that happen. */
    private void trap() {
        s.tap(s.find("Trap"));
        Stage.pass(50);
        s.layout();
    }

    @Test public void aTrapReachesAListenerAndTheAppGoesOn() {
        java.util.List<RuntimeException> heard = new java.util.ArrayList<>();
        s.view.setTrapListener((view, why) -> {
            assertSame(s.view, view);
            heard.add(why);
        });
        s.tap(s.find("Press 0"));
        s.kind(Wire.SCROLL).scrolling.to(0, 90);
        org.robolectric.shadows.ShadowLog.clear();
        trap();
        assertEquals(1, heard.size());
        assertTrue(heard.get(0) instanceof Trap);
        String why = heard.get(0).getMessage();
        assertTrue(why, why.contains("index") || why.contains("bounds"));
        // The log of the device has it, too.
        boolean logged = false;
        for (org.robolectric.shadows.ShadowLog.LogItem l : org.robolectric.shadows.ShadowLog.getLogsForTag("blood")) logged |= l.msg.contains(why);
        assertTrue(logged);
        // All is as it was before, and the app has heard of it.
        assertFalse(s.view.hasStopped());
        s.find("Press 1");
        assertEquals(90, s.kind(Wire.SCROLL).getScrollY());
        assertTrue(s.saved().split("\n")[0].endsWith("failed "));
        TreeTest.compare(s);
        s.tap(s.find("Press 1"));
        s.find("Press 2");
        s.picture();
    }

    @Test public void anAppThatFailsAgainAndAgainIsOver() {
        boolean[] over = {false};
        s.view.setTrapListener((view, why) -> over[0] = view.hasStopped());
        for (int i = 0; i < 3; i++) trap();
        assertFalse(over[0]);
        // Something that goes well gives it new chances.
        s.tap(s.find("Press 0"));
        for (int i = 0; i < 3; i++) trap();
        assertFalse(over[0]);
        trap();
        assertTrue(over[0]);
        // What it showed is still there, and nothing that the user does with it goes wrong.
        s.tap(s.find("Trap"));
        s.tap(s.find("Press 1"));
        s.type(KeyEvent.KEYCODE_TAB);
        s.picture();
        // Another program can take its place.
        s.view.show(Stage.program(""));
        s.layout();
        Stage.pass(50);
        assertFalse(s.view.hasStopped());
        s.tap(s.find("Press 0"));
        s.find("Press 1");
    }

    @Test public void theActivityShowsAnAppThatIsOverAndStartsAgain() {
        for (int i = 0; i < 4; i++) trap();
        android.view.ViewGroup page = s.activity().findViewById(android.R.id.content);
        java.util.ArrayList<View> texts = new java.util.ArrayList<>();
        page.findViewsWithText(texts, "This app has stopped", View.FIND_VIEWS_WITH_TEXT);
        assertEquals(1, texts.size());
        texts.clear();
        page.findViewsWithText(texts, "Start again", View.FIND_VIEWS_WITH_TEXT);
        assertTrue(texts.get(0).performClick());
        s.view = ((AppActivity) s.activity()).view();
        s.layout();
        Stage.pass(50);
        s.find("Press 0");
    }

    // ---- staying alive ----

    @Test public void theAppComesBackAfterItsProcessEnded() {
        s.tap(s.find("Press 0"));
        s.tap(s.find("Tick"));
        s.find("Name").field.requestFocus();
        s.find("Name").field.getText().insert(0, "ab");
        s.find("Name").field.setSelection(1);
        s.kind(Wire.SCROLL).scrolling.to(0, 90);
        Stage.idle();
        Bundle out = new Bundle();
        s.controller.pause().stop().saveInstanceState(out);
        s.controller.destroy();
        // The first program is gone, so what follows comes from the bundle alone.
        s = new Stage(null, out);
        assertEquals("1", app(PRESSES));
        assertEquals("true", app(TICKED));
        assertEquals("ab", s.find("Name").field.getText().toString());
        assertTrue(s.find("Name").field.isFocused());
        assertEquals(1, s.find("Name").field.getSelectionStart());
        assertEquals(90, s.kind(Wire.SCROLL).getScrollY());
        TreeTest.compare(s);
    }

    @Test public void anotherActivityShowsTheSameProgram() {
        s.tap(s.find("Press 0"));
        s.kind(Wire.SCROLL).scrolling.to(0, 90);
        Program before = s.view.program();
        s.recreate();
        assertSame(before, s.view.program());
        assertEquals("1", app(PRESSES));
        assertEquals(90, s.kind(Wire.SCROLL).getScrollY());
        s.tap(s.find("Press 1"));
        assertEquals("2", app(PRESSES));
        TreeTest.compare(s);
    }

    @Test public void largerTextAndTheNightMakeTheViewsAnew() {
        NodeView old = s.find("Press 0");
        int height = old.getHeight();
        s.find("Name").field.requestFocus();
        Configuration c = new Configuration(s.activity().getResources().getConfiguration());
        c.fontScale = 2;
        c.uiMode = c.uiMode & ~Configuration.UI_MODE_NIGHT_MASK | Configuration.UI_MODE_NIGHT_YES;
        int ink = s.view.units.ink;
        s.controller.get().getResources().updateConfiguration(c, null);
        s.view.dispatchConfigurationChanged(c);
        Stage.idle();
        s.layout();
        assertTrue(s.find("Press 0") != old);
        assertTrue(s.find("Press 0").getHeight() > height);
        assertTrue(s.find("Name").field.isFocused());
        assertTrue(android.graphics.Color.luminance(ink) < 0.2 && android.graphics.Color.luminance(s.view.units.ink) > 0.5);
        TreeTest.compare(s);
        s.tap(s.find("Press 0"));
        assertEquals("1", app(PRESSES));
        Stage.show(s.picture(), "night");
    }

    @Test public void typedTextSurvivesAnotherSizeOfText() {
        FieldBox old = s.find("Name").field;
        old.requestFocus();
        s.type(KeyEvent.KEYCODE_A);
        s.type(KeyEvent.KEYCODE_B);
        s.type(KeyEvent.KEYCODE_DPAD_LEFT);
        Configuration c = new Configuration(s.activity().getResources().getConfiguration());
        c.fontScale = 2;
        s.controller.get().getResources().updateConfiguration(c, null);
        s.view.dispatchConfigurationChanged(c);
        Stage.idle();
        s.layout();
        FieldBox f = s.find("Name").field;
        assertTrue(f != old);
        assertEquals("ab", f.getText().toString());
        assertEquals("ab", app(NAME));
        assertTrue(f.isFocused());
        assertEquals(1, f.getSelectionStart());
        s.type(KeyEvent.KEYCODE_C);
        assertEquals("acb", f.getText().toString());
        assertEquals("acb", app(NAME));
    }

    @Config(sdk = 36)
    @Test public void whoWantsBoldTextGetsIt() {
        double plain = s.view.measure(Wire.TEXT, Script.text("Card 0", 14, false).part(), -1, -1, 1e9)[0];
        Configuration c = new Configuration(s.activity().getResources().getConfiguration());
        c.fontWeightAdjustment = 300;
        s.controller.get().getResources().updateConfiguration(c, null);
        s.view.dispatchConfigurationChanged(c);
        Stage.idle();
        s.layout();
        double bold = s.view.measure(Wire.TEXT, Script.text("Card 0", 14, false).part(), -1, -1, 1e9)[0];
        assertTrue(plain + " to " + bold, bold > plain);
        assertEquals(700, s.find("Card 0").text.fit(300).getPaint().getTypeface().getWeight());
        // As bold as the text it was measured with, and not twice.
        assertEquals(700, s.find("Name").field.getPaint().getTypeface().getWeight());
        TreeTest.compare(s);
    }

    // ---- narrow boxes ----

    @Test public void onlyABoxThatIsNarrowerBreaksAWord() {
        byte[] text = Script.text("a longer line of text", 14, false).part();
        double word = s.view.measure(Wire.TEXT, Script.text("longer", 14, false).part(), -1, -1, 1e9)[0];
        double[] least = s.view.measure(Wire.TEXT, text, -1, -1, 0), some = s.view.measure(Wire.TEXT, text, -1, -1, 20), given = s.view.measure(Wire.TEXT, text, 20, -1, 20);
        assertEquals(word, least[0], 0.7);
        assertEquals(least[0], some[0], 0);
        assertEquals(20, given[0], 0);
        assertTrue(given[1] > some[1]);
    }

    @Test public void aLabelThatIsTooLongGoesOnInTheNextLine() {
        for (int kind : new int[] {ControlBox.BUTTON, ControlBox.CHECKBOX}) {
            byte[] tick = Script.control(kind, 0, 0, 1, "I have read the terms and take them as they are").part();
            double[] own = s.view.measure(Wire.CONTROL, tick, -1, -1, 1e9), narrow = s.view.measure(Wire.CONTROL, tick, 150, -1, 150);
            double[] least = s.view.measure(Wire.CONTROL, tick, -1, -1, 0), room = s.view.measure(Wire.CONTROL, tick, -1, -1, 200);
            assertEquals(150, narrow[0], 0);
            assertTrue(own[1] + " to " + narrow[1], narrow[1] > own[1] + 10);
            assertTrue(least[0] < 150 && least[0] > 40 && least[1] > narrow[1]);
            assertTrue(room[0] <= 200 && room[0] > 150 && room[1] >= own[1] && room[1] <= narrow[1]);
        }
    }

    // ---- screen readers ----

    @Test public void aScreenReaderReadsAndPresses() {
        NodeView card = s.find("Card 0").around();
        AccessibilityNodeInfo i = card.createAccessibilityNodeInfo();
        assertTrue(i.isClickable());
        assertEquals("android.widget.Button", i.getClassName().toString());
        assertTrue(card.performAccessibilityAction(AccessibilityNodeInfo.ACTION_CLICK, null));
        assertEquals("1", app(CARDS));
        assertEquals("Card 1", s.find("Card 1").createAccessibilityNodeInfo().getText().toString());
        AccessibilityNodeInfo list = s.kind(Wire.SCROLL).createAccessibilityNodeInfo();
        assertTrue(list.isScrollable());
        assertTrue(s.find("Tick").control.view.performAccessibilityAction(AccessibilityNodeInfo.ACTION_CLICK, null));
        Stage.idle();
        assertEquals("true", app(TICKED));
        NodeView bar = slider();
        AccessibilityNodeInfo level = bar.control.view.createAccessibilityNodeInfo();
        assertEquals("android.widget.SeekBar", level.getClassName().toString());
        Bundle to = new Bundle();
        to.putFloat(AccessibilityNodeInfo.ACTION_ARGUMENT_PROGRESS_VALUE, level.getRangeInfo().getMax());
        assertTrue(bar.control.view.performAccessibilityAction(AccessibilityNodeInfo.AccessibilityAction.ACTION_SET_PROGRESS.getId(), to));
        Stage.idle();
        assertEquals(100, Double.parseDouble(app(LEVEL)), 0.01);
        AccessibilityNodeInfo off = s.find("Press 0").control.view.createAccessibilityNodeInfo();
        assertTrue(off.isEnabled());
        assertEquals("Press 0", off.getText().toString());
        s.tap(s.find("Press 0"));
        s.tap(s.find("Press 1"));
        assertFalse(s.find("Press 2").control.view.createAccessibilityNodeInfo().isEnabled());
    }
}
