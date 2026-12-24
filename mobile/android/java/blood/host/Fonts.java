package blood.host;

import android.content.Context;
import android.content.res.AssetManager;
import android.graphics.Typeface;
import java.util.HashMap;
import java.util.Map;

/**
 * Finds typefaces by family: a file {@code fonts/<family>.ttf} or {@code .otf} among the assets of
 * the app, else a family of the system such as {@code serif} or {@code monospace}.
 */
final class Fonts {
    private static final Map<String, Typeface> families = new HashMap<>();
    private static final Map<String, Typeface> faces = new HashMap<>();

    private Fonts() {}

    /** @param weight from 1 to 1000, or 0 for the regular one */
    static Typeface find(Context context, String family, int weight, boolean italic) {
        int w = weight > 0 ? Math.min(weight, 1000) : 400;
        String key = family + '\n' + w + italic;
        Typeface face = faces.get(key);
        if (face == null) {
            face = Typeface.create(family(context, family), w, italic);
            faces.put(key, face);
        }
        return face;
    }

    private static Typeface family(Context context, String name) {
        if (name.isEmpty()) return Typeface.DEFAULT;
        Typeface face = families.get(name);
        if (face == null) {
            face = asset(context.getAssets(), name);
            if (face == null) face = Typeface.create(name, Typeface.NORMAL);
            families.put(name, face);
        }
        return face;
    }

    private static Typeface asset(AssetManager assets, String name) {
        for (String end : new String[] {".ttf", ".otf"}) {
            try {
                return Typeface.createFromAsset(assets, "fonts/" + name + end);
            } catch (RuntimeException e) {
                // Not there: try the next.
            }
        }
        return null;
    }
}
