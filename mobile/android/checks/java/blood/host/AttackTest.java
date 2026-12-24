package blood.host;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertTrue;

import android.view.KeyEvent;
import android.view.MotionEvent;
import java.io.IOException;
import java.lang.ref.WeakReference;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.file.Files;
import java.nio.file.Paths;
import java.util.ArrayList;
import java.util.List;
import java.util.Random;
import org.junit.Test;
import org.junit.runner.RunWith;
import org.robolectric.RobolectricTestRunner;
import org.robolectric.annotation.Config;
import org.robolectric.annotation.GraphicsMode;

/** Gives the view what no program should: broken updates, absurd sizes, endless trees, and too much of everything. */
@RunWith(RobolectricTestRunner.class)
@GraphicsMode(GraphicsMode.Mode.NATIVE)
@Config(sdk = {28, 36}, qualifiers = "w411dp-h823dp-xhdpi")
public class AttackTest {
    /** A program that takes everything and says nothing. */
    /** An app that says nothing, for updates written by hand. */
    static final class Silence implements Program {
        long events;

        @Override public double step(Screen screen, byte[] event, double now) {
            events++;
            return FOREVER;
        }

        @Override public byte[] save() { return new byte[0]; }
        @Override public void stop() {}
    }

    private static List<byte[]> recorded(String name) throws IOException {
        ByteBuffer in = ByteBuffer.wrap(Files.readAllBytes(Paths.get(System.getProperty("checks.data"), name + ".bin"))).order(ByteOrder.LITTLE_ENDIAN);
        List<byte[]> out = new ArrayList<>();
        while (in.hasRemaining()) {
            byte[] ops = new byte[in.getInt()];
            in.get(ops);
            in.position(in.getInt() + in.position());
            out.add(ops);
        }
        return out;
    }

    /** What must hold whatever came before: every node that is known is in the tree, once. */
    private static void sound(Stage s) {
        List<NodeView> all = s.all();
        for (NodeView v : all) {
            assertFalse(v.dead);
            assertTrue(v.isAttachedToWindow());
        }
        s.picture();
        Stage.idle();
    }

    private static void clear(Stage s) {
        Script gone = new Script();
        for (NodeView v : s.all()) if (v.around() == null) gone.op(Wire.REMOVE).u64(v.id);
        s.view.apply(gone.end());
        assertEquals(0, s.view.getChildCount());
    }

    // ---- broken bytes ----

    @Test public void anUpdateThatEndsTooEarlyIsCarriedOutAsFarAsItGoes() throws IOException {
        Stage s = new Stage(new Silence());
        for (String name : new String[] {"looks", "form"}) {
            byte[] whole = recorded(name).get(0);
            int step = Math.max(1, whole.length / 150);
            for (int n = 4; n < whole.length - 1; n += step) {
                assertFalse("cut at " + n, s.view.apply(java.util.Arrays.copyOf(whole, n)));
                if (n % 10 == 0) sound(s);
            }
            // The rest still arrives.
            assertTrue(s.view.apply(whole));
            sound(s);
            clear(s);
        }
        s.close();
    }

    @Test public void bytesThatAreWrongDoNoHarm() throws IOException {
        Stage s = new Stage(new Silence());
        Random dice = new Random(5);
        List<byte[]> all = recorded("trees");
        all.addAll(recorded("looks"));
        all.addAll(recorded("form"));
        for (int round = 0; round < 400; round++) {
            byte[] ops = all.get(dice.nextInt(all.size())).clone();
            for (int i = dice.nextInt(8); i >= 0; i--) {
                int at = 4 + dice.nextInt(ops.length - 4);
                ops[at] = (byte) (dice.nextBoolean() ? dice.nextInt() : ops[at] ^ 1 << dice.nextInt(8));
            }
            try {
                s.view.apply(ops);
            } catch (Throwable e) {
                throw new AssertionError("round " + round, e);
            }
            if (round % 20 == 0) sound(s);
            if (round % 50 == 49) clear(s);
        }
        s.close();
    }

