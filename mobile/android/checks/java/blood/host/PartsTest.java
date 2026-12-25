package blood.host;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertNotNull;
import static org.junit.Assert.assertTrue;
import static org.robolectric.Shadows.shadowOf;

import android.content.ClipData;
import android.content.ClipboardManager;
import android.content.Context;
import android.graphics.Bitmap;
import android.text.InputType;
import android.text.SpannableString;
import android.text.style.BackgroundColorSpan;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;
import android.view.inputmethod.EditorInfo;
import android.view.inputmethod.InputConnection;
import android.view.inputmethod.InputMethodManager;
import org.junit.After;
import org.junit.Test;
import org.junit.runner.RunWith;
import org.robolectric.RobolectricTestRunner;
import org.robolectric.annotation.Config;
import org.robolectric.annotation.GraphicsMode;

/** Fingers and keyboards on components of base and on nodes that draw themselves: see parts.blood. */
@RunWith(RobolectricTestRunner.class)
@GraphicsMode(GraphicsMode.Mode.NATIVE)
@Config(sdk = {28, 36}, qualifiers = "w411dp-h823dp-xxhdpi")
public class PartsTest {
    private Stage s;

    private void open(String page) {
        s = new Stage(Stage.program("parts " + page));
        Stage.pass(400);
    }

    @After public void close() {
        s.close();
    }

    /** What the app has noted so far. */
    private String log() {
        return s.saved().split("\n")[0].split("\t", -1)[1];
    }

    private static float px(double points) {
        return (float) points * 3;
    }

    /** The scrolling node around the text. */
    private NodeView scroller(String inside) {
        for (NodeView n = s.find(inside); n != null; n = n.around()) if (n.scrolling != null) return n;
        throw new AssertionError("nothing scrolls around " + inside);
    }

    private float[] on(String text) {
        return s.middle(s.find(text));
    }

    private static float[] by(float[] at, double x, double y) {
        return new float[] {at[0] + px(x), at[1] + px(y)};
    }

    /** Moves the finger in steps of 10 points, as a finger does. */
    private float[] drag(float[] from, double x, double y) {
        int steps = (int) Math.ceil(Math.max(Math.abs(x), Math.abs(y)) / 10);
        for (int i = 1; i <= steps; i++) {
            Stage.pass(16);
            s.finger(MotionEvent.ACTION_MOVE, by(from, x * i / steps, y * i / steps));
        }
        return by(from, x, y);
    }

    private void still(float[] at) {
        Stage.pass(200);
        s.finger(MotionEvent.ACTION_MOVE, at);
        Stage.pass(200);
        s.finger(MotionEvent.ACTION_UP, at);
    }

    // ---- pull to refresh ----

    @Test public void anAreaIsPulledAtItsTopAndScrollsOtherwise() {
        open("pull");
        NodeView list = scroller("Row 1");
        // Up: the rows go.
        float[] at = on("Row 5");
        s.finger(MotionEvent.ACTION_DOWN, at);
        at = drag(at, 0, -100);
        assertTrue("" + list.getScrollY(), list.getScrollY() >= px(80));
        // Down again without letting go: back to the top, and on from there the whole area is pulled.
        at = drag(at, 0, 100);
        assertEquals(0, list.getScrollY());
        assertEquals("", log());
        at = drag(at, 0, 250);
        Stage.idle();
        assertTrue("the rows come down with the finger", list.shown().transform[1] > 20);
        still(at);
        assertEquals("reload ", log());
        assertEquals(0, list.getScrollY());
        Stage.pass(1500);
        // From the top right away, and let go too early.
        at = on("Row 2");
        s.finger(MotionEvent.ACTION_DOWN, at);
        at = drag(at, 0, 40);
        assertTrue(list.shown().transform[1] > 0);
        still(at);
        Stage.pass(600);
        assertEquals("reload ", log());
        assertEquals(0, list.shown().transform[1], 0.01);
    }

    @Test public void aPullThatTurnsBackBecomesAScroll() {
        open("pull");
        NodeView list = scroller("Row 1");
        float[] at = on("Row 3");
        s.finger(MotionEvent.ACTION_DOWN, at);
        at = drag(at, 0, 60);
        assertTrue(list.shown().transform[1] > 0);
        at = drag(at, 0, -160);
        Stage.idle();
        assertTrue("" + list.getScrollY(), list.getScrollY() > px(60));
        still(at);
        assertEquals("", log());
    }

    // ---- sheets ----

    /** The top of the sheet in the view, in pixels. */
    private float top() {
        return s.spot(s.find("Goal"), 0, 0)[1];
    }

    @Test public void aSheetWithAListIsDraggedAndScrolled() {
        open("sheet");
        Stage.show(s.picture(), "sheet");
        NodeView list = scroller("Row 1");
        float start = top();
        // The list goes first where it can.
        float[] at = on("Row 3");
        s.finger(MotionEvent.ACTION_DOWN, at);
        at = drag(at, 0, -80);
        assertTrue("" + list.getScrollY(), list.getScrollY() > px(50));
        assertEquals("the sheet stays", start, top(), 1);
        // Back at its top the sheet goes down with the finger.
        at = drag(at, 0, 160);
        assertEquals(0, list.getScrollY());
        assertTrue("" + (top() - start), top() - start > px(40));
        // And when the finger comes back, so does the sheet, and then the list goes on.
        at = drag(at, 0, -160);
        Stage.pass(600);
        assertEquals(start, top(), 3);
        assertTrue("" + list.getScrollY(), list.getScrollY() > px(40));
        still(at);
        assertEquals("", log());
        // A button in it can be the start of a drag, but is not pressed then.
        list.scrolling.stop();
        list.scrolling.to(0, 0);
        Stage.pass(200);
        at = on("Press me");
        s.finger(MotionEvent.ACTION_DOWN, at);
        at = drag(at, 0, 500);
        s.finger(MotionEvent.ACTION_UP, at);
        s.watch(800);
        assertEquals("open:false ", log());
        s.tap(s.find("Open"));
        Stage.pass(800);
        s.tap(s.find("Press me"));
        assertEquals("open:false open:true press ", log());
    }

