// Ported from nsh crates/nsh-platform-android/java/com/longbridge/nsh/NetworkState.java (Apache-2.0,
// Copyright 2026 Longbridge), changed.
package blood.host;

import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.net.ConnectivityManager;
import android.net.NetworkCapabilities;
import android.util.Log;
import java.lang.ref.WeakReference;

/**
 * How the device is connected, in the words of the wire format. Android tells only apps whose manifest has the
 * permission {@code ACCESS_NETWORK_STATE}. The others hear nothing, and take the network as not known.
 */
final class Network extends ConnectivityManager.NetworkCallback {
    /** What the app hears, or null if nothing is known. */
    private String now;
    private final WeakReference<AppView> view;
    private final ConnectivityManager all;
    private NetworkCapabilities last;
    /** The user has Android save data. */
    private final BroadcastReceiver saving = new BroadcastReceiver() {
        @Override public void onReceive(Context context, Intent intent) { heard(last, now == null || !now.startsWith("none")); }
    };

    private Network(AppView view, ConnectivityManager all) {
        this.view = new WeakReference<>(view);
        this.all = all;
    }

    /** Returns null if Android does not say. */
    static Network listen(AppView view) {
        Context context = view.getContext();
        ConnectivityManager all = context.getSystemService(ConnectivityManager.class);
        if (all == null) return null;
        Network n = new Network(view, all);
        try {
            android.net.Network first = all.getActiveNetwork();
            n.now = n.words(first != null ? all.getNetworkCapabilities(first) : null, first != null);
            all.registerDefaultNetworkCallback(n, AppView.main);
        } catch (SecurityException e) {
            Log.i("blood", "the manifest has no permission ACCESS_NETWORK_STATE, so the app does not hear of the network");
            return null;
        } catch (RuntimeException e) {
            // Android gives each app a hundred of them.
            Log.w("blood", "Android does not tell of the network", e);
            return null;
        }
        context.registerReceiver(n.saving, new IntentFilter(ConnectivityManager.ACTION_RESTRICT_BACKGROUND_CHANGED), null, AppView.main);
        return n;
    }

    void stop(Context context) {
        all.unregisterNetworkCallback(this);
        context.unregisterReceiver(saving);
    }

    String now() {
        return now;
    }

    @Override public void onCapabilitiesChanged(android.net.Network network, NetworkCapabilities c) { heard(c, true); }

    @Override public void onLost(android.net.Network network) { heard(null, false); }

    private void heard(NetworkCapabilities c, boolean connected) {
        last = c;
        String words = words(c, connected);
        if (words.equals(now)) return;
        now = words;
        AppView v = view.get();
        if (v != null) v.networkChanged();
    }

    private String words(NetworkCapabilities c, boolean connected) {
        if (!connected) return "none";
        if (c == null) return "other";
        // One over another, as a VPN is, names what is below it as well.
        String kind = c.hasTransport(NetworkCapabilities.TRANSPORT_WIFI) ? "wifi" : c.hasTransport(NetworkCapabilities.TRANSPORT_CELLULAR) ? "cellular"
                : c.hasTransport(NetworkCapabilities.TRANSPORT_ETHERNET) ? "wired" : "other";
        if (c.hasCapability(NetworkCapabilities.NET_CAPABILITY_NOT_METERED)) return kind;
        boolean saves = all.getRestrictBackgroundStatus() == ConnectivityManager.RESTRICT_BACKGROUND_STATUS_ENABLED;
        return kind + " expensive" + (saves ? " constrained" : "");
    }
}
