package blood.host;

import static org.junit.Assert.assertArrayEquals;
import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertNotNull;
import static org.junit.Assert.assertTrue;
import static org.robolectric.Shadows.shadowOf;

import android.content.ClipData;
import android.content.ClipboardManager;
import android.content.Context;
import android.content.Intent;
import android.graphics.Insets;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.List;
import org.junit.After;
import org.junit.Test;
import org.junit.runner.RunWith;
import org.robolectric.RobolectricTestRunner;
import org.robolectric.annotation.Config;
import org.robolectric.annotation.GraphicsMode;

/** Listens to the bytes that go to the app, and to what a host does for one. */
@RunWith(RobolectricTestRunner.class)
@GraphicsMode(GraphicsMode.Mode.NATIVE)
@Config(sdk = {28, 36}, qualifiers = "w411dp-h823dp-xxhdpi")
public class EventsTest {
    private static final String[] KINDS = {"", "PRESS", "CONTEXT", "HOVER", "ACTIVE", "FOCUS", "KEY", "POINTER", "WHEEL", "TEXT", "", "SUBMIT", "NUMBER", "TOGGLE",
            "SCROLL", "DRAG_OVER", "DROP_FILES", "DROP_TEXT", "DISMISS", "ENV", "FRAME", "CLOSE"};

    /** Passes events on to a program and keeps them. */
    private static final class Ears implements Program {
        final Program program;
        final List<byte[]> heard = new ArrayList<>();

        Ears(Program program) { this.program = program; }

        @Override public double step(Screen screen, byte[] event, double now) {
            if (event.length > 0) heard.add(event);
            return program.step(screen, event, now);
        }

        @Override public byte[] save() { return program.save(); }
        @Override public void stop() { program.stop(); }
    }

    private final Ears ears = new Ears(Stage.program("looks"));
    private final Stage s = new Stage(ears);

    @After public void close() {
        s.close();
    }

    private static String number(double x) {
        return x == Math.rint(x) ? String.valueOf((long) x) : String.format("%.2f", x);
    }