    // ---- rows that are swiped ----

    @Test public void aRowIsSwipedSidewaysAndTheListScrolls() {
        open("swipe");
        NodeView list = scroller("Row 1");
        float[] at = on("Row 2");
        s.finger(MotionEvent.ACTION_DOWN, at);
        at = drag(at, 0, -60);
        still(at);
        assertTrue(list.getScrollY() > px(30));
        assertTrue("the row has heard that it is not meant", log().matches("row-2:Down:\\S+ row-2:Cancel:\\S+ "));
        int before = log().length();
        list.scrolling.stop();
        list.scrolling.to(0, 0);
        at = on("Row 2");
        s.finger(MotionEvent.ACTION_DOWN, at);
        at = drag(at, 60, 5);
        s.finger(MotionEvent.ACTION_UP, at);
        assertEquals(0, list.getScrollY());
        String log = log().substring(before);
        assertTrue(log, log.startsWith("row-2:Down:") && log.contains("row-2:Move:") && log.contains("row-2:Up:") && !log.contains("Cancel"));
        // It starts where the finger went down, and moves as far as the finger.
        String[] parts = log.trim().split(" ");
        double from = Double.parseDouble(parts[0].split(":")[2].split(",")[0]), to = Double.parseDouble(parts[parts.length - 1].split(":")[2].split(",")[0]);
        assertEquals(60, to - from, 2);
    }

    @Test public void anItemIsDraggedAfterARestAndOtherwiseTheListScrolls() {
        open("order");
        NodeView list = scroller("Task 2");
        float[] at = on("Task 4");
        s.finger(MotionEvent.ACTION_DOWN, at);
        at = drag(at, 0, -100);
        still(at);
        assertTrue("" + list.getScrollY(), list.getScrollY() > px(70));
        assertEquals("", log());
        list.scrolling.stop();
        list.scrolling.to(0, 0);
        Stage.pass(300);
        at = on("Task 2");
        s.finger(MotionEvent.ACTION_DOWN, at);
        Stage.pass(900);
        at = drag(at, 0, 130);
        Stage.show(s.picture(), "order");
        assertEquals("the list stays", 0, list.getScrollY());
        s.finger(MotionEvent.ACTION_UP, at);
        Stage.pass(600);
        assertEquals("moved:2:5 ", log());
    }

    @Test public void aNodeOfItsOwnGetsTheFingerAtOnce() {
        open("swipe");
        float[] at = s.middle(s.find("board"));
        s.finger(MotionEvent.ACTION_DOWN, at);
        Stage.idle();
        assertEquals("board:Down:100,50 ", log());
        at = drag(at, 0, 5);
        s.finger(MotionEvent.ACTION_UP, at);
        Stage.idle();
        assertEquals("board:Down:100,50 board:Move:100,55 board:Up:100,55 ", log());
    }

    // ---- gestures of the core ----

    @Test public void aRowOfTheCoresIsSwipedPressedHeldAndScrolledWith() {
        open("gestures");
        NodeView list = scroller("Row 1");
        // The way of the drag is the row's.
        float[] at = on("Row 2");
        s.finger(MotionEvent.ACTION_DOWN, at);
        at = drag(at, -80, 4);
        s.finger(MotionEvent.ACTION_UP, at);
        Stage.idle();
        assertTrue(log(), log().matches("pan-2:Start:-\\d+ (pan-2:Move:-\\d+ )*pan-2:End:-\\d+ "));
        assertEquals("nothing scrolls meanwhile", 0, list.getScrollY());
        // Any other way scrolls, and says nothing.
        int before = log().length();
        at = on("Row 4");
        s.finger(MotionEvent.ACTION_DOWN, at);
        at = drag(at, 2, -100);
        still(at);
        assertTrue("" + list.getScrollY(), list.getScrollY() > px(70));
        assertEquals("", log().substring(before));
        list.scrolling.stop();
        list.scrolling.to(0, 0);
        Stage.pass(400);
        s.tap(s.find("Row 3"));
        Stage.pass(400);
        assertEquals("press-3 ", log().substring(before));
        before = log().length();
        at = on("Row 1");
        s.finger(MotionEvent.ACTION_DOWN, at);
        s.watch(900);
        assertEquals("long-1 ", log().substring(before));
        s.finger(MotionEvent.ACTION_UP, at);
        Stage.pass(400);
        assertEquals("a long press is no press", "long-1 ", log().substring(before));
    }

    @Test public void aSheetOfTheCoresTakesTheFingerOnceItsListIsAtItsTop() {
        open("gestures");
        NodeView list = scroller("Line 1");
        float[] at = on("Line 2");
        s.finger(MotionEvent.ACTION_DOWN, at);
        at = drag(at, 0, -60);
        assertTrue("" + list.getScrollY(), list.getScrollY() > px(30));
        assertEquals("", log());
        at = drag(at, 0, 140);
        assertEquals(0, list.getScrollY());
        assertTrue(log(), log().startsWith("sheet:Start:"));
        // On the way back the list goes on.
        at = drag(at, 0, -200);
        assertTrue("" + list.getScrollY(), list.getScrollY() > px(40));
        still(at);
        assertTrue(log(), log().contains("sheet:Move:") && !log().contains("sheet:Start: sheet:Start"));
    }

    @Test public void twoFingersPinch() {
        open("gestures");
        float[] at = on("Picture"), a = by(at, -20, 0), b = by(at, 20, 0);
        s.finger(MotionEvent.ACTION_DOWN, a);
        s.fingers(MotionEvent.ACTION_POINTER_DOWN | 1 << MotionEvent.ACTION_POINTER_INDEX_SHIFT, a, b);
        for (int i = 1; i <= 4; i++) {
            Stage.pass(16);
            s.fingers(MotionEvent.ACTION_MOVE, by(a, -5 * i, 0), by(b, 5 * i, 0));
        }
        Stage.idle();
        assertTrue(log(), log().startsWith("pinch:Start:100 ") && log().contains("pinch:Move:200 "));
        s.fingers(MotionEvent.ACTION_POINTER_UP | 1 << MotionEvent.ACTION_POINTER_INDEX_SHIFT, by(a, -20, 0), by(b, 20, 0));
        s.finger(MotionEvent.ACTION_UP, by(a, -20, 0));
        Stage.idle();
        assertTrue(log(), log().trim().endsWith("pinch:End:200"));
    }

