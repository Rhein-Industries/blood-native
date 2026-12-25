package blood.host;

import android.content.BroadcastReceiver;
import android.content.ComponentName;
import android.content.Context;
import android.content.Intent;

/**
 * Hears what Android sends to the app itself: that a notification is due or was swiped away, that the device has
 * started, and which app was chosen to share with. The manifest of this library declares it, and no other app reaches
 * it.
 */
public final class Broadcasts extends BroadcastReceiver {
    static final String DUE = "blood.host.DUE", CLOSED = "blood.host.CLOSED", CHOSEN = "blood.host.CHOSEN", TAG = "tag";

    @SuppressWarnings("deprecation")
    @Override public void onReceive(Context context, Intent intent) {
        String action = intent.getAction(), tag = intent.getStringExtra(TAG);
        if (Intent.ACTION_BOOT_COMPLETED.equals(action)) {
            Notices.planAll(context);
        } else if (tag == null) {
            return;
        } else if (DUE.equals(action)) {
            Notices.due(context, tag);
        } else if (CLOSED.equals(action)) {
            AppView.tellAll(Services.SYSTEM, new Answer(Answer.NOTICE_CLOSED, tag).bytes());
        } else if (CHOSEN.equals(action)) {
            ComponentName by = intent.getParcelableExtra(Intent.EXTRA_CHOSEN_COMPONENT);
            if (by == null && Newer.has(35)) by = Newer.chosen(intent);
            Sharing.chosen(tag, by != null ? by.getPackageName() : "");
        }
    }
}
