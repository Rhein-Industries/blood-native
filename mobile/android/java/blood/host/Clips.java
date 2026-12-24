// Ported from nsh crates/nsh-platform-android/java/com/longbridge/nsh/{ClipboardReads,SystemUi}.java (Apache-2.0,
// Copyright 2026 Longbridge), changed.
package blood.host;

import android.content.ClipData;
import android.content.ClipDescription;
import android.content.ClipboardManager;
import android.content.Context;
import android.graphics.BitmapFactory;
import android.net.Uri;
import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.IOException;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.ArrayList;
import java.util.List;

/**
 * The clipboard. It holds texts, and for everything else the addresses of files that the app which copied them hands
 * out: see {@link FilesProvider}. What is copied at one time belongs together.
 */
final class Clips {
    /** The most that is read of a picture or other data, in bytes: {@code appdata.CLIPBOARD_IMAGE_MAX}. */
    private static final int MOST = 48 << 20;

    private final Context context;
    private final AppView view;
    private final ClipboardManager board;

    Clips(AppView view) {
        this.view = view;
        context = view.getContext();
        board = context.getSystemService(ClipboardManager.class);
        if (board == null) throw Services.none("this device has no clipboard");
    }

    // ---- copying ----

    private void put(ClipData all) {
        try {
            board.setPrimaryClip(all);
        } catch (RuntimeException e) {
            // It goes to the system in one piece of about a megabyte at most.
            throw new Answer.Refused(Answer.BROKEN, "the clipboard did not take it, which may be too large: " + e.getMessage());
        }
    }

    void copy(String text, String html) {
        put(html != null ? ClipData.newHtmlText("", text, html) : ClipData.newPlainText("", text));
    }

    /** Keeps the bytes in a file, in the place of what was copied before. */
    private Uri keep(File folder, String name, byte[] bytes, String type) throws IOException {
        File f = new File(folder, name);
        Files.write(f.toPath(), bytes);
        return FilesProvider.uriOf(context, f, type);
    }

    private File folder() throws IOException {
        File all = new File(context.getCacheDir(), "blood-clipboard");
        Copies.delete(all);
        return Copies.folder(all);
    }

    void copyImage(byte[] bytes) throws IOException {
        BitmapFactory.Options found = new BitmapFactory.Options();
        found.inJustDecodeBounds = true;
        BitmapFactory.decodeByteArray(bytes, 0, bytes.length, found);
        if (found.outMimeType == null || found.outWidth <= 0) throw new Answer.Refused(Answer.INVALID, "this is no picture that Android can read");
        String type = found.outMimeType, end = type.substring(type.indexOf('/') + 1);
        put(new ClipData("", new String[] {type}, new ClipData.Item(keep(folder(), "picture." + (end.equals("jpeg") ? "jpg" : end), bytes, type))));
    }

    void copyFiles(List<String> paths) {
        if (paths.isEmpty()) throw new Answer.Refused(Answer.INVALID, "there are no files to copy");
        List<String> types = new ArrayList<>();
        ClipData all = null;
        List<ClipData.Item> items = new ArrayList<>();
        for (String path : paths) {
            items.add(new ClipData.Item(Services.uriOf(context, path)));
            String type = FilesProvider.typeOf(path);
            if (!types.contains(type)) types.add(type);
        }
        for (ClipData.Item i : items) if (all == null) all = new ClipData("", types.toArray(new String[0]), i); else all.addItem(i);
        put(all);
    }

    void copyData(Wire in) throws IOException {
        String text = null, html = null;
        File folder = folder();
        List<String> types = new ArrayList<>();
        List<Uri> uris = new ArrayList<>();
        for (int n = in.u32(); n > 0; n--) {
            String type = in.str();
            byte[] bytes = in.bytes();
            types.add(type);
            if (type.equalsIgnoreCase(ClipDescription.MIMETYPE_TEXT_PLAIN)) text = new String(bytes, StandardCharsets.UTF_8);
            else if (type.equalsIgnoreCase(ClipDescription.MIMETYPE_TEXT_HTML)) html = new String(bytes, StandardCharsets.UTF_8);
            else uris.add(keep(folder, "data" + uris.size(), bytes, type));
        }
        if (types.isEmpty()) throw new Answer.Refused(Answer.INVALID, "there is no data to copy");
        // Whoever knows only HTML gets that, and whoever takes a text gets one.
        if (html != null && text == null) text = android.text.Html.fromHtml(html, 0).toString();
        Uri first = uris.isEmpty() ? null : uris.remove(0);
        ClipData all = new ClipData("", types.toArray(new String[0]), text != null ? new ClipData.Item(text, html, null, first) : new ClipData.Item(first));
        for (Uri u : uris) all.addItem(new ClipData.Item(u));
        put(all);
    }

    // ---- pasting ----

    /** Whether something of this kind is there, without looking at it, which the user would be told of. */
    boolean has(String type) {
        ClipDescription d = board.hasPrimaryClip() ? board.getPrimaryClipDescription() : null;
        return d != null && d.hasMimeType(type);
    }

