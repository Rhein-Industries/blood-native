// Ported from nsh crates/nsh-platform-android/java/com/longbridge/nsh/Notifications.java (Apache-2.0,
// Copyright 2026 Longbridge), changed.
package blood.host;

import android.app.Activity;
import android.app.AlarmManager;
import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.content.ComponentName;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.pm.ApplicationInfo;
import android.content.pm.PackageManager;
import android.graphics.Bitmap;
import android.graphics.ImageDecoder;
import android.graphics.drawable.Icon;
import android.media.AudioAttributes;
import android.net.Uri;
import android.service.notification.StatusBarNotification;
import android.util.Base64;
import android.util.Log;
import java.io.File;
import java.io.IOException;
import java.util.Locale;

/**
 * Notifications of the app, now and for later. The user presses one, and the activity that starts the app gets an
 * intent that says which: {@link Arrivals} reads it.
 *
 * <p>In the manifest {@code <meta-data android:name="blood.host.notice_icon" android:resource="..."/>} of the application
 * names the small picture beside them, of which Android shows only the shape. Without it that is the app's icon.
 */
final class Notices {
    static final String PERMISSION = "android.permission.POST_NOTIFICATIONS";
    /** What a press starts the app with. */
    static final String PRESSED = "blood.host.NOTICE", ID = "blood.host.notice", BUTTON = "blood.host.button";

    private static final String CHANNEL = "blood.host.notices", WITH_SOUND = CHANNEL + ".sound.", SILENT = "blood.host.silent", KEPT = "blood.host.notices", LATER = "later:", COUNT = "count";
    /** All have this number, and a name of their own. */
    private static final int NUMBER = 1;
    /** The most pixels on the longer side of a picture: Android takes only small ones. */
    private static final int LARGEST = 1024;

    private Notices() {}

    private static NotificationManager manager(Context context) {
        return context.getSystemService(NotificationManager.class);
    }

    private static SharedPreferences kept(Context context) {
        return context.getSharedPreferences(KEPT, Context.MODE_PRIVATE);
    }

    /** By the names of {@code appdata.NotificationPermission}. */
    static String permission(Context context, Activity activity) {
        if (Newer.has(33)) {
            String state = Permissions.state(context, activity, PERMISSION);
            if (!state.equals(Permissions.GRANTED)) return state.equals(Permissions.UNDECLARED) ? Permissions.DENIED : state;
        }
        return manager(context).areNotificationsEnabled() ? Permissions.GRANTED : Permissions.DENIED;
    }

    // ---- showing ----

    static byte[] show(Context context, byte[] ask) {
        Wire in = new Wire(ask);
        in.u8();
        String id = in.str();
        if (!permission(context, null).equals(Permissions.GRANTED)) throw new Answer.Refused(Answer.DENIED, "the user has not allowed notifications: ask with `MayNotify`");
        Notice n = new Notice(in);
        if (n.at > System.currentTimeMillis()) {
            kept(context).edit().putString(LATER + id, Base64.encodeToString(ask, Base64.NO_WRAP)).apply();
            plan(context, id, (long) n.at);
        } else {
            forget(context, id);
            show(context, id, n);
        }
        return Answer.done(id);
    }

    private static final class Notice {
        final String title, body, sound, picture;
        final boolean silent;
        final String[] ids, labels;
        final double at;

        Notice(Wire in) {
            title = in.str();
            body = in.str();
            silent = in.flag();
            sound = in.str();
            int n = in.u32();
            ids = new String[n];
            labels = new String[n];
            for (int i = 0; i < n; i++) {
                ids[i] = in.str();
                labels[i] = in.str();
            }
            picture = in.str();
            at = in.f64();
        }
    }

