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
            SELECT = 10, SUBMIT = 11, NUMBER = 12, TOGGLE = 13, SCROLL = 14, DRAG_OVER = 15, DROP_FILES = 16, DROP_TEXT = 17, DISMISS = 18,
            ENV = 19, FRAME = 20, TYPED = 22, LINK = 23, LOCALE = 24, COMPOSE = 25, PASTE = 26, LOADED = 27, FACTS = 28, BACK = 29, ACTION = 31;
    /** Phases of a {@link #BACK} event: a button only commits. */
    static final int BACK_START = 0, BACK_MOVE = 1, BACK_CANCEL = 2, BACK_COMMIT = 3;
    /** A post from Java, which only {@code run.blood} knows: the code is the length of its name, which stands before its bytes. */
    static final int POST = 200;
    /** The message of a trap, in the same way: {@link NativeProgram#recover}. */
    static final int FAILED = 201;
    /** In place of the node of an {@link #ENV} or a {@link #LOCALE}: the app has to fill an empty view, as {@code run.blood} says. */
    static final int NEW_VIEWS = 1;

    /** Phases of a {@link #POINTER} event. */
    static final int DOWN = 0, MOVE = 1, UP = 2, CANCEL = 3, OVER = 4;

    /** Bits of an {@link #ENV} event, and the system that its code names. */
    static final int DARK = 1, REDUCED_MOTION = 2, HIGH_CONTRAST = 4, RTL = 8, IN_FRONT = 16, TOUCH = 32, FULL_SCREEN = 512, ANDROID = 4;

    /** Stands between the parts of a text, as no key and no path has it. */
    static final String BETWEEN = "\u001f";

    private static final int HEAD = 61;

    static final class Event {
        final int kind, code;
        final long id;
        /** The number of a finger. */
        final double finger;
        final byte[] bytes;

        Event(int kind, long id, int code, double finger, byte[] bytes) {
            this.finger = finger;
            this.kind = kind;
            this.id = id;
            this.code = code;
            this.bytes = bytes;
        }

        /** Whether only the latest of such events in a row matters. */
        boolean replaces(Event last) {
            if (last == null || kind != last.kind || id != last.id) return false;
            switch (kind) {
                case POINTER: return code == last.code && finger == last.finger && ((code & 0xff) == MOVE || (code & 0xff) == OVER);
                case SCROLL: case ENV: case FRAME: case TEXT: case NUMBER: case SELECT: case COMPOSE: return true;
                default: return false;
            }
        }
    }

    private final ArrayDeque<Event> queue = new ArrayDeque<>();

    void push(int kind, long id, double now, double a, double b, double c, double d, int mods, int code, String text) {
        push(kind, id, now, a, b, c, d, mods, code, text.getBytes(StandardCharsets.UTF_8));
    }

    void push(int kind, long id, double now, double a, double b, double c, double d, int mods, int code, byte[] t) {
        ByteBuffer out = ByteBuffer.allocate(HEAD + t.length).order(ByteOrder.LITTLE_ENDIAN);
        out.put((byte) kind).putLong(id).putDouble(now).putDouble(a).putDouble(b).putDouble(c).putDouble(d);
        out.putInt(mods).putInt(code).putInt(t.length).put(t);
        Event e = new Event(kind, id, code, d, out.array());
        if (e.replaces(queue.peekLast())) queue.removeLast();
        queue.addLast(e);
    }

    /** The next event's bytes, or null. */
    byte[] next() {
        Event e = queue.pollFirst();
        return e != null ? e.bytes : null;
    }

    /** Whether such an event of the node has not reached the app yet. */
    boolean waits(int kind, long id) {
        for (Event e : queue) if (e.kind == kind && e.id == id) return true;
        return false;
    }

    /** Drops what a node had to tell. Another one may get its number. */
    void forget(long id) {
        queue.removeIf(e -> e.id == id && e.kind != ENV && e.kind != LOCALE && e.kind != FACTS && e.kind != BACK && e.kind != POST);
    }

    void clear() {
        queue.clear();
    }

    /** Takes all that waits out of here. */
    java.util.List<Event> take() {
        java.util.List<Event> all = new java.util.ArrayList<>(queue);
        queue.clear();
        return all;
    }

    void add(java.util.List<Event> later) {
        queue.addAll(later);
    }
}
