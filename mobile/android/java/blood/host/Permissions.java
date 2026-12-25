// Ported from nsh crates/nsh-platform-android/java/com/longbridge/nsh/Permissions.java (Apache-2.0,
// Copyright 2026 Longbridge), changed.
package blood.host;

import android.app.Activity;
import android.content.Context;
import android.content.SharedPreferences;
import android.content.pm.PackageInfo;
import android.content.pm.PackageManager;
import java.util.HashSet;
import java.util.Set;

/** What the user allows the app to do. */
final class Permissions {
    /** Asking shows Android's question. */
    static final String DEFAULT = "default";
    static final String GRANTED = "granted";
    /** The user said no, and Android asks no more: only the settings change it. */
    static final String DENIED = "denied";
    /** The manifest does not name it, so Android never gives it. */
    static final String UNDECLARED = "undeclared";

    private static final String KEPT = "blood.host.permissions", NO = "denied";

    private Permissions() {}

    /** @param activity the one that asks, or null if there is none */
    static String state(Context context, Activity activity, String name) {
        if (context.checkSelfPermission(name) == PackageManager.PERMISSION_GRANTED) return GRANTED;
        if (!isDeclared(context, name)) return UNDECLARED;
        // After the first no Android asks once more.
        if (activity != null && activity.shouldShowRequestPermissionRationale(name)) return DEFAULT;
        return refused(context).contains(name) ? DENIED : DEFAULT;
    }

    private static boolean isDeclared(Context context, String name) {
        try {
            PackageInfo info = context.getPackageManager().getPackageInfo(context.getPackageName(), PackageManager.GET_PERMISSIONS);
            if (info.requestedPermissions != null) for (String p : info.requestedPermissions) if (p.equals(name)) return true;
        } catch (PackageManager.NameNotFoundException e) {
            // Then it declares nothing.
        }
        return false;
    }

    private static SharedPreferences kept(Context context) {
        return context.getSharedPreferences(KEPT, Context.MODE_PRIVATE);
    }

    private static Set<String> refused(Context context) {
        return kept(context).getStringSet(NO, new HashSet<>());
    }

    /** Android does not tell a question that was never asked from one that it asks no more, so this is kept. */
    static void remember(Activity a, String name, boolean granted) {
        Set<String> all = new HashSet<>(refused(a));
        if (!granted && !a.shouldShowRequestPermissionRationale(name)) all.add(name); else all.remove(name);
        kept(a).edit().putStringSet(NO, all).apply();
    }
}
