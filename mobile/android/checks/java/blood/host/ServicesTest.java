package blood.host;

import static org.junit.Assert.assertArrayEquals;
import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertNotNull;
import static org.junit.Assert.assertNull;
import static org.junit.Assert.assertTrue;
import static org.robolectric.Shadows.shadowOf;

import android.app.Activity;
import android.app.AlarmManager;
import android.app.AlertDialog;
import android.app.Application;
import android.app.Notification;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.content.ClipData;
import android.content.ClipboardManager;
import android.content.ComponentName;
import android.content.ContentProvider;
import android.content.ContentValues;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.content.pm.PackageInfo;
import android.content.pm.PackageManager;
import android.content.pm.ProviderInfo;
import android.database.Cursor;
import android.database.MatrixCursor;
import android.graphics.Bitmap;
import android.net.ConnectivityManager;
import android.net.NetworkCapabilities;
import android.net.Uri;
import android.os.Bundle;
import android.os.ParcelFileDescriptor;
import android.provider.DocumentsContract;
import android.provider.OpenableColumns;
import android.view.View;
import android.view.WindowManager;
import android.webkit.MimeTypeMap;
import android.widget.Button;
import android.widget.EditText;
import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileNotFoundException;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;
import org.junit.After;
import org.junit.Before;
import org.junit.Test;
import org.junit.runner.RunWith;
import org.robolectric.Robolectric;
import org.robolectric.RobolectricTestRunner;
import org.robolectric.RuntimeEnvironment;
import org.robolectric.annotation.Config;
import org.robolectric.annotation.GraphicsMode;
import org.robolectric.shadows.ShadowActivity;
import org.robolectric.shadows.ShadowNetworkCapabilities;
import org.robolectric.shadows.ShadowPendingIntent;

/** What the app asks the system for, and what comes from outside: see asks.blood. */
@RunWith(RobolectricTestRunner.class)
@GraphicsMode(GraphicsMode.Mode.NATIVE)
@Config(sdk = {28, 36}, qualifiers = "w411dp-h823dp-xhdpi")
public class ServicesTest {
    private static final String THEIRS = "com.example.files";

    private Stage s;
    private Application app;

    /** Another app with files. An address says what is in it: {@code content://com.example.files/TYPE/NAME?text}. */
    public static final class Theirs extends ContentProvider {
        static File folder;
        static byte[] picture;

        @Override public boolean onCreate() { return true; }

        private static boolean isDocument(Uri uri) {
            return uri.getPathSegments().contains("document");
        }

        @Override public String getType(Uri uri) {
            if (isDocument(uri)) return DocumentsContract.getDocumentId(uri).endsWith("/") ? DocumentsContract.Document.MIME_TYPE_DIR : "text/plain";
            return uri.getPathSegments().get(0).replace('-', '/');
        }

        @Override public Cursor query(Uri uri, String[] columns, String where, String[] with, String order) {
            MatrixCursor c = new MatrixCursor(columns);
            if (columns[0].equals(DocumentsContract.Document.COLUMN_DOCUMENT_ID)) {
                if (DocumentsContract.getDocumentId(uri).equals("root/")) for (String id : new String[] {"a.txt", "a.txt", "root/in/"}) c.addRow(new Object[] {id});
                else c.addRow(new Object[] {"b.txt"});
            } else if (columns[0].equals(OpenableColumns.DISPLAY_NAME)) {
                String last = uri.getLastPathSegment();
                c.addRow(new Object[] {isDocument(uri) ? new File(DocumentsContract.getDocumentId(uri)).getName() : last});
            }
            return c;
        }

        @Override public ParcelFileDescriptor openFile(Uri uri, String mode) throws FileNotFoundException {
            String name = uri.getLastPathSegment().replace('/', '_');
            if (name.equals("gone.txt")) throw new FileNotFoundException(name);
            File f = new File(folder, name);
            try {
                if (mode.equals("r") && !f.exists()) Files.write(f.toPath(), name.startsWith("picture") ? picture : ("this is " + name).getBytes(StandardCharsets.UTF_8));
            } catch (IOException e) {
                throw new AssertionError(e);
            }
            return ParcelFileDescriptor.open(f, ParcelFileDescriptor.parseMode(mode));
        }

        @Override public Uri insert(Uri uri, ContentValues v) { return null; }
        @Override public int delete(Uri uri, String w, String[] a) { return 0; }
        @Override public int update(Uri uri, ContentValues v, String w, String[] a) { return 0; }
    }

    @Before public void open() throws IOException {
        app = RuntimeEnvironment.getApplication();
        // What the manifest of the library and of an app would say.
        provide(FilesProvider.class, FilesProvider.authority(app));
        provide(Theirs.class, THEIRS);
        Theirs.folder = Files.createTempDirectory("theirs").toFile();
        Theirs.picture = picture(400, 200, Bitmap.CompressFormat.PNG);
        PackageInfo own = shadowOf(app.getPackageManager()).getInternalMutablePackageInfo(app.getPackageName());
        own.requestedPermissions = new String[] {"android.permission.CAMERA", "android.permission.RECORD_AUDIO", Notices.PERMISSION, "android.permission.ACCESS_NETWORK_STATE"};
        shadowOf(app).grantPermissions("android.permission.ACCESS_NETWORK_STATE", Notices.PERMISSION, app.getPackageName() + ".blood.BROADCAST");
        shadowOf(MimeTypeMap.getSingleton()).addExtensionMimeTypeMapping("txt", "text/plain");
        shadowOf(MimeTypeMap.getSingleton()).addExtensionMimeTypeMapping("html", "text/html");
        shadowOf(MimeTypeMap.getSingleton()).addExtensionMimeTypeMapping("png", "image/png");
        shadowOf(MimeTypeMap.getSingleton()).addExtensionMimeTypeMapping("jpg", "image/jpeg");
        s = new Stage(Stage.program("asks"));
        Stage.pass(100);
    }

    private static void provide(Class<? extends ContentProvider> type, String authority) {
        ProviderInfo info = new ProviderInfo();
        info.authority = authority;
        info.grantUriPermissions = true;
        Robolectric.buildContentProvider(type).create(info);
    }

    @After public void close() {
        s.close();
    }

