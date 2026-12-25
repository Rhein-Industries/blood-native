package blood.host;

import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.charset.StandardCharsets;

/**
 * Reads the wire format, which {@code native/wire.blood} writes: little endian numbers, texts as
 * UTF-8 with their length in front, and colors as {@code 0xRRGGBBAA}. The numbers here are those of
 * {@code desktop/host/bn_wire.h}.
 *
 * <p>Reading past the end throws {@link java.nio.BufferUnderflowException}.
 */
final class Wire {
    static final int VERSION = 4;

    /** Operations of an update. */
    static final int END = 0, CREATE = 1, REMOVE = 2, MOVE = 3, FRAME = 4, LOOK = 5, CONTENT = 6, WANTS = 7, ACCESS = 8, EXTENT = 9, FINGERS = 10,
            FOCUS = 20, BLUR = 21, REVEAL = 22, SCROLL_TO = 23, SELECT = 24, TITLE = 25, COPY = 26, OPEN_URL = 27, RESIZE = 28,
            MINIMIZE = 29, MAXIMIZE = 30, FULLSCREEN = 31, PASTE = 32, TYPE_AT = 33,
            SHOW = 34, ANSWER = 35, BACK = 36, APPEARANCE = 37, ANNOUNCE = 38, READER_FOCUS = 39, HAPTIC = 40, STATUS_BAR = 41, ORIENTATIONS = 42,
            APP_SETTINGS = 43, FINGER = 47, INSERT = 49, END_COMPOSING = 50, EDIT = 51, TAKE_KEYS = 52, PASS_KEY = 55;

    /** Kinds of nodes. */
    static final int VIEW = 0, TEXT = 1, IMAGE = 2, SCROLL = 3, INPUT = 4, CANVAS = 5, CONTROL = 6;

    /** What a node wants to hear of, and how it behaves. */
    static final int WANTS_PRESS = 1, WANTS_HOVER = 2, WANTS_ACTIVE = 4, WANTS_FOCUS = 8, WANTS_KEYS = 16, WANTS_POINTER = 32,
            WANTS_WHEEL = 64, WANTS_CONTEXT = 128, WANTS_DROP = 256, WANTS_SCROLL = 512, FOCUSABLE = 1024, TAB_STOP = 2048,
            DISABLED = 4096;

    /**
     * More of the same. With {@code MODAL} nothing else can be used while an overlay is open,
     * {@code PASSIVE} ones are notices that a press or Escape does not close, {@code PRESS_THROUGH}
     * lets the press that closes one do something else besides, and with {@code NO_POINTER} the
     * pointer goes through a node. {@code WANTS_SELECT} asks for what is selected in a field,
     * {@code WANTS_LOAD} for what came of its picture, and {@code WANTS_TEXT} for what is typed.
     */
    static final int MODAL = 0x4000, PASSIVE = 0x10000, PRESS_THROUGH = 0x20000, NO_POINTER = 0x40000, WANTS_SELECT = 0x80000,
            WANTS_LOAD = 0x100000, WANTS_TEXT = 0x200000;

    /** Ways that a finger goes, and what of a node can be pointed at. */
    static final int LEFT = 1, RIGHT = 2, UP = 4, DOWN = 8, FINDS_INSIDE = 1, FINDS_ITSELF = 2, FINDS_ALL = 3;

    /** Held modifier keys. */
    static final int SHIFT = 1, CTRL = 2, ALT = 4, SUPER = 8;

    /** The window's own node. */
    static final long ROOT = 1;

    /** No screen holds more points than this, and multiplied by any density it is still a whole number of pixels. */
    private static final float MOST = 1e7f;

    private final ByteBuffer in;

    Wire(byte[] bytes) {
        this(ByteBuffer.wrap(bytes));
    }

    private Wire(ByteBuffer in) {
        this.in = in.order(ByteOrder.LITTLE_ENDIAN);
    }

    /**
     * What the next so many bytes say, which starts with their number. They can be read without copying
     * them, and what is left of them does not matter for what follows.
     */
    Wire part() {
        int n = u32();
        ByteBuffer own = in.slice();
        skip(n);
        // Android 9 only has this method in the class above.
        ((java.nio.Buffer) own).limit(n);
        return new Wire(own);
    }

    /** Whether there is anything left. */
    boolean more() { return in.hasRemaining(); }

    int u8() { return in.get() & 0xff; }
    boolean flag() { return in.get() != 0; }
    int u16() { return in.getShort() & 0xffff; }
    int u32() { return in.getInt(); }
    long u64() { return in.getLong(); }

    /** What is not a number counts as 0, and what no screen can hold is cut down. */
    float f32() {
        float v = in.getFloat();
        return v != v ? 0 : Math.min(Math.max(v, -MOST), MOST);
    }

    double f64() {
        double v = in.getDouble();
        return Double.isNaN(v) || Double.isInfinite(v) ? 0 : v;
    }

    void skip(int n) {
        if (n < 0 || n > in.remaining()) throw new java.nio.BufferUnderflowException();
        // Android 9 only has this method in the class above.
        ((java.nio.Buffer) in).position(in.position() + n);
    }

    byte[] bytes() {
        int n = u32();
        if (n < 0 || n > in.remaining()) throw new java.nio.BufferUnderflowException();
        byte[] out = new byte[n];
        in.get(out);
        return out;
    }

    String str() {
        return new String(bytes(), StandardCharsets.UTF_8);
    }

    /** A text that may be missing. */
    String maybe() {
        return flag() ? str() : null;
    }

    java.util.List<String> texts() {
        java.util.List<String> all = new java.util.ArrayList<>();
        for (int left = u32(); left > 0; left--) all.add(str());
        return all;
    }

    /** A color as Android has it, {@code 0xAARRGGBB}. */
    int color() {
        return Integer.rotateRight(u32(), 8);
    }

    /** A number of any size: an open end of a range is infinite. */
    double any() {
        double v = in.getDouble();
        return Double.isNaN(v) ? 0 : v;
    }

    float[] floats(int n) {
        float[] out = new float[n];
        for (int i = 0; i < n; i++) out[i] = f32();
        return out;
    }

    /** Colors along a gradient: how many, then each with its place. */
    Stops stops() {
        int n = u16();
        if (n * 8 > in.remaining()) throw new java.nio.BufferUnderflowException();
        Stops s = new Stops(n);
        for (int i = 0; i < n; i++) {
            s.colors[i] = color();
            s.at[i] = f32();
        }
        return s;
    }

    /** At least two colors in order along a line from 0 to 1, as Android's shaders want them. */
    static final class Stops {
        int[] colors;
        float[] at;

        Stops(int n) {
            colors = new int[n];
            at = new float[n];
        }

        /** Places in order and within the line; a single color stands for a line of one color. */
        Stops tidy() {
            int n = colors.length;
            Stops s = new Stops(Math.max(n, 2));
            if (n == 0) {
                s.at[1] = 1;
                return s;
            }
            float last = 0;
            for (int i = 0; i < s.colors.length; i++) {
                int from = Math.min(i, n - 1);
                last = Math.min(Math.max(at[from], last), 1);
                s.colors[i] = colors[from];
                s.at[i] = last;
            }
            return s;
        }
    }
}
