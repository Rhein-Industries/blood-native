package blood.host;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertTrue;

import android.graphics.Bitmap;
import android.graphics.Color;
import android.graphics.RectF;
import android.view.KeyEvent;
import android.graphics.Canvas;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.util.Arrays;
import org.robolectric.RuntimeEnvironment;
import org.junit.After;
import org.junit.Test;
import org.junit.runner.RunWith;
import org.robolectric.RobolectricTestRunner;
import org.robolectric.annotation.Config;
import org.robolectric.annotation.GraphicsMode;

/** Looks at the pixels of every look, drawing, image and text. Places are in points. */
@RunWith(RobolectricTestRunner.class)
@GraphicsMode(GraphicsMode.Mode.NATIVE)
@Config(sdk = {28, 36}, qualifiers = "w411dp-h823dp-xxhdpi")
public class LooksTest {
    private static final int RED = Color.RED, GREEN = Color.GREEN, BLUE = Color.BLUE, BLACK = Color.BLACK, WHITE = Color.WHITE;

    private final Stage s = new Stage(Stage.program("looks"));
    private Bitmap seen;

    @After public void close() {
        s.close();
    }

    private void look() {
        // A drawing asks for its images when it is drawn first.
        s.picture();
        Stage.pictures();
        seen = s.picture();
    }

    private void is(String name, double x, double y, int color) {
        s.isColor(seen, s.find(name), x, y, color);
    }

    private int at(String name, double x, double y) {
        return s.color(seen, s.find(name), x, y);
    }

    private static int gray(int color) {
        return (Color.red(color) + Color.green(color) + Color.blue(color)) / 3;
    }

    @Test public void backgroundsBordersAndCorners() {
        look();
        Stage.show(seen, "looks");
        is("plain", 0.5, 0.5, RED);
        is("plain", 39.5, 39.5, RED);
        is("plain", -0.5, 20, WHITE);
        is("plain", 40.5, 20, WHITE);
        is("round", 0.5, 0.5, WHITE);
        is("round", 20, 1, BLACK);
        is("round", 1, 20, BLACK);
        is("round", 20, 3, BLUE);
        // The border follows the corner, which is cut off about 3.5 points from the tip.
        is("round", 4.5, 4.5, BLACK);
        is("round", 6.5, 6.5, BLUE);
        is("sides", 20, 3, RED);
        is("sides", 37, 20, GREEN);
        is("sides", 20, 37, BLUE);
        is("sides", 3, 20, BLACK);
        is("sides", 20, 20, WHITE);
        is("dotted", 20, 20, WHITE);
        boolean gap = false, ink = false;
        for (int i = 4; i < 36; i++) {
            gap |= gray(at("dashed", i, 2)) > 200;
            ink |= gray(at("dashed", i, 2)) < 50;
        }
        assertTrue(gap && ink);
        is("outline", -1, 20, WHITE);
        is("outline", -4, 20, RED);
        is("outline", 44, 20, RED);
        is("outline", 20, 44, RED);
        is("outline", -5.5, 20, WHITE);
    }

    @Test public void gradients() {
        look();
        is("across", 0.2, 20, RED);
        is("across", 20, 1, 0xff800080);
        is("across", 39.8, 20, BLUE);
        is("up", 20, 39.8, RED);
        is("up", 20, 0.2, BLUE);
        is("radial", 20, 20, WHITE);
        // It ends in the corners, 28.3 points away.
        is("radial", 20 + 14.1, 20, 0xff808080);
        is("radial", 0.2, 0.2, 0xff010101);
        is("conic", 21, 0.5, 0xfffbfbfb);
        is("conic", 39, 20, 0xffbfbfbf);
        is("conic", 20, 39, 0xff808080);
        is("conic", 1, 20, 0xff404040);
        is("stripes", 2, 20, RED);
        is("stripes", 7, 20, BLUE);
        is("stripes", 12, 20, RED);
        is("stripes", 37, 20, BLUE);
    }