    static byte[] picture(int w, int h, Bitmap.CompressFormat format) {
        Bitmap b = Bitmap.createBitmap(w, h, Bitmap.Config.ARGB_8888);
        b.eraseColor(0xffcc3300);
        ByteArrayOutputStream out = new ByteArrayOutputStream();
        b.compress(format, 90, out);
        return out.toByteArray();
    }

    /** Lets the app ask, and waits for what works beside the main thread. */
    private void ask(String what) {
        s.view.tell("do", what.getBytes(StandardCharsets.UTF_8));
        rest();
    }

    private void rest() {
        for (int i = 0; i < 3; i++) {
            Stage.idle();
            try {
                Services.worker.submit(() -> {}).get();
            } catch (Exception e) {
                throw new AssertionError(e);
            }
        }
        Stage.idle();
    }

    /** What the app has noted: each event as Blood shows it, without the names of the types. */
    private String log() {
        return s.saved().split("\n")[0].split("\t", -1)[1].replaceAll("\\b[A-Z]\\w*\\.(?=[A-Z])", "");
    }

    /** An event as Blood code has it, in the way that {@link #log} has it: {@code Link("x")} as {@code Link { 0: x }}. */
    private static String shown(String code) {
        StringBuilder out = new StringBuilder();
        java.util.ArrayDeque<String> ends = new java.util.ArrayDeque<>();
        boolean quoted = false;
        for (int i = 0; i < code.length(); i++) {
            char c = code.charAt(i);
            if (c == '\\') out.append(code.charAt(++i));
            else if (c == '"') quoted = !quoted;
            else if (c == '(' && !quoted) {
                boolean named = i > 0 && Character.isLetter(code.charAt(i - 1));
                out.append(!named ? "(" : code.startsWith("Some", i - 4) ? " { value: " : " { 0: ");
                ends.push(named ? " }" : ")");
            } else out.append(c == ')' && !quoted && !ends.isEmpty() ? ends.pop() : String.valueOf(c));
        }
        return out.toString();
    }

    private void is(String code, String heard) {
        assertEquals(shown(code), heard);
    }

    /** What the app has heard since the last time. */
    private String heard() {
        String all = log();
        ask("clear");
        return all;
    }

    private Uri theirs(String type, String name) {
        return new Uri.Builder().scheme("content").authority(THEIRS).appendPath(type.replace('/', '-')).appendPath(name).build();
    }

    /** The activity that the app has started, and an answer to it. */
    private Intent started() {
        return shadowOf(s.activity()).getNextStartedActivityForResult().intent;
    }

    private void answer(int result, Intent data) {
        ShadowActivity.IntentForResult last = shadowOf(s.activity()).peekNextStartedActivityForResult();
        shadowOf(s.activity()).receiveResult(last.intent, result, data);
        rest();
    }

    private static Intent with(Uri... uris) {
        Intent i = new Intent();
        if (uris.length == 1) return i.setData(uris[0]);
        ClipData all = ClipData.newRawUri("", uris[0]);
        for (int k = 1; k < uris.length; k++) all.addItem(new ClipData.Item(uris[k]));
        i.setClipData(all);
        return i;
    }

    private static String text(File f) {
        try {
            return new String(Files.readAllBytes(f.toPath()), StandardCharsets.UTF_8);
        } catch (IOException e) {
            throw new AssertionError(e);
        }
    }

    /** The paths in what the app has heard. */
    private static List<File> paths(String heard) {
        List<File> all = new ArrayList<>();
        java.util.regex.Matcher m = java.util.regex.Pattern.compile("(?<=[\\[ ])(/[^,\\]}]*)").matcher(heard);
        while (m.find()) all.add(new File(m.group(1).trim()));
        return all;
    }

    private void has(String what, String part) {
        assertTrue(what + " has " + shown(part), what.contains(shown(part)));
    }

    private File own(String name, String content) throws IOException {
        File f = new File(app.getFilesDir(), name);
        Files.write(f.toPath(), content.getBytes(StandardCharsets.UTF_8));
        return f;
    }

    // ---- files and pictures ----

    @Test public void filesThatAreOpenedAreCopied() {
        ask("open");
        Intent i = shadowOf(s.activity()).peekNextStartedActivityForResult().intent;
        assertEquals(Intent.ACTION_OPEN_DOCUMENT, i.getAction());
        assertArrayEquals(new String[] {"text/plain", "text/html"}, i.getStringArrayExtra(Intent.EXTRA_MIME_TYPES));
        assertTrue(i.getBooleanExtra(Intent.EXTRA_ALLOW_MULTIPLE, false));
        assertEquals("", log());
        answer(Activity.RESULT_OK, with(theirs("text/plain", "one.txt"), theirs("text/plain", "one.txt"), theirs("text/plain", "bare")));
        String h = heard();
        List<File> all = paths(h);
        assertEquals(h, 3, all.size());
        assertEquals("this is one.txt", text(all.get(0)));
        assertEquals("one.txt", all.get(1).getName());
        assertFalse(all.get(0).equals(all.get(1)));
        assertEquals("the ending of its type", "bare.txt", all.get(2).getName());
        // Nobody knows such files, so all can be picked.
        ask("open-any");
        assertNull(started().getStringArrayExtra(Intent.EXTRA_MIME_TYPES));
    }

    @Test public void aDialogThatIsClosedAndAFileThatIsGone() {
        ask("open");
        answer(Activity.RESULT_CANCELED, null);
        has(heard(), "Files { tag: \"open\", paths: [] }");
        shadowOf(s.activity()).clearNextStartedActivities();
        ask("open");
        answer(Activity.RESULT_OK, with(theirs("text/plain", "one.txt"), theirs("text/plain", "gone.txt")));
        has(heard(), "Failed { tag: \"open\"");
        assertEquals("nothing is left of the first", 0, count(new File(app.getCacheDir(), "blood-copies")));
    }

    private static int count(File f) {
        File[] all = f.listFiles();
        if (all == null) return f.isFile() ? 1 : 0;
        int n = 0;
        for (File x : all) n += count(x);
        return n;
    }

    @Test public void aFolderComesWithAllThatIsInIt() {
        ask("folder");
        assertEquals(Intent.ACTION_OPEN_DOCUMENT_TREE, shadowOf(s.activity()).peekNextStartedActivityForResult().intent.getAction());
        answer(Activity.RESULT_OK, with(DocumentsContract.buildTreeDocumentUri(THEIRS, "root/")));
        String h = heard();
        assertEquals(h, 1, paths(h).size());
        File at = paths(h).get(0);
        assertEquals("root", at.getName());
        assertTrue(new File(at, "a.txt").isFile());
        assertTrue("two of one name", new File(at, "2 a.txt").isFile());
        assertEquals("this is b.txt", text(new File(at, "in/b.txt")));
    }

