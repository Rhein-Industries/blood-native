package blood.host;

import android.app.Activity;
import android.content.ActivityNotFoundException;
import android.content.ClipData;
import android.content.ClipboardManager;
import android.content.Context;
import android.content.ContextWrapper;
import android.content.Intent;
import android.content.pm.ActivityInfo;
import android.net.Uri;
import android.provider.Settings;
import android.view.HapticFeedbackConstants;
import android.view.View;

/** What an app may ask of the system. */
final class Actions {
    private Actions() {}

    static Activity activity(Context context) {
        for (Context c = context; c instanceof ContextWrapper; c = ((ContextWrapper) c).getBaseContext()) {
            if (c instanceof Activity) return (Activity) c;
        }
        return null;
    }

    static void title(Context context, String title) {
        Activity a = activity(context);
        if (a != null) a.setTitle(title);
    }

    /** @param html the same with its look, or null */
    static void copy(Context context, String text, String html) {
        ClipboardManager board = context.getSystemService(ClipboardManager.class);
        try {
            if (board != null) board.setPrimaryClip(html != null ? ClipData.newHtmlText("", text, html) : ClipData.newPlainText("", text));
        } catch (RuntimeException e) {
            // It goes to the system in one piece of about a megabyte at most.
            android.util.Log.w("blood", "the clipboard did not take a text", e);
        }
    }

    /** The text of the clipboard, or an empty one. */
    static String pasted(Context context) {
        ClipboardManager board = context.getSystemService(ClipboardManager.class);
        ClipData all = board != null ? board.getPrimaryClip() : null;
        CharSequence text = all != null && all.getItemCount() > 0 ? all.getItemAt(0).coerceToText(context) : null;
        return text != null ? text.toString() : "";
    }

    /** Opens an address in the app that is made for it. Nothing happens if there is none. */
    static void openUrl(Context context, String url) {
        Intent intent = new Intent(Intent.ACTION_VIEW, Uri.parse(url).normalizeScheme());
        Activity a = activity(context);
        if (a == null) intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
        try {
            (a != null ? a : context).startActivity(intent);
        } catch (ActivityNotFoundException | SecurityException | android.os.FileUriExposedException e) {
            android.util.Log.w("blood", "nothing opens " + url, e);
        }
    }

    /** Puts the app behind the others. */
    static void minimize(Context context) {
        Activity a = activity(context);
        if (a != null) a.moveTaskToBack(true);
    }

    static void quit(Context context) {
        Activity a = activity(context);
        if (a != null) a.finish();
    }

    /** Hides or shows the bars of the system. */
    @SuppressWarnings("deprecation")
    static void fullscreen(View view, boolean on) {
        Activity a = activity(view.getContext());
        if (a == null) return;
        if (Newer.has(30)) {
            Newer.fullscreen(a.getWindow(), on);
        } else {
            int hidden = View.SYSTEM_UI_FLAG_FULLSCREEN | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY;
            View decor = a.getWindow().getDecorView();
            int now = decor.getSystemUiVisibility();
            decor.setSystemUiVisibility(on ? now | hidden : now & ~hidden);
        }
    }

    /**
     * Picks dark or light symbols for the bars of the system, to stand out from what is behind them.
     *
     * @param text what the app says of it itself: 1 light ones, 2 dark ones, 0 nothing
     */
    @SuppressWarnings("deprecation")
    static void barsOver(Context context, int color, int text) {
        Activity a = activity(context);
        if (a == null) return;
        boolean light = text != 0 ? text == 2 : android.graphics.Color.luminance(color) > 0.4f;
        if (Newer.has(30)) {
            Newer.barsOnLight(a.getWindow(), light);
        } else {
            View decor = a.getWindow().getDecorView();
            int both = View.SYSTEM_UI_FLAG_LIGHT_STATUS_BAR | View.SYSTEM_UI_FLAG_LIGHT_NAVIGATION_BAR;
            int now = decor.getSystemUiVisibility();
            decor.setSystemUiVisibility(light ? now | both : now & ~both);
        }
    }

    /** Hides or shows the bar at the top alone. */
    @SuppressWarnings("deprecation")
    static void statusBar(View view, boolean hidden) {
        Activity a = activity(view.getContext());
        if (a == null) return;
        if (Newer.has(30)) {
            Newer.statusBar(a.getWindow(), !hidden);
        } else {
            View decor = a.getWindow().getDecorView();
            int now = decor.getSystemUiVisibility();
            decor.setSystemUiVisibility(hidden ? now | View.SYSTEM_UI_FLAG_FULLSCREEN : now & ~View.SYSTEM_UI_FLAG_FULLSCREEN);
        }
    }

    /** A short tap that the hand feels, by its number in the wire format. The user can turn them off in the system. */
    static void tap(View view, int kind) {
        int[] taps = {Newer.has(34) ? HapticFeedbackConstants.SEGMENT_TICK : HapticFeedbackConstants.CLOCK_TICK, HapticFeedbackConstants.KEYBOARD_TAP,
                HapticFeedbackConstants.VIRTUAL_KEY, HapticFeedbackConstants.LONG_PRESS, HapticFeedbackConstants.CLOCK_TICK, HapticFeedbackConstants.CONTEXT_CLICK,
                Newer.has(30) ? HapticFeedbackConstants.CONFIRM : HapticFeedbackConstants.VIRTUAL_KEY,
                // Android has none for a warning.
                HapticFeedbackConstants.LONG_PRESS, Newer.has(30) ? HapticFeedbackConstants.REJECT : HapticFeedbackConstants.LONG_PRESS};
        if (kind < taps.length) view.performHapticFeedback(taps[kind]);
    }

    private static final int UP = 1, DOWN = 2, LEFT = 4, RIGHT = 8;

    /** Lets the screen turn only some ways: where the top of the device may be. Those with two sides go by the user's own lock. */
    static void orientations(Context context, int ways) {
        Activity a = activity(context);
        if (a == null) return;
        int o;
        if (ways == 0) o = ActivityInfo.SCREEN_ORIENTATION_UNSPECIFIED;
        else if ((ways & (UP | DOWN)) != 0 && (ways & (LEFT | RIGHT)) != 0) o = ways == 15 ? ActivityInfo.SCREEN_ORIENTATION_FULL_USER : ActivityInfo.SCREEN_ORIENTATION_USER;
        else if (ways == (UP | DOWN)) o = ActivityInfo.SCREEN_ORIENTATION_USER_PORTRAIT;
        else if (ways == UP) o = ActivityInfo.SCREEN_ORIENTATION_PORTRAIT;
        else if (ways == DOWN) o = ActivityInfo.SCREEN_ORIENTATION_REVERSE_PORTRAIT;
        else if (ways == (LEFT | RIGHT)) o = ActivityInfo.SCREEN_ORIENTATION_USER_LANDSCAPE;
        else o = ways == LEFT ? ActivityInfo.SCREEN_ORIENTATION_LANDSCAPE : ActivityInfo.SCREEN_ORIENTATION_REVERSE_LANDSCAPE;
        a.setRequestedOrientation(o);
    }

    /** Opens the page of this app in the settings of the system. */
    static void appSettings(Context context) {
        Intent page = new Intent(Settings.ACTION_APPLICATION_DETAILS_SETTINGS, Uri.fromParts("package", context.getPackageName(), null));
        Activity a = activity(context);
        if (a == null) page.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
        try {
            (a != null ? a : context).startActivity(page);
        } catch (ActivityNotFoundException e) {
            android.util.Log.w("blood", "the system has no settings for apps", e);
        }
    }
}
