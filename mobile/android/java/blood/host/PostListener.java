package blood.host;

/** Takes what the app sends with {@code cx.post(name, bytes)}. */
public interface PostListener {
    /** Called on the main thread. Answer with {@link AppView#tell}, now or later. */
    void onPost(byte[] bytes);
}
