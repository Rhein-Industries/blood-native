package blood.host;

import java.io.ByteArrayOutputStream;
import java.nio.charset.StandardCharsets;
import java.util.List;

/**
 * Writes what the app hears of the system: a kind, a tag and what belongs to it, as {@code system/host/system_host.h}
 * describes it. {@link Wire} reads requests, which are written in the same way.
 */
final class Answer {
    /** Kinds of what the package {@code system} hears. */
    static final int DONE = 1, FAILED = 2, FILES = 3, CHOSEN = 4, TEXT = 5, IMAGE = 6, HAS = 7, NOTICE_PRESSED = 11, NOTICE_CLOSED = 12, LINK = 18,
            OPEN = 19, MAY_NOTIFY = 20, SHARE_ENDED = 23, SHARED = 24, PICTURES = 25, DATA = 26, PUSHED = 28;
    /** Why something failed. */
    static final int BROKEN = 0, UNAVAILABLE = 1, DENIED = 2, INVALID = 3, MISSING = 4;
    /** In place of the number of a button. */
    static final int NO_BUTTON = -1;

    private final ByteArrayOutputStream out = new ByteArrayOutputStream();

    Answer(int kind, String tag) {
        u8(kind).text(tag);
    }

    static byte[] done(String tag) {
        return new Answer(DONE, tag).bytes();
    }

    static byte[] failed(String tag, int reason, String why) {
        return new Answer(FAILED, tag).u8(reason).text(why).bytes();
    }

    Answer u8(int x) {
        out.write(x);
        return this;
    }

    Answer flag(boolean x) {
        return u8(x ? 1 : 0);
    }

    Answer u32(int x) {
        for (int i = 0; i < 32; i += 8) out.write(x >>> i);
        return this;
    }

    Answer u64(long x) {
        return u32((int) x).u32((int) (x >>> 32));
    }

    Answer f64(double x) {
        return u64(Double.doubleToRawLongBits(x));
    }

    Answer bytes(byte[] all) {
        u32(all.length);
        out.write(all, 0, all.length);
        return this;
    }

    Answer text(CharSequence s) {
        return bytes(s == null ? new byte[0] : s.toString().getBytes(StandardCharsets.UTF_8));
    }

    /** A text that may be missing, which is not the same as an empty one. */
    Answer maybe(CharSequence s) {
        flag(s != null);
        return s != null ? text(s) : this;
    }

    Answer texts(List<? extends CharSequence> all) {
        u32(all.size());
        for (CharSequence s : all) text(s);
        return this;
    }

    byte[] bytes() {
        return out.toByteArray();
    }

    /** A request that cannot be done, and why, for the answer to say so. */
    static final class Refused extends RuntimeException {
        final int reason;

        Refused(int reason, String why) {
            super(why);
            this.reason = reason;
        }
    }
}