    @Test public void whatIsSavedGoesOnToItsPlace() throws IOException {
        ask("save");
        Intent i = shadowOf(s.activity()).peekNextStartedActivityForResult().intent;
        assertEquals(Intent.ACTION_CREATE_DOCUMENT, i.getAction());
        assertEquals("text/plain", i.getType());
        assertEquals("list.txt", i.getStringExtra(Intent.EXTRA_TITLE));
        answer(Activity.RESULT_OK, with(theirs("text/plain", "list.txt")));
        String h = heard();
        File at = paths(h).get(0);
        assertEquals("list.txt", at.getName());
        assertFalse(at.exists());
        for (String now : new String[] {"bread and milk", "bread"}) {
            Files.write(at.toPath(), now.getBytes(StandardCharsets.UTF_8));
            // What Android says once the file was closed.
            Pick.saved(at.getPath()).onEvent(android.os.FileObserver.CLOSE_WRITE, "list.txt");
            Pick.saved(at.getPath()).onEvent(android.os.FileObserver.CLOSE_WRITE, "other.txt");
            rest();
            assertEquals(now, text(new File(Theirs.folder, "list.txt")));
        }
        assertEquals("", heard());
        // A place that takes nothing any more: the app hears of it.
        assertTrue(at.delete());
        Pick.saved(at.getPath()).onEvent(android.os.FileObserver.MOVED_TO, "list.txt");
        rest();
        has(heard(), "Failed { tag: \"save\"");
    }

    @Test public void picturesComeSmallUprightAndAsKnownFormats() throws IOException {
        ask("photos");
        Intent i = shadowOf(s.activity()).peekNextStartedActivityForResult().intent;
        assertEquals(Newer.has(33) ? "android.provider.action.PICK_IMAGES" : Intent.ACTION_GET_CONTENT, i.getAction());
        if (Newer.has(33)) assertEquals(3, i.getIntExtra("android.provider.extra.PICK_IMAGES_MAX", 0)); else assertTrue(i.getBooleanExtra(Intent.EXTRA_ALLOW_MULTIPLE, false));
        // One more than was asked for.
        answer(Activity.RESULT_OK, with(theirs("image/png", "picture.png"), theirs("image/png", "picture2.png"), theirs("image/png", "picture3.png"), theirs("image/png", "picture4.png")));
        String h = heard();
        assertEquals(h, 3, paths(h).size());
        has(h, "name: \"picture.png\", mime_type: \"image/png\", width: 100, height: 50");
        assertEquals(100, android.graphics.BitmapFactory.decodeFile(paths(h).get(0).getPath()).getWidth());

        // A camera that was held upright says so and stores the picture on its side.
        Theirs.picture = turned(picture(40, 20, Bitmap.CompressFormat.JPEG));
        shadowOf(s.activity()).clearNextStartedActivities();
        ask("photo");
        answer(Activity.RESULT_OK, with(theirs("image/jpeg", "picture5.jpg")));
        has(heard(), "name: \"picture5.jpg\", mime_type: \"image/jpeg\", width: 20, height: 40");

        // Nothing to do: the same bytes.
        Theirs.picture = picture(40, 20, Bitmap.CompressFormat.JPEG);
        shadowOf(s.activity()).clearNextStartedActivities();
        ask("photo");
        answer(Activity.RESULT_OK, with(theirs("image/jpeg", "picture6.jpg")));
        h = heard();
        has(h, "width: 40, height: 20");
        assertArrayEquals(Theirs.picture, Files.readAllBytes(paths(h).get(0).toPath()));

        shadowOf(s.activity()).clearNextStartedActivities();
        ask("photo");
        answer(Activity.RESULT_OK, with(theirs("text/plain", "no.txt")));
        has(heard(), "is no picture that Android can read");
    }

    /** With a note of the camera that the picture has to be turned a quarter to the right. */
    private static byte[] turned(byte[] jpeg) {
        byte[] note = {(byte) 0xff, (byte) 0xe1, 0, 34, 'E', 'x', 'i', 'f', 0, 0, 'M', 'M', 0, 42, 0, 0, 0, 8, 0, 1, 1, 18, 0, 3, 0, 0, 0, 1, 0, 6, 0, 0, 0, 0, 0, 0};
        byte[] out = new byte[jpeg.length + note.length];
        System.arraycopy(jpeg, 0, out, 0, 2);
        System.arraycopy(note, 0, out, 2, note.length);
        System.arraycopy(jpeg, 2, out, 2 + note.length, jpeg.length - 2);
        return out;
    }

    /** While the user is in the camera Android may end the app. What they did there comes to the new one. */
    @Test public void anAnswerOutlivesTheProcess() {
        ask("open");
        Activity old = s.activity();
        ShadowActivity.IntentForResult asked = shadowOf(old).getNextStartedActivityForResult();
        Bundle kept = new Bundle();
        s.controller.pause().stop().saveInstanceState(kept).destroy();
        s = new Stage(Stage.program("asks"), kept);
        assertFalse(old == s.activity());
        // By the name of who asked, which only the system knows.
        Helper h = (Helper) s.activity().getFragmentManager().findFragmentByTag("blood.host.helper");
        assertNotNull("it is there again", h);
        h.onActivityResult(asked.requestCode & 0xffff, Activity.RESULT_OK, with(theirs("text/plain", "one.txt")));
        rest();
        assertEquals("one.txt", paths(heard()).get(0).getName());
    }

    @Test public void anAnswerFindsTheViewThatShowsTheAppByNow() {
        ask("open");
        int code = shadowOf(s.activity()).getNextStartedActivityForResult().requestCode & 0xffff;
        s.recreate();
        ((Helper) s.activity().getFragmentManager().findFragmentByTag("blood.host.helper")).onActivityResult(code, Activity.RESULT_CANCELED, null);
        rest();
        has(heard(), "Files { tag: \"open\", paths: [] }");
    }

    // ---- files for other apps ----

