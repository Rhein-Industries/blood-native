package blood.host;

/** Stands in for the real one, which needs a whole Android around it: what {@code host/jni.c} looks for when it is loaded. */
public final class AppView {
    private AppView() {}

    public static void tellAll(String of, byte[] bytes) {}
}
