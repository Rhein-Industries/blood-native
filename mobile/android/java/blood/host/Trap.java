package blood.host;

/**
 * The app has stopped with a trap: a bug, such as an index that is too large. Its state is lost. The
 * message is that of the trap, with the place in the source where the library knows it.
 */
public final class Trap extends RuntimeException {
    private static final long serialVersionUID = 1;

    /** @param message what went wrong */
    public Trap(String message) {
        super(message);
    }
}