    @Test public void onlyFilesOfTheAppLeaveIt() throws Exception {
        File f = own("a b.txt", "bread");
        Uri uri = FilesProvider.uriOf(app, f);
        assertEquals("text/plain", app.getContentResolver().getType(uri));
        try (Cursor c = app.getContentResolver().query(uri, null, null, null, null)) {
            assertTrue(c.moveToFirst());
            assertEquals("a b.txt", c.getString(0));
            assertEquals(5, c.getLong(1));
        }
        try (java.io.InputStream in = app.getContentResolver().openInputStream(uri)) {
            assertEquals('b', in.read());
        }
        assertNull(FilesProvider.uriOf(app, new File("/etc/hosts")));
        assertNull(FilesProvider.uriOf(app, new File(app.getFilesDir(), "../../../../../../etc/hosts")));
        File link = new File(app.getFilesDir(), "link");
        Files.createSymbolicLink(link.toPath(), new File("/etc/hosts").toPath());
        assertNull(FilesProvider.uriOf(app, link));
        FilesProvider own = Robolectric.buildContentProvider(FilesProvider.class).create(FilesProvider.authority(app)).get();
        for (Uri u : new Uri[] {uri.buildUpon().path("//etc/hosts").build(), uri.buildUpon().path("/" + Uri.encode("/etc/hosts")).build()}) {
            try {
                own.openFile(u, "r");
                throw new AssertionError("gave " + u);
            } catch (FileNotFoundException e) {
                // As it should be.
            }
        }
        // Others read and do not write, but for what they were asked to write.
        try {
            own.openFile(uri, "w");
            throw new AssertionError("may be written");
        } catch (FileNotFoundException e) {
            // As it should be.
        }
        File out = new File(Copies.folder(FilesProvider.outputs(app)), "photo.jpg");
        assertTrue(out.createNewFile());
        own.openFile(FilesProvider.uriOf(app, out), "rwt").close();
    }

    @Test public void aFileOpensInAnotherApp() throws IOException {
        File f = own("list.txt", "bread");
        ask("open-path " + f.getPath());
        Intent i = shadowOf(s.activity()).getNextStartedActivity();
        assertEquals(Intent.ACTION_VIEW, i.getAction());
        assertEquals("text/plain", i.getType());
        assertEquals("content", i.getData().getScheme());
        assertTrue((i.getFlags() & Intent.FLAG_GRANT_READ_URI_PERMISSION) != 0);
        has(heard(), "Done { tag: \"path\" }");
        ask("open-path /nowhere/a.txt");
        has(heard(), "reason: Missing");
        ask("open-path /etc/hosts");
        has(heard(), "reason: Invalid");
        shadowOf(app).checkActivities(true);
        ask("open-path " + f.getPath());
        has(heard(), "reason: Missing");
        ask("reveal " + f.getPath());
        has(heard(), "reason: Unavailable");
    }

    @Test public void addressesOpenAndDangerousOnesDoNot() {
        ask("url HTTPS://example.com/a");
        assertEquals("https://example.com/a", shadowOf(s.activity()).getNextStartedActivity().getDataString());
        has(heard(), "Done { tag: \"url\" }");
        for (String bad : new String[] {"file:///etc/hosts", "javascript:alert(1)", "content://x/y", "nothing", "intent://x#Intent;end"}) {
            ask("url " + bad);
            has(heard(), "reason: Invalid");
            assertNull(shadowOf(s.activity()).getNextStartedActivity());
        }
    }

    @Test public void sharingSaysWhereItWent() throws IOException {
        ask("share");
        Intent chooser = shadowOf(s.activity()).peekNextStartedActivityForResult().intent;
        assertEquals(Intent.ACTION_CHOOSER, chooser.getAction());
        Intent send = chooser.getParcelableExtra(Intent.EXTRA_INTENT);
        assertEquals(Intent.ACTION_SEND, send.getAction());
        assertEquals("Look\nhttps://example.com/", send.getStringExtra(Intent.EXTRA_TEXT));
        assertEquals("For you", send.getStringExtra(Intent.EXTRA_SUBJECT));
        assertEquals("text/plain", send.getType());
        assertNotNull(chooser.getParcelableExtra(Newer.has(35) ? "android.intent.extra.CHOOSER_RESULT_INTENT_SENDER" : Intent.EXTRA_CHOSEN_COMPONENT_INTENT_SENDER));
        // The sheet ends as if it was closed, and only then Android says what was chosen.
        answer(Activity.RESULT_CANCELED, null);
        assertEquals("", log());
        new Broadcasts().onReceive(app, new Intent(Broadcasts.CHOSEN).putExtra(Broadcasts.TAG, "share").putExtra(Intent.EXTRA_CHOSEN_COMPONENT, new ComponentName("com.example.mail", "Mail")));
        Stage.pass(3000);
        is("ShareEnded { tag: \"share\", shared: true, with: \"com.example.mail\" };", heard());

        shadowOf(s.activity()).clearNextStartedActivities();
        ask("share-files " + own("a.png", "x") + " " + own("b.jpg", "y"));
        send = shadowOf(s.activity()).peekNextStartedActivityForResult().intent.getParcelableExtra(Intent.EXTRA_INTENT);
        assertEquals(Intent.ACTION_SEND_MULTIPLE, send.getAction());
        assertEquals("image/*", send.getType());
        assertEquals(2, send.getParcelableArrayListExtra(Intent.EXTRA_STREAM).size());
        assertEquals("whoever is chosen may read both", 2, send.getClipData().getItemCount());
        assertTrue((send.getFlags() & Intent.FLAG_GRANT_READ_URI_PERMISSION) != 0);
        answer(Activity.RESULT_CANCELED, null);
        Stage.pass(3000);
        is("ShareEnded { tag: \"share\", shared: false, with: \"\" };", heard());
        ask("share-files /nowhere");
        has(heard(), "reason: Missing");
    }

    // ---- message boxes ----

    private AlertDialog dialog() {
        AlertDialog d = (AlertDialog) org.robolectric.shadows.ShadowDialog.getLatestDialog();
        assertTrue(d.isShowing());
        return d;
    }

