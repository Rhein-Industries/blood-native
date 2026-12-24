package blood.host;

import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.charset.StandardCharsets;
import java.util.ArrayDeque;

/**
 * What happened and has not reached the app yet, in order. Each event is the bytes that
 * {@code native/signal.blood} reads: kind, node, time, four numbers, modifiers, a code and a text.
 */
final class Events {
    static final int PRESS = 1, CONTEXT = 2, HOVER = 3, ACTIVE = 4, FOCUS = 5, KEY = 6, POINTER = 7, WHEEL = 8, TEXT = 9,
            SUBMIT = 11, NUMBER = 12, TOGGLE = 13, SCROLL = 14, DRAG_OVER = 15, DROP_FILES = 16, DROP_TEXT = 17, DISMISS = 18,
            ENV = 19, FRAME = 20, CLOSE = 21;
    /** {@code android.RENEW}: an {@link #ENV} that also tells what the app has to do anew. */
    static final int RENEW = 200, NEW_SIZES = 1, NEW_VIEWS = 2;

    /** Phases of a {@link #POINTER} event. */
    static final int DOWN = 0, MOVE = 1, UP = 2, CANCEL = 3, OVER = 4;

    /** Bits of an {@link #ENV} event. */
    static final int DARK = 1, REDUCED_MOTION = 2, HIGH_CONTRAST = 4, RTL = 8, IN_FRONT = 16;

    /** Stands between the parts of a text, as no key and no path has it. */
    static final String BETWEEN = "\u001f";

    private static final int HEAD = 61;

    private static final class Event {
        final int kind, code;
        final long id;
        final byte[] bytes;

        Event(int kind, long id, int code, byte[] bytes) {
            this.kind = kind;
            this.id = id;
            this.code = code;
            this.bytes = bytes;
        }

        /** Whether only the latest of such events in a row matters. */
        boolean replaces(Event last) {
            if (last == null || kind != last.kind || id != last.id) return false;
            switch (kind) {
                case POINTER: return code == last.code && ((code & 0xff) == MOVE || (code & 0xff) == OVER);
                case SCROLL: case ENV: case FRAME: case TEXT: case NUMBER: return true;
                default: return false;
            }
        }
    }

    private final ArrayDeque<Event> queue = new ArrayDeque<>();

    void push(int kind, long id, double now, double a, double b, double c, int mods, int code, String text) {
        byte[] t = text.getBytes(StandardCharsets.UTF_8);
        ByteBuffer out = ByteBuffer.allocate(HEAD + t.length).order(ByteOrder.LITTLE_ENDIAN);
        out.put((byte) kind).putLong(id).putDouble(now).putDouble(a).putDouble(b).putDouble(c).putDouble(0);
        out.putInt(mods).putInt(code).putInt(t.length).put(t);
        Event e = new Event(kind, id, code, out.array());
        if (e.replaces(queue.peekLast())) queue.removeLast();
        queue.addLast(e);
    }

    /** The next event's bytes, or null. */
    byte[] next() {
        Event e = queue.pollFirst();
        return e != null ? e.bytes : null;
    }

    boolean isEmpty() {
        return queue.isEmpty();
    }

    void clear() {
        queue.clear();
    }
}
