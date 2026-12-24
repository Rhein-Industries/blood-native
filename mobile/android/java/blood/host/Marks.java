package blood.host;

import android.os.Bundle;
import android.util.LongSparseArray;
import android.view.View;

/**
 * What only the views know: how far each node is scrolled and where the text cursor is. A node has
 * the same number each time the app runs, so this outlives the views and also the process.
 */
final class Marks {
    private final LongSparseArray<float[]> scrolls = new LongSparseArray<>();
    private long focus;
    private int from = -1, to = -1;

    /** Notes how things stand. */
    static Marks of(LongSparseArray<NodeView> nodes) {
        Marks m = new Marks();
        for (int i = 0; i < nodes.size(); i++) {
            NodeView n = nodes.valueAt(i);
            float d = n.app.units.density;
            if (n.scrolling != null && (n.getScrollX() != 0 || n.getScrollY() != 0)) m.scrolls.put(n.id, new float[] {n.getScrollX() / d, n.getScrollY() / d});
            if (n.focused) {
                m.focus = n.id;
                if (n.field != null) {
                    m.from = n.field.getSelectionStart();
                    m.to = n.field.getSelectionEnd();
                }
            }
        }
        return m;
    }

    Bundle save() {
        Bundle b = new Bundle();
        long[] ids = new long[scrolls.size()];
        float[] at = new float[2 * ids.length];
        for (int i = 0; i < ids.length; i++) {
            ids[i] = scrolls.keyAt(i);
            System.arraycopy(scrolls.valueAt(i), 0, at, 2 * i, 2);
        }
        b.putLongArray("scrolled", ids);
        b.putFloatArray("offsets", at);
        b.putLong("focus", focus);
        b.putInt("from", from);
        b.putInt("to", to);
        return b;
    }

    static Marks load(Bundle b) {
        Marks m = new Marks();
        if (b == null) return m;
        long[] ids = b.getLongArray("scrolled");
        float[] at = b.getFloatArray("offsets");
        for (int i = 0; ids != null && at != null && i < ids.length && 2 * i + 1 < at.length; i++) m.scrolls.put(ids[i], new float[] {at[2 * i], at[2 * i + 1]});
        m.focus = b.getLong("focus");
        m.from = b.getInt("from", -1);
        m.to = b.getInt("to", -1);
        return m;
    }

    /** Brings the nodes back to where they were, once they have their sizes. */
    void apply(LongSparseArray<NodeView> nodes) {
        for (int i = 0; i < scrolls.size(); i++) {
            NodeView n = nodes.get(scrolls.keyAt(i));
            float[] at = scrolls.valueAt(i);
            if (n != null && n.scrolling != null) n.scrolling.to(at[0] * n.app.units.density, at[1] * n.app.units.density);
        }
        NodeView n = nodes.get(focus);
        if (n == null) return;
        View v = n.inner != null ? n.inner : n;
        v.requestFocus();
        if (n.field != null && from >= 0 && to >= 0) {
            int most = n.field.length();
            n.field.setSelection(Math.min(from, most), Math.min(to, most));
        }
    }
}
