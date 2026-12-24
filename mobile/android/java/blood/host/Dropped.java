// Ported from nsh crates/nsh-platform-android/java/com/longbridge/nsh/FileDrops.java (Apache-2.0,
// Copyright 2026 Longbridge), changed.
package blood.host;

import android.content.Context;
import android.database.Cursor;
import android.net.Uri;
import android.provider.OpenableColumns;
import android.util.Log;
import java.io.File;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.nio.file.Files;
import java.util.List;

/** Copies files that were dropped on the app into its cache, from where Android may clear them. */
final class Dropped {
    private Dropped() {}

    /** The paths of the copies, with {@link Events#BETWEEN} between them. A file that cannot be read is left out. */
    static String copy(Context context, List<Uri> files) {
        StringBuilder out = new StringBuilder();
        for (Uri uri : files) {
            try {
                // A folder for each keeps the names as they are.
                File dir = Files.createTempDirectory(folder(context).toPath(), "drop").toFile();
                File to = new File(dir, name(context, uri));
                try (InputStream in = context.getContentResolver().openInputStream(uri); OutputStream o = Files.newOutputStream(to.toPath())) {
                    if (in == null) throw new IOException("nothing to read");
                    byte[] part = new byte[1 << 16];
                    for (int n; (n = in.read(part)) > 0; ) o.write(part, 0, n);
                }
                out.append(out.length() > 0 ? Events.BETWEEN : "").append(to.getPath());
            } catch (IOException | RuntimeException e) {
                Log.w("blood", "cannot read a dropped file", e);
            }
        }
        return out.toString();
    }

    private static File folder(Context context) throws IOException {
        File f = new File(context.getCacheDir(), "dropped");
        Files.createDirectories(f.toPath());
        return f;
    }

    /** The name that the other app gives, without anything that would lead to another folder. */
    static String name(Context context, Uri uri) {
        String name = null;
        try (Cursor c = context.getContentResolver().query(uri, new String[] {OpenableColumns.DISPLAY_NAME}, null, null, null)) {
            if (c != null && c.moveToFirst()) name = c.getString(0);
        } catch (RuntimeException e) {
            // It gives none.
        }
        if (name == null) name = uri.getLastPathSegment();
        name = name == null ? "" : name.replaceAll("[/\\\\\\x00-\\x1f]", "_");
        return name.isEmpty() || name.equals(".") || name.equals("..") ? "file" : name;
    }
}
