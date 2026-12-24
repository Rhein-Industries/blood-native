package blood.host;

/** An app compiled from Blood into a library that exports {@code bn_app_start} and its like. */
public final class NativeProgram implements Program {
    private long app;

    /**
     * Starts the app of a library that is already loaded. Call everything on one thread.
     *
     * @param saved what {@link #save} returned in an earlier process, or null
     */
    public NativeProgram(byte[] saved) {
        app = start(saved != null ? saved : new byte[0]);
    }

    /** Loads {@code lib<library>.so} and starts its app. */
    public static NativeProgram load(String library, byte[] saved) {
        System.loadLibrary(library);
        return new NativeProgram(saved);
    }

    @Override public double step(Screen screen, byte[] event, double now) {
        if (app == 0) return FOREVER;
        return step(app, screen, event, now);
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

    private static native long start(byte[] saved);
    private static native double step(long app, Screen screen, byte[] event, double now);
    private static native byte[] save(long app);
    private static native void stop(long app);
}