    @Test public void aMessageBoxAsks() {
        ask("alert");
        AlertDialog d = dialog();
        assertEquals("Delete it?", shadowOf(d).getTitle());
        assertEquals("It is gone then.", shadowOf(d).getMessage());
        assertEquals("Keep", d.getButton(AlertDialog.BUTTON_NEGATIVE).getText());
        d.getButton(AlertDialog.BUTTON_POSITIVE).performClick();
        rest();
        is("Chosen { tag: \"alert\", button: Some(1), text: \"\" };", heard());
        ask("alert");
        dialog().cancel();
        rest();
        is("Chosen { tag: \"alert\", button: Some(0), text: \"\" };", heard());
        ask("box");
        dialog().getButton(AlertDialog.BUTTON_POSITIVE).performClick();
        rest();
        is("Chosen { tag: \"box\", button: None, text: \"\" };", heard());
    }

    @Test public void aListOfActionsStandsBelowEachOther() {
        ask("sheet");
        AlertDialog d = dialog();
        ArrayList<View> found = new ArrayList<>();
        d.getWindow().getDecorView().findViewsWithText(found, "Delete", View.FIND_VIEWS_WITH_TEXT);
        assertEquals(1, found.size());
        ((Button) found.get(0)).performClick();
        rest();
        assertFalse(d.isShowing());
        is("Chosen { tag: \"sheet\", button: Some(1), text: \"\" };", heard());
        ask("sheet");
        dialog().getButton(AlertDialog.BUTTON_NEGATIVE).performClick();
        rest();
        is("Chosen { tag: \"sheet\", button: Some(2), text: \"\" };", heard());
    }

    @Test public void aBoxWithAFieldNeedsAName() {
        ask("name");
        AlertDialog d = dialog();
        EditText field = (EditText) d.getCurrentFocus();
        assertEquals("Name", field.getHint().toString());
        Button ok = d.getButton(AlertDialog.BUTTON_POSITIVE);
        assertFalse(ok.isEnabled());
        assertTrue(d.getButton(AlertDialog.BUTTON_NEGATIVE).isEnabled());
        field.setText("Ann");
        assertTrue(ok.isEnabled());
        ok.performClick();
        rest();
        is("Chosen { tag: \"name\", button: Some(1), text: \"Ann\" };", heard());
    }

    @Test public void aBoxThatGoesWithItsActivityIsAnswered() {
        ask("name");
        AlertDialog d = dialog();
        s.recreate();
        rest();
        assertFalse(d.isShowing());
        is("Chosen { tag: \"name\", button: None, text: \"\" };", heard());
    }

    // ---- the clipboard ----

    private ClipboardManager board() {
        return app.getSystemService(ClipboardManager.class);
    }

    @Test public void textIsCopiedWithItsLook() {
        ask("copy");
        assertEquals("bread", board().getPrimaryClip().getItemAt(0).getText().toString());
        assertEquals("<b>bread</b>", board().getPrimaryClip().getItemAt(0).getHtmlText());
        heard();
        ask("has-text");
        ask("has-image");
        ask("paste");
        is("Has { tag: \"has\", has: true };Has { tag: \"has\", has: false };Text { tag: \"paste\", item: Some(ClipboardItem { text: \"bread\", html: Some(\"<b>bread</b>\") }) };", heard());
        board().setPrimaryClip(ClipData.newPlainText("", "milk"));
        ask("paste");
        has(heard(), "text: \"milk\", html: None");
        // The same by the core's own words, without the package `system`.
        ask("copy-html");
        assertEquals("milk", board().getPrimaryClip().getItemAt(0).getText().toString());
        assertEquals("<i>milk</i>", board().getPrimaryClip().getItemAt(0).getHtmlText());
        ask("copy-text");
        assertEquals("salt", board().getPrimaryClip().getItemAt(0).getText().toString());
        assertNull(board().getPrimaryClip().getItemAt(0).getHtmlText());
        board().setPrimaryClip(ClipData.newRawUri("", theirs("text/plain", "one.txt")));
        ask("paste");
        has(heard(), "item: None");
    }

    @Test public void picturesAndFilesAndDataAreCopied() throws IOException {
        byte[] png = picture(3, 2, Bitmap.CompressFormat.PNG);
        StringBuilder hex = new StringBuilder();
        for (byte b : png) hex.append(String.format("%02x", b));
        ask("copy-image " + hex);
        Uri uri = board().getPrimaryClip().getItemAt(0).getUri();
        assertEquals("image/png", app.getContentResolver().getType(uri));
        assertTrue(board().getPrimaryClipDescription().hasMimeType("image/*"));
        ask("has-image");
        ask("paste-image");
        has(heard(), "has: true };Image paste 3x2 image/png;");
        board().setPrimaryClip(ClipData.newUri(app.getContentResolver(), "", theirs("image/png", "picture.png")));
        ask("paste-image");
        has(heard(), "Image paste 400x200 image/png;");

        ask("copy-files " + own("a.txt", "x") + " " + own("b.txt", "y"));
        assertEquals(2, board().getPrimaryClip().getItemCount());
        ask("paste-files");
        List<File> all = paths(heard());
        assertEquals("y", text(all.get(1)));
        assertEquals("b.txt", all.get(1).getName());

        ask("copy-data");
        assertEquals("cards", board().getPrimaryClip().getItemAt(0).getText().toString());
        ask("paste-data application/x-cards");
        has(heard(), "kind: \"application/x-cards\", bytes: Some([0, 1, 255])");
        ask("paste-data text/plain");
        has(heard(), "bytes: Some([99, 97, 114, 100, 115])");
        ask("paste-data application/x-others");
        has(heard(), "bytes: None");
    }

    @Test @Config(sdk = 36) public void nobodyReadsTheClipboardFromBehind() {
        s.controller.windowFocusChanged(false);
        ask("paste");
        has(heard(), "reason: Denied");
    }

    // ---- notifications ----

    private NotificationManager notices() {
        return app.getSystemService(NotificationManager.class);
    }

    private Notification notice(String id) {
        return shadowOf(notices()).getNotification(id, 1);
    }

    private static Intent of(PendingIntent p) {
        return shadowOf(p).getSavedIntent();
    }

