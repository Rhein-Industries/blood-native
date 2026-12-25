// Ported from nsh crates/nsh-platform-android/java/com/longbridge/nsh/SystemUi.java (Apache-2.0,
// Copyright 2026 Longbridge), changed.
package blood.host;

import android.app.Activity;
import android.content.ActivityNotFoundException;
import android.content.Context;
import android.content.Intent;
import android.net.Uri;
import android.util.Log;
import java.io.File;
import java.io.IOException;
import java.nio.BufferUnderflowException;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.HashSet;
import java.util.List;
import java.util.Map;
import java.util.Set;
import java.util.WeakHashMap;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

/**
 * Answers what the app of a view asks with the Blood packages {@code system} and {@code android}. The numbers here are
 * those of {@code system/host/system_host.h}. Each request gets one answer.
 */
final class Services {
    /** The names that requests and answers go by. */
    static final String SYSTEM = "system", ANDROID = "android";

    private static final int OPEN = 1, SAVE = 2, OPEN_PATH = 3, REVEAL = 4, TRASH = 5, OPEN_URL = 6, ALERT = 7, COPY = 8, COPY_IMAGE = 9, COPY_FILES = 10,
            PASTE = 11, PASTE_IMAGE = 12, PASTE_FILES = 13, HAS_TEXT = 14, HAS_IMAGE = 15, NOTIFY = 16, WITHDRAW = 17, WITHDRAW_ALL = 18, BADGE = 19,
            KEEP_AWAKE = 25, LET_SLEEP = 26, WINDOW = 28, MAY_NOTIFY = 29, SHARE = 35, PICTURES = 38, PERFORM = 39, COPY_DATA = 42, PASTE_DATA = 43,
            PUSH = 44;

    /** For what may take a while: one after the other, so that answers come in the order of the requests. */
    static final ExecutorService worker = Executors.newSingleThreadExecutor(r -> {
        Thread t = new Thread(r, "blood services");
        t.setDaemon(true);
        return t;
    });

    /** What apps are to hear once a view shows them again. */
    private static final Map<Program, List<Object[]>> late = new WeakHashMap<>();

    final AppView view;
    private final Dialogs dialogs = new Dialogs(this);
    private final Sharing sharing = new Sharing(this);
    final Phone phone = new Phone(this);

    Services(AppView view) {
        this.view = view;
    }

    Context context() {
        return view.getContext();
    }

    /** The activity that shows the view, for what needs one. */
    Activity activity() {
        Activity a = Actions.activity(view.getContext());
        if (a == null || a.isFinishing() || a.isDestroyed()) throw new Answer.Refused(Answer.UNAVAILABLE, "the app is in no activity that could show it");
        return a;
    }

    // ---- answers ----

    /**
     * Tells the app of a program something, whichever view shows it by now: Android may have made another activity
     * since the app has asked. From any thread.
     */
    static void tell(Program to, String of, byte[] bytes) {
        AppView.main.post(() -> {
            AppView v = AppView.showing(to);
            if (v != null) v.tell(of, bytes);
            else late.computeIfAbsent(to, p -> new ArrayList<>()).add(new Object[] {of, bytes});
        });
    }

    private static boolean tidied;

    /** The view shows the app from now on, which may have gone on without one. */
    void begin() {
        if (!tidied) {
            tidied = true;
            Context app = context().getApplicationContext();
            worker.execute(() -> Copies.tidy(app));
        }
        view.setKeepScreenOn(!awake().isEmpty());
        List<Object[]> all = late.remove(view.program());
        if (all != null) for (Object[] one : all) view.tell((String) one[0], (byte[]) one[1]);
    }

    void tell(String of, byte[] bytes) {
        tell(view.program(), of, bytes);
    }

    interface Job {
        /** Returns the answer. */
        byte[] run() throws IOException;
    }

    /** Works on the answer beside the main thread. */
    void work(String of, String tag, Job job) {
        Program to = view.program();
        worker.execute(() -> tell(to, of, answer(tag, job)));
    }

    /** What the job says, or why there is nothing. */
    private static byte[] answer(String tag, Job job) {
        try {
            return job.run();
        } catch (Answer.Refused e) {
            return Answer.failed(tag, e.reason, e.getMessage());
        } catch (BufferUnderflowException e) {
            return Answer.failed(tag, Answer.INVALID, "the request is cut off");
        } catch (IOException | RuntimeException | OutOfMemoryError e) {
            Log.w("blood", "`" + tag + "` failed", e);
            return Answer.failed(tag, Answer.BROKEN, e.getMessage() != null ? e.getMessage() : e.toString());
        }
    }

    // ---- requests ----

