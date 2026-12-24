package blood.host;

import android.content.Context;
import android.content.res.TypedArray;
import android.graphics.Typeface;
import android.util.DisplayMetrics;
import android.util.LruCache;
import android.util.TypedValue;
import android.view.View;
import java.nio.ByteBuffer;

/** Lengths and colors as this device has them now. A new configuration makes new ones. */
final class Units {
    final Context context;
    /** Pixels to a point. */
    final float density;
    private final DisplayMetrics metrics;
    /** The system's text color. */
    final int ink;
    /** How much bolder than asked for the user wants all text, as a font weight. */
    final int bolder;
    /** Texts laid out with these units, for the content of their nodes. */
    final LruCache<ByteBuffer, TextBlock> texts = new LruCache<>(256);

    /** @param context has the theme that the widgets are made with */
    Units(Context context) {
        this.context = context;
        metrics = context.getResources().getDisplayMetrics();
        density = metrics.density;
        bolder = Newer.has(31) ? Newer.bolder(context.getResources().getConfiguration()) : 0;
        TypedArray a = context.obtainStyledAttributes(new int[] {android.R.attr.textColorPrimary});
        int color = a.getColor(0, 0xff000000);
        a.recycle();
        ink = color;
    }

    /** @param weight from 1 to 1000, or 0 for the regular one */
    Typeface font(String family, int weight, boolean italic) {
        int own = weight > 0 ? weight : 400;
        return Fonts.find(context, family, Math.min(Math.max(own + bolder, 1), 1000), italic);
    }

    float px(float points) {
        return points * density;
    }

    /** A length of text, which grows with the text size that the user chose. */
    float textPx(float points) {
        return TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_SP, points, metrics);
    }

    /** What {@link View#getWidth} and its like have to be. The core has put edges on whole pixels already. */
    int edge(float points) {
        return Math.round(points * density);
    }
}