    @Test public void aNotificationShowsAndIsPressed() throws IOException {
        File picture = new File(app.getFilesDir(), "p.png");
        Files.write(picture.toPath(), picture(40, 20, Bitmap.CompressFormat.PNG));
        ask("notify " + picture);
        has(heard(), "Done { tag: \"bread\" }");
        Notification n = notice("bread");
        assertEquals("Bread", n.extras.getString(Notification.EXTRA_TITLE));
        assertEquals("The shop closes soon.", n.extras.getString(Notification.EXTRA_TEXT));
        assertNotNull(n.extras.getParcelable(Notification.EXTRA_PICTURE));
        assertEquals("Got it", n.actions[0].title);
        // The press comes to the activity, as Android would start it.
        s.controller.newIntent(of(n.contentIntent));
        rest();
        is("NoticePressed { tag: \"bread\", button: \"\" };", heard());
        s.controller.newIntent(of(n.actions[0].actionIntent));
        rest();
        is("NoticePressed { tag: \"bread\", button: \"got\" };", heard());
        assertNull("it goes with a press on its button", notice("bread"));
        new Broadcasts().onReceive(app, of(n.deleteIntent));
        rest();
        is("NoticeClosed { tag: \"bread\" };", heard());
    }

    @Test public void aSilentOneHasNoSoundAndTheCountGoesAlong() {
        ask("badge");
        ask("notify-silent");
        Notification n = notice("milk");
        assertEquals(Notification.GROUP_ALERT_SUMMARY, n.getGroupAlertBehavior());
        assertEquals(4, n.number);
        ask("withdraw milk");
        assertNull(notice("milk"));
        ask("notify");
        ask("notify-silent");
        // One that other code has shown.
        notices().notify("theirs", 7, new Notification.Builder(app, "other").build());
        ask("withdraw-all");
        assertEquals(1, shadowOf(notices()).size());
    }

    @Test public void oneForLaterWaitsAlsoWhileTheDeviceIsOff() {
        long at = System.currentTimeMillis() + 60000;
        ask("notify-at " + at);
        has(heard(), "Done { tag: \"later\" }");
        assertNull(notice("later"));
        AlarmManager clock = app.getSystemService(AlarmManager.class);
        assertEquals(at, shadowOf(clock).peekNextScheduledAlarm().triggerAtTime);
        // Android forgets its plans.
        Intent due = of(shadowOf(clock).getNextScheduledAlarm().operation);
        assertNull(shadowOf(clock).peekNextScheduledAlarm());
        new Broadcasts().onReceive(app, new Intent(Intent.ACTION_BOOT_COMPLETED));
        assertEquals(at, shadowOf(clock).peekNextScheduledAlarm().triggerAtTime);
        new Broadcasts().onReceive(app, due);
        assertEquals("Later", notice("later").extras.getString(Notification.EXTRA_TITLE));
        // Taken back before it was due.
        ask("notify-at " + at);
        ask("withdraw later");
        new Broadcasts().onReceive(app, due);
        assertNull(notice("later"));
        // Already past.
        ask("notify-at 1000");
        assertNotNull(notice("later"));
    }

    @Test @Config(sdk = 36) public void notificationsNeedAYes() {
        shadowOf(app).denyPermissions(Notices.PERMISSION);
        ask("may");
        has(heard(), "permission: NotAsked");
        ask("notify");
        has(heard(), "reason: Denied");
        ask("may ask");
        assertArrayEquals(new String[] {Notices.PERMISSION}, wanted());
        assertEquals("", log());
        shadowOf(app).grantPermissions(Notices.PERMISSION);
        permit(new String[] {Notices.PERMISSION}, PackageManager.PERMISSION_GRANTED);
        has(heard(), "permission: Granted");
    }

    /** The permissions that Android's own page is to ask for next, which a fragment starts like any other. */
    private String[] wanted() {
        Intent i = shadowOf(s.activity()).getNextStartedActivityForResult().intent;
        assertEquals("android.content.pm.action.REQUEST_PERMISSIONS", i.getAction());
        return i.getStringArrayExtra("android.content.pm.extra.REQUEST_PERMISSIONS_NAMES");
    }

    private void permit(String[] names, int... results) {
        ((Helper) s.activity().getFragmentManager().findFragmentByTag("blood.host.helper")).onRequestPermissionsResult(0x4c00, names, results);
        rest();
    }

    // ---- links, files and shares from outside ----

    private void takes(String action, String type) throws IntentFilter.MalformedMimeTypeException {
        IntentFilter f = new IntentFilter(action, type);
        f.addCategory(Intent.CATEGORY_DEFAULT);
        ComponentName own = new ComponentName(app, Stage.Host.class);
        shadowOf(app.getPackageManager()).addActivityIfNotPresent(own);
        shadowOf(app.getPackageManager()).addIntentFilterForActivity(own, f);
    }

    private void send(Intent i) {
        s.controller.newIntent(i);
        rest();
    }

    @Test public void aLinkOpensTheApp() {
        send(new Intent(Intent.ACTION_VIEW, Uri.parse("notes://today?x=1")));
        is("Link(\"notes://today?x=1\");", heard());
        // Again from the list of apps.
        send(new Intent(Intent.ACTION_VIEW, Uri.parse("notes://today")).addFlags(Intent.FLAG_ACTIVITY_LAUNCHED_FROM_HISTORY));
        send(new Intent(Intent.ACTION_VIEW, Uri.parse("file:///data/data/secret")));
        send(new Intent(Intent.ACTION_MAIN));
        assertEquals("", heard());
    }

    /** One that starts the app comes behind its first picture, and once. */
    @Test public void aLinkStartsTheApp() {
        s.close();
        Stage.Host.next = Stage.program("asks");
        s.controller = Robolectric.buildActivity(Stage.Host.class, new Intent(Intent.ACTION_VIEW, Uri.parse("notes://first"))).create().start().resume().visible();
        s.view = s.controller.get().view();
        Stage.pass(100);
        s.controller.topActivityResumed(true).windowFocusChanged(true);
        rest();
        is("Link(\"notes://first\");", log());
        s.recreate();
        rest();
        is("Link(\"notes://first\");", log());
    }

    @Test public void filesAndTextsAreSharedToTheApp() throws Exception {
        takes(Intent.ACTION_SEND, "text/plain");
        takes(Intent.ACTION_SEND_MULTIPLE, "image/*");
        send(new Intent(Intent.ACTION_SEND).setType("text/plain").putExtra(Intent.EXTRA_TEXT, "Look").putExtra(Intent.EXTRA_SUBJECT, "At this"));
        is("Shared(SharedText { text: \"Look\", subject: \"At this\" });", heard());
        ArrayList<Uri> two = new ArrayList<>(Arrays.asList(theirs("image/png", "picture.png"), theirs("video/mp4", "no.mp4")));
        send(new Intent(Intent.ACTION_SEND_MULTIPLE).setType("image/*").putParcelableArrayListExtra(Intent.EXTRA_STREAM, two));
        String h = heard();
        assertEquals("only what the manifest names", 1, paths(h).size());
        has(h, "Open(\"");
        assertEquals("picture.png", paths(h).get(0).getName());
        send(new Intent(Intent.ACTION_VIEW).setDataAndType(theirs("text/plain", "one.txt"), "text/plain"));
        assertEquals("this is one.txt", text(paths(heard()).get(0)));
    }

