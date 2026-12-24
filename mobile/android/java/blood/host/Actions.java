package blood.host;

import android.app.Activity;
import android.content.ActivityNotFoundException;
import android.content.ClipData;
import android.content.ClipboardManager;
import android.content.Context;
import android.content.ContextWrapper;
import android.content.Intent;
import android.net.Uri;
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

    static void copy(Context context, String text) {
        ClipboardManager board = context.getSystemService(ClipboardManager.class);
        if (board != null) board.setPrimaryClip(ClipData.newPlainText("", text));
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

    /** Picks dark or light symbols for the bars of the system, to stand out from what is behind them. */
    @SuppressWarnings("deprecation")
    static void barsOver(Context context, int color) {
        Activity a = activity(context);
        if (a == null) return;
        boolean light = android.graphics.Color.luminance(color) > 0.4f;
        if (Newer.has(30)) {
            Newer.barsOnLight(a.getWindow(), light);
        } else {
            View decor = a.getWindow().getDecorView();
            int both = View.SYSTEM_UI_FLAG_LIGHT_STATUS_BAR | View.SYSTEM_UI_FLAG_LIGHT_NAVIGATION_BAR;
            int now = decor.getSystemUiVisibility();
            decor.setSystemUiVisibility(light ? now | both : now & ~both);
        }
    }
}