    @Test public void aSmallButtonIsHitBesideItAndALayerLetsTheRestThrough() {
        open("gestures");
        float[] at = on("x");
        s.finger(MotionEvent.ACTION_DOWN, by(at, 0, 18));
        s.finger(MotionEvent.ACTION_UP, by(at, 0, 18));
        Stage.pass(500);
        assertEquals("tiny ", log());
        at = by(on("x"), 80, 0);
        s.finger(MotionEvent.ACTION_DOWN, at);
        s.finger(MotionEvent.ACTION_UP, at);
        Stage.pass(500);
        assertEquals("tiny ground at:190,48:true ", log());
    }

    // ---- what scrolls in what scrolls ----

    @Test public void theInnerListHandsTheFingerOn() {
        open("nested");
        NodeView inner = scroller("Row 1"), outer = inner.around().scrolling != null ? inner.around() : null, side = scroller("Col 1");
        assertNotNull(outer);
        float[] at = on("Row 1");
        s.finger(MotionEvent.ACTION_DOWN, at);
        at = drag(at, 0, -180);
        assertEquals("as far as it goes", px(100), inner.getScrollY(), 1);
        assertTrue("" + outer.getScrollY(), outer.getScrollY() > px(40));
        still(at);
        outer.scrolling.stop();
        outer.scrolling.to(0, 0);
        at = on("Col 1");
        s.finger(MotionEvent.ACTION_DOWN, at);
        at = drag(at, -60, 10);
        assertTrue(side.getScrollX() > px(30));
        assertEquals(0, outer.getScrollY());
        still(at);
        // Up and down it is not for the one that goes sideways.
        int before = side.getScrollX();
        at = on("Col 2");
        s.finger(MotionEvent.ACTION_DOWN, at);
        at = drag(at, 5, -60);
        assertTrue(outer.getScrollY() > px(30));
        assertEquals(before, side.getScrollX());
        still(at);
    }

    // ---- menus ----

    @Test public void menusOfBaseComeAsSheetsAndCanBeUsed() {
        open("menus");
        s.tap(s.find("Edit"));
        Stage.pass(600);
        Stage.show(s.picture(), "menu-sheet");
        s.tap(s.find("Copy"));
        Stage.pass(600);
        assertEquals("picked:copy ", log());
        // A long press opens the menu of an area.
        float[] at = s.spot(s.find("Hold me"), 20, 20);
        s.finger(MotionEvent.ACTION_DOWN, at);
        Stage.pass(1000);
        s.finger(MotionEvent.ACTION_UP, at);
        Stage.pass(600);
        s.tap(s.find("More"));
        Stage.pass(600);
        s.tap(s.find("Deep"));
        Stage.pass(600);
        assertEquals("picked:copy picked:deep ", log());
        // Back closes it.
        s.tap(s.find("Edit"));
        Stage.pass(600);
        assertTrue(s.view.back());
        Stage.pass(600);
        assertFalse(s.view.back());
        assertEquals("picked:copy picked:deep ", log());
    }

    // ---- typing into what draws itself ----

    private InputConnection keyboard(NodeView n, EditorInfo info) {
        assertTrue(n.isFocused());
        assertTrue(n.onCheckIsTextEditor());
        InputConnection c = n.onCreateInputConnection(info);
        assertNotNull(c);
        return c;
    }

    @Test public void aKeyboardTypesIntoAnEditorOfItsOwn() {
        open("typed");
        NodeView term = s.find("term");
        InputMethodManager keyboards = s.activity().getSystemService(InputMethodManager.class);
        assertFalse(shadowOf(keyboards).isSoftInputVisible());
        s.tap(term);
        assertTrue("a tap brings the keyboard", shadowOf(keyboards).isSoftInputVisible());
        assertEquals("the app says where the cursor is", new android.graphics.RectF(30, 60, 33, 105), term.typesAt);
        EditorInfo info = new EditorInfo();
        InputConnection c = keyboard(term, info);
        assertEquals("no keyboard may change what is a command", InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS, info.inputType & InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS);
        c.commitText("ls", 1);
        // Composed letter by letter, with the part at work marked, and then another word chosen.
        c.setComposingText("\u306b", 1);
        SpannableString marked = new SpannableString("\u306b\u307b");
        marked.setSpan(new BackgroundColorSpan(0xff00ff00), 1, 2, 0);
        c.setComposingText(marked, 1);
        c.commitText("\u65e5\u672c", 1);
        assertEquals("focus:true typed:ls compose:\u306b:3-3 compose:\u306b\u307b:3-6 compose::0-0 typed:\u65e5\u672c ", log());
        String before = log();
        c.commitText("a\nb", 1);
        c.deleteSurroundingText(2, 1);
        c.performEditorAction(EditorInfo.IME_ACTION_DONE);
        assertEquals("typed:a key:Enter/0// typed:b key:Backspace/0// key:Backspace/0// key:Delete/0// key:Enter/0// ", log().substring(before.length()));
        assertEquals("", c.getTextBeforeCursor(10, 0).toString());
        // Leaving with a word half written keeps it.
        before = log();
        c.setComposingText("hal", 1);
        s.tap(s.find("After"));
        s.view.requestFocus();
        Stage.idle();
        assertTrue(log(), log().substring(before.length()).startsWith("compose:hal:3-3 "));
        assertTrue(log(), log().contains("compose::0-0 typed:hal focus:false "));
        Stage.pass(100);
        assertFalse(shadowOf(keyboards).isSoftInputVisible());
        // The keyboard may still say something. Nobody hears it.
        before = log();
        c.commitText("x", 1);
        assertEquals(before, log());
    }

