package blood.host;

import android.content.Context;
import android.os.LocaleList;
import android.provider.Settings;
import java.util.IllformedLocaleException;
import java.util.Locale;
import java.util.TimeZone;

/** The languages, the time zone and the way of counting hours that the user has chosen. */
final class Habits {
    private Habits() {}

    /**
     * The first language with what the user set apart from it, such as {@code de-AT-u-hc-h12}, then
     * the time zone and the other languages, with {@link Events#BETWEEN} between them.
     */
    static String of(Context context, LocaleList languages) {
        StringBuilder all = new StringBuilder(first(context, languages.get(0)).toLanguageTag());
        all.append(Events.BETWEEN).append(TimeZone.getDefault().getID());
        for (int i = 1; i < languages.size(); i++) all.append(Events.BETWEEN).append(languages.get(i).toLanguageTag());
        return all.toString();
    }

    /** From Android 14 on the language itself says how weeks start and what temperatures are in, but not how hours are counted. */
    private static Locale first(Context context, Locale language) {
        // Nothing here means that it goes by the language.
        String hours = Settings.System.getString(context.getContentResolver(), Settings.System.TIME_12_24);
        if (!"12".equals(hours) && !"24".equals(hours)) return language;
        try {
            return new Locale.Builder().setLocale(language).setUnicodeLocaleKeyword("hc", hours.equals("12") ? "h12" : "h23").build();
        } catch (IllformedLocaleException e) {
            return language;
        }
    }
}