    /** Another app cannot read a file of this one by sharing it here. */
    @Test public void aFileOfTheAppIsNotTakenFromOutside() throws Exception {
        takes(Intent.ACTION_SEND, "text/plain");
        Uri own = FilesProvider.uriOf(app, own("secret.txt", "x"));
        send(new Intent(Intent.ACTION_SEND).setType("text/plain").putExtra(Intent.EXTRA_STREAM, own));
        send(new Intent(Intent.ACTION_VIEW, own.buildUpon().encodedAuthority("0@" + own.getAuthority()).build()));
        send(new Intent(Intent.ACTION_SEND).setType("text/plain").putExtra(Intent.EXTRA_STREAM, Uri.fromFile(new File(app.getFilesDir(), "secret.txt"))));
        // Something else than an address.
        send(new Intent(Intent.ACTION_SEND).setType("text/plain").putExtra(Intent.EXTRA_STREAM, 7));
        send(new Intent(Intent.ACTION_SEND));
        assertEquals("", heard());
    }

    @Test public void aNotificationOfOtherCodeSaysWhatWasSent() {
        Bundle more = new Bundle();
        more.putString("chat", "ann");
        more.putInt("n", 3);
        send(new Intent(Intent.ACTION_MAIN).putExtras(more).putExtra("android.intent.extra.x", 1));
        // In any order.
        String h = heard();
        has(h, "Pushed { tag: \"\", push: Push { id: \"\", thread: \"\", data: ");
        has(h, "moment: Pressed");
        assertTrue(h, h.contains("\"chat\":\"ann\"") && h.contains("\"n\":3") && !h.contains("extra"));
    }

    // ---- Android's own ----

    @Test public void permissionsAreAskedForOneAfterTheOther() {
        ask("state android.permission.CAMERA android.permission.INTERNET");
        is("Permissions { tag: \"state\", states: [NotAsked, Undeclared] };", heard());
        ask("allow android.permission.CAMERA android.permission.INTERNET");
        ask("allow android.permission.RECORD_AUDIO");
        assertArrayEquals(new String[] {"android.permission.CAMERA"}, wanted());
        assertNull("the second waits", shadowOf(s.activity()).peekNextStartedActivityForResult());
        shadowOf(app).grantPermissions("android.permission.CAMERA");
        permit(new String[] {"android.permission.CAMERA"}, PackageManager.PERMISSION_GRANTED);
        is("Permissions { tag: \"allow\", states: [Granted, Undeclared] };", heard());
        assertArrayEquals(new String[] {"android.permission.RECORD_AUDIO"}, wanted());
        // No, and Android asks no more.
        permit(new String[] {"android.permission.RECORD_AUDIO"}, PackageManager.PERMISSION_DENIED);
        is("Permissions { tag: \"allow\", states: [Denied] };", heard());
        ask("allow android.permission.RECORD_AUDIO");
        is("Permissions { tag: \"allow\", states: [Denied] };", heard());
    }

    @Test public void theCameraWritesItsPhoto() throws IOException {
        ask("camera");
        Intent i = shadowOf(s.activity()).peekNextStartedActivityForResult().intent;
        Uri out = i.getParcelableExtra("output");
        assertTrue((i.getFlags() & Intent.FLAG_GRANT_WRITE_URI_PERMISSION) != 0);
        assertEquals("the right to write goes with it", out, i.getClipData().getItemAt(0).getUri());
        try (java.io.OutputStream o = app.getContentResolver().openOutputStream(out)) {
            o.write(1);
        }
        answer(Activity.RESULT_OK, null);
        String h = heard();
        has(h, "Returned { tag: \"camera\", code: -1, files: [\"");
        assertEquals("photo.jpg", paths(h).get(0).getName());
        shadowOf(s.activity()).clearNextStartedActivities();
        ask("camera");
        answer(Activity.RESULT_CANCELED, null);
        is("Returned { tag: \"camera\", code: 0, files: [], data: None };", heard());
    }

    @Test public void anActivityGetsItsExtrasAndGivesSome() throws IOException {
        ask("contact");
        Intent i = shadowOf(s.activity()).peekNextStartedActivityForResult().intent;
        assertEquals(3, i.getIntExtra("n", 0));
        assertEquals(4L, i.getLongExtra("l", 0));
        assertArrayEquals(new String[] {"a", "b"}, i.getStringArrayExtra("s"));
        assertTrue(i.getBooleanExtra("y", false));
        assertEquals(0.5, i.getDoubleExtra("r", 0), 0);
        assertArrayEquals(new byte[] {7}, i.getByteArrayExtra("b"));
        answer(Activity.RESULT_OK, with(theirs("text/plain", "card.txt")).putExtra("name", "Ann").putExtra("age", 40).putExtra("f", 0.5f).putStringArrayListExtra("all", new ArrayList<>(Arrays.asList("x"))));
        String h = heard();
        assertEquals("card.txt", paths(h).get(0).getName());
        for (String part : new String[] {"(\"name\", Text(\"Ann\"))", "(\"age\", Int(40))", "(\"f\", Real(0.5))", "(\"all\", Texts([\"x\"]))", "data: \"content://"}) has(h, part);
        File f = own("a.txt", "x");
        shadowOf(s.activity()).clearNextStartedActivities();
        ask("edit " + f);
        i = shadowOf(s.activity()).peekNextStartedActivityForResult().intent;
        assertEquals("text/plain", i.getType());
        assertEquals("content", i.getData().getScheme());
        assertEquals("content", ((Uri) i.getParcelableExtra("more")).getScheme());
        assertTrue(i.hasCategory(Intent.CATEGORY_DEFAULT));
        ask("edit /etc/hosts");
        has(heard(), "reason: Invalid");
        ask("can android.intent.action.NONE");
        is("CanStart { tag: \"can\", can: false };", heard());
        shadowOf(app).checkActivities(true);
        ask("camera");
        has(heard(), "reason: Missing");
    }

