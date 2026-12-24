package blood.host;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertNotNull;
import static org.junit.Assert.assertTrue;

import android.view.KeyEvent;
import android.view.ViewGroup;
import java.util.ArrayList;
import java.util.Comparator;
import java.util.HashMap;
import java.util.List;
import java.util.Map;
import org.junit.Test;
import org.junit.runner.RunWith;
import org.robolectric.RobolectricTestRunner;
import org.robolectric.annotation.Config;
import org.robolectric.annotation.GraphicsMode;

/** Has a real session draw one random tree after another and holds the views against its nodes. */
@RunWith(RobolectricTestRunner.class)
@GraphicsMode(GraphicsMode.Mode.NATIVE)
@Config(sdk = {28, 36}, qualifiers = "w411dp-h823dp-xxhdpi")
public class TreeTest {
    /** Compares every view with the core's node: parent, order, place and size. */
    static int compare(Stage s) {
        String[] lines = s.saved().split("\n");
        float d = s.view.units.density;
        Map<Long, NodeView> views = new HashMap<>();
        for (NodeView v : s.all()) views.put(v.id, v);
        assertEquals("nodes", lines.length - 1, views.size());
        Map<Long, List<String[]>> held = new HashMap<>();
        for (int i = 1; i < lines.length; i++) {
            String[] f = lines[i].split(" ");
            NodeView v = views.get(Long.parseUnsignedLong(f[1]));
            String what = "node " + i + " of " + lines[0] + ": " + lines[i];
            assertNotNull(what, v);
            assertEquals(what, Integer.parseInt(f[2]), v.kind);
            assertEquals(what, Long.parseUnsignedLong(f[0]), v.around() != null ? v.around().id : 0);
            held.computeIfAbsent(Long.parseUnsignedLong(f[0]), k -> new ArrayList<>()).add(f);
            float x = 0, y = 0;
            for (NodeView at = v; at != null; at = at.around()) {
                x += at.getLeft();
                y += at.getTop();
                if (at.around() != null) {
                    x -= at.around().getScrollX();
                    y -= at.around().getScrollY();
                }
            }
            // The core puts edges on whole pixels, so there is nothing to round.
            assertEquals(what, Double.parseDouble(f[3]) * d, x - s.view.originX(), 0.05);
            assertEquals(what, Double.parseDouble(f[4]) * d, y - s.view.originY(), 0.05);
            assertEquals(what, Double.parseDouble(f[5]) * d, v.getWidth(), 0.05);
            assertEquals(what, Double.parseDouble(f[6]) * d, v.getHeight(), 0.05);
        }
        // Siblings stand as declared, unless a depth says more.
        for (Map.Entry<Long, List<String[]>> e : held.entrySet()) {
            List<String[]> kids = e.getValue();
            kids.sort(Comparator.comparingInt(f -> Integer.parseInt(f[7])));
            ViewGroup g = e.getKey() != 0 ? views.get(e.getKey()) : s.view;
            int first = g instanceof NodeView ? ((NodeView) g).firstChild() : 0;
            assertEquals(kids.size(), g.getChildCount() - first);
            for (int i = 0; i < kids.size(); i++) assertEquals(lines[0], Long.parseUnsignedLong(kids.get(i)[1]), ((NodeView) g.getChildAt(first + i)).id);
        }
        return views.size();
    }

    /** The lines that are drawn are those that were measured, and none that may be broken is wider than the box. */
    static void fits(NodeView v) {
        android.graphics.Rect in = v.inside();
        android.text.Layout l = v.text.fit(in.width());
        String what = v.text.text + " in " + in.width() + " by " + in.height();
        for (int i = 0; i < l.getLineCount(); i++) {
            // A box may be narrower than a letter.
            assertTrue(what, in.width() < 1.5 * l.getPaint().getTextSize() || l.getLineMax(i) <= in.width() + 1);
        }
        int last = l.getLineCount() - 1, from = l.getLineStart(last), cut = from + l.getEllipsisStart(last);
        if (l.getEllipsisCount(last) > 0 && !v.text.text.subSequence(from, cut).toString().trim().isEmpty()) {
            assertFalse(what + " has a gap before the ellipsis", Character.isWhitespace(v.text.text.charAt(cut - 1)));
        }
        float d = v.app.units.density;
        // A box is up to a pixel wider or narrower than the text was measured for.
        if (l.getWidth() == in.width()) assertEquals(what, v.text.measure(in.width() / d)[1] * d, l.getHeight(), 0.01);
    }

    @Test public void randomTreesStandWhereTheCoreHasThem() {
        Stage s = new Stage(Stage.program("trees 1"));
        int seen = 0, most = 0;
        for (int i = 0; i < 200; i++) {
            int n = compare(s);
            for (NodeView v : s.all()) if (v.text != null) fits(v);
            seen += n;
            if (n > most) {
                most = n;
                Stage.show(s.picture(), "tree");
            }
            s.type(KeyEvent.KEYCODE_N);
        }
        assertTrue(s.saved().startsWith("trees 201\n"));
        assertTrue("only " + seen + " nodes in all", seen > 2000);
        s.close();
    }
}
