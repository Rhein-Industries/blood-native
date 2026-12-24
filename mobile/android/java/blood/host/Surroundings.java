// Ported from nsh crates/nsh-platform-android/java/com/longbridge/nsh/NshView.java (Apache-2.0,
// Copyright 2026 Longbridge), changed.
package blood.host;

import android.app.UiModeManager;
import android.content.Context;
import android.content.res.Configuration;
import android.os.Build;
import android.provider.Settings;
import android.view.DisplayCutout;
import android.view.WindowInsets;
import java.util.LinkedHashMap;
import java.util.Locale;
import java.util.Map;
import java.util.TimeZone;

/**
 * What the user has set in the system and what device it is, by the names of the wire format: see
 * {@code BN_EV_FACTS} in {@code desktop/host/bn_wire.h}.
 */
final class Surroundings {
    private Surroundings() {}

    /** All that is known, except for the clock, which never stands still. */
    static Map<String, String> of(AppView view, Configuration config) {
        Context context = view.getContext();
        Map<String, String> all = new LinkedHashMap<>();
        all.put("can", "haptics app-settings announce back");
        all.put("device", device(context, config));
        all.put("version", Build.VERSION.RELEASE);
        all.put("text_scale", String.valueOf(config.fontScale));
        all.put("accent", String.format(Locale.ROOT, "%08x", Integer.rotateLeft(view.units.accent, 8)));
        all.put("screen_reader", view.isSpoken() ? "1" : "0");
        all.put("background", view.isSeen() ? "0" : "1");
        Locale first = config.getLocales().get(0);
        all.put("languages", config.getLocales().toLanguageTags());
        all.put("time_zone", TimeZone.getDefault().getID());
        // Nothing there means that it goes by the language.
        String hours = Settings.System.getString(context.getContentResolver(), Settings.System.TIME_12_24);
        all.put("hours", "12".equals(hours) || "24".equals(hours) ? hours : "");
        // From Android 14 on the user can set these apart from the language, which then carries them.
        all.put("first_weekday", set(first, "fw"));
        String units = set(first, "ms");
        all.put("units", units.equals("ussystem") ? "us" : units.equals("uksystem") ? "uk" : units);
        String warm = set(first, "mu");
        all.put("temperature", warm.startsWith("fahrenhe") ? "fahrenheit" : warm);
        return all;
    }

    private static String set(Locale language, String key) {
        String value = language.getUnicodeLocaleType(key);
        return value != null ? value : "";
    }

    private static String device(Context context, Configuration config) {
        UiModeManager modes = context.getSystemService(UiModeManager.class);
        int kind = modes != null ? modes.getCurrentModeType() : config.uiMode & Configuration.UI_MODE_TYPE_MASK;
        if (kind == Configuration.UI_MODE_TYPE_TELEVISION) return "tv";
        return config.smallestScreenWidthDp >= 600 ? "tablet" : "phone";
    }

    /** Milliseconds since 1970, and by how many minutes the user is ahead of UTC. */
    static String clock() {
        long now = System.currentTimeMillis();
        return now + " " + TimeZone.getDefault().getOffset(now) / 60000;
    }

    /** What a camera covers inside of the view, in points: only an app that draws there has to know. */
    static String covered(AppView view, WindowInsets insets) {
        DisplayCutout c = insets != null ? insets.getDisplayCutout() : null;
        if (c == null) return "";
        int[] at = new int[2];
        view.getLocationInWindow(at);
        float d = view.units.density;
        StringBuilder all = new StringBuilder();
        for (android.graphics.Rect r : c.getBoundingRects()) {
            if (r.isEmpty()) continue;
            all.append(all.length() > 0 ? ";" : "").append("covered ").append((r.left - at[0]) / d).append(' ').append((r.top - at[1]) / d)
                    .append(' ').append(r.width() / d).append(' ').append(r.height() / d);
        }
        return all.toString();
    }
}
