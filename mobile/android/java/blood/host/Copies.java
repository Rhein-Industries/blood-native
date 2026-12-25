// Ported from nsh crates/nsh-platform-android/java/com/longbridge/nsh/{Picker,PickedPaths,ShareReceiver}.java (Apache-2.0,
// Copyright 2026 Longbridge), changed.
package blood.host;

import android.content.ContentResolver;
import android.content.Context;
import android.database.Cursor;
import android.net.Uri;
import android.provider.DocumentsContract;
import android.provider.DocumentsContract.Document;
import android.webkit.MimeTypeMap;
import java.io.File;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.nio.file.Files;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;

/**
 * Copies of what other apps hand over. Android gives the address of something that only it can open, and the app wants
 * a file with a path. They lie in the app's cache for a week, unless Android needs the room before.
 */
final class Copies {
    private Copies() {}

    private static final long WEEK = 7L * 24 * 60 * 60 * 1000;
    /** What a copy has to leave free on the device, in bytes. */
    private static final long SPARE = 64L << 20;
    /** The longest name, in bytes: every file system takes 255. */
    private static final int LONGEST = 200;

    private static File root(Context context) {
        return new File(context.getCacheDir(), "blood-copies");
    }

    /** A new empty folder. */
    static File folder(Context context) throws IOException {
        return folder(root(context));
    }

    static File folder(File in) throws IOException {
        Files.createDirectories(in.toPath());
        return Files.createTempDirectory(in.toPath(), "").toFile();
    }

    /** Removes what is older than a week. */
    static void tidy(Context context) {
        long before = System.currentTimeMillis() - WEEK;
        for (File in : new File[] {root(context), new File(context.getCacheDir(), "dropped"), FilesProvider.outputs(context)}) {
            File[] all = in.listFiles();
            if (all != null) for (File f : all) if (f.lastModified() < before) delete(f);
        }
    }

    static void delete(File f) {
        // A link is removed and not followed.
        File[] all = Files.isSymbolicLink(f.toPath()) ? null : f.listFiles();
        if (all != null) for (File child : all) delete(child);
        f.delete();
    }

    /** Copies each into a folder of its own, so that two may have the same name, or none if one fails. */
    static List<String> of(Context context, List<Uri> all, long most) throws IOException {
        File folder = folder(context);
        List<String> paths = new ArrayList<>();
        try {
            for (Uri uri : all) paths.add(one(context, uri, folder(folder), most).getPath());
            return paths;
        } catch (IOException | RuntimeException e) {
            delete(folder);
            throw e;
        }
    }

    /** Copies what an address stands for into a folder, under its own name. */
    static File one(Context context, Uri uri, File folder, long most) throws IOException {
        File to = free(folder, name(context, uri));
        ContentResolver from = context.getContentResolver();
        try (InputStream in = from.openInputStream(uri)) {
            if (in == null) throw new IOException("nothing can be read from " + uri);
            write(in, to, most);
        } catch (SecurityException e) {
            throw new IOException("the app may not read " + uri, e);
        }
        return to;
    }

    /** The first of {@code name}, {@code 2 name} and so on that is not taken: some places hold two of one name. */
    private static File free(File folder, String name) {
        File f = new File(folder, name);
        for (int i = 2; f.exists(); i++) f = new File(folder, i + " " + name);
        return f;
    }

    /** Leaves nothing behind if it fails. */
    static void write(InputStream in, File to, long most) throws IOException {
        boolean whole = false;
        try (OutputStream out = Files.newOutputStream(to.toPath())) {
            byte[] part = new byte[1 << 16];
            long size = 0;
            for (int n; (n = in.read(part)) != -1; ) {
                size += n;
                if (size > most) throw new IOException(to.getName() + " has more than " + most + " bytes");
                if (size % (16 << 20) < n) room(to);
                out.write(part, 0, n);
            }
            whole = true;
        } finally {
            if (!whole) to.delete();
        }
    }

    private static void room(File at) throws IOException {
        File in = at.getParentFile();
        if (in != null && in.getUsableSpace() < SPARE) throw new IOException("the device has no room for " + at.getName());
    }

    /** Copies a folder that the user picked, with all that is in it. */
    static File tree(Context context, Uri tree) throws IOException {
        File folder = folder(context);
        try {
            return tree(context, DocumentsContract.buildDocumentUriUsingTree(tree, DocumentsContract.getTreeDocumentId(tree)), folder);
        } catch (IOException | RuntimeException e) {
            delete(folder);
            throw e;
        }
    }

    private static File tree(Context context, Uri at, File parent) throws IOException {
        ContentResolver from = context.getContentResolver();
        if (!Document.MIME_TYPE_DIR.equals(from.getType(at))) return one(context, at, parent, Long.MAX_VALUE);
        File here = free(parent, Dropped.name(context, at));
        Files.createDirectory(here.toPath());
        Uri in = DocumentsContract.buildChildDocumentsUriUsingTree(at, DocumentsContract.getDocumentId(at));
        try (Cursor c = from.query(in, new String[] {Document.COLUMN_DOCUMENT_ID}, null, null, null)) {
            if (c == null) throw new IOException("the folder cannot be read");
            while (c.moveToNext()) tree(context, DocumentsContract.buildDocumentUriUsingTree(at, c.getString(0)), here);
        }
        return here;
    }

    /** The name that the other app gives, safe to use in a folder, and with the ending of its type if it has none. */
    static String name(Context context, Uri uri) {
        String name = Dropped.name(context, uri), end = "";
        int dot = name.lastIndexOf('.');
        if (dot > 0 && name.length() - dot <= 16) {
            end = name.substring(dot);
            name = name.substring(0, dot);
        } else {
            String type;
            try {
                type = context.getContentResolver().getType(uri);
            } catch (RuntimeException e) {
                type = null;
            }
            String usual = type != null ? MimeTypeMap.getSingleton().getExtensionFromMimeType(type.toLowerCase(Locale.ROOT)) : null;
            if (usual != null) end = "." + usual;
        }
        while ((name + end).getBytes(java.nio.charset.StandardCharsets.UTF_8).length > LONGEST) name = name.substring(0, name.offsetByCodePoints(name.length(), -1));
        return name + end;
    }
}
