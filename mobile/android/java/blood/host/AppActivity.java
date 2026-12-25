package blood.host;

import android.app.Activity;
import android.content.Intent;
import android.content.pm.ActivityInfo;
import android.content.pm.PackageManager;
import android.graphics.Color;
import android.os.Bundle;
import android.util.Log;
import android.view.Gravity;
import android.view.View;
import android.view.Window;
import android.view.WindowManager;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

/**
 * An app made of a single {@link AppView}. It needs no Java of its own: the manifest names the
 * library in {@code <meta-data android:name="blood.host.library" android:value="..."/>} of the
 * activity, without {@code lib} and {@code .so}. With {@code blood.host.behind_bars} set to
 * {@code true} there, the app draws behind the bars of the system from the start.
 */
public class AppActivity extends Activity {
    private static final String STATE = "blood.host.state", MARKS = "blood.host.marks";

    private static final int MOST = 500_000;

    private AppView view;
    /** What the app last gave to be started with, and nothing if it could not even start with that. */
    private byte[] last;

    /** What outlives this activity while Android makes a new one for another configuration. */
    private static final class Kept {
        final Program program;
        final Bundle marks;

        Kept(Program program, Bundle marks) {
            this.program = program;
            this.marks = marks;
        }
    }

    /** Starts the app, with what its {@link Program#save} gave before or null. */
    protected Program start(byte[] saved) {
        return NativeProgram.load(this, library(), saved);
    }

    private Bundle manifest() {
        try {
            ActivityInfo info = getPackageManager().getActivityInfo(getComponentName(), PackageManager.GET_META_DATA);
            return info.metaData != null ? info.metaData : Bundle.EMPTY;
        } catch (PackageManager.NameNotFoundException e) {
            throw new AssertionError(e);
        }
    }

    private String library() {
        String name = manifest().getString("blood.host.library");
        if (name != null) return name;
        throw new IllegalStateException("the manifest does not name the library of " + getComponentName() + " in blood.host.library");
    }

    @Override protected void onCreate(Bundle saved) {
        requestWindowFeature(Window.FEATURE_NO_TITLE);
        super.onCreate(saved);
        reachBehindBars();
        Kept kept = (Kept) getLastNonConfigurationInstance();
        last = saved != null ? saved.getByteArray(STATE) : null;
        if (kept != null) show(kept.program, kept.marks); else begin(saved != null ? saved.getBundle(MARKS) : null);
        // An activity that Android makes again gets the intent of the first.
        if (saved == null && view != null) view.receive(getIntent());
    }

    /** What comes while the app runs: a link, a file, a notification that was pressed. See {@link AppView#receive}. */
    @Override protected void onNewIntent(Intent intent) {
        super.onNewIntent(intent);
        setIntent(intent);
        if (view != null) view.receive(intent);
    }

    private void begin(Bundle marks) {
        Program program;
        try {
            program = start(last);
        } catch (Trap e) {
            Log.e("blood", "the app cannot start: " + e.getMessage(), e);
            last = null;
            onTrap(e);
            return;
        }
        show(program, marks);
    }

    private void show(Program program, Bundle marks) {
        if (view != null) view.close();
        view = new AppView(this, program);
        view.setAvoidsSystem(!manifest().getBoolean("blood.host.behind_bars"));
        view.setTrapListener((v, why) -> onTrap(why));
        view.restoreMarks(marks);
        setContentView(view);
    }

    /**
     * There is a bug in the app, as {@link TrapListener} says. If the app cannot go on, this shows what went
     * wrong and offers to {@link #startAgain}. Override it to report it, or to show something of your own.
     */
    protected void onTrap(RuntimeException why) {
        if (view != null && !view.hasStopped()) return;
        TextView text = new TextView(this);
        text.setText("This app has stopped.\n\n" + why.getMessage());
        text.setTextIsSelectable(true);
        text.setTextSize(16);
        Button again = new Button(this);
        again.setText("Start again");
        again.setOnClickListener(b -> startAgain());
        LinearLayout all = new LinearLayout(this);
        all.setOrientation(LinearLayout.VERTICAL);
        all.setGravity(Gravity.CENTER);
        int space = Math.round(24 * getResources().getDisplayMetrics().density);
        all.setPadding(space, 3 * space, space, 3 * space);
        all.addView(text);
        all.addView(again, new LinearLayout.LayoutParams(LinearLayout.LayoutParams.WRAP_CONTENT, LinearLayout.LayoutParams.WRAP_CONTENT));
        ScrollView page = new ScrollView(this);
        page.setFillViewport(true);
        page.addView(all);
        setContentView(page);
    }

    /** Starts the app anew, with what it last gave to be kept: that was when it last went out of sight. */
    protected final void startAgain() {
        begin(null);
    }

    /** The view keeps the app clear of the bars and paints what is behind them. */
    @SuppressWarnings("deprecation")
    private void reachBehindBars() {
        Window w = getWindow();
        w.setSoftInputMode(WindowManager.LayoutParams.SOFT_INPUT_ADJUST_RESIZE);
        w.setStatusBarColor(Color.TRANSPARENT);
        w.setNavigationBarColor(Color.TRANSPARENT);
        if (Newer.has(30)) {
            Newer.fitsSystem(w, false);
        } else {
            w.getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_LAYOUT_STABLE | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION);
        }
        w.getAttributes().layoutInDisplayCutoutMode = WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
    }

    /** The view that shows the app, or null if it could not start. */
    public final AppView view() {
        return view;
    }

    @Override protected void onSaveInstanceState(Bundle out) {
        super.onSaveInstanceState(out);
        if (view != null && !view.hasStopped()) {
            try {
                last = view.program().save();
            } catch (Trap e) {
                // Better what it gave before than nothing.
                Log.e("blood", "the app cannot save its state: " + e.getMessage(), e);
            }
            out.putBundle(MARKS, view.saveMarks());
        }
        // Android ends an app that hands over more than about a megabyte.
        if (last != null && last.length > MOST) {
            Log.e("blood", "the app wants to keep " + last.length + " bytes, and Android keeps no more than " + MOST + " for it: nothing is kept");
            last = null;
        }
        out.putByteArray(STATE, last);
    }

    @Override public Object onRetainNonConfigurationInstance() {
        return view != null && !view.hasStopped() ? new Kept(view.program(), view.saveMarks()) : null;
    }

    @Override protected void onDestroy() {
        super.onDestroy();
        if (view == null) return;
        boolean over = view.hasStopped();
        view.close();
        if (over || isChangingConfigurations()) return;
        Phone.forget(this, view.program());
        try {
            view.program().stop();
        } catch (Trap e) {
            Log.e("blood", "the app did not end well: " + e.getMessage(), e);
        }
    }
}