    @Test public void shadows() {
        look();
        // Moved down by ten and five smaller on each side.
        is("shadow", 20, 39, WHITE);
        is("shadow", 20, 44, RED);
        is("shadow", 6, 44, RED);
        is("shadow", 4, 44, WHITE);
        is("shadow", 20, 46, WHITE);
        is("inset", 5, 20, RED);
        is("inset", 11, 20, WHITE);
        // A blur of 12 is a soft edge from 12 points outside to 12 inside of the shadow's edge.
        assertEquals(128, gray(at("soft shadow", 20, 44)), 25);
        assertTrue(gray(at("soft shadow", 20, 41)) < gray(at("soft shadow", 20, 47)));
        assertTrue(gray(at("soft shadow", 20, 50)) > 200);
        is("soft shadow", 20, 58, WHITE);
        is("soft shadow", 20, 20, WHITE);
    }

    @Test public void layersClipsAndDepth() {
        look();
        // Half of each color, not half of a half where they overlap.
        is("half", 5, 5, 0xffff7f7f);
        is("half", 20, 20, 0xff7f7fff);
        is("half", 35, 35, 0xff7f7fff);
        is("cut", 20, 20, RED);
        is("cut", 1, 1, WHITE);
        is("cut", 45, 20, WHITE);
        is("stands out", 15, 10, RED);
        is("gone", 20, 20, WHITE);
        is("high", 20, 20, RED);
        is("low", 25, 25, BLUE);
        assertEquals(128, gray(at("soft", 15, 0)), 20);
        assertTrue(gray(at("soft", 15, 15)) < 10);
        assertTrue(gray(at("soft", 15, -4)) > 180);
    }

    @Test public void transforms() {
        look();
        // Turned by a quarter around its middle and moved: 60 by 20 became 20 by 60.
        NodeView press = s.find("press");
        s.isColor(seen, press, 60 - 10 + 30 + 10, 20 - 10 - 28, BLUE);
        s.isColor(seen, press, 50 + 30 + 10, 10 + 28, BLUE);
        s.isColor(seen, press, 50 + 10, 10, WHITE);
        s.isColor(seen, press, 120 + 39, 29, BLUE);
        s.isColor(seen, press, 120 + 41, 29, WHITE);
        // Slanted by one to one: the lower edge is 20 further right.
        s.isColor(seen, press, 170 + 2, 1, BLUE);
        s.isColor(seen, press, 170 + 2, 18, WHITE);
        s.isColor(seen, press, 170 + 36, 18, BLUE);
    }

    @Test public void images() {
        look();
        // Twice as wide as high: 32 by 16 in the middle of 32 by 32, with a clear first line.
        is("contain", 8, 6, WHITE);
        is("contain", 8, 9, WHITE);
        is("contain", 8, 20, RED);
        is("contain", 24, 20, BLUE);
        is("cover", 8, 3, WHITE);
        is("cover", 8, 20, RED);
        is("cover", 24, 31, BLUE);
        is("fill", 8, 31, RED);
        is("fill", 8, 3, WHITE);
        is("none", 13, 17, RED);
        is("none", 11, 17, WHITE);
        is("none", 19, 17, BLUE);
        is("down", 13, 17, RED);
        is("down", 11, 17, WHITE);
        is("tinted", 8, 20, GREEN);
        is("tinted", 24, 20, GREEN);
        is("tinted", 8, 3, WHITE);
        // Eight by four pixels at two to a point.
        NodeView own = s.find("own size");
        assertEquals(4 * 3, own.getWidth());
        assertEquals(2 * 3, own.getHeight());
        is("own size", 1, 1.5, RED);
        is("own size", 3, 1.5, BLUE);
    }

    private NodeView canvas(int i) {
        int found = 0;
        for (NodeView n : s.all()) if (n.kind == Wire.CANVAS && found++ == i) return n;
        throw new AssertionError();
    }

