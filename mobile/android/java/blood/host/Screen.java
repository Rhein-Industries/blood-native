package blood.host;

/** What a {@link Program} calls while it works off an event. */
public interface Screen {
    /**
     * Carries out one buffer of the wire format, or as much of it as can be read. Returns whether
     * that was all.
     */
    boolean apply(byte[] ops);

    /**
     * The size of content that Android draws, in points: width, height and baseline.
     *
     * @param kind the kind of node, 1 text, 2 image, 4 input, 6 control
     * @param width the width it will get, or negative if that is not known yet
     * @param height the height it will get, or negative
     * @param room the width it may take up at most
     */
    double[] measure(int kind, byte[] content, double width, double height, double room);

    /** Asks for an event before the next frame is drawn. */
    void wantFrame();

    /** The app did something with the event it was called for, so nobody else has to. */
    void used();

    /** The app sends {@code bytes} to whoever goes by the name {@code of}. */
    void post(String of, byte[] bytes);

    /** Whether the app draws behind the bars of the system and hears how much they cover, or stays clear of them. */
    void behindBars(boolean on);

    /** The app is done. */
    void quit();
}