    private static void show(Context context, String id, Notice n) {
        Notification.Builder b = new Notification.Builder(context, channel(context, n.silent ? "" : n.sound));
        // A channel has one sound for all in it. A group that only its head makes a sound for makes none.
        if (n.silent) b.setGroup(SILENT).setGroupAlertBehavior(Notification.GROUP_ALERT_SUMMARY);
        b.setSmallIcon(icon(context)).setContentTitle(n.title).setAutoCancel(true).setShowWhen(true);
        if (!n.body.isEmpty()) b.setContentText(n.body).setStyle(new Notification.BigTextStyle().bigText(n.body));
        Bitmap picture = n.picture.isEmpty() ? null : picture(n.picture);
        if (picture != null) b.setLargeIcon(picture).setStyle(new Notification.BigPictureStyle().bigPicture(picture).bigLargeIcon((Icon) null).setSummaryText(n.body));
        int count = kept(context).getInt(COUNT, 0);
        if (count > 0) b.setNumber(count);
        b.setContentIntent(press(context, id, ""));
        for (int i = 0; i < n.ids.length; i++) b.addAction(new Notification.Action.Builder((Icon) null, n.labels[i], press(context, id, n.ids[i])).build());
        b.setDeleteIntent(own(context, Broadcasts.CLOSED, id));
        manager(context).notify(id, NUMBER, b.build());
    }

    private static String channel(Context context, String sound) {
        Uri uri = sound(context, sound);
        String id = uri == null ? CHANNEL : WITH_SOUND + resource(sound);
        NotificationManager all = manager(context);
        // The user sees its name in the settings, and may change what it does.
        CharSequence name = context.getApplicationInfo().loadLabel(context.getPackageManager());
        NotificationChannel c = new NotificationChannel(id, uri == null ? name : name + " (" + resource(sound) + ")", NotificationManager.IMPORTANCE_HIGH);
        if (uri != null) c.setSound(uri, new AudioAttributes.Builder().setUsage(AudioAttributes.USAGE_NOTIFICATION).setContentType(AudioAttributes.CONTENT_TYPE_SONIFICATION).build());
        all.createNotificationChannel(c);
        return id;
    }

    /** What a file is called among the resources of the app: {@code appdata.sound_resource_name}. */
    static String resource(String path) {
        String name = path.substring(Math.max(path.lastIndexOf('/'), path.lastIndexOf('\\')) + 1);
        int dot = name.lastIndexOf('.');
        return (dot > 0 ? name.substring(0, dot) : name).toLowerCase(Locale.ROOT).replaceAll("[^a-z0-9_]", "_");
    }

    /** A sound among the raw resources of the app, or null for the usual one. */
    private static Uri sound(Context context, String sound) {
        if (sound.isEmpty()) return null;
        int id = context.getResources().getIdentifier(resource(sound), "raw", context.getPackageName());
        if (id != 0) return Uri.parse("android.resource://" + context.getPackageName() + "/" + id);
        Log.w("blood", "the app has no sound res/raw/" + resource(sound));
        return null;
    }

    private static int icon(Context context) {
        int icon = 0;
        try {
            ApplicationInfo app = context.getPackageManager().getApplicationInfo(context.getPackageName(), PackageManager.GET_META_DATA);
            if (app.metaData != null) icon = app.metaData.getInt("blood.host.notice_icon");
            if (icon == 0) icon = app.icon;
        } catch (PackageManager.NameNotFoundException e) {
            // Android's own then.
        }
        return icon != 0 ? icon : android.R.drawable.ic_dialog_info;
    }

    private static Bitmap picture(String path) {
        try {
            return ImageDecoder.decodeBitmap(ImageDecoder.createSource(new File(path)), (decoder, info, source) -> {
                decoder.setAllocator(ImageDecoder.ALLOCATOR_SOFTWARE);
                int w = info.getSize().getWidth(), h = info.getSize().getHeight();
                double share = (double) LARGEST / Math.max(w, h);
                if (share < 1) decoder.setTargetSize(Math.max(1, (int) (w * share)), Math.max(1, (int) (h * share)));
            });
        } catch (IOException | RuntimeException e) {
            Log.w("blood", "a notification goes without its picture", e);
            return null;
        }
    }

