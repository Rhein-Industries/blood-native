// Ported from nsh crates/nsh-platform-android/java/com/longbridge/nsh/{FilesProvider,FileRoots}.java (Apache-2.0,
// Copyright 2026 Longbridge), changed.
package blood.host;

import android.content.ContentProvider;
import android.content.ContentValues;
import android.content.Context;
import android.database.Cursor;
import android.database.MatrixCursor;
import android.net.Uri;
import android.os.ParcelFileDescriptor;
import android.provider.OpenableColumns;
import android.webkit.MimeTypeMap;
import java.io.File;
import java.io.FileNotFoundException;
import java.io.IOException;
import java.util.Locale;

/**
 * Hands files of the app to other apps, one at a time and only to whom the app gives their address: to share them, to
 * open them elsewhere, on the clipboard. It gives out what lies in the app's own folders and nothing else. Other apps only
 * read, but for the files that they were asked to write, such as a photo from the camera.
 *
 * <p>The manifest of this library declares it, under the name of the app's package with {@code .blood.files} behind it.
 */
public final class FilesProvider extends ContentProvider {
    private static final String TYPE = "type";

    /** Where other apps may write. */
    static File outputs(Context context) {
        return new File(context.getCacheDir(), "blood-outputs");
    }

    static String authority(Context context) {
        return context.getPackageName() + ".blood.files";
    }

    /** The address of a file for other apps, or null if it is none of the app's own. */
    public static Uri uriOf(Context context, File file) {
        return uriOf(context, file, null);
    }

    /** @param type the MIME type of what is in it, or null to go by the name */
    static Uri uriOf(Context context, File file, String type) {
        File own = own(context, file);
        if (own == null) return null;
        Uri.Builder uri = new Uri.Builder().scheme("content").authority(authority(context)).appendPath(own.getPath());
        if (type != null) uri.appendQueryParameter(TYPE, type);
        return uri.build();
    }

    /** The MIME type that goes with the end of a name. */
    static String typeOf(String name) {
        int dot = name.lastIndexOf('.');
        String type = dot < 0 ? null : MimeTypeMap.getSingleton().getMimeTypeFromExtension(name.substring(dot + 1).toLowerCase(Locale.ROOT));
        return type != null ? type : "application/octet-stream";
    }

    /** The file with every link in its path followed, if that leads into one of the app's folders, or null. */
    static File own(Context context, File file) {
        File[] roots = {context.getFilesDir(), context.getCacheDir(), context.getNoBackupFilesDir(), context.getExternalFilesDir(null), context.getExternalCacheDir()};
        try {
            File at = file.getCanonicalFile();
            for (File root : roots) if (root != null && at.getPath().startsWith(root.getCanonicalPath() + File.separator)) return at;
        } catch (IOException e) {
            // Nothing that can be read.
        }
        return null;
    }

    private File fileOf(Uri uri) {
        String path = uri.getLastPathSegment();
        return path == null ? null : own(getContext(), new File(path));
    }

    @Override public boolean onCreate() {
        return true;
    }

    @Override public Cursor query(Uri uri, String[] columns, String where, String[] with, String order) {
        File file = fileOf(uri);
        if (file == null) throw new SecurityException("this is no file of the app: " + uri);
        if (columns == null) columns = new String[] {OpenableColumns.DISPLAY_NAME, OpenableColumns.SIZE};
        Object[] row = new Object[columns.length];
        for (int i = 0; i < row.length; i++) {
            if (OpenableColumns.DISPLAY_NAME.equals(columns[i])) row[i] = file.getName();
            else if (OpenableColumns.SIZE.equals(columns[i])) row[i] = file.length();
        }
        MatrixCursor all = new MatrixCursor(columns, 1);
        all.addRow(row);
        return all;
    }

    @Override public String getType(Uri uri) {
        String own = uri.getQueryParameter(TYPE);
        File file = fileOf(uri);
        return own != null ? own : file != null ? typeOf(file.getName()) : null;
    }

    @Override public ParcelFileDescriptor openFile(Uri uri, String mode) throws FileNotFoundException {
        File file = fileOf(uri);
        if (file == null || !file.isFile()) throw new FileNotFoundException("there is no such file: " + uri);
        if (!mode.equals("r")) {
            File outputs = own(getContext(), outputs(getContext()));
            if (outputs == null || !outputs.equals(file.getParentFile().getParentFile())) throw new FileNotFoundException("this file is only for reading: " + uri);
        }
        return ParcelFileDescriptor.open(file, ParcelFileDescriptor.parseMode(mode));
    }

    @Override public Uri insert(Uri uri, ContentValues values) {
        throw new UnsupportedOperationException();
    }

    @Override public int delete(Uri uri, String where, String[] with) {
        throw new UnsupportedOperationException();
    }

    @Override public int update(Uri uri, ContentValues values, String where, String[] with) {
        throw new UnsupportedOperationException();
    }
}
