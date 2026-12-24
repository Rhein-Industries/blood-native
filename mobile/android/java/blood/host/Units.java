package blood.host;

import android.content.Context;
import android.content.res.TypedArray;
import android.util.DisplayMetrics;
import android.util.TypedValue;
import android.view.View;

/** Lengths and colors as this device has them now. A new configuration makes new ones. */
final class Units {
    final Context context;
    /** Pixels to a point. */
    final float density;
    private final DisplayMetrics metrics;
    /** The system's text color. */
    final int ink;

    /** @param context has the theme that the widgets are made with */
    Units(Context context) {
        this.context = context;
        metrics = context.getResources().getDisplayMetrics();
        density = metrics.density;
        TypedArray a = context.obtainStyledAttributes(new int[] {android.R.attr.textColorPrimary});
        int color = a.getColor(0, 0xff000000);
        a.recycle();
        ink = color;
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