    /** What is there now. Android gives it to nobody but the app in front, and since Android 12 tells the user of it. */
    Read read() {
        if (Newer.has(29) && !view.hasWindowFocus()) throw new Answer.Refused(Answer.DENIED, "Android lets only the app in front see the clipboard");
        return new Read(context, board.getPrimaryClip());
    }

    static final class Read {
        private final Context context;
        private final ClipData all;

        Read(Context context, ClipData all) {
            this.context = context.getApplicationContext();
            this.all = all;
        }

        private List<ClipData.Item> items() {
            List<ClipData.Item> out = new ArrayList<>();
            for (int i = 0; all != null && i < all.getItemCount(); i++) out.add(all.getItemAt(i));
            return out;
        }

        private List<Uri> uris() {
            List<Uri> out = new ArrayList<>();
            for (ClipData.Item i : items()) if (i.getUri() != null) out.add(i.getUri());
            return out;
        }

        private String type(Uri uri) {
            try {
                String type = context.getContentResolver().getType(uri);
                return type != null ? type : "";
            } catch (RuntimeException e) {
                return "";
            }
        }

        /** The first text, with what it looks like. A file is none, not even one with a text in it. */
        byte[] text(String tag) {
            for (ClipData.Item i : items()) {
                CharSequence text = i.getText();
                if (text == null && i.getHtmlText() == null) continue;
                String html = i.getHtmlText() != null ? i.getHtmlText() : text instanceof android.text.Spanned && ((android.text.Spanned) text).getSpans(0, text.length(), Object.class).length > 0
                        ? android.text.Html.toHtml((android.text.Spanned) text, 0) : null;
                return new Answer(Answer.TEXT, tag).flag(true).text(text != null ? text : android.text.Html.fromHtml(html, 0)).maybe(html).bytes();
            }
            return new Answer(Answer.TEXT, tag).flag(false).bytes();
        }

        private byte[] bytes(Uri uri) throws IOException {
            try (InputStream in = context.getContentResolver().openInputStream(uri)) {
                if (in == null) throw new IOException("nothing can be read from " + uri);
                ByteArrayOutputStream out = new ByteArrayOutputStream();
                byte[] part = new byte[1 << 16];
                for (int n; (n = in.read(part)) != -1; ) {
                    if (out.size() + n > MOST) throw new Answer.Refused(Answer.BROKEN, "what is on the clipboard has more than " + MOST + " bytes");
                    out.write(part, 0, n);
                }
                return out.toByteArray();
            } catch (SecurityException e) {
                throw new Answer.Refused(Answer.DENIED, "the app that copied it does not hand it out");
            }
        }

        byte[] image(String tag) throws IOException {
            for (Uri uri : uris()) {
                if (!type(uri).startsWith("image/")) continue;
                byte[] bytes = bytes(uri);
                String kind = kind(bytes);
                if (kind == null) bytes = png(bytes);
                if (bytes != null) return new Answer(Answer.IMAGE, tag).flag(true).bytes(bytes).bytes();
            }
            return new Answer(Answer.IMAGE, tag).flag(false).bytes();
        }

        /** The formats that an app reads itself. */
        private static String kind(byte[] b) {
            BitmapFactory.Options found = new BitmapFactory.Options();
            found.inJustDecodeBounds = true;
            BitmapFactory.decodeByteArray(b, 0, b.length, found);
            String t = found.outMimeType;
            return t != null && (t.equals("image/png") || t.equals("image/jpeg") || t.equals("image/gif") || t.equals("image/webp")) ? t : null;
        }

        private static byte[] png(byte[] b) {
            android.graphics.Bitmap picture = BitmapFactory.decodeByteArray(b, 0, b.length);
            if (picture == null) return null;
            ByteArrayOutputStream out = new ByteArrayOutputStream();
            picture.compress(android.graphics.Bitmap.CompressFormat.PNG, 100, out);
            picture.recycle();
            return out.toByteArray();
        }

        byte[] files(String tag) throws IOException {
            List<Uri> uris = uris();
            uris.removeIf(u -> !"content".equals(u.getScheme()));
            List<String> paths = uris.isEmpty() ? new ArrayList<>() : Copies.of(context, uris, Long.MAX_VALUE);
            return new Answer(Answer.FILES, tag).texts(paths).bytes();
        }

        byte[] data(String tag, String type) throws IOException {
            Answer out = new Answer(Answer.DATA, tag).text(type);
            for (ClipData.Item i : items()) {
                if (type.equalsIgnoreCase(ClipDescription.MIMETYPE_TEXT_HTML) && i.getHtmlText() != null) return out.flag(true).text(i.getHtmlText()).bytes();
                if (type.equalsIgnoreCase(ClipDescription.MIMETYPE_TEXT_PLAIN) && i.getText() != null) return out.flag(true).text(i.getText()).bytes();
            }
            for (Uri uri : uris()) if (type.equalsIgnoreCase(type(uri))) return out.flag(true).bytes(bytes(uri)).bytes();
            return out.flag(false).bytes();
        }
    }
}
