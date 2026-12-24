package blood.host;

/** Hears that the app of an {@link AppView} has stopped by itself. */
public interface TrapListener {
    /**
     * Called on the main thread, once. The view goes on to show what it showed last and does nothing
     * else. {@link AppView#show} starts another program in it.
     *
     * @param why a {@link Trap} for a bug in the app, or what the host itself failed with
     */
    void onTrap(AppView view, RuntimeException why);
}