    @Test public void drawings() {
        look();
        NodeView c = canvas(0);
        s.isColor(seen, c, 11, 10, RED);
        s.isColor(seen, c, 29, 10, RED);
        s.isColor(seen, c, 31, 10, WHITE);
        s.isColor(seen, c, 60, 5, BLUE);
        s.isColor(seen, c, 60, 20, WHITE);
        s.isColor(seen, c, 97, 10, GREEN);
        s.isColor(seen, c, 143, 10, GREEN);
        s.isColor(seen, c, 96, 6, WHITE);
        s.isColor(seen, c, 105, 30, BLACK);
        s.isColor(seen, c, 115, 30, WHITE);
        s.isColor(seen, c, 125, 30, BLACK);
        s.isColor(seen, c, 12, 52, WHITE);
        s.isColor(seen, c, 30, 70, 0xff7f007f);
        s.isColor(seen, c, 80, 70, WHITE);
        s.isColor(seen, c, 62, 70, 0xffff1919);
        s.isColor(seen, c, 61, 51, RED);
        // Starts to the right and goes round with the clock.
        s.isColor(seen, c, 149, 71.5, 0xfffcfcfc);
        s.isColor(seen, c, 130, 89, 0xffbfbfbf);
        s.isColor(seen, c, 111, 70, 0xff808080);
        s.isColor(seen, c, 130, 51, 0xff404040);
        RectF letters = ink(c, 60, 98, 120, 122);
        assertEquals(90, letters.centerX(), 1);
        assertEquals(110, letters.centerY(), 2);
        s.isColor(seen, c, 160, 110, BLUE);
        s.isColor(seen, c, 168, 110, BLUE);
        s.isColor(seen, c, 30, 160, RED);
        s.isColor(seen, c, 30, 145, WHITE);
        s.isColor(seen, c, 75, 145, RED);
        s.isColor(seen, c, 102, 132, WHITE);
        s.isColor(seen, c, 138, 132, BLUE);
        s.isColor(seen, c, 138, 168, BLUE);
        s.isColor(seen, c, 147, 135, BLACK);
        s.isColor(seen, c, 170, 135, GREEN);
        s.isColor(seen, c, 155, 145, WHITE);
    }

    /** What is not white in a part of a node, in points. */
    private RectF ink(NodeView n, int left, int top, int right, int bottom) {
        RectF r = null;
        for (float y = top; y < bottom; y += 1 / 3f) {
            for (float x = left; x < right; x += 1 / 3f) {
                if (gray(s.color(seen, n, x + 0.1, y + 0.1)) > 200) continue;
                if (r == null) r = new RectF(x, y, x, y); else r.union(x, y);
            }
        }
        if (r == null) throw new AssertionError("nothing there");
        return r;
    }

    /** What a canvas on the web makes of blue (4060e0) on orange (c08040), in the order of the wire format. */
    private static final int[] BLENDED = {0xff4060e0, 0xff4060e0, 0, 0xff4060e0, 0xffc08040, 0xffc08040, 0, 0xffc08040, 0xffffe0ff, 0xff4060e0,
            0, 0xff303038, 0xffd0b0e8, 0xffa16170, 0xff406040, 0xffc080e0, 0xffffcdff, 0xff040026, 0xff6060d1, 0xffa87070,
            0xff8020a0, 0xffa080b0, 0xff6f89ef, 0xffcd7d2d, 0xff6a88ff, 0xff985818};

    /** A shadow falls as far, and the same way, however the drawing is turned or made larger. */
    @Test public void shadowsStayOutOfTheTransform() {
        ByteBuffer d = ByteBuffer.allocate(64).order(ByteOrder.LITTLE_ENDIAN);
        d.putInt(3);
        d.put((byte) 4).putFloat(2).putFloat(2);
        d.put((byte) 23).putFloat(30).putFloat(0).putFloat(0).putInt(0xff0000ff);
        d.put((byte) 11).putFloat(5).putFloat(10).putFloat(10).putFloat(10);
        Bitmap b = Bitmap.createBitmap(100, 50, Bitmap.Config.ARGB_8888);
        Drawing.replay(Arrays.copyOf(d.array(), d.position()), false, new Canvas(b), 100, 50, new Units(RuntimeEnvironment.getApplication()), () -> {});
        // The square is at 10 to 30, so its shadow at 40 to 60.
        assertEquals(0xffff0000, b.getPixel(50, 30));
        assertEquals(0, b.getPixel(80, 30));
    }

