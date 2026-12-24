package blood.host;

import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertTrue;

import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.List;

/** Passes events on to a program and keeps them. */
final class Ears implements Program {
    private static final String[] KINDS = {"", "PRESS", "CONTEXT", "HOVER", "ACTIVE", "FOCUS", "KEY", "POINTER", "WHEEL", "TEXT", "SELECT", "SUBMIT", "NUMBER", "TOGGLE",
            "SCROLL", "DRAG_OVER", "DROP_FILES", "DROP_TEXT", "DISMISS", "ENV", "FRAME", "CLOSE", "TYPED", "LINK", "LOCALE", "COMPOSE", "PASTE", "LOADED", "FACTS", "BACK", "", "ACTION"};

    private final Program program;
    private final List<byte[]> heard = new ArrayList<>();

    Ears(Program program) { this.program = program; }

    @Override public double step(Screen screen, byte[] event, double now) {
        if (event.length > 0) heard.add(event);
        return program.step(screen, event, now);
    }

    @Override public byte[] save() { return program.save(); }
    @Override public void stop() { program.stop(); }

    /** The bytes of an event that was heard since the last call of {@link #heard}. */
    ByteBuffer raw(int i) {
        return ByteBuffer.wrap(heard.get(i)).order(ByteOrder.LITTLE_ENDIAN);
    }

    static String number(double x) {
        return x == Math.rint(x) ? String.valueOf((long) x) : String.format("%.2f", x);
    }

    /** What the app was told of its surroundings up to now, by its names. */
    final java.util.Map<String, String> facts = new java.util.TreeMap<>();

    private void facts(byte[] text) {
        String[] all = new String(text, StandardCharsets.UTF_8).split(Events.BETWEEN, -1);
        for (int i = 0; i + 1 < all.length; i += 2) facts.put(all[i], all[i + 1]);
    }

    /** The first parts of a text. */
    private static byte[] keep(byte[] text, int parts) {
        String[] all = new String(text, StandardCharsets.UTF_8).split(Events.BETWEEN, -1);
        return String.join(Events.BETWEEN, java.util.Arrays.copyOf(all, Math.min(parts, all.length))).getBytes(StandardCharsets.UTF_8);
    }

    /** What was heard since the last call: kind, name of the node, numbers, modifiers, code and text. */
    String heard(Stage s) {
        StringBuilder out = new StringBuilder();
        for (byte[] bytes : heard) {
            ByteBuffer in = ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN);
            int kind = in.get() & 0xff;
            long id = in.getLong();
            double now = in.getDouble();
            assertTrue(now > 0 && now <= android.os.SystemClock.uptimeMillis());
            double[] n = {in.getDouble(), in.getDouble(), in.getDouble(), in.getDouble()};
            // Only whether the number for the fonts changes matters.
            if (kind == Events.ENV) n[3] = 0;
            int mods = in.getInt(), code = in.getInt();
            byte[] text = new byte[in.getInt()];
            in.get(text);
            assertFalse(in.hasRemaining());
            // Where a key is on the keyboard is for tests of its own.
            if (kind == Events.KEY) text = keep(text, 2);
            // So is where something was pressed, and by which finger.
            if (kind == Events.PRESS) {
                n[1] = n[2] = n[3] = 0;
                text = new byte[0];
            }
            // So is what surrounds the app.
            if (kind == Events.FACTS) {
                facts(text);
                continue;
            }
            String name = "?";
            for (NodeView v : s.all()) if (v.id == id) name = String.valueOf(v.field != null ? v.field.getHint() : v.getContentDescription());
            out.append(KINDS[kind]).append(' ').append(id == 1 && kind < Events.ENV ? "page" : id == 0 ? "window" : name);
            int last = 3;
            while (last > 0 && n[last] == 0) last--;
            for (int i = 0; i <= last; i++) out.append(' ').append(number(n[i]));
            if (mods != 0) out.append(" mods=").append(mods);
            if (code != 0) out.append(" code=").append(code);
            if (text.length > 0) out.append(" \"").append(new String(text, StandardCharsets.UTF_8).replace('\u001f', '|')).append('"');
            out.append('\n');
        }
        heard.clear();
        return out.toString();
    }
}
