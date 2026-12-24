package blood.host;

import android.app.Activity;
import android.content.pm.ActivityInfo;
import android.content.pm.PackageManager;
import android.graphics.Color;
import android.os.Bundle;
import android.view.View;
import android.view.Window;
import android.view.WindowManager;

/**
 * An app made of a single {@link AppView}. It needs no Java of its own: the manifest names the
 * library in {@code <meta-data android:name="blood.host.library" android:value="..."/>} of the
 * activity, without {@code lib} and {@code .so}.
 */
public class AppActivity extends Activity {
    private static final String STATE = "blood.host.state", MARKS = "blood.host.marks";

    private AppView view;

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
        return NativeProgram.load(library(), saved);
    }

    private String library() {
        try {
            ActivityInfo info = getPackageManager().getActivityInfo(getComponentName(), PackageManager.GET_META_DATA);
            String name = info.metaData != null ? info.metaData.getString("blood.host.library") : null;
            if (name != null) return name;
        } catch (PackageManager.NameNotFoundException e) {
            throw new AssertionError(e);
        }
        throw new IllegalStateException("the manifest does not name the library of " + getComponentName() + " in blood.host.library");
    }

    @Override protected void onCreate(Bundle saved) {
        requestWindowFeature(Window.FEATURE_NO_TITLE);
        super.onCreate(saved);
        reachBehindBars();
        Kept kept = (Kept) getLastNonConfigurationInstance();
        Program program = kept != null ? kept.program : start(saved != null ? saved.getByteArray(STATE) : null);
        view = new AppView(this, program);
        view.restoreMarks(kept != null ? kept.marks : saved != null ? saved.getBundle(MARKS) : null);
        setContentView(view);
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

    /** The view that shows the app. */
    public final AppView view() {
        return view;
    }

    @Override protected void onSaveInstanceState(Bundle out) {
        super.onSaveInstanceState(out);
        out.putByteArray(STATE, view.program().save());
        out.putBundle(MARKS, view.saveMarks());
    }

    @Override public Object onRetainNonConfigurationInstance() {
        return new Kept(view.program(), view.saveMarks());
    }

    @Override protected void onDestroy() {
        super.onDestroy();
        view.close();
        if (!isChangingConfigurations()) view.program().stop();
    }
}
