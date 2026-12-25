// Ported from nsh crates/nsh-platform-android/java/com/longbridge/nsh/{Activities,Permissions}.java (Apache-2.0,
// Copyright 2026 Longbridge), changed.
package blood.host;

import android.app.Activity;
import android.app.Fragment;
import android.app.FragmentManager;
import android.content.ActivityNotFoundException;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.os.Bundle;
import android.util.SparseArray;
import java.util.ArrayList;

/**
 * Stands in an activity without being seen, starts others from there and asks for permissions. Android tells only an
 * activity and what stands in it how that ended, and so whoever puts an {@link AppView} into an activity of their own
 * has nothing to pass on.
 *
 * <p>What was asked is kept as bytes. When Android ends the app while the user takes a picture, it brings back this
 * fragment with all the others, and the app hears of the picture after all.
 *
 * <p>Public because Android makes it. It is not for others.
 */
@SuppressWarnings("deprecation")
public final class Helper extends Fragment {
    private static final String TAG = "blood.host.helper", ASKED = "asked", PERMISSIONS = "permissions";
    /** Codes of others are smaller, as a rule. */
    private static final int FIRST = 0x4b00, LAST = 0x4bff, PERMISSION = 0x4c00;
    /** What each request is kept with: who asked, what, the number of the view, and more that whoever asked needs. */
    private static final String OF = "of", ASK = "ask", VIEW = "view", FILE = "file", NAMES = "names";

    private SparseArray<Bundle> asked = new SparseArray<>();
    /** The first of them is being asked. Android takes one at a time. */
    private ArrayList<Bundle> permissions = new ArrayList<>();
    private int next = FIRST;

    /** The one of an activity, which is made when it is needed first. */
    static Helper of(Activity a) {
        FragmentManager all = a.getFragmentManager();
        // From then on Android starts nothing from it either.
        if (all.isStateSaved()) throw new Answer.Refused(Answer.UNAVAILABLE, "the app is not in front");
        Helper h = (Helper) all.findFragmentByTag(TAG);
        if (h == null) {
            h = new Helper();
            all.beginTransaction().add(h, TAG).commitNow();
        }
        return h;
    }

    @Override public void onCreate(Bundle saved) {
        super.onCreate(saved);
        if (saved == null) return;
        SparseArray<Bundle> all = saved.getSparseParcelableArray(ASKED);
        if (all != null) asked = all;
        ArrayList<Bundle> more = saved.getParcelableArrayList(PERMISSIONS);
        if (more != null) permissions = more;
        for (int i = 0; i < asked.size(); i++) next = Math.max(next, asked.keyAt(i) + 1);
    }

    @Override public void onSaveInstanceState(Bundle out) {
        super.onSaveInstanceState(out);
        out.putSparseParcelableArray(ASKED, asked);
        out.putParcelableArrayList(PERMISSIONS, permissions);
    }

    private static Bundle kept(AppView view, String of, byte[] ask) {
        Bundle b = new Bundle();
        b.putString(OF, of);
        b.putByteArray(ASK, ask);
        b.putInt(VIEW, view.place());
        return b;
    }

    /**
     * Starts an activity, whose result goes to {@link Services#came}.
     *
     * @param of the name that the answer goes by
     * @param ask what {@code came} needs to answer
     * @param file a file that goes with it, or null
     */
    void start(AppView view, Intent intent, String of, byte[] ask, String file) {
        Bundle b = kept(view, of, ask);
        b.putString(FILE, file);
        int code = next > LAST ? FIRST : next;
        next = code + 1;
        asked.put(code, b);
        try {
            startActivityForResult(intent, code);
        } catch (RuntimeException e) {
            asked.remove(code);
            if (e instanceof ActivityNotFoundException) throw new Answer.Refused(Answer.MISSING, "no app does that: " + intent.getAction());
            if (e instanceof SecurityException) throw new Answer.Refused(Answer.DENIED, "Android does not let the app do that: " + e.getMessage());
            throw e;
        }
    }

    @Override public void onActivityResult(int code, int result, Intent data) {
        Bundle b = asked.get(code);
        if (b == null) {
            super.onActivityResult(code, result, data);
            return;
        }
        asked.remove(code);
        Services s = services(b);
        if (s != null) s.came(b.getString(OF), b.getByteArray(ASK), b.getString(FILE), result, data);
    }

    /** Asks the user for these, after what is being asked already. The answer goes to {@link Services#allowed}. */
    void allow(AppView view, String[] names, String of, byte[] ask) {
        Bundle b = kept(view, of, ask);
        b.putStringArray(NAMES, names);
        permissions.add(b);
        if (permissions.size() == 1) askNext();
    }

    private void askNext() {
        if (!permissions.isEmpty()) requestPermissions(permissions.get(0).getStringArray(NAMES), PERMISSION);
    }

    @Override public void onRequestPermissionsResult(int code, String[] names, int[] results) {
        if (code != PERMISSION || permissions.isEmpty()) {
            super.onRequestPermissionsResult(code, names, results);
            return;
        }
        Bundle b = permissions.remove(0);
        Activity a = getActivity();
        for (int i = 0; i < names.length && i < results.length; i++) Permissions.remember(a, names[i], results[i] == PackageManager.PERMISSION_GRANTED);
        Services s = services(b);
        if (s != null) s.allowed(b.getString(OF), b.getByteArray(ASK));
        askNext();
    }

    private Services services(Bundle b) {
        AppView v = AppView.at(getActivity(), b.getInt(VIEW));
        if (v == null) android.util.Log.w("blood", "the app that asked for something is not there any more");
        return v != null ? v.services : null;
    }
}