    /** What a keyboard takes back is counted in the units of Java's texts, and the key takes a whole letter. */
    @Test public void aKeyboardTakesBackItsEmojiAndNoMore() {
        open("typed");
        NodeView term = s.find("term");
        s.tap(term);
        InputConnection c = keyboard(term, new EditorInfo());
        c.commitText("ab\ud83d\ude00", 1);
        assertEquals("one emoji", 1, backs(() -> c.deleteSurroundingText(2, 0)));
        assertEquals("and the letters before it", 2, backs(() -> c.deleteSurroundingText(2, 0)));
        assertEquals("of others nothing is known", 3, backs(() -> c.deleteSurroundingText(3, 0)));
        c.commitText("x\ud83d\udc68\u200d\ud83d\udc69\u200d\ud83d\udc67", 1);
        assertEquals("a family", 1, backs(() -> c.deleteSurroundingTextInCodePoints(5, 0)));
        c.commitText("\ud83d\ude00", 1);
        assertEquals("the key for it", 1, backs(() -> {
            c.sendKeyEvent(new KeyEvent(KeyEvent.ACTION_DOWN, KeyEvent.KEYCODE_DEL));
            c.sendKeyEvent(new KeyEvent(KeyEvent.ACTION_UP, KeyEvent.KEYCODE_DEL));
        }));
        assertEquals(1, backs(() -> c.deleteSurroundingText(1, 0)));
        c.commitText("\ud83d\ude00", 1);
        s.tap(term);
        assertEquals("the cursor may be elsewhere", 2, backs(() -> c.deleteSurroundingText(2, 0)));
        assertEquals("nothing is asked for", 0, backs(() -> c.deleteSurroundingText(-3, 0)));
    }

    private int backs(Runnable does) {
        String before = log();
        does.run();
        Stage.idle();
        return log().substring(before.length()).split("key:Backspace", -1).length - 1;
    }

    @Test public void aHardwareKeyboardTypesPastesAndLeaves() {
        open("typed");
        NodeView term = s.find("term");
        term.requestFocus();
        Stage.idle();
        s.type(KeyEvent.KEYCODE_A);
        s.key(KeyEvent.ACTION_DOWN, KeyEvent.KEYCODE_B, KeyEvent.META_SHIFT_ON | KeyEvent.META_SHIFT_LEFT_ON, 0);
        s.key(KeyEvent.ACTION_UP, KeyEvent.KEYCODE_B, KeyEvent.META_SHIFT_ON | KeyEvent.META_SHIFT_LEFT_ON, 0);
        s.type(KeyEvent.KEYCODE_SPACE);
        s.type(KeyEvent.KEYCODE_ENTER);
        s.type(KeyEvent.KEYCODE_DPAD_LEFT);
        s.key(KeyEvent.ACTION_DOWN, KeyEvent.KEYCODE_C, KeyEvent.META_CTRL_ON | KeyEvent.META_CTRL_LEFT_ON, 0);
        assertEquals("the second time to say that the focus shows", "focus:true focus:true typed:a typed:B typed:  key:Enter/0// key:ArrowLeft/0// key:c/2/KeyC/c ", log());
        String before = log();
        ClipboardManager board = (ClipboardManager) s.activity().getSystemService(Context.CLIPBOARD_SERVICE);
        board.setPrimaryClip(ClipData.newPlainText("", "from beside"));
        s.key(KeyEvent.ACTION_DOWN, KeyEvent.KEYCODE_V, KeyEvent.META_CTRL_ON | KeyEvent.META_CTRL_LEFT_ON, 0);
        Stage.idle();
        assertEquals("paste:from beside ", log().substring(before.length()));
        // What it leaves is for the app, and Tab goes on.
        before = log();
        s.key(KeyEvent.ACTION_DOWN, KeyEvent.KEYCODE_Q, KeyEvent.META_CTRL_ON | KeyEvent.META_CTRL_LEFT_ON, 0);
        s.type(KeyEvent.KEYCODE_TAB);
        assertEquals("quit? focus:false ", log().substring(before.length()));
        assertFalse(term.isFocused());
    }

    @Test public void theRichEditorIsTypedIntoAndScrollsUnderAFinger() {
        open("letter");
        NodeView area = s.find("Letter");
        s.tap(area);
        Stage.idle();
        EditorInfo info = new EditorInfo();
        InputConnection c = keyboard(area, info);
        assertEquals("a letter may be corrected", 0, info.inputType & InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS);
        for (int i = 0; i < 30; i++) c.commitText("line " + i + "\n", 1);
        Stage.pass(300);
        Stage.show(s.picture(), "letter");
        String html = s.saved().split("\n")[0].split("\t", -1)[2];
        assertTrue(html, html.startsWith("<p>line 0</p><p>line 1</p>"));
        NodeView page = null;
        for (NodeView n : s.all()) if (n.scrolling != null) page = n;
        assertNotNull(page);
        assertTrue("it follows the cursor", page.getScrollY() > 0);
        float[] at = s.middle(area);
        int was = page.getScrollY();
        s.finger(MotionEvent.ACTION_DOWN, at);
        at = drag(at, 0, 80);
        still(at);
        assertTrue(was + " " + page.getScrollY(), page.getScrollY() < was - px(50));
    }

    // ---- long lists ----

    @Test public void aListOfAHundredThousandRowsMakesOnlyThoseInSight() {
        open("list");
        NodeView list = scroller("File 1");
        int views = s.all().size();
        assertTrue("" + views, views < 200);
        long worst = 0, all = 0;
        int steps = 200;
        for (int i = 1; i <= steps; i++) {
            long since = System.nanoTime();
            // Fast: a third of the screen for each frame.
            list.scrolling.to(0, i * px(250));
            Stage.pass(16);
            long took = System.nanoTime() - since;
            all += took;
            if (i > 20) worst = Math.max(worst, took);
        }
        assertTrue(s.all().size() < 250);
        s.find("File " + (int) (steps * 250 / 48 + 3));
        System.out.printf("a list of 100,000 rows: %d views, %.1f ms for each frame of a fast scroll on average, %.1f ms at worst%n", s.all().size(), all / 1e6 / steps, worst / 1e6);
        list.scrolling.to(0, list.scrolling.maxY());
        Stage.pass(100);
        s.find("File 99999");
    }

