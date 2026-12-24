package blood.host;

import java.io.ByteArrayOutputStream;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.charset.StandardCharsets;

/** Writes updates as the core does, for what the core would never send. */
final class Script {
    private final ByteArrayOutputStream out = new ByteArrayOutputStream();

    Script() {
        u32(Wire.VERSION);
    }

    /** Without the version in front, for the content of a node. */
    private static Script open() {
        Script s = new Script();
        s.out.reset();
        return s;
    }

    /** Where the bytes of the operation at work start, or 0. */
    private int from;

    /** Begins an operation. Its length is filled in when the next one begins. */
    Script op(int code) {
        done();
        u8(code).u32(0);
        from = out.size();
        return this;
    }

    private void done() {
        if (from == 0) return;
        byte[] all = out.toByteArray();
        ByteBuffer.wrap(all).order(ByteOrder.LITTLE_ENDIAN).putInt(from - 4, all.length - from);
        out.reset();
        from = 0;
        raw(all);
    }

    Script u8(int v) { out.write(v); return this; }
    Script u32(int v) { return raw(ByteBuffer.allocate(4).order(ByteOrder.LITTLE_ENDIAN).putInt(v).array()); }
    Script u64(long v) { return raw(ByteBuffer.allocate(8).order(ByteOrder.LITTLE_ENDIAN).putLong(v).array()); }
    Script f32(float v) { return u32(Float.floatToRawIntBits(v)); }
    Script f64(double v) { return u64(Double.doubleToRawLongBits(v)); }
    Script str(String s) { return bytes(s.getBytes(StandardCharsets.UTF_8)); }
    Script bytes(byte[] b) { return u32(b.length).raw(b); }

    Script raw(byte[] b) {
        out.write(b, 0, b.length);
        return this;
    }

    Script create(long id, long parent, long after, int kind, int layer) {
        return op(Wire.CREATE).u64(id).u64(parent).u64(after).u8(kind).u32(layer).u8(0);
    }

    Script frame(long id, float x, float y, float w, float h) {
        return op(Wire.FRAME).u64(id).f32(x).f32(y).f32(w).f32(h).f32(0).f32(0).f32(0).f32(0);
    }

    /** The state of a node for a screen reader. The first three are 0 for neither, 1 for no, 2 for yes, 3 for partly. */
    Script access(long id, int role, int checked, int selected, int expanded, String label, String value) {
        return op(Wire.ACCESS).u64(id).u8(role).u32(0).u8(checked).u8(selected).u8(expanded).u8(0).str(label).str("").str(value);
    }

    Script wants(long id, int wants) { return op(Wire.WANTS).u64(id).u32(wants); }
    Script content(long id, Script content) { return op(Wire.CONTENT).u64(id).bytes(content.part()); }

    /** The bytes so far. */
    byte[] part() {
        done();
        return out.toByteArray();
    }

    /** The whole update. */
    byte[] end() {
        return op(Wire.END).out.toByteArray();
    }

    private Script style(float size) {
        return u32(0).f32(size).u8(0).u8(0).u8(0).f32(0).f32(0).u8(0).u8(0).u32(0).str("");
    }

    static Script text(String text, float size, boolean selectable) {
        return text(text, size, selectable, 0, 0, true);
    }

    static Script text(String text, float size, boolean selectable, int align, int lines, boolean wrap) {
        return open().u8(align).u32(lines).u8(selectable ? 1 : 0).u8(wrap ? 1 : 0).u32(1).str(text).str("").style(size);
    }

    static Script field(String text, String hint, boolean multiline) {
        return open().u8(0).u8(0).u8(multiline ? 1 : 0).u8(0).u32(0).u32(0).style(14).str(hint).str(text);
    }

    static Script control(int kind, double value, double lo, double hi, String label) {
        return open().u8(kind).f64(value).f64(lo).f64(hi).str(label);
    }

    static Script axes(boolean across, boolean down) { return open().u8(across ? 1 : 0).u8(down ? 1 : 0).u8(1); }
    static byte[] focus(long id) { return new Script().op(Wire.FOCUS).u64(id).end(); }
    static byte[] remove(long id) { return new Script().op(Wire.REMOVE).u64(id).end(); }
}
