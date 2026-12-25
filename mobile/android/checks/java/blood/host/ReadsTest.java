package blood.host;

import static org.junit.Assert.assertArrayEquals;
import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertNull;
import static org.junit.Assert.assertTrue;
import static org.robolectric.Shadows.shadowOf;

import android.app.Application;
import android.net.Uri;
import java.io.ByteArrayInputStream;
import java.io.File;
import java.io.FileOutputStream;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.charset.StandardCharsets;
import org.junit.Test;
import org.junit.runner.RunWith;
import org.robolectric.RobolectricTestRunner;
import org.robolectric.RuntimeEnvironment;
import org.robolectric.annotation.Config;

/** Files that the app reads, as {@code packages/appdata/file_read.blood} asks for them. */
@RunWith(RobolectricTestRunner.class)
@Config(sdk = {28, 36})
public class ReadsTest {
    private final Application app = RuntimeEnvironment.getApplication();

    private static byte[] bytes(String text) {
        return text.getBytes(StandardCharsets.UTF_8);
    }

    private static byte[] ask(String name, long most, String address) {
        byte[] n = bytes(name), a = bytes(address);
        return ByteBuffer.allocate(12 + n.length + a.length).order(ByteOrder.LITTLE_ENDIAN).putInt(n.length).put(n).putLong(most).put(a).array();
    }

    private static byte[] answer(int kind, String name, String rest) {
        byte[] n = bytes(name), r = bytes(rest);
        return ByteBuffer.allocate(5 + n.length + r.length).order(ByteOrder.LITTLE_ENDIAN).put((byte) kind).putInt(n.length).put(n).put(r).array();
    }

    private byte[] read(long most, String address) {
        return Reads.answer(app, ask("né", most, address));
    }

    @Test public void readsAFileWithAPath() throws Exception {
        File file = new File(app.getFilesDir(), "a b.txt");
        try (FileOutputStream out = new FileOutputStream(file)) { out.write(bytes("hello é")); }
        assertArrayEquals(answer(0, "né", "hello é"), read(8, file.getPath()));
        assertArrayEquals(answer(3, "né", ""), read(7, file.getPath()));
        assertArrayEquals(answer(0, "né", "hello é"), read(100, Uri.fromFile(file).toString()));
        assertArrayEquals(answer(0, "né", "hello é"), read(-1, file.getPath()));
        assertArrayEquals(answer(1, "né", ""), read(100, file.getPath() + ".gone"));
    }

    @Test public void readsAFileOfAnotherApp() {
        Uri uri = Uri.parse("content://com.example.files/7");
        shadowOf(app.getContentResolver()).registerInputStream(uri, new ByteArrayInputStream(bytes("theirs")));
        assertArrayEquals(answer(0, "né", "theirs"), read(100, uri.toString()));
        byte[] gone = read(100, "content://com.example.nobody/1");
        assertTrue("" + gone[0], gone[0] != 0);
    }

    @Test public void saysThatAShippedFileIsMissing() {
        assertArrayEquals(answer(1, "né", ""), read(100, "asset:notes/missing.txt"));
    }

    @Test public void leavesWhatIsNoQuestion() {
        byte[] whole = ask("name", 9, "");
        for (int n = 0; n < whole.length; n++) assertNull(Reads.answer(app, java.util.Arrays.copyOf(whole, n)));
        assertEquals(1, Reads.answer(app, whole)[0]);
    }
}