    static boolean takes(String of) {
        return of.equals(SYSTEM) || of.equals(ANDROID) || of.equals(Reads.FILES);
    }

    void ask(String of, byte[] ask) {
        if (of.equals(Reads.FILES)) {
            Program to = view.program();
            Context app = context().getApplicationContext();
            worker.execute(() -> {
                byte[] answer = Reads.answer(app, ask);
                if (answer != null) tell(to, of, answer);
            });
            return;
        }
        Wire in = new Wire(ask);
        int kind;
        String tag;
        try {
            kind = in.u8();
            tag = in.str();
        } catch (BufferUnderflowException e) {
            Log.e("blood", "a request that is not to be read", e);
            return;
        }
        byte[] now = answer(tag, () -> of.equals(SYSTEM) ? system(kind, tag, in, ask) : phone.ask(kind, tag, in));
        if (now != null) tell(of, now);
    }

    /** Returns the answer, or null if it comes later. */
    private byte[] system(int kind, String tag, Wire in, byte[] ask) throws IOException {
        switch (kind) {
            case OPEN: case SAVE: case PICTURES: {
                Helper.of(activity()).start(view, kind == PICTURES ? Pick.pictures(in.u32()) : kind == OPEN ? Pick.open(in) : Pick.save(in), SYSTEM, ask, null);
                return null;
            }
            case OPEN_PATH: return openPath(tag, in.str());
            case REVEAL: case TRASH: throw none("Android has no file manager for the files of an app: share them instead");
            case OPEN_URL: return openUrl(tag, in.str());
            case ALERT: return dialogs.alert(tag, in);
            case COPY: case COPY_IMAGE: case COPY_FILES: case COPY_DATA: case PASTE: case PASTE_IMAGE: case PASTE_FILES: case PASTE_DATA: case HAS_TEXT: case HAS_IMAGE:
                return clipboard(kind, tag, in);
            case NOTIFY: return Notices.show(context(), ask);
            case WITHDRAW: Notices.withdraw(context(), tag); return Answer.done(tag);
            case WITHDRAW_ALL: Notices.withdrawAll(context()); return Answer.done(tag);
            case BADGE: Notices.badge(context(), in.u32()); return Answer.done(tag);
            case MAY_NOTIFY: {
                if (!in.flag() || !Newer.has(33) || !Notices.permission(context(), Actions.activity(context())).equals(Permissions.DEFAULT)) return mayNotify(tag);
                Helper.of(activity()).allow(view, new String[] {Notices.PERMISSION}, SYSTEM, ask);
                return null;
            }
            case KEEP_AWAKE: return awake(tag, in);
            case LET_SLEEP: awake().remove(tag); view.setKeepScreenOn(!awake().isEmpty()); return Answer.done(tag);
            case WINDOW: {
                if (in.flag()) {
                    if (view.hasWindowFocus()) return Answer.done(tag);
                    throw none("Android lets no app come to the front by itself: show a notification");
                }
                activity().moveTaskToBack(true);
                return Answer.done(tag);
            }
            case SHARE: return sharing.share(tag, in, ask);
            case PERFORM: return perform(tag, in.str());
            case PUSH: throw none("what servers send comes through a service of its maker's on Android: put its library into the app, and presses on its notifications come as `Pushed`");
            default: throw none("Android has no such thing");
        }
    }

    static Answer.Refused none(String why) {
        return new Answer.Refused(Answer.UNAVAILABLE, why);
    }

    /** What an activity that was started for the app has answered. */
    void came(String of, byte[] ask, String file, int result, Intent data) {
        Wire in = new Wire(ask);
        int kind = in.u8();
        String tag = in.str();
        if (of.equals(ANDROID)) {
            work(of, tag, () -> phone.came(tag, in, file, result, data));
        } else if (kind == SHARE) {
            sharing.ended(tag);
        } else {
            work(of, tag, () -> kind == PICTURES ? Pick.pictures(context(), tag, in, result, data) : kind == OPEN ? Pick.opened(context(), tag, in, result, data) : Pick.saving(this, tag, in, result, data));
        }
    }

    /** The user has answered what they allow. */
    void allowed(String of, byte[] ask) {
        Wire in = new Wire(ask);
        in.u8();
        String tag = in.str();
        tell(of, of.equals(ANDROID) ? phone.states(tag, in) : mayNotify(tag));
    }

    private byte[] mayNotify(String tag) {
        return new Answer(Answer.MAY_NOTIFY, tag).text(Notices.permission(context(), Actions.activity(context()))).bytes();
    }

    /** The view goes. Its app may go on in another one. */
    void close() {
        dialogs.close();
    }

    // ---- small ones ----