    // ---- what the host tells ----

    private boolean shows(String part) {
        for (NodeView n : s.all()) if (n.text != null && n.text.text.toString().contains(part)) return true;
        return false;
    }

    @Test @Config(qualifiers = "de-rAT-w411dp-h823dp-xxhdpi") public void languageZoneAndHoursAreTold() {
        java.util.TimeZone was = java.util.TimeZone.getDefault();
        try {
            java.util.TimeZone.setDefault(java.util.TimeZone.getTimeZone("Europe/Vienna"));
            open("told");
            assertTrue(shows("zone Europe/Vienna"));
            assertTrue("as Austria does it", shows("hours false"));
            assertTrue(shows("de-AT"));
            android.provider.Settings.System.putString(s.activity().getContentResolver(), android.provider.Settings.System.TIME_12_24, "12");
            java.util.TimeZone.setDefault(java.util.TimeZone.getTimeZone("Asia/Tokyo"));
            s.activity().sendBroadcast(new android.content.Intent(android.content.Intent.ACTION_TIME_CHANGED));
            Stage.pass(50);
            assertTrue(shows("zone Asia/Tokyo"));
            assertTrue("as the user wants it", shows("hours true"));
        } finally {
            java.util.TimeZone.setDefault(was);
        }
    }

    @Test public void filesAreKeptAndFoundAgain() throws Exception {
        java.io.File data = java.nio.file.Files.createTempDirectory("data").toFile(), cache = java.nio.file.Files.createTempDirectory("cache").toFile();
        Stage.program("").stop();
        NativeProgram.setFolders(data, cache);
        open("told");
        assertTrue(shows(data + "/checks " + cache + "/checks " + data + "/checks/logs"));
        NodeView field = s.find("Name");
        field.field.requestFocus();
        field.field.setText("Ada");
        Stage.idle();
        s.key(KeyEvent.ACTION_DOWN, KeyEvent.KEYCODE_S, KeyEvent.META_CTRL_ON | KeyEvent.META_CTRL_LEFT_ON, 0);
        s.key(KeyEvent.ACTION_UP, KeyEvent.KEYCODE_S, KeyEvent.META_CTRL_ON | KeyEvent.META_CTRL_LEFT_ON, 0);
        assertTrue(log(), log().endsWith("stored "));
        s.close();
        open("told");
        assertEquals("Ada", s.find("Name").field.getText().toString());
    }

    @Test public void shortcutsWorkBesideAndInsideOfAField() {
        open("told");
        int ctrl = KeyEvent.META_CTRL_ON | KeyEvent.META_CTRL_LEFT_ON;
        assertEquals("good:true bad:false ", sorted(log()));
        String name = s.find("Name").field.getText().toString();
        for (boolean inside : new boolean[] {false, true}) {
            String before = log();
            if (inside) s.find("Name").field.requestFocus(); else s.view.requestFocus();
            s.key(KeyEvent.ACTION_DOWN, KeyEvent.KEYCODE_K, ctrl, 0);
            s.key(KeyEvent.ACTION_UP, KeyEvent.KEYCODE_K, ctrl, 0);
            assertEquals("one more key is to come", before, log());
            s.key(KeyEvent.ACTION_DOWN, KeyEvent.KEYCODE_B, ctrl, 0);
            s.key(KeyEvent.ACTION_UP, KeyEvent.KEYCODE_B, ctrl, 0);
            s.key(KeyEvent.ACTION_DOWN, KeyEvent.KEYCODE_SLASH, ctrl, 0);
            assertEquals("bold comment ", log().substring(before.length()));
        }
        assertEquals("nothing of it was typed", name, s.find("Name").field.getText().toString());
    }

    /** Which of the two pictures is known first is up to chance. */
    private static String sorted(String log) {
        return log.startsWith("bad:false ") ? "good:true bad:false " + log.substring("bad:false good:true ".length()) : log;
    }

    @Test public void postsGoBothWays() throws Exception {
        open("told");
        String[] back = {""};
        s.view.setPostListener("weather", bytes -> back[0] += new String(bytes, java.nio.charset.StandardCharsets.UTF_8) + ";");
        s.view.tell("weather", "sunny \u2600".getBytes(java.nio.charset.StandardCharsets.UTF_8));
        s.view.tell("nobody", new byte[] {1, 2});
        Thread other = new Thread(() -> s.view.tell("weather", "rain".getBytes()));
        other.start();
        other.join();
        Stage.pass(50);
        assertTrue(log(), log().endsWith("heard:sunny \u2600 heard:rain "));
        assertEquals("sunny \u2600;rain;", back[0]);
    }

    @Test @Config(sdk = 36) public void anAppAsksToDrawBehindTheBars() {
        open("told");
        android.view.WindowInsets bars = new android.view.WindowInsets.Builder()
                .setInsets(android.view.WindowInsets.Type.statusBars(), android.graphics.Insets.of(0, 90, 0, 0))
                .setInsets(android.view.WindowInsets.Type.navigationBars(), android.graphics.Insets.of(0, 0, 0, 60)).build();
        s.view.dispatchApplyWindowInsets(bars);
        s.layout();
        int ctrl = KeyEvent.META_CTRL_ON | KeyEvent.META_CTRL_LEFT_ON;
        assertTrue(shows("insets 0 0 0"));
        assertEquals(90, s.view.originY());
        s.key(KeyEvent.ACTION_DOWN, KeyEvent.KEYCODE_F, ctrl, 0);
        s.layout();
        assertTrue(shows("insets 30 20 0"));
        assertEquals(0, s.view.originY());
        s.key(KeyEvent.ACTION_DOWN, KeyEvent.KEYCODE_G, ctrl, 0);
        s.layout();
        assertTrue(shows("insets 0 0 0"));
        s.close();
        // And from its first picture on.
        s = new Stage(Stage.program("parts told behind"));
        s.view.dispatchApplyWindowInsets(bars);
        s.layout();
        assertTrue(shows("insets 30 20 0"));
    }

