package blood.host;

/** An app: it takes events and answers each with what to change on the {@link Screen}. */
public interface Program {
    /** Returned by {@link #step} when nothing is due. */
    double FOREVER = -1;
    /** Returned by {@link #recover} when the app is over. */
    double OVER = -2;

    /**
     * Works off one event and calls back into {@code screen} before it returns.
     *
     * @param event an encoded event, or no bytes if only time has passed
     * @param now milliseconds on a clock that never goes back
     * @return in how many milliseconds to call again, or a negative number to wait for an event
     */
    double step(Screen screen, byte[] event, double now);

    /**
     * Brings the app back after {@link #step} has thrown a {@link Trap}: as it was before that event, on a
     * {@code screen} that shows nothing. Returns what {@code step} does, or {@link #OVER}; it may throw as
     * well.
     *
     * @param why the message of the trap, which the app is told
     */
    default double recover(Screen screen, String why, double now) {
        return OVER;
    }

    /** The state to start the app with after Android has ended its process, or null if it keeps none. */
    byte[] save();

    /** Ends the app. Nothing else may be called afterwards. */
    void stop();
}