    /** Starts an activity of another app. */
    private void start(Intent intent, String missing) {
        Activity a = Actions.activity(context());
        if (a == null) intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
        try {
            (a != null ? a : context()).startActivity(intent);
        } catch (ActivityNotFoundException e) {
            throw new Answer.Refused(Answer.MISSING, missing);
        } catch (SecurityException e) {
            throw new Answer.Refused(Answer.DENIED, "Android does not let the app do that: " + e.getMessage());
        }
    }

    /** Schemes that run code or name what belongs to the app: `appdata.admit_open_url` in Blood refuses the same. */
    private static final Set<String> NEVER = new HashSet<>(Arrays.asList("javascript", "vbscript", "data", "blob", "file", "about", "asset", "content", "intent", "android-app"));

    private byte[] openUrl(String tag, String address) {
        Uri uri = Uri.parse(address).normalizeScheme();
        if (uri.getScheme() == null || uri.getScheme().length() < 2) throw new Answer.Refused(Answer.INVALID, "`" + address + "` is no URL");
        if (NEVER.contains(uri.getScheme())) throw new Answer.Refused(Answer.INVALID, "`" + uri.getScheme() + ":` URLs are not opened");
        start(new Intent(Intent.ACTION_VIEW, uri), "no app opens `" + address + "`");
        return Answer.done(tag);
    }

    /** The address of a file of the app for another one. */
    static Uri uriOf(Context context, String path) {
        File file = new File(path);
        if (!file.isFile()) throw new Answer.Refused(Answer.MISSING, "`" + path + "` is no file");
        Uri uri = FilesProvider.uriOf(context, file);
        if (uri == null) throw new Answer.Refused(Answer.INVALID, "`" + path + "` does not lie in a folder of the app, and other apps get only what does");
        return uri;
    }

    private byte[] openPath(String tag, String path) {
        Uri uri = uriOf(context(), path);
        Intent view = new Intent(Intent.ACTION_VIEW).setDataAndType(uri, FilesProvider.typeOf(path)).addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
        start(view, "no app opens files like `" + path + "`");
        return Answer.done(tag);
    }

    /** Why the screen stays on, for each app. */
    private static final Map<Program, Set<String>> awake = new WeakHashMap<>();

    private Set<String> awake() {
        return awake.computeIfAbsent(view.program(), p -> new HashSet<>());
    }

    private byte[] awake(String tag, Wire in) {
        in.str();
        in.flag();
        if (!in.flag()) throw none("on Android an app keeps the screen on or nothing: for work without the screen use a service of Android's");
        awake().add(tag);
        view.setKeepScreenOn(true);
        return Answer.done(tag);
    }

    private byte[] perform(String tag, String role) {
        int id = role.equals("cut") ? android.R.id.cut : role.equals("copy") ? android.R.id.copy : role.equals("paste") ? android.R.id.paste
                : role.equals("selectAll") ? android.R.id.selectAll : 0;
        if (id == 0) throw none("Android has no such command");
        android.view.View f = view.findFocus();
        NodeView n = NodeView.of(f);
        if (f instanceof android.widget.TextView && ((android.widget.TextView) f).onTextContextMenuItem(id)) return Answer.done(tag);
        if (n == null || !n.types()) throw new Answer.Refused(Answer.MISSING, "nothing here does that now");
        if (id == android.R.id.paste) view.paste(n); else view.pressKey(n, id == android.R.id.cut ? "x" : id == android.R.id.copy ? "c" : "a", Wire.CTRL);
        return Answer.done(tag);
    }

    private byte[] clipboard(int kind, String tag, Wire in) throws IOException {
        Clips c = new Clips(view);
        switch (kind) {
            case COPY: c.copy(in.str(), in.maybe()); return Answer.done(tag);
            case COPY_IMAGE: c.copyImage(in.bytes()); return Answer.done(tag);
            case COPY_FILES: c.copyFiles(in.texts()); return Answer.done(tag);
            case COPY_DATA: c.copyData(in); return Answer.done(tag);
            case HAS_TEXT: return new Answer(Answer.HAS, tag).flag(c.has("text/*")).bytes();
            case HAS_IMAGE: return new Answer(Answer.HAS, tag).flag(c.has("image/*")).bytes();
            default: break;
        }
        // Reading may ask another app for it.
        Clips.Read now = c.read();
        String type = kind == PASTE_DATA ? in.str() : "";
        work(SYSTEM, tag, () -> kind == PASTE ? now.text(tag) : kind == PASTE_IMAGE ? now.image(tag) : kind == PASTE_FILES ? now.files(tag) : now.data(tag, type));
        return null;
    }
}
