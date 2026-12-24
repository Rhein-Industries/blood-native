// Ported from nsh crates/nsh-platform-android/java/com/longbridge/nsh/SafeInsets.java (Apache-2.0,
// Copyright 2026 Longbridge), changed.
package blood.host;

import android.graphics.Rect;
import android.view.DisplayCutout;
import android.view.View;
import android.view.WindowInsets;

/** What the system covers of a view, in pixels. */
final class SafeArea {
    /** Bars and cutouts on each side. */
    final Rect bars = new Rect();
    /** How far the keyboard reaches up from the lower edge, over the bar behind it, or 0. */
    int keyboard;

    SafeArea() {}

    /** @param insets those of the window, or null if they are not known yet */
    static SafeArea of(View view, WindowInsets insets) {
        SafeArea s = new SafeArea();
        if (insets == null) return s;
        if (Newer.has(30)) {
            s.keyboard = Newer.bars(insets, s.bars);
        } else {
            WindowInsets root = view.getRootWindowInsets();
            older(insets, root != null ? root : insets, s);
        }
        DisplayCutout c = insets.getDisplayCutout();
        if (c != null) s.bars.set(Math.max(s.bars.left, c.getSafeInsetLeft()), Math.max(s.bars.top, c.getSafeInsetTop()), Math.max(s.bars.right, c.getSafeInsetRight()), Math.max(s.bars.bottom, c.getSafeInsetBottom()));
        // A view in the middle of the window is only covered as far as they reach into it.
        View root = view.getRootView();
        int[] at = new int[2];
        view.getLocationInWindow(at);
        int below = Math.max(0, root.getHeight() - at[1] - view.getHeight());
        s.bars.left = Math.max(0, s.bars.left - at[0]);
        s.bars.top = Math.max(0, s.bars.top - at[1]);
        s.bars.right = Math.max(0, s.bars.right - Math.max(0, root.getWidth() - at[0] - view.getWidth()));
        s.bars.bottom = Math.max(0, s.bars.bottom - below);
        s.keyboard = Math.max(0, s.keyboard - below);
        return s;
    }

    /**
     * Before Android 11 the keyboard counts as a bar at the bottom. The height that the bar itself
     * always has tells the two apart, and only the insets of the window still know it.
     */
    @SuppressWarnings("deprecation")
    static SafeArea older(WindowInsets insets, WindowInsets root, SafeArea s) {
        int bottom = insets.getSystemWindowInsetBottom(), bar = root.getStableInsetBottom();
        DisplayCutout c = root.getDisplayCutout();
        s.bars.set(insets.getSystemWindowInsetLeft(), insets.getSystemWindowInsetTop(), insets.getSystemWindowInsetRight(), Math.min(bottom, bar));
        // A window without a bar gets the height of a cutout there.
        if (bottom > Math.max(bar, c != null ? c.getSafeInsetBottom() : 0)) s.keyboard = bottom;
        return s;
    }

    /** What all of it covers on each side. */
    Rect all() {
        return new Rect(bars.left, bars.top, bars.right, Math.max(bars.bottom, keyboard));
    }
}