    @Test public void noiseDoesNoHarm() {
        Stage s = new Stage(new Silence());
        Random dice = new Random(6);
        for (int round = 0; round < 3000; round++) {
            byte[] ops = new byte[4 + dice.nextInt(200)];
            dice.nextBytes(ops);
            ByteBuffer.wrap(ops).order(ByteOrder.LITTLE_ENDIAN).putInt(Wire.VERSION);
            s.view.apply(ops);
        }
        sound(s);
        s.close();
    }

    @Test public void anotherVersionIsRefused() {
        Stage s = new Stage(new Silence());
        try {
            s.view.apply(new byte[] {9, 0, 0, 0, 0});
        } catch (IllegalStateException e) {
            assertTrue(e.getMessage(), e.getMessage().contains("version 9"));
            s.close();
            return;
        }
        throw new AssertionError();
    }

    // ---- made up trees ----

    private static final String[] TEXTS = {"", " ", "a", "Gr\u00fc\u00dfe \u4f60\u597d", "\u05e9\u05dc\u05d5\u05dd \u05e2\u05d5\u05dc\u05dd 123", "\u0645\u0631\u062d\u0628\u0627 \u0628\u0627\u0644\u0639\u0627\u0644\u0645",
            "\ud83d\udc68\u200d\ud83d\udc69\u200d\ud83d\udc67\u200d\ud83d\udc66\ud83c\uddea\ud83c\uddfa", "a\ud83d", "\udc00b", "e\u0301\u0301\u0301\u0301", "one\ntwo\r\nthree\n", "\u0000\u001f\u200b\u202e\u2028\u2029", "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"};
    private static final float[] SIZES = {0, 0, 1, 7.5f, 40, 200, 411, 3000, -20, 1e7f, Float.NaN, Float.POSITIVE_INFINITY};

    private static float size(Random dice) { return SIZES[dice.nextInt(SIZES.length - (dice.nextInt(8) == 0 ? 0 : 5))]; }

    /** Any operation on any of forty nodes, most of which are there. */
    private static void any(Script out, Random dice) {
        long id = 1 + dice.nextInt(40), other = dice.nextInt(41);
        switch (dice.nextInt(9)) {
            case 0: case 1: out.create(id, other, dice.nextInt(41), dice.nextInt(8), other == 0 && dice.nextBoolean() ? 1 + dice.nextInt(3) : 0); break;
            case 2: if (dice.nextInt(3) == 0) out.op(Wire.REMOVE).u64(id); break;
            case 3: out.op(Wire.MOVE).u64(id).u64(other); break;
            case 4: case 5: out.frame(id, size(dice), size(dice), size(dice), size(dice)); break;
            case 6: out.wants(id, dice.nextInt()); break;
            case 7: {
                String t = TEXTS[dice.nextInt(TEXTS.length)];
                Script c = dice.nextInt(3) == 0 ? Script.field(t, "", dice.nextBoolean()) : dice.nextBoolean() ? Script.text(t, 14, dice.nextInt(4) == 0) : Script.control(dice.nextInt(7), dice.nextInt(3) - 0.5, 0, dice.nextInt(3), t);
                out.content(id, c);
                break;
            }
            default: {
                int op = Wire.FOCUS + dice.nextInt(5);
                if (op == Wire.BLUR) out.op(op); else out.op(op).u64(id);
                if (op == Wire.SCROLL_TO) out.f32(size(dice)).f32(size(dice)).u8(dice.nextInt(2));
                if (op == Wire.SELECT) out.u64(dice.nextInt(9)).u64(dice.nextLong());
            }
        }
    }

