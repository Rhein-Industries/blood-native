package blood.host;

import android.content.Context;
import java.io.File;
import java.util.TimeZone;

/** An app compiled from Blood into a library that exports {@code bn_app_start} and its like. */
public final class NativeProgram implements Program {
    private long app;

    /**
     * Starts the app of a library that is already loaded. Call everything on one thread.
     *
     * @param saved what {@link #save} returned in an earlier process, or null
     * @throws Trap if the app stops before it has started
     */
    public NativeProgram(byte[] saved) {
        app = start(saved != null ? saved : new byte[0]);
    }

    /**
     * Loads {@code lib<library>.so} and starts its app, which keeps its files where Android has a place
     * for this app's: see {@link #setFolders}.
     */
    public static NativeProgram load(Context context, String library, byte[] saved) {
        System.loadLibrary(library);
        setFolders(context.getFilesDir(), context.getCacheDir());
        return new NativeProgram(saved);
    }

    /**
     * Tells the libraries of this process where to keep what they must not lose and what they can make
     * again. They find it in the environment, as on a Linux desktop: {@code HOME} and
     * {@code XDG_DATA_HOME} are {@code data}, {@code XDG_CACHE_HOME} and {@code TMPDIR} are {@code cache},
     * and {@code TZ} is the name of the time zone. Call it after a library was loaded and before
     * its app starts.
     */
    public static void setFolders(File data, File cache) {
        setEnvironment(new String[] {"HOME", data.getPath(), "XDG_DATA_HOME", data.getPath(), "XDG_CACHE_HOME", cache.getPath(),
                "TMPDIR", cache.getPath(), "TZ", TimeZone.getDefault().getID()});
    }

    @Override public double step(Screen screen, byte[] event, double now) {
        if (app == 0) return FOREVER;
        return step(app, screen, event, now);
    }

    @Override public double recover(Screen screen, String why, double now) {
        if (app == 0) return OVER;
        Events one = new Events();
        one.push(Events.FAILED, 0, now, 0, 0, 0, 0, 0, 0, why != null ? why : "");
        return step(app, screen, one.next(), now);
    }

    @Override public byte[] save() {
        return app == 0 ? null : save(app);
    }

    @Override public void stop() {
        if (app != 0) stop(app);
        app = 0;
    }

    /** The handle of the app, for libraries with exports of their own. */
    public long handle() {
        return app;
    }

    private static native void setEnvironment(String[] namesAndValues);
    private static native long start(byte[] saved);
    private static native double step(long app, Screen screen, byte[] event, double now);
    private static native byte[] save(long app);
    private static native void stop(long app);
}