    /** What was heard since the last call: kind, name of the node, numbers, modifiers, code and text. */
    private String heard() {
        StringBuilder out = new StringBuilder();
        for (byte[] bytes : ears.heard) {
            ByteBuffer in = ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN);
            int kind = in.get() & 0xff;
            long id = in.getLong();
            double now = in.getDouble();
            assertTrue(now > 0 && now <= android.os.SystemClock.uptimeMillis());
            double[] n = {in.getDouble(), in.getDouble(), in.getDouble(), in.getDouble()};
            int mods = in.getInt(), code = in.getInt();
            byte[] text = new byte[in.getInt()];
            in.get(text);
            assertFalse(in.hasRemaining());
            String name = "?";
            for (NodeView v : s.all()) if (v.id == id) name = String.valueOf(v.field != null ? v.field.getHint() : v.getContentDescription());
            out.append(kind == 200 ? "RENEW" : KINDS[kind]).append(' ').append(id == 1 ? "page" : id == 0 ? "window" : name);
            int last = 3;
            while (last > 0 && n[last] == 0) last--;
            for (int i = 0; i <= last; i++) out.append(' ').append(number(n[i]));
            if (mods != 0) out.append(" mods=").append(mods);
            if (code != 0) out.append(" code=").append(code);
            if (text.length > 0) out.append(" \"").append(new String(text, StandardCharsets.UTF_8).replace('\u001f', '|')).append('"');
            out.append('\n');
        }
        ears.heard.clear();
        return out.toString();
    }

    @Test public void theFirstEventTellsOfTheWindow() {
        ByteBuffer in = ByteBuffer.wrap(ears.heard.get(0)).order(ByteOrder.LITTLE_ENDIAN);
        assertEquals(61, in.remaining());
        assertEquals(200, in.get() & 0xff);
        assertEquals(0, in.getLong());
        in.getDouble();
        double w = in.getDouble(), h = in.getDouble();
        assertEquals(s.view.getWidth() / 3.0, w, 0.01);
        assertTrue(h > 700 && h <= s.view.getHeight() / 3.0);
        assertEquals(3, in.getDouble(), 0);
        in.getDouble();
        assertEquals(0, in.getInt() & ~16);
        assertEquals("sizes and views are new", 3, in.getInt());
        assertEquals(0, in.getInt());
        // The window has come to the front since.
        String later = heard();
        assertTrue(later, later.endsWith("mods=16\n"));
    }

    // ---- fingers and mice ----

    @Test public void aFingerPresses() {
        heard();
        NodeView n = s.find("press");
        s.finger(MotionEvent.ACTION_DOWN, s.middle(n));
        assertEquals("ACTIVE press 1\n", heard());
        // It may slip a little, and come back.
        s.finger(MotionEvent.ACTION_MOVE, s.spot(n, -15 * 3, 10));
        assertEquals("", heard());
        s.finger(MotionEvent.ACTION_MOVE, s.spot(n, -30 * 3, 10));
        assertEquals("ACTIVE press 0\n", heard());
        s.finger(MotionEvent.ACTION_MOVE, s.middle(n));
        s.finger(MotionEvent.ACTION_UP, s.middle(n));
        assertEquals("ACTIVE press 1\nACTIVE press 0\nPRESS press 1\n", heard());
        // Let go beside it.
        Stage.pass(1000);
        s.finger(MotionEvent.ACTION_DOWN, s.middle(n));
        s.finger(MotionEvent.ACTION_MOVE, s.spot(n, -30 * 3, 10));
        s.finger(MotionEvent.ACTION_UP, s.spot(n, -30 * 3, 10));
        assertEquals("ACTIVE press 1\nACTIVE press 0\n", heard());
        // Android takes the finger away.
        s.finger(MotionEvent.ACTION_DOWN, s.middle(n));
        s.finger(MotionEvent.ACTION_CANCEL, s.middle(n));
        assertEquals("ACTIVE press 1\nACTIVE press 0\n", heard());
    }

    @Test public void twoTapsAreADoubleClick() {
        NodeView n = s.find("press");
        heard();
        s.tap(n);
        Stage.pass(100);
        s.tap(n);
        Stage.pass(1000);
        s.tap(n);
        assertEquals("ACTIVE press 1\nACTIVE press 0\nPRESS press 1\nACTIVE press 1\nACTIVE press 0\nPRESS press 2\nACTIVE press 1\nACTIVE press 0\nPRESS press 1\n", heard());
    }

    @Test public void aLongPressAsksForTheMenu() {
        NodeView n = s.find("press");
        heard();
        s.finger(MotionEvent.ACTION_DOWN, s.spot(n, 30, 15));
        Stage.pass(1000);
        s.finger(MotionEvent.ACTION_UP, s.spot(n, 30, 15));
        assertEquals("ACTIVE press 1\nACTIVE press 0\nCONTEXT press 10 5\n", heard());
    }

    @Test public void aMouseFocusesHoversAndPresses() {
        NodeView n = s.find("press");
        heard();
        s.mouse(MotionEvent.ACTION_HOVER_MOVE, s.middle(n), 0, 0);
        assertEquals("HOVER press 1\n", heard());
        s.mouse(MotionEvent.ACTION_HOVER_EXIT, s.middle(n), 0, 0);
        s.mouse(MotionEvent.ACTION_DOWN, s.middle(n), MotionEvent.BUTTON_PRIMARY, KeyEvent.META_CTRL_ON | KeyEvent.META_CTRL_LEFT_ON);
        s.mouse(MotionEvent.ACTION_UP, s.middle(n), 0, KeyEvent.META_CTRL_ON | KeyEvent.META_CTRL_LEFT_ON);
        assertEquals("FOCUS press 1\nACTIVE press 1\nACTIVE press 0\nPRESS press 1 mods=2\n", heard());
        s.mouse(MotionEvent.ACTION_DOWN, s.spot(n, 30, 15), MotionEvent.BUTTON_SECONDARY, 0);
        s.mouse(MotionEvent.ACTION_UP, s.spot(n, 30, 15), 0, 0);
        assertEquals("CONTEXT press 10 5\n", heard());
        s.mouse(MotionEvent.ACTION_HOVER_MOVE, s.spot(n, -10, 15), 0, 0);
        assertEquals("HOVER press 0\n", heard());
    }

    @Test public void placesAreThoseInsideOfATurnedNode() {
        heard();
        // The quarter turn has taken its upper left corner to the upper right.
        NodeView press = s.find("press");
        s.finger(MotionEvent.ACTION_DOWN, s.spot(press, (50 + 30 + 10 + 10 - 5) * 3, (10 - 30 + 15) * 3));
        s.finger(MotionEvent.ACTION_UP, s.spot(press, (50 + 30 + 10 + 10 - 5) * 3, (10 - 30 + 15) * 3));
        assertEquals("ACTIVE turned 1\nPOINTER turned 15 5 1\nPOINTER turned 15 5 1 code=2\nACTIVE turned 0\nPRESS turned 1\n", sorted(heard()));
        s.finger(MotionEvent.ACTION_DOWN, s.spot(press, (120 + 30) * 3, 20 * 3));
        assertTrue(heard().contains("POINTER large 15 10 1\n"));
        s.finger(MotionEvent.ACTION_UP, s.spot(press, (120 + 30) * 3, 20 * 3));
        heard();
        s.finger(MotionEvent.ACTION_DOWN, s.spot(press, (170 + 20) * 3, 15 * 3));
        assertTrue(heard().contains("POINTER slanted 5 15 1\n"));
        s.finger(MotionEvent.ACTION_UP, s.spot(press, (170 + 20) * 3, 15 * 3));
    }

    /** The order of an active node and a pointer in it is free. */
    private static String sorted(String heard) {
        return heard.replace("POINTER turned 15 5 1\nACTIVE turned 1\n", "ACTIVE turned 1\nPOINTER turned 15 5 1\n");
    }

    @Test public void twoFingersDoTwoThings() {
        heard();
        NodeView a = s.find("press"), b = s.find("below");
        float[] at = s.middle(a), to = s.middle(b);
        long now = android.os.SystemClock.uptimeMillis();
        MotionEvent.PointerProperties[] who = {new MotionEvent.PointerProperties(), new MotionEvent.PointerProperties()};
        MotionEvent.PointerCoords[] where = {new MotionEvent.PointerCoords(), new MotionEvent.PointerCoords()};
        who[0].id = 0;
        who[1].id = 1;
        where[0].x = at[0]; where[0].y = at[1];
        where[1].x = to[0]; where[1].y = to[1];
        int[] actions = {MotionEvent.ACTION_DOWN, MotionEvent.ACTION_POINTER_DOWN | 1 << MotionEvent.ACTION_POINTER_INDEX_SHIFT, MotionEvent.ACTION_POINTER_UP};
        for (int i = 0; i < actions.length; i++) s.view.dispatchTouchEvent(MotionEvent.obtain(now, now, actions[i], i == 0 ? 1 : 2, who, where, 0, 0, 1, 1, 0, 0, InputDevice.SOURCE_TOUCHSCREEN, 0));
        assertEquals("ACTIVE press 1\nACTIVE below 1\nACTIVE press 0\nPRESS press 1\n", heard());
    }

    @Test public void whatIsDisabledOrLetsThroughHearsNothing() {
        heard();
        s.tap(s.find("dead"));
        assertEquals("", heard());
        s.tap(s.find("through"));
        assertEquals("ACTIVE below 1\nACTIVE below 0\nPRESS below 1\n", heard());
    }

    // ---- keys ----

    @Test public void tabGoesRoundAndEnterPresses() {
        s.view.requestFocus();
        heard();
        s.key(KeyEvent.ACTION_DOWN, KeyEvent.KEYCODE_TAB, 0, 0);
        assertEquals("KEY page 1 \"Tab|\"\nFOCUS press 1 1\n", heard());
        s.key(KeyEvent.ACTION_UP, KeyEvent.KEYCODE_TAB, 0, 0);
        assertEquals("KEY press 0 \"Tab|\"\n", heard());
        s.key(KeyEvent.ACTION_DOWN, KeyEvent.KEYCODE_ENTER, 0, 0);
        s.key(KeyEvent.ACTION_DOWN, KeyEvent.KEYCODE_ENTER, 0, 1);
        s.key(KeyEvent.ACTION_UP, KeyEvent.KEYCODE_ENTER, 0, 0);
        assertEquals("PRESS press 1\n", heard());
        s.key(KeyEvent.ACTION_DOWN, KeyEvent.KEYCODE_F10, KeyEvent.META_SHIFT_ON, 0);
        assertEquals("CONTEXT press 20 15\n", heard());
        s.key(KeyEvent.ACTION_DOWN, KeyEvent.KEYCODE_TAB, KeyEvent.META_SHIFT_ON | KeyEvent.META_SHIFT_LEFT_ON, 0);
        // Backwards from the first stop to the last. A field that cannot be changed is one, too.
        assertEquals("KEY press 1 mods=1 \"Tab|\"\nFOCUS press 0 1\nFOCUS Number 1 1\n", heard());
        assertTrue(s.find("Number").field.isFocused());
        String order = "";
        for (int i = 0; i < 8; i++) {
            s.type(KeyEvent.KEYCODE_TAB);
            NodeView at = NodeView.of(s.view.findFocus());
            order += (at.field != null ? at.field.getHint() : at.getContentDescription()) + " ";
        }
        assertEquals("press turned large slanted below through Secret Fixed ", order);
    }

    @Test public void aKeyHasItsNameItsTextAndItsModifiers() {
        s.view.requestFocus();
        heard();
        s.key(KeyEvent.ACTION_DOWN, KeyEvent.KEYCODE_X, 0, 0);
        s.key(KeyEvent.ACTION_DOWN, KeyEvent.KEYCODE_X, 0, 1);
        s.key(KeyEvent.ACTION_UP, KeyEvent.KEYCODE_X, 0, 0);
        s.key(KeyEvent.ACTION_DOWN, KeyEvent.KEYCODE_X, KeyEvent.META_ALT_ON | KeyEvent.META_ALT_LEFT_ON | KeyEvent.META_META_ON | KeyEvent.META_META_LEFT_ON, 0);
        s.key(KeyEvent.ACTION_DOWN, KeyEvent.KEYCODE_FORWARD_DEL, 0, 0);
        s.key(KeyEvent.ACTION_DOWN, KeyEvent.KEYCODE_SPACE, 0, 0);
        assertEquals("KEY page 1 \"x|x\"\nKEY page 1 1 \"x|x\"\nKEY page 0 \"x|x\"\nKEY page 1 mods=12 \"x|\"\nKEY page 1 \"Delete|\"\nKEY page 1 \" | \"\n", heard());
    }

    // ---- fields ----

    @Test public void fieldsKeepToTheirRules() {
        FieldBox secret = s.find("Secret").field, fixed = s.find("Fixed").field, number = s.find("Number").field;
        heard();
        secret.getText().insert(3, "defgh");
        Stage.idle();
        assertEquals("only what fits into five letters", "TEXT Secret 0 \"abcde\"\n", heard());
        assertTrue(secret.getTransformationMethod() instanceof android.text.method.PasswordTransformationMethod);
        fixed.requestFocus();
        s.type(KeyEvent.KEYCODE_A);
        assertEquals("fixed", fixed.getText().toString());
        assertEquals("FOCUS Fixed 1\n", heard().replaceAll("KEY.*\n", ""));
        assertEquals(android.text.InputType.TYPE_CLASS_NUMBER, number.getInputType() & android.text.InputType.TYPE_MASK_CLASS);
    }

    // ---- dragging ----

    @Test public void filesAndTextsAreDropped() throws Exception {
        NodeView n = s.find("drop");
        heard();
        java.io.File file = new java.io.File(s.activity().getCacheDir(), "a b.txt");
        java.nio.file.Files.write(file.toPath(), "content".getBytes(StandardCharsets.UTF_8));
        s.drag(android.view.DragEvent.ACTION_DRAG_STARTED, n, null);
        s.drag(android.view.DragEvent.ACTION_DRAG_LOCATION, n, null);
        assertEquals("DRAG_OVER drop 1\n", heard());
        s.drag(android.view.DragEvent.ACTION_DROP, n, ClipData.newPlainText("", "some text"));
        assertEquals("DROP_TEXT drop 0 \"some text\"\n", heard());
        s.drag(android.view.DragEvent.ACTION_DRAG_LOCATION, n, null);
        heard();
        s.drag(android.view.DragEvent.ACTION_DROP, n, ClipData.newRawUri("", android.net.Uri.fromFile(file)));
        Stage.pictures();
        String got = heard();
        assertTrue(got, got.startsWith("DROP_FILES drop 0 \"/") && got.endsWith("a b.txt\"\n"));
        String path = got.substring(got.indexOf('"') + 1, got.lastIndexOf('"'));
        assertArrayEquals("content".getBytes(StandardCharsets.UTF_8), java.nio.file.Files.readAllBytes(java.nio.file.Paths.get(path)));
    }

    // ---- what an app asks for ----

    @Test public void theAppCopiesNamesTheWindowAndOpensAddresses() {
        s.view.requestFocus();
        s.type(KeyEvent.KEYCODE_C);
        ClipboardManager board = (ClipboardManager) s.activity().getSystemService(Context.CLIPBOARD_SERVICE);
        assertEquals("copied", board.getPrimaryClip().getItemAt(0).getText().toString());
        s.type(KeyEvent.KEYCODE_T);
        assertEquals("Looks", s.activity().getTitle().toString());
        s.type(KeyEvent.KEYCODE_U);
        Intent sent = shadowOf(s.activity()).getNextStartedActivity();
        assertNotNull(sent);
        assertEquals("https://example.com/", sent.getDataString());
    }

    @Test public void aLinkInATextOpensItsAddress() {
        NodeView rich = s.find("Read the page or not");
        float d = s.view.units.density;
        s.finger(MotionEvent.ACTION_DOWN, s.spot(rich, 10 * d, 10 * d));
        s.finger(MotionEvent.ACTION_UP, s.spot(rich, 10 * d, 10 * d));
        assertEquals(null, shadowOf(s.activity()).getNextStartedActivity());
        s.finger(MotionEvent.ACTION_DOWN, s.spot(rich, 60 * d, 10 * d));
        s.finger(MotionEvent.ACTION_UP, s.spot(rich, 60 * d, 10 * d));
        Stage.idle();
        assertEquals("https://example.com/page", shadowOf(s.activity()).getNextStartedActivity().getDataString());
    }

    // ---- the system around ----

    @Test @Config(sdk = 36) public void barsAndTheKeyboardTakeTheirPart() {
        heard();
        int bottom = s.view.getHeight();
        s.view.dispatchApplyWindowInsets(new android.view.WindowInsets.Builder()
                .setInsets(android.view.WindowInsets.Type.statusBars(), Insets.of(0, 90, 0, 0))
                .setInsets(android.view.WindowInsets.Type.ime(), Insets.of(0, 0, 0, 900)).build());
        s.layout();
        assertEquals("ENV window 411 " + number((bottom - 990) / 3.0) + " 3 mods=16\n", heard());
        assertEquals(90, s.view.originY());
        TreeTest.compare(s);
    }

    @Test @Config(qualifiers = "ar-rXB-ldrtl-w411dp-h823dp-night-xhdpi") public void rightToLeftInTheDark() {
        ByteBuffer in = ByteBuffer.wrap(ears.heard.get(0)).order(ByteOrder.LITTLE_ENDIAN);
        assertEquals(2, in.getDouble(33), 0);
        assertEquals("dark, from right to left", 9, in.getInt(49) & 9);
        TreeTest.compare(s);
        android.graphics.Bitmap seen = s.picture();
        Stage.show(seen, "rtl");
        // A text of no stated color is light, and starts at the right.
        NodeView start = s.find("STRASSE");
        int left = Integer.MAX_VALUE, light = 0;
        for (int x = 0; x < start.getWidth(); x++) {
            for (int y = 0; y < start.getHeight(); y++) {
                if (android.graphics.Color.luminance(s.color(seen, start, x / 2.0, y / 2.0)) < 0.5) continue;
                left = Math.min(left, x);
                light++;
            }
        }
        assertTrue(light > 50);
        assertTrue("starts at " + left, left > start.getWidth() / 4);
    }
}
