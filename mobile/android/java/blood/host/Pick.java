// Ported from nsh crates/nsh-platform-android/java/com/longbridge/nsh/Picker.java (Apache-2.0,
// Copyright 2026 Longbridge), changed.
package blood.host;

import android.app.Activity;
import android.content.ClipData;
import android.content.Context;
import android.content.Intent;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.ImageDecoder;
import android.media.ExifInterface;
import android.net.Uri;
import android.os.FileObserver;
import android.util.Log;
import android.webkit.MimeTypeMap;
import java.io.File;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.lang.ref.WeakReference;
import java.nio.file.Files;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Locale;
import java.util.Map;

/** Files, folders and pictures that the user picks in Android's own pages for that, which need no permission. */
final class Pick {
    private Pick() {}

    // ---- files ----

    /** What a dialog is to be like. */
    private static final class Dialog {
        final String name;
        final List<String> extensions = new ArrayList<>();

        Dialog(Wire in) {
            // Android has its own title and its own word on the button, and starts where the user was last.
            in.str();
            in.str();
            in.str();
            name = in.str();
            for (int n = in.u32(); n > 0; n--) {
                in.str();
                extensions.addAll(in.texts());
            }
        }

        /** The MIME types of all endings, or none if Android does not know one: then every file can be picked. */
        List<String> types() {
            List<String> all = new ArrayList<>();
            for (String e : extensions) {
                String type = MimeTypeMap.getSingleton().getMimeTypeFromExtension(e.toLowerCase(Locale.ROOT));
                if (type == null) return new ArrayList<>();
                if (!all.contains(type)) all.add(type);
            }
            return all;
        }
    }