    @Test public void blending() {
        look();
        NodeView c = canvas(1);
        for (int i = 0; i < BLENDED.length; i++) {
            // Before Android 10 the last ones are drawn as if they were the first.
            int want = i >= 16 && android.os.Build.VERSION.SDK_INT < 29 ? BLENDED[0] : BLENDED[i];
            int got = s.color(seen, c, i % 10 * 20 + 9, i / 10 * 30 + 14);
            if (want == 0) want = WHITE;
            for (int shift = 0; shift < 24; shift += 8) assertEquals("blend " + i + String.format(" got %08x want %08x", got, want), want >>> shift & 0xff, got >>> shift & 0xff, 12);
        }
        // Where there is only orange or only blue. Some ways take away what the blue does not cover.
        for (int i = 0; i < 10; i++) {
            boolean keeps = i != 1 && i != 2 && i != 5 && i != 7 && i != 9;
            assertEquals("left " + i, keeps ? 0xffc08040 : WHITE, s.color(seen, c, i * 20 + 3, 14));
            boolean shows = i != 1 && i != 3 && i != 5 && i != 6;
            assertEquals("right " + i, shows ? 0xff4060e0 : WHITE, s.color(seen, c, i * 20 + 15, 14));
        }
    }

    // ---- text ----

    @Test public void textStandsWhereItIsAligned() {
        look();
        RectF start = ink(s.find("Start"), 0, 0, 120, 20), center = ink(s.find("Center"), 0, 0, 120, 20), end = ink(s.find("End"), 0, 0, 120, 20);
        assertTrue(start.left < 2);
        assertEquals(60, center.centerX(), 1);
        assertTrue(end.right > 117);
        NodeView lines = s.find("one two three four five six seven eight nine ten");
        // Two lines of 20 points, and nothing of a third.
        ink(lines, 0, 0, 100, 20);
        RectF second = ink(lines, 0, 20, 100, 40);
        assertTrue(second.right > 80);
        assertEquals("STRASSE", s.find("STRASSE").text.text.toString());
        RectF one = ink(s.find("one two three four five six seven"), 0, 0, 101, 20);
        assertTrue(one.right <= 100);
    }

    @Test public void selectableTextLooksLikeAnyOther() {
        look();
        NodeView n = s.find("Take this along");
        android.widget.TextView box = (android.widget.TextView) n.inner;
        assertTrue(box.isTextSelectable());
        android.text.Layout own = n.text.fit(n.inside().width());
        assertEquals(own.getLineCount(), box.getLayout().getLineCount());
        assertEquals(own.getLineMax(0), box.getLayout().getLineMax(0), 0.1);
        assertEquals(own.getLineBaseline(0), box.getBaseline());
        assertEquals(own.getHeight(), box.getLayout().getHeight());
    }

    @Test public void spansHaveTheirOwnLook() {
        look();
        NodeView rich = s.find("Read the page or not");
        int blue = 0, green = 0;
        for (int x = 0; x < 200 * 3; x++) {
            for (int y = 0; y < 20 * 3; y++) {
                int c = s.color(seen, rich, x / 3.0 + 0.1, y / 3.0 + 0.1);
                if (c == BLUE) blue++;
                if (c == GREEN) green++;
            }
        }
        assertTrue(blue > 200);
        assertTrue(green > 1000);
    }

    // ---- easing ----

    @Test public void whatEasesTakesItsTime() {
        look();
        // Behind the edge of the window otherwise.
        NodeView eases = s.find("eases"), jumps = s.find("jumps");
        int from = eases.getLeft();
        s.key(KeyEvent.ACTION_DOWN, KeyEvent.KEYCODE_N, 0, 0);
        assertEquals(from + 300, jumps.getLeft());
        assertEquals(from, eases.getLeft());
        Stage.pass(500);
        assertEquals(from + 150, eases.getLeft(), 12);
        look();
        int half = at("eases", 20, 20);
        // Between red and blue, and three quarters thick.
        assertEquals(Color.blue(half) - 64, Color.red(half) - 64, 14);
        assertEquals(64, Color.green(half), 8);
        // It turns round where it is.
        s.key(KeyEvent.ACTION_DOWN, KeyEvent.KEYCODE_N, 0, 0);
        assertEquals(from + 150, eases.getLeft(), 12);
        Stage.pass(1100);
        assertEquals(from, eases.getLeft());
        look();
        is("eases", 20, 20, RED);
        s.key(KeyEvent.ACTION_DOWN, KeyEvent.KEYCODE_N, 0, 0);
        Stage.pass(1100);
        look();
        assertEquals(from + 300, eases.getLeft());
        is("eases", 20, 20, 0xff7f7fff);
        is("jumps", 20, 20, BLUE);
    }
}
