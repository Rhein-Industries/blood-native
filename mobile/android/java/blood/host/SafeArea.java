// Ported from nsh crates/nsh-platform-android/java/com/longbridge/nsh/SafeInsets.java (Apache-2.0,
// Copyright 2026 Longbridge), changed.
package blood.host;

import android.graphics.Rect;
import android.view.DisplayCutout;
import android.view.View;
import android.view.WindowInsets;

/** The part of a view that nothing of the system covers. */
final class SafeArea {
    private SafeArea() {}

    /**
     * How much bars, cutouts and the keyboard cover of the view, on each side in pixels.
     *
     * @param insets those of the window
     */
    static Rect covered(View view, WindowInsets insets) {
        Rect in = insets != null ? of(insets) : new Rect();
        // A view in the middle of the window is only covered as far as they reach into it.
        View root = view.getRootView();
        int[] at = new int[2];
        view.getLocationInWindow(at);
        in.left = Math.max(0, in.left - at[0]);
        in.top = Math.max(0, in.top - at[1]);
        in.right = Math.max(0, in.right - Math.max(0, root.getWidth() - at[0] - view.getWidth()));
        in.bottom = Math.max(0, in.bottom - Math.max(0, root.getHeight() - at[1] - view.getHeight()));
        return in;
    }

    @SuppressWarnings("deprecation")
    private static Rect of(WindowInsets insets) {
        // Before Android 11 the keyboard counts as a bar at the bottom.
        Rect in = Newer.has(30) ? Newer.covered(insets) : new Rect(insets.getSystemWindowInsetLeft(), insets.getSystemWindowInsetTop(), insets.getSystemWindowInsetRight(), insets.getSystemWindowInsetBottom());
        DisplayCutout c = insets.getDisplayCutout();
        if (c != null) {
            in.set(Math.max(in.left, c.getSafeInsetLeft()), Math.max(in.top, c.getSafeInsetTop()), Math.max(in.right, c.getSafeInsetRight()), Math.max(in.bottom, c.getSafeInsetBottom()));
        }
        return in;
    }
}