    @Test public void anyOperationsInAnyOrderKeepTheTreeWhole() {
        Silence quiet = new Silence();
        Stage s = new Stage(quiet);
        Random dice = new Random(7);
        long now = 0;
        for (int round = 0; round < 1500; round++) {
            Script u = new Script();
            for (int i = dice.nextInt(12); i >= 0; i--) any(u, dice);
            s.view.apply(u.end());
            // With fingers, a mouse and keys at work, so that what they are on goes away under them.
            float[] at = {dice.nextInt(822), dice.nextInt(1600)};
            switch (dice.nextInt(7)) {
                case 0: s.finger(MotionEvent.ACTION_DOWN, at); break;
                case 1: s.finger(MotionEvent.ACTION_MOVE, at); break;
                case 2: s.finger(MotionEvent.ACTION_UP, at); break;
                case 3: s.mouse(MotionEvent.ACTION_HOVER_MOVE, at, 0, 0); break;
                case 4: s.wheel(at, dice.nextInt(5) - 2); break;
                case 5: s.type(new int[] {KeyEvent.KEYCODE_TAB, KeyEvent.KEYCODE_A, KeyEvent.KEYCODE_SPACE, KeyEvent.KEYCODE_ENTER, KeyEvent.KEYCODE_DPAD_DOWN, KeyEvent.KEYCODE_ESCAPE}[dice.nextInt(6)]); break;
                default: if (dice.nextInt(4) == 0) Stage.pass(600); else Stage.idle();
            }
            if (round % 25 == 0) sound(s);
        }
        assertTrue("only " + quiet.events, quiet.events > 100);
        clear(s);
        s.close();
    }

    @Test public void aDeepTreeIsDrawnAndFound() {
        Stage s = new Stage(new Silence());
        int deep = 150;
        Script u = new Script();
        for (int i = 1; i <= deep; i++) u.create(i, i - 1, 0, i % 10 == 0 ? Wire.SCROLL : Wire.VIEW, 0).frame(i, 1, 1, 400 - i, 700 - i);
        u.create(deep + 1, deep, 0, Wire.TEXT, 0).frame(deep + 1, 0, 0, 100, 20).content(deep + 1, Script.text("deep", 14, false));
        s.view.apply(u.end());
        sound(s);
        float[] at = s.middle(s.find("deep"));
        assertEquals(deep + 1, s.view.at(at[0], at[1]).id);
        assertEquals((deep + 0f) * 2, s.spot(s.find("deep"), 0, 0)[0], 0.1);
        clear(s);
        s.close();
    }

    @Test public void anyTextIsDrawnAsItWasMeasured() {
        Stage s = new Stage(new Silence());
        Random dice = new Random(8);
        List<String> texts = new ArrayList<>(java.util.Arrays.asList(TEXTS));
        texts.add("Cache layer for the catalogue service");
        texts.add("catalogue    ill  lilt lit it iii all");
        texts.add("Cache layer for the catalogue service and the\tdetails of it all");
        texts.add("\u05e9\u05dc\u05d5\u05dd \u05e2\u05d5\u05dc\u05dd  and \u05e2\u05d5\u05d3 more of it 1, 2, 3");
        float d = s.view.units.density;
        for (String t : texts) {
            for (int i = 0; i < 60; i++) {
                double room = dice.nextInt(5) == 0 ? dice.nextInt(12) : dice.nextInt(400) + dice.nextDouble();
                int lines = dice.nextInt(4);
                boolean wrap = dice.nextInt(4) > 0;
                byte[] content = Script.text(t, 10 + dice.nextInt(20), false, dice.nextInt(4), lines, wrap).part();
                double[] size = s.view.measure(Wire.TEXT, content, -1, -1, room);
                String what = t + " in " + room + ", " + lines + " lines";
                double word = s.view.measure(Wire.TEXT, content, -1, -1, 0)[0];
                assertTrue(what + " is " + size[0] + " wide", size[0] >= 0 && size[0] <= Math.max(room, wrap ? word : 0) + 1 / d);
                TextBlock block = TextBlock.of(content, s.view.units, false);
                // The core puts the edges of the box on whole pixels, one more or less.
                android.text.Layout l = block.fit((float) Math.ceil(size[0] * d));
                int shown = lines > 0 ? Math.min(lines, l.getLineCount()) : l.getLineCount();
                assertEquals(what, size[1] * d, l.getLineTop(shown), 0.01);
                assertEquals(what, size[2] * d, l.getLineBaseline(0), 0.01);
                int last = l.getLineCount() - 1, cut = l.getLineStart(last) + l.getEllipsisStart(last);
                if (l.getEllipsisCount(last) > 0 && !block.text.subSequence(l.getLineStart(last), cut).toString().trim().isEmpty()) {
                    assertFalse(what, Character.isWhitespace(block.text.charAt(cut - 1)));
                }
            }
        }
        s.close();
    }

