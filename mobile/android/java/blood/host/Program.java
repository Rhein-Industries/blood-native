package blood.host;

/** An app: it takes events and answers each with what to change on the {@link Screen}. */
public interface Program {
    /** Returned by {@link #step} when nothing is due. */
    double FOREVER = -1;

    /**
     * Works off one event and calls back into {@code screen} before it returns.
     *
     * @param event an encoded event, or no bytes if only time has passed
     * @param now milliseconds on a clock that never goes back
     * @return in how many milliseconds to call again, or a negative number to wait for an event
     */
    double step(Screen screen, byte[] event, double now);

    /** The state to start the app with after Android has ended its process, or null if it keeps none. */
    byte[] save();

    /** Ends the app. Nothing else may be called afterwards. */
    void stop();
}