    @Test public void namesAreCutAtTheirStartAndInTheirMiddle() {
        open("told");
        Bitmap b = s.picture();
        Stage.show(b, "cut");
        int[] at = new int[3];
        int i = 0;
        for (NodeView n : s.all()) {
            String shown = n.text == null ? "" : n.text.text.toString();
            if (!shown.startsWith("/storage") && !shown.startsWith("\u2026")) continue;
            android.text.Layout l = n.text.fit(n.inside().width());
            if (i == 3) {
                // Without an ellipsis the letters go on up to the edge, and not beyond it.
                assertEquals(0, l.getEllipsisCount(0));
                int edge = 0, beyond = 0;
                float[] from = s.spot(n, 0, 0);
                for (int y = 0; y < n.getHeight(); y++) {
                    for (int x = -30; x < 90; x++) {
                        if (android.graphics.Color.luminance(b.getPixel((int) from[0] + n.getWidth() + x, (int) from[1] + y)) < 0.5) { if (x < 0) edge++; else beyond++; }
                    }
                }
                assertTrue(edge > 0);
                assertEquals(0, beyond);
                i++;
                continue;
            }
            assertEquals(1, l.getLineCount());
            // At its end Android cuts a text. At its start and in its middle the core has, and the ellipsis is in the text.
            assertEquals(i == 0, l.getEllipsisCount(0) > 0);
            assertEquals(i == 0 ? -1 : shown.lastIndexOf('\u2026'), shown.indexOf('\u2026'));
            assertTrue(l.getLineMax(0) <= n.getWidth() + 2);
            at[i] = i == 0 ? l.getEllipsisStart(0) : shown.indexOf('\u2026');
            if (i > 0) assertTrue(shown, shown.length() - at[i] > 4);
            i++;
        }
        assertEquals(4, i);
        assertTrue("at the end", at[0] > 5);
        assertEquals("at the start", 0, at[1]);
        assertTrue("in the middle", at[2] > 3 && at[2] < at[0]);
    }

    @Test public void memoryIsGivenBackWhenItIsShort() {
        open("told");
        Stage.pictures();
        assertTrue("" + Pictures.kept(), Pictures.kept() > 0);
        assertTrue(s.view.units.texts.size() > 0);
        s.activity().getApplication().onTrimMemory(android.content.ComponentCallbacks2.TRIM_MEMORY_COMPLETE);
        assertEquals(0, Pictures.kept());
        assertEquals(0, s.view.units.texts.size());
        s.picture();
    }

    @Test public void anAppThatCannotStartSaysSo() {
        Trap[] why = {null};
        try {
            Stage.program("parts stops");
        } catch (Trap e) {
            why[0] = e;
        }
        assertNotNull(why[0]);
        assertTrue(why[0].getMessage(), why[0].getMessage().contains("index") || why[0].getMessage().contains("bounds"));
        // The next one is none the worse for it.
        open("told");
    }

    // ---- what an app asks of the device ----

    @Test public void theBackButtonGoesBackInTheAppWhileSomethingWantsIt() {
        open("told");
        assertFalse("nothing to go back to", s.view.back());
        assertFalse(s.key(KeyEvent.ACTION_DOWN, KeyEvent.KEYCODE_BACK, 0, 0));
        // The app opens a page.
        s.key(KeyEvent.ACTION_DOWN, KeyEvent.KEYCODE_P, KeyEvent.META_CTRL_ON | KeyEvent.META_CTRL_LEFT_ON, 0);
        Stage.idle();
        String before = log();
        s.view.back(Events.BACK_START, 0, 1);
        s.view.back(Events.BACK_MOVE, 0.5f, 1);
        s.view.back(Events.BACK_CANCEL, 0, 0);
        assertEquals("back:0 back:50 back:0 ", log().substring(before.length()));
        assertTrue(s.view.back());
        assertFalse(s.view.back());
        assertTrue(log().endsWith("gone "));
    }

    @Test @SuppressWarnings("deprecation") public void anAppHasItsOwnAppearanceBarsAndWaysToHoldTheDevice() {
        open("told");
        int light = s.picture().getPixel(300, 1200);
        s.key(KeyEvent.ACTION_DOWN, KeyEvent.KEYCODE_D, KeyEvent.META_CTRL_ON | KeyEvent.META_CTRL_LEFT_ON, 0);
        Stage.pass(50);
        s.layout();
        assertTrue(android.graphics.Color.luminance(light) > 0.8 && android.graphics.Color.luminance(s.picture().getPixel(300, 1200)) < 0.2);
        TreeTest.compare(s);
        s.view.apply(new Script().op(Wire.ORIENTATIONS).u32(12).op(Wire.STATUS_BAR).u8(1).u8(1).u8(0).op(Wire.HAPTIC).u8(6).op(Wire.APP_SETTINGS).end());
        assertEquals(android.content.pm.ActivityInfo.SCREEN_ORIENTATION_USER_LANDSCAPE, s.activity().getRequestedOrientation());
        if (!Newer.has(30)) assertTrue((s.activity().getWindow().getDecorView().getSystemUiVisibility() & View.SYSTEM_UI_FLAG_FULLSCREEN) != 0);
        android.content.Intent page = shadowOf(s.activity()).getNextStartedActivity();
        assertEquals(android.provider.Settings.ACTION_APPLICATION_DETAILS_SETTINGS, page.getAction());
        assertTrue(shadowOf(s.view).lastHapticFeedbackPerformed() > 0);
    }