    @Test public void aBookInAText() {
        StringBuilder b = new StringBuilder();
        for (int i = 0; i < 20000; i++) b.append("Lorem ipsum ").append(i).append(i % 9 == 0 ? "\n" : " ");
        Stage s = new Stage(new Silence());
        String book = b.toString();
        byte[] content = Script.text(book, 14, false).part();
        double[] size = s.view.measure(Wire.TEXT, content, -1, -1, 400);
        assertTrue(size[0] > 300 && size[0] <= 400 && size[1] > 30000);
        s.view.apply(new Script().create(1, 0, 0, Wire.SCROLL, 0).content(1, Script.axes(false, true)).frame(1, 0, 0, 411, 700).create(2, 1, 0, Wire.TEXT, 0).frame(2, 0, 0, 400, (float) size[1]).content(2, Script.text(book, 14, false))
                .op(Wire.EXTENT).u64(1).f32(400).f32((float) size[1]).create(3, 0, 1, Wire.INPUT, 0).frame(3, 0, 700, 400, 100).content(3, Script.field(book, "", true)).end());
        sound(s);
        assertEquals(book, s.kind(Wire.INPUT).field.getText().toString());
        s.kind(Wire.SCROLL).scrolling.to(0, 1e9f);
        assertEquals(Math.round((size[1] - 700) * 2), s.kind(Wire.SCROLL).getScrollY(), 1);
        s.close();
    }

    // ---- too much ----

    @Test public void thousandsOfUpdatesLeaveNothingBehind() {
        Stage s = new Stage(Stage.program("trees 1"));
        List<WeakReference<NodeView>> gone = new ArrayList<>();
        long before = 0;
        for (int i = 0; i < 2000; i++) {
            if (i == 500) {
                // Android holds a view for as long as its bars take to fade.
                Stage.pass(2000);
                before = used();
            }
            if (i % 100 == 0) for (NodeView v : s.all()) gone.add(new WeakReference<>(v));
            // Many updates for each frame, as fast as a program can.
            s.key(KeyEvent.ACTION_DOWN, KeyEvent.KEYCODE_N, 0, 0);
            if (i % 10 == 9) Stage.pass(16);
        }
        Stage.pass(2000);
        long after = used();
        // Other threads of the JVM let go of things when they get to it.
        for (int i = 0; i < 30 && after - before >= 16 << 20; i++) {
            Stage.pass(1000);
            after = used();
        }
        TreeTest.compare(s);
        assertTrue("grew from " + before + " to " + after, after - before < 16 << 20);
        int kept = 0;
        assertTrue(s.view.units.texts.size() <= 256);
        for (WeakReference<NodeView> v : gone) if (v.get() != null && v.get().dead) kept++;
        assertTrue(kept + " of " + gone.size() + " views that are gone are still held", kept < 10);
        s.close();
    }

    private static long used() {
        for (int i = 0; i < 3; i++) {
            System.gc();
            System.runFinalization();
        }
        return Runtime.getRuntime().totalMemory() - Runtime.getRuntime().freeMemory();
    }

    @Test public void aViewIsNotHeldByWhatOutlivesIt() {
        Stage s = new Stage(Stage.program("looks"));
        s.picture();
        WeakReference<AppView> view = new WeakReference<>(s.view);
        s.recreate();
        s.picture();
        assertFalse(s.view == view.get());
        for (int i = 0; i < 10 && view.get() != null; i++) used();
        // The test's own window manager keeps the last few windows, but not the host.
        AppView old = view.get();
        if (old != null) assertEquals("what is closed holds no nodes", 0, old.getChildCount());
        s.close();
    }
}
