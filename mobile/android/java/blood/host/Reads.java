package blood.host;

import android.content.Context;
import android.net.Uri;
import java.io.ByteArrayOutputStream;
import java.io.FileInputStream;
import java.io.FileNotFoundException;
import java.io.IOException;
import java.io.InputStream;
import java.nio.BufferUnderflowException;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.charset.StandardCharsets;

/**
 * Reads files for the app: those that it ships ({@code asset:}), those of other apps ({@code content:}) and those with a
 * path. How the app asks and what it hears is in {@code packages/appdata/file_read.blood}.
 */
final class Reads {
    private Reads() { }

    static final String FILES = "app.files";

    private static final byte READ = 0, NOT_FOUND = 1, DENIED = 2, TOO_LARGE = 3, FAILED = 4;

    private static final class TooLarge extends IOException {
        private static final long serialVersionUID = 1;
    }

    /** The answer to a question, or null for bytes that are none. This waits for the file. */
    static byte[] answer(Context context, byte[] ask) {
        byte[] name;
        long most;
        String address;
        try {
            ByteBuffer in = ByteBuffer.wrap(ask).order(ByteOrder.LITTLE_ENDIAN);
            int n = in.getInt();
            if (n < 0 || n > in.remaining()) return null;
            name = new byte[n];
            in.get(name);
            most = in.getLong();
            address = new String(ask, in.position(), in.remaining(), StandardCharsets.UTF_8);
        } catch (BufferUnderflowException e) {
            return null;
        }
        try (InputStream in = open(context, address)) {
            return answer(READ, name, all(in, most));
        } catch (TooLarge | OutOfMemoryError e) {
            return answer(TOO_LARGE, name, new byte[0]);
        } catch (FileNotFoundException e) {
            // A file that may not be read has the same exception, with the reason only in its text.
            boolean denied = e.getMessage() != null && e.getMessage().contains("EACCES");
            return answer(denied ? DENIED : NOT_FOUND, name, new byte[0]);
        } catch (SecurityException e) {
            return answer(DENIED, name, new byte[0]);
        } catch (IOException | RuntimeException e) {
            String why = e.getMessage() != null ? e.getMessage() : e.toString();
            return answer(FAILED, name, why.getBytes(StandardCharsets.UTF_8));
        }
    }

    private static InputStream open(Context context, String address) throws IOException {
        if (address.startsWith("asset:")) {
            String path = address.substring("asset:".length());
            while (path.startsWith("/")) path = path.substring(1);
            return context.getAssets().open(path);
        }
        if (address.startsWith("content:")) {
            InputStream in = context.getContentResolver().openInputStream(Uri.parse(address));
            if (in == null) throw new FileNotFoundException(address);
            return in;
        }
        return new FileInputStream(address.startsWith("file:") ? Uri.parse(address).getPath() : address);
    }

    private static byte[] all(InputStream in, long most) throws IOException {
        ByteArrayOutputStream out = new ByteArrayOutputStream();
        byte[] part = new byte[64 * 1024];
        for (int n; (n = in.read(part)) >= 0; ) {
            // Of a limit that Java cannot count to, the memory is the limit.
            if (most >= 0 && out.size() + (long) n > most) throw new TooLarge();
            out.write(part, 0, n);
        }
        return out.toByteArray();
    }

    private static byte[] answer(byte kind, byte[] name, byte[] rest) {
        return ByteBuffer.allocate(5 + name.length + rest.length).order(ByteOrder.LITTLE_ENDIAN).put(kind).putInt(name.length).put(name).put(rest).array();
    }
}