    @Test public void theAppHearsThatNobodySeesIt() {
        Ears ears = new Ears(Stage.program("parts told"));
        s = new Stage(ears);
        ears.heard(s);
        assertEquals("0", ears.facts.get("background"));
        assertEquals("phone", ears.facts.get("device"));
        assertEquals("1.0", ears.facts.get("text_scale"));
        assertEquals("0", ears.facts.get("screen_reader"));
        assertEquals(8, ears.facts.get("accent").length());
        assertTrue(Math.abs(Double.parseDouble(ears.facts.get("clock").split(" ")[0]) - System.currentTimeMillis()) < 60e3 * 60 * 24 * 365 * 100);
        s.view.dispatchWindowVisibilityChanged(View.GONE);
        ears.heard(s);
        assertEquals("1", ears.facts.get("background"));
    }

    @Test @Config(qualifiers = "w411dp-h823dp-xxhdpi", fontScale = 1.5f) public void textsGrowWithWhatTheUserSet() {
        open("told");
        NodeView n = null;
        for (NodeView v : s.all()) if (v.text != null && v.text.text.toString().startsWith("zone")) n = v;
        float large = n.text.fit(1e6f).getPaint().getTextSize();
        assertEquals("once, by the core", 14 * 1.5 * 3, large, 0.1);
    }

    // ---- beside other views ----

    @Test public void theTabKeyLeavesAViewAmongOthers() {
        open("typed");
        android.widget.LinearLayout all = new android.widget.LinearLayout(s.activity());
        all.setOrientation(android.widget.LinearLayout.VERTICAL);
        android.widget.Button above = new android.widget.Button(s.activity()), below = new android.widget.Button(s.activity());
        for (View v : new View[] {above, below}) v.setFocusableInTouchMode(true);
        ((android.view.ViewGroup) s.view.getParent()).removeView(s.view);
        all.addView(above, 900, 150);
        all.addView(s.view, new android.widget.LinearLayout.LayoutParams(1200, 1500));
        all.addView(below, 900, 150);
        s.activity().setContentView(all);
        s.layout();
        s.find("term").requestFocus();
        s.type(KeyEvent.KEYCODE_TAB);
        assertEquals("a button", Wire.VIEW, NodeView.of(s.view.findFocus()).kind);
        assertFalse(s.find("term").isFocused());
        s.type(KeyEvent.KEYCODE_TAB);
        assertTrue("on to what is below", below.isFocused());
        s.find("term").requestFocus();
        s.key(KeyEvent.ACTION_DOWN, KeyEvent.KEYCODE_TAB, KeyEvent.META_SHIFT_ON | KeyEvent.META_SHIFT_LEFT_ON, 0);
        assertTrue("and back to what is above", above.isFocused());
    }

    // ---- keys that somebody has before the field ----

    @Test public void aBoxHasItsKeysBeforeTheFieldInIt() {
        open("keys");
        NodeView line = s.find("Say");
        line.field.requestFocus();
        Stage.idle();
        line.field.getText().append("ab\ncd");
        Stage.idle();
        s.type(KeyEvent.KEYCODE_ENTER);
        assertEquals("first:Enter ", log());
        assertEquals("the field has not seen it", "ab\ncd", line.field.getText().toString());
        int at = line.field.getSelectionStart();
        s.type(KeyEvent.KEYCODE_DPAD_UP);
        assertEquals("first:Enter first:ArrowUp ", log());
        assertEquals(at, line.field.getSelectionStart());
        s.key(KeyEvent.ACTION_DOWN, KeyEvent.KEYCODE_K, KeyEvent.META_CTRL_ON, 0);
        s.key(KeyEvent.ACTION_UP, KeyEvent.KEYCODE_K, KeyEvent.META_CTRL_ON, 0);
        assertEquals("first:Enter first:ArrowUp first:k ", log());
        // Those of the same name with other modifiers, and all others, are the field's.
        s.key(KeyEvent.ACTION_DOWN, KeyEvent.KEYCODE_ENTER, KeyEvent.META_SHIFT_ON, 0);
        s.key(KeyEvent.ACTION_UP, KeyEvent.KEYCODE_ENTER, KeyEvent.META_SHIFT_ON, 0);
        s.type(KeyEvent.KEYCODE_X);
        assertEquals("ab\ncd\nx", line.field.getText().toString());
        assertEquals("first:Enter first:ArrowUp first:k ", log());
        // An input method that is at work has its keys to itself.
        InputConnection c = line.field.onCreateInputConnection(new EditorInfo());
        c.setComposingText("hal", 1);
        s.type(KeyEvent.KEYCODE_ENTER);
        c.finishComposingText();
        Stage.idle();
        assertEquals("first:Enter first:ArrowUp first:k ", log());
        // So has a password.
        s.find("Secret").field.requestFocus();
        Stage.idle();
        s.type(KeyEvent.KEYCODE_DPAD_UP);
        assertEquals("first:Enter first:ArrowUp first:k ", log());
        // Outside of the box nobody has asked for them.
        s.find("Find").field.requestFocus();
        Stage.idle();
        s.type(KeyEvent.KEYCODE_DPAD_UP);
        assertEquals("first:Enter first:ArrowUp first:k ", log());
    }

    @Test public void lettersGoToAFieldFromAnywhereAndAreNotLost() {
        open("keys");
        NodeView all = s.find("All");
        (all.inner != null ? all.inner : all).requestFocus();
        Stage.idle();
        s.type(KeyEvent.KEYCODE_H);
        s.type(KeyEvent.KEYCODE_I);
        NodeView find = s.find("Find");
        assertTrue(find.field.isFocused());
        assertEquals("hi", find.field.getText().toString());
        // An app's own menu for the text in the field, and what it types itself.
        s.tap(s.find("All"));
        assertEquals(0, find.field.getSelectionStart());
        assertEquals(2, find.field.getSelectionEnd());
        NodeView line = s.find("Say");
        line.field.getText().append("ab");
        line.field.setSelection(0, 1);
        s.tap(s.find("Smile"));
        assertEquals("\ud83d\ude00b", line.field.getText().toString());
        s.view.flush();
        Stage.idle();
        assertEquals("\ud83d\ude00b", line.field.getText().toString());
    }

