package blood.host;

/** Hears of bugs in the app of an {@link AppView}. */
public interface TrapListener {
    /**
     * Called on the main thread after a trap. The app usually goes on as it was before the event that led
     * to it, and this is for a report. If it cannot, {@link AppView#hasStopped} is true: the view goes on to
     * show what it showed last and does nothing else. {@link AppView#show} starts another program in it.
     *
     * @param why a {@link Trap} for a bug in the app, or what the host itself failed with
     */
    void onTrap(AppView view, RuntimeException why);
}
