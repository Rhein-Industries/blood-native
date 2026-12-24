// Ported from nsh crates/nsh-platform-android/java/com/longbridge/nsh/A11yChanges.java (Apache-2.0,
// Copyright 2026 Longbridge), changed.
package blood.host;

import java.util.Locale;

/** What a screen reader says about the state of a node, in the words of the user's language where they are known. */
final class States {
    private static final String[] EN = {"checked", "not checked", "mixed", "on", "off", "expanded", "collapsed"};
    private static final String[] ZH_HANS = {"\u5df2\u9009\u4e2d", "\u672a\u9009\u4e2d", "\u90e8\u5206\u9009\u4e2d", "\u5f00", "\u5173", "\u5df2\u5c55\u5f00", "\u5df2\u6536\u8d77"};
    private static final String[] ZH_HANT = {"\u5df2\u9078\u53d6", "\u672a\u9078\u53d6", "\u90e8\u5206\u9078\u53d6", "\u958b\u555f", "\u95dc\u9589", "\u5df2\u5c55\u958b", "\u5df2\u6536\u5408"};
    private static final String[] JA = {"\u30c1\u30a7\u30c3\u30af\u3042\u308a", "\u30c1\u30a7\u30c3\u30af\u306a\u3057", "\u4e00\u90e8\u9078\u629e", "\u30aa\u30f3", "\u30aa\u30d5", "\u5c55\u958b", "\u6298\u308a\u305f\u305f\u307f"};
    private static final String[] KO = {"\uc120\ud0dd\ub428", "\uc120\ud0dd \uc548 \ub428", "\uc77c\ubd80 \uc120\ud0dd\ub428", "\ucf2c", "\ub054", "\ud3bc\uccd0\uc9d0", "\uc811\ud798"};
    private static final int CHECKED = 0, NOT_CHECKED = 1, MIXED = 2, ON = 3, OFF = 4, EXPANDED = 5, COLLAPSED = 6;

    private States() {}

    private static String[] words(Locale locale) {
        switch (locale.getLanguage()) {
            case "zh": {
                String script = locale.getScript(), region = locale.getCountry();
                boolean old = script.equals("Hant") || !script.equals("Hans") && (region.equals("TW") || region.equals("HK") || region.equals("MO"));
                return old ? ZH_HANT : ZH_HANS;
            }
            case "ja": return JA;
            case "ko": return KO;
            default: return EN;
        }
    }

    /**
     * The state in words, or null if a screen reader finds them itself: it says whether a node is
     * checked, but not beside other words.
     *
     * @param checked 0 for neither, 1 for no, 2 for yes, 3 for partly
     * @param expanded 0 for neither, 1 for no, 2 for yes
     * @param turns whether it is on or off, and not checked or not
     */
    static String describe(int checked, int expanded, String value, boolean turns, Locale locale) {
        String[] w = words(locale);
        StringBuilder all = new StringBuilder();
        if (checked == 3) add(all, w[MIXED]);
        else if (checked != 0 && (expanded != 0 || !value.isEmpty())) add(all, checked == 2 ? w[turns ? ON : CHECKED] : w[turns ? OFF : NOT_CHECKED]);
        if (expanded != 0) add(all, w[expanded == 2 ? EXPANDED : COLLAPSED]);
        if (!value.isEmpty()) add(all, value);
        return all.length() > 0 ? all.toString() : null;
    }

    private static void add(StringBuilder all, String part) {
        if (all.length() > 0) all.append(", ");
        all.append(part);
    }
}