    // ---- several fingers, and slow ones ----

    @Test public void twoFingersOnAListMoveItAsFarAsOne() {
        open("gestures");
        NodeView list = scroller("Row 1");
        float[] a = by(on("Row 4"), 0, 0), b = by(a, 60, 0);
        s.finger(MotionEvent.ACTION_DOWN, a);
        s.fingers(MotionEvent.ACTION_POINTER_DOWN | 1 << MotionEvent.ACTION_POINTER_INDEX_SHIFT, a, b);
        for (int i = 1; i <= 10; i++) {
            Stage.pass(16);
            s.fingers(MotionEvent.ACTION_MOVE, by(a, 0, -10 * i), by(b, 0, -10 * i));
        }
        int far = list.getScrollY();
        assertTrue("" + far, far > px(70) && far <= px(100));
        // The one that stays goes on from there, without a jump and without a fling of the other.
        s.fingers(MotionEvent.ACTION_POINTER_UP | 1 << MotionEvent.ACTION_POINTER_INDEX_SHIFT, by(a, 0, -100), by(b, 0, -100));
        assertFalse(list.scrolling.moving());
        Stage.pass(16);
        s.finger(MotionEvent.ACTION_MOVE, by(a, 0, -110));
        assertEquals(far + px(10), list.getScrollY(), 1);
        s.finger(MotionEvent.ACTION_UP, by(a, 0, -110));
    }

    @Test public void aFingerThatHardlyMovesIsFollowed() {
        open("nested");
        NodeView outer = scroller("Row 1").around();
        float[] at = on("Col 1");
        s.finger(MotionEvent.ACTION_DOWN, at);
        at = drag(at, 0, -40);
        int before = outer.getScrollY();
        // A third of a pixel at a time.
        for (int i = 1; i <= 120; i++) {
            Stage.pass(8);
            s.finger(MotionEvent.ACTION_MOVE, new float[] {at[0], at[1] - i / 3f});
        }
        assertEquals(before + 40, outer.getScrollY(), 1);
    }

    // ---- another activity, and what goes wrong ----

    private void ctrl(int code) {
        s.key(KeyEvent.ACTION_DOWN, code, KeyEvent.META_CTRL_ON, 0);
        s.key(KeyEvent.ACTION_UP, code, KeyEvent.META_CTRL_ON, 0);
        Stage.pass(100);
    }

    @Test public void aTurnedDeviceKeepsWhatTheAppAskedFor() {
        open("told");
        ctrl(KeyEvent.KEYCODE_D);
        ctrl(KeyEvent.KEYCODE_P);
        s.recreate();
        Stage.pass(100);
        s.layout();
        assertEquals("Night", s.activity().getTitle().toString());
        assertEquals("it stays dark", 0xff000000, s.view.units.context.getTheme().obtainStyledAttributes(new int[] {android.R.attr.colorBackground}).getColor(0, 0) & 0xff000000);
        assertTrue(luminance() < 0.3f);
        // The page over the first one goes back, and not the whole app.
        assertTrue("back is still the app's", s.view.back());
        Stage.idle();
        assertTrue(log(), log().contains("gone "));
        assertFalse(s.view.back());
    }

    private float luminance() {
        android.util.TypedValue v = new android.util.TypedValue();
        s.view.units.context.getTheme().resolveAttribute(android.R.attr.colorBackground, v, true);
        return android.graphics.Color.luminance(v.resourceId != 0 ? s.view.units.context.getColor(v.resourceId) : v.data);
    }

    @Test(timeout = 60000) public void anAppThatKeepsFilesEndsAsWellWhenItFailsAgainAndAgain() {
        open("told");
        for (int i = 1; i <= 4; i++) {
            assertFalse(s.view.hasStopped());
            // Without the way up, which would go well.
            s.key(KeyEvent.ACTION_DOWN, KeyEvent.KEYCODE_T, KeyEvent.META_CTRL_ON, 0);
        }
        assertTrue(s.view.hasStopped());
    }

    /** One whose every step fails, also the one that should bring it back. */
    @Test(timeout = 20000) public void anAppThatNeverRecoversIsOver() {
        int[] tries = {0};
        s = new Stage(new Program() {
            @Override public double step(Screen screen, byte[] event, double now) { throw new Trap("always"); }
            @Override public double recover(Screen screen, String why, double now) { tries[0]++; throw new Trap("again"); }
            @Override public byte[] save() { return null; }
            @Override public void stop() {}
        });
        Stage.idle();
        assertTrue("" + tries[0], tries[0] > 1 && tries[0] < 20);
    }

    @Test public void whatTheSystemTurnsDownDoesNotEndTheApp() {
        open("told");
        Stage.Host.refuses = true;
        try {
            ctrl(KeyEvent.KEYCODE_D);
        } finally {
            Stage.Host.refuses = false;
        }
        assertFalse(s.view.hasStopped());
        ctrl(KeyEvent.KEYCODE_S);
        assertTrue(log(), log().contains("stored "));
    }

    @Test public void moreThanAndroidKeepsIsNotHandedOver() {
        s = new Stage(new Program() {
            @Override public double step(Screen screen, byte[] event, double now) { return FOREVER; }
            @Override public byte[] save() { return new byte[2_000_000]; }
            @Override public void stop() {}
        });
        android.os.Bundle out = new android.os.Bundle();
        s.controller.saveInstanceState(out);
        assertEquals(null, out.getByteArray("blood.host.state"));
    }

    @Test public void wordsThatComeBeforeThereIsASizeAreHeard() {
        open("told");
        AppView other = new AppView(s.activity(), Stage.program("parts told"));
        other.tell("weather", "rain".getBytes());
        other.measure(View.MeasureSpec.makeMeasureSpec(900, View.MeasureSpec.EXACTLY), View.MeasureSpec.makeMeasureSpec(900, View.MeasureSpec.EXACTLY));
        other.layout(0, 0, 900, 900);
        assertTrue(new String(other.program().save()).contains("heard:rain "));
        other.close();
    }
}
