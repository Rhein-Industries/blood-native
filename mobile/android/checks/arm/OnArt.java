package blood.host;

import java.io.File;
import java.nio.charset.StandardCharsets;

/**
 * Loads the library for arm64 into Android's own runtime and has its apps work, without a screen: see
 * {@code arm.sh}. Views are not made here, as that takes a whole system.
 */
public final class OnArt implements Screen {
    private int updates, measured, frames;
    private long bytes;
    private double now = 1000;

    @Override public boolean apply(byte[] ops) {
        // Goes through all operations, as the view does.
        Wire in = new Wire(ops);
        check(in.u32() == Wire.VERSION, "the version of the wire format");
        while (in.u8() != Wire.END) in.part();
        check(!in.more(), "an update ends where it says");
        updates++;
        bytes += ops.length;
        return true;
    }

    @Override public double[] measure(int kind, byte[] content, double width, double height, double room) {
        measured++;
        double w = width >= 0 ? width : Math.min(room, content.length), h = height >= 0 ? height : 20;
        return new double[] {w, h, 15};
    }

    @Override public void wantFrame() { frames++; }
    @Override public void used() {}
    @Override public void post(String of, byte[] bytes) {}
    @Override public void behindBars(boolean on) {}
    @Override public void quit() {}

    private static void check(boolean ok, String what) {
        if (!ok) throw new AssertionError(what);
    }

    private double send(Program p, int kind, long id, double a, double b, double c, double d, int mods, int code, String text) {
        Events one = new Events();
        one.push(kind, id, now, a, b, c, d, mods, code, text);
        now += 16;
        return p.step(this, one.next(), now);
    }

    private NativeProgram open(String saved) {
        NativeProgram p = new NativeProgram(saved.getBytes(StandardCharsets.UTF_8));
        send(p, Events.LOCALE, Events.NEW_VIEWS, 0, 0, 0, 0, 0, 0, "de-AT");
        send(p, Events.ENV, 0, 411, 823, 3, 1, Events.IN_FRONT | Events.TOUCH, Events.ANDROID, "");
        return p;
    }

    private double ctrl(Program p, String key) {
        double wait = send(p, Events.KEY, Wire.ROOT, 1, 0, 0, 0, Wire.CTRL, 0, key + Events.BETWEEN + Events.BETWEEN + Events.BETWEEN + key);
        now += 200;
        return wait >= 0 ? p.step(this, new byte[0], now) : wait;
    }

    private static String said(Program p) {
        return new String(p.save(), StandardCharsets.UTF_8).split("\n")[0];
    }

    /** @param args the library, and a folder that may be written to */
    public static void main(String[] args) throws Exception {
        System.load(args[0]);
        File data = new File(args[1], "files"), cache = new File(args[1], "cache");
        data.mkdirs();
        cache.mkdirs();
        NativeProgram.setFolders(data, cache);
        OnArt s = new OnArt();

        // Every page of components, and trees that change at random.
        for (String page : new String[] {"parts prints", "parts pull", "parts sheet", "parts swipe", "parts typed", "parts letter", "parts list", "parts order", "parts menus", "parts nested", "parts keys", "parts gestures", "looks", "rules", ""}) {
            int before = s.updates;
            NativeProgram p = s.open(page);
            check(s.updates > before, "nothing is shown of " + page);
            p.stop();
        }
        NativeProgram trees = s.open("trees 7");
        for (int i = 0; i < 300; i++) s.send(trees, Events.ENV, 0, 300 + i % 50, 800, 3, 1, Events.TOUCH, Events.ANDROID, "");
        trees.stop();
        System.out.println("pages: " + s.updates + " updates, " + s.bytes + " bytes, " + s.measured + " sizes");

        // Files are where the host says.
        NativeProgram told = s.open("parts told");
        s.ctrl(told, "s");
        check(said(told).contains("stored "), "stored: " + said(told));
        check(count(data) > 0, "a file is written in " + data);

        // A trap is an exception, its message is there, and the app goes on as it was, but not for ever.
        for (int i = 1; i <= 4; i++) {
            String why = null;
            try {
                s.ctrl(told, "t");
            } catch (Trap e) {
                why = e.getMessage();
            }
            check(why != null && !why.isEmpty(), "a trap has a message");
            if (i == 1) System.out.println("trap: " + why);
            double wait = told.recover(s, why, s.now);
            check((wait == Program.OVER) == (i == 4), "recovers " + i + ": " + wait);
            check(said(told).contains("stored "), "what the app knew: " + said(told));
        }
        told.stop();
        // Memory that is not given back would show here.
        for (int i = 0; i < 200; i++) s.open("parts told").stop();
        System.out.println("ok");
    }

    private static int count(File folder) {
        int n = 0;
        File[] all = folder.listFiles();
        for (File f : all != null ? all : new File[0]) n += f.isDirectory() ? count(f) : 1;
        return n;
    }
}
