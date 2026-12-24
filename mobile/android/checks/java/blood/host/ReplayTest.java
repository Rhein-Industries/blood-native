package blood.host;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertTrue;

import java.io.IOException;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Paths;
import org.junit.Test;
import org.junit.runner.RunWith;
import org.robolectric.RobolectricTestRunner;
import org.robolectric.annotation.Config;
import org.robolectric.annotation.GraphicsMode;

/**
 * Replays what the core sent to a host when {@code record.blood} ran, and holds the views against
 * the core's own frames after each step. This needs neither the Blood toolchain nor a library.
 */
@RunWith(RobolectricTestRunner.class)
@GraphicsMode(GraphicsMode.Mode.NATIVE)
@Config(sdk = {28, 36}, qualifiers = "w411dp-h823dp-xxhdpi")
public class ReplayTest {
    /** Answers each event with the next buffer of a recording. */
    private static final class Recording implements Program {
        private final ByteBuffer in;
        private byte[] frames = {};
        int steps;

        Recording(String name) throws IOException {
            in = ByteBuffer.wrap(Files.readAllBytes(Paths.get(System.getProperty("checks.data"), name + ".bin"))).order(ByteOrder.LITTLE_ENDIAN);
        }

        private byte[] part() {
            byte[] out = new byte[in.getInt()];
            in.get(out);
            return out;
        }

        boolean more() {
            return in.hasRemaining();
        }

        void next(Screen screen) {
            screen.apply(part());
            frames = part();
            steps++;
        }

        @Override public double step(Screen screen, byte[] event, double now) {
            if (event.length > 0 && (event[0] & 0xff) == Events.ENV && steps == 0) next(screen);
            return FOREVER;
        }

        @Override public byte[] save() {
            return ("step " + steps + "\n" + new String(frames, StandardCharsets.UTF_8)).getBytes(StandardCharsets.UTF_8);
        }

        @Override public void stop() {}
    }

    private static int replay(String name, int steps) throws IOException {
        Recording r = new Recording(name);
        Stage s = new Stage(r);
        int seen = TreeTest.compare(s);
        while (r.more()) {
            r.next(s.view);
            // Until what scrolls or eases stands still again.
            s.watch(1100);
            // The core heard of no scrolling when it was recorded.
            for (NodeView n : s.all()) n.scrollTo(0, 0);
            seen += TreeTest.compare(s);
        }
        assertEquals(steps, r.steps);
        Stage.show(s.picture(), "replay-" + name);
        s.close();
        return seen;
    }

    @Test public void trees() throws IOException {
        int seen = replay("trees", 41);
        assertTrue("only " + seen, seen > 400);
    }

    @Test public void form() throws IOException {
        replay("form", 7);
    }

    @Test public void looks() throws IOException {
        replay("looks", 3);
    }
}