    @Test public void broadcastsAreHeardUntilTheAppStops() {
        ask("hear a.DONE a.MORE");
        is("Done { tag: \"ear\" };", heard());
        app.sendBroadcast(new Intent("a.DONE").setPackage(app.getPackageName()).putExtra("n", 1));
        rest();
        has(heard(), "Heard { tag: \"ear\", intent: Intent { action: \"a.DONE\"");
        s.recreate();
        app.sendBroadcast(new Intent("a.MORE").setPackage(app.getPackageName()));
        rest();
        has(heard(), "a.MORE");
        ask("deafen");
        heard();
        app.sendBroadcast(new Intent("a.DONE").setPackage(app.getPackageName()));
        rest();
        assertEquals("", heard());
    }

    @Test public void codeOfTheAppCallsJava() {
        ask("java");
        has(heard(), "Stage$Host vm=1 context=1 page=1 none=1;");
        ask("listener");
        String h = heard();
        has(h, "java compared 0;");
        has(h, "Called { tag: \"run\", method: \"run\", args: [] };Called { tag: \"run\", method: \"compare\", args: [Text(\"a\"), Text(\"\")] };");
        ask("no-listener");
        is("java no listener;", heard());
        ask("thread");
        h = heard();
        has(h, "Late;");
        has(h, "noted;");
        assertNull(s.view.viewOf(99));
        assertNotNull(s.view.viewOf(Wire.ROOT));
    }

    // ---- surroundings ----

    @Test public void theNetworkIsTold() {
        ConnectivityManager all = app.getSystemService(ConnectivityManager.class);
        assertEquals(first(all) + " Active", env().replaceAll(" \\w+$", ""));
        NetworkCapabilities c = ShadowNetworkCapabilities.newInstance();
        shadowOf(c).addTransportType(NetworkCapabilities.TRANSPORT_WIFI);
        shadowOf(c).addCapability(NetworkCapabilities.NET_CAPABILITY_NOT_METERED);
        for (ConnectivityManager.NetworkCallback back : shadowOf(all).getNetworkCallbacks()) back.onCapabilitiesChanged(null, c);
        rest();
        assertEquals("Wifi false Active", env().replaceAll(" \\w+$", ""));
        for (ConnectivityManager.NetworkCallback back : new ArrayList<>(shadowOf(all).getNetworkCallbacks())) back.onLost(null);
        rest();
        assertEquals("None false Active", env().replaceAll(" \\w+$", ""));
        s.close();
        assertTrue("nothing listens any more", shadowOf(all).getNetworkCallbacks().isEmpty());
        s = new Stage(Stage.program("asks"));
    }

    private static String first(ConnectivityManager all) {
        NetworkCapabilities c = all.getNetworkCapabilities(all.getActiveNetwork());
        return c == null ? "Other false" : (c.hasTransport(NetworkCapabilities.TRANSPORT_WIFI) ? "Wifi" : c.hasTransport(NetworkCapabilities.TRANSPORT_CELLULAR) ? "Cellular" : "Other") + " " + !c.hasCapability(NetworkCapabilities.NET_CAPABILITY_NOT_METERED);
    }

    @Test public void theAppReadsFromTheRight() {
        assertEquals(View.LAYOUT_DIRECTION_LTR, box().getRawLayoutDirection());
        ask("rtl");
        Stage.pass(100);
        assertTrue(s.view.rtl);
        assertEquals(View.LAYOUT_DIRECTION_RTL, box().getRawLayoutDirection());
        assertTrue("the app hears of it", env().endsWith("true"));
        s.recreate();
        rest();
        Stage.pass(100);
        assertTrue("in a new activity, too", s.view.rtl);
        ask("auto");
        Stage.pass(100);
        assertFalse(s.view.rtl);
        assertTrue(env().endsWith("false"));
        s.close();
        s = new Stage(Stage.program("asks rtl"));
        Stage.pass(100);
        assertTrue("from the start", s.view.rtl && env().endsWith("true"));
    }

    private View box() {
        for (NodeView n : s.all()) if (n.control != null) return n.control.view;
        throw new AssertionError("there is no control");
    }

    private String env() {
        for (NodeView n : s.all()) if (n.text != null && n.text.text.toString().contains("Active")) return n.text.text.toString().replaceAll("[A-Z]\\w*\\.", "");
        throw new AssertionError("nothing says it");
    }

    @Test public void theScreenStaysOn() {
        ask("awake");
        assertTrue(s.view.getKeepScreenOn());
        s.recreate();
        assertTrue(s.view.getKeepScreenOn());
        ask("sleep");
        assertFalse(s.view.getKeepScreenOn());
    }

    @Test public void theRestIsAnswered() {
        ask("tray");
        has(heard(), "Failed { tag: \"tray\"");
        ask("push");
        has(heard(), "reason: Unavailable");
        ask("hide");
        has(heard(), "Done { tag: \"hide\" }");
        ask("perform copy");
        has(heard(), "reason: Missing");
        ask("focus");
        ask("perform selectAll");
        ask("perform copy");
        assertEquals("bread", board().getPrimaryClip().getItemAt(0).getText().toString());
        is("Done { tag: \"perform\" };Done { tag: \"perform\" };", heard());
        // Not even the kind of it can be read.
        s.view.services.ask(Services.SYSTEM, new byte[] {1, 9});
        s.view.services.ask(Services.SYSTEM, new Answer(1, "cut").bytes());
        s.view.services.ask(Services.SYSTEM, new Answer(200, "new").bytes());
        s.view.services.ask(Services.ANDROID, new Answer(200, "new").bytes());
        rest();
        String h = heard();
        has(h, "Failed { tag: \"cut\", why: \"the request is cut off\", reason: Invalid }");
        assertEquals(h, 3, h.split("Failed").length - 1);
    }

    @Test public void oldCopiesGo() throws IOException {
        File old = Copies.folder(app), young = Copies.folder(app);
        Files.write(new File(old, "a").toPath(), new byte[1]);
        assertTrue(old.setLastModified(System.currentTimeMillis() - 8L * 24 * 60 * 60 * 1000));
        Copies.tidy(app);
        assertFalse(old.exists());
        assertTrue(young.exists());
    }
}