    static Intent open(Wire in) {
        Dialog d = new Dialog(in);
        boolean folders = in.flag(), several = in.flag();
        if (folders) return new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE);
        List<String> types = d.types();
        Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType(types.size() == 1 ? types.get(0) : "*/*");
        if (types.size() > 1) i.putExtra(Intent.EXTRA_MIME_TYPES, types.toArray(new String[0]));
        return i.putExtra(Intent.EXTRA_ALLOW_MULTIPLE, several);
    }

    /** What the user picked, in their order. */
    private static List<Uri> picked(int result, Intent data) {
        List<Uri> all = new ArrayList<>();
        if (result != Activity.RESULT_OK || data == null) return all;
        ClipData several = data.getClipData();
        for (int i = 0; several != null && i < several.getItemCount(); i++) if (several.getItemAt(i).getUri() != null) all.add(several.getItemAt(i).getUri());
        if (all.isEmpty() && data.getData() != null) all.add(data.getData());
        return all;
    }

    static byte[] opened(Context context, String tag, Wire in, int result, Intent data) throws IOException {
        new Dialog(in);
        boolean folders = in.flag();
        List<Uri> all = picked(result, data);
        List<String> paths = new ArrayList<>();
        if (folders) for (Uri tree : all) paths.add(Copies.tree(context, tree).getPath());
        else if (!all.isEmpty()) paths = Copies.of(context, all, Long.MAX_VALUE);
        return new Answer(Answer.FILES, tag).texts(paths).bytes();
    }

    // ---- saving ----

    static Intent save(Wire in) {
        Dialog d = new Dialog(in);
        String name = d.name.isEmpty() ? "" : d.name;
        // Android adds the ending that belongs to the type if the name has another.
        String type = name.indexOf('.') > 0 ? FilesProvider.typeOf(name) : d.types().isEmpty() ? "application/octet-stream" : d.types().get(0);
        return new Intent(Intent.ACTION_CREATE_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType(type).putExtra(Intent.EXTRA_TITLE, name);
    }

    /** The files that go on to a place of the user's when the app writes them, until the process ends. */
    private static final Map<String, Saved> saved = new HashMap<>();

    /**
     * Only another app can write to what the user has picked. So the app gets a path of its own, and whenever it has
     * written a file there, that goes on to the place.
     */
    static byte[] saving(Services s, String tag, Wire in, int result, Intent data) throws IOException {
        List<Uri> to = picked(result, data);
        List<String> paths = new ArrayList<>();
        if (!to.isEmpty()) {
            File file = new File(Copies.folder(s.context()), Copies.name(s.context(), to.get(0)));
            Saved one = new Saved(s, tag, file, to.get(0));
            synchronized (saved) {
                saved.put(file.getPath(), one);
            }
            one.startWatching();
            paths.add(file.getPath());
        }
        return new Answer(Answer.FILES, tag).texts(paths).bytes();
    }

    static final class Saved extends FileObserver {
        private final WeakReference<Program> program;
        private final Context context;
        private final String tag;
        private final File file;
        private final Uri to;

        @SuppressWarnings("deprecation")
        Saved(Services s, String tag, File file, Uri to) {
            // Android 9 knows only paths here. What is written under another name first and then renamed counts, too.
            super(file.getParent(), CLOSE_WRITE | MOVED_TO);
            program = new WeakReference<>(s.view.program());
            context = s.context().getApplicationContext();
            this.tag = tag;
            this.file = file;
            this.to = to;
        }

        @Override public void onEvent(int event, String name) {
            if (file.getName().equals(name)) Services.worker.execute(this::send);
        }

        void send() {
            // "t" empties the place first, which not every place knows how to do.
            try (OutputStream out = open()) {
                Files.copy(file.toPath(), out);
            } catch (IOException | RuntimeException e) {
                Log.e("blood", "what the app has saved did not get to its place", e);
                Program p = program.get();
                if (p != null) Services.tell(p, Services.SYSTEM, Answer.failed(tag, Answer.BROKEN, "the file did not get to its place: " + e.getMessage()));
            }
        }

        private OutputStream open() throws IOException {
            OutputStream out;
            try {
                out = context.getContentResolver().openOutputStream(to, "wt");
            } catch (IllegalArgumentException | UnsupportedOperationException | IOException e) {
                out = context.getContentResolver().openOutputStream(to, "w");
            }
            if (out == null) throw new IOException("nothing takes it");
            return out;
        }
    }

    /** The one that waits for a path, for tests. */
    static Saved saved(String path) {
        synchronized (saved) {
            return saved.get(path);
        }
    }

    // ---- pictures ----

    static Intent pictures(int limit) {
        if (Newer.picksPictures()) return Newer.pictures(limit);
        return new Intent(Intent.ACTION_GET_CONTENT).addCategory(Intent.CATEGORY_OPENABLE).setType("image/*").putExtra(Intent.EXTRA_ALLOW_MULTIPLE, limit > 1);
    }

    static byte[] pictures(Context context, String tag, Wire in, int result, Intent data) throws IOException {
        int limit = in.u32(), largest = in.u32();
        double quality = in.flag() ? in.f64() : -1;
        boolean keeps = in.flag();
        List<Uri> all = picked(result, data);
        if (all.size() > limit) all = all.subList(0, limit);
        List<String> paths = all.isEmpty() ? new ArrayList<>() : Copies.of(context, all, Long.MAX_VALUE);
        Answer out = new Answer(Answer.PICTURES, tag).u32(paths.size());
        for (String path : paths) ready(new File(path), largest, quality, keeps, out);
        return out.bytes();
    }

    /** What an app can count on to be read elsewhere. */
    private static boolean isKnown(String type) {
        return type.equals("image/jpeg") || type.equals("image/png") || type.equals("image/gif") || type.equals("image/webp");
    }

    /** Whether the camera was held so that the picture has to be turned, or mirrored. */
    private static boolean isTurned(File f) throws IOException {
        try (InputStream in = Files.newInputStream(f.toPath())) {
            int way = new ExifInterface(in).getAttributeInt(ExifInterface.TAG_ORIENTATION, ExifInterface.ORIENTATION_NORMAL);
            return way != ExifInterface.ORIENTATION_NORMAL && way != ExifInterface.ORIENTATION_UNDEFINED;
        } catch (IOException e) {
            // Not a format that says so.
            return false;
        }
    }

    /** Makes a copy upright and of the size and the format that the app wants, and writes what it is now. */
    private static void ready(File f, int largest, double quality, boolean keeps, Answer out) throws IOException {
        BitmapFactory.Options found = new BitmapFactory.Options();
        found.inJustDecodeBounds = true;
        BitmapFactory.decodeFile(f.getPath(), found);
        String type = found.outMimeType != null ? found.outMimeType : "";
        if (found.outWidth <= 0 || found.outHeight <= 0) throw new Answer.Refused(Answer.INVALID, "`" + f.getName() + "` is no picture that Android can read");
        boolean turned = isTurned(f), large = largest > 0 && Math.max(found.outWidth, found.outHeight) > largest;
        File now = f;
        int width = found.outWidth, height = found.outHeight;
        if (turned || large || !isKnown(type) && !keeps || type.equals("image/jpeg") && quality >= 0) {
            Bitmap b = ImageDecoder.decodeBitmap(ImageDecoder.createSource(f), (decoder, info, source) -> {
                decoder.setAllocator(ImageDecoder.ALLOCATOR_SOFTWARE);
                if (!large) return;
                int w = info.getSize().getWidth(), h = info.getSize().getHeight();
                double share = (double) largest / Math.max(w, h);
                decoder.setTargetSize(Math.max(1, (int) Math.round(w * share)), Math.max(1, (int) Math.round(h * share)));
            });
            boolean png = type.equals("image/png") || type.equals("image/gif") || type.equals("image/webp") && b.hasAlpha();
            type = png ? "image/png" : "image/jpeg";
            int dot = f.getName().lastIndexOf('.');
            now = new File(f.getParentFile(), (dot > 0 ? f.getName().substring(0, dot) : f.getName()) + (png ? ".png" : ".jpg"));
            File made = new File(f.getParentFile(), "made");
            try (OutputStream to = Files.newOutputStream(made.toPath())) {
                if (!b.compress(png ? Bitmap.CompressFormat.PNG : Bitmap.CompressFormat.JPEG, (int) Math.round(100 * (quality >= 0 ? Math.min(quality, 1) : 0.9)), to)) throw new IOException("the picture cannot be written");
            }
            f.delete();
            Files.move(made.toPath(), now.toPath());
            width = b.getWidth();
            height = b.getHeight();
            b.recycle();
        }
        out.text(now.getPath()).text(now.getName()).text(type).u32(width).u32(height);
    }
}