    /** Starts the app, or brings it to the front, with the notification that was pressed. */
    private static PendingIntent press(Context context, String id, String button) {
        Intent start = context.getPackageManager().getLaunchIntentForPackage(context.getPackageName());
        ComponentName app = start != null ? start.getComponent() : null;
        Activity now = AppView.anyActivity();
        if (app == null && now != null) app = now.getComponentName();
        if (app == null) return null;
        Intent i = new Intent(PRESSED).setComponent(app).putExtra(ID, id).putExtra(BUTTON, button)
                // Tells one from the other for Android, which does not look at the rest.
                .setData(Uri.fromParts("blood-notice", id, button))
                .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TOP | Intent.FLAG_ACTIVITY_SINGLE_TOP);
        return PendingIntent.getActivity(context, 0, i, PendingIntent.FLAG_UPDATE_CURRENT | PendingIntent.FLAG_IMMUTABLE);
    }

    private static PendingIntent own(Context context, String action, String id) {
        Intent i = new Intent(context, Broadcasts.class).setAction(action).putExtra(Broadcasts.TAG, id).setData(Uri.fromParts("blood-notice", id, null));
        return PendingIntent.getBroadcast(context, 0, i, PendingIntent.FLAG_UPDATE_CURRENT | PendingIntent.FLAG_IMMUTABLE);
    }

    // ---- later ----

    /** To the minute where Android lets the app say so exactly, and otherwise about then, when the device wakes up anyway. */
    private static void plan(Context context, String id, long at) {
        AlarmManager clock = context.getSystemService(AlarmManager.class);
        PendingIntent due = own(context, Broadcasts.DUE, id);
        if (!Newer.has(31) || Newer.wakesExactly(clock)) clock.setExactAndAllowWhileIdle(AlarmManager.RTC_WAKEUP, at, due);
        else clock.setAndAllowWhileIdle(AlarmManager.RTC_WAKEUP, at, due);
    }

    private static Notice later(Context context, String id) {
        String kept = kept(context).getString(LATER + id, null);
        if (kept == null) return null;
        Wire in = new Wire(Base64.decode(kept, Base64.DEFAULT));
        in.u8();
        in.str();
        return new Notice(in);
    }

    static void due(Context context, String id) {
        Notice n = later(context, id);
        if (n == null) return;
        kept(context).edit().remove(LATER + id).apply();
        if (permission(context, null).equals(Permissions.GRANTED)) show(context, id, n);
    }

    /** Android forgets its plans when the device is switched off. What was due meanwhile shows now. */
    static void planAll(Context context) {
        for (String key : kept(context).getAll().keySet()) {
            if (!key.startsWith(LATER)) continue;
            String id = key.substring(LATER.length());
            Notice n = later(context, id);
            if (n != null) plan(context, id, (long) n.at);
        }
    }

    private static void forget(Context context, String id) {
        if (!kept(context).contains(LATER + id)) return;
        kept(context).edit().remove(LATER + id).apply();
        context.getSystemService(AlarmManager.class).cancel(own(context, Broadcasts.DUE, id));
    }

    // ---- taking back ----

    static void withdraw(Context context, String id) {
        forget(context, id);
        manager(context).cancel(id, NUMBER);
    }

    /** Also those of an earlier run. What other code in the app has shown stays. */
    static void withdrawAll(Context context) {
        for (String key : kept(context).getAll().keySet()) if (key.startsWith(LATER)) forget(context, key.substring(LATER.length()));
        for (StatusBarNotification n : manager(context).getActiveNotifications()) {
            String channel = n.getNotification().getChannelId();
            if (n.getId() == NUMBER && n.getTag() != null && channel != null && channel.startsWith(CHANNEL)) manager(context).cancel(n.getTag(), NUMBER);
        }
    }

    /** Android has no number for an icon. It counts notifications, and some launchers show the number on the latest. */
    static void badge(Context context, int count) {
        kept(context).edit().putInt(COUNT, count).apply();
    }
}
